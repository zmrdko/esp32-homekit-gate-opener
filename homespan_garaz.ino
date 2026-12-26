#include "HomeSpan.h"
#include "SpanRollback.h"   // new OTA sketches stay "unverified" until markSketchOK() is called
#include "version.h"
#include "diag.h"

#define WATCHDOG_SECONDS 20  // reboot if HomeSpan polling stalls for this long

// Pin definitions
#define STATUS_LED_PIN       2    // On-board LED (status)
#define CONTROL_BUTTON_PIN   0    // On-board BOOT button (config)
#define RELAY_PIN           27    // Relay 1: STEP BY STEP input (terminal 15)
#define RELAY2_PIN          26    // Relay 2: AUX input (terminal 16), partial open = one wing
#define SENSOR_PIN          25    // Gate status signal


// HomeKit CurrentDoorState / TargetDoorState values
enum { DOOR_OPEN = 0, DOOR_CLOSED = 1, DOOR_OPENING = 2, DOOR_CLOSING = 3, DOOR_STOPPED = 4 };
enum { TARGET_OPEN = 0, TARGET_CLOSED = 1 };

static const char *doorStateName(int state) {
  switch (state) {
    case DOOR_OPEN:    return "OPEN";
    case DOOR_CLOSED:  return "CLOSED";
    case DOOR_OPENING: return "OPENING";
    case DOOR_CLOSING: return "CLOSING";
    case DOOR_STOPPED: return "STOPPED";
  }
  return "?";
}

// Names as shown in the activity list of the web page
static const char *doorStateLabel(int state) {
  switch (state) {
    case DOOR_OPEN:    return "Open";
    case DOOR_CLOSED:  return "Closed";
    case DOOR_OPENING: return "Opening";
    case DOOR_CLOSING: return "Closing";
    case DOOR_STOPPED: return "Stopped";
  }
  return "?";
}

#include "door.h"
#include "tiles.h"

GarageDoor *garageDoor = nullptr;

// Door fields of the status JSON used by the web page
void doorStatusJson(String &out) {
  if (!garageDoor) return;
  unsigned long now = millis();
  char buf[400];
  // Travel times: measured on this gate once available, defaults until then
  snprintf(buf, sizeof(buf),
           "\"state\":\"%s\",\"target\":\"%s\",\"stateAge\":%.1f,\"relayAge\":%.1f,"
           "\"tOpen\":%.1f,\"tClose\":%.1f,\"tAuto\":%.1f,\"tAutoPulse\":%.1f,\"pos\":%.2f,\"to\":%.2f,\"need\":%.1f,\"wing\":%d,\"warn\":\"%s\"",
           doorStateName(garageDoor->shownState),
           garageDoor->shownTarget == TARGET_OPEN ? "OPEN" : "CLOSED",
           (now - garageDoor->stateSince) / 1000.0,
           -1.0,   // a pulse no longer restarts the auto-close timer
           statsTravel(0, GATE_OPEN_SECONDS), statsTravel(1, GATE_CLOSE_SECONDS),
           garageDoor->pausing() ? (float)WING_PAUSE_SECONDS : GATE_AUTOCLOSE_SECONDS, GATE_AUTOCLOSE_PULSE_S,
           garageDoor->pos, garageDoor->moveTarget(),
           garageDoor->moveSeconds(statsTravel(0, GATE_OPEN_SECONDS), statsTravel(1, GATE_CLOSE_SECONDS)),
           garageDoor->oneWing ? 1 : 0,
           garageDoor->warningText());
  out += buf;
}

void onNetworkConnected(int count) {
  diagStartServer();

  // The sketch booted, ran its setup and reached the network, so it can
  // receive another OTA update: accept it. A sketch uploaded over the air
  // that crashes or hangs before this point is rolled back to the previous
  // one on the next reboot.
  if (count == 1) {
    homeSpan.markSketchOK();
    diagLog("Sketch marked OK (no rollback)");
  }
}

void onHomeSpanStatus(HS_STATUS status) {
  diagLog("HomeSpan status: %s", homeSpan.statusString(status));
}

void onControllersChanged() {
  diagLog("HomeKit controller list changed");
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println("\n\n");
  Serial.println("*******************************************");
  Serial.println("HomeSpan Garage Door Opener");
  Serial.println("*******************************************");

  // Stored log and history: load them and record this restart
  diagStorageBegin();

  // Configure HomeSpan with minimal settings
  homeSpan.setStatusPin(STATUS_LED_PIN);
  homeSpan.setControlPin(CONTROL_BUTTON_PIN);

  // Over-the-air updates. The password is "homespan-ota" until you change it
  // by typing O in the Serial Monitor (it is then stored on the device).
  homeSpan.enableOTA();

  // Reboot automatically if the sketch hangs. Together with the rollback
  // above, a hanging OTA upload reverts to the previous sketch by itself.
  homeSpan.enableWatchdog(WATCHDOG_SECONDS);

  // Start the diagnostics web page once the network is up
  homeSpan.setConnectionCallback(onNetworkConnected);

  // Record HomeSpan's own events in the diagnostics log
  homeSpan.setStatusCallback(onHomeSpanStatus);
  homeSpan.setControllerCallback(onControllersChanged);

  // Begin HomeSpan
  homeSpan.begin(Category::GarageDoorOpeners, "Nice Garage Door Opener", "MyGarage2");

  // Define the accessory
  new SpanAccessory();
    new Service::AccessoryInformation();
      new Characteristic::Name("Garage Door");
      new Characteristic::Manufacturer("HomeSpan");
      new Characteristic::SerialNumber("GDO-234567");
      new Characteristic::Model("ESP32-GDO");
      new Characteristic::FirmwareRevision(FW_VERSION);
      new Characteristic::Identify();

    // Add the garage door service
    garageDoor = new GarageDoor(RELAY_PIN, RELAY2_PIN, SENSOR_PIN);

    // Extra tiles for one wing: the switch (kept first, so it stays the
    // tile it was) and a garage door tile, which also shows up in CarPlay
    new GateTile(garageDoor, "One wing");
    new WingDoor(garageDoor, "One wing gate");

  // Sensor diagnostics (pin is configured by GarageDoor above)
  diagDoorJsonFn = doorStatusJson;
  diagLog("Firmware " FW_VERSION ", built " __DATE__ " " __TIME__);
  diagBegin(SENSOR_PIN);

  Serial.println("\nGarage Door Opener ready!");
}

void loop() {
  homeSpan.poll();
  diagLoop();
}
