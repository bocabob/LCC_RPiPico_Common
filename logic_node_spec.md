# LCC Logic Node Specification: v0.8 (draft, 2026-12-16)

One LCC node that holds a layout's logic. It runs the conditionals that Tower LCC and
Signal LCC users already know, with more of them and a few additions. EventScript can join
it later on the same node without moving anything (§14).

**Status:** the engine (phase L1) and the node's firmware (phase L2) are done. On 2026-12-13 its whole
bench test passed on one board: a mast and a crossing gate ran from JMRI, their states came back after a
power cut, and the buttons, the watchdog and the upgrade over LCC worked. Phase L3 has begun: lines,
clock times, the converter and the 64 KB build (brought forward from L5) pass on a PC, and on 2026-12-14
on a v2.95 board with a 64 KB chip: a layout's 120 converted conditionals were restored onto it and read
back, and the bench parts for lines and a fast clock passed. Test 27 is still to come. The firmware is in
the sibling folder `LCC_RPiPico_Logic`, and its README has the bench steps. §13 lists the choices made.
Phase L4, the masts, is the Signal node in the sibling folder `LCC_RPiPico_Signal`: its whole bench test,
this node's parts and its signals', passed on 2026-12-16.

**Credit:** the conditional model, its terms and its setting names come from the Tower LCC
and Signal LCC manuals by RR-CirKits, Inc. (Dick Bronson). This is an independent
implementation written from those manuals. `Logic.h`/`Logic.cpp` in `ESP32MRNSketches`
(Robert Heller) implement the same model under the GPL. They are a useful reference, but
**do not copy code from them** into these BSD-licensed repos.

In this document, **"RR"** marks behavior taken from the manuals and **"ours"** marks a
choice made here, either because the manuals leave the point open or because we add to it.

## 1. Scope

**In scope**
- 64 conditionals and 32 received track circuits on the 32 KB chip fitted today; 128 and 64 on a
  64 KB chip.
- Track circuits that work with Signal LCC nodes.
- Four new things a variable can watch: an I/O line, another conditional, a fast-clock time,
  and startup.
- The 16 I/O lines of the v3.x node board.
- A live status page, readable in JMRI, showing every variable, result and running delay.

**Out of scope**
- **Safety interlocks.** A lost event, a full queue or a power cut can make any event-driven
  logic wrong. Turntable limits, booster shutdown and similar protection stay in the node
  that does the work.
- **Counting, arithmetic and sequences.** Conditionals can't count. That is EventScript's job.

One node holding all the logic is also one node that can stop all the logic. Keep a layout's
essential signals on more than one node if that matters.

## 2. Hardware

A v3.0 node board, or a v2.95 one, with a Pico 2 and no breakout board. `ProjectConfig.h` picks the
board. The two differ only in pin 10 of IO2 and in the buttons (checked against both boards'
schematics):

| Item | v3.0 | v2.95 |
|---|---|---|
| IO1 (gp8–15), IO2 (gp16–22, then gp5 or gp26) | 16 lines, on pins 1–4 and 7–10 of each connector. Pin 5 is ground; pin 6 is the jumper-selected 3.3 V or 5 V | The same, but line 16 is gp26, which is also pin 1 of IO3 |
| Blue button | gp5, line 16 | gp21, line 14 |
| Gold button | gp28, not a line | gp22, line 15 |
| Blue and Gold held at power-up | Factory reset | Nothing: the firmware leaves it out, because two inputs on lines 14 and 15 that read low at power-up, such as two occupied blocks, would wipe the settings. The console's `erase` does it |
| IC5 | Settings chip: EEPROM or FRAM (§8) | The same |

A button's line is wired to the button and, through 560 Ω, to an LED. If that line is an output, the
LED lights when the line is high, and the button can't be used: pressing it would short the output
to ground.

The lines are Pico pins: 3.3 V logic and a few milliamps. They need a driver board for
relays, lamps or turnout motors.

## 3. Terms

- **Variable:** one remembered true/false value. Each conditional has two, V1 and V2.
- **Function:** how V1 and V2 combine, such as `V1 AND V2`.
- **Value:** the function's current answer, true or false.
- **Group:** consecutive conditionals set to `Group`, ending with one set to `Last (Single)`.
  A lone `Last (Single)` is a group of one.
- **Outcome:** the value a conditional last acted on.
- **Blank event:** an event ID of all zeros. It never matches and is never sent.

## 4. How conditionals behave

### 4.1 The settings of one conditional

| Setting | Choices (first is the default) |
|---|---|
| Description | 32 characters |
| Group Function | `0` Blocked, `1` Group, `2` Last (Single) |
| Variable 1 and 2, each: | |
| – Trigger | `0` On Variable Change, `1` On Matching Event, `2` None |
| – Source | `0` the variable's own events, `1`–`8` Track Circuit 1–8, and the additions in §5 |
| – Track Speed | `0` Stop, `1` Restricting/Tumble Down, `2` Slow, `3` Medium, `4` Limited, `5` Approach, `6` Approach Medium, `7` Clear/Proceed |
| – Number | Which line, conditional or clock time, for the sources in §5 (ours) |
| – Event to set true, Event to set false | Event IDs |
| Logic Function | `0` V1 AND V2, `1` V1 OR V2, `2` V1 XOR V2, `3` V1 AND V2 => change, `4` V1 OR V2 => change, `5` V1 AND then V2, `6` V1 only, `7` V2 only, `8` null => true |
| Action when True | `0` Send then Exit Group, `1` Send then Evaluate Next, `2` Exit Group, `3` Evaluate Next, `4` Send then Send Next |
| Action when False | The same five, default `3` Evaluate Next |
| Delay Time, Units | 0–60,000; `0` milliseconds, `1` seconds, `2` minutes |
| Retriggerable | `0` No, `1` Yes |
| Actions 1–4, each: | |
| – Send | `0` None, `1` Immediately, `2` After delay, `3` Immediate if True, `4` Immediate if False, `5` Delayed if True, `6` Delayed if False |
| – Event | Event ID |

"Not" is done as on the Tower: swap the true and false events of the variable (RR).

### 4.2 Step 1: an event updates the variables

Events are handled one at a time, in the order they arrive. For each event:

1. Every variable in every conditional that isn't Blocked is checked. If the event is the
   variable's "true" event, it becomes true. If it is the "false" event, it becomes false. (RR)
2. A track circuit holds the last speed received. A variable watching it is true when that
   speed matches its Track Speed setting, and false for any other speed. (RR)
3. **All variables are updated before anything is evaluated** (ours). A variable is updated
   even when its group is later skipped, so it is never stale.
4. A variable that has never seen either event is **unknown**. Unknown counts as false in a
   function, but the first event always counts as a change, even a "false" one (ours). So a
   new signal shows its first aspect as soon as anything is reported.
5. If both events are the same ID, it sets the variable true (ours).
6. A new or edited conditional forgets its variables. One that watches a track circuit or a §5
   source takes that source's current state straight away, without sending anything. Its first
   report still counts as a change (ours).

The function decides which variables matter. `V1 only` ignores V2, `V2 only` ignores V1, and
`null` ignores both. An ignored variable is not updated and its events are not registered.

### 4.3 Step 2: which conditionals are triggered

A variable **fires** when its Trigger setting is satisfied:

- *On Variable Change:* the event changed it.
- *On Matching Event:* the event matched it, changed or not.
- *None:* never. The variable is still updated and used in the function.

| Function | Triggered when | Value |
|---|---|---|
| AND, OR, XOR, V1 only, V2 only | a variable it uses fires | from the variables |
| `=> change` (3, 4) | a variable fires **and** the AND (or OR) result changed | true for this event only |
| `V1 AND then V2` (5) | V2 fires and becomes true while V1 was **already** true | true until V1 or V2 goes false |
| `null` (8) | never | always true |

For `V1 AND then V2`, one event that sets both variables true doesn't count, because V1 was
not true first. V2 can go false and true again for another trigger while V1 stays true (RR).
With *On Matching Event* on V2, a repeated "true" event for V2 is another trigger too (ours).

### 4.4 Step 3: evaluating a group

Each group with at least one triggered conditional is evaluated once, groups in table order.
The **entry** is the first triggered conditional in the group.

1. **Check what's before the entry.** If an earlier conditional's current value gives it an
   exiting action, the whole group is skipped. (RR says this for an earlier *true*
   conditional. Applying it to false as well is ours; it lets a conditional act as an enable
   gate, test 16.)
2. **Evaluate from the entry down**, one conditional at a time, triggered or not. (RR: "Evaluation effectively
   begins starting from the first to the last conditional in each group".)
   Take the Action when True or Action when False:
   - *Send then Exit Group:* send (§4.5), then stop. Everything below loses its outcome (§4.5).
   - *Send then Evaluate Next:* send, then continue with the next conditional.
   - *Exit Group:* stop without sending. Everything below loses its outcome.
   - *Evaluate Next:* continue without sending.
   - *Send then Send Next:* §4.7.
3. Blocked conditionals inside a group are passed over. They don't end it. A group with no
   `Last` ends at the end of the table.

This gives the usual mast: most restrictive rule first, `null` last for the default aspect.

### 4.5 Sending, and outcomes that stand

**An outcome is sent once and then stands until something ends it.** A conditional that is
evaluated again with the same outcome still standing sends nothing. This is RR's "no aspect
change, no message", applied to every conditional.

An outcome stops standing when:
- the conditional's value changes,
- an earlier conditional in the group exits and takes over, or
- the conditional is evaluated and its action doesn't send.

**Exception:** a conditional triggered by *On Matching Event* always sends, standing or not.
That is RR's way to let the same event trigger repeatedly. The `=> change` functions and
`V1 AND then V2` also send every time they trigger.

When a conditional sends, its actions go out in order 1 to 4. "Immediately" and "After delay"
are sent for either outcome; the "if True" and "if False" versions only for that outcome.

### 4.6 Delays

- A conditional has one delay. It starts when the conditional sends and has a delayed action
  for that outcome. The delayed events go out when it ends.
- Triggered again while running: *Retriggerable Yes* starts the time over; *No* lets it run
  on. (RR)
- **A running delay is cancelled** when the value that started it changes (RR), or when an
  earlier conditional in the group takes over (ours). A delay started by a `=> change`
  function isn't cancelled by value, because that value lasts for only one event.
- Resolution is 1 ms (the Tower rounds to 8 ms). Delays aren't kept through a power cut.

### 4.7 Send then Send Next

This is Signal LCC's route option, for more than four events (RR). The conditional sends, then
the next one in the group sends as if it were true, without looking at its own function. That
one's *Action when True* decides whether to stop, continue or chain again.

- A chain ends at the group's `Last` (ours).
- If the first one sends nothing because its outcome still stands, neither does the rest.
- For §4.4's check of earlier conditionals, what counts is whether the chain's end exits.
- When the first one's value changes, delays running in the chained ones are cancelled.

**Set the chained conditionals to `V1 only` with blank events, not `null`.** When the route's
first conditional goes false, the group goes on to the next one. A `null` there is true, so it
would send its events at the wrong time (test 11b).

### 4.8 The node's own events

An event the node sends also goes back through §4.2, so one conditional can trigger another.
The LCC library never returns a node's own events to it (§9), so the engine does this itself.
Returned events wait their turn behind events already queued.

### 4.9 Loop protection

Conditionals that trigger each other can loop forever. Two limits apply (ours):

| Limit | What happens |
|---|---|
| A chain of 64 returned events from one starting event | The last event is sent on the bus but not returned. The status page names the conditional |
| 50 sends in one second by one conditional | That conditional is paused for 5 seconds. The status page names it |

The second limit catches loops through a delay or another node. The second begins at the first
send. While paused, the conditional sends nothing and its delay is cancelled. What it would have
sent isn't kept, so a loop stays stopped. After the pause, its next trigger sends as usual. The
rest of its group carries on throughout. All these numbers are constants in the engine.

### 4.10 Differences a Tower or Signal user would notice

| Point | Tower / Signal LCC | Here |
|---|---|---|
| Number of conditionals | 32 | 64 or 128 |
| `null` at the end of a mast | The Tower manual warns it can repeat the default aspect for unrelated events | Sent only when the aspect changes |
| First "clear" after a new setup | By the manuals, no change, so nothing is sent | Counts as a change, so the signal gets its first aspect |
| After power-up | Uses remembered states | Also asks the layout for current states (§6) |
| `V1 only`, `V2 only`, "if True" / "if False" actions | In the Tower manual only | Included |
| Send then Send Next | In the Signal manual only | Included |

The Tower and Signal columns are from the manuals. None of it was tested on those nodes.

## 5. Additions

### 5.1 More variable sources

| Source | True when | Number is |
|---|---|---|
| `32` Line | the I/O line is on | line 1–16 |
| `33` Conditional | that conditional's value is true | conditional 1–128 |
| `34` Clock time | the fast clock is inside that time span | clock time 1–8 |
| `35` Started | startup has finished (§6). It never goes false | not used |
| `36` Track circuit | that received track circuit is at the variable's Track Speed | track circuit 1–8, or 1–64 on a 64 KB chip |

- **Track circuit** reaches every received track circuit. Sources `1`–`8` reach only the first
  eight, as on a Tower LCC, and are kept for that. A Number with no track circuit is never true.
- **Conditional** builds three-input logic without spending events or bus traffic (test 15).
  A `=> change` conditional can't be used this way, because its value lasts for one event.
- **Clock time** needs its own source. On a node that uses the library's fast clock, clock
  events never reach the normal event callback (§9), so pasting a clock event ID into a
  variable does nothing. The value follows the node's own copy of the clock, so it is also
  right after the clock is set or jumps.
- The *Clock* setting picks the clock: `0` none, `1` the default fast clock, `2` the real-time
  clock, `3` and `4` the two alternate clocks. A change takes effect at the next restart, because
  the library can't give back a clock it has set up.
- After login the node asks the clock for the time (its Query event), so clock times are known at
  startup. Until the clock has been heard from, clock times are unknown and change nothing.
- A clock time may cross midnight: from 22:00 until 06:00 works. "Until" is not included. A clock
  time from a time until the same time, or with an hour or minute that doesn't exist, is not used
  and never on. The defaults, 00:00 until 00:00, are not used.

### 5.2 Lines

Each line has a function: `0` unused, `1` input on when low (with pull-up), `2` input on when
high, `3` output high when on, `4` output low when on. Lines 1–8 are pins 1–4 and 7–10 of IO1,
lines 9–16 the same pins of IO2. On a v3.0 board line 16 is the Blue button's pin; on a v2.95
board lines 14 and 15 are the Blue and Gold buttons' pins (§2).

- An input sends its On and Off events when it changes, after its debounce time. This node's
  conditionals and outputs see those events too.
- An input on when high has no pull-down: on the RP2350 a pull-down can hold an input high
  (erratum E9), so whatever drives the line must drive it both ways.
- An input's first reading sends nothing. At startup it counts as an answer (§6). After that, a
  change that lasts the debounce time sends the event.
- An output follows its On and Off events: from the bus, from this node's conditionals and from
  its inputs.
- Time is in units of 10 ms: the debounce for an input (0 means 30 ms), or the pulse length for
  an output (0 holds until Off). A pulse starts again with another On, and Off ends it.
- An output that holds is remembered through a power cut (§8.3) and set again at once when the
  power comes back. A pulse output starts off.
- A variable whose source is a line follows the line, input or output.
- A line whose Function changes starts again: off, and an input not yet read.

### 5.3 Track circuits

A track circuit is eight consecutive events, one per speed, in the order of §4.1.

- **Received** (32, or 64 on a 64 KB chip): paste the sending circuit's Stop event into *Link*.
  Speeds 1–7 are the next seven event IDs. A variable watches one with Source `1`–`8`, or with
  Source `36` and its number (§5.1).
- **Sent** (8): a list of this node's own eight events per circuit, named by speed, to copy
  into conditional actions. The engine doesn't treat them specially.

## 6. Startup

The node remembers every variable, outcome and track circuit speed through a power cut (§8.3).
Remembered states can be wrong if a train moved or a turnout was thrown meanwhile, so the
node can also ask.

| At Startup | What it does |
|---|---|
| `0` Remember only | Restores states and sends nothing |
| `1` Ask the layout (default) | Restores, asks, then evaluates the groups whose variables changed |
| `2` Ask, then repeat | As `1`, then sends every outcome that still stands and hasn't been sent since power-up |

How asking works:
1. After login, send Identify Producer for each event the variables watch, 10 ms apart.
2. A reply of Producer Identified **Valid** updates the variables without evaluating anything,
   and sets an output that holds. Replies of Invalid or Unknown are ignored. The first reading of
   each line and clock time is treated like a reply. An event that really happened is handled as
   usual.
3. After the wait time (default 3 seconds past the last question), evaluate once. Every variable
   that changed has fired, unless its Trigger is None. *On Matching Event* also fires only if the
   variable changed. The `=> change` and `V1 AND then V2` functions don't trigger here, because
   they describe a moment, not a state.
4. From then on, Producer Identified replies are ignored. Any tool can cause them at any time,
   and they don't mean something happened.
5. Last, `Started` becomes true.

Option `2` helps when signals lose their aspect with the power. **It can also throw turnouts**,
because a route set yesterday may still stand. That is why it isn't the default.

While running, the node reports its events as Valid when they match a variable's state or a
standing outcome, so other nodes can ask it the same question.

## 7. Settings layout

All settings are in space 253 (0xFD). There are two layouts, one for each chip size (§8.1). They're
the same below 2048, apart from the track circuits received, which the 64 KB layout moves above its
128 conditionals. **Every setting has the same name in both CDIs,** so JMRI restores a file saved
from one build onto the other (§8.2).

### 7.1 Map

**32 KB chip**

| Start | Bytes | Contents |
|---|---|---|
| 0 | 127 | Node name (63) and description (64) |
| 127 | 1 | Reset Control: 238 normal, 255 write the factory defaults at the next start |
| 128 | 16 | Logic settings: At Startup (1), Wait for Answers in seconds (1), Clock (1), spare (13) |
| 144 | 192 | Unused: the track circuits received until v0.7 |
| 336 | 640 | Track circuits sent: 8 × 80. Description (16), eight events (64) |
| 976 | 192 | Clock times: 8 × 24. Description (16), spare (4), from hour, from minute, until hour, until minute (4) |
| 1168 | 640 | Lines: 16 × 40. Description (16), Function (1), Time (2), spare (5), On event (8), Off event (8) |
| 1808 | 240 | Spare |
| 2048 | 7,424 | **Conditionals 1–64:** 64 × 116 |
| 9472 | 768 | **Track circuits received:** 32 × 24. Description (16), Link (8) |
| 10240 | 19,728 | Reserved for EventScript (its 16-byte header and 7 × 2,816-byte slots) |
| 29968 | 1,712 | Spare |
| 31680 | 1,024 | Saved states: 4 × 256 (§8.3). Not in the CDI |
| 32704 | 64 | Protected region |

**64 KB chip**

| Start | Bytes | Contents |
|---|---|---|
| 0 | 144 | As on a 32 KB chip: node name and description, Reset Control, logic settings |
| 144 | 192 | Unused |
| 336 | 1,712 | As on a 32 KB chip: track circuits sent, clock times, lines, spare |
| 2048 | 14,848 | **Conditionals 1–128:** 128 × 116 |
| 16896 | 1,536 | **Track circuits received:** 64 × 24 |
| 18432 | 22,544 | Reserved for EventScript |
| 40976 | 23,280 | Spare, enough for 8 more script slots (22,528) |
| 64256 | 1,024 | Saved states: 4 × 256 (§8.3). Not in the CDI |
| 65280 | 192 | Spare |
| 65472 | 64 | Protected region |

Until v0.7 a 32 KB chip held 8 track circuits received at 144, saved states of 4 × 128 at 32128 and
8 script slots. A layout's track circuits outgrow 8 long before its conditionals outgrow 64, so v0.7
puts 32 after the conditionals, as on a 64 KB chip, and the saved states grow to hold their speeds.
That leaves room for 7 script slots. The settings version is 0xA2 from then on (§8.2).

Until v0.5 the plan, never built, kept the first 32 KB the same on both chips and put conditionals
65–128 at 32768. That would have given JMRI a second list of conditionals and a second list of
track circuits, with other names. A setting's address doesn't need to survive a change of chip,
because the new chip is filled from a JMRI file (§8.2); its name does.

Clock, the clock times and the lines came into `CDI.xml` in phase L3. Their defaults were written to
the chip from the start, so nothing moved or was reset. The clock times' spare bytes moved from the
end to the front then, so that CDI.xml needs no empty group; nothing had been stored there.

### 7.2 One conditional (116 bytes)

| Offset | Bytes | Setting |
|---|---|---|
| 0 | 32 | Description |
| 32 | 1 | Group Function |
| 33 | 20 | Variable 1: Trigger (1), Source (1), Track Speed (1), Number (1), true event (8), false event (8) |
| 53 | 1 | Logic Function |
| 54 | 20 | Variable 2, the same |
| 74 | 1 | Action when True |
| 75 | 1 | Action when False |
| 76 | 2 | Delay Time |
| 78 | 1 | Delay Units |
| 79 | 1 | Retriggerable |
| 80 | 36 | Actions 1–4: Send (1) and Event (8) each |

### 7.3 Default event IDs

Each event setting starts with its own unused ID: the node ID followed by a fixed number.
Fixed numbers mean the 64 KB layout never renumbers the first 64 conditionals.

| Number | Setting |
|---|---|
| 0x0100 + (line − 1) × 2 | Line On; Off is the next one |
| 0x0200 + (circuit − 1) × 8 + speed | Track circuits sent |
| 0x1000 + (conditional − 1) × 8 + n | n = 0–3: V1 true, V1 false, V2 true, V2 false; n = 4–7: actions 1–4 |
| blank | Track circuits received: Link |

### 7.4 Live status

Read-only, served from memory, in **space 253 starting at 1,048,576 (0x100000)**. That is above
the largest chip, so it can't collide with settings. A separate space would be tidier, but the
library rejects every space number it doesn't know (§9).

| Offset | Bytes | Engine |
|---|---|---|
| 0 | 1 | State: `0` starting, `1` asking the layout, `2` running, `3` stopped, settings unreadable |
| 1 | 1 | Conditionals in use |
| 2 | 2 | Events consumed |
| 4 | 2 | Events produced |
| 6 | 2 | Events that did not fit (§9) |
| 8 | 2 | Events lost because a queue was full |
| 10 | 1 | Last conditional stopped by the chain limit, 0 = none |
| 11 | 1 | Last conditional paused by the rate limit, 0 = none |
| 12 | 2 | Fast clock hour and minute, 255 = not known |
| 14 | 1 | Failed state saves |
| 15 | 1 | Settings chip size in KB |
| 16 | 8 | Last event handled |
| 24 | 16 | Lines 1–16: `0` off, `1` on, `2` not used or not read yet |
| 40 | 8 | Clock times 1–8: `0` off, `1` on, `2` not used or not known |
| 48 | 16 | Spare |

Then, from offset 64, 8 bytes for each conditional, 64 or 128 of them: V1 (1), V2 (1), value (1), outcome standing (1),
delay left in ms (4). The first four read `0` false, `1` true, `2` unknown or none. Until phase L3 the
conditionals started at offset 32; nothing is stored here, so only JMRI's cached CDI had to be cleared.

### 7.5 Notes for the CDI and firmware

- Names in `CDI.xml` follow §4.1, which follows the manuals' wording.
- Set `address_space_config_memory.highest_address` to the end of the live status. It is
  `I2C_DEVICESIZE - 1` on the other nodes, and the library refuses reads above it.
- The node's write function must refuse anything past the last setting, including the saved
  states, the protected region and the live status. The library's own check no longer does. The
  firmware refuses reads between the settings and the live status too.
- Reset Control works on this node. The other nodes store the setting but never act on it.
- `cdi_layout.h`'s `CDI_SPACE_253_END` becomes the end of the live status, so it can't be used
  for the Standard's §7 check. Check each segment's own `_END` instead.
- The engine reads a value that a setting doesn't have, such as 255 from an erased chip, as that
  setting's default. So an erased conditional is Blocked.
- `CDI.xml` is the 32 KB layout. The firmware's `tools/make_from_cdi.py` makes `CDI_64KB.xml` from
  it, with both layout headers and both `_cdi_data[]` arrays; `I2C_DEVICESIZE` picks one at build
  time. The 64 KB CDI has the same segments in the same order: Track Circuits Received starts at
  16896 and has 64, and Conditionals and their status entries have 128.
- Settings take effect when JMRI sends Update Complete, or 3 seconds after the last write.
  Only conditionals that changed lose their states and delays. Events that the change brought into
  use are then announced, 10 ms apart.

## 8. Storage: EEPROM and FRAM

### 8.1 Which chip

IC5 is an 8-pin, 3.9 mm wide I²C part, and the chips below share its pinout.

| Chip | Type | Size | Supply | Rated writes | Wait after a write | Fits |
|---|---|---|---|---|---|---|
| 24LC256 | EEPROM | 32 KB | 2.5–5.5 V | over 1 million per 64-byte page | 5 ms max | Fitted today |
| 24LC512 | EEPROM | 64 KB | 2.5–5.5 V | over 1 million per 128-byte page | 5 ms max | Yes, all v3.x boards |
| MB85RC256V | FRAM | 32 KB | 2.7–5.5 V | 10¹² per byte | none | Yes, all v3.x boards |
| MB85RC512T ¹ | FRAM | 64 KB | 1.8–**3.6 V** | 10¹³ per byte | none | 3.3 V only |

¹ From Fujitsu's product listing; its datasheet wasn't available. Check it before ordering.

Order the narrow version: Microchip's `/SN` (3.9 mm), not `/SM` (5.28 mm). Fujitsu also sells the
MB85RC256V in a wider 208 mil package; the one to buy is 150 mil.

> **Check J16 before fitting a 3.6 V part.** The v3.0 and Lite boards and the 1206 version of
> v3.1 have a "NVM Power Sel" jumper (J16) that can put 5 V on IC5. That is above a
> 3.6 V chip's absolute maximum and can destroy it. Set J16 to 3.3 V first. The 0805 version of v3.1 has no J16 and is always 3.3 V.

**Recommendation:** build for 32 KB first, since every board has it. Fit a 24LC512 when a layout
needs more than 64 conditionals or 32 received track circuits. 64 KB is the most that today's drivers can address.

**128 KB: a possible later enhancement, optional and not planned.** The one layout converted so far
fits 64 KB. IC5's pads take 1 Mbit chips in the narrow SOIC-8, and four of the five checked work with
the board as built (checked 2026-12-16 against IC5's footprint and wiring and the datasheets):

| Chip | Type | Supply | Pins 1 / 2 / 3 | When a pin is left open | Page | Works on IC5 as built |
|---|---|---|---|---|---|---|
| MB85RC1MT | FRAM | 1.8–**3.6 V** | NC / A1 / A2 | A1, A2 and WP pulled low inside; writes allowed | none | Yes, 3.3 V only |
| FM24V10 | FRAM | 2.0–**3.6 V** | NC / A1 / A2 | A1, A2 and WP pulled low inside | none | Yes, 3.3 V only |
| CAT24M01**W** | EEPROM | 1.8–5.5 V | NC / A1 / A2 | A1, A2 and WP pulled low inside | 256 bytes | Yes. `W` is the 150 mil body; `X` is 208 mil and doesn't fit |
| M24M01-R (SO8N) | EEPROM | 1.8–5.5 V | DU / E1 / E2 | E1 and E2 read as 0; writes allowed | 256 bytes | Yes, with JP8 open: ST allows pin 1 only on ground |
| 24LC1025 (SN) | EEPROM | 2.5–5.5 V | A0 / A1 / A2 | Nothing pulls them: A0, A1 and WP must be tied, and A2 held high | 128 bytes | **No.** JP6 can hold A2 high, but WP can only be tied high, which protects the whole chip, and left open it floats |

The FRAMs are rated for 10¹³ (MB85RC1MT) and 10¹⁴ (FM24V10) writes per byte. The MB85RC1MT is the
1 Mbit version of the MB85RC256V. Microchip's AT24CM01 has the same pins and pull-downs as the
CAT24M01 by Microchip's pin descriptions, so it likely works too, but its datasheet hasn't been read.

A 1 Mbit address needs 17 bits, and the 17th goes in the I²C device byte, so each chip answers as two
64 KB halves: the four that work at 0x50 and 0x51, the 24LC1025 at 0x50 and 0x54. Nothing else is
on I²C1, so 0x51 is free. Firmware that knows only 0x50 sees the lower half.

**What it would hold,** doubling the 64 KB layout: 256 conditionals and 128 received track circuits,
with the settings ending at 34,816. A saved state would need 330 bytes, so records of 512, and about
94 KB would be left for EventScript, room for 33 slots. The settings would load in about 1 s at
400 kHz.

**What would limit it before the chip does:**
- The 255 events of each kind that the library can list (§9). The layout converted so far produces
  159 events from 120 conditionals, so a layout like it fills the produced list at about 190
  conditionals. Events past that still work but aren't listed.
- The engine counts conditionals and track circuits in a byte, so 255 at most, and its saved states
  hold 128 conditionals (`LOGIC_MAX_CONDITIONALS`).
- One consumer range for each received track circuit, 130 with the clock's two. That count is the
  node's own setting (`USER_DEFINED_CONSUMER_RANGE_COUNT`), and the library's index allows 255.

**Work it would need:**
- **Driver:** the EEPROM library takes 16-bit addresses and stops at 64 KB, so the driver would treat
  the chip as two 64 KB devices at 0x50 and 0x51. The FRAM library has a class with 32-bit addresses
  (`FRAM32`). The chip size check (§8.2) would test for 128 KB too.
- **Engine:** wider counts and larger saved states, with its tests.
- **Node:** a third layout in `logic_settings.h`, a third CDI made by `make_from_cdi.py`, a third
  firmware image name (§8.2), and the PC tests built for a third size. On the two EEPROMs a saved
  state is written in 256-byte pages.

### 8.2 Changing the chip

1. Save the node's settings to a file from JMRI.
2. Fit the chip, set `I2C_DEVICESIZE` (32768 or 65536) and `EXTERNAL_EEPROM` or `EXTERNAL_FRAM`
   in `BoardSettings.h`, and build.
3. **Give the node its ID again** with the `N` and `Y` serial commands. The ID is stored at the top
   of the chip, so a new chip has none, and one moved to the other build size isn't found.
4. Clear JMRI's CDI cache. The two builds' CDIs differ but their SNIP versions don't, so JMRI would
   show the old one.
5. Restore the settings from the file. With the same node ID, all event IDs stay the same.

Step 5 relies on JMRI matching settings by name; try it on the bench before relying on it. From
32 KB to 64 KB every setting is found: the track circuits received move, but keep their names.

The two builds' firmware images name different boards, `node-v3.0` and `node-v3.0-64kb` (or
`node-v2.95`…), so an update over LCC refuses an image built for the other chip size. Without
that, a 32 KB image would be taken by a 64 KB node, miss its node ID and write its own defaults
over the conditionals.

**The firmware checks the chip size at boot.** A 64 KB build on a 32 KB chip doesn't fail: the
chip ignores the top address bit, so whatever the build keeps above 32 KB, such as the saved
states and the node ID, silently lands 32 KB lower. The check
reads the last byte of the expected size and the last byte of its first half. If they're equal, it
writes a different value to the last byte, reads the other again and puts the old value back. If the
other changed too, the chip is too small. Only the last byte is ever written, and this layout
doesn't use it. If the chip is too small or doesn't answer, the engine stays stopped, settings writes
are refused, and the console and status page say so.

### 8.3 Saving states

Two kinds of data share the chip, with very different needs:

| Data | Changes | Size |
|---|---|---|
| Settings | Only when someone edits them | 10 KB, or 18 KB on a 64 KB chip |
| States | With every train movement | 256 bytes |

One state record is 256 bytes on either chip: sequence number (4), variables at 2 bits each for
128 conditionals (64), outcomes at 2 bits each (32), track circuit speeds at one byte each (32), the
lines that are outputs holding on, one bit each (2), spare (118), CRC (4). On a 64 KB chip it has
64 speeds and 86 spare bytes. The node writes the four records in turn and at boot uses the newest one with a
good CRC, so a power cut during a write loses only that write.

The two-bit codes are `0` false, `1` true and `2` unknown or none. Code `3` is also true, with one
more fact: for Variable 2 of `V1 AND then V2`, that V1 was true first; for an outcome, that it came
from the chain above (§4.7). An outcome is restored only if the value behind it still holds.

**When not to save.** The firmware saves only when no events are waiting in the engine's queue, and
never before startup (§6) is finished. The answers from the layout change variables before anything is
evaluated. If those variables were saved and the power failed again, the same answers would no
longer count as a change, and the mast would keep the wrong aspect.

| | EEPROM | FRAM |
|---|---|---|
| When to save | 3 s after the last change, at most 10 s after the first | Right after the change, at most every 100 ms |
| Lost in a power cut | Up to 10 s of changes | Up to 100 ms |
| Life, if states never stop changing | About 11,000 hours | No practical limit |

The EEPROM life is 1 million writes × 4 records × 10 seconds. At 10 hours a week of nonstop
changes, that is about 20 years. Four records are used because a chip wears a whole page on
every write, even a partial one, and 128 bytes is the larger page size. The figure also needs each
page to be written in one go (§8.5): the node writes 64 bytes at a time on a 32 KB chip and 128 on
a 64 KB one, so a record is four writes on a 32 KB chip and two on a 64 KB one.

### 8.4 Where FRAM is useful

**Useful:**
- **Saved states.** They're current to within 100 ms of a power cut instead of 10 s. This matters
  most for events nobody can be asked about after a restart, such as a push button or a
  train's direction. Detectors and turnouts that answer §6's questions recover without FRAM.
- **EventScript's retained variables,** later: counters, train counts and timers that change often.
- **Delays that survive a power cut,** if ever wanted. Saving the time left every second would wear
  out an EEPROM and means nothing to FRAM.
- **Shorter stalls.** The main loop doesn't wait 5 ms or more for each page.

**Not useful:**
- **Settings and script text.** They're written by hand, a few times a day at most.
- **Boot time.** Reading is limited by the I²C speed, the same for both.

**So:** start with EEPROM and "Ask the layout". Fit FRAM to a node whose logic depends on
buttons or sequences, or once EventScript keeps counters. The v3.1 schematic notes that FRAM
costs more.

### 8.5 Driver work this needs

| Work | Why | Phase |
|---|---|---|
| Remove the 10 ms wait on **reads** | Only EEPROM writes need one. Loading 9.5 KB takes about 2.4 s with it, and a full 64 KB about 16 s | L2, done |
| Run I²C at 400 kHz | The nodes use the default 100 kHz. With no read wait, 9.5 KB then loads in about 0.25 s, and 64 KB in under 2 s | L2, done; passed on the bench |
| Chip size check (§8.2) | Prevents silent overwriting | L2, done |
| Write whole pages | On a Pico 2 the Tillaart library cuts every write into 30-byte pieces. The chip wears a whole page for each, so a saved state would cost three times the life | L2, done for states and defaults |
| Load script text only when it's compiled | Keeps boot short | with EventScript |
| Report FRAM failures | With the Tillaart library, the driver's FRAM branch reports success even if the chip is missing | L5 |
| No write wait on FRAM | The helper waits 10 ms on every write, whatever the chip | L5 |

**400 kHz passed on the bench** (2026-12-13, one board): the whole settings read back without a
difference, ten times over, with the board's 10 kΩ pull-ups (R13, R14). Microchip's datasheet suggests
10 kΩ for 100 kHz and 2 kΩ for 400 kHz, so a board that fails the console's `v` check needs smaller
ones, or 100 kHz, where the load takes about 1 s without the wait.

**Address and write-protect pins.** Jumpers JP6 (A2), JP7 (A1), JP8 (A0) and JP9 (WP) connect those
pins to the supply when closed. Leave all four open, for every chip in §8.1 that works on IC5. The
schematics show nothing holding the pins low when open. The FRAM datasheets read say the chip pulls its
address pins down inside, and so do the CAT24M01's and M24M01-R's, but Microchip says to tie them to one
side. Today's boards work, but pull-down resistors would be a good addition to the next board. With them
on A0, A1 and WP, it could also take a 24LC1025, with JP6 closed (§8.1).

## 9. LCC library limits the firmware must handle

These come from reading the vendored OpenLcbCLib (PixelLights' copy, 2026-12). They have not been tested
on a bench. The library is never edited in place, so fixes go upstream.

| Fact | What the firmware does |
|---|---|
| A node never receives its own events | The engine returns them itself (§4.8) |
| Address spaces outside a fixed list are rejected | Live status is in space 253 (§7.4) |
| Clock events are kept from node 0's event callback when broadcast time is compiled in | Clock times use the library's clock (§5.1) |
| The counter used to list a node's events is 8 bits, so 256 or more events would list forever | Register at most **255 consumed and 255 produced**, and report the rest on the status page |
| The consumer callback gives only the first match | Use `on_pc_event_report`, which sees every event. The engine checks each one against every variable. Pass events that carry a payload to it as well |
| There is no function to send Identify Producer | Use `OpenLcbApplication_send_event_with_mti()` with `MTI_PRODUCER_IDENTIFY` |
| Sending returns false when the buffer is full | The engine keeps a queue of 128 outgoing events and retries. It counts any that don't fit |
| Event lists are sized per node | `USER_DEFINED_NODE_BUFFER_DEPTH` 1, producer and consumer counts 255, consumer ranges 66, producer ranges 2 |
| Setting up a clock consumer registers two consumer and two producer ranges of 32,768 events | The firmware registers the consumer ranges again whenever it rebuilds its lists, and never clears producer ranges |

Only events in use are registered, each once, however many conditionals share it. In use means
the conditional isn't Blocked, its function uses the variable, the variable's source is its own
events, and, for an action, Send isn't None. A received track circuit registers as one range of
eight, or as eight single events if its link isn't a multiple of 8.

64 conditionals could in theory reach 256 of each kind, though shared events make that
unlikely. 128 could pass it: the node then registers 255 and reports the rest (test 24), and those
still work unless a gateway filters them. The 8-bit counter should be fixed upstream. The one
layout converted so far, 120 conditionals, needs 60 consumed and 159 produced, with 38 ranges.

## 10. Firmware structure

- **The engine is written:** [`logic_engine.h`](logic_engine/logic_engine.h) and
  [`logic_engine.c`](logic_engine/logic_engine.c) in this repo, plain C with no Arduino or LCC
  includes. Change it here; each node that uses it gets a copy, as with `StandardVersion.h`.
  Another node could use it later for a few local conditionals.
- **In:** an event, a line or clock time going on or off, and the time in milliseconds.
  **Out:** send an event, and "states changed". Output lines follow the events sent and received,
  which is the firmware's job.
- **Size on a Pico 2:** 5.4 KB of program and 31 KB of memory for 128 conditionals. With all 128 in
  use, one event should take about 0.2 ms. That is worked out from the number of instructions,
  not measured on a board.
- **Core 0** runs it from `loop()`, a few events per pass, and never waits. Callbacks only add to
  the queue, which holds 512. Core 1 has nothing to do but feed the watchdog.
- **The node around it** is in `LCC_RPiPico_Logic`. `logic_node.c` there does the event lists, startup,
  saved states and status page, in plain C too. `callbacks.cpp` connects it to the LCC library.
- **The whole firmware on a Pico 2** takes 168 KB of program and 83 KB of memory, or 94 KB built
  for a 64 KB chip.
- Everything else follows [`LCC_NODE_STANDARD.md`](LCC_NODE_STANDARD.md): file layout, watchdog,
  deferred writes, firmware upgrade over LCC, serial commands and version fields. The SNIP model is
  "Logic Controller".

## 11. Test cases

Tests 1–20 and 23 run automatically on a PC and pass:

```
py -3 logic_engine/test/run_tests.py
```

It takes about a minute and needs nothing installed beyond the arduino-pico boards package. It also
gives random conditionals and events to the engine and to a separate model of §4 to §6
([`logic_model.py`](logic_engine/test/logic_model.py)) and checks that both send the same events
at the same times. They agreed on 20,000 cases. Both were written from this document, so that
doesn't show that the document matches a real Tower or Signal LCC. None of this ran on a board.

"–" means nothing is sent. `X/x` means "true event X, false event x". Unless noted, triggers are
On Variable Change, actions are sent Immediately, Action when True is Send then Exit Group and
Action when False is Evaluate Next.

**1. Three-aspect mast.** Group: `V1 only` Bocc/Bclr → RED; `V1 only` Cocc/Cclr → YEL; `null` → GRN.

| Event | Bclr | Cocc | Bocc | Cclr | Cocc | Bclr | Cclr | Cclr | unrelated |
|---|---|---|---|---|---|---|---|---|---|
| Sent | GRN | YEL | RED | – | – | YEL | GRN | – | – |

**2. The same mast, On Matching Event.**

| Event | Bocc | Bocc | Cocc | Bclr | Bclr |
|---|---|---|---|---|---|
| Sent | RED | RED | – | YEL | – |

**3–6. Single conditionals,** V1 = A/a, V2 = B/b.

| # | Function | Events → sent |
|---|---|---|
| 3 | AND → X | A –, B **X**, B –, b –, B **X** |
| 4 | OR → X | A **X**, B –, a –, b –, B **X** |
| 5 | XOR → X1 if True, X0 if False; both actions Send then Exit | A **X1**, B **X0**, a **X1**, b **X0** |
| 6 | AND => change → X | A –, B **X**, B –, a **X**, b – |

**7. Direction.** C1: A/a AND then B/b → EAST. C2: B/b AND then A/a → WEST. Both are single.

| Event | A | B | a | b | B | A | b | B | b | a |
|---|---|---|---|---|---|---|---|---|---|---|
| Sent | – | EAST | – | – | – | WEST | – | EAST | – | – |

**8. Trigger None.** A/a AND EN/en → X, with V2's trigger None.
A –, EN –, a –, A **X**, en –, a –, A –.

**9. Delay.** `V1 only` A/a, On Matching Event, 1 s, X After delay. A at 0 ms and 600 ms: X goes out at
1600 ms if Retriggerable, at 1000 ms if not. A at 3000 ms and a at 3500 ms: nothing is sent.

**10. Crossing gate.** Three singles, each `V1 only` APP/CLR. C1 and C2 have both actions set to Send then Exit.
- C1, 3 s: FLASH_ON Immediate if True; GATE_DOWN Delayed if True; GATE_UP Immediate if False.
- C2, 4 s: FLASH_OFF Delayed if False.
- C3, 30 s, On Matching Event, Retriggerable: CLR Delayed if True.

| Case | Events | Sent |
|---|---|---|
| a. Normal | APP at 0 s, CLR at 10 s | FLASH_ON 0, GATE_DOWN 3, GATE_UP 10, FLASH_OFF 14 |
| b. Train backs out | APP at 0 s | FLASH_ON 0, GATE_DOWN 3, CLR 30, GATE_UP 30, FLASH_OFF 34 |
| c. Short approach | APP 0, CLR 1, APP 3, CLR 8 | FLASH_ON 0, GATE_UP 1, FLASH_ON 3, GATE_DOWN 6, GATE_UP 8, FLASH_OFF 12 |

Case b works only because the node's own CLR comes back to it (§4.8).

**11. Six-turnout route.** C1 Group, `V1 only` R/r, Send then Send Next → T1 T2 T3 T4. C2 Last, `V1 only`, blank
events → T5 T6. R **T1–T6**, r –, R **T1–T6**.
**11b.** The same with C2 set to `null`: r wrongly sends T5 and T6. This is the mistake §4.7 warns about.

**12. Ladder.** Three in a group, all Send then Evaluate Next: R/r → a, b; R/r → c; S/s → d.
R **a, b, c**; S **d**; r –; R **a, b, c**.

**13. Track circuit.** Mast: Bocc/Bclr → STOP, TX+0; circuit 1 at Stop → APPROACH, TX+5; `null` → CLEAR, TX+7.

| Event | RX+7 | RX+7 | RX+0 | Bocc | RX+7 | Bclr |
|---|---|---|---|---|---|---|
| Sent | CLEAR, TX+7 | – | APPROACH, TX+5 | STOP, TX+0 | – | CLEAR, TX+7 |

**14. Loop.** C1: P/Q → Q. C2: Q/P → P. After one P from the bus, the node sends 65 events and then stops.
The status page names the conditional.

**15. Three inputs.** C1: A/a AND B/b, no actions. C2: Conditional 1 AND C/c → ALL.
C –, A –, B **ALL**, b –, B **ALL**.

**16. Enable gate.** Test 1's mast, preceded in the group by `V1 only` ON/off, True: Evaluate Next, False: Exit Group.
Bocc –, ON **RED**, off –, Bclr –, ON **GRN**.

**17. Turnout request.** AND; V1 = REQ with a blank false event, On Matching Event; V2 = CLEAR/OCC, trigger None. Both
actions Send then Exit: THROW Immediate if True, DENY Immediate if False.

| Event | CLEAR | REQ | REQ | OCC | REQ | REQ | CLEAR | REQ |
|---|---|---|---|---|---|---|---|---|
| Sent | – | THROW | THROW | – | DENY | DENY | – | THROW |

**18. A delay lost to a takeover.** Group: Bocc/Bclr → RED; `null`, 2 s, GRN After delay.
Bclr at 0 s, Bocc at 1 s, Bclr at 5 s: RED at 1 s and GRN at 7 s. There is no GRN at 2 s.

**19. Startup,** test 1's mast, power lost after Bclr and Cocc (yellow standing).

| Answers from the layout | At Startup 1 | At Startup 2 |
|---|---|---|
| Bclr, Cocc valid (nothing moved) | – | YEL |
| Bocc, Cclr valid | RED | RED |
| none, on a new node | – | – |

**20. Rate limit.** `V1 only` P/p, On Matching Event, 10 ms, P After delay. One P from the bus: the node sends
50 events and stops. The status page names the conditional. A P during the next 5 seconds does
nothing; one after that starts the loop again.

**23. Editing.** Three singles: A/a, 2 s, X After delay; B/b → Y; C/c, 2 s, Z After delay. A and C at 0 s. At
1 s, edit the second and third. X still goes out at 2 s. The third one's delay is lost, so Z never
goes out. Changing only a Description loses nothing.

**The node's own tests** are in `LCC_RPiPico_Logic/test` and run the same way, once for each
chip size:

| # | Test | On a PC |
|---|---|---|
| 1, 10, 19 | Mast, crossing gate and startup, from stored settings, through the LCC library and a simulated CAN bus | Passes |
| 24 | 256 or more events | Passes for the node's lists; the library's side isn't tested |
| 25 | A build for a bigger chip than the one fitted | Passes for each build on a chip half its size |
| 26 | Power cut during a state save | Passes, at every page |
| 21 | A clock time across midnight and after the clock jumps; through the library, the clock's Report Time events | Passes |
| 22 | Lines with debounce and pulse; through the library and simulated pins | Passes |
| 27 | A Signal LCC node on both ends of a track circuit | Needs the bench, phase L3 |

**21. Clock times.** 1: 22:00 until 06:00 → NIGHT if true, DAY if false. 2: 08:30 until 09:00 → BRK.
3: 10:00 until 10:00, 4: 25:00 until 06:00, both never on. The clock first says 21:59: that is a
change, so DAY. 22:00: NIGHT. 23:59, 00:00, 05:59: –. 06:00: DAY. It jumps to 08:45: BRK, and to
23:00: NIGHT. At startup with asking, a clock reading before the evaluation only updates the
variable, and NIGHT goes out at the evaluation.

**22. Lines.** 1 input on when low, debounce 30 ms, In1/in1; 2 input on when high, 50 ms, In2/in2;
3 output high when on, holds, Out3/out3; 4 output low when on, 200 ms pulse, P4/p4. Conditionals:
In1/in1 → Out3; line 2 → X; line 3 → ON3 if true, OFF3 if false. Line 1 goes low: In1, Out3 and
ON3 30 ms later, and line 3 goes high. A 10 ms bounce: –. Line 2 goes high: In2 and X 50 ms later.
out3 from the bus: OFF3. P4: line 4 low for 200 ms; another P4 in the pulse starts it again; p4
ends it. Out3, then a power cut: line 3 is high at once, line 4 is not. At startup with asking, the
outputs' events are asked about, and an answer of Out3 sets line 3.

## 12. Build phases

| Phase | Work | Done when |
|---|---|---|
| L1 | Engine in C, on a PC | **Done 2026-12-12:** tests 1–20 and 23 pass |
| L2 | Node: 64 conditionals, track circuits, CDI, states, startup, live status, registering events | **Done 2026-12-13:** passes on a PC, and a mast and a crossing gate ran on the bench from JMRI |
| L3 | Clock times and lines; a converter that gathers the conditionals of other nodes from JMRI backups into one file to restore onto this node; track circuits with a Signal LCC-32H | Tests 21, 22 and 27 pass, and a layout's conditionals run here. **Lines, clock times and the converter written 2026-12-13,** pass on a PC. One layout's backups need 120 conditionals and 38 received track circuits, so **the 64 KB build came forward from L5,** written 2026-12-13: it passes on a PC and builds. A v2.95 board became an option the same day (§2), and **on 2026-12-14 the 64 KB build ran on one:** the layout's 120 conditionals, converted, were restored and read back, and the README's bench parts F (lines) and G (a fast clock) passed |
| L4 | Masts on NeoPixel strings, as a Signal LCC-32H drives them, so its masts can move here too | Its own document, `signal_node_spec.md` in `LCC_RPiPico_Signal`, written from the 32H's settings first. **Firmware done 2026-12-14; on 2026-12-16 its bench test passed** on a v3.0 board with the 32 KB build: this node's parts A to G, and a mast and a lamp head on WS2811 boards with a 32H's backup restored. Left: a WS2812 string, and a 32H's masts on the layout |
| L5 | FRAM driver fixes. The 64 KB build came forward to L3 | Tests 24–26 pass on each chip |
| L6 | EventScript on the same node | Its own roadmap |

## 13. Decisions

The engine was built with the recommended choice for each, so these can still change. 1 to 4 are
small changes in the engine and its tests; 5 to 7 only matter from phase L2 on.

1. **Default startup:** ask the layout, don't repeat (§6).
2. **An unchanged outcome isn't sent again,** for single conditionals as well as masts (§4.5).
3. **The first event counts as a change** even when it says "false" (§4.2).
4. **An exiting false conditional blocks the ones below it** (§4.4).
5. **Lines are part of this node.** Built in phase L3.
6. **32 KB first,** 64 KB brought forward to phase L3 for a layout that needs it. 128 KB is a possible
   later enhancement, optional and not planned (§8.1).
7. **Name:** `LCC_RPiPico_Logic`.
8. **32 received track circuits on a 32 KB chip,** after the conditionals, at the cost of one of
   EventScript's 8 script slots there (§7.1). Decided 2026-12-14.

Two points would be worth asking RR-CirKits or the LCC users group, because the manuals are unclear:
whether a *single* `V1 OR V2` sends again when the second variable also becomes true, and what
the Tower does after "Evaluate Next" with a conditional that the event didn't trigger.

## 14. Notes for EventScript

Found while writing this; the EventScript documents haven't been changed.

- **Status space 0x50 won't work** with the library as it is (§9). It needs an upstream change or the
  approach in §7.4.
- **A script's own events don't come back** from the library. The language spec's §5.4 and the examples
  assume they do, so the engine must return them, with loop protection.
- **Scripts and conditionals would share one queue,** so they can trigger each other.
- **The region here starts at 10240,** with room for 7 slots, or 18432 on a 64 KB chip, not the CDI sketch's
  example base of 4096.
- **Chip sizes:** retained variables are where FRAM helps most (§8.4).

## 15. Sources

- *Signal LCC Manual*, RR-CirKits, rev e, January 2026: logic, masts and track circuits.
- *Tower LCC Manual*, RR-CirKits, rev f, August 2020: logic, actions and ladder groups.
- Datasheets read: Microchip 24LC256, 24LC512, 24LC1025; Fujitsu MB85RC256V, MB85RC1MT; Cypress FM24V10.
  For §8.1's 128 KB chips, on 2026-12-16: Microchip 24LC1025 (DS20001941M), Infineon FM24V10, RAMXEED
  MB85RC1MT, ST M24M01-R and onsemi CAT24M01; Microchip's online pin descriptions for the AT24CM01.
- Board netlists exported 2026-12-12 from the KiCad projects: v3.1 (0805 and 1206), v3.0D, v3.0B and
  Lite v3B.
- Layouts in §7.1 and §7.2 were checked with `cdi_to_c_array.py --layout`.
