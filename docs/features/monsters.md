# The monsters (Live AR)

`python3 -I kit/agent-kit/apply.py --target goggle monsters`

Doom-style monsters standing in the owner's real room, live in the goggles, while they fly it. It is a game drawn over the picture. It never touches the quad.

## What you get

- Monsters where you hang printed sheets: on walls, in doorways, in gaps, round a box hanging from the roof. They stay put as you fly round them.
- Guns, health, ammo, pickups, fireballs that hurt, a boss, a locked door to finish.
- Game sound from the headphone jack, and in the DVR recording.
- A crosshair while there is something to shoot.
- A level-complete screen after you land (if the [armed signal](../armed-signal.md) says you disarmed).
- With your own WAD file on the card, Doom's own monsters, sounds and music. Without one, free art (Freedoom and friends).

## What it needs

- The kit's [marker tracker](tracker.md) (added automatically) and therefore **DVR recording running**. No recording, no game.
- A camera in a 720p or 540p mode. The `lens` line that ships is for the HDZero Nano 90 V2.
- Printed sheets, and a `room.txt` that matches where you hang them.
- A way to shoot (below).

## How to shoot

| Way | What it takes |
|---|---|
| `kit_auto 1` in `room.txt` | nothing. The game shoots by itself. **The easiest start** |
| A trigger switch on the radio | HDZero digital, Betaflight 4.2 or newer, and the lines below. No flash |
| Ramming | only monsters you can fly through (doorway, gap, cube) stagger and can be rammed. The ones on a wall can't |

**The OSD trigger.** Betaflight prints two radio channels as numbers in the OSD; the goggles read and hide them. In the Betaflight CLI, after saving a `diff all`:

```
set osd_rcchannels = 8,8,9,9
set osd_rcchannels_pos = 14498
set osd_framerate_hz = 30
save
```

(Leave out the framerate line on 4.2.) Trigger on AUX 5, gun wheel or dial on AUX 6, ELRS switch mode Wide. Full steps and pictures: [the fr0gOS setup page](https://github.com/fr0gzero/fr0gOS/blob/main/live-ar/release-9.8/SETUP.md). `room.txt` already has `osd_trigger 1`. **Nobody has flown this way on a stock quad yet.** On analog the OSD can't be read; shooting then needs modified ELRS firmware, which this kit does not install.

## Files

| Part | Files (`src/`) |
|---|---|
| Game logic, plain C | `ar/ar_game.*`, `ar_card.*`, `ar_wad.*`, `ar_mus.*`, `ar_tally.*`, `ar_fx.*`, `ar_gore.*` |
| Drawing | `ar/fr0g_ar_draw.*` and the `ar/*.inc` art tables, `core/fr0g_post.inc` |
| The game's thread | `core/fr0g_ar_show.c/.h`, `core/fr0g_ar_cowl.*` (the bar) |
| Own display layer | `driver/glass.*`, `driver/beam.*`, `driver/sunxi_display2.h` |
| Sound | `core/fr0g_ar_snd.*`, `record/fr0g_ar_rec.*` (into the DVR) |
| Trigger from the OSD | `core/fr0g_trigger.*` |
| Glue to stock firmware | `core/fr0g_kit.c/.h` (from `agent-kit/files/`) |

The full list is in [features.json](../../agent-kit/features.json).

## Hooks into stock firmware

All in `agent-kit/hooks.patch`, each inside an `#if`.

| File | Where | What goes there | Guard |
|---|---|---|---|
| `CMakeLists.txt` | before `add_executable`, record source list | include `kit.cmake` | |
| `src/core/main.c` | before the main loop | `kit_start()` | `KIT` |
| `src/core/msp_displayport.c` | top of `update_osd()` | `kit_osd_row()`: trigger, armed text | `KIT` |
| `src/core/elrs.c` | `case MSP_SET_REC_STATE` | `kit_rec_switch()` | `KIT` |
| `src/record/main.c` | `main()`, `record_start/stop()` | tracker on and off | `KIT_TRACKER` |
| `src/record/main.c`, `record.h` | `record_start/stop()`, `record_pack()`, `vv_onFrame()` | game sound into the recording | `KIT_DVR_SOUND` |
| `src/ui/ui_porting.c` | `hdz_disp_flush()`, the row copy | `fr0g_ar_row()` draws where the OSD is empty | `KIT_MONSTERS` |
| `src/util/system.c` | `system_exec()` | hide the game layer while `dispw` restarts the screen | `KIT_MONSTERS` |
| `src/driver/fbtools.h` | declarations | two helpers, defined in `fr0g_kit.c` | `KIT_MONSTERS` |

## On the SD card

`develop.sh`, `HDZGOGGLE`, and in `AR/`: `record`, `swap.sh`, `libawmd.so`, `art.bin`, `sounds.bin`, `faces.bin`, `room.txt`, `built_for.txt`, `licences/`.

Optional: a Doom WAD in `AR/` or at the top of the card. The shareware `DOOM1.WAD` or a copy you own. **None is in this repository.**

## Set up the room

```sh
python3 -m venv sheets && sheets/bin/pip install reportlab
cd kit && ../sheets/bin/python misc/fr0g/ar/print_sheets.py ../monster_sheets.pdf
```

Page 1 of the PDF explains what each sheet does and how to hang it. These sheets have 190 mm black squares (160 mm on the small cube), and `build.sh` sets the card's cube line to the small cube. Mount them on white backing with 24 mm of clear white all round the square. If you print another size, change `marker_mm` and the number after `cube maw`: the file must match the paper, or monsters stand at the wrong distance. Just trying it: print one "one sheet on a wall" page.

**Doorway and gap sheets go only where there is really nothing in the way. Never on a wall, window or glass: you will be flying straight at it.**

The useful lines of `AR/room.txt` (the file explains the rest): `wall`, `door`, `gate`, `over`, `stand`, `ring`, `cube` say what stands where; `fireballs 0` they don't shoot back; `boss_kills`, `start_guns`, `dvr_sound`, `music`. The kit's own lines, standing in for fr0gOS's menu:

| Line | Meaning |
|---|---|
| `kit_skill 1` | 0 (easiest) to 3 |
| `kit_boss 2` | boss: 0 at once, 1 after 5 kills, 2 after `boss_kills`, 3 after 20 |
| `kit_music 0` | 1 = music (needs a WAD) |
| `kit_auto 0` | 1 = shoots by itself |
| `kit_god 0` | 1 = you can't be hurt |
| `kit_mode doom` | with race in the same build: `doom` or `race` |

Restart the goggles after a change.

## Build

```sh
kit/agent-kit/build.sh goggle card --stock 9.5.1
```

Then back up, ask, copy and roll back as in [AGENT_INSTALL.md](../../AGENT_INSTALL.md).

## Check it works

1. Props off. Goggles on, quad on, **start recording**.
2. Point the camera at a sheet from a couple of metres. A monster should stand or float there.
3. Test the trigger, or set `kit_auto 1`.
4. Stop recording. `AR/show.txt` says which art it found; `AR/tap.txt` says whether `room.txt` loaded and how the tracking went.

## Remove

Card: delete `develop.sh`, `HDZGOGGLE`, `AR`, `kit_log.txt`. Source: `apply.py --target goggle --remove`.

## Tested and not tested

| | |
|---|---|
| Single-feature build | compiles on clean HDZero `2005740` (Goggle 2, BoxPro, Goggle) and `2eae009` (Goggle 2). **Never run on goggles** |
| The game in full fr0gOS | versions since 8.x have been flown on a Goggle 2. The newest code here is well ahead of what has been flown |
| BoxPro, first Goggle | never run. The game's own display layer was made and measured for the Goggle 2; where it is refused the game falls back to drawing into the menu layer |
| OSD trigger on a stock quad | not flown |

## Credits and licences

Code: MIT ([LICENSE](../../LICENSE)). The art and sounds in `art.bin` and `sounds.bin` are other people's work:

- **Freedoom**, BSD 3-Clause (`misc/fr0g/art/FREEDOOM_LICENCE.txt`, `FREEDOOM_CREDITS.txt`, and the `FREEDOOM_SAW_*` files)
- **LibreQuake**, BSD (`misc/fr0g/art/LIBREQUAKE_LICENCE.txt`)
- **Xonotic**, **GPL v2 or later** (`misc/fr0g/art/XONOTIC_LICENCE.txt`). If you pass these files on, the GPL's terms come with them
- **Chainsaw** by loafbrr, CC0 (`misc/fr0g/art/chainsaw/README.txt`)

Marker patterns: AprilTag 36h11, BSD 2-Clause (`agent-kit/licences/APRILTAG_LICENCE.txt`). Doom is a trademark of its owner; this project is not affiliated with id Software.
