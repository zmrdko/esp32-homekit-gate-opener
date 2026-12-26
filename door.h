// Door logic, designed from the measured gate signal and controller behaviour.
//
// Gate status signal, as measured on this gate:
//   steady HIGH           = closed (or the controller is in stand-by, see below)
//   steady LOW            = open, or stopped partway
//   419 ms per level      = opening
//   210 ms per level      = closing
//   other pulse lengths   = start-up / reversal pulses, they prove nothing
//
// Relay 1 drives the STEP BY STEP input. Measured:
//   closed  + pulse -> opens          opening + pulse -> stops
//   open    + pulse -> closes         closing + pulse -> stops
//   stopped + pulse -> moves in the direction opposite to the last movement
// Relay 2 drives the AUX input (partial open type 1): from fully closed it
// opens one wing; in any other state it acts like STEP BY STEP.
//
// A stopped gate does not close by itself, and about a minute after the last
// movement the controller switches the signal off ("everything in stand-by"):
// it then reads steady HIGH although the gate is not closed. So "closed" is
// only believed after real closing pulses.

#pragma once

#include <Preferences.h>

#define DEBOUNCE_MS        50   // levels shorter than this are noise
#define OPEN_PULSE_MS     419   // pulse length while opening
#define CLOSE_PULSE_MS    210   // pulse length while closing
#define PULSE_TOL_MS       20   // accepted deviation from those lengths
#define STEADY_MS        1500   // no edge for this long = gate is at rest (longest real gap seen: 930 ms)
#define COMMAND_GRACE_MS 5000   // time the gate gets to react to a pulse
#define SETTLE_MS         400   // pause after the gate reacted, before the next pulse
#define MAX_GOAL_PULSES     4   // most pulses one request may need (stopped: move, stop, move back)
#define RELAY_PULSE_MS    200
#define SOURCE_WINDOW_MS 15000  // a movement this soon after a relay pulse was caused by that pulse
#define STUCK_OPEN_MS   300000  // open this long = warning (auto-close is ~40 s)
#define AUTO_CLOSE_STOPPED_MS 300000  // stopped partway this long = this device closes the gate
#define AUTO_CLOSE_WARN_MS     60000  // still stopped this long after that = warning
#define REMOTE_OPEN_PULSES  3   // opening pulses needed to believe an opening nobody here asked for
#define LOW_TRUST_MS     5000   // steady LOW for this long on a "closed" gate = it is open after all
#define FULL_OPEN_POS    0.85f  // an opening that got this far counts as fully open
#define AUTOCLOSE_MIN_S    30   // closing after at least this long open = the gate's own timer

// "One wing" from Apple Home: the leaf is stopped after this many seconds of
// opening, which is enough to walk through and keeps it away from its open
// stop (where it sometimes jams). 0 = open the leaf all the way and leave
// the closing to the gate's own timer.
#define WING_OPEN_SECONDS   6
#define WING_PAUSE_SECONDS 40   // a leaf stopped like that is closed again after this long
// When such a leaf is closing and the photocell trips, the controller would
// open it all the way. It is stopped where it stood during the pause instead,
// and the pause starts again. How far it had closed is estimated from the
// time: closing from the pause position takes WING_CLOSE_SECONDS (measured
// with a 10 s opening: 23.6 to 25.7 s, with a 15 s opening: 31 s; the value
// for 6 s is extrapolated from those and refined from real closings while
// the device runs). The stop is never sent before WING_RESTOP_MS of re-opening,
// because the controller's own 1 s reversal after a jam must not be met
// with a pulse.
#define WING_CLOSE_SECONDS 20.0
#define WING_RESTOP_MS   1200
// Measured delays: a reversal is recognised this long after the closing
// really ended / after the opening really began, and a stop pulse takes
// this long to act.
#define REVERSE_LAG_S    1.4f
#define OPEN_LEAD_S      0.84f
#define STOP_LAG_S       0.9f

// A closing that ends with the "closed" signal after less than this share of
// its expected time did not close the gate: the controller gave up.
#define JAM_CLOSE_SHARE  0.4f
#define JAM_MIN_EXPECT_S  15    // ...judged only when the closing should have taken at least this long
#define EARLY_STOP_S        6   // a stop this soon into a closing nobody here touched: remote or obstacle

// Warnings: shown on the web page and as "obstruction detected" in Apple Home
enum { WARN_NONE = 0, WARN_REVERSED = 1, WARN_STUCK_OPEN = 2, WARN_JAMMED = 3 };

// What a request is trying to reach
enum { GOAL_NONE = 0, GOAL_OPEN = 1, GOAL_CLOSE = 2, GOAL_STOP = 3 };

// Typical durations measured on this gate, first to last signal edge. Used
// for the position estimate and, until measured values exist, the web page.
#define GATE_OPEN_SECONDS        21.5   // full opening
#define GATE_WING_SECONDS        19.6   // opening of one wing
#define GATE_CLOSE_SECONDS       37.5   // full closing
#define GATE_AUTOCLOSE_SECONDS   37.2   // reported open -> starts closing

// Closing from a partly open position takes far longer than its share of a
// full closing. Measured after openings of 1.6 / 2.0 / 4.6 s: closing took
// 13.5 / 17 / 29 s, against 37.5 s from fully open (21.5 s of opening).
// That follows full * (1 - exp(-position * CLOSE_PART_RATE)) closely.
#define CLOSE_PART_RATE   6.5f
#define GATE_AUTOCLOSE_PULSE_S   37.2   // kept for the web page

struct GarageDoor : Service::GarageDoorOpener {
  SpanCharacteristic *currentDoorState;
  SpanCharacteristic *targetDoorState;
  SpanCharacteristic *obstructionDetected;

  // Second tile ("One wing", see tiles.h). An opening of one wing started
  // from this device is reported there and this tile stays "closed"; every
  // other movement is reported here and that tile stays "closed".
  SpanCharacteristic *wingCurrent = nullptr;
  SpanCharacteristic *wingTarget = nullptr;
  SpanCharacteristic *wingObstruction = nullptr;
  int shownState = DOOR_CLOSED;      // what the gate is shown as doing, on whichever tile
  int shownTarget = TARGET_CLOSED;

  int relayPin;                  // STEP BY STEP
  int auxPin;                    // AUX: one wing
  int sensorPin;

  // Debounced sensor signal
  int rawLevel;                  // last raw reading
  unsigned long rawChangeTime;   // when the raw reading last changed
  int level;                     // debounced level
  unsigned long lastEdgeTime;    // when the debounced level last changed
  unsigned long burstStart = 0;  // first edge after the last rest
  bool restDeclared = false;     // a movement just came to rest: the next edge starts a new burst

  // Pulse classification
  int lastClass = -1;            // DOOR_OPENING / DOOR_CLOSING of the last pulse, -1 = neither
  int classCount = 0;            // consecutive pulses of lastClass
  bool standbyNoted = false;

  // Relays
  bool relayOn = false;
  bool auxOn = false;
  bool relayEver = false;
  unsigned long relayOnTime = 0; // last pulse on either relay

  // What the gate is really doing, as far as the signal tells
  int sensed;
  unsigned long sensedSince = 0;     // start of the current state (movement: its first edge)
  unsigned long sensedChangedAt = 0; // when the state was recognised
  float pos = 0;                     // position at the start of the current state, 0 closed .. 1 open
  bool fullTravel = false;           // the current movement started from an end position
  bool oneWing = false;              // the gate was opened with one wing only
  bool autoCloseTried = false;       // the automatic close was already sent for this stop
  bool autoClosing = false;          // the request being carried out is that automatic close
  bool wingClosing = false;          // ...and it closes a leaf that was opened partway on purpose
  bool wingTimed = false;            // the one-wing opening in progress is stopped after WING_OPEN_SECONDS
  bool wingPause = false;            // the leaf stands partway on purpose and is closed after the pause
  int openedFrom = DOOR_CLOSED;      // state before the current/last opening
  bool closeJudged = false;          // the closing in progress started from a well-known position
  bool wingSession = false;          // one wing was opened partway from here and has not been closed since
  bool wingRestop = false;           // that leaf is re-opening by itself and will be stopped
  bool wingHeld = false;             // the stop in progress is such a stop
  float wingPos = 0;                 // where the leaf stood during the pause
  float wingCloseS = WING_CLOSE_SECONDS;  // closing time from there
  bool wingCloseFull = false;        // the closing in progress started there
  float moveLead = 0;                // the opening in progress began this long before it was recognised
  int lastDir = DOOR_OPENING;        // direction of the last movement: the next pulse reverses it

  // Request being carried out: pulses are sent one at a time, each followed
  // by a look at what the gate does, until it does what was asked.
  int goal = GOAL_NONE;
  bool goalAux = false;          // first pulse goes to the AUX relay
  bool waiting = false;          // a pulse was sent, watching for the reaction
  bool pendingStop = false;      // tapped again before the gate reacted: stop it once it moves
  bool pendingAux = false;
  int goalPulses = 0;
  int sensedAtPulse = 0;
  unsigned long goalPulseTime = 0;

  unsigned long stateSince = 0;  // when the state shown in Apple Home was entered (for the web page)
  int warning = WARN_NONE;

  Preferences prefs;
  int savedRest = -1;

  const char *warningText() {
    switch (warning) {
      case WARN_REVERSED:   return "Reversed while opening - possible obstruction";
      case WARN_JAMMED:     return "Stuck open - closing failed, free the wing by hand";
      case WARN_STUCK_OPEN: return sensed == DOOR_STOPPED ? "Stopped partway for a long time"
                                                          : "Open much longer than usual - check the photocell";
    }
    return "";
  }

  void setWarning(int kind, const char *title, const char *detail) {
    warning = kind;   // publish() raises "obstruction detected"
    diagLog("WARNING: %s (%s)", title, detail);
    diagEvent(title, detail);
  }

  void clearWarning() {
    if (warning == WARN_NONE) return;
    warning = WARN_NONE;
    diagLog("Warning cleared");
  }

  GarageDoor(int relayPin, int auxPin, int sensorPin) : Service::GarageDoorOpener() {
    this->relayPin = relayPin;
    this->auxPin = auxPin;
    this->sensorPin = sensorPin;

    pinMode(relayPin, OUTPUT);
    digitalWrite(relayPin, LOW);
    pinMode(auxPin, OUTPUT);
    digitalWrite(auxPin, LOW);
    pinMode(sensorPin, INPUT_PULLUP);

    level = rawLevel = digitalRead(sensorPin);
    rawChangeTime = lastEdgeTime = millis();

    // Start from what the sensor shows, except that a gate last seen stopped
    // is still stopped: its signal reads "closed" once the controller sleeps.
    prefs.begin("gate", false);
    savedRest = prefs.getUChar("rest", 255);
    bool wasStopped = savedRest == DOOR_STOPPED;
    if (wasStopped) {
      sensed = DOOR_STOPPED;
      pos = prefs.getUChar("pos", 50) / 100.0f;
    } else {
      sensed = level == HIGH ? DOOR_CLOSED : DOOR_OPEN;
      pos = sensed == DOOR_OPEN ? 1 : 0;
    }

    // Travel times recorded before this logic included stopped movements
    if (!prefs.getBool("travel2", false)) {
      statsResetTravel();
      prefs.putBool("travel2", true);
    }

    new Characteristic::Name("Garage Door");
    currentDoorState = new Characteristic::CurrentDoorState(sensed);
    targetDoorState = new Characteristic::TargetDoorState(sensed == DOOR_CLOSED ? TARGET_CLOSED : TARGET_OPEN);
    obstructionDetected = new Characteristic::ObstructionDetected(false);

    shownState = sensed;
    shownTarget = sensed == DOOR_CLOSED ? TARGET_CLOSED : TARGET_OPEN;
    stateSince = sensedSince = sensedChangedAt = millis();
    diagLog("Initial state: %s (sensor %s%s)", doorStateName(sensed), level == HIGH ? "HIGH" : "LOW",
            wasStopped ? ", was stopped before the restart" : "");
    diagAmendRestart(sensed == DOOR_CLOSED ? ", gate closed" : sensed == DOOR_OPEN ? ", gate open" : ", gate stopped");
  }

  // Expected duration of a closing that starts at position "from"
  static float closeSeconds(float from, float full) {
    if (from >= 0.99f) return full;
    return full * (1 - expf(-from * CLOSE_PART_RATE));
  }

  // Expected duration of the movement shown right now, 0 when at rest
  float moveSeconds(float fullOpen, float fullClose) {
    int shown = shownState;
    if (shown == DOOR_OPENING && wingTimed && oneWing) return WING_OPEN_SECONDS + 1;   // the stop takes about 1 s
    if (shown == DOOR_OPENING) return (1 - pos) * (oneWing ? GATE_WING_SECONDS : fullOpen);
    if (shown == DOOR_OPENING && wingRestop) return (wingPos - pos) * GATE_WING_SECONDS;
    if (shown == DOOR_CLOSING && wingSession && wingPos > 0) return wingCloseS * pos / wingPos;
    if (shown == DOOR_CLOSING) return closeSeconds(pos, fullClose);
    return 0;
  }

  // Position the opening in progress is heading for
  float moveTarget() {
    if (wingTimed && oneWing) return (WING_OPEN_SECONDS + 1) / GATE_WING_SECONDS;
    if (wingRestop) return wingPos;
    return 1;
  }

  // The leaf stands partway on purpose, waiting to be closed again
  bool pausing() { return wingPause && sensed == DOOR_STOPPED && goal == GOAL_NONE; }

  static bool moving(int state) { return state == DOOR_OPENING || state == DOOR_CLOSING; }

  // DOOR_OPENING, DOOR_CLOSING, or -1 for a pulse that matches neither pattern
  static int classify(unsigned long ms) {
    if (labs((long)ms - OPEN_PULSE_MS) <= PULSE_TOL_MS) return DOOR_OPENING;
    if (labs((long)ms - CLOSE_PULSE_MS) <= PULSE_TOL_MS) return DOOR_CLOSING;
    return -1;
  }

  // This device sent a pulse a short while ago
  bool ownRecent() {
    return relayEver && millis() - relayOnTime < SOURCE_WINDOW_MS;
  }

  // This device sent a pulse during the current movement
  bool ownPulseInMove() {
    return relayEver && (long)(relayOnTime - sensedSince) > 0;
  }

  // ---------------------------------------------------------------- requests

  void startGoal(int g, bool aux) {
    if (g != GOAL_CLOSE) autoClosing = wingClosing = false;
    goal = g;
    goalAux = aux;
    goalPulses = 0;
    // "waiting" is kept: if a pulse was sent a moment ago, its effect is
    // observed before the next one goes out.
  }

  void endGoal() {
    if (goal != GOAL_CLOSE) autoClosing = wingClosing = false;
    goal = GOAL_NONE;
    goalAux = false;
    waiting = false;
  }

  bool goalReached() {
    switch (goal) {
      case GOAL_OPEN:  return sensed == DOOR_OPEN || sensed == DOOR_OPENING;
      case GOAL_CLOSE: return sensed == DOOR_CLOSED || sensed == DOOR_CLOSING;
      case GOAL_STOP:  return !moving(sensed);
    }
    return true;
  }

  // Request from the Home app (the garage door tile)
  boolean update() {
    if (!targetDoorState->updated()) return true;
    bool wantOpen = targetDoorState->getNewVal() == TARGET_OPEN;
    int wanted = wantOpen ? GOAL_OPEN : GOAL_CLOSE;

    // One wing is in use and shown on its own tile; this tile shows "closed"
    if (oneWing && wingCurrent) {
      if (wantOpen && goal == GOAL_OPEN && goalPulses == 0) {
        // Both tiles asked to open at once (Siri, a scene): the whole gate wins
        diagLog("HomeKit: gate and one wing requested together - opening the whole gate");
        oneWing = wingTimed = false;
        goalAux = false;
      } else {
        diagLog("HomeKit: gate tile tapped while one wing is in use - ignored, use the One wing tile");
      }
      return true;   // publish() puts the tile back
    }

    // A tap takes over from anything automatic
    autoClosing = wingClosing = false;
    wingTimed = wingPause = false;
    autoCloseTried = false;
    if (goal != GOAL_NONE && goalReached()) endGoal();
    if (goal != GOAL_NONE && goal != GOAL_STOP && goal != wanted) {
      diagLog("HomeKit: tapped before the gate reacted - will stop it as soon as it moves");
      pendingStop = true;
      pendingAux = false;
      return true;
    }

    if (goal == wanted) {
      diagLog("HomeKit: %s requested again - already working on it", wantOpen ? "open" : "close");
    } else if (sensed == (wantOpen ? DOOR_CLOSING : DOOR_OPENING)) {
      // Like the step-by-step button itself: a tap on a moving gate stops it
      diagLog("HomeKit: tapped while %s - stop", doorStateName(sensed));
      diagEvent("Stop requested", "Apple Home");
      startGoal(GOAL_STOP, false);
    } else if (wantOpen ? (sensed == DOOR_OPEN || sensed == DOOR_OPENING)
                        : (sensed == DOOR_CLOSED || sensed == DOOR_CLOSING)) {
      diagLog("HomeKit: %s requested, gate already %s - no pulse", wantOpen ? "open" : "close",
              doorStateName(sensed));
      if (goal != GOAL_NONE) endGoal();
    } else {
      diagLog("HomeKit: %s requested while %s", wantOpen ? "open" : "close", doorStateName(sensed));
      diagEvent(wantOpen ? "Open requested" : "Close requested",
                sensed == DOOR_STOPPED ? "Apple Home, gate was stopped" :
                "Apple Home");
      // With one wing open the step-by-step input opens the other wing, so
      // closing is first tried on the AUX input; the request is then followed
      // up pulse by pulse as usual, whatever the gate does.
      startGoal(wanted, !wantOpen && oneWing && sensed == DOOR_OPEN);
    }
    return true;
  }

  // "One wing" tile: a pulse on the AUX input. From fully closed it opens
  // one wing; in any other state the controller treats it like the
  // step-by-step input, so the tile then stops or reverses the gate.
  void requestOneWing() {
    autoClosing = wingClosing = false;
    wingTimed = wingPause = false;
    autoCloseTried = false;
    if (goal != GOAL_NONE && goalReached()) endGoal();
    if (goal != GOAL_NONE) {
      if (goal == GOAL_STOP) return;
      diagLog("HomeKit: one wing tapped before the gate reacted - will stop it as soon as it moves");
      pendingStop = true;
      pendingAux = true;
      return;
    }
    if (sensed == DOOR_CLOSED) {
      diagLog("HomeKit: one wing requested");
      diagEvent("One wing requested", "Apple Home");
      oneWing = true;
      wingTimed = WING_OPEN_SECONDS > 0;
      startGoal(GOAL_OPEN, true);
    } else if (moving(sensed)) {
      diagLog("HomeKit: one wing tapped while %s - stop", doorStateName(sensed));
      diagEvent("Stop requested", "Apple Home, One wing tile");
      startGoal(GOAL_STOP, true);
    } else {
      // At rest and not closed: the next pulse reverses the last movement
      bool open = sensed == DOOR_STOPPED && lastDir == DOOR_CLOSING;
      diagLog("HomeKit: one wing tapped while %s - %s", doorStateName(sensed), open ? "open" : "close");
      diagEvent(open ? "Open requested" : "Close requested", "Apple Home, One wing tile");
      startGoal(open ? GOAL_OPEN : GOAL_CLOSE, true);
    }
  }

  // "One wing" garage door tile: the same input, but the tile says what is
  // wanted, so a request that makes no sense is dropped and no pulse goes out.
  void requestWing(bool wantOpen) {
    if (goal != GOAL_NONE && goalReached()) endGoal();
    if (!oneWing && (sensed != DOOR_CLOSED || goal != GOAL_NONE)) {
      // The whole gate is in use: a pulse here would stop or close it
      diagLog("HomeKit: one wing %s requested while the whole gate is in use - ignored", wantOpen ? "open" : "close");
      return;
    }
    if (goal == (wantOpen ? GOAL_OPEN : GOAL_CLOSE)) {
      diagLog("HomeKit: one wing %s requested again - already working on it", wantOpen ? "open" : "close");
      return;
    }
    if (wantOpen ? (sensed == DOOR_OPEN || sensed == DOOR_OPENING || pausing())
                 : (sensed == DOOR_CLOSED || sensed == DOOR_CLOSING)) {
      diagLog("HomeKit: one wing %s requested, already %s - no pulse", wantOpen ? "open" : "close",
              doorStateName(shownState));
      return;
    }
    requestOneWing();
  }

  // Sends the next pulse of a request, or ends it
  void runGoal(unsigned long now) {
    if (goal == GOAL_NONE) return;

    if (waiting) {
      if (sensed != sensedAtPulse) {
        if (now - sensedChangedAt >= SETTLE_MS) waiting = false;   // reacted: look again below
        else return;
      } else if (now - goalPulseTime >= COMMAND_GRACE_MS) {
        // No second try: the gate may just be slow, and another pulse on
        // the step-by-step input would then stop it.
        diagLog("Gate did NOT react within %d s - request dropped", COMMAND_GRACE_MS / 1000);
        diagEvent("Gate did not respond", goal == GOAL_OPEN ? "open requested" :
                                           goal == GOAL_CLOSE ? "close requested" : "stop requested");
        if (sensed == DOOR_CLOSED) oneWing = wingTimed = false;
        pendingStop = false;
        endGoal();
        return;
      } else {
        return;
      }
    }

    if (goalReached()) {
      endGoal();
      if (pendingStop) {
        pendingStop = false;
        if (moving(sensed)) {
          diagLog("Gate is %s - sending the stop that was tapped earlier", doorStateName(sensed));
          diagEvent("Stop requested", "Apple Home");
          startGoal(GOAL_STOP, pendingAux);
        }
      }
      return;
    }
    if (goalPulses >= MAX_GOAL_PULSES) {
      pendingStop = false;
      diagLog("Request not fulfilled after %d pulses - dropped", goalPulses);
      diagEvent("Gate did not respond", "gave up after several pulses");
      endGoal();
      return;
    }
    if (relayOn || auxOn) return;

    pulse(goalAux && goalPulses == 0);
    goalPulses++;
    goalPulseTime = now;
    sensedAtPulse = sensed;
    waiting = true;
  }

  // ------------------------------------------------------------------- loop

  void loop() {
    unsigned long now = millis();

    // End the relay pulses
    if (relayOn && now - relayOnTime >= RELAY_PULSE_MS) {
      digitalWrite(relayPin, LOW);
      relayOn = false;
    }
    if (auxOn && now - relayOnTime >= RELAY_PULSE_MS) {
      digitalWrite(auxPin, LOW);
      auxOn = false;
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

    // No edges for a while: the gate is at rest
    if (now - lastEdgeTime > STEADY_MS) {
      lastClass = -1;
      classCount = 0;
      handleRest(now);
    }

    runGoal(millis());

    // Not closed for far longer than the gate's auto-close time: a blocked
    // photocell keeps it open, and a stopped gate never closes by itself.
    // A stopped gate is closed from here once; the warning follows if that
    // did not help.
    long resting = (long)(millis() - sensedChangedAt);

    // One wing opened from here: far enough for walking through
    if (wingTimed && oneWing && sensed == DOOR_OPENING && goal == GOAL_NONE &&
        millis() - sensedSince >= WING_OPEN_SECONDS * 1000UL) {
      wingTimed = false;
      wingPause = true;
      wingSession = true;
      diagLog("One wing open for %d s - stopping it there", WING_OPEN_SECONDS);
      startGoal(GOAL_STOP, true);
    }
    // The leaf was closing and the controller turned it around (photocell):
    // let it open back to where it stood during the pause, stop it there
    // and start the pause again
    if (wingRestop && sensed == DOOR_OPENING && millis() - lastEdgeTime < 600) {
      float needS = (wingPos - pos) * GATE_WING_SECONDS - OPEN_LEAD_S - STOP_LAG_S;
      unsigned long waitMs = needS * 1000 > WING_RESTOP_MS ? (unsigned long)(needS * 1000) : WING_RESTOP_MS;
      if (millis() - sensedSince >= waitMs) {
        wingRestop = false;
        wingPause = wingHeld = true;
        diagLog("One wing re-opened from %d%% back to its %d%% - stopping it there", (int)(pos * 100),
                (int)(wingPos * 100));
        startGoal(GOAL_STOP, true);
      }
    }
    // ...and after the pause it is closed again
    if (pausing() && resting > WING_PAUSE_SECONDS * 1000L) {
      wingPause = false;
      autoClosing = wingClosing = true;
      diagLog("One wing was open for %d s - closing it", WING_PAUSE_SECONDS);
      diagEvent("Closing automatically", "one wing, pause is over");
      startGoal(GOAL_CLOSE, true);
    }

    // A jammed gate is not pulsed from here: it has to be freed by hand
    if (sensed == DOOR_STOPPED && !autoCloseTried && goal == GOAL_NONE && warning != WARN_JAMMED &&
        !wingPause && resting > (long)AUTO_CLOSE_STOPPED_MS) {
      autoCloseTried = true;
      autoClosing = true;
      diagLog("Stopped for %d min - closing automatically", AUTO_CLOSE_STOPPED_MS / 60000);
      diagEvent("Closing automatically", "was stopped for 5 minutes");
      startGoal(GOAL_CLOSE, false);
    }
    if (warning == WARN_NONE) {
      if (sensed == DOOR_STOPPED && resting > (long)(AUTO_CLOSE_STOPPED_MS + AUTO_CLOSE_WARN_MS)) {
        setWarning(WARN_STUCK_OPEN, "Still open", "stopped partway, did not close");
      } else if (sensed == DOOR_OPEN && resting > (long)STUCK_OPEN_MS) {
        setWarning(WARN_STUCK_OPEN, "Still open", "photocell blocked or held open?");
      }
    }

    publish();
  }

  // Shows the state in Apple Home. While a request is being carried out the
  // tile shows where the gate is heading; otherwise what the gate is doing.
  void publish() {
    int shown = sensed;
    if (goal == GOAL_OPEN && sensed != DOOR_OPEN) shown = DOOR_OPENING;
    if (goal == GOAL_CLOSE && sensed != DOOR_CLOSED) shown = DOOR_CLOSING;
    // A leaf opened partway on purpose is simply "open"
    if (pausing()) shown = DOOR_OPEN;

    if (shownState != shown) {
      shownState = shown;
      stateSince = millis();
    }
    // A stopped gate shows the target its last movement had, so the next tap
    // asks for the opposite - which is what the next pulse does anyway.
    int target = (shown == DOOR_CLOSED || shown == DOOR_CLOSING) ? TARGET_CLOSED : TARGET_OPEN;
    if (shown == DOOR_STOPPED) target = lastDir == DOOR_CLOSING ? TARGET_CLOSED : TARGET_OPEN;

    // The Home app has no wording for a stopped door and shows it as open,
    // so a gate standing partway is flagged as "obstructed", like a warning.
    bool obstructed = warning != WARN_NONE || shown == DOOR_STOPPED;
    shownTarget = target;

    // The tile that owns the movement shows it, the other one shows "closed"
    bool onWing = oneWing && wingCurrent;
    show(currentDoorState, onWing ? DOOR_CLOSED : shown);
    show(obstructionDetected, onWing ? 0 : obstructed);
    show(targetDoorState, onWing ? TARGET_CLOSED : target);
    show(wingCurrent, onWing ? shown : DOOR_CLOSED);
    show(wingObstruction, onWing ? obstructed : 0);
    show(wingTarget, onWing ? target : TARGET_CLOSED);
  }

  static void show(SpanCharacteristic *c, int value) {
    if (c && c->getVal() != value) c->setVal(value);
  }

  // The signal has been steady for STEADY_MS
  void handleRest(unsigned long now) {
    if (level == LOW) {
      if (sensed == DOOR_OPENING) {
        float moved = (lastEdgeTime - sensedSince) / 1000.0f;
        float reached = pos + moved / (oneWing ? GATE_WING_SECONDS : GATE_OPEN_SECONDS);
        bool own = ownPulseInMove();
        if (reached < (own ? 0.97f : FULL_OPEN_POS)) {
          setSensed(DOOR_STOPPED, wingPause && wingHeld ? "one wing, kept from opening all the way" :
                                  wingPause ? "one wing, far enough to walk through" :
                                  own ? "by Apple Home, while opening" : "by remote control, while opening");
        } else {
          setSensed(DOOR_OPEN, oneWing ? "one wing" : "steady LOW");
        }
      } else if (sensed == DOOR_CLOSING) {
        // Closing never ends with the "open" signal unless the gate was stopped
        float moved = (lastEdgeTime - sensedSince) / 1000.0f;
        setSensed(DOOR_STOPPED, ownPulseInMove() ? "by Apple Home, while closing" :
                                moved < EARLY_STOP_S ? "right after starting to close, remote or obstacle" :
                                "by remote control, while closing");
      } else if (sensed == DOOR_CLOSED && now - lastEdgeTime > LOW_TRUST_MS) {
        setSensed(DOOR_OPEN, "steady LOW, no opening pulses seen");
      }
    } else {
      if (sensed == DOOR_CLOSING) {
        // The signal also goes off when the controller gives up on a closing
        float moved = (lastEdgeTime - sensedSince) / 1000.0f;
        float expected = closeSeconds(pos, GATE_CLOSE_SECONDS);
        if (closeJudged && expected >= JAM_MIN_EXPECT_S && moved < expected * JAM_CLOSE_SHARE) {
          setJammed("closing ended far too early");
        } else {
          setSensed(DOOR_CLOSED, "steady HIGH");
        }
      } else if (sensed == DOOR_OPENING && openedFrom != DOOR_CLOSED) {
        // A closing that turned into a second of opening and then "signal
        // off": the controller met an obstacle twice and gave up (manual 3.1)
        setJammed("closing failed twice");
      } else if (sensed == DOOR_OPENING) {
        // Opening pulses that end in "closed": a short blip of the signal
        setSensed(DOOR_CLOSED, "signal back to HIGH after opening pulses", false);
      } else if ((sensed == DOOR_OPEN || sensed == DOOR_STOPPED) && !standbyNoted) {
        standbyNoted = true;
        diagLog("Signal off (controller stand-by), gate still %s",
                doorStateName(sensed));
      }
    }
  }

  // Called for every debounced edge; edgeTime is when the level changed
  void handleEdge(unsigned long edgeTime) {
    unsigned long interval = edgeTime - lastEdgeTime;
    lastEdgeTime = edgeTime;

    // First edge after rest: the interval is the resting time, not a pulse
    // ...also when the rest was declared a moment before this edge got
    // through the debounce: the interval is then just under STEADY_MS, and
    // without this the next movement would be timed from the start of the
    // previous one (seen: a remote opening 1.5 s after a closing counted as
    // 36.7 s long, so a gate stopped partway was shown as fully open)
    if (interval > STEADY_MS || restDeclared) {
      restDeclared = false;
      burstStart = edgeTime;
      standbyNoted = false;
      return;
    }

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
    if (pulseClass == sensed) return;

    // From rest one pulse of the expected kind is enough. An opening that
    // nobody here asked for needs more, because the controller also flashes
    // the signal briefly at other times (leaving its programming mode).
    // Changing direction, or a pulse that contradicts the resting state,
    // needs two in a row.
    int needed = 2;
    if (sensed == DOOR_CLOSED && pulseClass == DOOR_OPENING) needed = ownRecent() ? 1 : REMOTE_OPEN_PULSES;
    if (sensed == DOOR_OPEN && pulseClass == DOOR_CLOSING) needed = 1;
    if (sensed == DOOR_STOPPED) needed = 1;
    if (classCount < needed) return;

    bool own = goal != GOAL_NONE || ownRecent();
    int prev = sensed;

    if (pulseClass == DOOR_OPENING) {
      const char *detail;
      // With one wing open, a pulse opens the other wing as well (measured)
      bool secondWing = prev == DOOR_OPEN && oneWing;
      if (secondWing) oneWing = false;
      if (prev == DOOR_CLOSING) {
        // Closing straight into opening: no pulse from here does that
        own = false;
        detail = "re-opened by remote or safety sensor";
      } else if (secondWing) detail = own ? "second wing, by Apple Home" : "second wing, by remote control";
      else if (prev == DOOR_STOPPED) detail = own ? "continued by Apple Home" : "continued by remote control";
      else if (oneWing && own) detail = "one wing, by Apple Home";
      else detail = own ? "by Apple Home" : "by remote control";
      // A continued movement or a re-opening while closing (photocell, remote)
      // is not a new opening and is not counted
      bool counted = prev != DOOR_STOPPED && prev != DOOR_CLOSING && !secondWing;
      if (counted) diagLog("Source: %s (%s)", own ? "APPLE HOME" : "REMOTE", detail);
      setSensed(DOOR_OPENING, detail);
      if (secondWing) pos = 0.1f;   // the estimate follows the wing that is further from open
      if (secondWing) wingSession = false;
      if (prev == DOOR_CLOSING && wingSession && oneWing) wingRestop = true;   // see loop()
      if (counted) statsCountOpening(own ? SRC_HOME : SRC_REMOTE);
    } else if (prev == DOOR_OPENING) {
      // Opening, then closing without a stop in between: no command does
      // that; the motors reverse like this when they meet an obstacle.
      setSensed(DOOR_CLOSING, "reversed");
      setWarning(WARN_REVERSED, "Reversed while opening", "possible obstruction");
    } else {
      const char *detail;
      float restedFor = (millis() - sensedChangedAt) / 1000.0f;
      if (autoClosing) detail = wingClosing ? "automatic, one wing" : "automatic, was stopped";
      else if (own) detail = "by Apple Home";
      else if (prev == DOOR_STOPPED && lastDir == DOOR_CLOSING && restedFor >= AUTOCLOSE_MIN_S && restedFor < 50)
        detail = "by itself, second attempt";
      else if (prev == DOOR_OPEN && restedFor >= AUTOCLOSE_MIN_S) detail = "by itself, auto-close";
      else detail = "by remote control";
      setSensed(DOOR_CLOSING, detail);
    }
  }

  void setSensed(int state, const char *detail, bool historyEntry = true) {
    int prev = sensed;
    if (prev == state) return;
    unsigned long now = millis();

    // Length of the movement that just ended: up to its last edge when the
    // gate came to rest, up to now when it changed direction.
    bool cameToRest = moving(prev) && !moving(state);
    float moved = ((cameToRest ? lastEdgeTime : now) - sensedSince) / 1000.0f;
    if (moved < 0) moved = 0;

    // Position estimate
    if (prev == DOOR_OPENING) pos += (moved + moveLead) / (oneWing ? GATE_WING_SECONDS : GATE_OPEN_SECONDS);
    if (prev == DOOR_CLOSING && wingSession && wingPos > 0) {
      // A leaf opened partway: its closing time from there is known
      float closed = state == DOOR_OPENING ? moved - REVERSE_LAG_S : moved;
      if (closed > 0) pos -= wingPos * closed / wingCloseS;
    } else if (prev == DOOR_CLOSING) {
      pos *= 1 - moved / closeSeconds(pos, GATE_CLOSE_SECONDS);
    }
    if (pos > 0.97f) pos = 0.97f;
    if (pos < 0.03f) pos = 0.03f;
    if (state == DOOR_OPEN) pos = 1;
    if (state == DOOR_CLOSED) pos = 0;

    diagLog("State -> %s (%s)", doorStateName(state), detail);

    // Travel times: only undisturbed movements of both wings from one end
    // position to the other count
    if (state == DOOR_OPENING) {
      fullTravel = prev == DOOR_CLOSED && !oneWing;
    } else if (state == DOOR_CLOSING) {
      fullTravel = prev == DOOR_OPEN && !oneWing;
    } else if (fullTravel && ((state == DOOR_OPEN && prev == DOOR_OPENING) ||
                              (state == DOOR_CLOSED && prev == DOOR_CLOSING))) {
      // ...and only plausible ones: after a jam the gate "opens" in a few seconds
      int which = state == DOOR_OPEN ? 0 : 1;
      float usual = which ? GATE_CLOSE_SECONDS : GATE_OPEN_SECONDS;
      if (moved > usual * 0.88f && moved < usual * 1.15f) {
        statsRecordTravel(which, moved);
        diagLog("%s took %.1f s (typical %.1f s)", which ? "Closing" : "Opening", moved,
                statsTravel(which, moved));
      } else {
        diagLog("%s took %.1f s - not a full travel, not counted", which ? "Closing" : "Opening", moved);
      }
    }
    if (state == DOOR_OPENING) openedFrom = prev;
    if (state == DOOR_OPENING) moveLead = prev == DOOR_CLOSING ? OPEN_LEAD_S : 0;
    // One wing: remember where it stands for the pause, and learn how long
    // an undisturbed closing from there takes
    if (state == DOOR_STOPPED && wingPause && !wingHeld) wingPos = pos;
    if (state == DOOR_CLOSING) wingCloseFull = wingSession && prev == DOOR_STOPPED && fabsf(pos - wingPos) < 0.02f;
    if (state == DOOR_CLOSED && prev == DOOR_CLOSING && wingCloseFull && moved > 10 && moved < 45) {
      wingCloseS = 0.7f * wingCloseS + 0.3f * moved;
      diagLog("One wing closed in %.1f s (typical %.1f s)", moved, wingCloseS);
    }
    // Fully open, or stopped while opening: the position is known well enough
    // to tell how long the closing must take
    if (state == DOOR_CLOSING) closeJudged = prev == DOOR_OPEN || (prev == DOOR_STOPPED && lastDir == DOOR_OPENING);
    if (state != DOOR_OPENING) wingTimed = false;
    if (state != DOOR_STOPPED) wingPause = false;
    if (state != DOOR_OPENING) wingRestop = false;
    if (!moving(state)) wingHeld = false;
    if (state == DOOR_CLOSED || state == DOOR_OPEN) wingSession = false;

    if (cameToRest) restDeclared = true;
    sensed = state;
    sensedChangedAt = now;
    if (moving(state)) lastDir = state;
    // The automatic close is tried once per stop; a movement it started
    // itself does not earn another try.
    if (state == DOOR_OPEN || state == DOOR_CLOSED || (moving(state) && !autoClosing)) autoCloseTried = false;
    if (!moving(state)) autoClosing = wingClosing = false;
    // A movement that starts from rest began with the first edge of its burst
    sensedSince = (moving(state) && !moving(prev)) ? burstStart : now;

    // A warning ends when the gate is closed again; "still open" also ends
    // as soon as the gate moves.
    if (state == DOOR_CLOSED || (moving(state) && warning == WARN_STUCK_OPEN)) clearWarning();
    if (state == DOOR_CLOSED) oneWing = false;

    // Remember the resting state across restarts (see the constructor)
    if (!moving(state) && state != savedRest) {
      savedRest = state;
      prefs.putUChar("rest", state);
      if (state == DOOR_STOPPED) prefs.putUChar("pos", (uint8_t)(pos * 100));
    }

    if (historyEntry) diagEvent(doorStateLabel(state), detail);
  }

  // The controller gave up closing and the gate stands open. It cannot be
  // closed by a command (measured: the wing has to be pulled free by hand),
  // so nothing is sent; the state and the warning tell the user.
  void setJammed(const char *detail) {
    setSensed(DOOR_STOPPED, detail);
    lastDir = DOOR_CLOSING;    // the controller opens on its next command, so the tile offers "open"
    autoCloseTried = true;
    standbyNoted = true;
    setWarning(WARN_JAMMED, "Stuck open", "closing failed, free the wing by hand");
  }

  // One pulse on the STEP BY STEP relay, or on the AUX relay. Non-blocking:
  // loop() switches the relay off again, so the sensor keeps being read.
  void pulse(bool aux) {
    diagLog(">>> RELAY PULSE (%s) - gate %s", aux ? "AUX, one wing" : "step-by-step", doorStateName(sensed));
    digitalWrite(aux ? auxPin : relayPin, HIGH);
    if (aux) auxOn = true; else relayOn = true;
    relayEver = true;
    relayOnTime = millis();
  }
};
