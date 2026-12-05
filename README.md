# ESP32 HomeKit Gate Opener

A HomeKit garage door accessory for a motorised gate, built on an ESP32 with
[HomeSpan](https://github.com/HomeSpan/HomeSpan). It opens the gate from Apple Home,
reports what the gate is really doing by reading the controller's status signal, and
serves a status page with a usage dashboard, history and diagnostics.

It was written for a swing gate with a
[Nice Moon MC424](https://www.niceforyou.com/sites/default/files/upload/manuals/ist280r01.4858.pdf)
control unit, driven through an input that can only **open** the gate (closing is
done by the gate's own timer), and the logic is built on timings measured on that gate. Other gates will need the pulse lengths adjusted; see
[How it works](docs/how-it-works.md).

<p>
  <img src="docs/images/status.jpg" alt="Status page: gate opening, signal, Wi-Fi, uptime and memory" width="260">
  <img src="docs/images/dashboard.jpg" alt="Openings dashboard and gate activity" width="260">
  <img src="docs/images/history.jpg" alt="Filtered gate activity and device history" width="260">
</p>

*Screenshots show sample data.*

## Features

**HomeKit**
- Appears in Apple Home as a garage door: Open, Opening, Closed, Closing.
- Shows *Opening* the moment you tap, then verifies it against the gate's real signal.
  If the gate does not respond within 5 seconds, the state goes back to what the sensor shows.
- A tap on an already open gate restarts the gate's auto-close timer, keeping it open longer.
- Raises *Obstruction detected* when the gate reverses while opening, or stays open
  for more than 5 minutes.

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
- A relay (or other isolated output) on GPIO 27, wired to the gate controller's *open* input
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
| `diag.h` | Signal capture, log, history, flash storage, web server |
| `stats.h` | Usage counters and measured travel times |
| `webui.h` | The status page (one self-contained HTML document) |
| `firmware/` | Prebuilt binaries and `flash.sh` for flashing with esptool |
| `sensor_diag/` | Standalone sketch used to measure the gate signal |

The folder must be named `homespan_garaz` for the Arduino IDE to open the sketch.

## Safety

This controls a motorised gate. The firmware only pulses the controller's *open*
input; all safety functions (photocells, obstacle detection, auto-close) stay with
the gate controller and must work without this device.
