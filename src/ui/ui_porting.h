#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include "../conf/ui.h"
#include "core/fr0g_target.h"
#include <stdbool.h>
#include <stdint.h>

#if FR0G_LCD
#define DISP_OVERSCAN    0   // only there for the picture to shift in
#else
#define DISP_OVERSCAN    8
#endif
#define DISP_HOR_RES_HD  1280
#define DISP_VER_RES_HD  720
#define DRAW_HOR_RES_HD  (DISP_HOR_RES_HD + DISP_OVERSCAN)
#define DRAW_VER_RES_HD  (DISP_VER_RES_HD + DISP_OVERSCAN)
#define DRAW_HOR_RES_FHD (DISP_HOR_RES_FHD + DISP_OVERSCAN)
#define DRAW_VER_RES_FHD (DISP_VER_RES_FHD + DISP_OVERSCAN)

int lvgl_init_porting();
int lvgl_switch_to_720p();
int lvgl_switch_to_1080p();
void lvgl_screen_orbit(bool enable);
void lvgl_partial_refresh(bool on);   // draw and copy only what changed
bool lvgl_direct(const lv_color_t *pic, const lv_area_t *a, int w);   // straight to the screen; false = not now
bool lvgl_nothing_to_do(void);        // nothing has been marked for redrawing
bool lvgl_is_partial(void);
uint32_t lvgl_handed_px(void);        // pixels copied to the screen for the last picture

#ifdef __cplusplus
}
#endif
