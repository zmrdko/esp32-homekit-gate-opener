# Hardware

## Parts

- ESP32 development board with 4 MB flash (built and tested as "ESP32 Dev Module")
- A relay module, or another isolated switching output, to pulse the gate controller's input
- A connection from the gate controller's status output to one ESP32 input
- A power supply for the ESP32

## The gate controller

The gate this was built for uses a **Nice Moon MC424** control unit (circuit board
marked `MCA2`), a 24 V unit for two swing-gate motors such as Wingo or Toona.

Official manual: [Nice MC424, instructions and warnings for installation and use (PDF)](https://www.niceforyou.com/sites/default/files/upload/manuals/ist280r01.4858.pdf).
The English part is at the start of the document. An older unit may differ in
details from the current manual.

Terminals that matter here, as listed in the manual:

| Terminal | Name | Function |
|---|---|---|
| 6–7 | Open gate indicator (SCA) | Status output, 24 V, max 5 W. Can be programmed as an electric lock output instead |
| 11 | Common | Common for all inputs (+24 V). With the "Everything in stand by" function, terminal 8 is the common |
| 15 | STEP BY STEP | Normally-open input, cyclical: Open → Stop → Close → Stop |
| 16 | AUX | Normally-open input with a programmable function |

The AUX input can be programmed to one of: partial open type 1 (factory setting),
partial open type 2, open only, close only, photo 2, or disabled. This project
uses it as **open only**.

Other settings of the unit that affect what the firmware sees:

- **Pause time** before automatic closing: 5, 10, 20, 40 or 80 seconds. This gate
  is set to 40 s.
- **"Condominium" function**: when on, every command becomes an opening that
  cannot be interrupted. Off by default.
- **Proportional gate open indicator**: when on, the status output changes its
  flashing with the position of the leaves instead of flashing at two fixed
  rates. The firmware needs this **off**.
- **Radio receiver channels**: 1 step-by-step, 2 AUX, 3 open only, 4 close only.
  A remote on channel 1 therefore stops a moving gate.

The manual requires that inputs are driven by electromechanical, potential-free
contacts; transistor-type outputs are not allowed. A relay contact meets that.

### Closing from HomeKit

The firmware cannot close the gate, because the AUX input it drives only opens.
The controller could do it: a second relay on the STEP BY STEP input (terminal 15),
pulsed only while the gate is fully open, would start a closing. This is not
implemented.

## Pins

| GPIO | Direction | Use |
|---|---|---|
| 27 | output | Relay. Driven HIGH for 200 ms to send one "open" pulse |
| 25 | input, internal pull-up | Gate status signal |
| 2 | output | Status LED (HomeSpan) |
| 0 | input | Control button (HomeSpan), the BOOT button on most boards |

The pins are defined at the top of `homespan_garaz.ino`.

## The "open" input

The relay contact goes to an input of the gate controller that opens the gate:
on the MC424, the AUX input (terminal 16) programmed as "open only", switched
against the common terminal. Measured on this gate, that input behaves like this:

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

The firmware reads one digital signal from the gate controller: the open gate
indicator (SCA) output, meant for a status lamp. The manual describes it as off
when closed, flashing slowly while opening, flashing quickly while closing, and
steadily on when open. Measured at the ESP32 pin on this gate:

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
