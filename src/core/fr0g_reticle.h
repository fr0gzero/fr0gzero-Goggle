#pragma once
// 6.9b: the centre dot. A small dot in the middle of the picture, the CELL readout's colour, with a soft dark
// halo so it reads on any background. It pops in on arm and dims when disarmed; otherwise it is steady - no
// swell, no pulse, and its colour only moves after the CELL colour has held 1.5 s. Drawn per pixel with true alpha (no dark jaggy rim).
#include "lvgl/lvgl.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool show;       // hidden before the first telemetry
    bool armed;
    lv_color_t col;  // the CELL readout's colour
    float cell;      // live cell voltage, 0 = unknown
} ret_in_t;

lv_obj_t *ret_create(lv_obj_t *parent, int cx, int cy, float s);
void ret_tick(lv_obj_t *o, uint32_t ms, const ret_in_t *in);
