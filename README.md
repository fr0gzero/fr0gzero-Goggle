# fr0gOS: custom HDZero Goggle 2 firmware

**FR0GZERO FPV** · *Fly it, break it, fix it, send it again.*

fr0gOS is a fork of the [HDZero goggle firmware](https://github.com/hd-zero/hdzero-goggle) for the **HDZero Goggle 2**. It draws a live, animated flight HUD in the black side bars beside the 4:3 picture, so nothing sits over the video. Each quad in the fleet gets its own look, picked from the craft name Betaflight sends.

**Current version: 6.6**. The latest build is always on the [`fr0g-builds`](../../tree/fr0g-builds) branch. See the [changelog](docs/fr0gos/CHANGELOG.md) for what changed.

![4-2 Telemetry and 5-1 Max](docs/fr0gos/mockups/both_bars_FR0GZERO.jpg)

## Install (SD card, nothing is flashed)

1. Get **`HDZGOGGLE`** and **`develop.sh`** from the [`fr0g-builds`](../../tree/fr0g-builds) branch.
2. Copy both to the **root** of the goggle SD card.
3. Power on. The boot console should read **POST 6.2**.

To go back to stock, delete those two files. The goggle then boots its flashed firmware as normal.

## The HUD, quad by quad

| Quad | Look | What's in the bars |
|---|---|---|
| **4-2** Mobula 6 HDZero | **Apex** (6.5; the Telemetry livery is out of rotation) | FRØGZERO brand and handles, compact THROTTLE, G with trace and peak, THR/YAW and ROLL/PITCH sticks with trails, motor kRPM, specs and goggle status, timer, climbing CELL readout with trend, DRAW and mAh, LQ / VID / FC rows, combat log, flight mode |
| **5-1** Mobula 8 HDZero | **Cabinet** (6.6, Tom's FrogZero Arcade kit) | The red-goggle pilot over animated scenery (sunset flying, night parked, storm on warnings), status banners and effects (READY, GO!, ARMED, NEW BEST, LOW BATT, LINK LOST, HOT, CRASH then GAME OVER, RECOVERY, DISARMED), THROTTLE segments with peak, G with peak, both sticks (pixel pucks, comet trails, gate flashes), MOTOR RPM rows, REC/TIME with rolling digits, CELL with the four little cells, mAh, radio and goggle packs, LINK LQ meter, FC temp, mode |
| **4-1** Mobula 6 analog | **Spray** (6.6, Tom's spray kit) | Everything sprayed on along its own strokes with a nozzle mist: name and model, THROTTLE and G with sprayed bars, both sticks (paint dots, mist trails, gate splatters), motor kRPM, log, timer, mode, CELL with the four little cells, radio and goggle pips, LQ, dBm, FC temp, specs; only changed characters are re-sprayed, big readouts drip; pops are sprayed over the picture |
| **6-1, 6-2, 7** and any other quad | **Apex** (F1-style telemetry) | Throttle and G gauges, motor bars, histories, sticks, link, temps |

### On every quad

- **Power cluster (6.4):** the quad's cell is the big readout, with draw and mAh on its label row. The radio's and the goggle's own packs sit under it as five pips each, and a low one turns red and beats. The radio battery needs `misc/fr0g/edgetx/SCRIPTS/FUNCTIONS/fr0gbt.lua` on the Pocket (run from a Global Function) and the fr0g ELRS build.
- **Goggles follow the radio (6.3):** picking a model on the Pocket switches the goggle to that quad's video system. Set each model's receiver number to the Mark name without the dash (41, 42, 51, 61, 62, 7) and keep Model Match off.

- **Glyph-decode pops** for AIR MODE, ACRO MODE ON (when angle or horizon switches off), ANGLE / HORIZON, tricks and records.
- **Hazard frames (6.5):** a sharp striped frame round both bars: green/black while disarmed, amber/black crawling in crash (turtle) mode. Nothing washes over the bars or the picture.
- **Low-cell heartbeat:** under about 3.7 V the cell readout beats red, lub-dub, and gets quicker and harder as the cell drops. Nothing pops up over the video.
- **Combat log:** air mode, flips, rolls, spins, PBs and crashes, with the flight time of each.
- **Trick detector** with named tricks and spin rates, plus per-quad records.
- **Boot console (POST)** and a **session report** after disarm, with a three-lane flight graph and total airtime.
- **STILL I RISE** after a real recovery from a crash.
- **Goggle status:** VLQ, DVR (REC / NO SD), goggle battery, clock, VTX temperature and channel.
- **Analog quads** get the HUD from ELRS telemetry through the backpack.

### Screenshots (desktop sim)

| 4-2 Telemetry | 5-1 Max |
|---|---|
| ![](docs/fr0gos/img/4-2_telemetry_flying_punch.png) | ![](docs/fr0gos/img/5-1_max_flying_punch.png) |
| ![](docs/fr0gos/img/4-2_telemetry_crash_mode.png) | ![](docs/fr0gos/img/5-1_max_crash_mode.png) |
| ![](docs/fr0gos/img/4-2_telemetry_battery_low.png) | ![](docs/fr0gos/img/5-1_max_battery_low.png) |
| ![](docs/fr0gos/img/4-2_telemetry_disarmed.png) | ![](docs/fr0gos/img/5-1_max_disarmed.png) |

Apex (4-1): ![](docs/fr0gos/img/4-1_apex_flying_punch.png)

Session report: ![](docs/fr0gos/img/4-2_telemetry_session_report.png)

The approved mock-ups and the earlier A/B/C option sheets are in [`docs/fr0gos/mockups`](docs/fr0gos/mockups).

## Building

- **CI:** every push to `fr0gos2` builds the Goggle 2 app (`.github/workflows/build_and_release_goggle2.yml`). The result, `HDZGOGGLE` plus `develop.sh`, is published to the [`fr0g-builds`](../../tree/fr0g-builds) branch as "goggle2 build of fr0gos2 @ <sha>".
- **Size limit:** the app image has to fit mkapp's 8 MB jffs2 partition. That's why the older themes are parked (`FR0G_PARKED 0` in `src/core/fr0g_hud.c`) and not built.
- **Local:** use the upstream build steps below and build `goggle2`.

## Where things live

| Path | What |
|---|---|
| `src/core/fr0g_apex.c` | The HUD: Apex, the per-quad switch, histories, boot and session report, overlays |
| `src/core/fr0g_livery.inc` | 4-2 Telemetry livery (rasteriser, sprites, layout, tick) |
| `src/core/fr0g_cab.c/.h`, `cab_assets.inc`, `zero_sprites.inc` | 5-1 Cabinet (Arcade kit): panels, pixel fonts, scenery, banners, meters, icons, the pilot's frames and clips |
| `src/core/fr0g_spray.c/.h`, `spray_assets.inc` | 4-1 Spray: stroke-revealed glyphs, mist, drips, splatters, wall |
| `misc/fr0g/cab/make_cab.py`, `misc/fr0g/spray/make_spray.py` | Kit converters (zip contents -> `.inc`) |
| `src/core/fr0g3.c` | Trick detector, records, mode pops, combat log |
| `src/core/fr0g_otxt.c` | Glyph-decode text, quad specs and models |
| `src/core/fr0g_dos.c` | Boot console (POST) |
| `src/fonts/fr0g_lv_*.c` | Livery fonts (squared racing italic), generated |
| `misc/fr0g/livfont.py`, `livfonts.sh` | Livery glyph generator (italic, vertical skew, tracking baked in) |
| `misc/fr0g/mockups/` | Python mock-up generators for the Telemetry and Max layouts |
| `misc/fr0g/develop.sh` | SD-card launcher |

## Credits

- Upstream firmware: [hd-zero/hdzero-goggle](https://github.com/hd-zero/hdzero-goggle), under its licence (see `LICENSE`).
- The FrogZero Arcade kit (pixel frog, panels, 5×7 font) and the livery design are by Tom / FR0GZERO FPV.
- Livery mock-up type: Exo 2 (Google Fonts, OFL). The in-goggle glyphs are drawn by `livfont.py`.

---

# Upstream: HDZero Goggle/BoxPro firmware

### Environment Setup

The firmware can either be built in a [devcontainer](https://containers.dev/) or natively on a linux machine.

Note: decompressing the repository in Windows system may damage some files and prevent correct builds.

### Devcontainer Setup

This repository supports the [vscode devcontainer](https://code.visualstudio.com/docs/devcontainers/containers) integration.
To get started, install docker, vscode and the devcontainer extension.
A [prompt](https://code.visualstudio.com/docs/devcontainers/create-dev-container#_add-configuration-files-to-a-repository) to reopen this repository in a container should appear.

### Native Setup

CMake is required for generating the build files.
A bash script is supplied to take care of the bootstrap process:

```
~/hdzero-goggle$ ./setup.sh
```

### Building Firmware

In either of the above scenarios the firmware can be built via make.
An appropiate vscode build task ships with this repository as well.

Compiling HDZero Goggles:
```
~/hdzero-goggle$ cd build_goggle
~/hdzero-goggle/build_goggle$ make clean all -j $(nproc)
```

The firmware is generated as hdzero-goggle/build_goggle/out/HDZERO_GOGGLE-x.x.x.bin
Where x.x.x is the OTA_VER.RX_VER.VA_VER

Compiling HDZero BoxPro:
```
~/hdzero-goggle$ cd build_boxpro
~/hdzero-goggle/build_boxpro$ make clean all -j $(nproc)
```

The firmware is generated as hdzero-goggle/build_boxpro/out/HDZERO_BOXPRO-x.x.x.bin
Where x.x.x is the OTA_VER.RX_VER.VA_VER

### Building the firmware using nix

The nix build system can be used to build the firmware on any linux system.  
Make sure that nix [is installed](https://nixos.org/download/), and the [flakes feature](https://wiki.nixos.org/wiki/Flakes) is enabled.  
No bootstrapping or installation of any tools is required.

Use this command to build the firmware

```shellSession
nix build .#goggle-app
```

After this succeeds, the firmware can be found under `./result` in the current directory.


### Loading the Firmware

Firmware can be either flashed via goggle menu or alternatively be executed via the SD Card with a custom development script.  An example of this development script is provided below.  The goggles automatically checks to see if the develop.sh script exists in the root of the SD Card and if found develop.sh is then executed.

The following files must be placed in the root of SD Card in this example. This script will then check to see if HDZGOGGLE binary has been found during bootup and if found then executed.

Otherwise, if the HDZGOOGLE binary is not detected, the goggles will continue to load the built-in executable which was previously flashed.

SD Card File Hierarchy:

```
/develop.sh
/HDZGOGGLE
```

Development script (develop.sh):

```
#!/bin/sh

# Load via SD Card if found
if [ -e /mnt/extsd/HDZGOGGLE ]; then
	/mnt/extsd/HDZGOGGLE &
else
	/mnt/app/app/HDZGOGGLE &
fi
```

### Building the Emulator

Goggle source code can be built natively on the host machine and used for debugging.

### Library required

Requires build-essential tools and SDL2 development libraries (libsdl2-dev for debian) to be already installed.

```
sudo apt-get install build-essential libsdl2-dev
```

### Build and Run

Emulator support for both Goggle and BoxPro is supported by setting the appropriate compilation switches.

```
~/hdzero-goggle$ mkdir build_emu
~/hdzero-goggle$ cd build_emu
~/hdzero-goggle/build_emu$ cmake .. -DEMULATOR_BUILD=ON -DCMAKE_BUILD_TYPE=Debug -DHDZ_GOGGLE=ON -DHDZ_BOXPRO=OFF -DHDZ_GOGGLE2=OFF
~/hdzero-goggle/build_emu$ make -j $(nproc)
~/hdzero-goggle/build_emu$ ./HDZGOGGLE
```

### Emulator Keys

`a` = right button press
`w` = wheel up
`s` = wheel down
`d` = wheel center press
Use `F11` to toggle full screen where applicable.

### Support and Developer Channels

Join the official Discord server here:

https://discord.gg/kGsnEDMb2V

Or the official Facebook group:

https://www.facebook.com/groups/hdzero
