# fr0gOS 12.1  /  Apex Race

**Private Goggle 2 bench candidate.** Built from your 11.6 build 91 source. The existing installation has been left in place. This build has passed software tests. Physical timing, video and recovery still need a bench check.

[See all six race frames](preview/index.html) · [Print the new sheet](Start-confirmation-88-A4.pdf) · [Read the test results](EVIDENCE.md)

## Set up the start

**The default uses 80 and 88.** Your current 80 marks the start line. Leave 81 at the finish and keep JEDDA on 83. Print just one copy of 88. The tags are AprilTag 36h11 markers.

1. Print on A4 at **100% / actual size**. Measure the black square across its outside edges. It should be 190 mm on each side. Mount it flat and centred on a white backing at least 240 mm wide. Keep the surrounding white space clear.
2. Face both sheets towards the approaching camera. Put **88 exactly 1.00 m past 80**, measured along the flight path. Keep both sheets upright and parallel. Put 88 to either side of the opening, preferably opposite 80 so the camera can see it beyond the start. Keep both out of the flight path. A second sheet level with 80 cannot provide the same depth check.
3. Select **RACE → START GATE → 80 + 88  1 M**. For a larger setback use **1.5 M** and measure 1.50 m. The file option accepts a custom distance of 0.60 to 2.50 metres in `AR/start_gate.txt`, for example `confirm 88 1.25`. Restart after changing the file. A missing or invalid file under that option blocks starts and shows CHECK 88.
4. The clock stays at zero until armed and a pass is confirmed. **NEED 88** means the camera sees 80 but lacks a recent second reading. **READY 88** indicates both markers have been read. **RACING** means the clock has started. Hold the 88 sheet in view through the line. If evidence is missing, the paired mode skips the start. No automatic downgrade to one sheet.

The start is timed when the camera moves from more than one metre away from 88 to less than one metre away, with the 1 m option. The software checks several readings on either side and interpolates the crossing. Setting the wrong spacing, tilting a sheet, poor light or losing sight of 88 can shift or prevent the time. Position matters more than adding extra copies.

**One-sheet fallback** — select **80 ESTIMATE** to keep riding the old course without 88. A close approach followed by a hidden turn can still look like a crossing. This mode leaves 88 available as a normal checkpoint. Checkpoints and the finish still use single-marker timing in both modes.

## In the goggles

- The right Apex sidebar has the running clock, NEXT, SPLIT, LAST, BEST and the race log. NEXT shows a readable gate name or the next gate from course history. SPLIT can show a signed comparison against a known course.
- Only the split or finish time appears over the video, in small outlined white digits at bottom centre. No plate, GO banner, approaching message, flag or leaderboard. Race mode also suppresses trick, celebration and session report takeovers. The existing reticle and flight warnings remain.
- **RACE → TIME POPUP** offers 0.8, 1.2 or 2 seconds. The fresh default is 1.2 seconds. Prior saved preferences may select another duration. **RACE → BEST TIMES** holds course history.
- Up to 16 checkpoint orders have separate records. A new confirmed start starts a new attempt. Disarming cancels an unfinished run. Scores stay in `AR/tracks.txt`. Existing results remain in place, so older personal bests may have been timed differently.

## Bench installation and return to 11.6

1. Extract the entire ZIP. Open [BENCH.cmd](BENCH.cmd) and type **check** for offline file validation. This private launcher uses PowerShell 7 and your existing verified pair in `D:\Downloads\AR_card_fix\build91`. It uses your existing local connection settings and previously trusted host. No credentials are in the bundle.
2. Use a spare copy of your complete working 11.6 Goggle 2 card. Keep the original untouched. Leave the quad off, the recorder idle and the goggles on stable power. Close other updaters, transfers and power-control jobs. The launcher checks the model, card layout, status, free space and the existing application pair.
3. **1** stages and verifies both 12.1 programs. **5** returns the pair to build 91. Both commands write to the SD card. The updater backs up the application, recorder, room, walls, tracks and settings when present in `AR/before-lab-<run>`. It leaves the room, content packs and radio files in place. It makes no internal flash changes.
4. Wait for a successful result before cycling power. The launcher checks the new boot and running version. For an interrupted update, inspect `AR/lab-<run>/result` and the backup. After writes have stopped, power down before using the untouched card. Always recover the two applications together.
5. Check the menus, both eyepieces, video, recording and playback first. Keep props off and use cooling and the correct antenna for powered checks. Follow the [manufacturer's VTX guidance](https://docs.hd-zero.com/vtx-installation). Check 4-1 and 6-1 on analog, 5-1 on digital and the source transitions. Verify the clock stays idle while disarmed. Check activation with a controlled, non-flying setup before relying on it. Stop if picture, controls or temperature regress.
6. With the quad off and recording closed, **4** collects logs into `AR_results/logs.txt`. **2** resumes video copies. **3** collects both. Keep private logs and recordings local. Use 12.1 for guarded video transfers.

## Elsewhere in this build

[Flight lab](digital/index.html) reads local timing and radio reports. [Hardware notes](HARDWARE.md) cover the aircraft, Pocket, video path, displays and measurement gaps. The [reception study](reception/RECEPTION.md) describes the 5-1 interference evidence. The app and recorder include marker-search acceleration, overlay shutdown under settings, recorder checks and link monitoring. The over-the-air codec, RF hardware, Betaflight, EdgeTX and ELRS firmware are unchanged.

The optional [Pocket tool](pocket/SCRIPTS/TOOLS/fr0g.lua) observes CH10 and telemetry. The [LED mapping](quad/led_binding.h) is an isolated helper for the two repeated dial selections. It has no connection to a physical output in this package. Neither the goggle LED concern nor the aircraft LED behaviour has been physically resolved here.

