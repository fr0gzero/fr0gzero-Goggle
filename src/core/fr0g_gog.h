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
} fr0g_gog_t;

extern fr0g_gog_t FG;
extern bool fr0g_own_osd;   // set by the HUD while a theme draws these itself; the stock goggle elements hide
