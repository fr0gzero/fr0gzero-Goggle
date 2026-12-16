// fr0gOS: the goggle's own status (signal, DVR, goggle battery...) handed to the HUD themes, which draw it in their side bars.
#pragma once
#include <stdbool.h>

typedef struct {
    bool hdz;           // HDZero source
    char gbat[16];      // goggle battery, as the stock OSD formats it
    bool gbat_low;
    char clock[12];     // "13:29"
    bool rec, nosd;     // DVR recording / no SD card
    bool llock;         // latency lock
    int ant[4];         // 0..5 bars per antenna
    int vlq;            // 0..8 video link quality, -1 no link
    int vtx_temp;       // 0 = not reported, 1..8
    bool vrx_hot;       // goggle receiver overheating
    char ch[8];         // "R1"
    int arssi;          // analog receiver signal 0..100, -1 = not analog / uncalibrated
    int gmv, gcells;    // 6.4: goggle battery, total millivolts and cell count
    int rcv;            // 6.4: the radio's own battery in centivolts (fr0gbt Lua -> fr0g ELRS -> backpack); 0 = none yet
    uint32_t r_ms;      //      when that last arrived (wall ms)
} fr0g_gog_t;

// 6.4: one battery for the power cluster. have = a reading is fresh; pct 0..1 on a 3.30-4.20 V/cell scale
typedef struct {
    bool have, low;
    bool plugged;   // 6.6e: running off a power supply, not a pack (steady voltage that would read as low or odd)
    float v;
    int cells;
    float pct;
} fr0g_pack_t;
void fr0g_packs(fr0g_pack_t *radio, fr0g_pack_t *gog);   // fr0g_tlm.c

extern fr0g_gog_t FG;
extern bool fr0g_own_osd;   // set by the HUD while a theme draws these itself; the stock goggle elements hide
