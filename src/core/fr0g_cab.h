#pragma once
// fr0gOS 7.0: the Arcade cabinet, the standard HUD on every quad (6.6: 5-1's Arcade bars), rebuilt from Tom's FrogZero Arcade kit (pixel cabinet panels, the
// red-goggle pilot over animated scenery, status banners and effects, pixel fonts with rolling digits), with the
// sticks, the radio and goggle packs and the four little cells fitted in.
#include "fr0g_hud_int.h"

typedef struct cab_in_s {
    int thr, thr_pk;          // 0..100, peak-hold
    bool punch;               // a throttle punch just happened
    int g10, gpk10;           // G x10, peak this flight
    float st[4];              // yaw, throttle, roll, pitch: -1..1
    int rpm[4], rpm_full;     // M1..M4 (Betaflight's order), full scale
    float cv;                 // volts per cell (0 = none)
    int mah, bat_lvl;         // bat_lvl: 0 ok, 1 low, 2 critical
    float beat;               // low-cell heartbeat 0..1
    fr0g_pack_t radio, gog;
    int lq, core;             // link quality, FC core temp (C, <= 0 unknown)
    int tenths;               // flight timer
    bool rec;                 // the goggle is recording
    bool armed, crash, angle, horizon, air, link_lost, hot;
    uint32_t recovered;       // when the quad came back from a crash (0 = never)
    int pop_seq, pop_kind;    // F3's pops: PB and trick celebrations
    // 7.0
    const char *name;         // "6-1"
    const char *wheel;        // optional disarmed hint, in the same side label
    char lnk[3][2][16];       // the radio link: rate | ratio, power | DYN, telemetry LQ | dBm
    bool old;                 // the quad's own numbers are seconds old: the last line of the link says so, in red
    char vtx[16];             // "R8 VTX 52~C"
} cab_in_t;
void cab_create(int f, lv_obj_t *root);
void cab_tick(int f, uint32_t ms, const cab_in_t *in);
void cab_show(int f, bool on);
void cab_sticks(int f, uint32_t ms);   // just the sticks, between two whole pictures
bool cab_light(int f);                 // just the muzzle flash on the frog's face; true = it changed
