# Hardware

## Parts

- ESP32 development board with 4 MB flash (built and tested as "ESP32 Dev Module")
- A relay module, or another isolated switching output, to pulse the gate controller's input
- A connection from the gate controller's status output to one ESP32 input
- A power supply for the ESP32

## Pins

| GPIO | Direction | Use |
|---|---|---|
| 27 | output | Relay. Driven HIGH for 200 ms to send one "open" pulse |
| 25 | input, internal pull-up | Gate status signal |
| 2 | output | Status LED (HomeSpan) |
| 0 | input | Control button (HomeSpan), the BOOT button on most boards |

The pins are defined at the top of `homespan_garaz.ino`.

## The "open" input

The relay contact goes to an input of the gate controller that opens the gate.
On the gate this was built for, that input behaves like this:

| Gate is | A pulse does |
|---|---|
| closed | opens the gate |
| closing | re-opens the gate |
| open | restarts the auto-close timer |
| opening | not measured; the firmware never sends one in this state |

The input cannot close or stop the gate. Closing is always done by the gate's own
auto-close timer. The firmware is written around this: a *Close* request from
Apple Home does not pulse the relay.

If your controller has a step-by-step input (open / stop / close on successive
pulses), this logic does not fit as it is.

## The status signal

The firmware reads one digital signal from the gate controller, the kind normally
used for a gate status lamp. On the gate this was built for:

| Signal | Meaning |
|---|---|
| steady HIGH | closed |
| steady LOW | open |
| alternating, 419 ms per level | opening |
| alternating, 210 ms per level | closing |

Measured details that the logic relies on:

- The first edge appears 0.2 to 1.4 s after the relay pulse.
- Opening sometimes starts with irregular pulses (for example 439 ms and 930 ms)
  before the regular 419 ms pattern.
- When the gate reverses, there are one or two transition pulses of other lengths.
- Short noise spikes (under a millisecond) occur near the end of closing.
- A full opening takes about 23 s, a full closing about 39 s, and the gate starts
  closing by itself about 37 s after it is fully open.

Your gate will have different numbers. Use the diagnostics log on the status page
(or the standalone `sensor_diag` sketch) to measure them, then adjust the constants
described in [How it works](how-it-works.md).

## Wiring notes

- The ESP32 input is 3.3 V only. If the controller's status output is at a higher
  voltage, it needs level conversion or isolation (for example an optocoupler)
  between the controller and GPIO 25.
- GPIO 25 uses the internal pull-up, so a status output that switches to ground
  works without extra parts. The polarity above (HIGH = closed) is what the
  firmware sees at the pin after any conversion.
- Use an isolated relay contact for the "open" input rather than connecting an
  ESP32 pin to the gate controller directly.
- Follow the gate controller's manual for its terminals and ratings. Nothing here
  replaces it.
