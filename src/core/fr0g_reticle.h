#pragma once
// 6.9h: the centre dot - a battery gauge you can read without thinking. Five clear steps on the live cell, each
// its own shape, colour and size, so 3.5 / 3.4 / 3.3 / 3.2 can't be confused:
//   above 3.50 V  small white dot
//   3.50-3.40 V   yellow diamond
//   3.40-3.30 V   orange triangle
//   3.30-3.20 V   big red triangle
//   under 3.20 V  a glowing red skull
// It snaps between steps in ~120 ms both ways and drops straight back to the dot when the voltage recovers.
// Dark halo for contrast on any background; the skull glows. Drawn per pixel with true alpha.
#include "lvgl/lvgl.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool show;    // hidden before the first telemetry
    bool armed;
    float cell;   // live cell voltage, 0 = unknown
} ret_in_t;

lv_obj_t *ret_create(lv_obj_t *parent, int cx, int cy, float s);
void ret_tick(lv_obj_t *o, uint32_t ms, const ret_in_t *in);
