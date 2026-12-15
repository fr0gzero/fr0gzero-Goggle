#pragma once
#include "fr0g_hud_int.h"
typedef struct {   /* fr0gOS 6.2: what the Max layout needs beyond D / FG / F3 */
    int core, battery, beat, da10, vtx8;
    uint32_t recovered;
    const float *hg, *hc, *hl;   /* G, cell and LQ histories (hn samples, oldest first) */
    int hn, seq, seq2;           /* seq bumps when the 8 Hz histories move, seq2 the 2 Hz ones */
    const char *model, *spec1, *spec2;
    float st[4];                 /* yaw, throttle, roll, pitch: -1..1 */
    fr0g_pack_t radio, gog;      /* 6.4: the radio's and the goggle's own packs */
} zero_in_t;
void zero_create(int f, lv_obj_t *root);
void zero_tick(int f, uint32_t ms, const zero_in_t *in);
void zero_show(int f, bool on);   // 6.1: the Arcade bars are 5-1's; hidden on every other quad
