# Setup

## Requirements

- Arduino IDE 2.x (or `arduino-cli`)
- ESP32 board package by Espressif (built with 3.3.12)
- [HomeSpan](https://github.com/HomeSpan/HomeSpan) library (built with 2.1.8), from the Library Manager

## Building

1. Keep the folder name `homespan_garaz`; the Arduino IDE requires the folder to be
   named like the `.ino` file.
2. Open `homespan_garaz.ino`.
3. Tools → Board: **ESP32 Dev Module**.
4. Tools → Partition Scheme: **Minimal SPIFFS (1.9MB APP with OTA)**.
   The sketch is about 1.5 MB and needs the large app partitions; the small
   SPIFFS partition (128 kB) holds the history, log and counters.
5. Upload over USB.

With `arduino-cli`:

```
arduino-cli compile --fqbn esp32:esp32:esp32:PartitionScheme=min_spiffs homespan_garaz
```

## Flashing the prebuilt firmware

The `firmware` folder holds a ready build and a script for macOS or Linux:

```
pip3 install esptool
sh firmware/flash.sh
```

The script writes the bootloader, partition table, boot selector and app. It does
not touch the NVS area, so Wi-Fi credentials and the HomeKit pairing are kept.

| File | Flash offset |
|---|---|
| `bootloader.bin` | `0x1000` |
| `partitions.bin` | `0x8000` |
| `boot_app0.bin` | `0xe000` |
| `homespan_garaz.bin` | `0x10000` |

## Wi-Fi and pairing

Both are handled by HomeSpan:

1. Open the Serial Monitor at 115200 baud.
2. Type `W` to enter the Wi-Fi network and password.
3. In the Home app, add an accessory and enter the setup code. Unless you changed
   it with the `S` command, it is HomeSpan's default, `466-37-726`.

The accessory shows up as "Nice Garage Door Opener" with three tiles: the garage
door, a switch named "One wing" and a second garage door named "One wing gate". The network host name is `MyGarage2`. The
names are set in `homeSpan.begin(...)` and where the accessory is defined in the sketch.

See the [HomeSpan documentation](https://github.com/HomeSpan/HomeSpan/blob/master/docs/CLI.md)
for all serial commands.

## The status page

Once the device is on the network, the page is at

```
http://<device-ip>:8080/
```

HomeSpan uses port 80 for HomeKit, which is why the page is on 8080. The address is
printed in the Serial Monitor and written to the diagnostics log at start-up.

On the first start the device formats its storage partition. If the board has no
such partition, the log says so and the device keeps its history in RAM only.

## Updating over Wi-Fi (OTA)

OTA is enabled in the sketch. In the Arduino IDE, the device appears as a network
port. From the command line, use `espota` from the ESP32 board package:

```
espota -i <device-ip> -p 3232 --auth=<ota-password> -f homespan_garaz.ino.bin -r
```

Things to know:

- **Rollback**: a new build is only accepted after it has started and connected to
  the network. If it crashes or hangs before that, the device goes back to the
  previous build on the next restart.
- **Watchdog**: if the sketch stops running for 20 seconds, the device restarts.
- **HomeSpan's safe-load** refuses an upload that is not a HomeSpan sketch with OTA
  enabled, so you cannot lock yourself out by uploading the wrong file.
- Upload while the gate is closed and idle. The device restarts after an upload
  and does not watch the gate for a few seconds.
- On Windows, the firewall may block the reply from the device. Allow `espota.exe`
  for inbound TCP from the device's address.

## Security

- **Change the OTA password.** Until you do, it is HomeSpan's public default
  (`homespan-ota`), and anyone on the network could upload firmware. Type `O` in
  the Serial Monitor to set a new one; it is stored on the device.
- **The status page has no login.** It is read-only for that reason: it shows
  status and history but cannot move the gate. Anyone on the network can read
  when the gate was used, add marker lines to the log and clear it. Keep the device on a trusted
  network and do not expose port 8080 to the internet.
- The clock is fetched from `pool.ntp.org` and `time.google.com`. Nothing else is
  sent outside the local network by this firmware.

## Time zone

History times on the page follow the phone or computer showing it. Times in the
diagnostics log use the time zone set in `diag.h`:

```cpp
#define DIAG_TIMEZONE   "CET-1CEST,M3.5.0,M10.5.0/3"
```

This is Central European time. Replace it with the POSIX time zone string for your location.
