# Porting to other firmware and other goggles

Read this when the target is not HDZero's firmware at `2005740` or later on an HDZero goggle. The honest rule: **nothing here has run on anything but an HDZero Goggle 2.** Compiling is not working.

## Can this goggle do it at all?

Go through the list. Without the first one, stop: there is nothing to port.

| The goggle has to give you | Needed for | On the HDZero Goggle 2 |
|---|---|---|
| A way to **run your own program** on it | everything | a `develop.sh` on the SD card, run by the stock start script |
| A **copy of the camera pictures**, with times, without slowing the display: at least 960 x 720 of the 4:3 picture, grey is enough | tracker, race, monsters | a second channel of the recorder's video input, only while recording |
| **Spare processor time**, on the order of a few milliseconds a picture | tracker | two Cortex-A7 cores (Allwinner V536), Linux |
| An **overlay** that is put over the live picture without the picture passing through your code | race screens, monsters, crosshair | a Linux framebuffer (LVGL 8), and a second display layer for the game |
| Somewhere to **store files** | all | the SD card |
| A way to know the quad is **armed** | race | [armed signal](armed-signal.md) |
| A **trigger**, or none | monsters | OSD text from the flight controller, or auto-shoot |

If the live picture would have to go through your code (capture, draw, show), **don't**: that delays what the pilot flies by. The same goes for putting a separate computer between the receiver and the screen.

## What is portable

These files are plain C. All sixteen compile on an ordinary PC with `gcc -std=gnu11 -Isrc -c`:

- **Tracker:** `src/ar/fr0g_ar_pose.c`, `ar_tags.c`, `ar_sheet.c`, `ar_live.c`, `ar_slide.c`, `ar_steady.c`, `ar_share.c` (POSIX shared memory)
- **Race clock:** `src/ar/ar_race.c`
- **Game:** `src/ar/ar_game.c`, `ar_card.c`, `ar_wad.c`, `ar_mus.c`, `ar_tally.c`, `ar_fx.c`, `ar_gore.c`, `fr0g_ar_draw.c`

These are tied to the chip or to HDZero's program, and are what you rewrite:

| File | Tied to | Replace with |
|---|---|---|
| `src/record/fr0g_ar_tap.c` | Allwinner video input (`AW_MPI_VI_*`) | your camera frames, fed to `ar_live_frame()` |
| `src/record/fr0g_g2d.c` | Allwinner 2D engine | a plain copy |
| `src/driver/glass.c` | Allwinner display layers, ION memory | your overlay |
| `src/driver/beam.c` | reads the chip's scan-out row | your vsync, or nothing |
| `src/core/fr0g_ar_snd.c`, `src/record/fr0g_ar_rec.c` | ALSA with HDZero's scripts; HDZero's recorder | your audio, or nothing |
| `src/core/fr0g_race_ui.c`, `fr0g_reticle.c` | LVGL 8 | keep if you have LVGL 8 |
| `src/core/fr0g_ar_show.c` | framebuffer, the pieces above | adapt |
| `src/ar/ar_share.h` | `AR_DIR` is `/mnt/extsd/AR` | your storage path |

### The tracker's interface (`src/ar/ar_live.h`)

1. `ar_live_init(live, lens, n, ids, corners)`: the markers to look for and where their corners are.
2. For every picture: `ar_live_frame(live, &pic, NULL, t_us)` with a 960 x 720 8-bit grey picture and the time it was taken.
3. `ar_live_motion(live, &m)`: position and movement. `ar_live_predict()` for the moment it will be shown.

The lens numbers in `room.txt` are an OpenCV fisheye model for the picture at **half size**. Measure your own camera: the shipped ones are one camera's.

### The race clock's interface (`src/ar/ar_race.h`)

`rc_see()` for every reading of a gate, `rc_step()` for every picture, then read `r->now` and `r->ev`. `rc_load()` / `rc_save()` keep the tracks. It does not care where the positions come from.

## Another HDZero-based firmware

1. Check what it is based on: `git merge-base --is-ancestor 2005740 HEAD`.
2. `python3 -I kit/agent-kit/apply.py --target theirs race --check`. It changes nothing.
3. If the patch doesn't fit, do the hooks by hand. They are short, each in an `#if`, and listed in every guide; `agent-kit/hooks.patch` is the exact text. The copied files don't need editing.
4. Watch for: their own changes to `hdz_disp_flush()` (the monsters hook into it), a different recorder, a changed `update_osd()`, their own `develop.sh` (merge, don't overwrite; keep the model and version check).
5. Build **only** the two programs: `make -C build_goggle2 -j4 HDZGOGGLE record`.

`apply.py` refuses a tree that already is fr0gOS.

## BoxPro and the first HDZero Goggle

`build.sh ... --model boxpro` or `--model goggle`. The kit compiles for both and has **never run on either**. Things nobody has checked there: that the stock start script runs `develop.sh` as the Goggle 2's does, the frame format of the video input, the recorder swap, the display layer, sound. A first test belongs to someone who has the goggles, knows how to pull the card, and can send back `kit_log.txt`, `AR/swap_log.txt`, `AR/record_log.txt`, `AR/tap.txt` and `AR/show.txt`.

## Other brands

No port exists and none has been tried. Use the table above. If the maker gives you no supported way to run your own program, nothing here can go on the goggle, and this repository does not help with breaking into one.

If you get it working somewhere new, say exactly what you tried it on, and send it back.
