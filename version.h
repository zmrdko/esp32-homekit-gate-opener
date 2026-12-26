// Firmware version, shown on the status page, in the log and in Apple Home
// (accessory details). Raise it with every build that goes onto the gate:
//
//   major  the wiring or the way the gate is driven changed
//   minor  a new function
//   patch  a fix or a changed setting
//
// History:
//   1.x    one relay on an open-only input
//   2.0.0  two relays: step-by-step (open/stop/close) and AUX (one wing)
//   2.1.0  one wing opens partway and is closed again; stuck-open detection
//   2.1.1  one wing opens for 10 s; version number
//   2.2.0  a partway-open wing that re-opens (photocell) goes back to its partway position, not fully open
//   2.3.0  "One wing gate": a garage door tile for one wing (shows in CarPlay), next to the switch
//   2.3.1  one wing opens for 6 s; a movement right after another one is timed from its own start

#pragma once

#define FW_VERSION "2.3.1"
