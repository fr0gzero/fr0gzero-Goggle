#pragma once
// fr0gOS 11.5: the flight strip along the bottom of the picture: the clock since take-off, how high, how hard, the battery and the link. When the numbers stop coming it says so, and for how long
#include "lvgl/lvgl.h"
#include <stdbool.h>
#include <stdint.h>
lv_obj_t *strip_create(lv_obj_t *parent, int w, int h, float s);
void strip_draw(lv_obj_t *o, uint32_t ms, bool armed, bool hide);
