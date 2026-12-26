// Extra tiles in Apple Home for one wing of the gate:
//   GateTile  a momentary switch that sends one pulse and switches itself
//             off again. Works from a locked phone and in automations.
//   WingDoor  a garage door tile, so one wing also appears in CarPlay and
//             shows what it is doing. Like every garage door in Apple Home
//             it needs an unlocked phone.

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

// The state of this tile is written by GarageDoor::publish()
struct WingDoor : Service::GarageDoorOpener {
  GarageDoor *door;
  SpanCharacteristic *target;

  WingDoor(GarageDoor *door, const char *label) : Service::GarageDoorOpener() {
    this->door = door;
    new Characteristic::Name(label);
    new Characteristic::ConfiguredName(label);
    door->wingCurrent = new Characteristic::CurrentDoorState(DOOR_CLOSED);
    door->wingTarget = target = new Characteristic::TargetDoorState(TARGET_CLOSED);
    door->wingObstruction = new Characteristic::ObstructionDetected(false);
  }

  boolean update() {
    if (target->updated()) door->requestWing(target->getNewVal() == TARGET_OPEN);
    return true;
  }
};
