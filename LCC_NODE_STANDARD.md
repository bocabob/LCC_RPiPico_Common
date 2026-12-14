# LCC RPi Pico Node — Architectural Standard

This document is the cross-project source of truth for every LCC (OpenLCB) node
built on Bob Gamble's RPi Pico node board family. It governs conventions that
must stay consistent across repos so that any Claude Code session — in this
repo or any other node repo — produces code that fits the established
architecture instead of reinventing it per-project.

**Audience**: Claude Code sessions (and human contributors) working in any
`LCC_RPiPico_*` repository.

**Scope**: hardware/board conventions, file layout, the dual-core contract,
configuration-memory handling, and naming rules that apply to *every* node.
Per-project `CLAUDE.md` files document only what is specific to that node
(its purpose, its module list, its data flow) and should link back here
rather than restate these rules.

**Current node projects**: `LCC_RPiPico_Turntable`, `LCC_RPiPico_Roundhouse`,
`LCC_RPiPico_Clock_Lights`, `LCC_RPiPico_PixelLights`, `LCC_RPiPico_CommandStation`,
`LCC_RPiPico_Booster`.

> `LCC_RPiPico_CommandStation` and `LCC_RPiPico_Booster` (listed since
> Rev 15) are both past LCC/CAN integration and have CDI/EEPROM config
> memory now. `LCC_RPiPico_CommandStation` was checked against §7–§7.3 on
> 2026-09-24: §7.1 (protected region at `CONFIG_MEM_SIZE`, identity block
> at +0, `EEPROM_VERSION` marker at +12) and §7.3 (SNIP and `CDI.xml`
> mirror) are followed as written. Two deliberate deviations:
> - **§7's generated `Documentation/` artifacts**: it has none. Its CDI
>   byte layout is a hand-written `src/config/config_mem_layout.h`, and
>   `tools/check_cdi.py --fix-array` regenerates `_cdi_data[]` and checks
>   every CDI address, range and map against that header.
> - **§7.2's Blue+Gold gesture**: depends on the board (Rev 26).
>   - The board in use (the v3.0 Node board with a track daughter card):
>     not implemented. `gp5`/`gp28` are `MAIN_nFAULT` and `SVC_CS_PIN`
>     from boot, so the buttons are gone. Its CDI "Reset Control" value
>     (clear configuration at the next reset) does the same job.
>   - Its integrated board (KiCad `RPiPico_CS_int_v1`, not built yet):
>     implemented. That board moves Blue/Gold to `gp14`/`gp15`, and a build
>     with `CS_BOARD_INT_V1` runs the gesture (firmware 2026-10-10,
>     compiled, not yet on hardware). How its copy differs from §7.2's
>     code is recorded there.
>
>   The node ID is untouched either way, as §7.2 requires.
>
> `LCC_RPiPico_Booster` was checked against §7–§7.3 on 2026-11-25 (Rev 31):
> - §7.1 is followed: the identity at +0, the marker at +12, its calibrations
>   at +13 and +17.
> - §7.3 is followed: SNIP and `CDI.xml` mirror, `software_version` `31.1`,
>   `hardware_version` by board (`int_v1`, `int_v2`, `3.0`).
> - §7.2's gesture runs on `gp14`/`gp15` on its integrated boards (passed on
>   int_v1).
>
> The CommandStation's deviation applies here too: no generated
> `Documentation/` artifacts. Its `config_mem_t` is hand-maintained and
> static_asserted against `CDI.xml`'s addresses. Its firmware upgrade over
> LCC (from the CommandStation's, 2026-11-25) follows §10.1: offered only
> with room in LittleFS, and only an image whose identity marker names its
> product and board is flashed.
>
> Since Rev 33, §7 no longer asks for the `Documentation/` artifacts. The
> CommandStation's `check_cdi.py` and the Booster's `static_assert`s are the
> check §7 now asks for, so neither is a deviation any more.
>
> `LCC_RPiPico_PixelLights` piloted Rev 33 (`node_backport_plan.md` here,
> 2026-12-07/08), and Turntable, Roundhouse and Clock_Lights took it from
> PixelLights on 2026-12-08. All four were checked against §7–§7.3 and §10.1
> on 2026-12-08 (Rev 34), and follow them as written:
> - §7: `_cdi_data[]` is what `cdi_to_c_array.py` makes of `CDI.xml`,
>   `cdi_layout.h` regenerates unchanged, and `config_mem_helper.cpp`
>   `static_assert`s `config_mem_t` against it. The generated `*_ADDR` defines
>   are gone; Turntable's `Documentation/` files stay as history.
> - §7.1: `CONFIG_MEM_SIZE` is `(I2C_DEVICESIZE-64)`, with the identity at
>   +0 and the marker at +12 (Rev 31's first-boot rule). The appended
>   settings are in, their two defines commented out until a version appends.
> - §7.2: the gesture runs in `setup()` after the node is created and before
>   the boot check. Its caveat for Turntable's breakouts stands.
> - §7.3: `software_version` `33.1` from `StandardVersion.h`,
>   `hardware_version` from the board, the manufacturer and model from one
>   macro each, and `CDI.xml` mirrors all four.
> - §10.1: all four guards. PixelLights' `node_firmware.*` holds the first,
>   the second and the fourth, and each `sketch.yaml` is for arduino-cli,
>   with no profiles. The image's marker names the board, and on Turntable
>   the breakout (`node-v3.0-parallel-tmc2209` or `node-v3.0-spi-tmc2209`).
>
> They also have §8.1's watchdog (3 s) and §10.2's CAN driver; Turntable and
> Roundhouse keep their TX FIFO of 10. All four passed the bench (Rev 35):
> PixelLights on 2026-12-08 (the upgrade's checks, the watchdog, the appended
> settings and the CAN driver), Clock_Lights on 2026-12-09, and Roundhouse and
> Turntable on 2026-12-10 (the upgrade over LCC with its refusals, the
> watchdog with its long runs and the wipes, and the CAN driver; Turntable on
> its SPI breakout). The appended settings were benched on the pilot only, as
> planned. On Turntable a watchdog reset during a move leaves the bridge free
> until the boot homes it. `LCC_RPiPico_NodeTest`, the board-test sketch, took
> §10.2's driver only, and passed its bench on 2026-12-10.

---

## Index

1. [Purpose & Scope](#1-purpose--scope)
2. [Fixed Toolchain & Libraries](#2-fixed-toolchain--libraries)
3. [Reference Node Architecture](#3-reference-node-architecture)
4. [Board Versioning Convention](#4-board-versioning-convention)
   - [4.1 LCC Grounds, Bus Power and Isolation (Node board v3.1+)](#41-lcc-grounds-bus-power-and-isolation-node-board-v31)
5. [Pin Assignment Registry](#5-pin-assignment-registry)
6. [Breakout Board Catalog](#6-breakout-board-catalog)
7. [Configuration Memory (CDI/EEPROM) Conventions](#7-configuration-memory-cdieeprom-conventions)
   - [7.1 Protected NVM Region (above CONFIG_MEM_SIZE)](#71-protected-nvm-region-above-config_mem_size)
   - [7.2 Factory Reset Button Gesture](#72-factory-reset-button-gesture)
   - [7.3 SNIP Identity Fields (hardware_version / software_version)](#73-snip-identity-fields-hardware_version--software_version)
8. [Dual-Core Contract](#8-dual-core-contract)
   - [8.1 Hardware Watchdog](#81-hardware-watchdog)
9. [Naming Conventions](#9-naming-conventions)
10. [OpenLCB Integration Rules](#10-openlcb-integration-rules)
   - [10.1 Firmware Upgrade Through LCC](#101-firmware-upgrade-through-lcc)
   - [10.2 CAN Driver](#102-can-driver)
11. [Serial CLI Conventions](#11-serial-cli-conventions)
12. [Per-Project CLAUDE.md Template](#12-per-project-claudemd-template)
13. [Change Log](#13-change-log)

---

## 1. Purpose & Scope

Every node in this family shares one base hardware platform (the RPi Pico
"Node board," currently at revisions v2.5–v3.0) plus a swappable breakout
board for the node's specific job (stepper driver, servo driver, display,
NeoPixel strip, etc.). The software stack on top is the same OpenLCB C
library and the same handful of Arduino libraries on every node. What varies
is: which board revision, which breakout, which pins, and what the node
*does*.

This document exists so that variance is captured in **data** (board headers,
tables) rather than in divergent **architecture**. A Claude session reading
only this file and a project's own `CLAUDE.md` should be able to add a new
node, a new board revision, or a new breakout without guessing at conventions
already established elsewhere in the family.

What this document does **not** cover: node-specific business logic
(turntable phase switching, servo door sequencing, clock face rendering).
That belongs in the owning project's `CLAUDE.md` and source comments.

## 2. Fixed Toolchain & Libraries

These are fixed across the family — do not propose alternatives unless the
user explicitly asks to evaluate a replacement.

- **IDE**: Arduino IDE (primary) or VS Code with Arduino extension
- **Board package**: Raspberry Pi Pico 2, `rp2040:rp2040:rpipico2`, via
  [Philhower's RP2040 core](https://github.com/earlephilhower/arduino-pico#installation)
  — **never** the Mbed-based core
- **C++ standard**: `gnu++17`
- **Build config**: Tools > Flash Size **"4MB (Sketch: 2MB, FS: 2MB)"** (firmware upgrade
  through LCC needs that filesystem, [§10.1](#101-firmware-upgrade-through-lcc)), optimization
  "Small". The Arduino IDE keeps these per sketch itself and does not read `sketch.yaml`; that
  file is for arduino-cli only (Rev 27).
- **OpenLCB stack**: MustangPeak `OpenLcbClib` — vendored under `src/openlcb/`
  and `src/drivers/canbus/` in every project; treated as a fixed external
  dependency (see [§10](#10-openlcb-integration-rules))

**Library set** (install via Arduino Library Manager unless noted):

| Library | Role | Notes |
|---|---|---|
| `ACAN2517` (Pierre Molinaro) | CAN transceiver driver (MCP2517/18) | fixed, never substitute |
| `I2C_eeprom` (Rob Tillaart) | External EEPROM/FRAM read-write | fixed; `USE_TILLAART` selects this over the Adafruit alternative |
| `Wire`, `SPI` | I2C/SPI buses | Arduino core, fixed |
| `AccelStepper` | Stepper motion control | **local customized copy** under `src/application_drivers/` — do not replace with the stock library; only Turntable currently uses it |
| `PCA9685_servo_driver` / `PCA9685_servo` | I2C PWM servo control | used by Roundhouse-class (servo) nodes |
| `NeoPixelBus` | NeoPixel type definitions / strip control | used wherever NeoPixel output is required |
| `NeoPixelConnect` | Alternate NeoPixel driver (seen in Roundhouse `TTcomms.cpp`) | only when `NeoPixelBus` doesn't fit the use site |
| `TFT_eSPI` / native `RA8876_RP2040` | Display driving | display driver selection is a `ProjectConfig.h` choice — see [§4](#4-board-versioning-convention) |
| `LibPrintf` | `printf()` over Serial | optional, debug convenience |
| `OneWire` (Paul Stoffregen) + `DallasTemperature` (Miles Burton et al.) | DS18B20 1-Wire temperature sensing | only `LCC_RPiPico_Booster` currently uses it |

When a new node needs a capability not in this table, add the library here
with the same row format before using it in more than one project — that's
the signal it has graduated from "node-specific" to "family-standard."

## 3. Reference Node Architecture

Every node should be assembled from these named pieces. This is not
aspirational — it's the pattern already implemented in Turntable, Roundhouse,
Clock_Lights, and PixelLights; new nodes should match it from the start.

```
ProjectConfig.h          ← single switch: pick ONE board macro, ONE display driver macro
        │
        ▼
BoardSettings.h           ← #include "ProjectConfig.h"; dispatches on the board
        │                    macro to the matching board_configs/ header; also
        │                    holds NVM/storage size selection and global tuning
        │                    constants (EEPROM_VERSION, FREQUENCY, etc.)
        ▼
board_configs/
  BoardPins_<Family>_v<NN>.h   ← PHYSICAL pin topology only, one file per
                                  hardware revision. No functional meaning —
                                  just "this GPIO is connector X pin Y"
        │
        ▼
NodeConfig.h (optional)    ← FUNCTIONAL pin assignment layer, present when a
                               node needs to map physical connector pins to
                               roles (NeoPixel string A/B/C/D, button pins)
                               independent of board revision
        │
        ▼
<NodeName>.cpp / .h        ← the node's actuation/sensing logic (Turntable.cpp,
                               Roundhouse.cpp, NPlights.cpp, ClockDisplay.cpp)
callbacks.cpp / .h         ← the ONLY place OpenLCB consumers/producers are
                               registered and dispatched; bridges LCC events
                               to the node logic above
config_mem_helper.cpp/.h   ← CDI-driven EEPROM/FRAM config storage
mdebugging.h               ← shared dP()/dPH()/dPS() debug macro family,
                               compiled to no-ops unless DEBUG is defined
<NodeName>.ino             ← entry point: node init, consumer/producer
                               registration, serial CLI, setup()/loop()
```

**Rule of thumb when adding a file**: pin *topology* goes in
`board_configs/`, pin *function* goes in `NodeConfig.h` or the relevant
`BoardSettings.h` define, and node *behavior* goes in the node's own
`.cpp`/`.h` pair. Never hardcode a GPIO number outside `board_configs/`.

## 4. Board Versioning Convention

- `ProjectConfig.h` is **the single file to edit** when switching hardware
  target or display driver for a given project. It is "Step 1 (required):
  uncomment exactly one `LCC_BOARD_<FAMILY>_V<NN>` line. Step 2 (when the
  board has a display header): uncomment exactly one `DISPLAY_DRIVER_*` line."
- Board macro naming: `LCC_BOARD_<FAMILY>_V<NN>`, where `<FAMILY>` identifies
  the breakout combination and `<NN>` is the board revision (`25`, `26`,
  `27`, `28`, `29`, `295` for v2.95, `30`). `NODE` is the generic node board
  with no dedicated breakout — this is the only family going forward as of
  v3.0 (see [§5](#5-pin-assignment-registry)). `STEPPER` (Node board +
  integrated TMC2209/display, v2.4–v2.95) is **legacy and frozen** — do not
  add new `STEPPER` revisions; new stepper nodes use a generic `NODE` board
  plus the TMC2209 breakout (see [§6](#6-breakout-board-catalog)).
- Each macro maps to exactly one `board_configs/BoardPins_<Family>_v<NN>.h`,
  selected via `#if defined(...) / #elif / #error` chain in `BoardSettings.h`.
  The `#error` fallback is mandatory — a project must fail to compile rather
  than silently pick a default board.
- `BoardSettings.h` includes `ProjectConfig.h` itself (not the other way
  around) so every translation unit gets consistent defines through its own
  `#include "BoardSettings.h"`, not just the `.ino`.
- Display driver selection (`DISPLAY_DRIVER_RA8876_NATIVE` vs
  `DISPLAY_DRIVER_RA8876_TFTESPI` vs `DISPLAY_DRIVER_SSD1963_PARALLEL`) is
  independent of board selection but constrained by it — document in the
  `BoardPins_*.h` header comment which display drivers a given board
  revision supports, and `#error`/no-op stub boards that don't have a
  display header at all.
- **New board revision checklist**:
  1. Add `board_configs/BoardPins_<Family>_v<NN>.h` with a header comment
     describing the physical hardware (base board + breakout combination)
     and how it differs from the nearest prior revision.
  2. Add the `#elif defined(LCC_BOARD_<FAMILY>_V<NN>)` arm in every
     `BoardSettings.h` across projects that share the family (a new Node
     board revision affects PixelLights, Clock_Lights, Roundhouse, *and*
     Turntable simultaneously — update all four, even if only tested on one).
  3. Add the new line (commented out) to every project's `ProjectConfig.h`
     header comment table.
  4. Note shared/conflicting pins explicitly (e.g. "gp21/gp22 shared with
     Blue/Gold buttons — unavailable on this variant") — this has bitten
     past revisions (v2.95 stepper) and is the single most important thing
     to get right in a new board header.

### 4.1 LCC Grounds, Bus Power and Isolation (Node board v3.1+)

**Grounds (every node).** RJ45 pins 3 and 6 (CAN_GND, CAN_SHIELD) and pin 7 (PWR_NEG) are tied to
the node's GND.
- S-9.7.1.1 requires pins 3 and 6 to be joined. It permits tying pin 7 to them, and OpenLCB
  devices do so.
- On v3.1, JP1 ties pin 7 and JP4 ties pins 3/6; both are solder jumpers that ship bridged.
- TN-9.7.1.1's alternative to a straight tie is 10 Ω plus a ferrite bead. The jumpers leave room
  for that; it is not the default.
- v3.0 and earlier tied pin 7 only, and left 3/6 unconnected.

**Who is isolated (Balazs Racz, TCS, on the OpenLCB list, 2026-09-30):**

| Device | Isolation | Why |
|---|---|---|
| Accessory node (bus power, or its own supply that powers nothing else) | **None.** Plain transceiver (MCP2562FD), grounds tied | Only one ground connection, so no loop. An isolated transceiver would be cost and parts limits for nothing |
| **Command station** | **None.** Its ground *is* the reference | Its track ground is the LCC bus ground, the booster-common reference, and the reference for the DCC it drives on pins 4/5 |
| **Booster** | **Isolated CAN** (e.g. ISO1044) **and an isolated pins 4/5 DCC input** | Its track ground joins the command station's through booster common, so its bus side must float from its power side. That is a property of the booster's design; a switch cannot set it |
| USB-LCC adapter, or a node used as one (e.g. the command station's USB hub on the layout) | **Isolated**, on the USB side or the CAN side | The PC's ground is a second ground. Otherwise keep USB for the bench |

**USB on any node is for the bench (Rev 28):** flashing, the serial console and a USB hub all tie
the PC's ground to the node's. On a booster the USB port is on the track side of its isolation, so
it bypasses it. On a layout, reach the node over LCC or WiFi, or through an isolated USB-LCC
adapter. Write it the same way in each project's documents: WiFi (or LCC) for operation, USB on
the bench only.

**Bus power (v3.1): J3, four 2.54 mm header pins in a T and one shunt** (footprint
`LCC:PinHeader_T4_P2.54mm_LCC_PowerSelect`, positions printed on the silkscreen). The shunt joins
the common pin (the node's rail) to one of:

| Position | Power |
|---|---|
| **BUS** | Bus power into the node through D2/D3. VEXT, if connected, is OR-ed in but never reaches the bus |
| **INJECT** | The node's rail is wired to the bus. VEXT feeds the bus, or the bus feeds the node without VEXT |
| **LOCAL** (parking pin, or no shunt) | Bus power not used; VEXT only |

Rules for bus power:
- **INJECT:** VEXT must be 9–15 V (the standard's range for a supplying node), from a supply that
  powers nothing else ground-referenced. Never inject from a track supply; the one exception is
  the command station's own regulator (below).
- **Current:** a supplying node may provide 500 mA per jack (TN-9.7.1.1: jacks either share
  500 mA or are powered separately at up to 500 mA each), and must be labelled with its maximum.
  - v3.1 has one 500 mA PTC per jack (Bel Fuse 0ZCG0050AF2C, 1812), so INJECT can pass up to
    1 A through J3.
  - That is why J3 is a header and shunt (rated 2–3 A), not a slide switch: miniature slides
    top out at 500 mA.
  - The shunt's geometry allows only one position at a time: the outer pins are 5.08 mm apart
    and the diagonals 3.6 mm.

**Bus power on DCC devices (Rev 25):**

| Device | Takes power from the bus | Injects bus power |
|---|---|---|
| **Command station** | **Never.** All of it runs from its own supply | **Yes, it provides injection**, rules below |
| **Booster** | **Never** | **Never** |

Why neither takes bus power:
- The bus gives at most 500 mA per jack, far too little for track power. Running only the logic
  from the bus would split the device across two supplies, so it would be half working whenever
  one of them is off.
- On a booster, it would also make the isolated CAN side depend on the bus being powered.

**Command station injection:**
1. The track supply is often above 15 V (larger scales), so injection goes through the command
   station's own regulator, with its output inside 9–15 V. Its ground is the station's GND, which
   is already the bus reference, so this is the one case where bus power may be derived from a
   track supply.
2. Each jack is limited to 500 mA (one PTC per jack, as on v3.1), and the board is labelled with
   its maximum.
3. Injection can be turned off (a shunt or a switch, like v3.1's J3), for layouts that already
   have an LCC power supply.
4. Until the integrated command station board exists, the node board's J3 rules above apply as
   they are.

**Booster:** it never injects, because its bus side floats from its power side. Bus power taken
from its own supply would bridge that isolation. Its isolated CAN side gets its power from an
isolated DC-DC converter, or from a transceiver with built-in isolated power, not from the bus.
The pins 4/5 DCC input needs no power on the bus side: the DCC signal drives the opto's LED.

**Other v3.1 rules:**
1. A CAN ESD diode (NUP2105L) on CANH/CANL.
2. No bus termination on the node board. It is optional in S-9.7.1.1; use plug-in terminators
   (RR-CirKits).
3. No firmware change: the CAN controller (MCP2518FD) and its pins are unchanged.

**Boards:**
- **v3.1** (`KiCad/LCC-Pico-Node_v3-1`) implements this; its design note has the details.
- **The Lite board** is bus-powered only, which these rules allow.
- An isolated transceiver design (ISO1044 plus an isolated 5 V) was drawn for v3.1 first and
  withdrawn the same day, for the reasons in the table. It is kept in that project's backups as a
  starting point for the Booster.

## 5. Pin Assignment Registry

Maintain one table per board family. Treat **fixed-function traces** (CAN,
primary I2C storage bus) as identical across all revisions of a family
unless a board header explicitly says otherwise; treat **connector pins**
(IO1/IO2/IO3) as available for whatever breakout is attached.

### Node board family (generic; no dedicated breakout)

| Function | v2.5 | v2.6 | v2.7 | v2.8 | v2.9 | v3.0 |
|---|---|---|---|---|---|---|
| CAN (MCP2517/18, SPI) | gp16-20 | gp16-20 | gp16-20 | gp0-4 | gp0-4 | gp0-4 |
| I2C storage (EEPROM) | I2C1 gp26/27 | gp26/27 | — | I2C1 gp6/7 | I2C1 gp6/7 | I2C1 gp6/7 |
| Secondary I2C | I2C0 gp4/5 | I2C0 gp4/5 | I2C0 gp4/5 | I2C0 gp16/17 | none | none |
| Dedicated NeoPixel pins | gp2/3/6/7 | gp2/3/6/7 | none (I/O headers only) | none | none | none |
| Buttons (Blue/Gold) | gp21/gp22 | gp21/gp22 | gp21/gp22 | gp21/gp22 | gp21/gp22 (shared w/ IO2 pins 8/9) | gp5 (shared w/IO2 pin 10)/gp28 (shared w/IO3 pin 5)|
| I/O - 1 | gp15-8 |gp15-8|gp0-7|gp8-15|gp8-15|gp8-15|
| I/O - 2 | none |none|gp8-15|gp18-28|gp16-26|gp16-22, 5|
| I/O - 3 |none|none|none|none|gp26-28|gp26-28|

> Fill in v2.5–v2.8 columns from each board's `BoardPins_Node_v*.h` as they're
> revisited; v3.0 is current as of this writing (see
> `BoardPins_Node_v30.h` once added per project — not yet created in any repo).

### Stepper family (Node board w/ integrated stepper & display or breakout)
Stepper family nodes are depreciated with v3.0 adopting a generic node with functional breakout boards.
| Function | v2.4 | v2.7 | v2.9 | v2.95 |
|---|---|---|---|---|
| Display controller | SSD1963 (8-bit parallel, 800×480) | RA8876 (SPI, 1024×600) | RA8876 (SPI, 1024×600) | RA8876/LT7381 native (SPI1, 1024×600) |
| CAN | — | gp16-20 | gp0-4 | gp0-4 |
| Display bus | parallel | SPI (shared w/ CAN bus pins on v2.7) | SPI | SPI1 gp8-11 (no conflict with CAN SPI0) |
| Stepper breakout location | on-board | I/O-1 | I/O-1 | I/O-2 (TMC2209) |
| Stepper EN/STEP/DIR | board-specific | — | — | gp21/gp22/gp26 (EN+STEP share Blue/Gold buttons — **unavailable** on v2.95) |
| Touch controller | — | — | — | gp12/13 (I2C0/Wire) |

Always cross-reference the header comment in the relevant
`board_configs/BoardPins_*.h` file — it documents pin sharing and conflicts
in more detail than a table can carry, and is the authoritative source if
this table and the header ever disagree.

**Reserved sentinel values** (defined once in each project's
`BoardSettings.h`, used by board headers): `UNUSED_PIN = 127`,
`PWR_VCC = 126`, `PWR_GND = 125`, `PWR_AGND = 124`, `PWR_VREF = 123`. Use
these rather than `-1` or `0` for connector pins that carry power/ground
instead of a GPIO signal.

## 6. Breakout Board Catalog

| Breakout | Bus | Typical address/CS | Used by | Notes |
|---|---|---|---|---|
| TMC2209 stepper breakout | step/dir GPIO + I2C passthrough | n/a (GPIO) | Turntable (Stepper family) | Provides EN/STEP/DIR, home/bridge sensors, NeoPixel pass-through; plugs into I/O-1 (v2.7/v2.9) or I/O-2 (v2.95) |
| PCA9685 servo driver | I2C | `0x40` (`SERVO_ADDRESS`) | Roundhouse | Up to 16 channels; callback always reports address 0 — node code must poll, not rely on the callback (see Roundhouse `CLAUDE.md`) |
| 24LC256 EEPROM (or 24LC512/128/64/...) | I2C | `0x50` (`STORAGE_ADDR`) | All nodes | Size selected via `I2C_DEVICESIZE` in `BoardSettings.h`; must match `CONFIG_MEM_SIZE` |
| RA8876/LT7381 display | SPI (native) or SPI via TFT_eSPI | `DISPLAY_CS` per board header | Turntable, Clock_Lights | LT7381 is register-compatible with RA8876 — native library works unchanged |
| SSD1963 display | 8-bit parallel | n/a | Turntable v2.4 only | Legacy; superseded by RA8876-based boards |
| XPT2046 touch controller | SPI or I2C depending on board | `TOUCH_SDA`/`TOUCH_SCL` or SPI pins | Turntable, Clock_Lights (v2.95) | v2.95 wires touch via I2C0 (Wire) regardless of display bus |
| NeoPixel strip (direct GPIO) | single-wire | n/a | PixelLights, Clock_Lights, Roundhouse (optional) | Pin(s) named `NeoPixel_PinA/B/C/D`, defined per board header or `NodeConfig.h` |

### 6.1 Breakout Pin Assignments
#### TMC2209 stepper breakout
| Pin | Signal |
|---|---|
| I/O-2:Pin1 | SDA |
| I/O-2:Pin2 | SCL |
| I/O-2:Pin3 | Bridge Sensor |
| I/O-2:Pin4 | Home Sensor |
| I/O-2:Pin5 | Ground |
| I/O-2:Pin6 | +3.3 Vin |
| I/O-2:Pin7 | NeoPixel Data |
| I/O-2:Pin8 | Stepper Enable |
| I/O-2:Pin9 | Stepper Step |
| I/O-2:Pin10 | Stepper Direction |

#### SPI Display — XPT2046 Resistive Touch
| Pin | Signal |
|---|---|
| I/O-1:Pin1 | D_SDO/RX |
| I/O-1:Pin2 | D_CS |
| I/O-1:Pin3 | D_CLK |
| I/O-1:Pin4 | D_SDI/TX |
| I/O-1:Pin5 | Ground |
| I/O-1:Pin6 | + Vin (3.3 or 5V) |
| I/O-1:Pin7 | RTP_DOUT |
| I/O-1:Pin8 | RTP_CS |
| I/O-1:Pin9 | D_RST |
| I/O-1:Pin10 | open |

#### SPI Display — Capacitive Touch
| Pin | Signal |
|---|---|
| I/O-1:Pin1 | D_SDO/RX |
| I/O-1:Pin2 | D_CS |
| I/O-1:Pin3 | D_CLK |
| I/O-1:Pin4 | D_SDI/TX |
| I/O-1:Pin5 | Ground |
| I/O-1:Pin6 | + Vin (3.3 or 5V) |
| I/O-1:Pin7 | T_SDA |
| I/O-1:Pin8 | T_SCL |
| I/O-1:Pin9 | D_RST / T_RST |
| I/O-1:Pin10 | D_BL / T_RST / T_INT |

> **Shared RST gotcha** (found during Turntable v3.0 bring-up, 2026-06-21):
> `D_RST`/`T_RST` are the *same physical pin* on this breakout. The touch
> library's chip-type auto-detection (`BBCapTouch::reset()` in
> `my_bb_captouch.cpp`) issues real 100ms-low/250ms-high reset pulses on
> `TOUCH_RST` while probing for GT911/CHSC6540/AXS15231 — and since that's
> the same pin as `DISPLAY_RST`, it also resets the RA8876/LT7381 display
> controller back to power-on defaults. If touch init (`tp.init()`) runs
> *after* display init (`tft.init()`), as it normally does, every subsequent
> draw call succeeds (no error, no hang — the SPI bus and register-write
> protocol still work) but produces **nothing visible**, because the
> display chip's own timing/enable registers were silently reset.
>
> **Fix**: re-run `tft.init()` (and `tft.setRotation()`) immediately after
> `tp.init()` returns, whenever `TOUCH_RST == DISPLAY_RST`. See
> `LCC_RPiPico_Turntable/UserInterface.cpp`'s `setupDisplay()` for the
> guarded (`#if (TOUCH_RST == DISPLAY_RST)`) implementation — apply the same
> pattern to any other project/combo that shares these pins on this
> breakout. Symptom to watch for: display reports a clean init (correct
> chip ID, "Display initialization complete!") and the app's own setup
> functions all return normally with no hang, but the screen stays
> completely blank (not even a black-on-black ambiguity — diagnostic fills
> in *non-black* colors, tested **before** touch init, also fail to show
> once the page-drawing code runs **after** touch init).

> **Stray "CDI text on screen" bug — a long misdiagnosis before the real
> cause** (found during the same bring-up, 2026-06-21, once the blank-screen
> issue above was fixed). Symptom: a line of text resembling fragments of
> the node's own CDI XML (e.g. `</name></eventid></group></segment></cdi>`,
> later `wValue='yes'></slider></hints></int><eventid><name>Low-Luminosity On`)
> appeared during the homing animation, partially overwritten as later
> graphics drew on top of it, never recurring once homing completed.
>
> **Four theories were tried and disproven** before the real cause was
> found — recorded here so they aren't re-tried:
> 1. Scroll/margin window unset to the real panel size — wrong; this
>    library's `HDW`/`VDH` globals are already hardcoded to 1024/600.
> 2. `fillScreen()` bypassing the hardened `fillRect()` and failing on an
>    unverified full-panel GE call — the override is still good practice
>    (kept in `TT_Display::fillScreen()`) but changed nothing.
> 3. Unclamped `TrackCount` causing an out-of-bounds read in `drawTracks()`
>    — a *real* bug (now fixed, see §6.1's other entry on this), but not
>    *this* symptom; clamping it changed nothing either.
> 4. Network/CDI-stream crosstalk on a shared CAN bus — invalidated
>    immediately: the node under test had no CAN connection at all, only USB.
>
> The breakthrough was timing, not content: the artifact appeared **after**
> the home page finished drawing but **before** homing completed — i.e.
> during repeated calls to `drawBridge()` (invoked from `updateBridgeAnimation()`
> on Core 0 as the stepper visually moves toward home), not during the
> one-time initial page draw every earlier theory assumed.
>
> **Actual root cause**: `drawBridge()` (`UserInterface.cpp`) does
> `tft.drawString(TrackName[ConfigMemHelper_config_data.CurrentTrack], ...)`
> with no bounds check. `CurrentTrack` is a **top-level** `config_mem_t`
> field — not under `.attributes` — so it's runtime state, not a CDI-defined
> value, and **none** of the `_load_defaults_*` functions ever set it. An
> `'r'` (wipe to `0xFF`) + `'i'` (write CDI defaults) reset therefore left it
> at **255**. `TrackName[255]` reads 6375 bytes past the 20-entry
> (`MAX_TRACKS`), flash-resident (`const`) array — landing on whatever the
> linker placed next, which in this build was close enough to the embedded
> `_cdi_data[]` (also `const`/flash) to render genuine, readable CDI text.
> Deterministic stale byte → same landing spot every boot; `drawBridge()`
> called repeatedly during homing → exactly the observed window;
> `MoveToTrack()` later setting `CurrentTrack` legitimately → why it stopped
> once homing finished and a real track move occurred.
>
> **Fix**: same pattern as the `TrackCount`/`DoorCount` fix, applied to this
> field too — `config->CurrentTrack` is now explicitly defaulted in
> `_load_defaults_attributes()` and clamped to `MAX_TRACKS-1` once inside
> `ConfigMemHelper_read()`, plus a belt-and-suspenders local clamp at the
> `drawBridge()` call site itself.
>
> **The general lesson, twice-confirmed now**: any `config_mem_t` field used
> as an array index or loop bound — whether under `.attributes` (CDI-defined)
> or a top-level field (runtime state) — needs (a) an explicit default in the
> loader so a factory reset actually initializes it, and (b) a clamp at the
> NVM-read boundary, not at each use site. Top-level fields are easy to miss
> precisely *because* they're not CDI-defined — nothing on the JMRI/config-tool
> side will ever validate them, so a missing default is invisible until
> something indexes an array with the stale value.

#### Parallel Display — Capacitive Touch
| Pin | Signal |
|---|---|
| I/O-1:Pin1 | DB0 |
| I/O-1:Pin2 | DB1 |
| I/O-1:Pin3 | DB2 |
| I/O-1:Pin4 | DB3 |
| I/O-1:Pin5 | Ground |
| I/O-1:Pin6 | + 5V |
| I/O-1:Pin7 | DB4 |
| I/O-1:Pin8 | DB5 |
| I/O-1:Pin9 | DB6 |
| I/O-1:Pin10 | DB7 |
| I/O-2:Pin1 | T_SDA |
| I/O-2:Pin2 | T_SCL |
| I/O-2:Pin3 | Bridge Sensor |
| I/O-2:Pin4 | Home Sensor / D_RST |
| I/O-2:Pin5 | Ground |
| I/O-2:Pin6 | + 3.3 V |
| I/O-2:Pin7 | NeoPixel Data |
| I/O-2:Pin8 | Stepper Enable |
| I/O-2:Pin9 | Stepper Step |
| I/O-2:Pin10 | Stepper Direction |
| I/O-3:Pin1 | Stepper Direction (common w/IO2-10)|
| I/O-3:Pin2 | D_WR |
| I/O-3:Pin3 | AGND |
| I/O-3:Pin4 | VREF |
| I/O-3:Pin5 | D_D/C |
| I/O-3:Pin6 | Ground |

> Corrected 2026-06-20: the original breakout design had Pin4/Pin5 transposed
> (D_D/C was assigned to the VREF pin). The table above now matches the v3.0
> board's actual I/O-3 wiring: Pin4 stays VREF (analog reference, not used by
> this breakout) and Pin5 carries D_D/C (gp28, shared with `GOLD_BUTTON_PIN`
> — Gold button is unavailable when this breakout is in use). See §3's
> Turntable `NodeConfig.h` for the implemented mapping.

When a new breakout is introduced, add a row here and reference it from the
new board family's `LCC_BOARD_<FAMILY>_V<NN>` naming.

## 7. Configuration Memory (CDI/EEPROM) Conventions

- Config is persisted to external I2C EEPROM (or FRAM), described by the
  project's `CDI.xml` (in the sketch folder). Since Rev 33 it is the one
  source of the layout. Two files are generated from it with
  `cdi_to_c_array.py`, and both are regenerated whenever it changes:
  - `_cdi_data[]` in `openlcb_user_config.c`, the CDI the node serves (below);
  - `cdi_layout.h` (`--layout`): where each segment starts and ends, and
    where each element directly in a segment starts, worked out as a
    configuration tool reads the XML (origins, offsets, sizes, replications).
- `config_mem_t` (`config_mem_helper.h`) is written to match `CDI.xml`.
  `config_mem_helper.cpp` `static_assert`s it against `cdi_layout.h`: each
  segment's member starts and ends where the CDI's segment does, and
  elements are checked where it is worth it. A struct that drifts from the
  CDI does not compile, and neither does a CDI changed without its struct.
  Fields that are not in the CDI (event states, for example) go after the
  CDI's part, at `CDI_SPACE_253_END`.
  - Reference: `LCC_RPiPico_PixelLights` (`a49b0e5`).
  - Found there: its generated `*_ADDR` defines were 2 bytes short of its
    CDI from the Reset Control on, while the struct matched. Nothing failed,
    because nothing read them.
  - Before Rev 33, three generated files were to live in `Documentation/`
    (`config_mem_map.h`, `config_mem_reset.c/.h`, a dated copy of the CDI).
    Only Turntable had them, dated 2026-01-30, and they stay there as
    history. The CommandStation's `tools/check_cdi.py` and the Booster's
    hand-written `static_assert`s do the same check, and they stay.
- Config structs use `#pragma pack(push, 1)` for exact, predictable memory
  layout, required because the layout must match `CDI.xml` byte for byte (the
  check above).
- `EEPROM_VERSION` (in `BoardSettings.h`) gates whether stored config is
  considered valid. Bump it whenever the CDI/struct layout changes, so a
  stale EEPROM gets reset to defaults rather than misread. A version that
  only appends settings at the end of the CDI, and moves nothing, may keep
  the configuration instead (Rev 33, §7.1's appended settings).
- **Deferred writes**: direct EEPROM writes from an event callback block
  Core 0 for 200–500ms and stall CAN processing. The established pattern is:
  set a `_config_dirty` flag on any state change, and flush from the 100ms
  timer after a quiet period (Roundhouse uses 30 ticks ≈ 3 seconds). New
  nodes should reuse this pattern rather than writing to EEPROM synchronously
  in a callback.
- `CDI.xml`'s `<manufacturer>/<model>/<hardwareVersion>/<softwareVersion>`
  must mirror `openlcb_user_config.c`'s `.snip.name/model/hardware_version/
  software_version` exactly — see §7.3 for how those SNIP fields themselves
  are derived/composed.
- Storage backend selection (`USE_I2C_STORAGE` vs `USE_INTERNAL_FLASH_STORAGE`,
  `EXTERNAL_EEPROM` vs `EXTERNAL_FRAM`, `USE_TILLAART` vs Adafruit) lives in
  `BoardSettings.h` next to the board dispatch — keep this block in sync
  across projects unless a node has a specific reason to diverge.
- **Regenerating the CDI byte array**: `openlcb_user_config.c`'s
  `static const uint8_t _cdi_data[] = { ... }` must be kept in sync with
  `CDI.xml` by hand any time the XML changes (there is no build-time
  codegen step for it). Use `LCC_RPiPico_Common/cdi_to_c_array.py` rather
  than editing the array by hand or using the browser-based
  `cdi_fdi_wizard.html` tool's "Array" tab, which requires more manual
  copy/paste:
  ```
  python cdi_to_c_array.py <project>/CDI.xml -o out.txt
  python cdi_to_c_array.py <project>/CDI.xml --layout -o <project>/cdi_layout.h
  ```
  The second line writes `cdi_layout.h` whole. It has no date in it, so an
  unchanged `CDI.xml` regenerates the same file.
  Splice the byte-array body (between `.cdi = {` and the closing `},`) from
  `out.txt` into `_cdi_data[]`, preserving that project's existing
  formatting immediately before the first byte line (some projects have a
  `// CDI byte array.` comment there, some just a blank line — match
  whichever file you're editing). Fields that use `sizeof(_cdi_data)`
  (e.g. `.address_space_configuration_definition.highest_address`) update
  automatically; the `#define USER_CDI_ARRAY_SIZE` the script prints is
  informational only — separately confirm `CONFIG_MEM_SIZE` (driven by
  `I2C_DEVICESIZE` in `BoardSettings.h`) is still large enough to hold the
  new array, since the script does not check this.

### 7.1 Protected NVM Region (above `CONFIG_MEM_SIZE`)

CDI-driven config memory (above) is wiped wholesale by the `clear`/`erase` console
commands (§11; `c`/`r` before Rev 32) and by a CDI/struct layout change bumping `EEPROM_VERSION`. Some
data must survive *both* of those — most importantly the node's own LCC
identity — so it lives in a **separate, protected region** above
`CONFIG_MEM_SIZE`, out of reach of the config wipe/reset bounds checks.

**Size constraint**: `CONFIG_MEM_SIZE` must be **less than** `I2C_DEVICESIZE`
(or the internal-flash-emulation size) by enough bytes to fit the protected
region. The existing driver bounds check
(`if (address > CONFIG_MEM_SIZE - 1)`) already keeps config-memory wipes from
reaching anything above it — that's the mechanism this region relies on; do
not change the wipe commands or `config_mem_helper.cpp` bounds checks to
"fix" this, they're protecting the gap by design.

**Standard definition**: define `CONFIG_MEM_SIZE` in `BoardSettings.h` as
`#define CONFIG_MEM_SIZE (I2C_DEVICESIZE-64)` — a formula off the active
`I2C_DEVICESIZE`, not a separate hardcoded literal that has to be
remembered and kept in sync by hand whenever `I2C_DEVICESIZE` changes.
**The parentheses are required, not stylistic**: an unparenthesized
`I2C_DEVICESIZE-64` expands wrong wherever `CONFIG_MEM_SIZE` is used in a
division elsewhere in the codebase — e.g. `CONFIG_MEM_SIZE / sizeof(buffer)`
becomes `I2C_DEVICESIZE-64 / sizeof(buffer)` = `I2C_DEVICESIZE -
(64/sizeof(buffer))`, not `(I2C_DEVICESIZE-64) / sizeof(buffer)`. This exact
bug was found in `LCC_RPiPico_Turntable` on 2026-06-28: it silently made
`ConfigMemHelper_reset_config_mem()`/`_clear_config_mem()` (the `'r'`/`'c'`
serial commands then; `erase`/`clear` since Rev 32) loop roughly 32767 times instead of 511, hammering the
same clamped address with rapid-fire writes and producing consistent I2C
Wire timeouts (error code 5). Fixed there and standardized across all four
projects (Turntable, Roundhouse, PixelLights, Clock_Lights) on 2026-07-08.

Reserve **64 bytes** above `CONFIG_MEM_SIZE` for this region (not just the 12
bytes the identity block needs) so future protected items — calibration
constants that shouldn't reset with config, a provisioning/lock flag, a
per-node serial number distinct from the LCC node ID, etc. — have a place to
go without another `CONFIG_MEM_SIZE` shrink and a `NODE_IDENTITY_ADDR`
renumbering. Lay it out as a fixed registry, append-only, each item at a
defined offset/size so the offsets never shift as new items get added:

| Offset (from `CONFIG_MEM_SIZE`) | Size | Item | Status |
|---|---|---|---|
| `+0` | 12 bytes | Node identity block (`node_identity_t` — magic, 6-byte node ID, CRC) | implemented (PixelLights) |
| `+12` | 1 byte | `EEPROM_VERSION` marker — records which layout version last wrote real config-memory defaults (see the `EEPROM_VERSION` gap note below) | implemented (Booster) |
| `+13` | 4 bytes | Main track current calibration (`LCC_RPiPico_CommandStation`; the track current on `LCC_RPiPico_Booster`, the same power stage): a `uint16` in parts per ten thousand that scales the current readings, then its bitwise complement, so a blank chip reads as none | implemented (CommandStation, Booster) |
| `+17` | 4 bytes | Supply voltage (VM) calibration (`LCC_RPiPico_Booster`): the same format as `+13`, scaling the supply-voltage readings | implemented (Booster) |
| `+21` | 43 bytes | Reserved for future protected items | unallocated |

**`EEPROM_VERSION` was defined but never actually checked anywhere in this
family until Booster's Phase 2** — worth knowing if working in any other
project here. `BoardSettings.h`'s own comment describes its intended
purpose ("bump it whenever the CDI/struct layout changes, so a stale EEPROM
gets reset to defaults rather than misread"), but `_check_for_nvm_initialization()`
in every existing `.ino` only checks whether config-memory byte 0 is `0xFF`
— it never compares a stored version marker against the firmware's own
`EEPROM_VERSION`. A chip already initialized under an *older, smaller*
`config_mem_t` still passes that "byte 0 isn't blank" check after a firmware
update adds new struct fields, leaving the new fields as uninitialized
leftover bytes rather than real defaults — this is exactly the bug that
surfaced on Booster's own Phase 2 (`+12`'s new marker, above, plus the
matching `_check_for_nvm_initialization()` logic in that project's `.ino`,
is the fix).

**Backported 2026-11-25 (Rev 31)** to Turntable, Roundhouse, Clock_Lights and
PixelLights: `NodeIdentity_read/write_eeprom_version()`, the check at boot,
and the marker written after the defaults by the boot check, the Blue+Gold
gesture and `'i'`. **The first-boot rule:** a chip with a configuration but
no marker at all (0xFF, written by firmware from before the marker) keeps
its configuration, taken as the firmware's `EEPROM_VERSION`, and is marked.
So the update that brings the marker does not wipe a deployed node. If that
same update also changes the layout, send `'i'` once. Otherwise defaults are
rewritten when config byte 0 is blank or the marker holds another version.
The Booster follows the same rule. The CommandStation rewrites its defaults
on any marker but its own, 0xFF included.

**Appended settings (Rev 33).** A version that only appends settings at the
end of `CDI.xml` and moves nothing keeps a chip's configuration:
- `BoardSettings.h` gives `EEPROM_VERSION_APPENDED_FROM` (the version before)
  and `EEPROM_APPENDED_ADDR` (the CDI address where the appended settings
  start). The boot check (`_check_for_nvm_initialization()`) then treats a
  chip marked with that version this way:
  - it keeps every byte before that address;
  - it writes the defaults from that address to the end of `config_mem_t`
    (`ConfigMemHelper_write_defaults_from()`);
  - it marks the chip with the new version. If the write fails, the marker
    stays, so the next boot tries again.
- Any other version change still writes every default. Remove both defines
  with the next change that moves anything; until a change appends
  something they stay commented out.
- Fields that are not in the CDI sit after the CDI's part (§7), so they move
  up past the appended settings. The defaults written from
  `EEPROM_APPENDED_ADDR` on cover them too. PixelLights' event states are
  such fields: they come back as unknown.
- Default event IDs are numbered in the order the defaults are loaded, so an
  appended setting's default event takes the next number and moves none.
- References: the Booster's 8 → 9 (its RailCom detector, 2026-11-27), and
  PixelLights' bench of 2026-12-08: a test build appended a segment at
  3700, and the chip kept its settings while the new setting read its
  default.

When a new protected item is needed, claim the next unused offset, document
it in this table with its status, and shrink the "Reserved" row accordingly.
Never reuse or repack existing offsets — that's what makes the layout safe
to share across a fleet of nodes provisioned at different firmware versions.

**Node identity block structure** (current implementation, validated in
PixelLights — see that project's memory for full design rationale):

```c
// NodeIdentity.h
#define NODE_IDENTITY_MAGIC  0xDEADBEEF
#define NODE_IDENTITY_ADDR   CONFIG_MEM_SIZE  // first address above config space

#pragma pack(push, 1)
typedef struct {
    uint32_t magic;      // NODE_IDENTITY_MAGIC when provisioned
    uint8_t  node_id[6]; // 6-byte big-endian node ID
    uint16_t crc;        // simple XOR checksum over magic + node_id
} node_identity_t;       // 12 bytes
#pragma pack(pop)
```

**Write-then-verify, not write-then-trust**: `NodeIdentity_write()` must not return success based solely on the I2C write call returning — EEPROM chips need a few milliseconds after the transaction to internally commit the page. Since the `'Y'` provisioning command reboots immediately on success, a write that hasn't actually committed yet gets read back as blank/corrupt on the very next boot (observed in practice: first reboot after provisioning came up with the fallback default ID; the second reboot read the correct one). `NodeIdentity_write()` therefore: writes, `delay(20)`, then calls `NodeIdentity_read()` and only returns true if the read-back matches what was written. The `.ino`'s own `delay(100)` before `rp2040.reboot()` is additional margin on top of this, not a substitute for it.

**Startup flow** (replaces a hardcoded `#define NODE_ID`):

```c
uint64_t node_id = NodeIdentity_read();  // reads NVM at NODE_IDENTITY_ADDR
if (node_id == 0) {
    Serial.println("*** Node identity not provisioned in protected NVM ***");
    Serial.println("Using built-in default ID for this boot. Provision a permanent ID with 'N<12-hex-digit-id>' then 'Y' to confirm.");
    node_id = NODE_ID_DEFAULT;   // legacy hardcoded ID this project shipped with previously
}
OpenLcbUserConfig_node_id = OpenLcbConfig_create_node(node_id, &OpenLcbUserConfig_node_parameters);
```

**Deviation from the original design**: the design session this section is
based on called for halting in a `while(true)` loop until provisioned, to
force deliberate provisioning during multi-node batch flashing. The shipped
implementation instead **falls back to a legacy `NODE_ID_DEFAULT` constant
and warns, without halting**. Reason: every existing node in this family
already runs with a real, assigned hardcoded ID — the first boot after this
firmware update would find the identity block unprovisioned (blank EEPROM
region) on every one of them, and halting would silently turn a routine
firmware update into a fleet-wide outage requiring serial intervention on
each node. The warn-and-continue fallback preserves continuity for already-
deployed nodes while still gaining survive-a-wipe protection going forward.
When flashing a *new* batch of boards from one compiled image, give each a
distinct `NODE_ID_DEFAULT` before compiling, or provision each via `'N'`
immediately after first boot — don't rely on the shared fallback ID for more
than one node at a time.

**`'N'` provisioning command** (serial handler, always available — not just
on first boot, so a mis-provisioned node can be corrected without a factory
reset) — two-step with confirmation to prevent accidental node ID changes.
The ID's 12 hex digits may be typed together or split by dots, colons, dashes
or spaces, so the form JMRI shows (`05.01.01.01.94.22`) can be typed or pasted
as it is. The reply shows the ID as parsed, not the characters typed, so it
can be checked before `Y` (Rev 36):

```
N05.01.01.01.94.22   → node replies "Confirm with 'Y' to write node ID 05.01.01.01.94.22"
N050101019422        → the same
Y                    → node writes identity block, reboots
(anything else)      → cancelled
```

The handler reads the whole line, and drains what is past its buffer, so no
part of it is left to run as other commands. Any other character, or a count
other than 12 digits, gets a usage line and provisions nothing. Until Rev 36
it read 12 characters and `strtoull`'d them: `N05.01.01.01.94.1A` became
node ID `00.00.00.00.00.05`.

This `'N'` command joins the serial CLI letters in [§11](#11-serial-cli-conventions)
and must not collide with the existing table there.

**NVM survival by storage type**:

| Storage | Survives UF2 reflash? | Survives `picotool` full-chip write? |
|---|---|---|
| External I2C EEPROM/FRAM | Yes — physically separate chip | Yes |
| Internal flash EEPROM emulation | Yes — Arduino EEPROM region excluded from UF2 | No |

**Multi-node flashing workflow**:

1. Compile **once** — the same `.uf2` flashes onto every board in a batch.
2. For each board: BOOTSEL+USB → drag UF2 (or `picotool load`) → board boots
   and prints "NODE ID NOT PROVISIONED" → send `N<nodeid>` → confirm `Y` →
   board writes the identity block and reboots → verify it appears on LCC
   with the correct ID → increment the last byte(s) for the next board.
3. Future firmware updates: flash the new UF2 — the node ID survives, the
   board comes up normally without re-provisioning.

A `provision_nodes.py` script that auto-increments the node ID and sends the
provisioning command to each serial port in sequence is the natural tool to
build once more than a couple of nodes need flashing in one sitting.

**Files to create/modify per codebase**:

- **New**: `NodeIdentity.h` / `NodeIdentity.cpp` — read/write the identity
  block (and any other protected-region items) via the existing NVM driver
- **Modify**: `BoardSettings.h` — reduce `CONFIG_MEM_SIZE` to leave room for
  the protected region
- **Modify**: main `.ino` — replace `#define NODE_ID` with `NodeIdentity_read()`
- **Modify**: serial handler in `loop()` — add the `'N'` command with
  two-step confirm
- **Do not change**: `config_mem_helper.cpp`, the wipe commands, or the
  driver's bounds checks

**Status**: implemented in all four current node projects (Turntable,
Roundhouse, Clock_Lights, PixelLights) as of 2026-06-20. New OpenLcbClib-based
nodes should include this from the start rather than adding it later.

### 7.2 Factory Reset Button Gesture

A hardware equivalent of the console's `erase` (§11; `'r'`+`'i'` before Rev 32): **hold Blue + Gold
together for 2 seconds at boot** to wipe configuration memory and reinitialize
it to CDI defaults — useful when a node has no convenient serial connection
in the field (already installed under a layout, etc.).

**Implementation** (`_check_factory_reset_gesture()` in the `.ino`, called
once in `setup()` right after `OpenLcbConfig_create_node()` and before
`_check_for_nvm_initialization()`):

```c
void _check_factory_reset_gesture(void) {
#if defined(BLUE_BUTTON_PIN) && defined(GOLD_BUTTON_PIN)
  pinMode(BLUE_BUTTON_PIN, INPUT_PULLUP);
  pinMode(GOLD_BUTTON_PIN, INPUT_PULLUP);

  if (digitalRead(BLUE_BUTTON_PIN) != LOW || digitalRead(GOLD_BUTTON_PIN) != LOW) {
    return;  // not held — normal boot
  }

  Serial.println("Blue+Gold held at boot — hold 2s to wipe and reinitialize NVM (release to cancel)...");
  uint32_t startMs = millis();
  while (digitalRead(BLUE_BUTTON_PIN) == LOW && digitalRead(GOLD_BUTTON_PIN) == LOW) {
    if (millis() - startMs >= 2000) {
      Serial.println("Wiping configuration memory to factory defaults...");
      ConfigMemHelper_reset_config_mem();
      ConfigMemHelper_reset_and_write_default(OpenLcbUserConfig_node_id);
      Serial.println("NVM wiped and reinitialized. Continuing boot...");
      return;
    }
    delay(20);
  }
  Serial.println("Released early — factory reset cancelled.");
#endif
}
```

**Design notes**:

- **Active-low, `INPUT_PULLUP`**: buttons are assumed wired as a momentary
  switch to ground, matching how Blue/Gold are described everywhere else in
  this family (§5, §6). No existing project code read these pins before this
  feature, so there was no prior convention to break.
- **2-second hold, not a tap**: a brief press (e.g. accidentally bumping both
  pads while handling the board) must not wipe a configured node. The hold
  loop polls every 20ms and bails immediately on early release, with no
  partial/in-between state.
- **Does not touch the protected identity region**: `ConfigMemHelper_reset_config_mem()`
  and `ConfigMemHelper_reset_and_write_default()` only operate within
  `CONFIG_MEM_SIZE` bounds (§7.1's whole point) — node ID survives this
  gesture exactly like it survives `erase`/`'i'`.
- **Silently unavailable when the pins are shared away**: on board/breakout
  combos where `BLUE_BUTTON_PIN`/`GOLD_BUTTON_PIN` are reassigned to another
  function (e.g. Turntable's v3.0 combos share `BLUE_BUTTON_PIN` with
  `STEPPER_DIR_PIN`, and the parallel-display combo shares `GOLD_BUTTON_PIN`
  with `DISPLAY_DC_PIN` — see §6.1), the macros are still `#define`d (just
  pointing at a repurposed pin), so the `#if defined(...)` guard does not
  actually skip the gesture on these combos today. Holding the underlying pins
  low during boot on such a combo will still trigger the wipe, and doing so
  may also interfere with whatever the breakout is doing with that pin at
  power-up. **Don't rely on this gesture being safe to use on a combo where
  Blue/Gold are documented as "unavailable"** — it works mechanically but
  isn't a clean button press in that case.
- **Repurposing Blue/Gold for a node's own signals is fine, with one
  ordering rule**: `gp5`/`gp28` only need to *be* Blue/Gold for the brief
  window `_check_factory_reset_gesture()` runs — called once, at the very
  start of `setup()`, before anything else touches those pins. Once it
  returns (held-both/held-one branches to reset handling; otherwise normal
  init proceeds), both pins are free to repurpose for the node's own
  signals, same as any other GPIO. **The only rule is ordering**: any
  repurposed use of `gp5`/`gp28` must happen *after* the gesture check
  returns, not before — initializing them for another role first would make
  the reset gesture unreliable. This is a different (and generally
  preferable, when the pin budget is tight) choice than giving up the
  button entirely and documenting the pin as "unavailable" (§6.1's
  `MAIN_nFAULT`/`SVC_CS_PIN` on `LCC_RPiPico_CommandStation`'s v3.0 board
  do this) — both are valid, pick whichever fits the node; this bullet just
  makes explicit what was previously only implicit.
- **A third choice: move the buttons** (Rev 26). A board of its own can wire
  Blue/Gold to other pins. `LCC_RPiPico_CommandStation`'s integrated board
  (KiCad `RPiPico_CS_int_v1`) puts Blue on `gp14` (shared with its display's
  reset line, through solder jumper JP310) and Gold on `gp15` (through
  JP305), and keeps the gesture. Its copy differs from the code above in
  three ways, each worth copying where it applies:
  - **Compiled in by the node's own flag, not by `defined(BLUE_BUTTON_PIN)`.**
    `BoardPins_Node_v30.h` always defines the button macros, so the guard
    above never skips anything (see "Silently unavailable" above). The
    command station defines `CS_HAS_RESET_BUTTONS` only with
    `CS_BOARD_INT_V1`, where the buttons are real, and redefines
    `BLUE_BUTTON_PIN`/`GOLD_BUTTON_PIN` to 14/15 there. On its v3.0 board,
    whose `gp5`/`gp28` carry signals that can both read low at boot, the
    gesture is not compiled at all. Use this pattern wherever a node's
    button pins carry such a signal.
  - **Detection and reset are split.** The check runs first thing in
    `setup()`, before the display takes `gp14`. It only returns whether the
    gesture was held. The reset runs after the node's config memory is up
    (its `ConfigMemHelper_initialize()`), with the function its console's
    `factoryreset` uses, and boot continues on the defaults without a
    reboot. That suits a node whose storage needs the node object first.
  - **Its watchdog is not armed yet** when the 2 s hold runs (it waits for
    both cores' loops), so the hold cannot trip it. A node that arms a
    watchdog earlier must run the check before that, or feed it.

**Status**: implemented in all four current node projects as of 2026-06-21.
`LCC_RPiPico_CommandStation`: on its integrated board only (`CS_BOARD_INT_V1`,
2026-10-10, compiled, not yet on hardware); not on its v3.0 board. The
gesture's button circuit (a button and an LED on the same line, read with
the internal pull-up) has been confirmed working on `LCC_RPiPico_Turntable`'s
v3.0 board.

### 7.3 SNIP Identity Fields (`hardware_version` / `software_version`)

`openlcb_user_config.c`'s `node_parameters_t.snip` fields are the node's
self-reported identity over LCC (SNIP = Simple Node Information Protocol).
Two of the four fields were being hand-maintained and had already drifted
from reality in every one of the four projects (stale `hardware_version`
strings left over from a previous board revision, and `CDI.xml`'s
identification block disagreeing with the `.snip` values it should mirror —
two projects still had it at its original `MANU`/`MODEL` placeholder). Fixed
per the convention below as of Rev 14.

- **`hardware_version`** is derived, never hand-typed. Each project's
  `BoardSettings.h`, right next to its `#if defined(LCC_BOARD_*)` board
  dispatch, defines a matching `BOARD_HARDWARE_VERSION_STR`:
  ```c
  #if defined(LCC_BOARD_NODE_V25)
    #define BOARD_HARDWARE_VERSION_STR "2.5"
  #elif defined(LCC_BOARD_NODE_V26)
    #define BOARD_HARDWARE_VERSION_STR "2.6"
  ...
  #elif defined(LCC_BOARD_NODE_V30)
    #define BOARD_HARDWARE_VERSION_STR "3.0"
  #endif
  ```
  `openlcb_user_config.c` then just does
  `.snip.hardware_version = BOARD_HARDWARE_VERSION_STR,` — it is now
  physically impossible for this field to disagree with the board macro
  actually selected in `ProjectConfig.h`. (Known gap: this does not yet
  distinguish v3.0 breakout/display *combo* variants from each other, e.g.
  the SPI-display vs parallel-display Turntable builds — if that distinction
  ever needs to show up in `hardware_version`, extend the string in
  `NodeConfig.h` after this macro is defined, don't hand-edit the result.)
- **`software_version`** is composed as `"<LCC_NODE_STANDARD_REVISION>.<patch>"`
  using `LCC_NODE_STANDARD_REVISION_STR` from the new
  `LCC_RPiPico_Common/StandardVersion.h`:
  ```c
  .snip.software_version = LCC_NODE_STANDARD_REVISION_STR ".1",  // patch 1 against this revision
  ```
  `<patch>` is a plain per-project literal, bumped by that project whenever
  it re-releases without the standard itself having changed. Bump
  `LCC_NODE_STANDARD_REVISION`/`_STR` in `StandardVersion.h` by exactly one
  for every row added to §13's changelog (the two are meant to stay
  1:1 — see the note at the top of §13); a project picking up a new
  revision resets its own patch counter back to 1.
- **`CDI.xml` must mirror both**: since `_cdi_data[]` is a compiled byte
  array (§7's "Regenerating the CDI byte array" bullet above), the human-
  readable `<manufacturer>/<model>/<hardwareVersion>/<softwareVersion>` in
  `CDI.xml`'s `<identification>` block do not update themselves. Any time
  `.snip.name/model/hardware_version/software_version` changes (including
  just a routine `software_version` patch bump), update `CDI.xml` to match
  and rerun `cdi_to_c_array.py` — an easy step to forget since nothing
  fails to compile if you don't.
- Canonical `manufacturer`/`model` values as of this revision (previously
  inconsistent across projects — e.g. `"Gamble"` vs `"Bob Gamble"`,
  `"Roundhouse"` vs `"Roundhouse Controller"`): manufacturer is `"Gamble"`
  everywhere; model is each project's own descriptive name (`"Turntable
  Controller"`, `"Roundhouse Controller"`, `"Lighting Controller"`,
  `"Fastclock & Lights"`).

## 8. Dual-Core Contract

- **Core 0** (`setup()`/`loop()`): OpenLCB protocol, CAN comms, event
  consumer/producer handling, serial CLI, UI rendering/touch. This is the
  *only* core that talks to the LCC bus or touches CAN.
- **Core 1** (`setup1()`/`loop1()`): timing-critical, non-blocking actuation
  only — stepper stepping (Turntable), servo polling (Roundhouse). Core 1
  must never block on `delay()`, EEPROM I/O, or CAN traffic.
- **Handshake pattern** (Roundhouse): `setup1()` delays briefly then sets
  `setup1Complete = true`; Core 0 spins on `while(!setup1Complete)` before
  registering consumers/producers; Core 1 then waits on `node_initiated`
  before entering `loop1()`. New nodes with a Core 1 actuation loop should
  use this same two-flag handshake rather than inventing a new
  synchronization scheme.
- Cross-core communication is via plain flags/structs (e.g.
  `_pending_door_pcer[]`), not queues or locks — keep it that simple unless
  a node has a concrete reason to need more.
- All motor/LED/calibration logic must be non-blocking — `millis()`-based
  timers only, never `delay()`, on either core.

### 8.1 Hardware Watchdog

Every node runs the RP2350's hardware watchdog over both loops (Rev 33). A
hung `loop()` drops the node off LCC. A hung `loop1()` freezes its outputs
while the node still answers. Either way the chip resets, and the boot says
so.

- **Both loops:** each core counts the turns of its loop. `loop1()` feeds the
  watchdog, at most every 100 ms, and only while `loop()`'s count moves. So
  the chip resets `NODE_WATCHDOG_TIMEOUT_MS` (`BoardSettings.h`, 3000) after
  either loop was last seen running.
- **Arming:** it is armed once both loops have run a turn, never in
  `setup()`, and never disarmed.
- **Long jobs feed it as they go:**
  - **Feed:** `NodeWatchdog_feed()` counts as a turn of the calling core.
    Core 1 feeds only when it sees Core 0's count move, so a long job on
    Core 0 cannot hide a hung Core 1.
  - **The known long jobs:** every direct EEPROM access in
    `config_mem_helper.cpp` (each pauses 10 ms), and §10.1's pause before the
    upgrade's reboot. The wipes (§11) take over 5 s.
  - **Audit:** before a node takes the watchdog, check it for anything else
    that stays in one turn for over a second.
- **Which core stopped:** each core watches the other. When the other has
  not moved for a third of the timeout, it notes which core in watchdog
  scratch register 0, which survives the reset. The boot after a watchdog
  reset reports it.
- **Deliberate reboots:** `rp2040.reboot()` is not a watchdog reset; the SDK
  tells them apart by scratch register 4. Neither is a power-on, the reset
  button or an upload.
- **Console (§11):**
  - `w` shows the state, and the longest turn of each loop since the last
    `w`.
  - `W0` and `W1` stop `loop()` and `loop1()` on purpose, to test it.
- **References:**
  - `LCC_RPiPico_PixelLights`'s `node_watchdog.*` (`b29aeef`). On its bench
    of 2026-12-08 the longest turn over two hours was 0.9 ms.
  - The CommandStation's `callbacks_watchdog.*`, where this design came
    from; its console is on Core 1.
  - The Booster's one-core `booster_watchdog.*`.

What a node holds off after a watchdog reset is its own business. The
CommandStation keeps the main track off; the other nodes need nothing.

## 9. Naming Conventions

Consistent across all four current projects:

- Functions: `camelCase` (`moveToPosition`, `driveServos`); `PascalCase` is
  acceptable for a deliberately "public API" surface (`RoundhouseCallback`)
- Global variables: `camelCase` or `snake_case` — either is fine, don't mix
  within one variable's call sites
- Structs/typedefs: `PascalCase` (`TrackAddress`, `ServoAddress`, `npHead`)
- Constants/`#define`s: `UPPER_SNAKE_CASE`
- Board macros: `LCC_BOARD_<FAMILY>_V<NN>` (§4)
- Pin defines: `<FUNCTION>_PIN` or `<BUS>_<SIGNAL>` (`STEPPER_ENABLE_PIN`,
  `MCP2517_CS`, `IO1_PIN3`) — connector-relative names (`IOx_PINy`) only in
  `board_configs/`; functional names everywhere else

## 10. OpenLCB Integration Rules

- The OpenLCB stack (`src/openlcb/`, `src/drivers/canbus/`) is the vendored
  MustangPeak `OpenLcbClib` C library, and `LCC_RPiPico_CommandStation` also
  vendors OpenDccCLib under `src/dcc/` (same author, Jim Kueneman).
  **Don't change vendored library code to suit a node.** If stock behavior
  needs to differ — a policy, a convenience, a feature — do it at the call
  site in `callbacks.cpp` or the node's own code, not inside the library.
- **The one exception is a genuine error in a vendored library** — a wrong
  result, hang, crash, spec violation, or code that is never wired up.
  Fixing it in the vendored copy is allowed, but the fix must go back up
  through git as a suggested fix, so every such change must be:
  1. **minimal** — only what the bug needs, no cleanup riding along;
  2. **marked** in the code with a dated comment saying it is a local fix for
     an upstream bug;
  3. **listed** in the repo's `upstream_fixes/README.md` ledger (create it
     with the first fix; it also records which upstream commit the vendored
     copy was taken from); and
  4. **sent upstream as a suggested fix** — a patch (or branch) against
     upstream HEAD with a description, the hardware or spec evidence, and the
     library's own unit tests updated — drafted in `upstream_fixes/` and
     submitted as a pull request or issue only when the user says so.

  Once upstream has merged the fix, re-vendor and drop the marker and the
  ledger row. Until then a re-vendor silently reverts the local fix, which is
  why the ledger has to exist (`LCC_RPiPico_CommandStation/upstream_fixes/`
  is the worked example).
- All consumer/producer registration and LCC event dispatch happens in
  `callbacks.cpp`/`.h` — this is the single integration seam between the LCC
  network and node-specific logic. Node logic files (`Turntable.cpp`,
  `Roundhouse.cpp`, etc.) should not call into `src/openlcb/` directly;
  they're driven by `callbacks.cpp`, and they report state changes back to
  it (e.g. via pending-PCER flags) rather than sending events themselves.
- The 100ms timer is the standard heartbeat for periodic work (PCER flushes,
  deferred EEPROM writes) — reuse it rather than adding a second timer if the
  cadence fits.

### 10.1 Firmware Upgrade Through LCC

A node that offers the Firmware Upgrade protocol (`PSI_FIRMWARE_UPGRADE`, address space 0xEF)
stages the new image in LittleFS and hands it to PicoOTA (Turntable's mechanism, ported to
`LCC_RPiPico_CommandStation`'s `callbacks_firmware.cpp`). That needs a flash split with a
filesystem. Two guards make sure a node never offers an upgrade it cannot finish (Rev 27):

1. **The build stops without the filesystem.** The core passes the board's flash split to every
   compile as `-DFS_START=` / `-DFS_END=` (its `platform.txt`). With Tools > Flash Size
   "4MB (Sketch: 2MB, FS: 2MB)" they are exactly 2,097,152 apart; with "4MB (no FS)" they are
   equal. In the file that holds the upgrade callbacks:

   ```c
   #if !defined(FS_START) || !defined(FS_END)
   #error "No flash layout from the core (FS_START/FS_END): build for the Raspberry Pi Pico 2 or Pico 2 W with the Arduino-Pico core"
   #elif (FS_END - FS_START) < (2 * 1024 * 1024)
   #error "Tools > Flash Size must be \"4MB (Sketch: 2MB, FS: 2MB)\": firmware upgrade through LCC stores the new image in that 2 MB filesystem"
   #endif
   ```

   Why at build time: the Arduino IDE keeps each sketch's board settings itself, and it has lost
   the Flash Size setting more than once (CommandStation, 2026-09-22 and 2026-10-13; the first
   time, the upgrade failed at `LittleFS.begin()` on the bench with the main track held off).
   `sketch.yaml` cannot prevent that: Arduino IDE 2 does not read it, only arduino-cli does.

2. **The protocol is advertised only when LittleFS can take an image.** At boot, before the node
   is created, mount LittleFS (a blank filesystem is formatted by that first mount) and measure
   its free space. A `firmware.bin` left from an earlier upgrade counts as free, since the next
   upgrade removes it first. If LittleFS does not mount, or has less than this image's size plus
   a quarter (the size is `&__flash_binary_end - XIP_BASE`), create the node from a RAM copy of
   its `node_parameters_t` with the upgrade taken out, and say so on the console:

   ```c
   static node_parameters_t without_upgrade;
   without_upgrade = *full;
   without_upgrade.protocol_support &= ~(uint64_t)PSI_FIRMWARE_UPGRADE;
   without_upgrade.address_space_firmware.present = false;
   node = OpenLcbConfig_create_node(node_id, &without_upgrade);
   ```

   No vendored code changes (§10): the Protocol Support reply reads the node's parameters each
   time it answers. Reference: `CallbacksFirmware_node_parameters()` in
   `LCC_RPiPico_CommandStation/src/application_callbacks/callbacks_firmware.cpp`.

3. **`sketch.yaml`, if a repo keeps one, is for arduino-cli only.** Give it a `default_fqbn` with
   the full options (`flash=4194304_2097152`, `opt=Small`, ...) and say at its top that the IDE
   ignores it. A `profiles:` section turns a plain `arduino-cli compile` into a profile build,
   which sees only the libraries the profile lists, so leave profiles out unless they list every
   library the node uses.

4. **The image is checked before it replaces this one (Rev 33).** Nothing is flashed unless all
   of these hold. If one fails, nothing is flashed: the node says why on the console, does not
   reboot, and carries on.
   - **Its identity.** Every image carries one marker string, kept in the image by
     `__attribute__((used))`:
     `LCCFW1|<manufacturer>|<model>|board=<board>|chip=<pico2 or pico2w>|hw=<hw>|sw=<sw>|built=<date time>`.
     The manufacturer and model are the SNIP fields, taken from the same macros as the SNIP
     block and `CDI.xml` (§7.3). `board=` names the board selection, plus any build option that
     changes the wiring: Turntable's breakout, the CommandStation's `track=`. The image is
     scanned for the marker as its bytes arrive. Its manufacturer, model, board and chip, and any
     node-specific field, must match the running firmware's; the versions may differ either way.
     An image with no marker (another product, or a build from before the check) is refused.
   - **Each write in its place.** A write is placed by its address. The next byte is appended,
     and a resend of bytes already taken is answered OK and skipped. A hole or an overlap
     refuses the image. Appending writes in arrival order let a JMRI resend, or a short datagram,
     shift the rest of the image (the Booster, 2026-11-26).
   - **A `.bin`.** A `.uf2` or an `.elf` carries the marker too, and flashed, it leaves a board
     that runs only after a USB reload. Their first bytes give them away.
   - **A session that stops ends itself.** No write for 30 s ends it the same way.

   Around them:
   - The Freeze's "ready" (Initialization Complete) is tried once, then again from `loop()`.
     It is never a loop in the callback: since OpenLcbCLib `76957356` a send that cannot go
     waits in a queue only `loop()` drains.
   - The node may hold its outputs for the session (`NodeFirmware_hold()`). The Booster holds its
     track off; Turntable refuses new moves and its other actions, and finishes a move already
     running.
   - The pause before the reboot feeds the watchdog (§8.1).
   - Boot prints the marker and the running image's CRC-32 (zlib's, from `XIP_BASE` to
     `__flash_binary_end`), which equals the CRC of the `.bin` that was loaded. Console `f` shows
     both, with the upgrade's state.

   References: `LCC_RPiPico_PixelLights`'s `node_firmware.*` (`6a9d9dc`; its bench of 2026-12-08
   refused another node's image, one without a marker and a `.uf2`, and loaded good images with
   matching CRCs), the Booster's `booster_firmware.*`, and the CommandStation's
   `firmware_identity.*`.

**Adoption:** `LCC_RPiPico_CommandStation` has all three (2026-10-13: a "4MB (no FS)" build
stops at the `#error`, and a firmware upload over WiFi passed on the bench with the guards in).
Turntable, Roundhouse, Clock_Lights and PixelLights have them too: their `sketch.yaml` since 2026-11-05,
and the first two since Rev 33's backport, in PixelLights' `node_firmware.*` (2026-12-07/08). Each
node's own repo says whether it offers firmware upgrade.
The fourth (Rev 33): the CommandStation and the Booster have it, PixelLights since 2026-12-07
(benched 2026-12-08), and Turntable, Roundhouse and Clock_Lights since 2026-12-08 (benched 2026-12-09
and 2026-12-10: each loaded its own image and refused another product's and a `.uf2`, and Turntable
refused its other breakout's).

### 10.2 CAN Driver

Every node's `src/pico/rpi_pico_can_drivers.cpp` (MCP2517/2518 through ACAN2517) does three things
(Rev 33):

1. **It resets the controller before `can.begin()`.** It sends the SPI RESET instruction (`0x0000`)
   with chip select under its own control, then pauses 10 ms. `SPI.begin(false)` keeps the CS pin
   a plain GPIO until ACAN2517 takes it. A watchdog reset or a USB upload leaves the controller
   running, and `can.begin()` then times out waiting for Configuration mode (error `0x1`).
2. **It says why `can.begin()` failed:** its error code, on the console.
3. **A node alone on the bus drops frames instead of stopping.** A frame leaves only when another
   node acknowledges it. With no other node, the controller's FIFO fills and every send fails.
   OpenLcbCLib then waits without limit for the rest of a message whose first frame went out, so
   `loop()` stops for good, and with §8.1's watchdog the node resets every 3 s. So the driver
   drops frames, reported as sent, in two cases:
   - nothing has left for `CAN_TX_STALL_MS` (100 ms) and the controller reports error-passive or
     bus-off (`CiTREC`'s `TXBP`/`TXBO`);
   - nothing has left for `CAN_TX_GIVE_UP_MS` (1 s), whatever it reports.

   It goes back to sending once a frame is taken. A busy bus drains in a few ms with a low error
   count, so it only waits. One console line marks each change (`CAN: nothing has left ...`,
   `CAN: frames leaving again (n dropped ...)`), and `RPiPicoCanDriver_tx_dropping()` says which
   state it is in.

The TX FIFO size is not set here. The ACAN2517 default is 16; Turntable and Roundhouse set 10, and
no reason for the 10 is recorded. References: the Booster's driver (`4782235`, from the
CommandStation's) and `LCC_RPiPico_PixelLights`'s (`b3f76bf`; its bench of 2026-12-08: no cable,
then the cable, then a USB upload without a power cycle).

## 11. Serial CLI Conventions

Common debug command letters used across projects' `loop()` serial CLI —
keep these consistent and don't repurpose them for node-specific commands:

| Key | Action |
|---|---|
| `erase` | Wipe the configuration to `0xFF`, then reboot: the boot writes the CDI defaults. Confirm with `Y` |
| `clear` | Wipe the configuration to `0x00`, then reboot. Confirm with `Y` |
| `i` | Reset to CDI defaults |
| `p` | Toggle message logging |
| `m` | Toggle config memory logging |
| `x` | Load app defaults |
| `z` | Re-apply config values from NVM |
| `N` | Provision/re-provision node identity block: `N` and 12 hex digits, with or without dots (see [§7.1](#71-protected-nvm-region-above-config_mem_size)) — two-step with `Y` confirm |
| `f` | Firmware: this image's identity marker and CRC-32, and the upgrade's state ([§10.1](#101-firmware-upgrade-through-lcc)) |
| `w` | Watchdog: its state, and the longest turn of each loop since the last `w` ([§8.1](#81-hardware-watchdog)) |
| `W0` / `W1` | Stop `loop()` / `loop1()` on purpose, to test the watchdog: the board resets ([§8.1](#81-hardware-watchdog)) |

Node-specific commands (e.g. Roundhouse's `t`/`q` for fast-clock query) are
fine to add — just don't collide with the table above, and document new
ones in the project's own `CLAUDE.md`.

**The configuration's wipes are whole words, confirmed, and end with a reboot (Rev 32).** Until
2026-11-26 they were the single letters `r` (to `0xFF`) and `c` (to `0x00`), and an `r` typed for
`t` (the next key) wiped the Booster's settings on its layout. Now:
- `erase` and `clear` are typed whole. `e` and `c` start them; a letter alone, or a word that is not
  one of the two, does nothing but say so.
- Each asks for `Y` within 15 s. Any other key cancels, and a late `Y` does nothing. Starting one
  cancels a pending `N` provision, and `Y` serves the wipe first.
- Each ends with `rp2040.reboot()`. CDI reads and writes go through the RAM copy
  (`config_mem_helper.cpp`), which a wipe leaves as it was. Without the reboot the node, its display
  and JMRI went on showing the old settings, and a CDI write then landed alone in the wiped EEPROM.
- A node with a hardware watchdog feeds it through the wipe: 32 KB in 511 writes of 64 bytes, each
  after a 10 ms pause, takes over 5 s (the Booster's `BoosterWatchdog_feed()`; its 3 s watchdog had
  reset it part way).

The Booster's `_console_wipe_word()`/`_console_wipe_confirmed()` are the reference; Turntable,
Roundhouse, Clock_Lights and PixelLights carry the same code. `i` (defaults, written to RAM and EEPROM
together) and `N` keep their letters.

`mdebugging.h` provides the `dP()`/`dPH()`/`dPS()` family, gated on whether
`DEBUG` is `#define`d to a `Stream` (e.g. `Serial`); compiled to no-ops
otherwise. Copy this file verbatim into new projects rather than reimplementing
debug printing.

## 12. Per-Project CLAUDE.md Template

New node repos should start their `CLAUDE.md` from this skeleton, filling in
only what's specific to that node:

```markdown
# CLAUDE.md

This file provides guidance to Claude Code when working with code in this
repository. See [LCC_NODE_STANDARD.md](../LCC_RPiPico_Common/LCC_NODE_STANDARD.md)
for cross-project conventions (toolchain, board versioning, dual-core
contract, CDI/EEPROM handling, naming). This file documents only what is
specific to this node.

## Build Environment
- Board family/revision in use: <LCC_BOARD_..._V..>
- Project-specific libraries beyond the family standard (if any)

## Architecture
This is an OpenLCB (LCC) node that <one-line purpose>.

### Key Module Responsibilities
| File | Role |
|---|---|
| ... | ... |

### Key Data Flow
1. ...

### Important Implementation Notes
- <anything surprising/non-obvious specific to this node>
```

## 13. Change Log

Each row bumps `LCC_NODE_STANDARD_REVISION` in `StandardVersion.h` by one — see §7.3. The Rev column is that revision number, assigned retroactively for rows before it existed.

| Rev | Date | Change |
|---|---|---|
| 1 | 2026-06-20 | Initial version, derived from Turntable, Roundhouse, Clock_Lights, PixelLights as they exist today |
| 2 | 2026-06-20 | Added §7.1 protected NVM region: node identity block design (from PixelLights design session) plus reserved headroom and an offset registry for future persistent items |
| 3 | 2026-06-20 | Added v3.0 generic node + breakout-pinout tables (§6.1); marked `STEPPER` family legacy/frozen in §4; cleaned up table formatting and a duplicated pin entry — ragged v2.5–v3.0 I/O-2/I/O-3 table cells in §5 still need correct values filled in |
| 4 | 2026-06-20 | `board_configs/BoardPins_Node_v30.h` added to all four projects (CONFIG_MEM_SIZE shrunk to 32704 to fit §7.1's protected region). Protected NVM identity block (§7.1) implemented in all four projects, with one deviation from the original design — warn-and-fallback instead of halt-on-unprovisioned, documented in §7.1. Turntable's v3.0 SPI-display + TMC2209 breakout combo implemented in `NodeConfig.h`. |
| 5 | 2026-06-20 | Corrected the §6.1 Parallel Display — Capacitive Touch breakout table: D_D/C and VREF were transposed on I/O-3 Pin4/Pin5 in the original breakout design (confirmed by the breakout's designer). Table and Turntable's `NodeConfig.h`/`display_configs/DisplayConfig_SSD1963_parallel_v30.h` now match the corrected wiring; the parallel-display combo (`TURNTABLE_BREAKOUT_PARALLEL_TMC2209`) is implemented and no longer blocked. |
| 6 | 2026-06-20 | Fixed `board_configs/BoardPins_Node_v30.h` in all four projects: the header comment and `IO1_PIN5/PIN6`/`IO2_PIN5/PIN6` sentinel assignments had Pin5/Pin6 backwards (claimed Pin5=VCC, Pin6=GND). Confirmed against the hardware repo's "LCC Pico Board Overview" doc: Pin5=GND, Pin6=Vselect (jumper-selectable 3.3V/5V). `LCC-RPi-Pico-Board` README's pin table already matched the correct convention. |
| 7 | 2026-07-08 | Standardized `CONFIG_MEM_SIZE` definition (§7.1) across all four projects to `#define CONFIG_MEM_SIZE (I2C_DEVICESIZE-64)` — a formula off `I2C_DEVICESIZE` instead of a separately-maintained literal. Parentheses are required (see §7.1 for the exact precedence bug this avoids, found in Turntable on 2026-06-28). Roundhouse and PixelLights switched from `LCC_BOARD_NODE_V28` to `LCC_BOARD_NODE_V30` for final v3.0 hardware testing; Roundhouse's `board_configs/BoardPins_Node_v30.h` gained the functional pin assignments (servo I2C on gp16/17, NeoPixel outputs left `UNUSED_PIN` as future scaffolding) it was missing — this project has no `NodeConfig.h` layer, so functional pins live directly in the board header, unlike Turntable/PixelLights/Clock_Lights. |
| 8 | 2026-06-21 | First hardware test of v3.0 (Clock_Lights). Fixed a `case 't':` switch-scope compile error introduced by §7.1's `'N'`/`'Y'` cases in Roundhouse/PixelLights/Clock_Lights (Turntable unaffected — no `case 't':` there); added the missing `NodeConfig.h` functional pin layer for Clock_Lights on v3.0 (carried over from `BoardPins_Node_v295.h` — display/touch/NeoPixel pins are unchanged between v2.95 and v3.0); hardened `NodeIdentity_write()` with a post-write `delay(20)` + read-back verification after observing a real EEPROM write-settling issue (first reboot after provisioning came up with the fallback default ID, second reboot read correctly). |
| 9 | 2026-06-21 | Turntable v3.0 SPI+TMC2209 bring-up: fixed `TOUCH_INT` in `NodeConfig.h` to use `-1` (the touch library's own "not connected" sentinel) instead of `UNUSED_PIN`(127) — `my_bb_captouch.cpp`'s GT911 sleep/wake path checks `_iINT != -1` specifically and would otherwise drive a nonexistent GPIO 127. Found and fixed a real hang/memory-corruption bug in `Set_Application_Values_From_Config()` (`config_mem_helper.cpp`): `TrackCount`/`DoorCount` were read from NVM with no bounds check and used directly as loop bounds/array indices into the fixed-size `Tracks[MAX_TRACKS]`/`doors[MAX_DOORS]` arrays — stale/incompatible NVM data caused an out-of-bounds write that hung the node during `setup1()`. Both counts are now clamped to their array bounds before use. |
| 10 | 2026-06-21 | Added §7.2 Factory Reset Button Gesture: hold Blue+Gold for 2s at boot to wipe and reinitialize config memory (does not touch the §7.1 protected identity region). Implemented identically in all four projects via a new `_check_factory_reset_gesture()` called from `setup()`. Flagged a real caveat: the `#if defined(...)` guard does not actually skip the gesture on combos where Blue/Gold are reassigned to another function, since the macros stay defined either way — don't rely on it being safe to use on such combos. |
| 11 | 2026-06-21 | Diagnosed Turntable v3.0 SPI+TMC2209 "blank screen" bug: `TOUCH_RST`/`DISPLAY_RST` share a physical pin on the SPI Display — Capacitive Touch breakout (§6.1), and the touch library's chip-type auto-detection resets that shared pin — silently resetting the display controller back to power-on defaults *after* `tft.init()` already configured it, with nothing re-applying that config afterward. Fixed in `UserInterface.cpp`'s `setupDisplay()` by re-running `tft.init()`/`setRotation()` right after `tp.init()` whenever the pins are shared. Documented as a gotcha under §6.1's SPI Display table for any future combo sharing these pins. |
| 12 | 2026-06-21 | Diagnosed a second Turntable v3.0 display bug, visible only after the above fix: stray CDI-XML-looking text appeared during the homing animation (not at the initial page draw, as first assumed). Four theories tried and disproven in sequence (scroll margins; unverified `fillScreen()`; unclamped `TrackCount` in `drawTracks()`; network/CAN crosstalk — invalidated immediately since the test node had no CAN connection at all) before the timing detail (appears after home page drawn, before homing completes) pointed at `drawBridge()`, called repeatedly from Core 0's `updateBridgeAnimation()` during homing. Real root cause: `drawBridge()` indexes `TrackName[ConfigMemHelper_config_data.CurrentTrack]` with no bounds check; `CurrentTrack` is a top-level `config_mem_t` field (not under `.attributes`), so none of the `_load_defaults_*` functions ever set it, leaving it at the post-`'r'`-wipe value of 255 after an `'i'` reset — 6375 bytes past the 20-entry flash-resident `TrackName[]` array, landing close enough to the embedded `_cdi_data[]` (also const/flash) to render genuine CDI text. Fixed: explicit default in `_load_defaults_attributes()`, clamp in `ConfigMemHelper_read()`, belt-and-suspenders clamp at the `drawBridge()` call site. Documented the full four-theory misdiagnosis under §6.1, with the general lesson that top-level (non-CDI) fields used as array indices are easy to miss precisely because no CDI/JMRI validation ever touches them. |
| 13 | 2026-07-11 | Added `cdi_to_c_array.py` to this directory and documented it under §7 — a standalone port of `cdi_fdi_wizard.html`'s "Array" tab codegen (`_xmlToByteRows`/`renderByteArray` from the tool's own `cdi_editor/cdi_view.html` and `js/c_target.js`), verified byte-for-byte identical against the browser tool's output on both Turntable's and Roundhouse's paired-door-events CDI.xml. Lets `_cdi_data[]` in `openlcb_user_config.c` be regenerated/checked against `CDI.xml` without the browser tool. |
| 14 | 2026-07-11 | Added §7.3 SNIP identity fields convention: `hardware_version` now derives from a `BOARD_HARDWARE_VERSION_STR` macro tied to the selected `LCC_BOARD_*` macro (defined per project in `BoardSettings.h`, next to the board dispatch) instead of being hand-maintained — eliminates a real, already-observed drift bug (all four projects' `.snip.hardware_version` and/or `CDI.xml`'s `<hardwareVersion>` had gone stale relative to the actual `LCC_BOARD_NODE_V30` in use, and two projects still had literal `MANU`/`MODEL` placeholders in `CDI.xml`). `software_version` now composed as `"<LCC_NODE_STANDARD_REVISION>.<patch>"` via the new `LCC_RPiPico_Common/StandardVersion.h`; this changelog's Rev column is that revision number. `CDI.xml`'s `<manufacturer>/<model>/<hardwareVersion>/<softwareVersion>` must mirror `.snip.name/model/hardware_version/software_version` exactly — since the CDI is a compiled byte array, changing any of these requires updating `CDI.xml` and rerunning `cdi_to_c_array.py`. Fixed the pre-existing drift in all four projects as part of adopting this. |
| 15 | 2026-08-14 | Added `LCC_RPiPico_CommandStation` and `LCC_RPiPico_Booster` to the "Current node projects" list — both are real repos now (design-stage/early-hardware-bringup, not yet at LCC/CAN integration), added as its own edit per each project's own `work_plan.md` cross-repo-housekeeping item rather than bundled into an unrelated commit. Neither has reached the implementation phases §7–§7.3 govern yet — flagged inline in the project list rather than assumed compliant. |
| 16 | 2026-08-14 | Added a §7.2 clarification, found during `LCC_RPiPico_Booster`'s Phase 0 pin-mapping session: `gp5`/`gp28` (Blue/Gold) only need to be the reset-gesture buttons for the brief window `_check_factory_reset_gesture()` runs at the very start of `setup()` — after it returns, both pins are free to repurpose for a node's own signals, provided that repurposed use happens *after* the check, not before. Previously only implicit (existing projects that share these pins away, like `LCC_RPiPico_CommandStation`'s `MAIN_nFAULT`/`RAILCOM_RX_PIN`, instead just give the button up entirely and mark it "unavailable") — now stated as an explicit, equally-valid alternative. |
| 17 | 2026-08-14 | Added §7.1 registry entry `+12`: a 1-byte `EEPROM_VERSION` marker in the protected NVM region. Found during `LCC_RPiPico_Booster`'s Phase 2: `EEPROM_VERSION` was defined in every project's `BoardSettings.h` with a comment describing its intended purpose, but no project's `_check_for_nvm_initialization()` actually checked it — only "is config-memory byte 0 blank" was checked, which a chip already initialized under an older, smaller `config_mem_t` still passes after a firmware update adds new struct fields, leaving the new fields as uninitialized leftover bytes. Fixed in Booster (marker + updated `_check_for_nvm_initialization()`); not yet backported to the other four projects. |
| 18 | 2026-08-14 | Added `OneWire`/`DallasTemperature` to §2's Fixed Toolchain table — `LCC_RPiPico_Booster`'s Phase 4 is the first use of a 1-Wire sensor (DS18B20) anywhere in this fleet. Also worth recording here since it came up during that same design session: OpenLcbCLib's vendored event-transport layer currently implements the *receive* side of "PC Event Report with payload" but has no application-level send function for it — producing an event that carries an actual numeric value isn't available yet. Booster's telemetry design works around this today (CDI-readable live values instead of pushed numeric events), but this isn't a permanent architectural limit — flagging it here in case it's useful context if OpenLcbCLib ever grows a send-with-payload function, which would let telemetry (and similar future needs) push real values instead of just threshold-crossing events. |
| 19 | 2026-08-16 | **Correction to Rev 18**: OpenLcbCLib's author (Jim Kueneman) clarified that sending "PC Event Report with payload" (`MTI_PC_EVENT_REPORT_WITH_PAYLOAD`) is not actually blocked — the framework's underlying primitives (`OpenLcbUtilities_copy_word_to_openlcb_payload()`, `OpenLcbMainStatemachine_send_with_sibling_dispatch()`) already fully support building and sending such a message; there's just no ready-made `OpenLcbApplication`-level convenience wrapper for it (only `OpenLcbApplication_send_event_pc_report()`/`_send_event_with_mti()` exist, and both only ever write the 8-byte event ID). `LCC_RPiPico_Booster`'s Phase 4 now implements this itself — a small `_send_event_pc_report_with_word_payload()` helper in that project's own `callbacks.cpp` (not in vendored `src/openlcb/`, per this document's vendoring convention) — so its Telemetry Warning/Normal events now carry the actual reading as payload, not just a bare notification. Worth a fleet-wide look if a future node needs to push a numeric value as an event payload: this pattern is reusable, not Booster-specific. |
| 20 | 2026-09-19 | Loosened §10's vendored-library rule (it was a flat "do not modify files under `src/`"): fixing a genuine *error* in a vendored Jim Kueneman library (OpenLcbCLib in the node repos, OpenDccCLib in `LCC_RPiPico_CommandStation`) in place is now allowed, provided the fix is minimal, marked in the code, listed in the repo's `upstream_fixes/README.md` ledger, and passed back up to the library's upstream repo through git as a suggested fix (drafted locally, submitted only when the user says so). Changing library behavior for any other reason is still off-limits — do it at the call site. Prompted by `LCC_RPiPico_CommandStation`, whose vendored `src/dcc/` had quietly accumulated ten locally patched files (silent service-mode hangs and a crash, non-standard RailCom 4/8 tables, ...) under the old flat rule with no record of what belonged upstream; that repo now has the ledger and seven drafted patches. Bumps `LCC_NODE_STANDARD_REVISION` to 20, so each node's next `software_version` reads `"20.<patch>"` and, per §7.3, its `CDI.xml` `<softwareVersion>` needs the usual mirror and a `cdi_to_c_array.py` rerun. Not yet carried into the per-project docs that still repeat the old flat sentence: the READMEs of Turntable, Roundhouse, Clock_Lights and PixelLights, and Roundhouse's `CLAUDE.md`. |
| 21 | 2026-09-24 | Replaced the Rev 15 note under "Current node projects", which said `LCC_RPiPico_CommandStation` and `LCC_RPiPico_Booster` hadn't reached the §7–§7.3 phases. Both have CDI/EEPROM config memory now. CommandStation was checked: §7.1 and §7.3 are followed as written; it has no generated `Documentation/` artifacts (a hand-written layout header checked by its own `tools/check_cdi.py` instead), and no §7.2 gesture (`gp5`/`gp28` are `MAIN_nFAULT`/`SVC_CS_PIN` from boot; its CDI "Reset Control" value does the same job). Booster is not audited here. Also fixed §7.2's example of a node that gave up the buttons: CommandStation's `gp28` is `SVC_CS_PIN`, not `RAILCOM_RX_PIN` (that moved to `gp27`). Documentation only, no rule changed; nodes pick up `"21.<patch>"` at their next release, per §7.3. |
| 22 | 2026-09-30 | Added §4.1, LCC bus power, grounds and CAN isolation, for Node board v3.1 and later. It adds two ground domains, and one user-set MODE switch with three positions: BUS, INJECT and ISOLATED. The MOSFETs switch the power, not the switch. It also requires: an isolated CAN transceiver (ISO1044) referenced to CAN_GND; RJ45 pins 3 and 6 tied (S-9.7.1.1); 500 mA PTCs; no on-board termination; nothing on the logic side wired to a bus-side net. DCC nodes (the command station and the Booster) always run ISOLATED. Prompted by Balazs Racz's review of the CommandStation README on the OpenLCB list. Hardware rules only: no firmware change. Nodes pick up `"22.<patch>"` at their next release, per §7.3. |
| 23 | 2026-09-30 | Rewrote §4.1 after Balazs Racz (TCS) replied on the OpenLCB list. Rev 22 made every node isolated-capable (ISO1044 plus a BUS / INJECT / ISOLATED switch driving MOSFETs) and said DCC nodes always run ISOLATED; both are withdrawn. Now: every node ties RJ45 pins 3, 6 and 7 to GND; accessory nodes and the command station are not isolated, and the command station is the ground reference; isolation belongs only in boosters (CAN and the pins 4/5 DCC input) and in USB-LCC adapters. v3.1 bus power is one SP3T 500 mA switch (BUS / INJECT / LOCAL) carrying the power itself; a NUP2105L ESD diode and 500 mA PTCs stay. Hardware rules only, no firmware change. |
| 24 | 2026-09-30 | §4.1: v3.1's bus-power select J3 is four header pins in a T plus one shunt, not a slide switch. With one 500 mA PTC per jack, which TN-9.7.1.1 allows ("separately power them up to 0.5A each"), INJECT can pass up to 1 A through J3, and miniature slide switches are rated 500 mA at most. Also corrects the current rule to 500 mA per jack. |
| 25 | 2026-10-03 | §4.1: bus power on DCC devices. The command station never takes power from the bus and provides injection: through its own regulator (9-15 V out, since its track supply is often higher), 500 mA per jack, labelled, and able to be turned off. That is the one allowed case of bus power derived from a track supply, because the station's ground is already the bus reference. The booster never takes bus power and never injects; its isolated CAN side is powered by an isolated converter. Hardware rules only, no firmware change. |
| 26 | 2026-10-10 | §7.2 and the "Current node projects" note: `LCC_RPiPico_CommandStation` now has the reset gesture on its integrated board (KiCad `RPiPico_CS_int_v1`, not built). That board moves Blue/Gold to `gp14` (shared with the display reset) and `gp15`, and a build with `CS_BOARD_INT_V1` runs the gesture (commit e43757f; compiled, not on hardware). Its v3.0 board still has none (`gp5`/`gp28` are `MAIN_nFAULT`/`SVC_CS_PIN`). §7.2 gains "a third choice: move the buttons", which records how that copy differs from the reference code: it is compiled in by the node's own flag (`CS_HAS_RESET_BUTTONS`), because `BoardPins_Node_v30.h` always defines the button macros; detection runs first in `setup()` and the reset after config memory is up, with no reboot; and the hold runs before its watchdog is armed. §7.2's status also notes that the button circuit has been confirmed working on Turntable's v3.0 board. Documentation only, no rule changed; nodes pick up `"26.<patch>"` at their next release, per §7.3. |
| 27 | 2026-10-13 | New §10.1, firmware upgrade through LCC: (1) the build stops unless Tools > Flash Size gives the 2 MB filesystem, checked on the core's own `FS_START`/`FS_END` defines; (2) the Firmware Upgrade protocol and space 0xEF are advertised only when LittleFS mounts with room for an image (this one's size plus a quarter), otherwise the node is created from a RAM copy of its parameters without them; (3) `sketch.yaml` is for arduino-cli only (Arduino IDE 2 does not read it), so it holds a `default_fqbn` and no profile unless the profile lists every library. §2's build-config line corrected to match. From `LCC_RPiPico_CommandStation`, where the IDE lost the Flash Size setting twice; implemented there (a firmware upload over WiFi passed on the bench with the guards in), which stays at Rev 20 for its SNIP software version. |
| 28 | 2026-10-25 | §4.1: USB on any node is for the bench. The "Who is isolated" table covered only USB used as an LCC adapter; flashing and the serial console tie a PC's ground to the node's just the same, and on a booster the USB port is on the track side of its isolation, so it bypasses it. On a layout, reach a node over LCC or WiFi, or through an isolated USB-LCC adapter, and documents say so the same way. From the user's correction to the command station's documents (its README, `bf51ed7`; the Booster's README, `3e343b6`). Documentation only, no rule for code; nodes pick up `"28.<patch>"` at their next release, per §7.3. |
| 29 | 2026-10-30 | §7.1's registry: `+13` (4 bytes) claimed by `LCC_RPiPico_CommandStation` for its main track current calibration, the reserved row now `+17` (47 bytes). The calibration is a property of the board's current sense (a shunt amplifier's gain is 18-22 V/V), measured on the bench and set with the console's `mcal`, so that the trip current and the display are real amps; like the node ID it has to survive a factory reset and a layout change, which is the case §7.1 reserved the region for. Other nodes leave `+13`..`+16` alone. Nodes pick up `"29.<patch>"` at their next release, per §7.3. |
| 30 | 2026-11-25 | §7.1's registry: `+13` now also holds `LCC_RPiPico_Booster`'s track current calibration (the same power stage, format and meaning; its console's `M`), and `+17` (4 bytes) is claimed by the Booster for its supply-voltage calibration (`V`), in `+13`'s format. The reserved row is now `+21` (43 bytes). Found on the Booster's int_v1 bench (its `int_v1_bringup.md` C3 step 1a, 2026-11-18): the RP2350's ADC reference is the Pico 2's own filtered 3V3 (3.239 V on that board), not the 3.300 V the code assumes, and it varies from one Pico to the next. The CommandStation's VM reading has the same cause and could take `+17` the same way. Nodes pick up `"30.<patch>"` at their next release, per §7.3. |
| 31 | 2026-11-25 | §7.1: the `EEPROM_VERSION` marker check is backported to Turntable, Roundhouse, Clock_Lights and PixelLights (compiled, not run on their hardware), with one rule for chips that already hold a configuration: no marker at all (0xFF) means firmware from before the marker, so the configuration is kept, taken as the firmware's version, and marked. The update that brings the marker therefore does not wipe a deployed node; if it also changes the layout, `'i'` once. The Booster takes the same rule; the CommandStation keeps its own (any other marker rewrites the defaults). The "Current node projects" note: the Booster checked against §7–§7.3 (followed, with the CommandStation's `Documentation/` deviation; its firmware upgrade over LCC, ported from the CommandStation's the same day, follows §10.1). `StandardVersion.h` is now 31: Rev 30 had not bumped it. Nodes pick up `"31.<patch>"` at their next release, per §7.3. |
| 32 | 2026-11-26 | §11: the console's configuration wipes are whole words, `erase` (was `r`, to `0xFF`) and `clear` (was `c`, to `0x00`), each confirmed with `Y` within 15 s (any other key cancels) and each followed by a reboot. From the user, after an `r` typed for `t` wiped the Booster's settings in its C6 set-up on the layout (its `int_v1_bringup.md`). Two faults came to light with it, and both are fixed. CDI reads and writes go through the RAM copy, which the wipe left stale, so a JMRI write afterwards landed alone in a wiped EEPROM; the reboot fixes that. The 32 KB wipe also overran the Booster's 3 s hardware watchdog; a node with one now feeds it through the wipe. Done in the Booster (its image H), Turntable, Roundhouse, Clock_Lights and PixelLights (compiled; none of the four has a hardware watchdog). §7.1 and §7.2's mentions of `r`/`c` now name the words. `StandardVersion.h` is 32. Nodes pick up `"32.<patch>"` at their next release, per §7.3. |
| 33 | 2026-12-08 | The CommandStation's and the Booster's general node work becomes the standard, piloted on `LCC_RPiPico_PixelLights` (`node_backport_plan.md` here). §7: `CDI.xml` is the one source of the layout. `cdi_to_c_array.py --layout` writes `cdi_layout.h`, and `config_mem_t` is `static_assert`ed against it. This replaces the three `Documentation/` artifacts (the user, 2026-12-08), which only Turntable had. §7.1: a version that only appends settings keeps the configuration (`EEPROM_VERSION_APPENDED_FROM`, `EEPROM_APPENDED_ADDR`), and only the appended bytes get defaults. New §8.1: the hardware watchdog over both loops, 3 s, fed by long jobs. §10.1 (4): an image is flashed only when its identity marker names this product, board and chip; writes are placed by address; only a `.bin`; 30 s ends a stopped session; "ready" is retried from `loop()`. New §10.2: the CAN driver resets the controller before `can.begin()` and drops frames when no node acknowledges them. §11: `f`, `w`, `W0`/`W1`. On PixelLights, Phases 1-4 passed the bench on 2026-12-08, and the layout check stops a build with a moved field. Turntable, Roundhouse and Clock_Lights take them next. `StandardVersion.h` is 33. Nodes pick up `"33.<patch>"` at their next release, per §7.3. |
| 34 | 2026-12-08 | The "Current node projects" note: Turntable, Roundhouse and Clock_Lights took Rev 33 from PixelLights (`node_backport_plan.md` here), and all four were checked against §7–§7.3 and §10.1. Each follows them as written: `_cdi_data[]` and `cdi_layout.h` are what `cdi_to_c_array.py` makes of `CDI.xml`, `config_mem_t` is `static_assert`ed against it, §7.1's registry and appended settings, §7.2's gesture where §7.2 puts it, §7.3's SNIP fields at `33.1` with `CDI.xml` mirroring them, and §10.1's four guards (Turntable's marker names its breakout). §10.1's adoption says the same. PixelLights is benched; the other three are built, not yet benched. `LCC_RPiPico_NodeTest` took §10.2's driver. `StandardVersion.h` is 34. Nodes pick up `"34.<patch>"` at their next release, per §7.3. |
| 35 | 2026-12-10 | The "Current node projects" note and §10.1's adoption: Turntable, Roundhouse and Clock_Lights passed the backport's bench (`node_backport_bench.md` here) on 2026-12-09 and 2026-12-10, as PixelLights did on 2026-12-08: the firmware upgrade over LCC with its refusals (another product's image, a `.uf2`, Turntable's other breakout, an abandoned upload), the watchdog (`W0`/`W1`, an hour on the bus and one with no cable, the wipes) and the CAN driver. On Turntable a watchdog reset during a move leaves the bridge free until the boot homes it (the backport's Decision 3). `LCC_RPiPico_NodeTest` passed its bench of §10.2's driver. Documentation only, no rule changed. `StandardVersion.h` is 35. Nodes pick up `"35.<patch>"` at their next release, per §7.3. |
| 36 | 2026-12-14 | §7.1's `'N'` command (and §11's row): the ID's 12 hex digits may be split by dots, colons, dashes or spaces, as JMRI shows them (`N05.01.01.01.94.1A`), or typed together as before, and the reply shows the ID as parsed (`05.01.01.01.94.1A`), not the characters typed. The handler reads the whole line, so none of it is left to run as other commands; any other character, or a count other than 12 digits, gets the usage line. Found on the Logic node's bench (2026-12-14): `N05.01.01.01.94.1A` read 12 characters, `05.01.01.01.`, which `strtoull` took as 0x05, so `Y` wrote node ID 00.00.00.00.00.05 and reset the configuration, and the `94.1A` left over ran as single-letter commands. Fixed in `LCC_RPiPico_Logic` (its PC tests type the dotted and colon forms, a long line and a bad character) and the same code in Booster, Clock_Lights, NodeTest, PixelLights, Roundhouse and Turntable (compiled, not benched). The CommandStation's console reads whole lines and never took the dotted form (it answered `unrecognized command`); it takes it now too (compiled, not benched). `StandardVersion.h` is 36. Nodes pick up `"36.<patch>"` at their next release, per §7.3. |
