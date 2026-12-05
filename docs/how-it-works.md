# How it works

The door logic lives in `door.h`. It has one output (a relay pulse that opens the
gate) and one input (the gate's status signal), and it turns those into the HomeKit
garage door states.

## Reading the gate signal

The signal is polled in `loop()` and debounced: a new level counts only after it has
held for 50 ms. Every accepted edge yields the length of the pulse that just ended,
and each pulse is classified strictly:

| Pulse length | Meaning |
|---|---|
| 419 ms ± 20 ms | opening |
| 210 ms ± 20 ms | closing |
| anything else | proves nothing, and breaks a run of matching pulses |

Start-up and reversal pulses have other lengths on this gate, which is why only
the two known lengths count.

- **At rest**: no edge for 1.5 s. Steady HIGH is *Closed*, steady LOW is *Open*.
- **Starting to move**: a closed gate can only start opening and an open gate can
  only start closing, so one matching pulse is enough.
- **Changing direction**: two matching pulses in a row are required.

## Opening from Apple Home

1. An *Open* request on a closed or closing gate pulses the relay and immediately
   reports *Opening* to HomeKit.
2. For the next 5 seconds the request is being verified. Two consecutive 419 ms
   pulses confirm it. Closing pulses are ignored during this window, because a gate
   that is being re-opened still sends them for a moment.
3. If nothing confirms the opening, the state returns to what the sensor shows
   (*Closed* if the gate never moved) and the history gets an
   "Opening not verified" entry.

A second request within 5 seconds of a relay pulse is ignored, because the Home
app can send the same request twice.

## Close requests and taps on an open gate

The gate's input cannot close it, so:

- A tap on an **open** gate, whichever way the Home app phrases it, pulses the relay.
  On this gate that restarts the auto-close timer, so the gate stays open longer.
- A *Close* request in any other state does nothing. The gate closes on its own timer.

In both cases the target state shown in the Home app is put back to match what the
gate is really doing, so the tile never shows "Closing…" for a gate that is not closing.

## Who opened the gate

Each opening is attributed to a source:

| Source | How it is recognised |
|---|---|
| Apple Home | the device pulsed the relay and the opening was confirmed |
| Remote control | opening pulses appear with no relay pulse from the device in the 15 s before |

"Apple Home" covers everything that arrives through HomeKit: any member of the
home, Siri and automations. HomeKit does not tell the accessory who it was.

A gate that re-opens while closing, without a request from Apple Home, is recorded
as "re-opened by remote or safety sensor". A remote press and a tripped photocell
produce the same signal and cannot be told apart.

A remote press on an already open gate is invisible to the device.

## Warnings

A warning sets *Obstruction detected* in HomeKit, shows a banner on the status page
and adds a red history entry.

| Warning | Raised when | Cleared when |
|---|---|---|
| Reversed while opening | the gate was confirmed opening and starts closing without having been open; the motors do this when they meet an obstacle | the gate is closed |
| Still open | the gate has been open for 5 minutes, counted from when it opened or from the last relay pulse; a blocked photocell keeps the gate from closing | the gate starts closing |

Repeated remote presses that keep the gate open for more than 5 minutes also
trigger "Still open".

## Measured travel times

Each movement from one end position to the other is timed. The moving average is
stored and used for the countdown on the status page. Partial movements, such as
a re-open halfway, are not counted.

## Diagnostics

Independently of the door logic, `diag.h` captures every edge of the signal in an
interrupt with microsecond timing and writes it to the diagnostics log. Identical
consecutive pulses are summarised ("... +52 more pulses of 419.3 ms"), and each
burst of activity ends with a summary of minimum, average and maximum pulse length.
This is the tool for measuring a new gate.

## Tuning constants

All in `door.h`:

| Constant | Default | Meaning |
|---|---|---|
| `DEBOUNCE_MS` | 50 | Levels shorter than this are noise |
| `OPEN_PULSE_MS` | 419 | Pulse length while opening |
| `CLOSE_PULSE_MS` | 210 | Pulse length while closing |
| `PULSE_TOL_MS` | 20 | Accepted deviation from those lengths |
| `STEADY_MS` | 1500 | No edge for this long means the gate is at rest |
| `COMMAND_GRACE_MS` | 5000 | Verification window after an open request |
| `RELAY_PULSE_MS` | 200 | Length of the relay pulse |
| `SOURCE_WINDOW_MS` | 15000 | An opening this soon after a relay pulse is attributed to Apple Home |
| `STUCK_OPEN_MS` | 300000 | Open this long raises "Still open" |
| `GATE_OPEN_SECONDS` etc. | measured | Defaults for the page's countdown until real travel times are measured |

`STEADY_MS` must be longer than the longest gap the gate produces while moving
(930 ms on this gate).

## Storage and timing

Flash writes stall the sketch for a moment, which would distort pulse timing. The
log, history and counters are therefore written only when the gate has been at rest
and the log quiet for 3 seconds. A power cut in the middle of a movement loses the
entries of that movement.
