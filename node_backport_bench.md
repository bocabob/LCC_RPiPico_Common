# Node backport: bench checklist

**Written 2026-12-09.** One list for every bench check the backport still needs ([`node_backport_plan.md`](node_backport_plan.md)),
gathered from its per-phase and per-node lists. Clock_Lights, Roundhouse and Turntable took Phases 1-6 on 2026-12-08
(built, not benched); NodeTest took Phase 1. PixelLights, the pilot, passed its bench on 2026-12-08: the plan has its
console lines, which are what a pass looks like here too.

Steps A-E are for each of the three nodes, in order. A step's sub-bullets name what one node adds to it. The steps
that wipe the configuration are last (E). NodeTest has its own short list at the end.

**Results:** paste the console lines, or tell Claude. Where each node stands is in the table below, the notes are
under [Results](#results) at the end, and the plan's status table says "benched <date>" once a phase passes.

| Steps | Clock_Lights | Roundhouse | Turntable |
|---|---|---|---|
| A (1): USB upload | passed 2026-12-09 | passed 2026-12-10 | passed 2026-12-10 |
| B (2-3): the bus | passed 2026-12-09 | passed 2026-12-10 | passed 2026-12-10 |
| C (4-7): the watchdog | passed 2026-12-09 | passed 2026-12-10 | passed 2026-12-10 |
| C (8): the long runs | passed 2026-12-09 | passed 2026-12-10 | passed 2026-12-10 |
| D (9-15): upgrade over LCC | passed 2026-12-09 | passed 2026-12-10 | passed 2026-12-10 |
| E (16-17): the wipes | passed 2026-12-09 | passed 2026-12-10 | passed 2026-12-10 |
| F: if easy | passed 2026-12-09 | (none for it) | |

## Done without the bench

- **The Flash Size guard** (Phase 2): a build with "4MB (no FS)" must stop at the `#error`. **Done
  2026-12-09** for Clock_Lights, Roundhouse and Turntable (arduino-cli, `flash=4194304_0`): each stopped there, with
  that one error.
- **Turntable's two breakouts** both build, and each image's marker names its breakout (2026-12-08).
- **Phase 4** (appended settings) was benched on the pilot only, with a throwaway build, by the plan. **Phase 5** is a
  build check: every build since has passed it.

## The images

On the Desktop, in `node_bench\`, one folder per node. Load them with JMRI's Download Firmware (step D).

| File | What | Bytes | CRC-32 | `built=` |
|---|---|---|---|---|
| `clock_lights\1_good_Clock_Lights_08b6a956.bin` | Clock_Lights' backport | 1,149,692 | `896219ed` | Dec 8 2026 16:09:56 |
| `clock_lights\2_other_product_PixelLights.bin` | another node's image | 178,932 | `7f0c9763` | |
| `clock_lights\3_uf2_Clock_Lights.uf2` | the backport as a `.uf2` | 2,299,904 | | |
| `roundhouse\1_good_Roundhouse_b837256.bin` | Roundhouse's backport, with the door fix | 174,852 | `a672a2e1` | Dec 8 2026 17:32:38 |
| `roundhouse\2_other_product_PixelLights.bin` | another node's image | 178,932 | `7f0c9763` | |
| `roundhouse\3_uf2_Roundhouse.uf2` | the backport as a `.uf2` | 350,720 | | |
| `turntable\1_good_Turntable_spi_a361451.bin` | Turntable's backport, SPI breakout | 306,604 | `be4dcbea` | Dec 10 2026 10:44:44 |
| `turntable\2_other_product_PixelLights.bin` | another node's image | 178,932 | `7f0c9763` | |
| `turntable\3_uf2_Turntable_spi.uf2` | the backport as a `.uf2` | 613,888 | | |
| `turntable\4_other_breakout_Turntable_parallel_a361451.bin` | the parallel breakout's build | 276,644 | `f48659b2` | Dec 10 2026 10:49:56 |

Turntable's were built on 2026-12-10 for the bench, from the repo as committed (`a361451`, no uncommitted change):
the SPI breakout (`NodeConfig.h`), and in `BoardSettings.h` `FULLSTEPS 400`, `STEPPER_GEARING_FACTOR 1` and
`DRIVER_BOARD_STEPPING 16`, 6,400 steps a turn. The bench is the SPI breakout and the layout the parallel one; the
bench's stepper motor is not geared, and the layout's gearing is 15 (the user, 2026-12-10). The stepping only
multiplies the firmware's step counts: the TMC2209's own microstepping is set by the board, not by the firmware.
Don't load the earlier sets:
- `turntable\old_2026-12-08\`: the parallel breakout's `NodeConfig.h` and a gearing of 15;
- `turntable\old_2026-12-10_400x8\`: `FULLSTEPS 400` with a stepping of 8, so every move goes half way;
- `turntable\old_2026-12-10_200x8\`: `FULLSTEPS 200` with a stepping of 8, a quarter (the user, after loading it).

If the breakout or the stepper settings change again before step D, the images must be built again.

The node reports a `.bin`'s CRC-32 when it receives it, and the same CRC for the image once it runs.

## A. Load it over USB (Phases 1 and 6)

1. [ ] **Upload from the IDE without a power cycle.** The node powered and on the bus, running its old firmware.
   Tools > Flash Size must be "4MB (Sketch: 2MB, FS: 2MB)". **Expected** at boot:
   - `Firmware: LCCFW1|Gamble|<model>|board=...|sw=33.1|built=<now>`, then `this image: <n> bytes, CRC-32 <crc>`.
     This is the IDE's build, so its CRC is not `1_good`'s.
   - Perhaps once: `Firmware: removed the old handler's staged image (bootloader.bin)`.
   - `Firmware upgrade through LCC: offered (<n> KB free in LittleFS)`.
   - `Configuration Memory has been previously initialized`, and the node ID it had.
   - `Watchdog armed: both loops are running; the board resets if either stays away for 3000 ms ('w' shows its state)`.
   - No `*** CAN: ... did not start` line, and the node is back in JMRI without a power cycle (the controller reset).
   - JMRI's node information shows software version `33.1`.
   - **Clock_Lights:** the clock face and 12/24 h are the ones chosen before.
   - **Roundhouse:** the doors stay as they were.
   - **Turntable:** it homes as at any boot.

## B. The bus (Phase 1)

2. [ ] **No cable.** Power the node with the LCC cable out. **Expected:** the console answers (`h`), and reports
   `CAN: nothing has left for <n> ms (no other node on the bus?): frames are dropped until one is taken`
   (`<n>` about 100, up to 1000).
3. [ ] **Plug it in.** **Expected:** `CAN: frames leaving again (<n> dropped while no node took them)`, and the node
   in JMRI.
   - **Roundhouse:** it keeps its TX FIFO of 10. Then Open All and Close All from JMRI: every door moves (nothing
     lost on a bus with nodes on it).

## C. The watchdog (Phase 3)

4. [ ] **`w`.** **Expected:** armed, timeout 3000 ms, and the previous reset `not the watchdog`.
5. [ ] **`W0`.** **Expected:** `loop() (Core 0) stops NOW, on purpose`, a reset about 3 s later, and at boot
   `*** THE PREVIOUS RESET WAS THE WATCHDOG` with `Core 0 (loop(): LCC, CAN and the console) had stopped.` The node
   back on the bus.
6. [ ] **`W1`.** The same, with `Core 1 (loop1(): the node's own work) had stopped.`
   - **Turntable:** send `W1` during a move. The bridge stops where it is, and the boot homes it. Note whether the
     TMC2209 stays disabled through the reset (the motor free, or holding): the plan's Decision 3 asks.
7. [ ] **The node's own long jobs, then `w`.** **Expected:** no reset, and the longest turn of each loop well under
   3000 ms. Note both numbers.
   - **Clock_Lights:** STYLE through all five faces, and the 12/24 h corner both ways.
   - **Roundhouse:** Open All and Close All with every door configured. Then `w` again after the save, about 3 s
     after the last door moved.
   - **Turntable:** each page (home, buttons, diagnostic), a half turn, a re-home, and the reference positions if
     you want them found again.
8. [ ] **Two long runs:** an hour on the bus, then an hour with no cable, and `w` after each. **Expected:** no
   reset.

## D. Firmware upgrade through LCC (Phase 2)

Each image goes in through JMRI's Download Firmware.

9. [ ] **`1_good`, an upgrade.** **Expected:** `Firmware upgrade from JMRI: started`, then `received <n> bytes in order,
   CRC-32 <crc>` with the table's CRC, `Firmware upgrade: rebooting in 2 seconds...`. The boot shows that `built=` and
   CRC, the configuration and node ID kept, and no watchdog report.
   - **Clock_Lights:** time it (1.12 MB). The clock and the lights keep running through it. After it, the face and
     12/24 h are the ones chosen.
   - **Roundhouse:** the doors and the lights answer their events through it.
   - **Turntable**, during the upload:
     - at its start, `Firmware upgrade: the turntable takes no new command until it ends (a move under way finishes)`;
     - a touch prints `Firmware upgrade under way: the touch is not acted on`;
     - an LCC track command prints `Firmware upgrade under way: consumer event <n> not acted on`;
     - a move started just before the upload finishes;
     - a track's occupancy still changes the display.
10. [ ] **`1_good` again.** **Expected:** the same CRC both sides, and a reboot.
11. [ ] **`2_other_product_PixelLights`.** **Expected:** `Firmware upgrade: NOT applied -- the image is for another
    product (another node's image)`, both identities printed, `Firmware upgrade: not rebooting; the node carries on`.
    - **Turntable:** then `Firmware upgrade: ended without one; the turntable takes commands again`. A touch and a
      track command work again.
12. [ ] **`3_uf2`.** **Expected:** `NOT applied -- the file is a .uf2 file (for the Pico's USB drive): send the .bin`,
    and no reboot.
13. [ ] **Turntable only: `4_other_breakout`.** **Expected:** `NOT applied -- the image is for another board`, with
    both markers (`board=node-v3.0-spi-tmc2209` and `board=node-v3.0-parallel-tmc2209`), and no reboot.
14. [ ] **Abandoned.** Start `1_good` and pull the LCC cable part way. JMRI's Abort did nothing on the Booster.
    **Expected**, 30 s after the last block: `Firmware upgrade: nothing for 30 s -- abandoned; the node carries on`.
    Plug the cable back in.
    - **Turntable:** the hold is released, as in step 11.
15. [ ] **`f`.** **Expected:** the identity and CRC of the image running (`1_good`'s), and `sessions since boot <n>,
    images refused <n>` matching steps 11-14.

## E. The steps that wipe the configuration (last)

`i` writes the defaults over the node's settings, and `erase` wipes them. Note the settings you would have to put
back, or take a backup in JMRI, first.

16. [ ] **Roundhouse only: the door states** (`b837256`).
    1. With some doors open, `i`, then reboot. **Expected:** every door closes.
    2. Open some doors, then `erase` and `Y`. **Expected:** after its reboot, every door closes.
    3. Open a door, wait 3 s for the save, and reboot. **Expected:** it stays open.
17. [ ] **`i`, then `erase` and `Y`.** **Expected:** each runs to the end with no watchdog reset (over 10 s on
    Roundhouse and Turntable). After `erase`, the boot writes the defaults. On Roundhouse, step 16 already did this.

## F. If easy

- **Clock_Lights:** boot with the display unplugged. **Expected:** `LT7381/RA8876 display init failed: the clock is
  not drawn until the next boot`, and the node on the bus. A hang in `setup()` is the known case the plan describes
  (before the watchdog is armed).
- **Turntable:** the other breakout too, if it is on hand: switch `NodeConfig.h` and run A-D with its images.

## NodeTest (Phase 1 only)

Its README lists these as its CAN test's steps 7 and 8.

**Passed 2026-12-10** (all three; see [Results](#results)).

1. [ ] **Upload from the IDE without a power cycle**, on the bus. **Expected:** no `*** CAN: the MCP2518 did not
   start` line, and the node back in JMRI.
2. [ ] **No cable.** Power it with the LCC cable out. **Expected:** the Serial Monitor answers, and
   `CAN: nothing has left for <n> ms ...` as in step 2.
3. [ ] **Plug it in.** **Expected:** `CAN: frames leaving again (<n> dropped ...)`, and the node in JMRI.

## Results

### Clock_Lights, 2026-12-09 (the user)

Steps A-F passed: Clock_Lights' bench is done. A-C, the long runs included, ran on the IDE's build of `08b6a956`: `built=Dec  9 2026 14:16:13`,
1,149,692 bytes (the same size as `1_good`), CRC-32 `0c487362`. Since D the node runs `1_good`. Node
`05.01.01.01.94.08`.
1. **USB upload:** `Firmware upgrade through LCC: offered (2040 KB free in LittleFS)`,
   `Configuration Memory has been previously initialized`, and the watchdog armed once both loops ran. No
   `bootloader.bin` line, so none was staged. The face as before (`Display ready (pragotron style, 24h)`), and `33.1`
   in JMRI.
2. **No cable:** `CAN: nothing has left for 100 ms (no other node on the bus?): frames are dropped until one is taken`.
3. **Plugged in:** `CAN: frames leaving again (6 dropped while no node took them)`, the same as the pilot.
4. **`w`:** armed, timeout 3000 ms, the previous reset not the watchdog. Longest turn: `loop()` 1.6 ms,
   `loop1()` 0.1 ms.
5. **`W0`:** a reset, and the boot reported `Core 0 (loop(): LCC, CAN and the console) had stopped.`
6. **`W1`:** a reset, and the boot reported `Core 1 (loop1(): the node's own work) had stopped.` `w` after it:
   `previous reset: THE WATCHDOG`, Core 1.
7. **The long jobs:** STYLE through all five faces twice, and the corner from 24 h to 12 h. Longest turn: `loop()`
   282.7 ms and `loop1()` 37.2 ms, against 3000 ms. That is a full redraw with its save to flash, within the audit's
   0.1-0.3 s estimate.
   - The corner back to 24 h is not in the log. The taps after the first were let go within 60 ms, the touch's hold
     (`TOUCH_DEBOUNCE_MS`), so each printed `Touch scrX=...` with no `HitTest`. That predates the backport, and the
     redraw is the same either way. The clock was left in 12 h. A touch held a moment sets it back.
8. **The long runs**, both before D:
   - **On the bus**, with the fast clock at rate 20 (`Current time: 19:05, Rate: 20`): `w` gave
     `previous reset: THE WATCHDOG`, Core 1. That is step 6's reset, so there was none in the hour. Longest turn:
     `loop()` 40.5 ms, `loop1()` 0.0 ms (under 0.1 ms; the figure is truncated).
   - **No cable:** a power-on with the cable out. It booted the IDE's build and printed
     `CAN: nothing has left for 100 ms ...` once the watchdog was armed. `w` at the end gave
     `previous reset: not the watchdog` (the power-on), so there was none in the hour. Longest turn: `loop()` 1.7 ms,
     `loop1()` 0.2 ms.
   - The heartbeat counts are 32-bit. `loop1()` turns about a million times a second (3,547,695,337 in the hour with
     no cable, counted from its boot), so its count passes 4,294,967,295 and starts again at 0 a little over an hour
     after a boot. The watchdog only looks for a change, so the wrap does no harm. A `w` after a longer run can show
     a smaller count than an earlier one.
9. **D, the upgrade over LCC (steps 9-15):** passed (the user's report; no console lines kept here). Step 9's upload
   took 20 min: 1,149,692 bytes, about 960 bytes a second. At that rate Roundhouse's `1_good` (174,852 bytes) takes
   about 3 min and Turntable's (306,604 bytes) about 5.
10. **E, the wipes (step 17; step 16 is Roundhouse's):** passed (the user's report). By the step: `i`, then `erase`
    and `Y`, each ran to the end with no watchdog reset, and the boot after `erase` wrote the defaults.
11. **F, the display unplugged:** passed (the user's report). By the step: the boot printed
    `LT7381/RA8876 display init failed: the clock is not drawn until the next boot` and the node came onto the bus,
    rather than the known hang in `setup()`.

### Roundhouse, 2026-12-10 (the user)

Steps A-E passed (F has nothing for Roundhouse): its bench is done. The user's reports, with no console lines sent.
- **A-C**, the long runs included, ran on the IDE's build of `b837256`. Step 7's longest turns were not sent.
- **D, the upgrade over LCC (steps 9-15):** passed. Since D the node runs `1_good`. The upload's time for step 9 was
  not sent.
- **E, the wipes:** passed, step 16's door states (`b837256`) and step 17's `i` and `erase` with no watchdog reset.

### Turntable, 2026-12-10 (the user)

Steps A-E passed (the user's reports; no console lines sent). F, the other breakout, was not reported.
- **A-C**, the long runs included, ran on the IDE's build of `a361451` with the user's uncommitted settings of the
  time. Step 7's longest turns were not sent.
- **D, the upgrade over LCC (steps 9-15):** passed, with the hold during the upload, the other breakout's image
  refused (step 13) and the abandoned upload. The repo was still `a361451` with no uncommitted change, so the images
  were the set in the table above (`1_good` CRC-32 `be4dcbea`); since D the node runs `1_good`. The upload's time
  for step 9 was not sent.
- **E, the wipes (step 17):** passed: `i`, then `erase` and `Y`, each with no watchdog reset.
- **The breakout:** on 2026-12-09 at 20:24 `NodeConfig.h` went back to the SPI breakout, and `BoardSettings.h` to
  `STEPPER_GEARING_FACTOR 1` with `DRIVER_BOARD_STEPPING 8`. The bench images of 2026-12-08 had the parallel
  breakout's `NodeConfig.h` and a gearing of 15, so they were built again on 2026-12-10 (see The images).
- **Half moves:** A-C ran with `FULLSTEPS 400` and a stepping of 8, 3,200 steps a turn, so every move went half way
  (the user). It does not touch what A-C checked. `FULLSTEPS 200` (Claude, at the user's request) moved a quarter.
  The bench needs 6,400: `FULLSTEPS 400` with a stepping of 16, the repo's committed values, set back on 2026-12-10
  (`BoardSettings.h` now has no uncommitted change). The images were built again with them, and the IDE's next
  upload takes them too.
- **Decision 3** (step 6): after a `W1` reset during a move, the bridge is free (the user). The TMC2209 stays
  disabled through the reset, so the motor holds nothing until the boot homes it.

### NodeTest, 2026-12-10 (the user)

All three steps passed (the user's report; no console lines sent): the upload from the IDE without a power cycle, no
cable, and the cable plugged in. The image is the IDE's build of `e2f5497` (Phase 1). NodeTest's bench is done, and
with it the backport's.
