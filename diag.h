// Web interface and diagnostics for the garage gate.
//
// Captures every edge on the sensor pin with microsecond timing (interrupt
// driven), keeps a log and an event history, and serves them at
//   http://<device-ip>:8080/            status page (webui.h)
//   http://<device-ip>:8080/api/status  live status as JSON
//   http://<device-ip>:8080/api/events  history as JSON
//   http://<device-ip>:8080/api/stats   usage counters as JSON (stats.h)
//   http://<device-ip>:8080/log         full log as plain text
// The page is read-only: it cannot move the gate.
//
// The log and the history are also stored in the flash file system (the
// 128 kB "spiffs" partition), so they survive restarts and power cuts.
// Flash is only written while the gate is at rest, because a flash write
// stalls the sketch for a moment and would disturb the pulse timing.
// The clock comes from the internet (NTP); without it entries carry the
// time since start-up instead.

#pragma once

#include <WiFi.h>
#include <WebServer.h>
#include <LittleFS.h>
#include <esp_system.h>
#include <stdarg.h>
#include <time.h>
#include <sys/time.h>
#include "webui.h"
#include "stats.h"

#define DIAG_HTTP_PORT  8080    // HomeSpan itself uses port 80
#define DIAG_GLITCH_MS    20    // levels shorter than this are reported as glitches
#define DIAG_STEADY_MS  3000    // no edge for this long = burst is over
#define DIAG_LOG_LINES   300    // log lines kept in RAM until they are written to flash
#define DIAG_LOG_LEN      96
#define DIAG_EDGE_BUF    128
#define DIAG_EVENTS      100    // gate history entries kept in RAM and shown on the page
#define DIAG_DEV_EVENTS   60    // device history entries (restarts, firmware, Wi-Fi)

// Time zone used for the times in the log (the page shows history times in
// the time zone of the phone or computer). This is Central European time.
#define DIAG_TIMEZONE   "CET-1CEST,M3.5.0,M10.5.0/3"
#define DIAG_NTP_1      "pool.ntp.org"
#define DIAG_NTP_2      "time.google.com"

// Files in flash. Each is rotated to its ".old" twin when it reaches the limit.
#define DIAG_LOG_FILE        "/log.txt"
#define DIAG_LOG_OLD         "/log.old"
#define DIAG_LOG_FILE_MAX    24000
#define DIAG_GATE_FILE       "/gate.txt"
#define DIAG_GATE_OLD        "/gate.old"
#define DIAG_DEV_FILE        "/device.txt"
#define DIAG_DEV_OLD         "/device.old"
#define DIAG_LEGACY_FILE     "/events.txt"   // single history of earlier firmware, split up on first start
#define DIAG_LEGACY_OLD      "/events.old"
#define DIAG_EVENT_FILE_MAX   6000
#define DIAG_BUILD_FILE      "/build.txt"
#define DIAG_BUILD           __DATE__ " " __TIME__

#define DIAG_FLUSH_QUIET_MS  3000   // write to flash only after this long without a new log line
#define DIAG_CLOCK_WAIT_MS  30000   // after start-up, wait this long for the clock before writing

// ---------------------------------------------------------------- log buffer

static char diagLines[DIAG_LOG_LINES][DIAG_LOG_LEN];
static uint16_t diagNext = 0;
static uint16_t diagCount = 0;
static uint16_t diagLogUnsaved = 0;     // newest lines not yet written to flash
static unsigned long diagLastLogMs = 0;
static bool diagClockSet = false;

// Identical consecutive pulses are counted instead of logged one by one;
// the count is written out as soon as anything else is logged.
static uint32_t diagRunCount = 0;
static float diagRunMs = 0;
static bool diagHaveRef = false;

void diagLog(const char *fmt, ...);

static void diagFlushRun() {
  if (diagRunCount == 0) return;
  uint32_t n = diagRunCount;
  diagRunCount = 0;
  diagLog("  ... +%u more pulses of %.1f ms", n, diagRunMs);
}

void diagLog(const char *fmt, ...) {
  diagFlushRun();
  char *line = diagLines[diagNext];
  int n;
  if (diagClockSet) {
    struct timeval tv;
    struct tm tm;
    gettimeofday(&tv, nullptr);
    localtime_r(&tv.tv_sec, &tm);
    n = snprintf(line, DIAG_LOG_LEN, "[%02d-%02d %02d:%02d:%02d.%03d] ", tm.tm_mon + 1, tm.tm_mday,
                 tm.tm_hour, tm.tm_min, tm.tm_sec, (int)(tv.tv_usec / 1000));
  } else {
    n = snprintf(line, DIAG_LOG_LEN, "[%10.3f] ", millis() / 1000.0);
  }
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(line + n, DIAG_LOG_LEN - n, fmt, ap);
  va_end(ap);
  Serial.println(line);
  diagNext = (diagNext + 1) % DIAG_LOG_LINES;
  if (diagCount < DIAG_LOG_LINES) diagCount++;
  if (diagLogUnsaved < DIAG_LOG_LINES) diagLogUnsaved++;
  diagLastLogMs = millis();
}

// ------------------------------------------------------------- event history
// The things worth showing on the status page, in two separate lists so that
// neither can push the other out:
//   gate   - movements, requests from Apple Home, openings by remote, warnings
//   device - restarts, firmware updates, Wi-Fi outages
//
// Entry types (the page filters on them):
//   m movement   h Apple Home   r remote   w warning      (gate list)
//   s restart    f firmware update   n Wi-Fi              (device list)

struct DiagEvent {
  uint32_t epoch;       // clock time (seconds since 1970), 0 = not known
  unsigned long ms;     // millis() when it happened, only valid if live
  bool live;            // happened since the last restart
  char type;
  char title[28];
  char detail[44];
};

struct DiagRing {
  DiagEvent *buf;
  uint8_t size;
  uint8_t next;
  uint8_t count;
  uint8_t unsaved;      // newest entries not yet written to flash
  const char *file;
  const char *old;
};

static DiagEvent diagGateBuf[DIAG_EVENTS];
static DiagEvent diagDevBuf[DIAG_DEV_EVENTS];
static DiagRing diagRings[2] = {
  { diagGateBuf, DIAG_EVENTS, 0, 0, 0, DIAG_GATE_FILE, DIAG_GATE_OLD },
  { diagDevBuf, DIAG_DEV_EVENTS, 0, 0, 0, DIAG_DEV_FILE, DIAG_DEV_OLD },
};
static uint32_t diagEventSeq = 0;       // changes whenever the history changes

// The type follows from the text of the entry
static char diagClassify(const char *title, const char *detail) {
  if (!strncmp(title, "Restarted", 9)) return strstr(detail, "firmware") ? 'f' : 's';
  if (!strncmp(title, "Wi-Fi", 5)) return 'n';
  if (!strcmp(title, "Still open") || !strcmp(title, "Reversed while opening") || !strcmp(title, "Stuck open") ||
      !strcmp(title, "Opening not verified") || !strcmp(title, "Gate did not respond")) return 'w';
  size_t len = strlen(title);
  if ((len > 10 && !strcmp(title + len - 10, " requested")) ||
      !strcmp(title, "Auto-close timer restarted")) return 'h';
  if (!strcmp(title, "Opening") || !strcmp(title, "Closing") || !strcmp(title, "Stopped")) {
    if (strstr(detail, "Apple Home")) return 'h';
    if (strstr(detail, " or ")) return 'm';   // remote or something else, not known which
    if (strstr(detail, "remote")) return 'r';
  }
  return 'm';
}

static DiagRing &diagRingFor(char type) {
  return diagRings[(type == 's' || type == 'f' || type == 'n') ? 1 : 0];
}

// Copies text, dropping characters that would break the JSON output
static void diagCopySafe(char *dst, size_t size, const char *src) {
  size_t n = 0;
  for (; *src && n < size - 1; src++) {
    if (*src >= 32 && *src != '"' && *src != '\\') dst[n++] = *src;
  }
  dst[n] = 0;
}

static void diagAddEvent(uint32_t epoch, bool live, char type, const char *title, const char *detail,
                         bool unsaved) {
  DiagRing &r = diagRingFor(type);
  DiagEvent &e = r.buf[r.next];
  e.epoch = epoch;
  e.ms = millis();
  e.live = live;
  e.type = type;
  diagCopySafe(e.title, sizeof(e.title), title);
  diagCopySafe(e.detail, sizeof(e.detail), detail);
  r.next = (r.next + 1) % r.size;
  if (r.count < r.size) r.count++;
  if (unsaved && r.unsaved < r.size) r.unsaved++;
  diagEventSeq++;
}

void diagEvent(const char *title, const char *detail) {
  diagAddEvent(diagClockSet ? (uint32_t)time(nullptr) : 0, true, diagClassify(title, detail), title, detail, true);
}

// Adds text to the restart entry of this start-up (e.g. ", gate closed")
void diagAmendRestart(const char *extra) {
  DiagRing &r = diagRings[1];
  if (!r.count) return;
  DiagEvent &e = r.buf[(r.next + r.size - 1) % r.size];
  if (!e.live || strcmp(e.title, "Restarted")) return;
  strlcat(e.detail, extra, sizeof(e.detail));
  diagEventSeq++;
}

// -------------------------------------------------------------- edge capture

struct DiagEdge {
  uint32_t us;
  uint8_t level;
};

static volatile DiagEdge diagEdges[DIAG_EDGE_BUF];
static volatile uint16_t diagHead = 0;
static volatile uint16_t diagTail = 0;
static volatile uint32_t diagDropped = 0;
static portMUX_TYPE diagMux = portMUX_INITIALIZER_UNLOCKED;
static int diagPin = -1;

void IRAM_ATTR diagOnEdge() {
  uint32_t now = micros();
  uint8_t level = digitalRead(diagPin);
  portENTER_CRITICAL_ISR(&diagMux);
  uint16_t next = (diagHead + 1) % DIAG_EDGE_BUF;
  if (next != diagTail) {
    diagEdges[diagHead].us = now;
    diagEdges[diagHead].level = level;
    diagHead = next;
  } else {
    diagDropped++;
  }
  portEXIT_CRITICAL_ISR(&diagMux);
}

struct DiagStats {
  uint32_t count;
  float minMs, maxMs, sumMs;
  void reset() { count = 0; minMs = 1e9; maxMs = 0; sumMs = 0; }
  void add(float ms) {
    count++;
    sumMs += ms;
    if (ms < minMs) minMs = ms;
    if (ms > maxMs) maxMs = ms;
  }
  float avg() { return count ? sumMs / count : 0; }
};

static DiagStats diagHigh, diagLow;
static uint32_t diagGlitches = 0;
static uint32_t diagBurstNumber = 0;
static int diagLevel = 0;
static bool diagInBurst = false;
static uint32_t diagLastEdgeUs = 0;
static unsigned long diagLastEdgeMs = 0;

static const char *diagLevelName(int level) { return level ? "HIGH" : "LOW"; }

static void diagLogStats(const char *name, DiagStats &s) {
  if (s.count == 0) {
    diagLog("  %-4s pulses: none", name);
  } else {
    diagLog("  %-4s n=%u min %.1f avg %.1f max %.1f ms", name, s.count, s.minMs, s.avg(), s.maxMs);
  }
}

static void diagSummary() {
  diagLog("===== BURST #%u SUMMARY =====", diagBurstNumber);
  diagLogStats("HIGH", diagHigh);
  diagLogStats("LOW", diagLow);
  if (diagHigh.count && diagLow.count) {
    float period = diagHigh.avg() + diagLow.avg();
    diagLog("  Avg full cycle %.1f ms (%.2f Hz)", period, 1000.0 / period);
  }
  diagLog("  Glitches (< %d ms): %u", DIAG_GLITCH_MS, diagGlitches);
  if (diagDropped) diagLog("  WARNING: %u edges dropped", diagDropped);
  diagLog("  Signal now steady %s", diagLevelName(diagLevel));
  diagLog("=============================");
}

static void diagHandleEdge(uint32_t us, uint8_t level) {
  float durMs = (uint32_t)(us - diagLastEdgeUs) / 1000.0;
  diagLastEdgeUs = us;
  unsigned long nowMs = millis();

  if (level == diagLevel) {
    // Level went away and came back before it could be read
    diagGlitches++;
    diagLog("glitch: short spike, level still %s", diagLevelName(diagLevel));
    diagLastEdgeMs = nowMs;
    return;
  }

  int ended = diagLevel;
  diagLevel = level;

  if (!diagInBurst) {
    diagInBurst = true;
    diagBurstNumber++;
    diagHigh.reset();
    diagLow.reset();
    diagGlitches = 0;
    diagLog("--- BURST #%u: steady %s for %.1f s -> %s", diagBurstNumber,
            diagLevelName(ended), (nowMs - diagLastEdgeMs) / 1000.0, diagLevelName(level));
    diagHaveRef = false;
  } else if (durMs < DIAG_GLITCH_MS) {
    diagGlitches++;
    diagLog("%-4s %8.2f ms -> %-4s (GLITCH)", diagLevelName(ended), durMs, diagLevelName(level));
  } else {
    if (ended) diagHigh.add(durMs); else diagLow.add(durMs);
    if (diagHaveRef && fabsf(durMs - diagRunMs) < 3.0f) {
      diagRunCount++;   // same length as the previous pulse: just count it
    } else {
      diagLog("%-4s %8.1f ms -> %s", diagLevelName(ended), durMs, diagLevelName(level));
      diagRunMs = durMs;
      diagHaveRef = true;
    }
  }
  diagLastEdgeMs = nowMs;
}

// ------------------------------------------------------------- flash storage

static bool diagFsOk = false;

static void diagRotate(const char *file, const char *old) {
  if (LittleFS.exists(old)) LittleFS.remove(old);
  LittleFS.rename(file, old);
}

static bool diagMigrate = false;   // the single history of earlier firmware is being split up

// Reads stored history entries, one per line:
//   "epoch<TAB>type<TAB>title<TAB>detail"
//   "epoch<TAB>title<TAB>detail"            legacy = true (earlier firmware)
static void diagLoadEvents(const char *path, bool legacy) {
  if (!LittleFS.exists(path)) return;
  File f = LittleFS.open(path, FILE_READ);
  if (!f) return;
  char line[100];
  size_t n = 0;
  while (f.available()) {
    int c = f.read();
    if (c < 0) break;
    if (c != '\n') {
      if (n < sizeof(line) - 1) line[n++] = (char)c;
      continue;
    }
    line[n] = 0;
    n = 0;
    char *title = strchr(line, '\t');
    if (!title) continue;
    *title++ = 0;
    char type = 0;
    if (!legacy) {
      type = title[0];
      title = strchr(title, '\t');
      if (!type || !title) continue;
      *title++ = 0;
    }
    char *detail = strchr(title, '\t');
    if (!detail) continue;
    *detail++ = 0;
    if (legacy) {
      // The start-up state is now part of the restart entry
      if (!strcmp(detail, "state at start-up")) continue;
      type = diagClassify(title, detail);
    }
    // Legacy entries still have to be written to their new file
    diagAddEvent(strtoul(line, nullptr, 10), false, type, title, detail, legacy);
  }
  f.close();
}

static const char *diagResetReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:  return "power on";
    case ESP_RST_EXT:      return "reset button";
    case ESP_RST_SW:       return "software restart";
    case ESP_RST_PANIC:    return "crash";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:      return "watchdog (sketch was stuck)";
    case ESP_RST_BROWNOUT: return "brownout (supply voltage dip)";
    case ESP_RST_DEEPSLEEP: return "wake from sleep";
    default:               return "unknown reason";
  }
}

// True if this firmware runs for the first time (also records it)
static bool diagNewFirmware() {
  if (!diagFsOk) return false;
  char stored[40] = "";
  if (LittleFS.exists(DIAG_BUILD_FILE)) {
    File f = LittleFS.open(DIAG_BUILD_FILE, FILE_READ);
    if (f) {
      size_t n = f.read((uint8_t *)stored, sizeof(stored) - 1);
      stored[n] = 0;
      f.close();
    }
  }
  if (strcmp(stored, DIAG_BUILD) == 0) return false;
  File f = LittleFS.open(DIAG_BUILD_FILE, FILE_WRITE);
  if (f) {
    f.print(DIAG_BUILD);
    f.close();
  }
  return stored[0] != 0;   // the very first start with storage is not an update
}

// Writes everything not yet stored to flash
static void diagFlush() {
  if (!diagFsOk) {
    diagLogUnsaved = 0;
    diagRings[0].unsaved = diagRings[1].unsaved = 0;
    statsDirty = false;
    return;
  }

  if (statsDirty) statsSave();

  if (diagLogUnsaved) {
    uint16_t n = diagLogUnsaved;
    diagLogUnsaved = 0;
    File f = LittleFS.open(DIAG_LOG_FILE, FILE_APPEND);
    if (f) {
      for (uint16_t i = 0; i < n; i++) {
        f.print(diagLines[(diagNext + DIAG_LOG_LINES - n + i) % DIAG_LOG_LINES]);
        f.print('\n');
      }
      size_t size = f.position();
      f.close();
      if (size > DIAG_LOG_FILE_MAX) diagRotate(DIAG_LOG_FILE, DIAG_LOG_OLD);
    }
  }

  for (int k = 0; k < 2; k++) {
    DiagRing &r = diagRings[k];
    if (!r.unsaved) continue;
    uint8_t n = r.unsaved;
    r.unsaved = 0;
    File f = LittleFS.open(r.file, FILE_APPEND);
    if (!f) continue;
    for (uint8_t i = 0; i < n; i++) {
      DiagEvent &e = r.buf[(r.next + r.size - n + i) % r.size];
      f.printf("%lu\t%c\t%s\t%s\n", (unsigned long)e.epoch, e.type, e.title, e.detail);
    }
    size_t size = f.position();
    f.close();
    if (size > DIAG_EVENT_FILE_MAX) diagRotate(r.file, r.old);
  }

  // The old single history has been written to the two new files
  if (diagMigrate) {
    diagMigrate = false;
    LittleFS.remove(DIAG_LEGACY_FILE);
    LittleFS.remove(DIAG_LEGACY_OLD);
  }
}

static void diagMaybeFlush() {
  if (!diagLogUnsaved && !diagRings[0].unsaved && !diagRings[1].unsaved && !statsDirty && !diagMigrate) return;
  unsigned long now = millis();
  if (diagInBurst || now - diagLastEdgeMs < DIAG_STEADY_MS) return;   // gate is moving
  if (now - diagLastLogMs < DIAG_FLUSH_QUIET_MS) return;              // something is going on
  if (!diagClockSet && now < DIAG_CLOCK_WAIT_MS) return;              // give the clock a chance
  diagFlush();
}

// Once the clock is known, give the entries made before that their time
static void diagCheckClock() {
  if (diagClockSet) return;
  time_t t = time(nullptr);
  if (t < 1700000000) return;
  unsigned long now = millis();
  for (int k = 0; k < 2; k++) {
    for (uint8_t i = 0; i < diagRings[k].count; i++) {
      DiagEvent &e = diagRings[k].buf[i];
      if (e.live && e.epoch == 0) e.epoch = (uint32_t)t - (now - e.ms) / 1000;
    }
  }
  diagEventSeq++;
  float uptime = now / 1000.0;
  diagClockSet = true;
  diagLog("Clock set from the internet (%.1f s after start-up)", uptime);
}

// ------------------------------------------------------------- Wi-Fi outages
// One "Wi-Fi lost" entry when the connection drops and one "Wi-Fi reconnected"
// entry once it has held again for DIAG_WIFI_STABLE_MS. A connection that
// keeps dropping in between counts as one outage, so it cannot flood the history.

#define DIAG_WIFI_STABLE_MS 60000

static bool diagWifiSeen = false;       // connected at least once since start-up
static bool diagWifiUp = false;
static bool diagWifiOutage = false;
static unsigned long diagWifiLostMs = 0;
static unsigned long diagWifiUpMs = 0;
static uint16_t diagWifiDrops = 0;

static void diagCheckWifi() {
  static unsigned long lastCheck = 0;
  unsigned long now = millis();
  if (now - lastCheck < 500) return;
  lastCheck = now;

  bool up = WiFi.status() == WL_CONNECTED;
  if (!diagWifiSeen) {
    if (up) diagWifiSeen = diagWifiUp = true;
    return;
  }

  if (diagWifiUp && !up) {
    diagWifiUp = false;
    if (!diagWifiOutage) {
      diagWifiOutage = true;
      diagWifiLostMs = now;
      diagWifiDrops = 0;
      diagLog("Wi-Fi lost");
      diagEvent("Wi-Fi lost", "connection to the router dropped");
    }
    diagWifiDrops++;
  } else if (!diagWifiUp && up) {
    diagWifiUp = true;
    diagWifiUpMs = now;
  }

  if (diagWifiOutage && diagWifiUp && now - diagWifiUpMs > DIAG_WIFI_STABLE_MS) {
    diagWifiOutage = false;
    unsigned long s = (diagWifiUpMs - diagWifiLostMs) / 1000;
    char length[20], detail[44];
    if (s < 60) snprintf(length, sizeof(length), "%lu s", s);
    else snprintf(length, sizeof(length), "%lu min %lu s", s / 60, s % 60);
    if (diagWifiDrops > 1) snprintf(detail, sizeof(detail), "after %s, %u drops", length, (unsigned)diagWifiDrops);
    else snprintf(detail, sizeof(detail), "after %s", length);
    diagLog("Wi-Fi stable again %s (signal %d dBm)", detail, (int)WiFi.RSSI());
    diagEvent("Wi-Fi reconnected", detail);
  }
}

// ---------------------------------------------------------------- web server

static WebServer diagServer(DIAG_HTTP_PORT);
static bool diagServerStarted = false;

// Optional: set this to a function that appends the door fields
// ("state":"OPEN","target":"OPEN",...) to the status JSON.
void (*diagDoorJsonFn)(String &out) = nullptr;

static void diagSendLines(uint16_t count) {
  uint16_t start = (diagNext + DIAG_LOG_LINES - count) % DIAG_LOG_LINES;
  String chunk;
  chunk.reserve(2048);
  for (uint16_t i = 0; i < count; i++) {
    chunk += diagLines[(start + i) % DIAG_LOG_LINES];
    chunk += '\n';
    if (chunk.length() > 1800) {
      diagServer.sendContent(chunk);
      chunk = "";
    }
  }
  if (chunk.length()) diagServer.sendContent(chunk);
}

static void diagSendFile(const char *path) {
  static char buf[1024];
  if (!LittleFS.exists(path)) return;
  File f = LittleFS.open(path, FILE_READ);
  if (!f) return;
  size_t n;
  while ((n = f.read((uint8_t *)buf, sizeof(buf))) > 0) diagServer.sendContent(buf, n);
  f.close();
}

static void diagHandleText() {
  diagServer.sendHeader("Cache-Control", "no-store");
  diagServer.setContentLength(CONTENT_LENGTH_UNKNOWN);
  diagServer.send(200, "text/plain", "");
  if (diagFsOk) {
    // Stored log first, then the lines still waiting to be stored
    diagSendFile(DIAG_LOG_OLD);
    diagSendFile(DIAG_LOG_FILE);
    diagSendLines(diagLogUnsaved);
  } else {
    diagSendLines(diagCount);
  }
  diagServer.sendContent("");
}

static void diagHandleRoot() {
  diagServer.send_P(200, "text/html", DIAG_PAGE);
}

static void diagHandleStatus() {
  unsigned long now = millis();
  char buf[160];
  String out;
  out.reserve(700);

  snprintf(buf, sizeof(buf), "{\"level\":\"%s\",\"levelAge\":%.1f,\"pulsing\":%s,\"uptime\":%.1f,",
           diagLevelName(diagLevel), (now - diagLastEdgeMs) / 1000.0,
           diagInBurst ? "true" : "false", now / 1000.0);
  out += buf;
  snprintf(buf, sizeof(buf), "\"rssi\":%d,\"heap\":%u,\"bursts\":%u,\"dropped\":%u,",
           (int)WiFi.RSSI(), (unsigned)ESP.getFreeHeap(), (unsigned)diagBurstNumber, (unsigned)diagDropped);
  out += buf;
  snprintf(buf, sizeof(buf), "\"clock\":%lu,\"storage\":%s,\"evSeq\":%lu,\"statSeq\":%lu,",
           diagClockSet ? (unsigned long)time(nullptr) : 0UL, diagFsOk ? "true" : "false",
           (unsigned long)diagEventSeq, (unsigned long)statsSeq);
  out += buf;
  out += "\"ip\":\"" + WiFi.localIP().toString() + "\",\"version\":\"" FW_VERSION "\",\"build\":\"" DIAG_BUILD "\",";

  out += "\"door\":{";
  if (diagDoorJsonFn) diagDoorJsonFn(out);
  out += "}}";

  diagServer.sendHeader("Cache-Control", "no-store");
  diagServer.send(200, "application/json", out);
}

// History, newest first. "t" is the clock time (0 = not known), "age" the
// seconds since the entry (-1 = from before the last restart).
static void diagHandleEvents() {
  unsigned long now = millis();
  char buf[200];
  String chunk;
  chunk.reserve(2048);

  diagServer.sendHeader("Cache-Control", "no-store");
  diagServer.setContentLength(CONTENT_LENGTH_UNKNOWN);
  diagServer.send(200, "application/json", "");

  snprintf(buf, sizeof(buf), "{\"seq\":%lu", (unsigned long)diagEventSeq);
  chunk += buf;
  for (int k = 0; k < 2; k++) {
    DiagRing &r = diagRings[k];
    chunk += k ? "],\"device\":[" : ",\"gate\":[";
    for (uint8_t i = 0; i < r.count; i++) {
      DiagEvent &e = r.buf[(r.next + r.size - 1 - i) % r.size];
      snprintf(buf, sizeof(buf), "%s{\"t\":%lu,\"age\":%.1f,\"k\":\"%c\",\"title\":\"%s\",\"detail\":\"%s\"}",
               i ? "," : "", (unsigned long)e.epoch, e.live ? (now - e.ms) / 1000.0 : -1.0,
               e.type, e.title, e.detail);
      chunk += buf;
      if (chunk.length() > 1800) {
        diagServer.sendContent(chunk);
        chunk = "";
      }
    }
  }
  chunk += "]}";
  diagServer.sendContent(chunk);
  diagServer.sendContent("");
}

static void diagHandleStats() {
  String out;
  out.reserve(1600);
  statsJson(out);
  diagServer.sendHeader("Cache-Control", "no-store");
  diagServer.send(200, "application/json", out);
}

static void diagHandleMark() {
  // Keep only harmless characters
  String in = diagServer.arg("t");
  char text[31];
  size_t n = 0;
  for (size_t i = 0; i < in.length() && n < sizeof(text) - 1; i++) {
    char c = in[i];
    if (isalnum((unsigned char)c) || c == ' ' || c == '-' || c == '_') text[n++] = c;
  }
  text[n] = 0;
  diagLog("##### MARK: %s #####", text);
  diagServer.send(200, "text/plain", "ok");
}

// Clears the log (in RAM and in flash). The history is kept.
static void diagHandleClear() {
  diagRunCount = 0;
  diagNext = 0;
  diagCount = 0;
  diagLogUnsaved = 0;
  if (diagFsOk) {
    LittleFS.remove(DIAG_LOG_FILE);
    LittleFS.remove(DIAG_LOG_OLD);
  }
  diagLog("Log cleared");
  diagServer.send(200, "text/plain", "ok");
}

// -------------------------------------------------------------- public calls

// Call first in setup(): mounts the flash storage, loads the stored history
// and records this restart.
void diagStorageBegin() {
  // The clock keeps running through a software restart (not a power cut),
  // so it may be known already: set the time zone before anything is logged.
  setenv("TZ", DIAG_TIMEZONE, 1);
  tzset();
  diagClockSet = time(nullptr) > 1700000000;

  // true = format the partition if it holds no file system yet (first start)
  diagFsOk = LittleFS.begin(true);
  if (diagFsOk) {
    for (int k = 0; k < 2; k++) {
      diagLoadEvents(diagRings[k].old, false);
      diagLoadEvents(diagRings[k].file, false);
    }
    if (LittleFS.exists(DIAG_LEGACY_FILE) || LittleFS.exists(DIAG_LEGACY_OLD)) {
      diagLoadEvents(DIAG_LEGACY_OLD, true);
      diagLoadEvents(DIAG_LEGACY_FILE, true);
      diagMigrate = true;
    }
    statsLoad();
  } else {
    memset(&stats, 0, sizeof(stats));
  }

  const char *reason = diagResetReason();
  bool updated = diagNewFirmware();
  char detail[44];
  if (updated && esp_reset_reason() == ESP_RST_SW) {
    snprintf(detail, sizeof(detail), "firmware update");
  } else {
    snprintf(detail, sizeof(detail), "%s%s", reason, updated ? ", new firmware" : "");
  }

  diagLog("================ RESTART: %s ================", detail);
  if (diagFsOk) {
    diagLog("Storage: %u of %u kB used, history loaded: %u gate, %u device%s",
            (unsigned)(LittleFS.usedBytes() / 1024), (unsigned)(LittleFS.totalBytes() / 1024),
            (unsigned)diagRings[0].count, (unsigned)diagRings[1].count,
            diagMigrate ? " (migrated)" : "");
  } else {
    diagLog("Storage NOT available - log and history are kept in RAM only");
  }
  diagEvent("Restarted", detail);
}

// Call once, after the sensor pin has been configured.
void diagBegin(int sensorPin) {
  diagPin = sensorPin;
  diagLevel = digitalRead(sensorPin);
  diagLastEdgeUs = micros();
  diagLastEdgeMs = millis();
  attachInterrupt(digitalPinToInterrupt(sensorPin), diagOnEdge, CHANGE);
  diagLog("Diagnostics started, sensor level %s", diagLevelName(diagLevel));
}

// Call when the network connection is established.
void diagStartServer() {
  if (diagServerStarted) return;
  configTzTime(DIAG_TIMEZONE, DIAG_NTP_1, DIAG_NTP_2);
  diagServer.on("/", diagHandleRoot);
  diagServer.on("/api/status", diagHandleStatus);
  diagServer.on("/api/events", diagHandleEvents);
  diagServer.on("/api/stats", diagHandleStats);
  diagServer.on("/log", diagHandleText);
  diagServer.on("/mark", diagHandleMark);
  diagServer.on("/clear", diagHandleClear);
  diagServer.begin();
  diagServerStarted = true;
  diagLog("Web page at http://%s:%d/", WiFi.localIP().toString().c_str(), DIAG_HTTP_PORT);
}

// Call from loop().
void diagLoop() {
  while (true) {
    uint32_t us = 0;
    uint8_t level = 0;
    bool have = false;
    portENTER_CRITICAL(&diagMux);
    if (diagTail != diagHead) {
      us = diagEdges[diagTail].us;
      level = diagEdges[diagTail].level;
      diagTail = (diagTail + 1) % DIAG_EDGE_BUF;
      have = true;
    }
    portEXIT_CRITICAL(&diagMux);
    if (!have) break;
    diagHandleEdge(us, level);
  }

  if (diagInBurst && millis() - diagLastEdgeMs > DIAG_STEADY_MS) {
    diagInBurst = false;
    diagSummary();
  }

  diagCheckClock();
  diagCheckWifi();
  diagMaybeFlush();

  if (diagServerStarted) diagServer.handleClient();
}
