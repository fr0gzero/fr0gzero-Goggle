#pragma once
// 6.9b: the centre dot. A small dot in the middle of the picture, the CELL readout's colour, with a soft dark
// halo so it reads on any background. It moves a little: it pops in on arm, dims when disarmed, swells slightly
// with battery sag under load (settling back as the cell recovers), and gives a single small pulse when the
// battery colour steps. Never flashes. Drawn per pixel with true alpha (no dark jaggy rim).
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
