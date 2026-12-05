// Extra tile in Apple Home: a momentary switch that opens one wing of the
// gate and switches itself off again.

#pragma once

#define TILE_BACK_MS 1000   // the tile shows "on" for this long

struct GateTile : Service::Switch {
  SpanCharacteristic *on;
  GarageDoor *door;
  bool active = false;
  unsigned long startTime = 0;

  GateTile(GarageDoor *door, const char *label) : Service::Switch() {
    this->door = door;
    new Characteristic::Name(label);
    new Characteristic::ConfiguredName(label);
    on = new Characteristic::On(false);
  }

  boolean update() {
    if (!on->getNewVal() || active) return true;
    door->requestOneWing();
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
