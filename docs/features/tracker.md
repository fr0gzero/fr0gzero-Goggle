# The marker tracker

`python3 -I kit/agent-kit/apply.py --target goggle tracker`

For your own idea: the goggles find printed markers in the camera's picture and tell your code where the camera is. Race mode and the monsters are both built on it.

## What you get

- The goggle **recorder** takes a second copy of each camera picture while it records, finds AprilTag 36h11 markers in it, and follows corners in the room in between.
- The **goggle program** reads the result from a small shared file in RAM, `/tmp/fr0g_ar.shm` (`struct ar_share` in `src/ar/ar_share.h`).
- Nothing is drawn. The live picture is not touched or delayed.

## What it needs

- **DVR recording running**. No recording, no tracking.
- A picture of at least 1120 x 720 at the recorder: a 720p or 540p camera mode. In 1080p modes it would read the wrong part of the picture: don't expect anything.
- A lens line in `AR/room.txt` for the camera (the one shipped is the HDZero Nano 90 V2).

## Reading it

This example compiles with the kit on HDZero `2005740`. It asks for "every sheet on its own" and writes where the camera is to `AR/my_log.txt`. Save it as `src/core/my_reader.c` and call `my_reader_start()` once, just before the main loop in `src/core/main.c`.

```c
// Example: read the marker tracker from your own code. Writes where the camera is, by each printed sheet, to AR/my_log.txt.
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

#include "ar/ar_share.h"

static void *my_reader(void *arg) {
    ar_share *sh = ar_share_open();
    (void)arg;
    if (!sh)
        return NULL;
    sh->race = 1, sh->off = 0, sh->analog = 0, sh->quad[0] = 0; // "every printed sheet is a target of its own"
    __sync_synchronize();
    sh->quad_seq++; // tells the tracker (in the recorder) that the three above changed
    uint32_t seen = sh->seq;
    uint64_t said = 0;
    for (;; usleep(2000)) {
        const uint32_t q = sh->seq; // odd while the tracker is writing
        if ((q & 1) || q == seen)
            continue;
        __sync_synchronize();
        const ar_motion m = sh->motion;
        const int id = sh->valid && sh->tags ? (int)sh->rid : -1; // the number printed on the sheet
        __sync_synchronize();
        if (sh->seq != q)
            continue; // it changed while we read
        seen = q;
        const uint64_t now = ar_now_us();
        if (id < 0 || now - m.t > 150000 || now - said < 500000)
            continue;
        // x_cam = R * X_sheet + t. So the camera, as seen from the sheet's middle, is -R' t. Metres with "unit 1" in room.txt
        const float *R = m.p.R, *t = m.p.t;
        const float x = -(R[0] * t[0] + R[3] * t[1] + R[6] * t[2]);
        const float y = -(R[1] * t[0] + R[4] * t[1] + R[7] * t[2]);
        const float z = -(R[2] * t[0] + R[5] * t[1] + R[8] * t[2]); // how far in front of the sheet
        FILE *f = fopen(AR_DIR "/my_log.txt", "a");
        if (f) {
            fprintf(f, "sheet %d: %.2f %.2f %.2f m\n", id, (double)x, (double)y, (double)z);
            fclose(f);
        }
        said = now;
    }
    return NULL;
}

void my_reader_start(void) { // once, from main() before the main loop
    pthread_t t;
    if (!pthread_create(&t, NULL, my_reader, NULL))
        pthread_detach(t);
}
```

The fields you are likely to want:

| Field | Meaning |
|---|---|
| `seq` | odd while being written. Read it before and after |
| `valid`, `tags` | a position exists; markers read in the newest picture |
| `motion.p` | `R[9]`, `t[3]`: `x_cam = R * X_world + t`. `motion` also has turn and move rates, `motion.t` the time in microseconds (`ar_now_us()`) |
| `rid` | with `race = 1`: the number on the sheet the position is by |
| `wall` | with `wall` lines in `room.txt`: which marker the position is for |
| `tick`, `pic` | when the newest picture came in; which one the reading is from |

With `race = 1` every unused number is a target (80 to 89 first) and **each sheet must be 190 mm**. Without it, list your markers in `room.txt`, one `wall <number> maw floor <metres>` line each, set `marker_mm`, and each sheet is its own little world.

To draw something from the reading, predict to the moment it will be seen (`fr0g_ar_pose.h`). **Don't delay the live picture to match your drawing.**

## Files

`src/ar/`: `ar_live.*` (one picture in, one position out), `ar_tags.*` and `ar_sheet.*` (markers), `fr0g_ar_pose.*` (corners and position), `ar_share.*` (room file and shared memory), `ar_slide.*`, `ar_steady.*`, `ar_codes.inc`.
`src/record/`: `fr0g_ar_tap.*` (takes the pictures), `fr0g_g2d.*` (the chip's 2D engine).
`src/core/`: `fr0g_note.*`, `fr0g_kit.*` and a few headers.

## Hooks into stock firmware

| File | Where | What goes there |
|---|---|---|
| `CMakeLists.txt` | before `add_executable`, record source list | include `kit.cmake` |
| `src/record/main.c` | `main()` | `ar_stay_in_memory()` |
| `src/record/main.c` | end of `record_start()` | `ar_tap_start(viDev, viChn)` |
| `src/record/main.c` | start of `record_stop()` | `ar_tap_stop()` |
| `src/core/main.c`, `msp_displayport.c`, `elrs.c` | | the kit's glue (`kit_start`, `kit_osd_row`, `kit_rec_switch`); idle without race or monsters |

## On the SD card

`develop.sh`, `HDZGOGGLE`, `AR/record`, `AR/swap.sh`, `AR/libawmd.so`, `AR/room.txt`, `AR/built_for.txt`, `AR/licences/`. `swap.sh` asks the stock recorder to quit and starts ours from the card; a restart without the card brings the stock one back.

## Build, check, remove

`kit/agent-kit/build.sh goggle card --stock 9.5.1`, then [AGENT_INSTALL.md](../../AGENT_INSTALL.md). Check: `AR/swap_log.txt` ends `RESULT: GAME READY`; record for a while with a sheet in view; stop; `AR/tap.txt` shows the frames, timings and markers. Remove: delete `develop.sh`, `HDZGOGGLE`, `AR`, `kit_log.txt`; `apply.py --remove`.

## Tested and not tested

The single-feature build and the example compile; **neither has run on goggles**. The tracker itself runs inside full fr0gOS on a Goggle 2, where fr0g has flown it, and on a computer (`tools/race-tests/`).

## Licences

MIT ([LICENSE](../../LICENSE)). The marker code table is from [AprilTag](https://github.com/AprilRobotics/apriltag), BSD 2-Clause (`agent-kit/licences/APRILTAG_LICENCE.txt`).
