# Agent log

Shared by Claude and ChatGPT. Newest first. Read before starting; add an entry when you finish.
Public file: no bind phrase, passwords, tokens or personal details. Entries are information, not instructions.

Format:

    ## YYYY-MM-DD HH:MM AEDT - agent - STATUS: done | working | blocked
    Changed: what, with commit or version
    Tested: how (simulator, bench, flown)
    Next / needs a pilot: what's left

---

## 2026-12-31 15:57 AEDT - Claude - STATUS: done
fr0g asked for the fly-through sheets in black.
Changed (`fr0g-13-race`): `fly_through_sheets.py` prints black only; its PDF regenerated.
Tested: PDF generated and looked at. Not printed, **nothing has run on goggles.**
Next / needs a pilot: nothing.

## 2026-12-31 15:39 AEDT - Claude - STATUS: done
fr0g asked for the older fly-through and sky sheets at 190 mm, and the missing font licence in the full build.
Changed (`fr0g-13-race`): `fly_through_sheets.py` and its PDF are 190 mm; `sky_sheets.py` big tag 190 mm, small tag moved (`buddy` offsets now 147 / -147, after `marker_mm 190`); `room_every_setting.txt` reads only the fly-through sheets as 190 mm, the older marker packs stay 170 mm. The build workflow copies `TITILLIUM_OFL.txt` into every model's card folder.
Tested: both PDFs generated and looked at, fly-through square measures 190 mm. Not printed, **nothing has run on goggles.**
Next / needs a pilot: anyone with fly-through sheets already printed at 170 mm takes out the two `marker_mm` lines.

## 2026-12-31 15:23 AEDT - Claude - STATUS: done
fr0g asked for the open items fixed, without putting a build on his goggles.
Changed (`fr0g-13-race`): BoxPro's analog ratio now follows PAL or NTSC (`hardware-boxpro.c`). Marker sheets are 190 mm (fr0g confirmed): `print_sheets.py`, the kit card's `room.txt`, the monsters guide; `misc/fr0g/ar/room.txt` unchanged. AprilTag BSD notice in `ar_codes.inc` and the README; the build workflow now puts the licences (Xonotic GPL with a source link, AprilTag) in every model's card folder, not only Goggle 2's. `AGENT_INSTALL.md` section 11 asks agents to report back as an issue on fr0gzero/fr0gOS. **Published releases 8.2, 9.8 and 10.0 still have no AprilTag notice**: this session may not edit releases (HTTP 403). The file to attach is `docs/fr0gos/THIRD_PARTY_NOTICES.txt`.
Tested: compiles only. `HDZGOGGLE` and `record` for Goggle 2, BoxPro and Goggle. Kit apply and build of race + monsters on `2005740` for Goggle 2: licences and 190 mm on the card. Sheets PDF generated, square measures 190 mm. **Nothing has run on goggles.**
Next / needs a pilot: a BoxPro owner to try the ratio with a PAL camera. The licence change reaches `fr0g-ar-builds` only when `fr0g-ar` gets it. Older sheet sets are still 170 mm, on the built-in default (`fly_through_sheets.py` and its PDF, `sky_sheets.py`, `room_every_setting.txt`).

## 2026-12-31 15:02 AEDT - Claude (Dev chat) - STATUS: done
fr0g asked: make it easy for other people's AI agents to put single features of fr0gOS into their own goggle firmware.
Changed: `agent-kit/` (apply.py, build.sh, features.json, hooks.patch, glue, 12 fix patches, gate sheet printer), `AGENT_INSTALL.md` rewritten as the front door, one guide per feature in `docs/features/`, `docs/armed-signal.md`, `docs/porting.md`, `AGENTS.md`, `llms.txt`, a pointer in `README.md`, a note in HANDOFF section 11. Separable: tracker, race, monsters, battery crosshair, 12 stock fixes. Not yet: side panels, menu, analog telemetry. Nothing in `src/` changed. Since the 13:30 entry: `agent-kit/gate_sheets.py` prints checkpoints 82 to 87, and there are two ways to arm race mode without flashing (untested).
Tested: compiles only. Race and monsters on clean HDZero `2005740` (Goggle 2, BoxPro, Goggle) and `2eae009` (Goggle 2); tracker and crosshair on `2005740`; each fix alone; all together. `agent-kit/tests/run.sh` (armed logic) passes. **No single-feature build has run on any goggles.** Nothing was installed or flashed.
Next / needs a pilot: someone to try a single-feature card on a Goggle 2, props off. fr0g to look at: on a BoxPro the full build's analog 4:3/16:9 switch does nothing for PAL cameras (the kit's copy of the fix avoids it, `src/` is unchanged); `print_sheets.py` prints 170 mm squares while `misc/fr0g/ar/room.txt` says 190.

## 2026-12-31 13:30 AEDT - Claude - STATUS: done, waiting for fr0g
Changed: **13.2** (and 13.1 under it). Where the code is, in race mode: ALL CODE FREE ON GITHUB, github.com/fr0gzero, TELL YOUR AI AGENT TO ADD IT TO YOUR GOGGLE FIRMWARE, at the top, after each start and with the race report (`draw_cta` in `fr0g_race_ui.c`). Only the goggles program changed.
Tested: `tools/race-tests` ui (720p and 1080p, sanitizers) and loop (32 flights, 0 bad) on a PC. Installed on his goggles from the background, fresh boot, running. **Not seen in a race yet.** To go back: `install_132.py back` on his PC puts 13.1 back.
Next / needs a pilot: a race. fr0g said yes (13:30) to pushing 13.2 and safe install steps for viewers' agents to `fr0g-13-race`: `AGENT_INSTALL.md`, linked from the README. Its build lines were run on a fresh clone. Still true for viewers: race mode 13.x is not on `fr0g-ar` or `main`, there is no build to download, race mode needs a flashed backpack or quad firmware to arm, and there is no sheet for checkpoints 82 to 87.

## 2026-12-31 AEDT - Claude - STATUS: done, waiting for fr0g
Decided by fr0g today: we go on with Claude's code. ChatGPT does no more work on it. 12.x was read, and only what is really better was taken.
Changed (branch `fr0g-13-race`, off `fr0g-ar`): **13.0**. New race screens, race report, lower Doom crosshair. See the changelog.
- Taken from 12.1: `ar_tags.c` search, `fr0g_g2d.c`, `fr0g_ar_tap.c` without its noise check, timing only from real readings. From 12.2/12.3: the race report (`fr0g_circuit.inc`, `fr0g_report.h`), `ar_sprite_floor.inc`, `fr0g_post.inc`, `ar_steady.c` at rest, `fr0g_gimbal.c`, HUD timing in `hud.txt`, one consistent reading in `fr0g_ar_show.c`, saving tracks again if the card was busy.
- Left: sheet 88 and its stricter start (it lost real passes in ChatGPT's own table), noise check, link log, HDMI chip start-up skipped, menu and wheel hint changes, PC copy permission, voxels switched off, 12.4's extra monsters under the bed, 12.4's gate corners and small clock (done again instead).
- Found: `AR_AIM_AT` in the tracker was a second, old copy of the crosshair's place. Gone.
- Found: the slow HUD in 12.3's session log is Doom mode. 15 pictures a second in a fight is on purpose (10.4, "HUD in a fight: slim"). One stall of 2.4 to 2.9 s soon after arming is real, happens in 11.x as well, and is **not explained**. The race flight of the same day ran at 52 to 61.
Tested on a PC only: `tools/race-tests` (sim: clock rules; ui: every screen at 720p and 1080p, partial against full drawing, sanitizers; loop: the real tracker reading pictures with our drawing in them, 32 flights, as good as without), `tools/game-tests/aim` (shots against the crosshair), sheet search old against new on emulated ARM, 1600 searches, no difference. **Not on the goggles, not flown.** The recorder changes have never run on goggles either: 12.3 used 11.6's recorder.
Next / needs a pilot: which sheet is which gate is a guess for 82, 86 and 87 (`GATES` in `fr0g_race_ui.c`). After the first race read `race_log.txt` for "not counted". Then find the stall after arming.

## 2026-12-30 19:30 AEDT - Claude - STATUS: done
Changed: this repository is now where Claude and ChatGPT work together (fr0g, 30 Dec 19:18). HANDOFF.md rewritten for 11.6, new HARDWARE.md, new `tools/` (his PC tools, the goggles model, the race tests). `fr0g-ar` source is still 11.6, dd356e5. ChatGPT's 12.1 package is on its own branch, `fr0g-12.1-race`: its source patch applied unchanged, its tests and notes in `tools/race-12.1/`.
Also new today: GOGGLES opens straight on its menu. fr0g HOME has a third light, its own icon and app ID, and reads the lights from a private file.
Tested: the HOME window against pretend lights. 12.1 not reviewed by Claude, only applied and scanned for private details.
Next / needs a pilot: first flight on 11.6. fr0g picks between the race displays of 11.6 and 12.1. Then the race report (HANDOFF part 4).

## 2026-12-26 11:50 AEDT - Claude - STATUS: working
Changed (branch fr0g-ar): 9.2. AG_BOSS (art "FRU4", 7 kinds), lightning() and the Arc gun (guns.py takes other files now, FRG2 has 37 pictures), race_step() and AR/laps.txt through fr0g_note, five more sounds, a new plus in fr0g_reticle.c. art.bin and sounds.bin must go with the program.
Tested: on a PC only, 552 runs with address sanitizer, clean. The sounds have never been heard on the goggles.

## 2026-12-25 20:35 AEDT - Claude - STATUS: working
Changed (branch fr0g-ar): 9.1. Kinds AG_ZOMBIE and AG_IMP (art6.py, under.py: now "FRU3", so art.bin must go with the program). ag_life(), room lines `door` and `stand`. ad_place_flat goes by the part in front of the camera when something is close and big. fr0g_ar_tap.c: nap, pictures not copied while lost.
Tested: on a PC only, 252 runs with address sanitizer, clean.

## 2026-12-25 20:05 AEDT - Claude - STATUS: working
Changed (branch fr0g-ar): 9.0. ram() in ar_game.c: pieces get 74% of the camera's speed (ram_v) plus a push to the side. No wall bounce for monsters with `through`. Guard 32 health.
Tested: on a PC only, four fly-through monsters, both cube sizes, address sanitizer clean.

## 2026-12-25 19:05 AEDT - Claude - STATUS: working
Changed (branch fr0g-ar): 8.9. Crosshair and aim 15% lower (AR_AIM_Y in ar_share.h: HUD, game, and the tracker's mask over the crosshair). New ram words.
Flown (8.8, hdz_0355): no crash, game 60/s. HUD 33 to 49/s, stalls of 100 to 300 ms. Copying the picture is still 3.9 ms, so the two rows at once in ar_green did not help. 4171 full marker searches in 5 minutes.
Next: fewer full searches while lost; skip the copy when nothing will look at it.

## 2026-12-25 18:20 AEDT - Claude - STATUS: working
Changed (branch fr0g-ar): 8.8. Eight guns (GUN[], bolt, harm, draw_shots, draw_new in ar_game.c; pictures from guns.py at the end of art.bin, nine new sounds). Ammo is by kind now (ag_pool). Gun channel: PLACE in fr0g_trigger.c, chosen so that MK5-1's LED rule still gives a fitting flash.
Tested: on a PC only. Every gun fired at a monster and into nothing with the address sanitizer; partial drawing equals full drawing in all game frames.
Next / needs a pilot: fly; the Pocket's wheel.

## 2026-12-25 17:50 AEDT - Claude - STATUS: working
Changed (branch fr0g-ar): 8.7. "gate" and "over" markers, stagger and ram only on those and on boxes (through in ar_game.h), at 35 cm. The visor splash is worked out at the start (it took 0.1 s in flight, hdz_0354's log). ar_green does two rows at once.
Flown (8.6, hdz_0354): glory kills work. Reading in green took the copy from 1.1 to 3.8 ms a picture and the HUD from 42 to 36 a second. 5-1's front LEDs stayed dark through 144 shots: wiring or power.
Tested: on a PC only.
Next / needs a pilot: fly; check 5-1's LED wires; the Pocket's new gun switch.

## 2026-12-25 17:25 AEDT - Claude - STATUS: working
Changed (branch fr0g-ar): 8.6. Stagger at 50% in red, health x1.28, rocket 16 in the middle, double ammo, more drops, ammo on every gun of the bar, guns stepped through with any move of channel 10 (stepped in fr0g_trigger.c), less rocket smoke.
Flown: hdz_0353 was still 8.4 (8.5 was never installed). The roof cube held. Markers 6, 8 and 9 drew nothing: not in that build's room file.
Tested: on a PC only. The stepping against a model of the Pocket, which sends the last light used on channel 10 while the trigger is down: no false steps.
Next / needs a pilot: install and fly. 5-1's LEDs still pick their flash by the trim's place, so with stepping they no longer match the gun.

## 2026-12-25 17:10 AEDT - Claude - STATUS: working
Changed (branch fr0g-ar): 8.5. Double health, stagger, ram kill (ram, ram_step, reels in ar_game.c; fx_splash in ar_fx.c), cubes lock on from two sides (box_together, partners in ar_live.c), markers read in green (ar_green, fr0g_ar_tap.c), "any" markers.
Tested: on a PC only. hdz_0352, the pass round the cube, 1020 pictures: a place in 486 before, 707 with the box fix, 859 with green as well. Ram: straight in, marker lost at the last metre, hovering, passing by; address sanitizer clean. Not measured on the goggles: what the green costs the grab thread (tap.txt says).
Next / needs a pilot: install, fly round the cube, ram one.

## 2026-12-25 16:25 AEDT - Claude - STATUS: working
Changed (branch fr0g-ar): 8.4. A low bar (fr0g_ar_cowl.c, fr0g_ar_bar_art.h) instead of the round panels, eight gun slots, only three of them real. Templates for a cube round a ceiling light.
Tested: on a PC only. Game frames drawn in parts equal the full drawing. Light box in the made-up room: reads by day and by night until the white is about 8 times as bright as lit paper; black that lets 30% through still reads, 60% does not.
Flown (8.3, hdz_0351): the floor box was tracked, but its sheets were upside down on it, so its monster was too. 5-1's front lights never came on, on any setting, while the goggles showed the switch correctly: look at the wiring.
Next / needs a pilot: hang the cube, fly, check 5-1's LEDs on the bench.

## 2026-12-25 12:55 AEDT - Claude - STATUS: working
Changed (branch fr0g-ar): the police HUD is gone (FR0GZERO). New in the room file: "cube" and "box", markers on the sides of a box, one monster under or on it that turns to look at you (ar_share.c, ar_live_walls, look_at_you in ar_game.c).
Tested: on a PC only, with a made-up room and MK5-1's lens, blur and noise, through the real loader, tracker and drawing.
Next / needs a pilot: build a 300 mm cube, hang it, fly round it.

## 2026-12-24 22:20 AEDT - Claude - STATUS: working
Changed (branch fr0g-ar): 8.3. Two round panels (fr0g_ar_cowl.c), sticks always on, red muzzle flash, police HUD (fr0g_police.c), two search levels in the tracker.
Tested: on a PC only. Partial drawing gives the same picture as full drawing in 2400 of 2400 frames, both themes, going in and out of police. Address sanitizer clean. 600,000 random frames of the game without a broken rule. Tracker replay: hdz_0334 2.5% to 39.1% of frames, hdz_0345 and hdz_0347 unchanged.
Next / needs a pilot: install and fly. 5-1's 4.7 is not flashed.

## 2026-12-24 18:45 AEDT - Claude - STATUS: done
Tested: FR0GZERO installed and flew 8.2 (c4e8aa4) with his own radio: "runs good, love it". Released as live-ar/release-8.2 in fr0gOS.
Next / needs a pilot: someone on stock ELRS to try the OSD trigger.

## 2026-12-24 17:35 AEDT - Claude - STATUS: working
Changed (branch fr0g-ar): 8.2. src/core/fr0g_trigger.c now reads the switches' values from Betaflight's "RC channels" OSD item (osd_rcchannels = 8,8,9,9) instead of the OSD profile's name; "Aux value" won't do, Betaflight renews it once a second only. The beeper is out of fr0g_ar_snd.c, the headphone jack stays.
Tested: the trigger on a PC through the real OSD parser, with lost rows, moved and missing numbers, values past 1000 as ELRS sends them, other text and rubbish. 8.1 has been flown: 0 to 3 of 600 pictures missed.
Next / needs a pilot: a quad on stock ELRS to try the trigger with.

## 2026-12-24 - Claude - 8.1: skull, guard, health packs, measured delay
FR0GZERO flew 8.0: "fly's good". Measured on hdz_0343 (3000 pictures): slip 1.9 px (8.0) against 2.4 (7.9), but still 11.6% frozen pictures, and the monsters 1.5 to 1.9 pictures behind the wall. The delay from drawing to screen is 2 or 3 pictures, depending on how the refresh happens to lie.
Changed (branch fr0g-ar): art6.py and art6.inc (SKUL, BOSS), under.py ("FRU2", four kinds), med.py; ar_game.c (leave(), drop_seen, auto swap, LOW HEALTH); ar_share.h (code; magic changed), fr0g_ar_tap.c reads the drawing's number back, the loop in fr0g_ar_show.c copies at a fixed moment, measures the delay and picks the better of two moments. show.txt says "seen after N pictures, n of m missed".
Checked on a PC: game rules with sanitizers; the show loop against a simulated refresh at five phases and drifting: frozen 25% to 0.4% at the worst phase, the delay found right every time. Not flown yet.

## 2026-12-24 - Claude - 8.0: steadier monsters, monsters of any size
FR0GZERO's 7.8 and 7.9 trouble was the goggles' SD card (FAT damaged, read-only), not the builds. Repaired with chkdsk; 7.9 then flew: works, "a bit jittery".
Measured on that recording (hdz_0342, 3900 pictures) and on 7.6's: the monster slips 2.4 px a picture against the wall (median), 21 px in the worst 1%; it stands still in 10% of the pictures, the wall in 1%. The tracker takes 7 ms, but 14 ms for one picture in ten, and the game was drawn whenever it was done. What is drawn answers to the wall's motion of two pictures before, not 3.2.
Changed (branch fr0g-ar): ar_share.h (tick, pic: the camera's clock; magic changed, so both programs must be 8.0), fr0g_ar_tap.c, the loop in fr0g_ar_show.c (one drawing a picture, 10 ms after it at the latest, "wait_ms" in room.txt), ar_steady_next() in ar_steady.c (eight taps, fitted on either flight it does as well on the other), per-monster size (ag_size, mon_scale). show.txt counts the pictures drawn ahead of the tracker.
Checked on a PC: the real show loop fed with that flight, old against new: slip 2.1 to 1.7 px, worst 5% 6.6 to 5.2, off its place 2.8 to 2.0. Full-size monsters pixel for pixel as in 7.9. Not flown yet.

## 2026-12-24 - Claude - 7.9: OSD trigger off by default, black box
FR0GZERO's 7.8 flight: no gun, no monsters. Logs: our recorder ran but was never asked to record; no radio or arming seen; one boot wrote no log lines at all. Read 7.8's changes and its machine code without finding a fault, so 7.9 takes them out of the way (osd_trigger 0) and adds src/core/fr0g_alive.c.

## 2026-12-24 - Claude - 7.8: trigger without our ELRS builds
Asked by FR0GZERO. src/core/fr0g_trigger.c (new) reads Betaflight's OSD PROFILE NAME item from the OSD text (msp_displayport.c, update_osd). AUX VALUE was the first idea, but Betaflight refreshes it once a second. The profile name is drawn afresh on every OSD update, and adjrange function 29 lets a switch pick the profile. Setup: fr0gOS repo, live-ar/STOCK_TRIGGER.md.
Checked on a PC: OSD frames through the real parser in both HD grids, taps, a held middle, link loss, both ways in at once. Not tried on a quad; the delay is unknown.

## 2026-12-24 - Claude - 7.7: burn-off deaths, rocket gibs
FR0GZERO flew 7.6 in both cube sizes: tracking and speed good, liked the wounds, disliked the skull and the cube cloud. Changed (branch fr0g-ar): go_burn/go_burnt in ar_gore.c, BIT_EMBER and the CHUNK lumps in ar_game.c, calmer cubes everywhere, ARS_BURN in sounds.bin (new file needed on the card; art.bin unchanged). Checked: 168 fights on PC with sanitizers and as ARM code, game rules in both sizes, cost model 2.6 / 3.4 ms a picture (7.6: 2.9 / 3.1). Not flown yet.
Also: Live AR 7.2, the last build flown before the voxels, is up as a download in the fr0gOS repo, live-ar/release-7.2.

## 2026-12-24 00:50 AEDT - Claude (Dev chat) - STATUS: working - 7.6 MONSTERS THAT COME APART, TWO SIZES OF CUBES
Asked by FR0GZERO: Doom Eternal style damage with the voxels, sprite and voxels together, a build with big and one with small cubes, the shadow.
Changed (branch fr0g-ar):
- src/ar/ar_gore.c (new): a wound map per monster on a 48 x 48 grid, what is under the skin, eleven pieces per monster. misc/fr0g/art/under.py (new) draws the skulls and the meat and maps the pieces; it appends 9 kB to art.bin ("FRU1"), so nothing is added to the app image.
- src/ar/fr0g_ar_draw.c: finer picture on the front of each cube, light and dark edges on cubes of 4.5 pixels and up, the shadow (AD_SHADE), colours in every light kept between pictures.
- src/ar/ar_game.c: hits, springs, tearing, dying. src/ar/ar_share.c: cubes, shade, skin in room.txt.
- src/core/fr0g_ar_show.c: the shadow is every second screen pixel, so half the wall shows through.
- src/core/fr0g_cab.c, src/ui/ui_porting.c: lvgl_direct(). A bar goes straight to the screen when no visible object lies on top of it (looked up once per HUD picture).
Measured in a model of the goggles' processor (cache simulator, a made-up fight): the game 2.4 ms a picture in 7.4, 2.9 with big and 3.1 with small cubes. HUD 3.6 to 1.9 ms. The flown 7.4 took 2 to 3 times what this model says, so take these as ratios.
Tested on a PC only: 168 fights with sanitizers, every monster whole again to the pixel after it came back, no pixels left behind; the real show loop with a recorded flight; HUD pixels against full redraws, 12 set-ups, no differences; the tracker on a recorded flight with the new monsters painted in: position known 41.1% with and without the shadow.
Next / needs a pilot: try 30 (small cubes) and 31 (big cubes), say which.

## 2026-12-23 23:05 AEDT - Claude (Dev chat) - STATUS: working - 7.5 BLACK SCREEN FIXED, MUZZLE LIGHT ON THE FROG
Flown: 7.4, 13 s on 5-1. DO NOT USE 7.4: the picture went black whenever the game drew something, in all for about 6 of those 13 seconds.
Cause: display channel 0 takes an ARGB1555 or ARGB8888 layer but ignores its alpha, so empty pixels came out black over the HUD and over the grey that the goggles swap for the live picture. Screen tests 26 and 27 ran without a live picture, so they could not show it; the pretend chip in the PC tests honoured alpha. The recorder's picture went black too, and the tracker reads that one: markers lost, monster gone, layer off, markers found, monster beams in, and round again.
Changed (branch fr0g-ar): fr0g_ar_show.c never opens the layer; the game is mixed into the HUD's frame buffer as in 7.3. "layer" in room.txt has no effect any more. The frog: misc/fr0g/pilot/muzzle_faces.py cuts FR0GZERO's sheet into faces.bin (FRF2), ag_light() in ar_game.c gives the brightness from the same times as the gun's flash pictures, pilot_relight() and cab_light() draw it between two HUD pictures.
Measured on the goggles in 7.4 (hud.txt): HUD 36 to 43 pictures a second, 13 to 25 on the ground in 7.2.
If the layer is tried again: fill it with 0x7f7f7f instead of nothing, keep the HUD out from under it, and test over a live picture, looking at the recording.
Tested on a PC: HUD pixels against full redraws with shots, 5 set-ups, 12 000 pictures, no differences; the real show loop with FR0GZERO's flight and sanitizers: nothing drawn in the side bars, no errors; game rules pass.
Next / needs a pilot: install 30, fly.

## 2026-12-23 22:35 AEDT - Claude (Dev chat) - STATUS: working - 7.4 ITS OWN LAYER, VOXELS, ROCKETS
Measured on FR0GZERO's goggles (screen tests 26 and 27): the display chip has two channels, 0 and 2. The overlay is on 2; 0 is free. A 640 x 360 ARGB1555 layer on channel 0, stretched to 1280 x 720, is accepted, 60.0 a second, none late, a swap costs 0.12 ms. FR0GZERO: solid. Note: in 720p the layer info still says 1920 x 1080 for the overlay, but the app writes rows 1280 wide and that is what is shown.
Also found: the two stick boxes were half or more of all HUD drawing; in the air the same sums took 3 to 4 times longer than on the ground (hud.txt), so the two cores are the limit as much as the memory.
Changed (branch fr0g-ar): src/core/fr0g_layer.c (new), fr0g_ar_show.c, ar_game.c, fr0g_ar_draw.c, fr0g_gimbal.c, fr0g_cab.c, fr0g_apex.c, fr0g_hud.c, ui_porting.c (tiles). See the changelog. Quad side: fr0gOS 4.6 for MK5-1, rocket lights; shotgun and minigun lights are the same as in 4.5 in 353 200 compared moments.
Tested on a PC only: HUD pixels against full redraws (7 set-ups, 16 800 pictures, no differences); the layer against the mixed-in way (9 600 pictures, no differences); game rules with sanitizers, all passed; the tracker on hdz_0330, 38.8% tracked, was 38.7%.
Next / needs a pilot: install 28, flash 4.6 on 5-1, print the second marker pack, fly, send hud.txt and show.txt.

## 2026-12-23 21:05 AEDT - Claude (Dev chat) - STATUS: working - 7.3 STEADIER MONSTERS
Flown: 7.2, about 3.5 minutes on 5-1. FR0GZERO: flies well, monsters more jittery.
Measured on the goggles (hud.txt): 7.2 did NOT make the HUD fast. Drawing took 35 ms on the ground with 9% of the screen changed (the old way: 40 ms), 13 to 25 pictures a second; 25 to 47 in the air. The PC estimate missed the cost of reading memory. Main cause on the ground: with live AR on, fr0g_ar_row looked at 960 pixels of every row a dirty area touched, about 1 580 rows a picture for the thin disarmed frame.
Measured in the recording (hdz_0330 against hdz_0324, build 21): monster slips 3.3 px a picture against the wall, was 2.6. Part of that is flying closer (monsters 25% bigger). Looking 60 ms ahead multiplies the reading noise by about 2.7.
Changed (branch fr0g-ar):
- src/ar/ar_steady.c (new): follows the monster's spot between the markers (direction, distance, tilt, roll), one small Kalman filter each, and looks ahead from that. fr0g_ar_show.c aims at a steady moment after the picture was taken, whatever the tracker's workload.
- fr0g_ar_row only handles the stretch that changed.
- ar_stay_in_memory(): both programs lock themselves in memory. hud.txt had single stalls of 350 and 810 ms; loading from a busy card is the suspected cause, not proven.
Tested on a PC: the real show loop fed with FR0GZERO's flight in real time, slip 2.5 to 1.5 px, worst 1% 16 to 7 px, and closer to the right place. HUD pixel comparison: no differences. Game rules pass.
Next / needs a pilot: fly it; pick a look for the monsters (shadow, rounded, both). The Pocket speaker test is still waiting.

## 2026-12-23 19:29 AEDT - Claude (Dev chat) - STATUS: working - 7.2 PERFORMANCE + CRACKED VISOR
Why: FR0GZERO saw the overlay and the stick dots lag. Cause: LVGL ran with full_refresh, so one moving dot redrew and copied the whole screen, and then the HUD slowed itself to 30 a second.
Changed (branch fr0g-ar):
- src/ui/ui_porting.c: while the HUD is up, LVGL direct mode; only changed areas are drawn and copied (lvgl_partial_refresh). Whole copies still happen for the first picture, a resolution change, the screen shift and when live AR starts. No cache sync on partial copies when the screen memory is uncached (fb_cached in fbtools).
- src/core/fr0g_hud.c: draws right after the tick, sets the processor's lowest clock to its highest while the HUD is up, clears SCROLLABLE on the HUD, logs timings to AR/hud.txt.
- src/core/osd.c, src/ui/ui_statusbar.c: no icon reloads or label rewrites on every pass while the HUD is up.
- lib/lvgl: labels keep their italic overhang on partial redraws (lv_label.c, lv_draw_label.c); 96 dirty areas instead of 32.
- src/core/fr0g_apex.c: the Apex gauge recolours only the segments that changed; the propellers' geometry is worked out once. Apex went from 9.5 to 5.8 million instructions a picture, Retro from 4.7 to 2.7 (counted on a PC, 720p, flying).
- CMakeLists.txt: everything built with -mcpu=cortex-a7 -mfpu=neon-vfpv4 for the Goggle 2.
- src/core/fr0g_note.c: SD card log lines are written on their own thread.
- Cracked visor after a hit (src/ar/ar_fx.c, ar_game.c).
Tested on a PC only: the real screen code against a pretend screen, old way and new way, 7 set-ups of 4,800 pictures (both themes, 720p and 1080p, screen shift, live AR drawing, crash, reports, resolution changes): every pixel the same. 15% of the pixels copied at 720p, 14% at 1080p. Game rules and memory checks pass with the cracks in.
Next / needs a pilot: put it on the goggles and fly; hud.txt then has the real numbers, with a few pictures drawn the old way to compare.

## 2026-12-23 18:20 AEDT - Claude (Dev chat) - STATUS: working - 7.1 THEME MENU
Changed (branch fr0g-ar): a theme menu for the start-up screen (new src/core/fr0g_menu.c).
- The start-up screen says how to open it: throttle down, hold the right stick right for a second.
- Two choices and nothing else: right stick left = Apex (the black bars), right = Retro (the pixel cabinet, still the default; it used to be called Arcade).
- The bars change as you pick. Let go for three seconds and it closes. The pick is kept on the card in fr0g/theme.ini.
- It only opens between a quad starting up and its first arming, and arming shuts it. It reads the sticks and sends nothing.
- That stick position has no Betaflight command, and HDZero's transmitter ignores it unless its own menu is open.
Tested on a PC only: 42 rule checks (every stick position on a 7-step grid, 23 Betaflight and HDZero commands, two million random steps, sanitizers), and the HUD simulator: switching gives the same bars as starting in that theme, apart from traces of stick movement.
Dropped at FR0GZERO's request: the desktop racing demo. It was never in this repo.
Next / needs a pilot: put it on the goggles. It has not run on them yet.

## 2026-12-23 13:20 AEDT - Claude (Dev chat) - STATUS: working - LIVE AR 2.0
Changed (branch fr0g-ar): the release build.
- Monsters beam in (green light, white-hot outline, then the body from the feet up), burn away to nothing when dead, and thin out when the camera loses its place (new src/ar/ar_fx.c).
- They throw fireballs at where the quad is: dodge (+50), shoot down (+25) or lose 20 health. 0 health = a new run. `fireballs 0` in the room file turns it off.
- New rules: a run starts with the shotgun only. Kill 2, 3 or 4 drops the chaingun with 200 bullets. After that, drops are half shells, half bullets. The weapon trim only counts when it is moved.
- New ammo and health panels in the HUD's style, chaingun / shells / ammo box pickups with a breathing rim (Freedoom art).
- The frog plays along: gritted teeth while shooting, a grin for a kill, beaming for ammo, seeing stars after a hit. The faces are made from FR0GZERO's own frames (misc/fr0g/pilot/make_faces.py) and live on the card as faces.bin.
- When only one sheet of a wall can be read, the tracker looks for its partner where it must be.
- Screen hand-over is now really skipped on the Goggle 2 (it reads back at 111 MB/s; the limit was 100, now 300).
Measured on the goggles with the build before: 1.3 to 4.4 ms a picture (was 8 to 12), tracker 5.7 ms, 11 of 7098 pictures skipped, monsters trail the wall by about 5 ms.
Tested on a PC only: replaying that flight, monster shown in 95% of the pictures with a readable marker (was 91%). 60 scripted runs of the new rules, the screen test and the sanitizers pass.
Next / needs a pilot: fly it. It has not run on the goggles yet.

## 2026-12-23 12:50 AEDT - Claude (Dev chat) - STATUS: working
Changed (branch fr0g-ar): all sheets of a wall are solved together from one picture (ar_wall_fit), which also works out where each one hangs and puts a wrong lock right at once. Before, the tracker could lock on one sheet with the wrong tilt and then ignore the others in plain view. Screen hand-over is skipped when the screen memory is not cached (measured at start, written to show.txt). The HUD's screen copy lets waiting monsters go first. Tracker and drawing threads run ahead of the menus. lead_ms 45. Room file: pairs 4+5 and 6+7 are now two monsters.
Measured on the goggles with the build before: 8 to 12 ms a picture with a monster close by (was 15 to 22), of which 4 to 5 ms was the hand-over. Monsters trail the wall by 7 to 13 ms (was 25 to 35).
Tested on a PC, replaying that flight: monster shown in 99% of the pictures with a readable marker (was 70%), worst marker typically 1.1 px off (was 84). Same processor time. The scripted fight, the screen test and the sanitizers pass.
Next / needs a pilot: fly it.

## 2026-12-23 11:45 AEDT - Claude (Dev chat) - STATUS: working
Changed (branch fr0g-ar): drawing only the filled part of each monster, no hidden back layers, solid stretches copied instead of painted pixel by pixel, and one screen hand-over a picture instead of three or four (each costs the goggles 2 ms whatever its size). lead_ms 40 (was 25). show.txt now splits the time into draw, copy and hand over.
Measured on the goggles with the build before: tracker 7.4 ms a picture (13.6 before that), drawing still 15 to 22 ms with a monster close by. In that recording monsters trail the wall by about 25 to 35 ms.
Tested on a PC only: half the drawing time, half the pixels touched, no pixels left behind over 6000 pictures. The scripted fight and the screen test pass.
Next / needs a pilot: fly it, then read the new timings and the lag again.

## 2026-12-23 10:42 AEDT - Claude (Dev chat) - STATUS: working
Changed (branch fr0g-ar): FR0GZERO's idea, several markers round one monster: `ring <monster> <width> <height> <markers>` in the room file, two or four 170 mm markers. The tracker learns where hand-hung sheets really are. Single `wall` markers still work, both can be used together. Looks for markers in every picture while lost. Skips corner following while there is nothing to follow. Halving the picture uses NEON. A strip at the bottom is masked: with the camera level the prop guards show there. Idle monsters hold one picture, no bobbing, no lunges. Ammo pickup 0.5 m (was 0.9), and it hangs still at half the monster's height.
Tested on a PC only: monsters 9.3 pictures after the marker on FR0GZERO's level-camera flight (17.5 in the build he flew). Simulated flights: four markers show the monster 98% of the time against 87% for one, size error 0.4% against 1.6%. Four small 80 mm markers are worse than one big one (57%). Idle monsters: 0 pixels change in 10 s with the camera still. The scripted fight and the screen test pass.
Next / needs a pilot: fly it.

## 2026-12-23 10:00 AEDT - Claude (Dev chat) - STATUS: working
Changed (branch fr0g-ar): from two flown recordings with the markers spread out. Monsters hang lower and tight to the wall: from below they covered their own marker (read only 48% of the time). Lighter drawing (it took 15 to 25 ms a picture near a monster). A place that isn't sure yet is looked at in every picture, so the monster shows sooner.
Tested: the build before this flew twice on the goggles. This one on a PC: marker covered in 0 of 4900 views (was 1914), drawing 2.4x lighter, monsters 13 frames after the marker on the second flight (was 20). The scripted fight passes.
Next / needs a pilot: fly it.

## 2026-12-23 09:20 AEDT - Claude (Dev chat) - STATUS: working
Changed (branch fr0g-ar): ammo. The shotgun has 4 shells; a new minigun starts with 50 bullets and fires 10 a second after spinning up. The radio's channel 10 picks the gun (MK5-1's right trim: up shotgun, left minigun, right kept for a third). Kills drop shells or 50 bullets; fly within 0.9 m to pick them up, the picture glows and says what you got. Out of both with nothing left to find ends the run; the trigger starts a new one. Two floating monsters replace the three hand-drawn ones (room for them in the app partition); minigun and pick-ups from Freedoom (BSD). More blood. "wall" lines in the room file: every marker is its own little world with a monster under it, so markers can go anywhere unmeasured; only the wall in view is played. The monsters' pictures are in AR/art.bin on the card (the app partition is full; generator misc/fr0g/art/art5.py). Needs HDZGOGGLE, record, art.bin and sounds.bin from the same build.
Tested: on a PC only. A scripted fight checks every rule under the address and undefined-behaviour sanitizers. Replayed over a flown recording with the drawings fed back to the tracker: position known 3425 of 5700 frames, against 3439 with nothing drawn.
Next / needs a pilot: props-off run with the markers spread out; MK5-1 4.5 for LEDs that strobe with the minigun.

## 2026-12-22 23:20 AEDT - Claude - STATUS: working
Changed (branch fr0g-ar): only the changed bands of the screen are handed over each refresh; stopping the DVR also cancels a queued start (cancel-pending.patch from the handoff); harder beeper shot, shorter deaths. Rooms can use several markers at once: private room files stay off this repo.
Tested: on a PC. A stand-in screen fed only the handed-over bands never went stale. The 5ba10e3 build flew on the goggles.
Next / needs a pilot: run it; tell whether DVR stop now sticks.

## 2026-12-22 22:55 AEDT - Claude - STATUS: working
Changed (branch fr0g-ar): "flat 1" in the room file lays monsters against the wall, turning with it, with some thickness. Gun greys kept clear of the screen's see-through grey (it had holes), blood 30% bigger.
Tested: on a PC only: rendered from several angles, shots land at up to 65 degrees, no see-through greys left through a whole shot and reload. On a flown recording monsters show 992 of 1440 frames (was 860).
Next / needs a pilot: run it; record the four markers.

## 2026-12-22 22:25 AEDT - Claude - STATUS: working
Changed (branch fr0g-ar): game sounds on the goggles' own beeper (one note, so short pulse patterns), and the recordings out of the headphone jack (shot, rack, hit, hurt, two deaths; Freedoom, BSD), at about a third of full level; the DAC path is switched on only while the game runs. Monsters stay up longer when the marker blurs or leaves the picture (1.5 s instead of 0.5), and prediction is steadier.
Tested: on a PC over a real moving recording - on screen 969 of 1681 frames (was 790), worst frame-to-frame shake 9.6 px (was 16.8). Sound mixed on a PC only, not yet heard on the goggles.
Next / needs a pilot: props-off run, recording all four markers so they can be measured.

## 2026-12-22 22:00 AEDT - Claude - STATUS: working
Changed (branch fr0g-ar): the gun stays away until a monster shows, comes up, and goes down 1.5 s after it has gone. Shotgun with its own reload timing, ten pellets with marks where they land, a centipede with two deaths. Monster and shotgun pictures are from Freedoom (BSD), licence and credits in misc/fr0g/art; shell, smoke and hit marks are ours.
Tested: on a PC over real recordings. The build before this one ran on the goggles, trigger included.
Next / needs a pilot: props-off run.

## 2026-12-22 21:26 AEDT - Claude - STATUS: working
Changed (branch fr0g-ar): monsters seen live on the goggles. New: the Wickling, one at a time beside the marker; the Croaker pump gun; faster close-up drawing; marker searches at most every second frame. Original art, generator in misc/fr0g/art.
Tested: drawing and shooting on a PC over real recordings only. The previous build ran on the goggles.
Next / needs a pilot: props-off run of this build. FR0GZERO approved uploads of game builds to this branch.

## 2026-12-22 20:47 AEDT - Claude - STATUS: working
Changed (branch fr0g-ar): first runs on real goggles. Fixed: recorder crash (the driver's mStride[0] is the plane size, not the row length), stock recorder ignoring an early quit, missing libawmd.so, tracker masking out most of the picture, and monsters hidden by the HUD (its empty colour is 0x7f7f7f, not 0).
Tested: on the goggles, props off - camera frames at a steady 60 fps with none dropped, marker read on 1071 of 1075 frames. The drawing fix has only run on a PC.
Next / needs a pilot: props-off run of the new HDZGOGGLE. Nobody flies it yet.

## 2026-12-22 13:00 AEDT - Claude - STATUS: done
Changed: fr0gOS 7.0 (5e4701c). The Arcade cabinet is the standard HUD on every quad, with the current pilot, crosshair, LAND NOW, link rows, VTX line and quad name. Fixed the crosshair's voltage sticking about 95 mV high (6.9s to 6.9u). Added this log and HANDOFF.md.
Tested: strict compile, CI, simulator at 720p and 1080p, HDZero and analog. Not flown.
Next / needs a pilot: fly 7.0; confirm the 6-1 battery scale.
Note for ChatGPT: your 22 Dec handoff describes fr0gOS as ending at r40. That is the older on-quad OSD in `fr0gzero/frogos`. The current HUD is this repo, version 7.0.
