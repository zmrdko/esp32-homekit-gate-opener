// Extra tiles in Apple Home: momentary switches that trigger one action of
// the gate and switch themselves off again.

#pragma once

#define TILE_BACK_MS 1000   // the tile shows "on" for this long

enum { TILE_STOP = 0, TILE_ONE_WING = 1 };

struct GateTile : Service::Switch {
  SpanCharacteristic *on;
  GarageDoor *door;
  int action;
  bool active = false;
  unsigned long startTime = 0;

  GateTile(GarageDoor *door, int action, const char *label) : Service::Switch() {
    this->door = door;
    this->action = action;
    new Characteristic::Name(label);
    new Characteristic::ConfiguredName(label);
    on = new Characteristic::On(false);
  }

  boolean update() {
    if (!on->getNewVal() || active) return true;
    if (action == TILE_STOP) door->requestStop();
    else door->requestOneWing();
    active = true;
    startTime = millis();
    return true;
  }

  void loop() {
    if (active && millis() - startTime >= TILE_BACK_MS) {
      active = false;
      on->setVal(false);
    }
  }
};
