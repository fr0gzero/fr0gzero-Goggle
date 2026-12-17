// 6.9k: centre dot - ring drain (ChatGPT build, chosen by Tom): white ring, quarter drains at 3.60/3.50/3.40 V, skull morph at 3.30 V.
#ifndef FR0G_RETICLE_H
#define FR0G_RETICLE_H
#include <stdbool.h>
#include <stdint.h>
#include "lvgl/lvgl.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    bool show, armed;
    float cell; /* volts per cell, zero if unavailable */
} ret_in_t;
lv_obj_t *ret_create(lv_obj_t *parent, int cx, int cy, float s);
/* Absolute monotonic milliseconds, wrapping at UINT32_MAX. GUI thread. */
void ret_tick(lv_obj_t *obj, uint32_t ms, const ret_in_t *in);
#ifdef __cplusplus
}
#endif
#endif
