#pragma once
// 6.8: the centre reticle. A tiny procedural sight at the middle of the picture with its own states and motion,
// drawn per pixel with true alpha so its anti-aliased edge sits cleanly on the video (no dark fringe).
// It never grows past 12 px across (18 px at 1080).
#include "lvgl/lvgl.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool show;       // any data at all - hidden before the first telemetry
    bool armed, crash;
    bool angle;      // angle (or horizon) mode
    bool link_weak;  // radio LQ or video link poor
    int bat;         // 0 ok, 1 low, 2 critical (LAND NOW)
    float cell;      // live cell voltage, 0 = unknown
    int g10;         // G x10
    int pop_seq, pop_kind;   // F3 pops: mode on/off, tricks, PBs
} ret_in_t;

lv_obj_t *ret_create(lv_obj_t *parent, int cx, int cy, float s);
void ret_tick(lv_obj_t *o, uint32_t ms, const ret_in_t *in);
