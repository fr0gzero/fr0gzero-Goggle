# The battery crosshair

`python3 -I kit/agent-kit/apply.py --target goggle battery-crosshair`

A crosshair in the middle of the screen that is also a battery gauge: its arms get shorter and change colour as the cell voltage drops, and it opens up when the voltage sags under throttle. One self-contained widget for LVGL 8: `src/core/fr0g_reticle.c` and `.h`. No hooks, no tracker, no sheets, no recording.

**Adding it draws nothing by itself.** Your code creates it and feeds it a voltage.

```c
lv_obj_t *ret_create(lv_obj_t *parent, int cx, int cy, float scale);     // once
void ret_tick(lv_obj_t *obj, uint32_t ms, const ret_in_t *in);           // every frame or so
// ret_in_t: bool show; bool armed; float cell;   -- cell = volts per cell
```

## Which voltage?

HDZero's firmware knows the **goggles'** battery. It does not have the **quad's** voltage as a number: you would have to get that yourself (from the flight controller's OSD text, or telemetry) and nothing here does that for you.

This example uses the goggles' own pack. It compiles on HDZero `2005740`. Save it as `src/core/my_cross.c` and call `my_cross_start()` once, just before the main loop in `src/core/main.c`.

```c
// Example: the fr0gOS battery crosshair on stock HDZero firmware, fed with the goggles' own pack voltage.
#include <pthread.h>

#include <lvgl/lvgl.h>

#include "core/app_state.h"
#include "core/battery.h"
#include "core/fr0g_reticle.h"
#include "util/time.h"

extern pthread_mutex_t lvgl_mutex;

static void my_cross_tick(lv_timer_t *t) {
    const ret_in_t in = {.show = g_app_state == APP_STATE_VIDEO, .armed = true, .cell = battery_get_millivolts(true) / 1000.0f};
    ret_tick((lv_obj_t *)t->user_data, time_ms(), &in);
}

void my_cross_start(void) { // once, after LVGL is up
    pthread_mutex_lock(&lvgl_mutex);
    const int w = lv_disp_get_hor_res(NULL), h = lv_disp_get_ver_res(NULL);
    lv_timer_create(my_cross_tick, 16, ret_create(lv_layer_top(), w / 2, h / 2, w > 1500 ? 1.5f : 1.0f));
    pthread_mutex_unlock(&lvgl_mutex);
}
```

`cell` of 0 (or an impossible value) shows a `?`. `armed = false` shows a dim dot only. `ret_tick_power()` also takes remaining capacity, sag, the reading's age and throttle, if you have them.

## Build, check, remove

`kit/agent-kit/build.sh goggle card --stock 9.5.1` (on its own, the card gets `develop.sh`, `HDZGOGGLE` and `AR/built_for.txt`; the goggles' own recorder is left alone). Then back up, ask and copy as in [AGENT_INSTALL.md](../../AGENT_INSTALL.md). Check: it appears in the middle of the live picture. Remove: from the card, `develop.sh`, `HDZGOGGLE`, `AR`, `kit_log.txt`; from the source, your two lines, your file, and `apply.py --remove`.

## Tested and not tested

The widget and the example compile. The widget is part of full fr0gOS, fed by fr0g's Betaflight data, and has been on his goggles for many versions. **This example has never run on goggles.**

## Licence

MIT ([LICENSE](../../LICENSE)).
