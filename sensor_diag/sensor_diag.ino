// Garage door sensor diagnostic
// Logs every edge on the sensor pin with exact timing, and prints a summary
// after each burst of pulses. No WiFi, no HomeSpan.
//
// Serial Monitor: 115200 baud
//   t  = pulse the relay (same as pressing the gate button)
//   m  = print a marker line (use it to label what you are doing)
// The BOOT button also pulses the relay. The on-board LED mirrors the sensor.

#define SENSOR_PIN  25
#define RELAY_PIN   27
#define LED_PIN      2
#define BUTTON_PIN   0

#define GLITCH_MS      20     // levels shorter than this are reported as glitches
#define STEADY_MS    3000     // no edge for this long = burst is over
#define HEARTBEAT_MS 5000     // how often to report a steady level
#define RELAY_PULSE_MS 200

struct Edge {
  uint32_t us;
  uint8_t level;
};

#define BUF_SIZE 128
volatile Edge buf[BUF_SIZE];
volatile uint16_t head = 0;
volatile uint16_t tail = 0;
volatile uint32_t dropped = 0;
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

void IRAM_ATTR onEdge() {
  uint32_t now = micros();
  uint8_t level = digitalRead(SENSOR_PIN);
  portENTER_CRITICAL_ISR(&mux);
  uint16_t next = (head + 1) % BUF_SIZE;
  if (next != tail) {
    buf[head].us = now;
    buf[head].level = level;
    head = next;
  } else {
    dropped++;
  }
  portEXIT_CRITICAL_ISR(&mux);
}

struct Stats {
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

Stats highStats, lowStats;
uint32_t glitches = 0;
uint32_t burstNumber = 0;

int curLevel;
bool inBurst = false;
uint32_t lastEdgeUs = 0;
unsigned long lastEdgeMs = 0;
unsigned long lastHeartbeatMs = 0;

const char *levelName(int level) { return level ? "HIGH" : "LOW"; }

void printTime() {
  Serial.printf("[%9.3f s] ", millis() / 1000.0);
}

void printStats(const char *name, Stats &s) {
  if (s.count == 0) {
    Serial.printf("  %-4s pulses: none\n", name);
  } else {
    Serial.printf("  %-4s pulses: %3u   min %7.1f ms   avg %7.1f ms   max %7.1f ms\n",
                  name, s.count, s.minMs, s.avg(), s.maxMs);
  }
}

void printSummary() {
  Serial.println();
  Serial.printf("===== BURST #%u SUMMARY =====\n", burstNumber);
  printStats("HIGH", highStats);
  printStats("LOW", lowStats);
  if (highStats.count && lowStats.count) {
    float period = highStats.avg() + lowStats.avg();
    Serial.printf("  Average full cycle: %.1f ms  (%.2f Hz)\n", period, 1000.0 / period);
  }
  Serial.printf("  Glitches (< %d ms): %u\n", GLITCH_MS, glitches);
  if (dropped) Serial.printf("  WARNING: %u edges dropped (buffer full)\n", dropped);
  Serial.printf("  Signal is now steady %s\n", levelName(curLevel));
  Serial.println("============================");
  Serial.println();
}

void handleEdge(Edge e) {
  float durMs = (uint32_t)(e.us - lastEdgeUs) / 1000.0;
  lastEdgeUs = e.us;
  unsigned long nowMs = millis();

  if (e.level == curLevel) {
    // Level went away and came back before we could read it
    glitches++;
    printTime();
    Serial.printf("glitch: very short spike, level still %s\n", levelName(curLevel));
    lastEdgeMs = nowMs;
    return;
  }

  int endedLevel = curLevel;
  curLevel = e.level;
  digitalWrite(LED_PIN, curLevel);

  if (!inBurst) {
    inBurst = true;
    burstNumber++;
    highStats.reset();
    lowStats.reset();
    glitches = 0;
    printTime();
    Serial.printf("--- BURST #%u started: was steady %s for %.1f s -> now %s\n",
                  burstNumber, levelName(endedLevel), (nowMs - lastEdgeMs) / 1000.0,
                  levelName(curLevel));
  } else {
    printTime();
    if (durMs < GLITCH_MS) {
      glitches++;
      Serial.printf("%-4s lasted %8.2f ms -> now %-4s  (GLITCH)\n",
                    levelName(endedLevel), durMs, levelName(curLevel));
    } else {
      if (endedLevel) highStats.add(durMs); else lowStats.add(durMs);
      Serial.printf("%-4s lasted %8.1f ms -> now %s\n",
                    levelName(endedLevel), durMs, levelName(curLevel));
    }
  }
  lastEdgeMs = nowMs;
}

void pulseRelay() {
  printTime();
  Serial.println(">>> RELAY PULSE");
  digitalWrite(RELAY_PIN, HIGH);
  delay(RELAY_PULSE_MS);
  digitalWrite(RELAY_PIN, LOW);
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, LOW);
  pinMode(LED_PIN, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(SENSOR_PIN, INPUT_PULLUP);

  curLevel = digitalRead(SENSOR_PIN);
  digitalWrite(LED_PIN, curLevel);
  lastEdgeUs = micros();
  lastEdgeMs = millis();
  lastHeartbeatMs = millis();

  attachInterrupt(digitalPinToInterrupt(SENSOR_PIN), onEdge, CHANGE);

  Serial.println();
  Serial.println("Garage door sensor diagnostic");
  Serial.println("Commands: t = pulse relay, m = marker.  BOOT button = pulse relay");
  Serial.printf("Initial sensor level: %s\n\n", levelName(curLevel));
}

void loop() {
  // Drain captured edges
  while (true) {
    Edge e;
    bool have = false;
    portENTER_CRITICAL(&mux);
    if (tail != head) {
      e.us = buf[tail].us;
      e.level = buf[tail].level;
      tail = (tail + 1) % BUF_SIZE;
      have = true;
    }
    portEXIT_CRITICAL(&mux);
    if (!have) break;
    handleEdge(e);
  }

  unsigned long now = millis();

  // Burst finished?
  if (inBurst && now - lastEdgeMs > STEADY_MS) {
    inBurst = false;
    printSummary();
    lastHeartbeatMs = now;
  }

  // Steady-level heartbeat
  if (!inBurst && now - lastHeartbeatMs >= HEARTBEAT_MS) {
    lastHeartbeatMs = now;
    printTime();
    Serial.printf("steady %s for %.0f s\n", levelName(curLevel), (now - lastEdgeMs) / 1000.0);
  }

  // Serial commands
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 't' || c == 'T') {
      pulseRelay();
    } else if (c == 'm' || c == 'M') {
      printTime();
      Serial.println("########## MARKER ##########");
    }
  }

  // BOOT button
  if (digitalRead(BUTTON_PIN) == LOW) {
    delay(30);
    if (digitalRead(BUTTON_PIN) == LOW) {
      pulseRelay();
      while (digitalRead(BUTTON_PIN) == LOW) delay(10);
    }
  }
}
