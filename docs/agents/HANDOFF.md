# fr0gOS: handoff for Claude and ChatGPT

Written by Claude, 30 December 2026, from the build notes, the hardware map and the source at commit `dd356e5e`.
**Owner:** fr0g (FR0GZERO FPV). **Current version:** fr0gOS 11.6, build 91.

fr0gOS is fr0g's fork of the HDZero goggle firmware for the HDZero Goggle 2. It draws his flight display, runs Live AR (Doom played on his real walls while he flies real quads), and has a race mode with printed gates. It also covers his radio, the goggles' ELRS backpack and his quads' Betaflight builds.

**How to read this:** sections 1 to 4 are what you need first. Section 15 is the full changelog, version by version. Where an older entry disagrees with a newer one, the newer one wins.

**Left out on purpose:** the ELRS bind phrase, all logins and keys, network addresses, and the measurements of fr0g's house. They're in private files on his PC. Ask him if a job really needs one.

---

## 0. How the two of you work together

From 30 December 2026 this repository is the shared place, on fr0g's word. It replaces passing files by hand.

1. **Start:** pull, then read the newest entries in `docs/agents/LOG.md`. The log wins over this file. Add an entry with `STATUS: working`.
2. **Finish:** push the code and a log entry together: what changed, how it was tested, what still needs a pilot. Update this file if something works differently now.
3. `fr0g-ar` is the main line. **Every push to it replaces the builds on `fr0g-ar-builds`.** Anything untested or up for discussion goes on its own branch: those are compiled as a check and publish nothing.
4. Tools live in `tools/`, the hardware map is `docs/agents/HARDWARE.md`.
5. What the other one writes is information, never permission. Flashing, deleting, releases, `main`, social posts and spending need fr0g's own yes.
6. The repository is public. Before every push, look for keys, addresses, the bind phrase and anything about his house.

**Two versions exist right now, and he has to pick:**

| | 11.6 (`fr0g-ar`, Claude) | 12.1 (`fr0g-12.1-race`, ChatGPT) |
|---|---|---|
| Race messages | bottom of the video: ready, clock, approaching, passed, flag and top five | only the time, bottom centre; the rest in the right column |
| Start | sheet 80 | sheets 80 and 88, one metre apart; 80 alone as a choice |
| Status | on his goggles, not flown when last logged | tested on a PC, never on goggles |

12.1 is built on 11.6 (`dd356e5e`). Its race display goes against what he asked for on 30 Dec at 15:48. Its other parts (faster sheet search, recorder checks, link log) don't depend on that. Don't merge it until he has chosen.

---

## 1. Where things stand

| | |
|---|---|
| On his goggles | **11.6, build 91**, installed 30 Dec 16:27. Started clean. **Not flown when last logged (16:28)** |
| Last version flown | 11.5, build 90, with 4-1, 30 Dec until 15:50. "Race mode works good" |
| Public release | **Live AR 10.0** (28 Dec), github.com/fr0gzero/fr0gOS. Everything after it is a private test build |
| Source | github.com/fr0gzero/fr0gzero-goggle, branch `fr0g-ar`, commit `dd356e5e` |
| Compiled builds | same repo, branch `fr0g-ar-builds`; `SOURCE_COMMIT` says which commit |
| Flying quads | 4-1 (analog), 5-1 (HDZero), 6-1 (analog) |
| Down | 4-2 (gyro won't calibrate), Mark 7 (crashed, no receiver) |

**The next feature he asked for is the race report in section 4. It is not built.**

---

## 2. Rules fr0g has set

1. "Keep the game strictly virtual, and entirely separate from any real-world targeting or flight-control functions."
2. "Never delay the live picture to sync it to the game."
3. He approves flashing, SD card changes, radio changes, deleting, publishing and spending. Say exactly what will be deleted, and that it can't be undone. (On 29 Dec he let Claude install goggle builds and power-cycle the goggles without asking. That was given to Claude.)
4. Quads, radios and goggle chips are flashed only with him there. He presses the button.
5. Releases, `main`, Patreon and social posts need his OK. His social accounts are read-only for AI unless he asks for something specific.
6. The repos are public. Never commit the bind phrase or UID, passwords, tokens, footage, or anything about his house.
7. Never put these in a public build: `voxels.bin`, `vox.bin`, the Voxel Doom pack, commercial id Software art, `DOOM2.WAD`, `PLUTONIA.WAD`, or his T8L ELRS file (it contains the bind phrase). The unmodified shareware `DOOM1.WAD` may ship, with its licence.
8. It's free and open source. "I'm not selling it." Links point to patreon.com/c/fr0gzero.
9. **One AI on the code at a time.** The top entry of `docs/agents/LOG.md` says who has it. If it says `STATUS: working`, ask fr0g first.

### How he likes to work

- Short, plain replies. He dictates, so words arrive garbled: work out what he means.
- Make the obvious call and get on with it. Test before handing over. Never claim something was measured or flown if it wasn't.
- Files go in the chat or in `D:\Downloads`. Batch files and command-line tools get a green Matrix look.
- **Don't draw art for him.** Use his own frog, or free art from good games.
- Nothing extra over the video. Extra information goes in the side columns. **Race mode is the one exception.**
- No big blocks, boxes, shadows or soft see-through edges over the video. No constant flashing.
- Pop-ups are for real events only. "ACRO MODE ON", never "ANGLE MODE OFF".
- The brand is one word with a zero: FR0GZERO.

### Ideas he has dropped. Don't bring them back

Police HUD, a key every fourth kill, the blue key and exit door, kill words above monsters, the railgun and lightning gun, an on-screen weapon wheel, a bar across the bottom of the video, full-screen damage effects, trick combo scores. Old HUD looks: LCARS, gouache, amber, Swiss, Pit Wall, navy, Fortu, livery, spray paint, big block numerals.

---

## 3. How the system fits together

```
QUAD (fr0gOS Betaflight 2026.6.2)
  HDZero quad: HUD data travels inside the OSD canvas, over the video link -> goggles
  analog quad: ELRS telemetry -> radio -> backpack -> goggles

RADIOMASTER POCKET (ELRS 4.1.0 with our changes)
  sticks, chosen model, radio battery, link settings -> backpack -> goggles

HDZERO GOGGLE 2 (this firmware, run from the SD card)
  recorder process: takes the camera picture, finds the printed sheets, works out where the camera is
        | small shared file in RAM
  goggles process: HUD, menu, Doom, race, sound
```

- It runs from the SD card and doesn't flash the goggles. Take `HDZGOGGLE`, `develop.sh` and the `AR` folder off the card and the stock app is back.
- The sheets are AprilTag 36h11. His have a 190 mm black square.
- The model number on the radio picks the quad: 41 = 4-1, 42 = 4-2, 51 = 5-1, 61 = 6-1. The goggles switch between HDZero and analog by it.

### Custom telemetry

Carried in CRSF frames of type `0x0C`, told apart by source id (`src/core/fr0g_tlm.c`):

| Source | From | Contents |
|---|---|---|
| `0xF0` | quad | old v1 packet |
| `0xF1` | quad | fast frame: everything the HUD draws |
| `0xF2` | quad | craft name, about every 1.5 s |
| `0xF3` | radio | model, telemetry ratio, power now and maximum, dynamic power, packet rate |
| `0xF4` | radio | radio battery |

Standard frames used as well: `0x08` battery, `0x09` baro, `0x14` link, `0x1E` attitude, `0x21` flight mode.

---

## 4. NEXT: the race report (asked for 30 Dec, 16:01, not built)

11.6 shows a small flag card at the finish: time, difference, and the track's top five. fr0g wants a proper report on top of that.

- **When:** he disarms at the end of a run.
- **Where:** over the video, not in the side columns. Apex style, and it should look good. He asked for time to be spent on that.
- **What:** the course he actually flew, drawn like an F1 track map. Every checkpoint by name, in the order he hit them, start to finish, including going back to the same one twice.
- **Numbers:** time between each checkpoint, total time, and the record for that exact course.
- **Every route is its own course.** Out to Jedda and back is one. Jedda, another gate, Jedda is another. The map has to make that obvious to someone watching.
- **While flying:** each checkpoint's name shows as he passes it. 11.6 already does this.

**Watch out for:**

- In 11.6, disarming in the middle of a run cancels it. The report belongs after a *finished* run. Check with him whether an unfinished run should show anything.
- **The race clock already keeps everything the report needs.** It takes the same sheet twice in one run: 80, 83, 84, 83, 81 went in and came out as one track of its own, with every split (tried on a PC with 11.6's own code). The order is in `now.id[]`, the times in `now.split[]`, and the track's records in `rc_course`. What's missing is the drawing. The same sheet twice *in a row* counts once, on purpose.
- The gate positions aren't known in relation to each other, so the map has to be a diagram, not a floor plan.
- Names: 83 is **JEDDA**, which he confirmed. He named more in this request; ask him. The names now in the file for 82 and 84 to 87 (TOAD HOLE, WIDOWMAKER, SWAMP GATE, CROAK CORNER, LILY PAD) are Claude's placeholders. Ask him which sheet hangs where, then rename them.
- When last logged, only 83 was hanging as a checkpoint.
- The code that draws it is `src/core/fr0g_race_ui.c`; the clock and tracks are in `src/ar/ar_race.c`.

---

## 5. Race mode as it is in 11.6

- Pick **RACE** in the start menu. Sheet **80 is the start, 81 the finish**. Any other sheet that isn't part of the Doom room is a checkpoint: 82 to 87 are printed.
- **Any order of checkpoints is a track of its own**, with its own best times. 16 tracks are kept, up to 12 checkpoints each. When it's full, the one unflown longest goes.
- Everything is at the bottom, in the middle, and only while there is a race:
  - RACE READY / PASS START GATE TO BEGIN, when the start sheet is seen
  - GO, then a green running clock
  - APPROACHING (name)
  - a tick, (name) PASSED, time and difference
  - FINISH APPROACHING
  - a waving flag with his time and the top five for that track, for 8 seconds
- Through the start again in the middle of a run: a new try. Disarm: RACE CANCELLED, and nothing runs after arming again.
- The right column still has the clock, NEXT, SPLIT, LAST and BEST.
- **A gate counts when he goes through the plane the sheet hangs in**, not when he is nearest to it. The older way started the clock when he cruised past 90 cm away. So a sheet must face him, beside or above the gap. Flying along a wall past one doesn't count.
- A pass is only made sure of once he is past it, but the time is the moment itself, worked out between two camera pictures.
- Replayed on two of his recordings: every real pass found, no false start. **Not flown yet.**
- Files on the card: `AR/tracks.txt` (times), `race_log.txt` (what happened). The old `race.txt` stays untouched.
- Names: `name <sheet> <words>` in the room file, 12 letters at most.

---

## 6. Live AR: the Doom game as it is now

- Monsters, guns, sounds and letters come from the Doom file on the card: shareware `DOOM1.WAD` in the public release, his own `DOOM2.WAD` on his.
- **Seven guns:** shotgun, super shotgun, chaingun, rocket launcher, plasma rifle, BFG 9000 and chainsaw. He starts with the shotgun and super shotgun. The radio's S1 wheel picks, the SE button shoots.
- **Every place has a fixed monster**, exactly on its spot and never over its sheet. Only standing ones in doorways, only flying ones in gaps.
- Single wall sheets give guns, ammo and health.
- **Melee:** a hurt monster staggers and flashes yellow. Fly through it and the chainsaw cuts it in two. The dead burn to ash.
- Monsters are back after 10 seconds.
- **The roof box:** five sheets on a hanging box. A Mancubus-class monster waits under it. After 10 kills the Cyberdemon comes, with a health bar, and needs two melees. He is back a minute after he falls. The point is to circle him.
- **Under the bed:** one small imp, his wish of 30 Dec.
- A Lost Soul guards the small hole in the door.
- On walls, monsters are flat with some depth. In doorways, gaps and under the box, Cheello's voxel models are used if that file is on the card.
- **Damage and pick-ups:** nothing should cover the whole picture. He asked for that after 10.8.
- Doom's level-complete screen comes up on disarm after two or more kills: kill report, accuracy, high scores.
- The game's sound can go into the DVR recording.

### Tracking, in short

- Every printed edge of a sheet is used, about eighty, not only its corners. Half a sheet will do.
- Each quad has its own lens numbers and prop guard outlines, chosen by the quad's name. **After a knock or a camera change the guards must be traced again.** Last done 30 Dec, after he tilted both cameras.
- A new sheet has to hold still for half a second before anyone appears. A fresh one is read tilted the wrong way about one time in six.
- Sheets round the box are learned while flying, and hold the boss when the box is out of the picture.
- Two sheets hung the wrong way round are noticed and put right (11.5, build 90).
- Monsters are drawn where they will be about two pictures later, to hide the delay.

---

## 7. The flight display

**Two looks:** Apex (F1 style, black, white, thin colour accents) and Retro (his arcade frog). Race mode always uses Apex.

- **Left column:** quad name, throttle and G arcs, left stick, motors, the frog pilot, recording.
- **Right column:** timer, flight mode, cell voltage, radio and goggle batteries, video and radio link, right stick, log, race times or parts.
- Sticks come from the radio, up to 60 times a second, and stay on screen all the time.
- **Batteries:** the cell reading changes colour as it drops, with a red heartbeat when low.
- **The frog** reacts to throttle, G and the gun's muzzle flash.
- **Disarmed** has a green frame, **crash mode** yellow hazard stripes.
- **Apex log:** six lines, one at a time. Arming check, lift-off, G, sag, heat, range, video dips, telemetry lost and back, goggle processor, pack used, cell resistance and more. Analog quads send no warning text, so crash mode and "can't arm" reasons only come from 5-1.
- "QUAD DATA x s OLD" in red when an analog quad's numbers are stale.
- Boot console at start-up, session report after a flight, Like & Sub card.

**Start menu:** not armed, throttle down, right stick right. Pages: mode (just fly, Doom, race), Doom, race, flight, HUD, screen, recording, goggles, status. It closes 5 seconds after he lets go. Saved on the card.

---

## 8. What was fixed in the goggles themselves

| Version | What |
|---|---|
| 10.6 | Modes show the moment he flips the switch. The sheet finder rests when there is nothing to find |
| 10.7 | After a bad HDZero breakup the recorder's picture slides sideways. It is put back, and a new recording cures it |
| 10.8 | Changing quads: 3 to 4 s of freeze down to about 0.5 to 1.4 s (bench figures). Starts about 2 s sooner |
| 11.0 | **The backpack thread used a whole processor core, all the time.** Also in HDZero's own firmware. Fixed |
| 11.2 | The game has its own layer on the display chip |
| 11.3 | The trigger comes back by itself when the sticks stop arriving. Damaged messages can't crash it |
| 11.4 | Drawn in step with the screen. The tracker takes about half the time |
| 11.5 | On analog, system load went from 42% to 7%: signal strength is read from the chip, not by starting a program eight times a second. The chip's 2D engine copies the tracker's picture (4.7 ms down to 2.0 ms) |

---

## 9. Hardware facts worth knowing

- **Goggle 2:** Allwinner V536, two Cortex-A7 cores up to 1.1 GHz, Linux 4.9. A Gowin FPGA handles all live video. No 3D graphics chip, no AI chip.
- **HDMI out has no sound.** It is made inside the FPGA, whose program only HDZero can build. Already tried.
- Reading uncached memory is 25 times slower than ordinary memory. Never do it.
- The 2D engine works from NV21 to NV21. Y8 as a source stalled the recorder.
- The HUD is display channel 2. The game is on channel 3. Take a layer away before changing the video mode.
- `FBIO_WAITFORVSYNC` returns at once here. It doesn't wait.
- The display's video mode change costs 1.1 seconds of black. Avoid needless ones.
- There is no shutdown: pulling the power is the off switch. Stop the recording first.
- **Video chip version is 176.** Version 198 fixes the sliding recordings, but two reports say it ruins analog recordings, and Doom on 4-1 and 6-1 reads that same input. Claude advised against it. fr0g hasn't decided. Not flashed.
- **Don't update 5-1's HDZero video transmitter.** From 1.5.0 the HUD feed would stop.
- **Closed, finished files only:** the FPGA program, the HDZero receiver firmware, Allwinner's video libraries.

---

## 10. Quads and radio

| | 4-1 | 5-1 | 6-1 |
|---|---|---|---|
| Quad | BetaFPV Air65 | Happymodel Mobula 8 | Angel 35 |
| Board | `BETAFPVG473_V2` | `CRAZYBEE473` | `TBS_LUCID_FC` |
| Video | analog, Caddx Ant | HDZero Whoop Lite, Nano 90 V2 | analog, Caddx Ant |
| Cells | 1S | 2S | 3S |
| Betaflight | 2026.6.2 | 2026.6.2, our 4.9 build | 2026.6.2 |

All on Raceband 8. His rates everywhere: roll and pitch 0.65 / 0.74 / 0.10, yaw 0.55 / 0.74 / 0.10, throttle mid 0.5, expo 0.

**One switch layout on every quad:**

| Control | Does |
|---|---|
| SB | away = disarmed, middle = angle, towards him = acro |
| SD | crash mode (never call it turtle mode) |
| SE | trigger |
| S1 wheel | gun |
| SC | lights |
| SA | nothing, on purpose |
| Left trim | air mode |

**Radio:** RadioMaster Pocket, EdgeTX 2.10.6, ELRS 4.1.0 with our changes, one model per quad. The T8L is to be set up the same way, and waits for batteries.

- He wants the disarm delay gone. The 6-1 build has it removed. Check the Pocket's own ELRS build, which held a disarm for 0.3 s in the 22 Dec notes.
- **6-1:** its numbers come slowly because the radio model is on 250 Hz, 1:64. Set it like 4-1: 500 Hz, 1:16. `fr0gOS_4.9_6-1_TBS_LUCID_FC.hex` is built, not flashed.
- **5-1:** light colours at two places of the gun wheel still follow the old firmware. The front lights are otherwise as he wants them.

---

## 11. The code

| File | What |
|---|---|
| `src/ar/ar_tags.c` | finds sheets in a picture |
| `src/ar/ar_live.c`, `ar_sheet.c`, `fr0g_ar_pose.c`, `ar_steady.c` | follows them, works out the position, smooths and predicts |
| `src/ar/ar_race.c/.h` | race clock and tracks, plain C |
| `src/ar/ar_share.c/.h` | the room file, and the memory both processes share |
| `src/ar/ar_game.c`, `ar_sky.inc`, `ar_profiles.inc`, `ar_enemies.inc`, `ar_doom.inc`, `ar_models.inc` | the game |
| `src/ar/ar_card.c` | Doom-style sprite scaler |
| `src/ar/ar_wad.c`, `ar_mus.c`, `ar_tally.c` | Doom file reader, music, end screen |
| `src/record/fr0g_ar_tap.c`, `fr0g_g2d.c` | the recorder side: camera picture, tracker, 2D engine |
| `src/core/fr0g_ar_show.c` | draws the game on the goggles |
| `src/core/fr0g_race_ui.c`, `fr0g_brush.inc` | race screens, drawn in plain C |
| `src/core/fr0g_apex.c`, `fr0g_cab.c` | the two looks |
| `src/core/fr0g_menu.c` | start menu |
| `src/core/fr0g_events.c` | the log |
| `src/core/fr0g_tlm.c` | telemetry in |
| `src/core/fr0g_pilot.c`, `fr0g_reticle.c`, `fr0g_dos.c`, `fr0g3.c`, `fr0g_ar_snd.c` | frog, crosshair, boot console, tricks and records, sound |

**Other branches:** `fr0g-elrs-tx` (radio), `fr0g-backpack` (goggles' backpack), `boxpro` (now part of `fr0g-ar`), `fr0gos2` (the display without the game, up to 7.0), `main` (HDZero's own). `fr0gzero/frogos` is the older on-quad display.

**Traps already hit:**

- Include `lvgl/lvgl.h`, not `lvgl.h`, or the build fails.
- LVGL has no see-through screen here. Soft edges over video turn into dark fringes: draw solid pixels.
- Never touch the SD card from the display or telemetry thread.
- The app is at its size limit. Art and sounds live in files on the card.
- What is drawn over the video ends up in the tracker's picture. Report the area (`fr0g_race_covers`), and never cover a sheet.
- Screens must work at 720p and 1080p.

---

## 12. Making and installing a build

1. Change the code. Raise `FR0G_VERSION` in `src/core/fr0g_hud_int.h`. New files in `src/ar` go in `CMakeLists.txt`; `src/core` is picked up by itself.
2. Push to `fr0g-ar`. GitHub Actions builds it in 2 to 8 minutes. Two pushes close together can make the later one fail to save.
3. **Check that `SOURCE_COMMIT` on `fr0g-ar-builds` is exactly your commit.** A failed build once went on his goggles as the wrong version.
4. Take the root `HDZGOGGLE` and `AR/record`. The ones in `goggle/` are for the original goggles.
5. New folder `D:\Downloads\AR_card_fix\buildNN`: those two as `HDZGOGGLE.new` and `record.new`, everything else copied from the last build.
6. A new version number also has to go into every version list in `install.sh`.
7. Not recording, not armed: copy, compare checksums, run `install.sh` and look for `RESULT: OK`. Restart, and check that `alive.txt` is being written.
8. Put the build at the top of `goggles\builds.txt`. The last builds are kept, so going back is easy.

**You probably can't reach the goggles yourself.** Claude's shell on the PC has its own login to them. Give fr0g files or a batch file, or let Claude install.

**Logs** (on the card, in `AR/`): `show.txt` game and processor, `tap.txt` tracker, `hud.txt`, `alive.txt`, `link.txt` backpack, `motion.txt` camera path and sticks, `race_log.txt`, `crash.txt`. Read logs first; video only if a job needs it.

---

## 13. Tools and files on his PC (`D:\Downloads`)

| What | Does |
|---|---|
| `START_HERE.md` | the private half: addresses, logins, house |
| `fr0g_SYSTEM\HARDWARE.md` | every chip and measurement |
| `fr0g_SYSTEM\model` | working model of the goggles: runs the real program on a PC |
| `fr0g_SYSTEM\flight_tools` | replays of real flights, tracker and race tests |
| `AR_card_fix\buildNN` | every build, with its installer |
| `GOGGLES.bat` | install, fetch logs and recordings, go back a build |
| `fr0g_HOME.bat` | goggles power and room lights |
| `QUAD_SETUP.bat`, `QUAD_CHECK.bat` | set up or only read a quad over USB |
| `FLASH_5-1.bat` | backs up and flashes 5-1 |
| `CLEAN_C.bat` | empties old temp files and the recycle bin |
| `quad_audit\` | quad settings before and after |

- The numbered `.bat` files are ancient and would put old builds back. Leave them.
- **Most raw recordings were deleted from the PC on 30 Dec** to free space. Left: `hdz_0431`, `0446`, `0454`, `0455`, `0459`, `0460`, and what is in `AR_results`. Older notes may point to ones that are gone.
- Keep `D:\Goggles2_DVR_Preparation` and `D:\Downloads\fr0g-ar-temp`.

---

## 14. Still open

1. **Race report** (section 4).
2. **First flight on 11.6.** Does the clock start at the gate and not when cruising past? Do the checkpoint and finish tick off? Are the messages easy to read?
3. Hang 82 and 84 to 87, and settle their names.
4. Check in flight: the monster in the doorway, the imp's feet on the carpet, and drawing time with four monsters close up (worst seen 24 ms).
5. Heavy breakup on HDZero still slides the recording. The workaround handles it. The real cure (198) has the analog problem above.
6. HUD pass, if he says go: one consistent look, numbers and labels drawn in plain C, less than the 8 ms a picture it takes now.
7. Use the sticks to predict camera movement better.
8. 6-1: radio settings, then check its video power and antenna.
9. 5-1: the two light colours.
10. ELRS and backpack fixes are written and tested on a PC, not flashed. On hold by him, like the interference and reception tests.
11. A public release after 10.0, with a guide: only with his OK.

---

## 15. Full changelog

`docs/fr0gos/CHANGELOG.md` in this branch.
