// Measuring build only: a switch tile in Apple Home that sends one pulse to a
// relay and switches itself off again. Used to find out what the gate does
// with a pulse on each controller input, in every state. Every press is
// written to the diagnostics log together with the gate state at that moment.

#pragma once

#define TEST_SWITCH_BACK_MS 1000   // the tile shows "on" for this long

struct TestPulse : Service::Switch {
  SpanCharacteristic *on;
  GarageDoor *door;
  int pin;
  const char *label;
  bool viaDoor;                    // true: the door's own relay, pulsed through the door logic

  bool active = false;
  bool pinHigh = false;
  unsigned long startTime = 0;

  TestPulse(GarageDoor *door, int pin, const char *label, bool viaDoor) : Service::Switch() {
    this->door = door;
    this->pin = pin;
    this->label = label;
    this->viaDoor = viaDoor;

    if (!viaDoor) {
      pinMode(pin, OUTPUT);
      digitalWrite(pin, LOW);
    }

    new Characteristic::Name(label);
    new Characteristic::ConfiguredName(label);
    on = new Characteristic::On(false);
  }

  boolean update() {
    if (!on->getNewVal() || active) return true;

    diagLog(">>> TEST PULSE: %s (GPIO %d) - gate %s, signal %s", label, pin,
            doorStateName(door->currentDoorState->getVal()), door->level == HIGH ? "HIGH" : "LOW");
    diagEvent("Test pulse", label);

    if (viaDoor) {
      door->pulseRelay();
    } else {
      digitalWrite(pin, HIGH);
      pinHigh = true;
      door->notePulse();
    }
    active = true;
    startTime = millis();
    return true;
  }

  void loop() {
    if (!active) return;
    unsigned long elapsed = millis() - startTime;
    if (pinHigh && elapsed >= RELAY_PULSE_MS) {
      digitalWrite(pin, LOW);
      pinHigh = false;
    }
    if (elapsed >= TEST_SWITCH_BACK_MS) {
      active = false;
      on->setVal(false);
    }
  }
};
