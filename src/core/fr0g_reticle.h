#pragma once
// 6.9d: the centre dot - its own battery gauge, independent of the CELL readout. A small dot with a soft dark
// halo (reads on any background) whose colour follows the live cell voltage within ~60 ms, and which pulses big
// for a moment when the pack sags (never staying big more than about half a second). Under 3.30 V it goes into
// warning: deep dark red, with a slow pulse. Drawn per pixel with true alpha (no dark jaggy rim).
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
