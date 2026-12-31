# Race mode

`python3 -I kit/agent-kit/apply.py --target goggle race`

Printed sheets are your gates. Hang them up, fly, and the goggles time you.

## What you get

- A thin red line round the gate that counts next, with its name.
- A clock while a race is on, and one split per part of the course at the left, compared with the fastest you ever flew that part: purple is faster, yellow is slower.
- Checkpoints in **any order**. Every order is a track of its own with its own top five. 16 tracks are kept, up to 12 checkpoints each.
- A race report after you land: the order you flew, every part, the total, the record.
- Gate names of your own, up to 13 letters. A tick at every gate (can be switched off).
- Times stay on the card in `AR/tracks.txt`. Why a gate did not count is in `AR/race_log.txt`.
- For a few seconds after each start, and with the report, the top of the screen says `ALL CODE FREE ON GITHUB`, `github.com/fr0gzero` and `TELL YOUR AI AGENT TO ADD IT TO YOUR GOGGLE FIRMWARE`, so recordings carry it. It is `draw_cta()` in `src/core/fr0g_race_ui.c`.

**The rules:** fly through the start (sheet 80) and the clock runs. Fly through checkpoints in any order. The finish (81) ends the run. A gate counts when you pass the plane its sheet hangs in, no more than 1.4 m to the side, so hang each sheet **beside** the hole you fly through. Hovering in front of it, or turning away, is not passing. Through the start again mid-run starts over.

## What it needs

- The kit's [marker tracker](tracker.md) (added automatically) and therefore **DVR recording running**.
- An [armed signal](../armed-signal.md).
- A camera in a 720p or 540p mode. The `lens` line that ships is for the HDZero Nano 90 V2.

Nothing is needed from the monsters.

## Files

| Part | Files (`src/`) |
|---|---|
| Race clock and tracks, plain C | `ar/ar_race.c`, `ar/ar_race.h` |
| Screens and report | `core/fr0g_race_ui.c/.h`, `core/fr0g_brush.inc`, `core/fr0g_circuit.inc`, `core/fr0g_report.h` |
| Fonts | `fonts/fr0g_tb_*.c`, `fonts/fr0g_tbi_*.c` |
| Glue to stock firmware | `core/fr0g_kit.c/.h` (from `agent-kit/files/`) |
| Tracker | see [tracker](tracker.md) |

Main functions: `race_create()` and `race_draw()` draw; `fr0g_race_look()`, `fr0g_race_aim()` and `fr0g_race_step()` are fed by the tracker; `rc_see()` and `rc_step()` decide what counts.

## Hooks into stock firmware

All in `agent-kit/hooks.patch`, each inside `#if KIT` or `#if KIT_TRACKER`. Race mode adds no hooks of its own.

| File | Where | What goes there |
|---|---|---|
| `CMakeLists.txt` | before `add_executable`, and the record source list | include `kit.cmake`, add its sources |
| `src/core/main.c` | just before the main loop | `kit_start()` |
| `src/core/msp_displayport.c` | top of `update_osd()` | `kit_osd_row()`: armed state from the OSD |
| `src/core/elrs.c` | `msp_process_packet()`, `case MSP_SET_REC_STATE` | `kit_rec_switch()`: armed state from the radio's switch |
| `src/record/main.c` | `main()`, `record_start()`, `record_stop()` | start and stop the tracker with the recording |

## On the SD card

`develop.sh`, `HDZGOGGLE`, and in `AR/`: `record`, `swap.sh`, `libawmd.so`, `room.txt`, `built_for.txt`, `licences/`.

## Settings (`AR/room.txt`)

| Line | Meaning |
|---|---|
| `lens ...` | the camera's lens numbers. Keep at least this and one `wall` line, or nothing is loaded |
| `marker_mm 190` | size of the sheets in the `wall` lines. Race gates are always 190 mm |
| `name 82 HAIRPIN` | what a gate is called |
| `armed auto` | where "armed" comes from: [armed signal](../armed-signal.md) |
| `kit_beep 1` | tick at every gate, 0 to silence |
| `kit_mode race` | only in a build with the monsters too: pick race. Restart the goggles |

In a build with the monsters as well, race mode also needs the monsters' files (`art.bin`) on the card, because the game's thread feeds the race clock.

## The sheets

```sh
python3 -m venv sheets && sheets/bin/pip install reportlab
sheets/bin/python kit/agent-kit/gate_sheets.py gates.pdf 80 81 82 83 84
```

80 is the start, 81 the finish, **82 to 89 are checkpoints**. (Unused numbers below 50 work too. 90 to 99 are not looked for.) Print at 100%, on matt paper, and measure: the black square must be 190 mm (race mode always assumes that size, whatever `marker_mm` says). Hang them flat and upright, facing the pilot, beside the gap, **never on glass or anywhere a miss would hurt someone or something**.

## Build

```sh
kit/agent-kit/build.sh goggle card --stock 9.5.1
```

Then back up, ask, copy and roll back as in [AGENT_INSTALL.md](../../AGENT_INSTALL.md).

## Check it works

1. Bench, props off, goggles and quad on: set `armed always` in `room.txt`, start recording, and hold sheet 80 a metre or two in front of the camera. A red line should draw round it, with `PASS THE START GATE TO START THE RACE`.
2. Set `armed` back, and test your arm signal as in [armed signal](../armed-signal.md).
3. Stop recording and read `AR/tap.txt`: `room file loaded`, and frames tracked.
4. Then fly, somewhere safe and allowed. After the flight read `AR/race_log.txt`.

## Remove

Card: delete `develop.sh`, `HDZGOGGLE`, `AR`, `kit_log.txt` (your times are in `AR/tracks.txt`: copy it first). Source: `apply.py --target goggle --remove`.

## Tested and not tested

| | |
|---|---|
| Single-feature build | compiles on clean HDZero `2005740` (Goggle 2, BoxPro, Goggle) and `2eae009` (Goggle 2). **Never run on goggles** |
| Race logic and screens | on a computer: `tools/race-tests/` in this repository |
| In full fr0gOS | fr0g has flown race mode (11.5) and said it works. The newest screens (13.x) had not had a race flown when last logged |
| Armed by radio switch or OSD text | logic only, on a computer. New with the kit |
| Other cameras, analog | untested |

## Credits and licences

MIT ([LICENSE](../../LICENSE)). Fonts: Titillium Web, SIL Open Font License 1.1 (`misc/fr0g/apexfonts/OFL.txt`). Marker patterns: AprilTag 36h11, BSD 2-Clause (`agent-kit/licences/APRILTAG_LICENCE.txt`).
