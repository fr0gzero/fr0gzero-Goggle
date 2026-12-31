# fr0gOS: custom HDZero Goggle 2 firmware

**FR0GZERO FPV** · *Fly it, break it, fix it, send it again.*

fr0gOS is a fork of the [HDZero goggle firmware](https://github.com/hd-zero/hdzero-goggle) for the **HDZero Goggle 2**. It draws a live flight display in the black side bars beside the 4:3 picture, and it runs **fr0gOS Live AR**: monsters on your real walls, live in the goggles, while you fly.

It's free and open source. **Start at the [fr0gOS project page](https://github.com/fr0gzero/fr0gOS)** for the current release, the instructions and how to help. This repository holds the goggle source and the test builds.

![Live AR and the flight display](https://raw.githubusercontent.com/fr0gzero/fr0gOS/main/live-ar/release-8.2/media/rocket.webp)

## Which branch is which

| Branch | What it is |
|---|---|
| [`fr0g-ar`](../../tree/fr0g-ar) | The game and the flight display, for the Goggle 2, the BoxPro and the original HDZero Goggle. The main work happens here. |
| [`fr0g-12.1-race`](../../tree/fr0g-12.1-race) | A try-out of a different race display and start gate, on top of 11.6. Never run on goggles yet. |
| [`fr0g-ar-builds`](../../tree/fr0g-ar-builds) | Test builds of `fr0g-ar`, made automatically, with `boxpro` and `goggle` folders for the other two. They can go up before anyone has flown them. |
| [`boxpro`](../../tree/boxpro) | The first BoxPro version (9.1). It's part of `fr0g-ar` now. |
| [`fr0g-ar-boxpro-builds`](../../tree/fr0g-ar-boxpro-builds) | Test builds of `boxpro`. |
| [`fr0gos2`](../../tree/fr0gos2) | The flight display without the game, up to 7.0. |
| [`fr0g-elrs-tx`](../../tree/fr0g-elrs-tx), [`fr0g-backpack`](../../tree/fr0g-backpack) | Modified ExpressLRS for the radio and the goggles' backpack. |
| `main` | HDZero's own code, unchanged apart from a note in the readme. |

**The current release is [Live AR 9.8](https://github.com/fr0gzero/fr0gOS/releases/tag/live-ar-9.8).** The [changelog](docs/fr0gos/CHANGELOG.md) lists every version and says which ones have flown.

## Install

**Want just one part, on your own goggle firmware?** Race mode, the monsters, the crosshair, one fix: tell your AI agent to read [AGENT_INSTALL.md](AGENT_INSTALL.md). See [what comes apart](AGENT_INSTALL.md#1-ask-which-features-they-want). Those single-feature builds compile and have not been run on goggles yet.

**Race mode (13.x, this branch) has no download.** The steps below are for release 9.8, which has no race mode.

It runs from the SD card and doesn't flash the goggles. Follow the steps on the [release page](https://github.com/fr0gzero/fr0gOS/blob/main/live-ar/release-9.8/README.md#install). Back up your card first and do your first try with the props off.

To go back to stock, take `HDZGOGGLE`, `develop.sh` and the `AR` folder off the card and restart.

## The flight display

- **Two themes:** Apex, the clean racing look, and Retro, the arcade one with the FR0GZERO frog. Pick one with your sticks after start-up.
- **In the bars:** throttle, G, stick positions, motor speed, cell voltage, link quality, temperatures and flight mode.
- **Pop-ups** for real events only, like air mode, mode changes, flips and rolls.
- **Boot console** at start-up and a **session report** after you disarm.
- **Analog quads** get the display from ELRS telemetry through the goggles' backpack, which needs the modified ExpressLRS builds.

It's only a picture. Nothing here flies, steers or aims the quad.

## Building

Every push to `fr0g-ar` builds all three with GitHub Actions (`.github/workflows/build_and_release_goggle2.yml`) and publishes it to `fr0g-ar-builds`, with the exact commit in `SOURCE_COMMIT`. To build it yourself, use HDZero's steps further down and build `goggle2`.

## Where things live

| Path | What |
|---|---|
| `src/core/fr0g_apex.c` | The HUD: Apex, the per-quad switch, histories, boot and session report, overlays |
| `src/core/fr0g_livery.inc` | 4-2 Telemetry livery (rasteriser, sprites, layout, tick) |
| `src/core/fr0g_pilot.c/.h`, `pilot_clips.inc`, `zero_sprites.inc` | The FR0GZERO pilot (FlatStrap frames and clips) |
| `misc/fr0g/pilot/make_clips.py` | Pilot clips converter |
| `src/core/fr0g3.c` | Trick detector, records, mode pops, combat log |
| `src/core/fr0g_otxt.c` | Glyph-decode text, quad specs and models |
| `src/core/fr0g_dos.c` | Boot console (POST) |
| `src/fonts/fr0g_lv_*.c` | Livery fonts (squared racing italic), generated |
| `misc/fr0g/livfont.py`, `livfonts.sh` | Livery glyph generator (italic, vertical skew, tracking baked in) |
| `misc/fr0g/mockups/` | Python mock-up generators for the Telemetry and Max layouts |
| `misc/fr0g/develop.sh` | SD-card launcher |

## Licences and credits

The code is **MIT**, the same as HDZero's firmware (see [LICENSE](LICENSE)). The art and sounds keep their own licences:

| From | Used for | Licence |
|---|---|---|
| [HDZero](https://github.com/hd-zero/hdzero-goggle) | The firmware this is built on | MIT |
| [Freedoom](https://freedoom.github.io/) | Monsters, most guns, pickups and sounds | [BSD](https://github.com/fr0gzero/fr0gzero-Goggle/blob/fr0g-ar/misc/fr0g/art/FREEDOOM_LICENCE.txt), [credits](https://github.com/fr0gzero/fr0gzero-Goggle/blob/fr0g-ar/misc/fr0g/art/FREEDOOM_CREDITS.txt) |
| [LibreQuake](https://github.com/lavenderdotpet/LibreQuake) | Lightning gun picture on the weapon bar | [BSD](https://github.com/fr0gzero/fr0gzero-Goggle/blob/fr0g-ar/misc/fr0g/art/LIBREQUAKE_LICENCE.txt) |
| [Xonotic](https://xonotic.org/) | Lightning gun, its beam and sound, and the railgun and its sound (test builds from 8.4) | [GPL v2 or later](https://github.com/fr0gzero/fr0gzero-Goggle/blob/fr0g-ar/misc/fr0g/art/XONOTIC_LICENCE.txt) |
| [AprilTag](https://github.com/AprilRobotics/apriltag) | The wall marker patterns (36h11) | [BSD 2-Clause](agent-kit/licences/APRILTAG_LICENCE.txt) |

The FR0GZERO frog, the arcade panels and the livery design are by FR0GZERO FPV. Livery mock-up type is Exo 2 (OFL). Wall markers are AprilTag 36h11.

Not affiliated with HDZero, ExpressLRS, id Software, or any of the projects above.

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
