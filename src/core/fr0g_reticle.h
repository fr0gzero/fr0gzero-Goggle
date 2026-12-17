// 6.9n: centre dot - Orbit; continuous 360 deg ring drains pixel by pixel from smoothed cell voltage; landing bracket removed; skull grows from centre
#ifndef FR0G_RETICLE_H
#define FR0G_RETICLE_H
#include <stdbool.h>
#include <stdint.h>
#include "lvgl/lvgl.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { bool show, armed; float cell; } ret_in_t;
typedef struct {
    ret_in_t base;
    int remaining_pct; /* 0..100 calibrated usable budget, -1 unavailable */
    int sag_mv;        /* positive per-cell dip in mV, -1 unavailable */
    uint32_t age_ms;   /* time since last valid battery packet */
} ret_power_t;
lv_obj_t *ret_create(lv_obj_t *parent,int cx,int cy,float s);
void ret_tick(lv_obj_t *obj,uint32_t ms,const ret_in_t *in);
void ret_tick_power(lv_obj_t *obj,uint32_t ms,const ret_power_t *in);
#ifdef __cplusplus
}
#endif
#endif
