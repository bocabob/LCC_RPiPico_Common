# Node backport plan

**Written 2026-12-07. Started the same day on the pilot, PixelLights: Phases 1 and 2 passed their bench on 2026-12-08;
Phase 3's and Phase 4's on the same day. Phase 5 is in and built (it has no bench). The pilot has passed Phases 1-4,
so Phase 6 (Rev 33) can be written, and the phases can go to the other nodes. Rev 33 was written on 2026-12-08, and
the pilot took it the same day (33.1 and its docs): the pilot is done. Clock_Lights, Roundhouse and Turntable took
Phases 1-6 the same day, and NodeTest took Phase 1 (built, not yet benched): see
[Clock_Lights](#clock_lights-2026-12-08), [Roundhouse](#roundhouse-2026-12-08), [Turntable](#turntable-2026-12-08) and
[NodeTest](#nodetest-2026-12-08) under Rollout. Phase 6's item 4 is Rev 34. Left: the benches, gathered into one
checklist in [`node_backport_bench.md`](node_backport_bench.md) (2026-12-09). Clock_Lights passed all of it on
2026-12-09, and Roundhouse, Turntable and NodeTest on 2026-12-10 (Turntable's F, the other breakout, not reported):
every node's bench is done. Rev 35 (2026-12-10) puts that in the standard.**

| Phase | PixelLights (pilot) | Turntable | Roundhouse | Clock_Lights | NodeTest |
|---|---|---|---|---|---|
| 1 CAN driver | `b3f76bf`, benched 2026-12-08 | `c577b4a`, benched 2026-12-10 | `33f4b2a`, benched 2026-12-10 | `7313eaf0`, benched 2026-12-09 | `e2f5497`, benched 2026-12-10 |
| 2 Firmware upgrade | `6a9d9dc`, benched 2026-12-08 | `139d065`, benched 2026-12-10 | `a0bb00b`, benched 2026-12-10 | `cdefbaa5`, benched 2026-12-09 | (not taken) |
| 3 Watchdog | `b29aeef`, benched 2026-12-08 | `274a617`, benched 2026-12-10 | `d283be3`, benched 2026-12-10 | `0dc4cd5e` `4dc610b2`, benched 2026-12-09 | (not taken) |
| 4 Appended settings | `c18478f` `b5eb3a6`, benched 2026-12-08 | `b9d7fc0`, built | `a814207` `b837256`, built; `b837256`'s door states benched 2026-12-10 | `78122121`, built | (not taken) |
| 5 Layout checks | `a49b0e5` (tool: Common), built; no bench | `6a4c511`, built | `fe5f2a7`, built | `d7cba6d4`, built | (not taken) |
| 6 Standard and docs | Rev 33 written 2026-12-08 (Common); `cb0efd0`: 33.1 and the docs, built | `a361451`, benched 2026-12-10 (33.1 in JMRI) | `c5e0d44`, benched 2026-12-10 (33.1 in JMRI) | `08b6a956`, benched 2026-12-09 (33.1 in JMRI) | (not taken) |

This brings the CommandStation's and the Booster's general node work into the node repos. All six candidates were
chosen (the user, 2026-12-07). The nodes are Turntable, Roundhouse, Clock_Lights and PixelLights. NodeTest, the
board-test sketch, takes only Phase 1.

**Where the nodes stand.** Since July they have taken only:
- Rev 28's README note;
- Rev 31's `EEPROM_VERSION` check;
- Rev 32's console wipes;
- §10.1's one-line `sketch.yaml`;
- OpenLcbCLib `76957356`, today.

Their `StandardVersion.h` says 14; the standard is at 32. None has been bench-checked since the library update.

**Where the code comes from.** The Booster is built from the same template as the nodes (`callbacks.cpp`,
`config_mem_helper.*`, `NodeIdentity.*`, `src/pico/`), so most pieces port from it. The two-core watchdog comes from
the CommandStation.

## Decisions before starting

1. **The pilot node, and the bench.** Each phase goes onto one node first, is bench-checked, then goes to the other
   three.
   - *Recommended:* PixelLights, the simplest (no display, nothing that moves).
   - Which nodes' hardware is on hand decides how much of each phase can be checked.
   - **Chosen: PixelLights** (the user, 2026-12-07).
2. **Your uncommitted work.** Phase 1 changes Roundhouse's `src/pico/rpi_pico_can_drivers.cpp`, which holds your
   uncommitted MCP2517 reset. Later phases change Turntable's `BoardSettings.h`, which holds your stepper settings
   (with `NodeConfig.h`'s parallel breakout).
   - *Recommended:* commit or set those aside yourself before the phase that touches them. The plan builds on top
     and does not stage them.
   - **Roundhouse decided (the user, 2026-12-08):** its reset is committed as it was (`9744a87`, with its
     `mDriverTransmitFIFOSize = 10`). Phase 1 builds on it. Turntable's `BoardSettings.h` / `NodeConfig.h` remain
     yours: ask before the phase that touches them.
   - **Turntable decided (the user, 2026-12-08):** the backport adds its lines to `BoardSettings.h` and commits only
     them (staged from the committed file plus the edit); your stepper settings and `NodeConfig.h`'s breakout stay
     uncommitted, as they were. `NodeConfig.h` was not touched.
3. **Turntable and the watchdog** (Phase 3). A watchdog reset during a move stops the stepper where it is, and the
   bridge re-homes on boot.
   - Is that acceptable?
   - With every pin back to an input, does the TMC2209 stay disabled through the reset? That is a hardware
     question.
   - **Decided (the user, 2026-12-08): armed, 3 s**, as on the other nodes. The TMC2209 question is on Turntable's
     bench list.
   - **Answered on the bench (the user, 2026-12-10):** after a `W1` reset during a move, the bridge is free. The
     TMC2209 stays disabled through the reset, so the motor holds nothing until the boot homes it.
4. **Turntable during a firmware upgrade** (Phase 2). The Booster holds its track off for the whole upgrade.
   - *Recommended:* Turntable refuses new moves from Freeze until the reboot, and finishes a move already running.
   - The other nodes keep running.
   - **Decided (the user, 2026-12-08):** from Freeze until the reboot, or until the upgrade ends without one,
     Turntable refuses new moves and its other application actions; a move already running finishes.
     `NodeFirmware_hold()` in its `callbacks.cpp` does it.
5. **When the standard gets the new rules.** The identity marker (Phase 2) and the appended-settings rule (Phase 4)
   are not in the standard; the CAN behaviour and the watchdog are fleet practice but unwritten.
   - *Recommended:* one revision (33) written once the pilot has passed Phases 1-4, so it records what has run. The
     nodes then take 33, not 32 (Phase 6).
6. **How the layout is checked** (Phase 5).
   - *Recommended:* `cdi_to_c_array.py` also writes a header of element addresses, and each node `static_assert`s
     `config_mem_t` against it.
   - The alternative: a general `check_cdi.py` here in Common, modelled on the CommandStation's.

## Phase 1: CAN driver (all five, NodeTest included)

**Source:** the Booster's `src/pico/rpi_pico_can_drivers.cpp`, commit `4782235`. It runs on Booster int_v1 (C0, C1).

| Change | Turntable | Roundhouse | Clock_Lights, PixelLights, NodeTest |
|---|---|---|---|
| Controller reset before `can.begin()` (SPI reset instruction, `SPI.begin(false)`) | has it | your uncommitted change | add |
| `mDriverTransmitFIFOSize = 10` | keeps it | your uncommitted change | not carried |
| Print a `can.begin()` error | add | add | add |
| Drop frames when no node acknowledges (100 ms with error-passive or bus-off, or 1 s), with a console line each way | add | add | add |

The FIFO size is not carried: no reason for the station's 10 is recorded, and the ACAN2517 default (16) has run on
every node so far. Turntable keeps its 10, and Roundhouse's uncommitted change is yours.

**Why the last one matters.** On an empty bus the library waits without limit for the rest of a multi-frame message,
so `loop()` stops for good. It also blocks Phase 3: with a watchdog, an empty bus would reset the node every 3 s.

**PixelLights, 2026-12-07:** `b3f76bf`. The Booster's driver, with comments pointing back to it; no FIFO size. Built:
0 warnings, 0 errors, 149,788 bytes.

**PixelLights bench, 2026-12-08 (the user): passed.** The image, Phases 1 and 2, was built in the IDE on 2026-12-08
09:18:46: 175,692 bytes, CRC-32 `8a5ef6f0`. Node `05.01.01.01.94.13`.
1. With no LCC cable, the console answered and reported:
   `CAN: nothing has left for 100 ms (no other node on the bus?): frames are dropped until one is taken`.
2. With the cable plugged back in, it reported `CAN: frames leaving again (6 dropped while no node took them)`, and the
   node communicated with JMRI.
3. Loaded over USB from the IDE, it came up and worked in JMRI.

**Bench, per node:**
1. Power the node with no LCC cable. The console still answers, and reports frames dropped.
2. Plug the bus in. It reports "frames leaving again", and the node shows in JMRI.
3. Upload over USB without a power cycle. The node is back on the bus (the controller reset).

## Phase 2: Firmware upgrade checks (the four nodes)

**Source:** the Booster's `booster_firmware.*` (630 lines), ported from the CommandStation's `firmware_identity.*`
and `callbacks_firmware.*`. It runs on Booster int_v1 (C5d, C6). Each node gets `node_firmware.cpp/.h`, the Booster's
module with three changes:
- the track hold and the station link come out (`TrackPower_*`, `BoosterStation_power_kept()`);
- one hook stays, `NodeFirmware_hold(bool)`, which each node fills in its `callbacks.cpp` (Decision 4);
- names drop the `Booster`.

**What it brings:**
1. **An identity marker** in every image: `LCCFW1|Gamble|<model>|board=<board>|chip=pico2|hw=..|sw=..|built=..`.
   Unfreeze flashes only an image naming this model, board and chip.
   - The models are the SNIP models: "Turntable Controller", "Roundhouse Controller", "Fastclock & Lights",
     "Lighting Controller".
   - `board=` names the board selected in `ProjectConfig.h` (`node-v3.0` in all four today). Turntable adds its
     breakout (`-spi-tmc2209` / `-parallel-tmc2209`), since the wrong one drives the wrong display.
   - The SNIP strings move to `openlcb_user_config.h` macros, as in the Booster, so the SNIP, `CDI.xml` and the
     marker say the same thing.
2. **Writes placed by address.** The next byte is appended. A resend already taken is answered OK and skipped. A
   hole or an overlap refuses the image.
3. **Only a `.bin`.** A `.uf2` or an `.elf` is refused.
4. **A session with no write for 30 s ends itself.**
5. **Offered only with room** (§10.1 (2)). Protocol and space 0xEF are advertised only when LittleFS mounts with room
   for this image plus a quarter. Otherwise the node is created from a copy of its parameters without them.
   - `setup()` creates the node from `NodeFirmware_node_parameters(&OpenLcbUserConfig_node_parameters)`.
6. **The build guard** (§10.1 (1)). The build stops unless the core defines `FS_START`/`FS_END`.
7. **Reports.** Boot prints the marker and the running image's CRC-32. Console `f` shows the identity, the CRC and the
   upgrade's state. Every ending prints the bytes, their CRC and the resends.
8. **"Ready" sent from `loop()`.** Clock_Lights, PixelLights (and NodeTest) now spin in `Callbacks_freeze()` until
   the "ready" (Initialization Complete) is accepted. Since today's library, a send that cannot go now waits in a
   queue that only `loop()` drains, so that wait can hang. The module tries once in Freeze and again from `loop()`.

**What it replaces:**
- `callbacks.cpp`'s `Callbacks_freeze`, `Callbacks_unfreeze` and `Callbacks_write_firmware` / `_write_firemware`
  pass through to the module;
- `_firmware_image_valid`, `_image_file` and the LittleFS/PicoOTA includes go from `callbacks.cpp`.

**PixelLights, 2026-12-07:** `6a9d9dc`. As above, plus:
- `_BOARD` is `"node-v" BOARD_HARDWARE_VERSION_STR` unless the node defines `NODE_FIRMWARE_BOARD` (Turntable's
  breakouts will);
- `NodeFirmware_hold()` is a weak no-op in `node_firmware.cpp`; PixelLights keeps it (the lights keep running);
- the staging file is `firmware.bin`; the old handler's `bootloader.bin` is removed at boot, freeing its space.

Built: 0 warnings, 0 errors, 155,620 bytes (+5.8 KB), globals +2.1 KB. On the 2026-12-08 bench, boot printed the
marker and the CRC, and `Firmware upgrade through LCC: offered (2040 KB free in LittleFS)`. The `.bin` holds
`LCCFW1|Gamble|Lighting Controller|board=node-v3.0|chip=pico2|hw=3.0|sw=14.1|built=...`. A build with Flash Size
"4MB (no FS)" (`flash=4194304_0`) stops at the guard's Flash Size `#error`, so that check is done. The rest is not yet
benched.

**PixelLights bench, 2026-12-08 (the user): passed.** It started on the IDE's build (CRC-32 `8a5ef6f0`, above).
JMRI's Download Firmware was used for each image, from one folder:
- `1_good_PixelLights_built_Dec7.bin`: the arduino-cli build of `6a9d9dc`;
- `2_other_product_Booster_node-v3.0.bin`;
- `3_no_identity_PixelLights_before_Phase2.bin`: the Phase 1 build;
- `4_uf2_PixelLights.uf2`.

1. **The refusals.** Each ended `not rebooting; the node carries on`, every write in order and none resent:
   - the Booster's image: `for another product (another node's image)`, with both identities printed (177,672 bytes);
   - PixelLights from before Phase 2: `missing its firmware identity` (169,852 bytes);
   - the `.uf2`: `a .uf2 file (for the Pico's USB drive): send the .bin` (352,256 bytes).

   Console `f` then reported `sessions since boot 3, images refused 3`.
2. **A good image.** `1_good`: received 175,684 bytes with CRC-32 `fc7d5c45`, staged, rebooted. The boot after it ran
   `built=Dec  7 2026 12:23:34` and reported the same CRC, `fc7d5c45`, for the running image. So the CRC of a `.bin`
   received is the CRC the node reports for that image once it runs.
3. **The same image again.** `1_good` once more: the same CRC both sides, rebooted.
4. **Settings and ID.** After both upgrades, `Configuration Memory has been previously initialized`, the same node ID
   (`05.01.01.01.94.13`), and the fast clock running as before. LittleFS reports 2035 KB free (2040 before).
5. **An abandoned upload** ended `nothing for 30 s -- abandoned; the node carries on`, and the node carried on.

Not applicable here: the other breakout (Turntable only). The build guard was checked on 2026-12-07 (above). The node
now runs the arduino-cli build of `6a9d9dc`, not the IDE's.

**Bench, per node,** as the Booster's C5d. JMRI's Download Firmware must:
1. load a good `.bin` (twice: once as an upgrade, once to the same image);
2. refuse another node's `.bin`;
3. refuse a `.uf2`;
4. for Turntable, refuse the other breakout's `.bin`;
5. end an abandoned upload at 30 s;
6. keep the configuration and the node ID through the upgrade.

Then:
- console `f` reports the image's identity and CRC;
- a build with Flash Size "no FS" stops. **Done 2026-12-09** for Clock_Lights, Roundhouse and Turntable (arduino-cli,
  `flash=4194304_0`, Turntable's parallel breakout): each stopped at the Flash Size `#error`, its one error.

## Phase 3: Hardware watchdog (the four nodes)

**Source:** the CommandStation's `callbacks_watchdog.*` (364 lines, two cores; its console wrapper becomes `Serial`).
It runs on the CS and, in its one-core form, on the Booster. Each node gets `node_watchdog.cpp/.h`:
- Each core counts the turns of its loop. Core 1 feeds the watchdog, at most every 100 ms, only when Core 0's count
  has moved.
- It is armed once both loops are running, never in `setup()`. The timeout is `NODE_WATCHDOG_TIMEOUT_MS` in
  `BoardSettings.h`, 3 s.
- Boot reports loudly when the last reset was the watchdog. Console `w` shows the state; `W` stops `loop()` on
  purpose to test it.
- The long jobs feed it as they go:
  - the `erase`/`clear` wipes (32 KB, over 5 s);
  - `Callbacks_unfreeze()`'s 2 s pause before the reboot (shorten it, or feed).

**Audit each node** for anything that stays in one turn for over a second:
- display redraws: Turntable's, and Clock_Lights' 800×480 images;
- Turntable's homing and calibration on Core 1 (they step from `loop1()`; confirm on the bench);
- the menu's reboot `delay(1000)`.

Measure the longest turn of each loop on the bench before arming it.

**PixelLights, 2026-12-08:** `b29aeef`, `node_watchdog.cpp/.h`. The station's module, with these differences:
- the console is on Core 0 and prints with `Serial`;
- no track to hold off;
- the watchdog arms only once both loops have run a turn. A feed from `setup()`, such as the boot's EEPROM read, does
  not count.
- `NodeWatchdog_feed()` counts as a turn of the calling core. On Core 0, Core 1 sees the count move and feeds, so a
  long job on Core 0 does not hide a hung Core 1.
- the test keys are `W0` (stop `loop()`) and `W1` (stop `loop1()`);
- `w` also shows the longest turn of each loop since the last `w`: the bench's measure.

What feeds it: every direct EEPROM access in `config_mem_helper.cpp`, each of which pauses 10 ms. That covers the
wipes, the defaults' write (`i`, and the LCC factory reset) and the boot's read. The firmware upgrade's 2 s pause
before its reboot is fed too: `node_firmware.cpp` feeds only where `node_watchdog.h` exists (`__has_include`), so the
same file serves a node before Phase 3.

The audit: `loop1()` is `ProcessPixels()`, with no waits, and the menu has no `delay(1000)`. Built: 0 warnings,
0 errors, 158,860 bytes (+3.2 KB).

**PixelLights bench, 2026-12-08 (the user): steps 1-5 passed.**
1. Boot armed the watchdog once both loops ran, and `w` showed it armed.
2. `W0` reset the board, and the boot reported Core 0.
3. `W1` reset the board, and the boot reported Core 1.
4. A firmware upgrade from JMRI rebooted normally, with no watchdog report.
5. `erase` completed without a watchdog reset.

The long runs (`w` for the longest turns):
- **An hour on the bus: no reset.** Longest turn: `loop()` 0.9 ms, `loop1()` 0.3 ms, against 3000 ms. The watchdog
  was fed 54 ms before the reading, and `loop()` had run 4 ms before it.
- **The second hour (planned as the one with no cable): no reset.** Longest turn: `loop()` 0.5 ms, `loop1()` under
  0.1 ms. The watchdog was fed 90 ms before the reading, and `loop()` had run 15 ms before it.

So the longest turn seen is under 1 ms against a 3 s timeout. Phase 3 passed on the pilot.

**Bench, per node:**
1. `W` resets the board after about 3 s, and boot reports it.
2. Stop `loop1()` too (a test key), with the same result.
3. `erase` completes without a reset.
4. An hour on the bus, and one with no cable, without a reset.

## Phase 4: New settings without a wipe (the four nodes)

**Source:** the Booster's `_check_for_nvm_initialization()`, `ConfigMemHelper_write_defaults_from()`,
`EEPROM_VERSION_APPENDED_FROM` and `EEPROM_APPENDED_ADDR`. It ran on Booster int_v1 for the 8 → 9 change.

When a version only appends settings at the end of `CDI.xml`, a chip at the previous version keeps its configuration,
and only the bytes from `EEPROM_APPENDED_ADDR` on get defaults. Any other version change still writes every default,
as now. The two defines stay commented out until a change appends something; this phase brings the mechanism.

**PixelLights, 2026-12-08:** `c18478f`, ported from the Booster. Differences:
- PixelLights' defaults come from six loaders that number the default event IDs as they go. They now sit behind one
  `_load_defaults(node, config)`. An appended setting's event takes the next number, 42, and moves none.
- `config_mem_t` is 3,743 bytes here, so `ConfigMemHelper_write_defaults_from()` builds the defaults on the heap, not
  the stack.
- PixelLights' `config_mem_t` ends with two event status arrays that are not in the CDI (3700-3742). An appended
  setting goes before them, at 3700, and they move up. `write_defaults_from()` rewrites them (unknown) with the new
  setting.
- `BoardSettings.h` carries the two defines commented out, with the address where the strings end (3700, checked
  with the compiler).

Built: 0 warnings, 0 errors. The new path links only when the defines are set.

**The throwaway (not committed):** a copy in the scratchpad (`p4test/`). Its changes:
- `CDI.xml` gains a segment at 3700 with a 1-byte value (default 77) and an event ID (default number 42);
- `_cdi_data[]` regenerated with `cdi_to_c_array.py`;
- `EEPROM_VERSION` 9, with `EEPROM_VERSION_APPENDED_FROM 8` and `EEPROM_APPENDED_ADDR 3700`;
- software version `14.99`, so JMRI does not reuse its cached CDI;
- a console `z`, which marks the chip as version 8 again before the real build goes back on. Without it, the real
  build would find version 9 and write every default. `z` also writes version 8's status arrays at 3700 back to
  unknown.

The real build's `.bin` and the throwaway's are `5_real_PixelLights_Phase4.bin` and
`6_THROWAWAY_appended_setting_v9.bin`.

**PixelLights bench, 2026-12-08 (the user): passed.** Every image went in through JMRI's Download Firmware.
1. `5_real` (the Phase 4 build, CRC-32 `7f0c9763`): `Configuration Memory has been previously initialized`.
2. `6_THROWAWAY` (CRC-32 `50112acb`, sw `14.99`): `EEPROM_VERSION 8 -> 9: keeping the configuration; defaults written
   from address 3700 on (what this version added)`. The settings stayed, and the bench test setting read its default.
3. `z` marked the chip as version 8 again.
4. `5_real` once more: `previously initialized`, the same node ID, and the settings kept.

No upgrade's reboot was a watchdog reset: the 2 s pause before it is fed (Phase 3). LittleFS showed 2032-2034 KB free
throughout.

**Bench, on the pilot only:**
1. A throwaway build appends one setting and bumps the version, with the two defines set.
2. The old settings survive and the new one reads its default.
3. Discard the build.

## Phase 5: Layout checks (the four nodes, and a tool here)

`config_mem_t` is read and written at `CDI.xml`'s addresses, and nothing fails to compile when they drift. The
Booster's struct once sat 2 bytes off its CDI for two phases.

**Recommended (Decision 6):**
- `cdi_to_c_array.py` gains an option that walks `CDI.xml`'s segments the way a configuration tool does, and writes
  a header of each top-level group's address and the end;
- each node's `config_mem_helper.cpp` `static_assert`s `offsetof(config_mem_t, ...)` and `sizeof(config_mem_t)`
  against it, as the Booster does by hand.

**§7 needs a look at the same time.** It says three generated files live in each `Documentation/` (`config_mem_map.h`,
`config_mem_reset.*`, the dated CDI). Only Turntable has them, dated 2026-01-30; Roundhouse, Clock_Lights and
PixelLights have none. Either regenerate them, or let the checker replace them (a standard change: Phase 6).
- **Decided (the user, 2026-12-08): the checker replaces them.** Phase 6 writes it into §7.

**Bench:** none; a build with a field moved fails.

**The tool, 2026-12-08:** `cdi_to_c_array.py --layout [-o cdi_layout.h] [--space 253]`. It walks `CDI.xml` as a
configuration tool does: segment origins, each element's `offset`, sizes (int 1, eventid 8, float 4, action 1 by
default) and group replications. It writes each segment's `_ADDR` and `_END`, each element directly in it, and
`CDI_SPACE_253_END`. The output has no date, so regenerating an unchanged `CDI.xml` changes nothing. On the Booster's
`CDI.xml` it gives the addresses its hand-written checks hold: thermal 205, supply 203, station link 222, detector
229, end 237.

**PixelLights, 2026-12-08:** `a49b0e5`. `cdi_layout.h` is in the sketch folder. `config_mem_helper.cpp` checks:
- each segment's member of `config_mem_t` starts and ends where the CDI's segment does;
- each attribute is where the CDI puts it;
- the status arrays start at `CDI_SPACE_253_END`.

The stale `*_ADDR` defines are gone (below). `ConfigMemHelper_write()` used `NODE_ADDR` and now starts at
`CONFIG_START_ADDR`, as the read does; both are 0.

Checked with a copy where `node_name[62]` replaced `[63]`: the build stops at `nodeid: where CDI.xml's segment ends`
and every check after it. The real build: 0 warnings, 0 errors, the same size.

§7's `Documentation/` files: replaced by the checker (the user, 2026-12-08). Phase 6 writes it.

**Found on PixelLights (2026-12-08):** `config_mem_t` itself matches `CDI.xml`. The compiler puts the controls at 148
and the strings at 268, as the CDI does. But `config_mem_helper.h`'s generated address defines are 2 bytes short:
`RESET_CONTROL_ADDR` 0x7D, `ATTRIBUTES_ADDR` 0x7E, `CONTROLS_ADDR` 0x92 and `STRINGS_ADDR` 0x10A, against the CDI's
127, 128, 148 and 268. Nothing reads them by address. Phase 4's check used `offsetof` instead (`b5eb3a6`). Phase 5's
header replaced them (`a49b0e5`). Check the other nodes' headers for the same 2 bytes: the struct
generator that wrote them may have the fault.

## Phase 6: Standard revision and docs

1. **Standard Rev 33** (Decision 5), written after the pilot passes Phases 1-4. **Written 2026-12-08** (§7, §7.1,
   new §8.1, §10.1 (4), new §10.2, §11's keys, §13's row, `StandardVersion.h` 33):
   - §10.1 gains the identity marker and the image checks (A1-A4);
   - §7.1 gains the appended-settings rule;
   - the CAN driver's empty-bus behaviour and the watchdog become fleet rules;
   - §7's three generated `Documentation/` files give way to the checker (the user, 2026-12-08). `CDI.xml` in the
     sketch folder is the one source. Each CDI change regenerates `_cdi_data[]` and `cdi_layout.h` with
     `cdi_to_c_array.py`, and the node `static_assert`s `config_mem_t` against `cdi_layout.h`. Turntable's old files
     stay as history;
   - `StandardVersion.h` here goes to 33, with a §13 row.
2. **Each node:** `StandardVersion.h` 14 → 33, so the SNIP software version reads `"33.<patch>"`. `CDI.xml`'s
   `<softwareVersion>` mirrors it, and `_cdi_data[]` is regenerated (§7.3).
3. **Docs, each node:**
   - the READMEs' "do not modify files under `src/`" becomes §10's rule (Rev 20; Roundhouse's `CLAUDE.md` too);
   - the README gains the firmware upgrade's rules (which `.bin`, Flash Size, `f`), the watchdog and the new
     console keys.
4. **The "Current node projects" note in `LCC_NODE_STANDARD.md`:** the four nodes checked against §7–§7.3 and §10.1.

**PixelLights, 2026-12-08:** `cb0efd0`, items 2 and 3.
- `StandardVersion.h` is Common's (33), so SNIP reads `33.1`. `CDI.xml` says the same, and `_cdi_data[]` was
  regenerated: one row changes. `cdi_layout.h` regenerated unchanged.
- Built with arduino-cli: no warnings. The image's marker reads
  `LCCFW1|Gamble|Lighting Controller|board=node-v3.0|chip=pico2|hw=3.0|sw=33.1|...`.
- The README gained:
  - the firmware upgrade: which `.bin`, Flash Size, the refusals, `f`, and how to get a `.bin`'s CRC-32;
  - the watchdog;
  - `cdi_layout.h` and the appended settings;
  - §10's library rule (it says `src/pico/` is the node's own driver code);
  - the keys `f`, `w`, `W0`/`W1`;
  - the new modules.
- `CLAUDE.md`: v3.0 is the current board (it still said v2.9), with notes on the CDI, the watchdog, the upgrade and
  the library.
- Item 4 waits for the rollout. The note already says PixelLights piloted Rev 33. Each node's check goes in with
  the Rev that follows the rollout, so the Standard's version moves once, not per node.
- Not benched: nothing here changes behaviour but the version string. The next image loaded on the bench shows
  `33.1` in JMRI's node info.

**Item 4, 2026-12-08: Rev 34.** After the rollout, the four nodes were checked against §7–§7.3 and §10.1, by a script
over the repos (Turntable's with your uncommitted `BoardSettings.h` and `NodeConfig.h`, which touch none of it):
- §7: `_cdi_data[]` row for row what `cdi_to_c_array.py` makes of `CDI.xml`; `cdi_layout.h` regenerates the same;
  `config_mem_helper.cpp` includes it and `static_assert`s against it; `#pragma pack(push, 1)`; only
  `CONFIG_START_ADDR` left of the `*_ADDR` defines.
- §7.1: `CONFIG_MEM_SIZE (I2C_DEVICESIZE-64)`, the identity at +0 and the marker at +12, the marker read at boot,
  `ConfigMemHelper_write_defaults_from()`, and both appended-settings defines commented out.
- §7.2: `_check_factory_reset_gesture()` after `OpenLcbConfig_create_node()` and before
  `_check_for_nvm_initialization()`.
- §7.3: `CDI.xml`'s identification is `Gamble`, the node's model, `3.0` and `33.1`, and the `.snip` fields are the
  macros that give the same.
- §10.1: the Flash Size `#error`, `NodeFirmware_node_parameters()` at the node's creation, `node_firmware.cpp`
  identical to PixelLights' (`node_firmware.h` differs only in its example marker), and a `sketch.yaml` with the full
  `default_fqbn` and no `profiles:`.
- Also: `node_watchdog.*` identical to PixelLights', `NODE_WATCHDOG_TIMEOUT_MS 3000`, and the CAN driver's reset,
  `can.begin()` error and frame dropping in all four.

Nothing failed, so nothing in the nodes changed. Rev 34 (Common) rewrites the "Current node projects" note's
PixelLights paragraph for all four, brings §10.1's adoption up to date, adds §13's row and makes `StandardVersion.h`
34. The nodes stay at `33.1` until their next release, per §7.3.

## Rollout and records

- Each phase goes onto the pilot, is benched, then goes to the other three. Commit per phase per repo; build every
  node after each change.
- Bench results go here, under each phase, with the date and the image's CRC (console `f`, once Phase 2 is in).
- The benches (Clock_Lights, Roundhouse, Turntable, NodeTest; all passed by 2026-12-10) are one checklist in
  [`node_backport_bench.md`](node_backport_bench.md), with the images in `node_bench\` on the Desktop. The lists
  below are where its steps came from.
- Turntable builds with either breakout (`NodeConfig.h`). Build both before committing.

### Clock_Lights, 2026-12-08

Clock_Lights is PixelLights with a clock display. Before the backport its `src/pico/`, `config_mem_helper.*`,
`NodeIdentity.*` and `openlcb_user_config.h` were the pilot's byte for byte, and its `CDI.xml` differed only in the
model ("Fastclock & Lights"). So each phase is the pilot's commit, applied with the model name swapped; the sketch
and `callbacks.cpp` were edited by hand where its display lines broke the patch's context, and each came out the same
change as the pilot's.

| Phase | Commit | What differed |
|---|---|---|
| 1 | `7313eaf0` | Nothing. The display is on SPI1, the CAN controller on SPI0, so the reset does not touch it. |
| 2 | `cdefbaa5` | The marker's model: `LCCFW1\|Gamble\|Fastclock & Lights\|board=node-v3.0\|...`. The image is 1.12 MB (the clock faces), so it needs about 1.4 MB of LittleFS's 2 MB. |
| 3 | `0dc4cd5e`, `4dc610b2` | The audit found the display (below). |
| 4 | `78122121` | Nothing: the same struct, so `EEPROM_APPENDED_ADDR`'s example is 3700 here too. A scratch copy with the two defines set compiled (+496 bytes). |
| 5 | `d7cba6d4` | Nothing: `cdi_layout.h` is the pilot's. The same stale `*_ADDR` defines, 2 bytes short, are gone. |
| 6 | `08b6a956` | The README and `CLAUDE.md` (it said v2.95 was current). |

Every build: 0 warnings, 0 errors. Phase 6's is 1,124,448 bytes, with `sw=33.1` in its marker.

**Phase 3's audit.** Core 1 is `ProcessPixels()`, as on the pilot. The display runs on Core 0, in `loop()`:
- **A full redraw** (the STYLE button, the 12/24 h corner) sends at most about 270 KB at 20 MHz, about 0.1-0.3 s, and
  saves the choice in the chip's flash (`EEPROM.h`, one sector erase). Estimated well under 3 s; `w` measures it.
- **A display that does not answer.** The RA8876 library's `check2dBusy()` polls a million times, 3-5 s, per drawing
  call. `setupDisplay()` returned on a failed `tft.init()`, but every fast-clock minute, the run/pause state and a touch
  still drew: seconds lost per draw before the watchdog, a reset per draw with it. `4dc610b2` draws nothing until
  `tft.init()` has succeeded. Still not covered: with the display's MISO high, `tft.init()` waits for ever in the
  library's `RA8876_SW_Reset()`, in `setup()`, before the watchdog is armed. That is as before.

**Bench, Clock_Lights** (the user's). Phase 1's and Phase 2's per-node lists, and Phase 3's, plus:
1. In `w`'s longest turn of `loop()`: a press of STYLE through all five faces, and the 12/24 h corner both ways.
2. The upgrade of a 1.12 MB image: its time, and that the clock and the lights keep running through it.
3. After an upgrade, the clock face and 12/24 h are the ones chosen before it (they live in the chip's flash, outside
   the sketch and LittleFS).
4. If it is easy to do: boot with the display unplugged. `display init failed: the clock is not drawn` and the node on
   the bus, or a hang in `setup()` (the case above).

**Clock_Lights bench, 2026-12-09 (the user):** steps A-F of [`node_backport_bench.md`](node_backport_bench.md#results)
passed (Phases 1, 2, 3 and 6), the two long runs and the wipes included: its bench is done. With the display
unplugged, the boot reported the failed init and the node came onto the bus. `loop()`'s longest turn was 282.7 ms, a full redraw; in an
hour on the bus, 40.5 ms. The 1.12 MB upload (item 2 above) took 20 min, about 960 bytes a second.

### Roundhouse, 2026-12-08

Roundhouse shares the pilot's library, but its sketch, `callbacks.cpp`, `config_mem_helper.*` and `CDI.xml` are its
own: up to 16 bay doors on servos (a PCA9685), two lights and a NeoPixel strip. So `node_firmware.*` and
`node_watchdog.*` are the pilot's files, with the model swapped, and the changes to Roundhouse's own files were made
by hand to the same effect as the pilot's.

| Phase | Commit | What differed |
|---|---|---|
| 1 | `33f4b2a` | It builds on the user's reset (`9744a87`), which stays as it was, with its TX FIFO of 10 and its `LOG_SETUP` block. The `can.begin()` error print went into the branch without `LOG_SETUP`. |
| 2 | `a0bb00b` | The marker's model: `LCCFW1\|Gamble\|Roundhouse Controller\|board=node-v3.0\|...`. `callbacks.cpp` had its own upgrade code (PicoOTA and LittleFS staging, with its own statics); it now passes through to `node_firmware.*`, as on the pilot. The image is about 155 KB. |
| 3 | `d283be3` | `NODE_WATCHDOG_TIMEOUT_MS` in `BoardSettings.h`. Its own `config_mem_helper.cpp` feeds in its direct EEPROM path (the audit, below). |
| 4 | `a814207`, `b837256` | `_load_defaults()` split out of the reset as on the pilot, with the node's own defaults after it. `EEPROM_APPENDED_ADDR`'s example is 804, the end of the CDI's part. The door states (below), fixed in `b837256`. |
| 5 | `fe5f2a7` | The doors-and-lights segment has no `<name>` in the CDI, so it is `CDI_SEGMENT_2_*`. The same stale `*_ADDR` defines as the pilot's, 2 bytes short (`RESET_CONTROL_ADDR` 0x7D for 127, `ATTRIBUTES_ADDR` 0x7E for 128), are gone. |
| 6 | `c5e0d44` | The README and `CLAUDE.md` (it said v2.5-v2.8 was current, and named `Documentation/` files this repo never had). |

Every build: 0 warnings, 0 errors. Phase 6's is 154,640 bytes, with `sw=33.1` in its marker.

**Phase 3's audit.** Core 1 is `driveServos()`. The PCA9685 is on I2C0 (gp12/13) and the EEPROM on I2C1 (`Wire1`,
gp6/7), so neither core waits on the other's bus. Core 0's long work is the EEPROM: each direct access pauses 10 ms
before and after, so a wipe (`clear`, `erase`, `i`) takes over 10 s, and the deferred write of the door states
(3 s after the last change) goes the same way. Both are fed, in `config_mem_helper.cpp`'s direct path.
`setup1()`'s waits come before the watchdog is armed.

**The door states after a defaults write** (found in Phase 4; fixed in `b837256`, the user's decision, 2026-12-08).
Each door's saved status and position live in `Servos[]`, after the CDI's part. The defaults left them at zero, and
`setServoDefaults()` reads status 0 as a valid "closed" at position 0. So at the next boot each door went to the
middle of its travel (closed is -45 by default, open +70) and reported closed. That happened after every defaults
write made at boot, over the RAM copy before it is read, so zeros: a fresh chip, a new `EEPROM_VERSION`, `erase`, the
Blue+Gold reset. Appended settings would have done the same (Phase 4's zeroed copy). Not after `i`, as first written
here: `i` writes the defaults over the RAM copy in use, so the door states it held were kept. `b837256` adds
`_load_defaults_doors()`: each door's status is -1, "not known", and `setServoDefaults()`'s other branch closes the
door at its `servo_min`. The first door command saves a real state. `i` takes the same defaults, so its next boot now
closes the doors too. `clear` (NVM to 0x00, the version marker kept) is not a defaults write: the next boot takes its
zeros as the configuration, and the doors still go to the middle. That is unchanged.

**Bench, Roundhouse** (the user's). Phase 1's and Phase 2's per-node lists, and Phase 3's, plus:
1. Phase 1 with its TX FIFO of 10: the frames dropped with no other node on the bus, and none lost with one.
2. In `w`'s longest turn of each loop: Open All and Close All with every door configured, and the deferred write
   about 3 s after.
3. A wipe (`i`, then `erase`) runs to the end, over 10 s, with no watchdog reset.
4. The upgrade of a 155 KB image: the doors and the lights answer events through it.
5. The door states (`b837256`): with some doors open, `i` and a reboot close every door, and so does `erase`. Then
   open a door, wait 3 s for the save, and reboot: it stays open.

**Roundhouse bench, 2026-12-10 (the user):** steps A-E of [`node_backport_bench.md`](node_backport_bench.md#results)
passed, the long runs and the wipes included (Phases 1, 2, 3 and 6, and `b837256`'s door states): its bench is done.
F has nothing for it. The upload's time (item 4 above) was not sent.

### Turntable, 2026-12-08

Turntable shares the pilot's library, but its sketch, `callbacks.cpp`, `config_mem_helper.*` and `CDI.xml` are its own,
and it builds for two breakouts (`NodeConfig.h`). So `node_firmware.*` and `node_watchdog.*` are the pilot's files, and
the changes to Turntable's own files were made by hand to the same effect as Roundhouse's. Your uncommitted
`BoardSettings.h` (the stepper settings) and `NodeConfig.h` (the parallel breakout) stayed out of every commit: my
lines in `BoardSettings.h` were staged on their own (Decision 2). Every phase was built for both breakouts: the repo
as its `NodeConfig.h` stands (parallel), and a scratch copy with the SPI breakout. The only warnings are the display
libraries' own: 7 from `TFT_eSPI.h` (parallel), 6 from `TFT_eSPI_RA8876`'s `TOUCH_CS` `#warning` (SPI).

| Phase | Commit | What differed |
|---|---|---|
| 1 | `c577b4a` | The driver already had the reset and the TX FIFO of 10, with a two-stage SPI diagnostic under `LOG_SETUP`, and its plain `can.begin()` comes after that block. So the change went in by hand; the lines it changes are Roundhouse's `33f4b2a`'s. |
| 2 | `139d065` | The marker's board names the breakout: `node-v3.0-parallel-tmc2209` or `node-v3.0-spi-tmc2209` (`stepper-v<n>` on the STEPPER boards). `NODE_FIRMWARE_BOARD` is in `BoardSettings.h`, after `NodeConfig.h`: the first try, in `openlcb_user_config.h`, built with `board=node-v3.0`, because the library's headers include that file before `NodeConfig.h` names the breakout. The marker check after the build caught it. The hold (Decision 4) is below. `callbacks.cpp` had its own upgrade code (PicoOTA and LittleFS staging). The images are about 250 KB (parallel) and 280 KB (SPI). |
| 3 | `274a617` | The audit (below). |
| 4 | `b9d7fc0` | `EEPROM_APPENDED_ADDR`'s example is 2162, the end of the CDI's part. `References[]` (below). |
| 5 | `6a4c511` | The segment is "Parameters" (`CDI_PARAMETERS_*`), and its three groups are checked: Track at 128, Doors at 1495, Lights at 2120. The same stale `*_ADDR` defines, 2 bytes short, are gone. `Documentation/`'s generated files from 2026-01-30 stay, as history. |
| 6 | `a361451` | The README and `CLAUDE.md` (it said the `STEPPER_V295` board was the current target, with an 800×480 display). `_cdi_data[]` holds a comment line inside the array, so the splice now keeps comment lines. |

Every build: no errors, and only the display libraries' warnings. Phase 6's are 252,392 bytes (parallel) and
282,468 (SPI), with `sw=33.1` and their breakout in the marker.

**The hold during an upgrade** (Decision 4). `NodeFirmware_hold()` in `callbacks.cpp` sets a flag from Freeze until
the reboot, or until the upgrade ends without one. While it is set, `TurntableCallback()` acts on nothing but a track's
occupancy (the table commands, track moves, bridge lights and the dimmer are refused), and `touchIO()` acts on no touch
(the touch screen's moves, door commands and page changes). Each refusal prints a console line. A move under way
finishes. The door states and RailCom come in by other paths and still reach the display.

**Phase 3's audit.** `loop1()` (homing, calibration, position checks, `runStepper()`) does a step's work per turn,
with no waits. On Core 0 the one wait is the menu's reboot, `delay(1000)`, under 3 s. A page redraw, from a touch or an
LCC command, runs in one turn of `loop()`: `w` measures it on the bench. The direct EEPROM path is fed (the wipes take
over 10 s). `setup1()`'s display start, stepper setup and first page come before the watchdog is armed. Still not
covered: in the TFT_eSPI display modes, `tft.init()` waits for ever if the display does not answer, in `setup1()`,
before the watchdog is armed. That is as before.

**`References[]` and appended settings** (Phase 4). An appended version writes the defaults over the node's own fields
after the CDI's part. `Tracks[]` is worked out again from the CDI at boot. `References[]`, the reference positions
found by calibration, gets zeros while the CDI's `ReferenceCount` stays, so `positionCheck()` would compare the bridge
against zeros. `BoardSettings.h`, the README and `CLAUDE.md` say to find the reference positions again after such an
upgrade. Nothing appends yet. If it matters then, `ConfigMemHelper_write_defaults_from()` could move those fields up
instead of writing their defaults (not done).

**Bench, Turntable** (the user's). Phase 1's and Phase 2's per-node lists, and Phase 3's, plus:
1. The other breakout's `.bin` is refused (`for another board`), with both markers printed.
2. During an upload: a touch and an LCC track command each print `not acted on`; a move started just before it
   finishes; a track's occupancy still changes the display. After a refused image, both work again.
3. In `w`'s longest turn of each loop: each page (home, buttons, diagnostic; the settings page is commented out),
   a half turn, homing and calibration.
4. `W1` during a move: the bridge stops and the boot homes it. Whether the TMC2209 stays disabled through the reset
   (the motor free, or holding): Decision 3's hardware question.
5. Both breakouts, if both are on hand.

**Turntable bench, 2026-12-10 (the user):** steps A-E of [`node_backport_bench.md`](node_backport_bench.md#results)
passed, the long runs, the hold during an upload (Decision 4) and the wipes included (Phases 1, 2, 3 and 6). Item 5,
the other breakout, was not reported. The upload's time was not sent. The bench's
breakout is SPI, with a gearing of 1, `FULLSTEPS 400` and a stepping of 16: the repo's committed values (the user,
2026-12-10; the layout is the parallel breakout with a gearing of 15). The bench images were built again with them.
Decision 3's TMC2209 question (item 4): the bridge is free through a `W1` reset during a move.

### NodeTest, 2026-12-08

**NodeTest was not a git repository** (no `.git`, and no GitHub repo). The user had it put under git (2026-12-08):
`2ff8ec7` is the folder as it stood before the backport, with its `build/` image and `.vscode/` as the other node
repos keep theirs, and `.claude/settings.local.json` left out (`.git/info/exclude`). `e2f5497` is Phase 1, the
CAN driver's two files and the README. It has no remote: nothing is pushed.

- **Phase 1:** `src/pico/rpi_pico_can_drivers.cpp` and `.h` were byte for byte PixelLights' before `b3f76bf`, so they
  are now PixelLights' `b3f76bf` files, unchanged (CRLF in the folder, as the originals were): the controller reset, the
  `can.begin()` error and the frame dropping, with no FIFO size.
- **README:** the CAN test gains the empty-bus checks (steps 7 and 8), and the file tree's "`src/` ... do not modify"
  becomes §10's rule, with `src/pico/` as the sketch's own driver code.
- **Phase 6 not taken:** NodeTest has no `StandardVersion.h`; its SNIP version and `CDI.xml` stay at 2.1.
- Built with arduino-cli (a scratch copy with the one-line `sketch.yaml`, since its profile hides the libraries):
  0 warnings, 0 errors, 141,624 bytes (141,088 before).

**Bench, NodeTest** (the user's): Phase 1's three checks, per node, above. NodeTest's README now lists them as its CAN
test's steps 7 and 8.

**NodeTest bench, 2026-12-10 (the user):** all three passed, on the IDE's build of `e2f5497`.

## Not in this plan

- **The CommandStation's and the Booster's own work:**
  - calibration (§7.1 `+13`/`+17`);
  - track power, DCC, the RailCom detector and its PR 196 answers;
  - the station link, the display, WiFi and the web page.
- **Sending events with payload:** the library has it now, and no node needs it.
- **Roundhouse_3, the `- Copy` folders and the older experiment folders.**
- **Where the nodes are ahead:** they keep the RAM copy in step with every NVM write (`ConfigMemHelper_mirror_write()`
  in `rpi_pico_drivers.cpp`). Nothing to bring back to them.
