// 6.9s: centre cross - arm length + colour = charge (steps 3.70/3.50/3.40, skull 3.30), bloom = live sag (32 px, 25 ms attack)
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
    int thr;           /* 0..100 throttle demand, raw stick at ~66 Hz; -1 unavailable */
} ret_power_t;
lv_obj_t *ret_create(lv_obj_t *parent,int cx,int cy,float s);
void ret_tick(lv_obj_t *obj,uint32_t ms,const ret_in_t *in);
void ret_tick_power(lv_obj_t *obj,uint32_t ms,const ret_power_t *in);
#ifdef __cplusplus
}
#endif
#endif
