#pragma once
// fr0gOS 6.7: the FR0GZERO pilot portrait in the Apex bars (every quad)
#include "fr0g_hud_int.h"

typedef struct {
    int thr, g10;            // throttle %, G x10
    bool armed, crash, link_lost, hot;
    int bat_lvl;             // 0 ok, 1 low, 2 critical
    uint32_t recovered;      // when the quad came back from a crash (0 never)
    int pop_seq, pop_kind;   // F3's pops (PB, tricks)
} pilot_in_t;
lv_obj_t *pilot_create(int f, lv_obj_t *parent, int x, int y, int w, int h, lv_color_t bg);
void pilot_tick(int f, uint32_t now, const pilot_in_t *in);
// 7.0: the Cabinet draws him itself, over its scenery: which frame he's on, whether he's blown back, and the art
int pilot_frame(int f, bool *wind);
const uint8_t *pilot_art(int sprite);        // 144 x 150, index 0 = clear
const uint32_t *pilot_rgb(void);
// live AR: the game's faces (150 rows of 144 each, same palette), and how far the shot or the laugh throws him, in art pixels
void pilot_faces(const uint8_t *art, int n);
void pilot_kick(int *dx, int *dy);
void pilot_headless(int f, bool on);         // keep his act running without painting the Apex portrait
