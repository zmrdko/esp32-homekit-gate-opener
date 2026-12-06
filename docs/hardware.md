# Hardware

## Parts

- ESP32 development board with 4 MB flash (built and tested as "ESP32 Dev Module")
- Two relays (a 2-channel relay module) to pulse the gate controller's inputs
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
uses it as **partial open type 1**, which opens one leaf.

Other settings of the unit that affect what the firmware sees:

- **Pause time** before automatic closing: 5, 10, 20, 40 or 80 seconds. This gate
  is set to 40 s.
- **"Condominium" function**: when on, an opening cannot be interrupted and a
  command during closing re-opens the gate. The firmware needs this **off**,
  otherwise it cannot stop the gate.
- **"Everything in stand by"**: about a minute after the last movement the unit
  switches the status output off. See [The status signal](#the-status-signal).
- **Proportional gate open indicator**: when on, the status output changes its
  flashing with the position of the leaves instead of flashing at two fixed
  rates. The firmware needs this **off**.
- **Radio receiver channels**: 1 step-by-step, 2 AUX, 3 open only, 4 close only.
  A remote on channel 1 therefore stops a moving gate.

The manual requires that inputs are driven by electromechanical, potential-free
contacts; transistor-type outputs are not allowed. A relay contact meets that.

### Programming the AUX input

From the manual (section 5.3), on the unit's three buttons and five LEDs:

1. Hold **P1 + P2** for at least 3 s to enter programming. The P3 LED must be off
   (level one, part one).
2. Press **P1** until LED **L2** flashes, then hold **P2** for at least 3 s to enter
   level two for that LED, which selects the AUX function.
3. Press **P2** until **L1** is lit: partial open type 1.
4. Press **P1** to go back to level one, then press **P1** and immediately **P2** and
   hold both for at least 3 s to save. Holding P1 alone for 3 s, or waiting 60 s,
   leaves without saving.

In level one, a short press of P2 switches the selected function on or off: L2 there
is Condominium, which must stay off. Leaving programming flashes the status output
twice; the firmware ignores that.
## Pins

| GPIO | Direction | Use |
|---|---|---|
| 27 | output | Relay 1: STEP BY STEP input (terminal 15). Driven HIGH for 200 ms per pulse |
| 26 | output | Relay 2: AUX input (terminal 16), one wing. Driven HIGH for 200 ms per pulse |
| 25 | input, internal pull-up | Gate status signal |
| 2 | output | Status LED (HomeSpan) |
| 0 | input | Control button (HomeSpan), the BOOT button on most boards |

The pins are defined at the top of `homespan_garaz.ino`.

## The command inputs

Each relay contact switches one input of the controller against the common terminal.

**STEP BY STEP (relay 1).** Measured on this gate, with Condominium off:

| Gate is | A pulse does |
|---|---|
| closed | opens the gate |
| opening | stops it, about 1 s later |
| open | closes it |
| closing | stops it |
| stopped partway | moves it in the direction opposite to its last movement |

**AUX, partial open type 1 (relay 2).**

| Gate is | A pulse does |
|---|---|
| closed | opens one leaf (about 21 s); it closes by itself about 38 s later |
| anything else | the same as a STEP BY STEP pulse |

With one leaf fully open, a STEP BY STEP pulse opens the other leaf instead of
closing the gate.

If a leaf jams while closing, the controller stops it, tries once more after the
pause time, then reverses for a second and gives up with the status signal off
(manual, section 3.1). Its next command is always an opening.

A gate that was **stopped partway does not close by itself**: the auto-close timer
only runs after a complete opening. The firmware closes it after 5 minutes instead.

Pulses also work while the controller is in stand-by; the gate then reacts up to
about 3 s later.
## The status signal

The firmware reads one digital signal from the gate controller: the open gate
indicator (SCA) output, meant for a status lamp. The manual describes it as off
when closed, flashing slowly while opening, flashing quickly while closing, and
steadily on when open. Measured at the ESP32 pin on this gate:

| Signal | Meaning |
|---|---|
| steady HIGH | closed, or the controller is in stand-by |
| steady LOW | open, or stopped partway |
| alternating, 419 ms per level | opening (both leaves or one, the signal is the same) |
| alternating, 210 ms per level | closing |

About 58 s after the last movement of a gate that is not closed, the controller
goes into stand-by and switches the output off. The pin then reads HIGH although
the gate is open or stopped. The firmware therefore believes "closed" only after
real closing pulses, and remembers a stopped gate across restarts.
Measured details that the logic relies on:

- The first edge appears 0.03 to 1.4 s after the relay pulse (up to about 3 s
  from stand-by).
- Opening sometimes starts with irregular pulses (for example 439 ms and 930 ms)
  before the regular 419 ms pattern.
- When the gate reverses, there are one or two transition pulses of other lengths.
- Short noise spikes (under a millisecond) occur right after a relay pulse and
  about 3 s before the end of closing.
- Leaving the controller's programming mode flashes the signal twice.
- A full opening takes about 21 s, one leaf about 20 s, a full closing about 37 s,
  and the gate starts closing by itself about 37 s after it is fully open.
- Closing from a partly open position takes much longer than its share of a full
  closing: after 2 s of opening, closing takes about 17 s.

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
- Use isolated relay contacts for the command inputs rather than connecting an
  ESP32 pin to the gate controller directly.
- Follow the gate controller's manual for its terminals and ratings. Nothing here
  replaces it.
