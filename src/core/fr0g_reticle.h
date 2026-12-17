#pragma once
// 6.8c: the centre dot. One small dot in the middle of the picture, the same colour as the CELL readout in the
// right bar. Steady - it never flashes; colour changes ease in. Drawn per pixel with true alpha so its soft edge
// sits cleanly on the video (no dark rim).
#include "lvgl/lvgl.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool show;       // hidden before the first telemetry
    lv_color_t col;  // the CELL readout's colour
} ret_in_t;

lv_obj_t *ret_create(lv_obj_t *parent, int cx, int cy, float s);
void ret_tick(lv_obj_t *o, uint32_t ms, const ret_in_t *in);
