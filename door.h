// Door logic, designed from the measured gate signal.
//
// Gate status signal, as measured on this gate:
//   steady HIGH           = closed
//   steady LOW            = open
//   419 ms per level      = opening
//   210 ms per level      = closing
//   other pulse lengths   = start-up / reversal pulses, they prove nothing
//
// The relay input can only OPEN the gate. Closing is done by the gate's own
// timer; a pulse while closing re-opens it, and a pulse while open restarts
// the auto-close timer.

#pragma once

#define DEBOUNCE_MS        50   // levels shorter than this are noise
#define OPEN_PULSE_MS     419   // pulse length while opening
#define CLOSE_PULSE_MS    210   // pulse length while closing
#define PULSE_TOL_MS       20   // accepted deviation from those lengths
#define STEADY_MS        1500   // no edge for this long = gate is at rest (longest real gap seen: 930 ms)
#define COMMAND_GRACE_MS 5000   // time the gate gets to show opening pulses after an open request
#define RELAY_PULSE_MS    200
#define SOURCE_WINDOW_MS 15000  // an opening this soon after a relay pulse was caused by that pulse
#define STUCK_OPEN_MS   300000  // open this long without a pulse from here = warning (auto-close is ~40 s)

// Warnings: shown on the web page and as "obstruction detected" in Apple Home
enum { WARN_NONE = 0, WARN_REVERSED = 1, WARN_STUCK_OPEN = 2 };

// Typical durations measured on this gate. Only used by the web page for
// its progress bar and countdown; the logic does not depend on them.
#define GATE_OPEN_SECONDS        23.0   // open request -> reported open
#define GATE_CLOSE_SECONDS       38.7   // closing reported -> reported closed
#define GATE_AUTOCLOSE_SECONDS   37.2   // reported open -> starts closing
#define GATE_AUTOCLOSE_PULSE_S   39.6   // relay pulse on an open gate -> starts closing

struct GarageDoor : Service::GarageDoorOpener {
  SpanCharacteristic *currentDoorState;
  SpanCharacteristic *targetDoorState;
  SpanCharacteristic *obstructionDetected;

  int relayPin;
  int sensorPin;

  // Debounced sensor signal
  int rawLevel;                  // last raw reading
  unsigned long rawChangeTime;   // when the raw reading last changed
  int level;                     // debounced level
  unsigned long lastEdgeTime;    // when the debounced level last changed

  // Pulse classification
  int lastClass = -1;            // DOOR_OPENING / DOOR_CLOSING of the last pulse, -1 = neither
  int classCount = 0;            // consecutive pulses of lastClass

  // Relay
  bool relayOn = false;
  bool relayEver = false;
  unsigned long relayOnTime = 0;

  // Open request: shown as OPENING at once, then verified against the sensor
  bool openCmd = false;          // an open request is inside its verification window
  unsigned long openCmdTime = 0;
  bool openPending = false;      // OPENING still has to be sent to HomeKit
  bool openVerified = false;     // real opening pulses were seen

  unsigned long stateSince = 0;  // when the current state was entered (for the web page)

  int warning = WARN_NONE;
  bool openingReal = false;      // the current OPENING was confirmed by real opening pulses
  bool fullTravel = false;       // the current movement started from a resting end position

  const char *warningText() {
    switch (warning) {
      case WARN_REVERSED:   return "Reversed while opening - possible obstruction";
      case WARN_STUCK_OPEN: return "Open much longer than usual - check the photocell";
    }
    return "";
  }

  void setWarning(int kind, const char *title, const char *detail) {
    warning = kind;
    if (!obstructionDetected->getVal()) obstructionDetected->setVal(true);
    diagLog("WARNING: %s (%s)", title, detail);
    diagEvent(title, detail);
  }

  void clearWarning() {
    if (warning == WARN_NONE) return;
    warning = WARN_NONE;
    if (obstructionDetected->getVal()) obstructionDetected->setVal(false);
    diagLog("Warning cleared");
  }

  GarageDoor(int relayPin, int sensorPin) : Service::GarageDoorOpener() {
    this->relayPin = relayPin;
    this->sensorPin = sensorPin;

    pinMode(relayPin, OUTPUT);
    digitalWrite(relayPin, LOW);
    pinMode(sensorPin, INPUT_PULLUP);

    // Start from what the sensor shows right now
    level = rawLevel = digitalRead(sensorPin);
    rawChangeTime = lastEdgeTime = millis();
    int state = restingState();

    new Characteristic::Name("Garage Door");
    currentDoorState = new Characteristic::CurrentDoorState(state);
    targetDoorState = new Characteristic::TargetDoorState(state == DOOR_OPEN ? TARGET_OPEN : TARGET_CLOSED);
    obstructionDetected = new Characteristic::ObstructionDetected(false);

    stateSince = millis();
    diagLog("Initial state: %s (sensor %s)", doorStateName(state), level == HIGH ? "HIGH" : "LOW");
    diagAmendRestart(state == DOOR_OPEN ? ", gate open" : ", gate closed");
  }

  int restingState() {
    return level == HIGH ? DOOR_CLOSED : DOOR_OPEN;
  }

  // DOOR_OPENING, DOOR_CLOSING, or -1 for a pulse that matches neither pattern
  static int classify(unsigned long ms) {
    if (labs((long)ms - OPEN_PULSE_MS) <= PULSE_TOL_MS) return DOOR_OPENING;
    if (labs((long)ms - CLOSE_PULSE_MS) <= PULSE_TOL_MS) return DOOR_CLOSING;
    return -1;
  }

  // Request from the Home app
  boolean update() {
    if (!targetDoorState->updated()) return true;

    int current = currentDoorState->getVal();
    bool wantOpen = targetDoorState->getNewVal() == TARGET_OPEN;
    const char *request = wantOpen ? "open" : "close";

    // The Home app can send the same request twice in quick succession
    bool justPulsed = relayEver && millis() - relayOnTime < COMMAND_GRACE_MS;

#ifdef MEASURING_BUILD
    // The relay is on the STEP BY STEP input now, where a pulse on a moving
    // or open gate stops or closes it. Until the new logic is written, the
    // garage door tile only opens a fully closed gate.
    if (!(wantOpen && current == DOOR_CLOSED)) {
      diagLog("HomeKit: %s tapped while %s - measuring build, no pulse", request, doorStateName(current));
      return true;
    }
#endif

    if (current == DOOR_OPEN) {
      // Any tap on an open gate keeps it open longer: a pulse restarts the
      // gate's auto-close timer. loop() puts the target back to OPEN.
      if (justPulsed) {
        diagLog("HomeKit: %s tapped while OPEN - relay was just pulsed, no second pulse", request);
      } else {
        diagLog("HomeKit: %s tapped while OPEN - pulse to restart the auto-close timer", request);
        diagEvent("Auto-close timer restarted", "tap in Apple Home");
        pulseRelay();
      }
    } else if (wantOpen) {
      if (justPulsed) {
        diagLog("HomeKit: open requested again - relay was just pulsed, no second pulse");
      } else if (current == DOOR_CLOSED || current == DOOR_CLOSING) {
        diagLog("HomeKit: open requested while %s", doorStateName(current));
        diagEvent("Open requested", current == DOOR_CLOSING ? "Apple Home, gate was closing" : "Apple Home");
        pulseRelay();
        openCmd = true;
        openCmdTime = millis();
        openPending = true;
        openVerified = false;
      } else {
        diagLog("HomeKit: open requested, gate already %s - no pulse", doorStateName(current));
      }
    } else {
      // The gate input can only open. Closing is done by the gate's own
      // timer, so there is nothing to do; loop() puts the target back.
      diagLog("HomeKit: close requested while %s - gate closes on its own timer", doorStateName(current));
    }
    return true;
  }

  void loop() {
    unsigned long now = millis();

    // End the relay pulse
    if (relayOn && now - relayOnTime >= RELAY_PULSE_MS) {
      digitalWrite(relayPin, LOW);
      relayOn = false;
    }

    // Debounce: accept a new level only after it has held for DEBOUNCE_MS
    int raw = digitalRead(sensorPin);
    if (raw != rawLevel) {
      rawLevel = raw;
      rawChangeTime = now;
    }
    if (rawLevel != level && now - rawChangeTime >= DEBOUNCE_MS) {
      level = rawLevel;
      handleEdge(rawChangeTime);
    }

    // An open request shows as OPENING straight away
    if (openPending) {
      openPending = false;
      // No history entry yet: "Open requested" is already there, and the
      // "Opening" entry is added once the gate is confirmed moving.
      setCurrent(DOOR_OPENING, "open requested, not yet verified", false);
    }

    // End of the verification window. If no real opening pulses were seen,
    // the normal logic below takes over and reports what the sensor shows:
    // CLOSED if the gate never moved, CLOSING if it is still closing.
    if (openCmd && now - openCmdTime >= COMMAND_GRACE_MS) {
      openCmd = false;
      if (!openVerified) {
        diagLog("Opening NOT verified within %d s - reporting the sensor state", COMMAND_GRACE_MS / 1000);
        diagEvent("Opening not verified", "gate did not respond");
      }
    }

    // No edges for a while: the gate is at rest
    if (!openCmd && now - lastEdgeTime > STEADY_MS) {
      lastClass = -1;
      classCount = 0;
      setCurrent(restingState(), level == HIGH ? "steady HIGH" : "steady LOW");
    }

    // Open far longer than the gate's auto-close time, with no pulse from
    // here to explain it: a blocked photocell keeps the gate from closing
    // (repeated presses on a remote would do the same).
    if (currentDoorState->getVal() == DOOR_OPEN && warning == WARN_NONE) {
      unsigned long since = stateSince;
      if (relayEver && (long)(relayOnTime - stateSince) > 0) since = relayOnTime;
      // Signed, with a fresh clock reading: "since" can be a moment later
      // than "now" when the state changed during this very pass.
      if ((long)(millis() - since) > (long)STUCK_OPEN_MS) {
        setWarning(WARN_STUCK_OPEN, "Still open", "photocell blocked or held open?");
      }
    }

    // The target shown in the Home app follows what the gate is really doing
    if (!openCmd) {
      int current = currentDoorState->getVal();
      int target = (current == DOOR_OPEN || current == DOOR_OPENING) ? TARGET_OPEN : TARGET_CLOSED;
      if (targetDoorState->getVal() != target) {
        targetDoorState->setVal(target);
        diagLog("Target -> %s (follows gate)", target == TARGET_OPEN ? "OPEN" : "CLOSED");
      }
    }
  }

  // Called for every debounced edge; edgeTime is when the level changed
  void handleEdge(unsigned long edgeTime) {
    unsigned long interval = edgeTime - lastEdgeTime;
    lastEdgeTime = edgeTime;

    // First edge after rest: the interval is the resting time, not a pulse
    if (interval > STEADY_MS) return;

    // Only pulses of the two known lengths count; anything else breaks the run
    int pulseClass = classify(interval);
    if (pulseClass < 0) {
      lastClass = -1;
      classCount = 0;
      return;
    }
    if (pulseClass == lastClass) {
      classCount++;
    } else {
      lastClass = pulseClass;
      classCount = 1;
    }

    // While an open request is being verified the state stays OPENING.
    // Closing pulses are expected for a moment when the gate reverses, so
    // only opening pulses count here; two in a row verify the request.
    if (openCmd) {
      if (!openVerified && pulseClass == DOOR_OPENING && classCount >= 2) {
        openVerified = true;
        openingReal = true;
        diagLog("Opening verified (two %d ms pulses)", OPEN_PULSE_MS);
        diagLog("Source: APPLE HOME (relay pulse %.1f s ago)", (millis() - relayOnTime) / 1000.0);
        diagEvent(doorStateLabel(DOOR_OPENING), "by Apple Home, gate confirmed moving");
        statsCountOpening(SRC_HOME);
      }
      return;
    }

    int current = currentDoorState->getVal();

    // A closed gate can only start opening and an open gate can only start
    // closing, so one matching pulse is enough there. Everything else
    // (changing direction, or a pulse that contradicts the resting state)
    // needs two matching pulses in a row.
    int expected = -1;
    if (current == DOOR_CLOSED) expected = DOOR_OPENING;
    if (current == DOOR_OPEN) expected = DOOR_CLOSING;

    if (classCount >= (pulseClass == expected ? 1 : 2)) {
      char reason[32];
      snprintf(reason, sizeof(reason), "%lu ms pulses", interval);

      if (pulseClass == DOOR_OPENING && current != DOOR_OPENING) {
        // The gate started opening outside a verification window. If this
        // device pulsed the relay shortly before, it is a late answer to
        // that; otherwise something else opened the gate: a remote control,
        // or - when it was closing - the gate's own safety sensor.
        bool reopened = current == DOOR_CLOSING;
        bool byHome = relayEver && millis() - relayOnTime < SOURCE_WINDOW_MS;
        diagLog("State -> OPENING (%s)", reason);
        if (byHome) {
          diagLog("Source: APPLE HOME (relay pulse %.1f s ago, late response)", (millis() - relayOnTime) / 1000.0);
          setCurrent(DOOR_OPENING, "by Apple Home", true, false);
        } else {
          diagLog("Source: REMOTE - gate %s without a relay pulse from this device",
                  reopened ? "re-opened" : "opened");
          setCurrent(DOOR_OPENING, reopened ? "re-opened by remote or safety sensor" : "by remote control",
                     true, false);
        }
        openingReal = true;
        statsCountOpening(byHome ? SRC_HOME : SRC_REMOTE);
      } else if (pulseClass == DOOR_CLOSING && current == DOOR_OPENING && openingReal) {
        // The gate was really opening and now closes without having been
        // open: the motors reverse like this when they meet an obstacle.
        setCurrent(DOOR_CLOSING, reason);
        setWarning(WARN_REVERSED, "Reversed while opening", "possible obstruction");
      } else {
        setCurrent(pulseClass, reason);
      }
    }
  }

  void setCurrent(int state, const char *reason, bool historyEntry = true, bool logLine = true) {
    int prev = currentDoorState->getVal();
    if (prev == state) return;
    float seconds = (millis() - stateSince) / 1000.0;
    currentDoorState->setVal(state);
    stateSince = millis();
    if (logLine) diagLog("State -> %s (%s)", doorStateName(state), reason);

    // Travel times: only movements from one end position to the other count
    if (state == DOOR_OPENING) {
      fullTravel = prev == DOOR_CLOSED;
    } else if (state == DOOR_CLOSING) {
      fullTravel = prev == DOOR_OPEN;
    } else if (fullTravel && ((state == DOOR_OPEN && prev == DOOR_OPENING) ||
                              (state == DOOR_CLOSED && prev == DOOR_CLOSING))) {
      int which = state == DOOR_OPEN ? 0 : 1;
      statsRecordTravel(which, seconds);
      diagLog("%s took %.1f s (typical %.1f s)", which ? "Closing" : "Opening", seconds,
              statsTravel(which, seconds));
    }
    if (state != DOOR_OPENING) openingReal = false;

    // A warning ends when the gate is closed again; "still open" also ends
    // as soon as the gate starts to close.
    if (state == DOOR_CLOSED || (state == DOOR_CLOSING && warning == WARN_STUCK_OPEN)) clearWarning();
    if (historyEntry) diagEvent(doorStateLabel(state), reason);
  }

  // A pulse sent from this device on another relay: counts as "from here"
  // for source detection and for the still-open warning.
  void notePulse() {
    relayEver = true;
    relayOnTime = millis();
  }

  void pulseRelay() {
    // Non-blocking: loop() switches the relay off again, so the sensor keeps
    // being read while the relay is on.
    diagLog(">>> RELAY PULSE");
    digitalWrite(relayPin, HIGH);
    relayOn = true;
    relayEver = true;
    relayOnTime = millis();
  }
};
