#include "core/fr0g_ar_show.h"
#include "ui/ui_porting.h"

#include <stdio.h>

#include <log/log.h>

#include "../core/common.hh"
#include "../core/settings.h"
#include "fbtools.h"
#include "lvgl/lvgl.h"

#ifdef EMULATOR_BUILD
#include "SDLaccess.h"
static void *fb1, *fb2;
SDL_Window *window = NULL;
SDL_Renderer *renderer = NULL;
SDL_Texture *texture = NULL;
#ifndef WINDOW_NAME
#define WINDOW_NAME "HDZero"
#endif
#endif

typedef enum {
    ORBIT_NONE = 0x00,
    ORBIT_D = 0x01,
    ORBIT_R = 0x02,
    ORBIT_U = 0x04,
    ORBIT_L = 0x08,
    ORBIT_FLUSH = 0x10,
} orbit_state_t;

FBDEV fbdev;
static lv_disp_draw_buf_t draw_buf;
static lv_color_t disp_buf[DRAW_HOR_RES_FHD * DRAW_VER_RES_FHD];
static lv_disp_drv_t disp_drv;
static orbit_state_t disp_orbit_state = ORBIT_NONE;
static int disp_orbit_x, disp_orbit_y;
static lv_disp_t *disp;
uint32_t time_ms(void);

// fr0gOS 7.2: the draw buffer always holds the complete picture, so only what changed has to be drawn and copied. Copying
// it all takes 7 ms at 720p and 17 ms at 1080p on the Goggle 2, and drawing it all about as long again.
static bool hand_all = true;    // the next picture goes over whole: first one, new resolution, or the screen shift has moved
static uint32_t hand_px;        // pixels copied for the last picture

#ifndef EMULATOR_BUILD
static void hand_over(const lv_color_t *pic, const lv_area_t *a) {
    const int w = disp_drv.hor_res, shown = w - DISP_OVERSCAN;
    const int x0 = a->x1 < 0 ? 0 : a->x1, x1 = a->x2 + 1 > shown ? shown : a->x2 + 1;
    const int y0 = a->y1 < 0 ? 0 : a->y1, y1 = a->y2 + 1 > disp_drv.ver_res - disp_orbit_y ? disp_drv.ver_res - disp_orbit_y : a->y2 + 1;
    if (x1 <= x0 || y1 <= y0)
        return;
    const bool bars_only = shown == DISP_HOR_RES_HD && (x1 <= FR0G_AR_X0 || x0 >= FR0G_AR_X1);   // live AR only draws in the picture
    fr0g_ar_lock();
    for (int y = y0; y < y1; y++) {
        const uint32_t *from = (const uint32_t *)pic + y * w;
        uint32_t *to = (uint32_t *)fbdev.fb_mem + (y + disp_orbit_y) * shown + disp_orbit_x;
        if (bars_only || !fr0g_ar_row(y + disp_orbit_y, from, to, shown, x0, x1))
            memcpy(to + x0, from + x0, (size_t)(x1 - x0) * 4);
        if (y % 24 == 0)
            fr0g_ar_breathe();
    }
    fr0g_ar_unlock();
    hand_px += (uint32_t)((x1 - x0) * (y1 - y0));
}
#endif

// on: draw and copy only what changed. For the HUD; the goggles' own menus keep redrawing everything, as they always have
void lvgl_partial_refresh(bool on) {
    if (disp_drv.direct_mode == on)
        return;
    disp_drv.direct_mode = on, disp_drv.full_refresh = !on;
    hand_all = true;
    if (disp)
        lv_obj_invalidate(lv_scr_act());   // one whole picture, instead of one for each bit that was waiting
}
bool lvgl_is_partial(void) { return disp_drv.direct_mode; }
uint32_t lvgl_handed_px(void) { return hand_px; }

static void hdz_disp_flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p) {
    if (drv->direct_mode && !lv_disp_flush_is_last(drv)) {   // all areas are drawn first, then go over together
        lv_disp_flush_ready(drv);
        return;
    }
    static uint32_t orbit_ms;   // the picture moves a pixel now and then, to spare the OLEDs
    if (time_ms() - orbit_ms > 16000) {
        orbit_ms = time_ms();
        disp_orbit_state |= ORBIT_FLUSH;
    }

#ifndef EMULATOR_BUILD
    static bool ar_was;   // the game learns where the rows are, and what is on them, from a whole picture
    const bool ar = fr0g_ar_on();
    if (ar != ar_was)
        ar_was = ar, hand_all = true;
    const lv_disp_t *d = _lv_refr_get_disp_refreshing();
    const bool all = hand_all || !drv->direct_mode || !d;
    hand_all = false, hand_px = 0;
    if (all)
        hand_over(color_p, area);
    else
        for (int i = 0; i < d->inv_p; i++)
            if (!d->inv_area_joined[i])
                hand_over(color_p, &d->inv_areas[i]);

    if (all || fb_cached(&fbdev))
        fb_sync(&fbdev);
    else
        __sync_synchronize();   // the screen's memory isn't cached: there is nothing to push out, and asking costs 2 ms
#else
    SDL_LockMutex(global_sdl_mutex);
    SDL_Rect
        src = {
            .x = 0,
            .y = 0,
            .w = disp_drv.hor_res,
            .h = disp_drv.ver_res,
        },
        dst = {
            .x = 0,
            .y = 0,
            .w = disp_drv.hor_res - DISP_OVERSCAN,
            .h = disp_drv.ver_res - DISP_OVERSCAN,
        };

    SDL_UpdateTexture(texture, &src, color_p, disp_drv.hor_res * ((LV_COLOR_DEPTH + 7) / 8));
    src.x = disp_orbit_x;
    src.w = dst.w;
    src.y = disp_orbit_y;
    src.h = dst.h;
    SDL_RenderCopy(renderer, texture, &src, &dst);
    SDL_RenderPresent(renderer);
    SDL_UnlockMutex(global_sdl_mutex);
#endif

    const int orbit_x = disp_orbit_x, orbit_y = disp_orbit_y;
    if (disp_orbit_state & ORBIT_FLUSH) {
        disp_orbit_state &= ~ORBIT_FLUSH;

        int pixels = 1 << g_setting.osd.orbit;

        if (disp_orbit_state & ORBIT_D && disp_orbit_y < pixels) {
            disp_orbit_y += 1;
            if (disp_orbit_y == pixels) {
                disp_orbit_state &= ~ORBIT_D;
                disp_orbit_state |= ORBIT_R;
            }
        } else if (disp_orbit_state & ORBIT_R && disp_orbit_x < pixels) {
            disp_orbit_x += 1;
            if (disp_orbit_x == pixels) {
                disp_orbit_state &= ~ORBIT_R;
                disp_orbit_state |= ORBIT_U;
            }
        } else if (disp_orbit_state & ORBIT_U && disp_orbit_y > 0) {
            disp_orbit_y -= 1;
            if (disp_orbit_y == 0) {
                disp_orbit_state &= ~ORBIT_U;
                disp_orbit_state |= ORBIT_L;
            }
        } else if (disp_orbit_state & ORBIT_L && disp_orbit_x > 0) {
            disp_orbit_x -= 1;
            if (disp_orbit_x == 0) {
                disp_orbit_state &= ~ORBIT_L;
                disp_orbit_state |= ORBIT_D;
            }
        }
    }

    if (orbit_x != disp_orbit_x || orbit_y != disp_orbit_y)
        hand_all = true;
    lv_disp_flush_ready(drv);
}

int lvgl_init_porting() {
#ifndef EMULATOR_BUILD
    memset(&fbdev, 0x0, sizeof(FBDEV));
    strncpy(fbdev.dev, "/dev/fb0", sizeof(fbdev.dev));
    if (fb_open(&fbdev) == -1) {
        LOGE("open frame buffer error");
        return -1;
    }
    LOGI("register disp drv");

    lv_disp_draw_buf_init(&draw_buf, disp_buf, NULL, DRAW_HOR_RES_FHD * DRAW_VER_RES_FHD);

    lv_disp_drv_init(&disp_drv);
#else
    if (SDL_WasInit(SDL_INIT_VIDEO) == 0) {
        SDL_InitSubSystem(SDL_INIT_VIDEO);
    } else {
        LOGI("SDL already initialised.");
    }

    SDL_LockMutex(global_sdl_mutex);
    window = SDL_CreateWindow(WINDOW_NAME,
                              SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                              DISP_HOR_RES_FHD, DISP_VER_RES_FHD, 0);

    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);

    texture = SDL_CreateTexture(renderer,
                                (LV_COLOR_DEPTH == 32) ? (SDL_PIXELFORMAT_ARGB8888) : (SDL_PIXELFORMAT_RGB565),
                                SDL_TEXTUREACCESS_STREAMING,
                                DRAW_HOR_RES_FHD,
                                DRAW_VER_RES_FHD);
    SDL_UnlockMutex(global_sdl_mutex);

    fb1 = malloc(DRAW_HOR_RES_FHD * DRAW_VER_RES_FHD * ((LV_COLOR_DEPTH + 7) / 8));
    fb2 = malloc(DRAW_HOR_RES_FHD * DRAW_VER_RES_FHD * ((LV_COLOR_DEPTH + 7) / 8));

    lv_disp_draw_buf_init(&draw_buf, fb1, fb2, DRAW_HOR_RES_FHD * DRAW_VER_RES_FHD);
    lv_disp_drv_init(&disp_drv);
#endif

    disp_drv.full_refresh = 1;
    disp_drv.flush_cb = hdz_disp_flush;
    disp_drv.draw_buf = &draw_buf;
    disp_drv.hor_res = DRAW_HOR_RES_FHD;
    disp_drv.ver_res = DRAW_VER_RES_FHD;
    disp = lv_disp_drv_register(&disp_drv);

    return 0;
}

int lvgl_switch_to_720p() {
    lvgl_screen_orbit(false);
    lv_disp_draw_buf_init(&draw_buf, disp_buf, NULL, DRAW_HOR_RES_HD * DRAW_VER_RES_HD);
    disp_drv.draw_buf = &draw_buf;
    disp_drv.hor_res = DRAW_HOR_RES_HD;
    disp_drv.ver_res = DRAW_VER_RES_HD;
    lv_disp_drv_update(disp, &disp_drv);
    lvgl_screen_orbit(g_setting.osd.orbit > 0);
    return 0;
}

int lvgl_switch_to_1080p() {
    lvgl_screen_orbit(false);
    lv_disp_draw_buf_init(&draw_buf, disp_buf, NULL, DRAW_HOR_RES_FHD * DRAW_VER_RES_FHD);
    disp_drv.draw_buf = &draw_buf;
    disp_drv.hor_res = DRAW_HOR_RES_FHD;
    disp_drv.ver_res = DRAW_VER_RES_FHD;
    lv_disp_drv_update(disp, &disp_drv);
    lvgl_screen_orbit(g_setting.osd.orbit > 0);
    return 0;
}

void lvgl_screen_orbit(bool enable) {
    hand_all = true;
    if (enable) {
        disp_orbit_state = ORBIT_D;
    } else {
        disp_orbit_state = ORBIT_NONE;
        disp_orbit_x = 0;
        disp_orbit_y = 0;
    }
}
