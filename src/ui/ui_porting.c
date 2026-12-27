#include "core/fr0g_ar_show.h"
#include "ui/ui_porting.h"

#include <stdio.h>
#include <sys/ioctl.h>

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

// fr0gOS 7.4: the HUD is drawn in small pieces that fit in the processor's own cache, the way phone graphics chips do it. Backgrounds, panels
// and letters go on top of each other in there, and only the finished pixels go out to the screen, once. Before, every layer went out to
// main memory and back (500 MB/s), and then all of it was copied again.
#ifndef TILE_PX
#define TILE_PX (16 * 1024)     // 64 KB; the shared cache is a few hundred
#endif
static lv_color_t tile[TILE_PX] __attribute__((aligned(64)));
static lv_disp_draw_buf_t tile_buf;
static bool tiles;
static bool show_all = true;    // everything has to be drawn again: first picture, new resolution, the screen shift has moved, or live AR has just started
#ifndef ROLL_ROWS
#define ROLL_ROWS 24
#endif
static int roll_y = -1;          // the screen shift has moved: the next strip to draw again, -1 = none
static uint32_t hand_px;        // pixels sent to the screen since the last time somebody asked

#ifndef EMULATOR_BUILD
static void hand_over(const lv_color_t *pic, const lv_area_t *a, int w) {   // pic: starts at the area's first pixel, w to a row
    const int shown = disp_drv.hor_res - DISP_OVERSCAN;
    const int x0 = a->x1 < 0 ? 0 : a->x1, x1 = a->x2 + 1 > shown ? shown : a->x2 + 1;
    const int y0 = a->y1 < 0 ? 0 : a->y1, y1 = a->y2 + 1 > disp_drv.ver_res - disp_orbit_y ? disp_drv.ver_res - disp_orbit_y : a->y2 + 1;
    if (x1 <= x0 || y1 <= y0)
        return;
    const bool bars_only = shown == DISP_HOR_RES_HD && (x1 <= FR0G_AR_X0 || x0 >= FR0G_AR_X1);   // live AR only draws in the picture
    if (!bars_only)
        fr0g_ar_lock();
    for (int y = y0; y < y1; y++) {
        const uint32_t *from = (const uint32_t *)pic + (y - a->y1) * w - a->x1;   // so that from[x] is screen column x
        uint32_t *to = (uint32_t *)fbdev.fb_mem + (y + disp_orbit_y) * shown + disp_orbit_x;
        if (bars_only || !fr0g_ar_row(y + disp_orbit_y, from, to, shown, x0, x1))
            memcpy(to + x0, from + x0, (size_t)(x1 - x0) * 4);
        if (y % 24 == 0 && !bars_only)
            fr0g_ar_breathe();
    }
    if (!bars_only)
        fr0g_ar_unlock();
    hand_px += (uint32_t)((x1 - x0) * (y1 - y0));
}
#endif

#ifndef EMULATOR_BUILD
// The BoxPro's screen memory may turn out to be cached. Then only the rows that were written are pushed out, not the whole screen every time
static void push_rows(const lv_area_t *a) {
#if FR0G_LCD
    if (fb_cached(&fbdev)) {
        const int y0 = a->y1 < 0 ? 0 : a->y1, y1 = a->y2 + 1 > disp_drv.ver_res ? disp_drv.ver_res : a->y2 + 1, w = disp_drv.hor_res;
        void *at[2] = {(uint32_t *)fbdev.fb_mem + y0 * w, (uint32_t *)fbdev.fb_mem + y1 * w};
        if (y1 > y0)
            ioctl(fbdev.fb, 0x4630 /* FBIO_CACHE_SYNC */, at);
        return;
    }
#endif
    (void)a;
    __sync_synchronize();
}
#endif
static void step_orbit(void);
// on: draw only what changed, in pieces. For the HUD, called before every picture; the goggles' own menus keep redrawing everything
void lvgl_partial_refresh(bool on) {
    if (tiles != on) {
        tiles = on, show_all = true;
        if (on)
            lv_disp_draw_buf_init(&tile_buf, tile, NULL, TILE_PX);
        disp_drv.draw_buf = on ? &tile_buf : &draw_buf;
        disp_drv.full_refresh = !on;
    }
    if (on)
        step_orbit();
#ifndef EMULATOR_BUILD
    static bool ar_was;   // the game learns where the rows are, and what is on them, from a whole picture
    const bool ar = fr0g_ar_on();
    if (ar != ar_was)
        ar_was = ar, show_all = true;
#endif
    if (show_all && disp)
        show_all = false, roll_y = -1, lv_obj_invalidate(lv_scr_act());
    else if (on && roll_y >= 0 && disp) {   // the shifted picture goes out a strip at a time: all of it at once held the HUD up for 100 ms and more, every 16 seconds
        const lv_area_t strip = {0, (lv_coord_t)roll_y, (lv_coord_t)(disp_drv.hor_res - 1), (lv_coord_t)(roll_y + ROLL_ROWS - 1)};
        lv_obj_invalidate_area(lv_scr_act(), &strip);
        roll_y += ROLL_ROWS;
        if (roll_y >= disp_drv.ver_res)
            roll_y = -1;
    }
}
bool lvgl_is_partial(void) { return tiles; }
// a finished piece of picture, past LVGL: no looking through all the objects for it. a: where on the screen; w: pixels in a row of pic. The caller makes
// sure that nothing lies on top. False = not now, invalidate it the usual way
bool lvgl_direct(const lv_color_t *pic, const lv_area_t *a, int w) {
#ifndef EMULATOR_BUILD
    if (!tiles || show_all || (fb_cached(&fbdev) && !FR0G_LCD))
        return false;
    hand_over(pic, a, w);
    push_rows(a);
    __sync_synchronize();
    return true;
#else
    return (void)pic, (void)a, (void)w, false;
#endif
}
bool lvgl_nothing_to_do(void) { return !disp->inv_p; }
uint32_t lvgl_handed_px(void) {
    const uint32_t n = hand_px;
    hand_px = 0;
    return n;
}

static void hdz_disp_flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p) {
    if (!tiles)
        step_orbit();

#ifndef EMULATOR_BUILD
    hand_over(color_p, area, area->x2 - area->x1 + 1);
    if (tiles && FR0G_LCD)
        push_rows(area);
    else if (!tiles || fb_cached(&fbdev)) {
        if (lv_disp_flush_is_last(drv))
            fb_sync(&fbdev);
    } else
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

    lv_disp_flush_ready(drv);
}

// the picture moves a pixel now and then, to spare the OLEDs
static void step_orbit(void) {
    if (FR0G_LCD)
        return;
    static uint32_t orbit_ms;
    if (time_ms() - orbit_ms <= 16000)
        return;
    orbit_ms = time_ms();
    disp_orbit_state |= ORBIT_FLUSH;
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

    if (orbit_x != disp_orbit_x || orbit_y != disp_orbit_y) {
        if (tiles)
            roll_y = 0;
        else
            show_all = true;
    }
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
    disp_drv.draw_buf = tiles ? &tile_buf : &draw_buf;
    disp_drv.hor_res = DRAW_HOR_RES_HD;
    disp_drv.ver_res = DRAW_VER_RES_HD;
    lv_disp_drv_update(disp, &disp_drv);
    lvgl_screen_orbit(g_setting.osd.orbit > 0);
    return 0;
}

int lvgl_switch_to_1080p() {
    lvgl_screen_orbit(false);
    lv_disp_draw_buf_init(&draw_buf, disp_buf, NULL, DRAW_HOR_RES_FHD * DRAW_VER_RES_FHD);
    disp_drv.draw_buf = tiles ? &tile_buf : &draw_buf;
    disp_drv.hor_res = DRAW_HOR_RES_FHD;
    disp_drv.ver_res = DRAW_VER_RES_FHD;
    lv_disp_drv_update(disp, &disp_drv);
    lvgl_screen_orbit(g_setting.osd.orbit > 0);
    return 0;
}

void lvgl_screen_orbit(bool enable) {
    show_all = true;
    if (enable && !FR0G_LCD) {
        disp_orbit_state = ORBIT_D;
    } else {
        disp_orbit_state = ORBIT_NONE;
        disp_orbit_x = 0;
        disp_orbit_y = 0;
    }
}
