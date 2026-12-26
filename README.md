# ESP32 HomeKit Gate Opener

A HomeKit garage door accessory for a motorised gate, built on an ESP32 with
[HomeSpan](https://github.com/HomeSpan/HomeSpan). It opens, stops and closes the gate
from Apple Home, opens a single wing for pedestrians, reports what the gate is really
doing by reading the controller's status signal, and serves a status page with a usage
dashboard, history and diagnostics.

It was written for a swing gate with a
[Nice Moon MC424](https://www.niceforyou.com/sites/default/files/upload/manuals/ist280r01.4858.pdf)
control unit, driven through its **step-by-step** input (open / stop / close on
successive pulses) and its AUX input (one wing). The logic is built on timings and
behaviour measured on that gate. Other gates will need the pulse lengths adjusted; see
[How it works](docs/how-it-works.md).

<p>
  <img src="docs/images/status.jpg" alt="Status page: gate opening, signal, Wi-Fi, uptime and memory" width="260">
  <img src="docs/images/dashboard.jpg" alt="Openings dashboard and gate activity" width="260">
  <img src="docs/images/history.jpg" alt="Filtered gate activity and device history" width="260">
</p>

*Screenshots show sample data.*

## Features

**HomeKit**
- Appears in Apple Home as a garage door: Open, Opening, Closed, Closing, Stopped.
- The tile works like the gate's own step-by-step button: a tap opens or closes the
  gate, and a tap while it is moving stops it.
- *One wing* opens one leaf far enough to walk through and closes it again after a
  pause. It comes twice: as a switch (works from a locked phone) and as a second
  garage door tile, *One wing gate* (shows its state, appears in CarPlay, can be
  shared with guests).
- Shows *Opening* or *Closing* the moment you tap, then verifies it against the gate's
  real signal. If the gate does not respond within 5 seconds, the state goes back to
  what the sensor shows.
- Recognises movements started with the gate's remote control, including a stop partway.
- A gate left stopped partway is closed automatically after 5 minutes.
- Recognises a gate that is stuck open after the controller gave up closing, and warns.
- Raises *Obstruction detected* while the gate stands stopped partway, when it reverses
  while opening, or when it stays open for more than 5 minutes.

**Status page** (`http://<device-ip>:8080/`)
- Live gate state with countdown, based on travel times measured on the gate itself.
- Openings dashboard: today, last 7 days, all time, and a 14-day chart, split by who
  opened the gate: Apple Home or the gate's own remote control.
- Gate activity and device history (restarts, firmware updates, Wi-Fi outages),
  each with filter pills.
- Diagnostics log with every pulse of the gate signal, timed to the millisecond.
- Read-only: the page cannot move the gate.

**Device**
- History, log and counters are stored in flash and survive restarts and power cuts.
- Over-the-air firmware updates, with automatic rollback if a new build fails to start.
- Watchdog restart if the sketch hangs.
- Clock from the internet (NTP); works without it, with relative times.

## Hardware

- ESP32 development board (4 MB flash)
- A relay on GPIO 27, wired to the gate controller's *step-by-step* input
- A second relay on GPIO 26, wired to the controller's *AUX* input (one wing)
- The gate controller's status output on GPIO 25

Details and the signal the firmware expects are in [Hardware](docs/hardware.md).

## Quick start

1. Install the ESP32 board package and the HomeSpan library in the Arduino IDE.
2. Open `homespan_garaz.ino`, select **ESP32 Dev Module** and the partition scheme
   **Minimal SPIFFS (1.9MB APP with OTA)**, and upload over USB.
3. Set the Wi-Fi credentials through HomeSpan (Serial Monitor, command `W`) and pair
   the accessory in the Home app.
4. Open `http://<device-ip>:8080/` to see the status page.

Step-by-step instructions, including prebuilt firmware and updates over Wi-Fi, are in
[Setup](docs/setup.md).

## Documentation

| Document | Contents |
|---|---|
| [Setup](docs/setup.md) | Building, flashing, Wi-Fi, pairing, OTA updates, security |
| [Hardware](docs/hardware.md) | The gate controller and its manual, pins, wiring, the gate signal |
| [How it works](docs/how-it-works.md) | Door logic, source detection, warnings, tuning constants |
| [Web interface](docs/web-interface.md) | Page sections, JSON API, files stored in flash |

## Repository layout

| Path | Purpose |
|---|---|
| `homespan_garaz.ino` | Sketch: HomeSpan setup, accessory definition |
| `door.h` | Door logic (the HomeKit garage door service) |
| `tiles.h` | The two *One wing* tiles |
| `version.h` | Firmware version number and its history |
| `diag.h` | Signal capture, log, history, flash storage, web server |
| `stats.h` | Usage counters and measured travel times |
| `webui.h` | The status page (one self-contained HTML document) |
| `firmware/` | Prebuilt binaries and `flash.sh` for flashing with esptool |
| `sensor_diag/` | Standalone sketch used to measure the gate signal |

The folder must be named `homespan_garaz` for the Arduino IDE to open the sketch.

## Safety

This controls a motorised gate, and it can close it, including automatically when
the gate was left stopped partway with nobody watching. The firmware only pulses the
controller's command inputs, as a push button would; all safety functions (photocells,
obstacle detection) stay with the gate controller and must work without this device.
