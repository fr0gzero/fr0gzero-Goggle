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
