// Usage counters for the dashboard: how often the gate was opened, per day
// and per source (Apple Home or the gate's own remote control).
//
// Kept in one small file in flash. This file only keeps the numbers; diag.h
// decides when they are written (while the gate is at rest) and serves them.

#pragma once

#include <LittleFS.h>
#include <time.h>

#define STATS_FILE   "/stats.bin"
#define STATS_DAYS   35            // days kept; the page shows the last 14
#define STATS_MAGIC  0x31545347UL  // file format marker

enum { SRC_HOME = 0, SRC_REMOTE = 1 };

struct StatsDay {
  uint32_t day;        // local date as yyyymmdd, 0 = unused
  uint16_t count[2];   // openings per source
};

struct StatsData {
  uint32_t magic;
  uint32_t total[2];   // openings per source since counting began
  uint32_t since;      // clock time when counting began, 0 = not known
  uint32_t lastEpoch;  // clock time of the last opening, 0 = not known
  uint8_t lastSource;
  uint8_t hasLast;
  uint8_t pad[2];
  StatsDay days[STATS_DAYS];
  // Added later (older files end before this point). Index 0 = opening, 1 = closing.
  float travelAvg[2];    // typical full travel time in seconds (moving average)
  float travelLast[2];   // last measured full travel time
  uint16_t travelN[2];   // number of measurements
};

#define STATS_V1_SIZE offsetof(StatsData, travelAvg)

static StatsData stats;
static bool statsDirty = false;         // changed since the last save
static uint32_t statsSeq = 0;           // changes whenever the numbers change
static unsigned long statsLastMs = 0;   // millis() of the last opening since restart
static bool statsLastLive = false;

static bool statsClockKnown() { return time(nullptr) > 1700000000; }

// Local date as yyyymmdd, 0 if the clock is not set
static uint32_t statsToday() {
  if (!statsClockKnown()) return 0;
  time_t t = time(nullptr);
  struct tm tm;
  localtime_r(&t, &tm);
  return (uint32_t)(tm.tm_year + 1900) * 10000 + (tm.tm_mon + 1) * 100 + tm.tm_mday;
}

void statsLoad() {
  memset(&stats, 0, sizeof(stats));
  stats.magic = STATS_MAGIC;
  if (!LittleFS.exists(STATS_FILE)) return;
  File f = LittleFS.open(STATS_FILE, FILE_READ);
  if (!f) return;
  StatsData stored;
  memset(&stored, 0, sizeof(stored));
  size_t n = f.read((uint8_t *)&stored, sizeof(stored));
  bool ok = n >= STATS_V1_SIZE && stored.magic == STATS_MAGIC;
  f.close();
  if (ok) stats = stored;
}

void statsSave() {
  statsDirty = false;
  File f = LittleFS.open(STATS_FILE, FILE_WRITE);
  if (!f) return;
  f.write((const uint8_t *)&stats, sizeof(stats));
  f.close();
}

// Forgets the measured travel times; they are learned again
void statsResetTravel() {
  stats.travelN[0] = stats.travelN[1] = 0;
  stats.travelAvg[0] = stats.travelAvg[1] = 0;
  stats.travelLast[0] = stats.travelLast[1] = 0;
  statsDirty = true;
}

// Counts one opening of the gate
void statsCountOpening(int source) {
  stats.total[source]++;
  stats.lastSource = source;
  stats.hasLast = 1;
  stats.lastEpoch = statsClockKnown() ? (uint32_t)time(nullptr) : 0;
  if (!stats.since) stats.since = stats.lastEpoch;
  statsLastMs = millis();
  statsLastLive = true;

  // Without the clock the opening only counts towards the total
  uint32_t today = statsToday();
  if (today) {
    StatsDay *slot = &stats.days[0];
    for (int i = 0; i < STATS_DAYS; i++) {
      if (stats.days[i].day == today) { slot = &stats.days[i]; break; }
      if (stats.days[i].day < slot->day) slot = &stats.days[i];   // oldest (or unused) entry
    }
    if (slot->day != today) {
      slot->day = today;
      slot->count[0] = slot->count[1] = 0;
    }
    slot->count[source]++;
  }

  statsDirty = true;
  statsSeq++;
}

// Records how long a full opening (which = 0) or closing (which = 1) took
void statsRecordTravel(int which, float seconds) {
  if (seconds < 5 || seconds > 120) return;   // not a plausible full travel
  stats.travelLast[which] = seconds;
  stats.travelAvg[which] = stats.travelN[which] ? stats.travelAvg[which] * 0.8f + seconds * 0.2f : seconds;
  if (stats.travelN[which] < 65535) stats.travelN[which]++;
  statsDirty = true;
  statsSeq++;
}

// Typical travel time, or the given default while nothing has been measured
float statsTravel(int which, float fallback) {
  return stats.travelN[which] ? stats.travelAvg[which] : fallback;
}

// {"seq":..,"total":[home,remote],"since":..,"last":{...},"travel":{...},"days":[{"d":20261204,"h":1,"r":2},...]}
void statsJson(String &out) {
  char buf[160];
  snprintf(buf, sizeof(buf), "{\"travel\":{\"open\":[%.1f,%.1f,%u],\"close\":[%.1f,%.1f,%u]},",
           stats.travelAvg[0], stats.travelLast[0], stats.travelN[0],
           stats.travelAvg[1], stats.travelLast[1], stats.travelN[1]);
  out += buf;
  snprintf(buf, sizeof(buf), "\"seq\":%lu,\"total\":[%lu,%lu],\"since\":%lu,",
           (unsigned long)statsSeq, (unsigned long)stats.total[0], (unsigned long)stats.total[1],
           (unsigned long)stats.since);
  out += buf;
  snprintf(buf, sizeof(buf), "\"last\":{\"src\":\"%s\",\"t\":%lu,\"age\":%.1f},\"days\":[",
           !stats.hasLast ? "" : stats.lastSource == SRC_HOME ? "home" : "remote",
           (unsigned long)stats.lastEpoch, statsLastLive ? (millis() - statsLastMs) / 1000.0 : -1.0);
  out += buf;
  bool first = true;
  for (int i = 0; i < STATS_DAYS; i++) {
    if (!stats.days[i].day) continue;
    snprintf(buf, sizeof(buf), "%s{\"d\":%lu,\"h\":%u,\"r\":%u}", first ? "" : ",",
             (unsigned long)stats.days[i].day, stats.days[i].count[0], stats.days[i].count[1]);
    out += buf;
    first = false;
  }
  out += "]}";
}
