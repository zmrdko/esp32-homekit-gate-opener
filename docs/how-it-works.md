# How it works

The door logic lives in `door.h`. It has two outputs (a relay on the controller's
step-by-step input and a relay on its AUX input) and one input (the gate's status
signal), and it turns those into the HomeKit garage door states.

The step-by-step input does not take commands like "open" or "close". Each pulse
means "next step", and what that step is depends on what the gate is doing. So the
logic has to know the real state of the gate before it sends anything, and it has
to watch what each pulse did.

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

How many matching pulses in a row are needed before a movement is believed:

| Situation | Pulses |
|---|---|
| closed gate opens after a pulse from this device | 1 |
| closed gate opens with no pulse from this device | 3 |
| open gate starts closing | 1 |
| stopped gate starts moving | 1 |
| anything else (a change of direction) | 2 |

An opening nobody here asked for needs three, because the controller also flashes
the signal twice when it leaves its programming mode.

## At rest: open, closed or stopped

The gate is at rest when there has been no edge for 1.5 s.

| Level | Before | Result |
|---|---|---|
| LOW | opening, and the estimated position reached the end | *Open* |
| LOW | opening, but it ended early | *Stopped* |
| LOW | closing | *Stopped* (a closing never ends with the "open" level otherwise) |
| HIGH | closing | *Closed* |
| HIGH | opening | *Closed*; the "opening" was a blip of the signal |
| HIGH | open or stopped | no change: the controller went into stand-by |

The last row matters. About a minute after the last movement the controller
switches its status output off, and the signal then reads like a closed gate. The
logic believes "closed" only after real closing pulses. A stopped gate is also
stored in flash, so that a restart does not turn it into a closed one.

Whether an opening ended early is decided from the position estimate: an opening
that got at least 85 % of the way counts as complete (97 % if this device sent a
pulse during the movement, since that pulse was a stop).

## Position estimate

The position (0 closed, 1 open) is tracked from how long each movement lasted:

- Opening is linear: 21.5 s for the full travel, 19.6 s for one wing.
- Closing is not. From fully open it takes 37.5 s, but after only 2 s of opening
  it still takes about 17 s. The model is
  `full * (1 - exp(-position * 6.5))`, fitted to measurements on this gate.

The estimate feeds the open/stopped decision above and the countdown and drawing
on the status page.

## Requests from Apple Home

The garage door tile behaves like the step-by-step button:

| Gate is | A tap does |
|---|---|
| closed | opens |
| open | closes |
| moving | stops |
| stopped | moves opposite to the last movement, which is what the tile then offers |

A request is carried out one pulse at a time:

1. Send a pulse and report *Opening* or *Closing* to HomeKit.
2. Wait until the gate's state changes, plus 0.4 s to let it settle.
3. If the gate now does what was asked, the request is done. If not, send the next
   pulse. At most four pulses per request.
4. If the gate shows no reaction within 5 seconds, the request is dropped and the
   history gets a "Gate did not respond" entry. There is no second try: the gate
   may only be slow, and another step-by-step pulse would then stop it.

A tap that arrives before the gate has reacted to the previous one is remembered
and sent as a stop as soon as the gate moves. A repeated identical request is
ignored, because the Home app can send the same request twice.

### The One wing tiles

Two more tiles pulse the AUX input. From a closed gate that opens one leaf. In
every other state the controller treats AUX like step-by-step, so a pulse stops a
moving gate and closes or re-opens a resting one.

- **One wing** is a switch that turns itself off after a second. Every tap is one
  pulse. A switch works from a locked phone and in automations without
  confirmation, but it has no state, is not offered in CarPlay and cannot be
  shared with guests of the home.
- **One wing gate** is a second garage door tile. It appears in CarPlay, can be
  shared with guests and, like every garage door in Apple Home, needs an unlocked
  phone.

Each garage door tile reports only its own kind of opening. One leaf opened from
this device, by either One wing tile, is shown on *One wing gate*, and the main
tile stays "Closed". Everything else is shown on the main tile and *One wing gate*
stays "Closed": the whole gate, and every opening by remote control, because the
signal does not tell which remote button was pressed. If the second leaf is opened
while one is open, the state moves over to the main tile.

A garage door tile says whether open or close is wanted, so requests that make no
sense send no pulse: a tap on the main tile while one leaf is in use, a tap on
*One wing gate* while the whole gate is in use, and a repeated request. When both
tiles are asked to open at once (Siri, a scene), the whole gate opens.

The leaf is not opened all the way. After `WING_OPEN_SECONDS` (6 s) of opening the
firmware stops it, which is enough to walk through and keeps the leaf away from its
open stop. It then stands "Open" in the Home app, and after `WING_PAUSE_SECONDS`
(40 s) the firmware closes it again. A tap in between takes over.

If the photocell trips while that leaf is closing, the controller turns it around
and would open it all the way. The firmware lets it open back to where it stood
during the pause, stops it there and starts the pause again. How far the leaf had
closed is estimated from the time: closing from the pause position takes about
20 s (`WING_CLOSE_SECONDS`, refined from real closings while the device runs), so
a leaf that closed for half of that needs half of its opening time to get back.
The stop is never sent in the first 1.2 s of a re-opening, because the controller's
own one-second reversal after a jam must not be answered with a pulse. With
`WING_OPEN_SECONDS` set to 0 the leaf opens fully and the gate's own timer closes it.

With one leaf fully open, a step-by-step pulse would open the other leaf, so that
leaf is closed with a pulse on AUX.

### Stopped gates

The Home app has no wording for the *Stopped* state on its tile and shows "Open"
(CarPlay shows "Stopped"). To make it visible, the firmware sets *Obstruction
detected* while the gate stands stopped partway.

A stopped gate never closes by itself; the controller's auto-close timer only runs
after a complete opening. After 5 minutes stopped the firmware sends one close
request ("Closing automatically" in the history). If the gate is still stopped a
minute after that, a "Still open" warning is raised.

### A gate that is stuck open

When a leaf jams, the controller's current sensing stops the closing a few seconds
after it starts. It tries once more after the pause time, stops again, runs the
motors backwards for a second and gives up, with the status signal off. On this
gate that happens now and then with the left leaf after it was opened all the way.

The signal then looks like a closed gate. The firmware recognises two patterns as
"stuck open" instead:

- a closing that turns into about a second of opening and then steady HIGH;
- a closing from a known position that ends in steady HIGH after less than 40 % of
  the time it must take.

It reports *Stopped*, raises the "Stuck open" warning and sends nothing: on this
gate a jammed leaf cannot be closed by a command and has to be freed by hand. The
automatic close is skipped while that warning is up. The controller opens on its
next command, so the tile offers "open".

## Who moved the gate

| Source | How it is recognised |
|---|---|
| Apple Home | a request is being carried out, or the device pulsed a relay in the 15 s before |
| Remote control | the movement appears with no pulse from the device |
| By itself, auto-close | the gate starts closing after at least 30 s fully open, with no pulse from the device |

"Apple Home" covers everything that arrives through HomeKit: any member of the
home, Siri, CarPlay and automations. HomeKit does not tell the accessory who it was.

Stops are attributed the same way: "by Apple Home, while opening" or "by remote
control, while closing".

A gate that re-opens while closing, without a stop in between, is recorded as
"re-opened by remote or safety sensor". A tripped photocell does this, and so does
a remote press if the controller's Condominium function is on; the signal is the
same. It is not counted as an opening.

Only new openings of a closed gate are counted in the statistics; continuing a
stopped gate or opening the second leaf is not.

## Warnings

A warning sets *Obstruction detected* in HomeKit, shows a banner on the status page
and adds a red history entry.

| Warning | Raised when | Cleared when |
|---|---|---|
| Reversed while opening | the gate goes from opening straight to closing; no command does that, the motors do it when they meet an obstacle | the gate is closed |
| Still open | the gate has been open for 5 minutes (a blocked photocell keeps it from closing), or stopped for 6 minutes although the automatic close was sent | the gate moves |
| Stuck open | the controller gave up closing, see above | the gate is closed |
| Gate did not respond | a pulse was sent and the signal did not change within 5 seconds (history entry only) | |

## Measured travel times

Each undisturbed movement of both leaves from one end position to the other is
timed. The moving average is stored and used for the countdown on the status page.
Partial movements, stopped movements and one-wing movements are not counted, and
neither is a time more than about 12 % shorter or 15 % longer than the default.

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
| `COMMAND_GRACE_MS` | 5000 | Time the gate gets to react to a pulse |
| `SETTLE_MS` | 400 | Pause after the gate reacted, before the next pulse |
| `MAX_GOAL_PULSES` | 4 | Most pulses one request may send |
| `RELAY_PULSE_MS` | 200 | Length of a relay pulse |
| `SOURCE_WINDOW_MS` | 15000 | A movement this soon after a relay pulse is attributed to Apple Home |
| `REMOTE_OPEN_PULSES` | 3 | Opening pulses needed to believe an opening nobody here asked for |
| `FULL_OPEN_POS` | 0.85 | An opening that got this far counts as complete |
| `AUTOCLOSE_MIN_S` | 30 | Closing after at least this long open is the gate's own timer |
| `STUCK_OPEN_MS` | 300000 | Open this long raises "Still open" |
| `AUTO_CLOSE_STOPPED_MS` | 300000 | Stopped this long: the device closes the gate |
| `AUTO_CLOSE_WARN_MS` | 60000 | Still stopped this long after that raises "Still open" |
| `WING_OPEN_SECONDS` | 6 | One wing from Apple Home is stopped after this long; 0 = open fully |
| `WING_PAUSE_SECONDS` | 40 | A leaf stopped like that is closed again after this long |
| `WING_CLOSE_SECONDS` | 20 | Closing time of that leaf from its pause position, used to estimate how far it has closed |
| `JAM_CLOSE_SHARE` | 0.4 | A closing that ends "closed" in less than this share of its expected time is a jam |
| `CLOSE_PART_RATE` | 6.5 | Shape of the closing-time model |
| `GATE_OPEN_SECONDS` etc. | measured | Travel times for the position estimate, and defaults for the page's countdown |

`STEADY_MS` must be longer than the longest gap the gate produces while moving
(930 ms on this gate).

## Storage and timing

Flash writes stall the sketch for a moment, which would distort pulse timing. The
log, history and counters are therefore written only when the gate has been at rest
and the log quiet for 3 seconds. A power cut in the middle of a movement loses the
entries of that movement.
