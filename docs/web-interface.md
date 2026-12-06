# Web interface

The device serves one page at `http://<device-ip>:8080/`. It is a single
self-contained document (`webui.h`): no external files, so it works without
internet access. It follows the light or dark theme of the browser.

The page is read-only. It cannot move the gate, and none of the endpoints below
can either.

## Sections

**Status**
The gate seen from above, the current state, and a countdown: time left while
moving, or time until the gate closes by itself when open. The drawing follows the
estimated position; when only one wing was opened, only the left leaf moves. A
stopped gate is shown partway, with how long it has been standing. A red banner
appears here while a warning is active.

**Tiles**
Gate signal (level, or "Pulsing" while moving), Wi-Fi signal strength, uptime, and
free memory.

**Openings**
Counters for today, the last 7 days and all time, each split into Apple Home and
remote control; who opened the gate last; a chart of the last 14 days; and the
typical opening and closing time measured on the gate.

**Gate activity**
The last 100 gate entries. Filter pills: All, Movement, Apple Home, Remote, Warnings.

**Device**
The last 60 device entries. Filter pills: All, Restarts, Firmware, Wi-Fi.
A restart entry carries its reason: power on, firmware update, crash, watchdog,
brownout or reset button. A Wi-Fi outage is one "lost" and one "reconnected"
entry, however often the connection dropped in between.

**Diagnostics log**
The raw log with every pulse. Buttons to refresh, copy, open as plain text and
clear, and a field to add a marker line ("opening now") before a test.

## JSON API

All endpoints are `GET` and need no authentication.

### `/api/status`

Polled by the page once a second.

| Field | Meaning |
|---|---|
| `level` | `"HIGH"` or `"LOW"`, the current signal level |
| `levelAge` | seconds since the last edge |
| `pulsing` | `true` while the signal is alternating |
| `uptime` | seconds since start-up |
| `rssi` | Wi-Fi signal in dBm |
| `heap` | free memory in bytes |
| `clock` | device clock as Unix time, `0` if not set |
| `storage` | `true` if flash storage is available |
| `evSeq`, `statSeq` | change whenever history or counters change |
| `ip`, `version`, `build` | address, firmware version (`version.h`) and build time |
| `door.state` | `OPEN`, `CLOSED`, `OPENING`, `CLOSING`, `STOPPED` |
| `door.target` | `OPEN` or `CLOSED` |
| `door.stateAge` | seconds in the current state |
| `door.relayAge` | always `-1`; kept for older versions of the page |
| `door.tOpen`, `door.tClose` | typical travel times in seconds |
| `door.tAuto`, `door.tAutoPulse` | seconds until an open gate closes: the gate's own delay, or the firmware's pause for a leaf opened partway |
| `door.pos` | estimated position at the start of the current state, `0` closed to `1` open |
| `door.to` | position the opening in progress is heading for; below `1` for a one-wing opening that will be stopped partway |
| `door.need` | expected duration of the current movement in seconds, `0` at rest |
| `door.wing` | `1` if the gate was opened with one wing only |
| `door.warn` | warning text, empty if none |

### `/api/events`

```json
{ "seq": 58, "gate": [ ... ], "device": [ ... ] }
```

Both lists are newest first. Each entry:

| Field | Meaning |
|---|---|
| `t` | Unix time, `0` if the clock was not set |
| `age` | seconds since the entry, `-1` if it is from before the last restart |
| `k` | type: `m` movement, `h` Apple Home, `r` remote, `w` warning, `s` restart, `f` firmware update, `n` Wi-Fi |
| `title`, `detail` | text |

### `/api/stats`

| Field | Meaning |
|---|---|
| `total` | `[home, remote]` openings since counting began; re-openings and continued movements are not counted |
| `since` | Unix time when counting began |
| `last` | last opening: `src` (`home` or `remote`), `t`, `age` |
| `travel.open`, `travel.close` | `[average, last, count]` of measured travel times in seconds |
| `days` | per-day counters: `d` (date as `yyyymmdd`), `h`, `r` |

### Other endpoints

| Endpoint | Purpose |
|---|---|
| `/log` | the diagnostics log as plain text |
| `/mark?t=text` | adds a marker line to the log |
| `/clear` | clears the diagnostics log (not the history) |

## Files in flash

Stored with LittleFS on the 128 kB `spiffs` partition.

| File | Contents | Limit |
|---|---|---|
| `/log.txt`, `/log.old` | diagnostics log | 24 kB each |
| `/gate.txt`, `/gate.old` | gate history | 6 kB each |
| `/device.txt`, `/device.old` | device history | 6 kB each |
| `/stats.bin` | counters and travel times | fixed size |
| `/build.txt` | build time of the last firmware, to recognise an update | |

When a file reaches its limit it replaces its `.old` twin and a new one is started.
History files hold one entry per line: `time<TAB>type<TAB>title<TAB>detail`.

## Previewing the page without a device

`webui.h` contains the whole page between `R"HTML(` and `)HTML"`. Saved as an
`.html` file with `fetch` replaced by a stub that returns sample JSON for the three
API endpoints, it runs in any browser. The screenshots in the README were made this way.
