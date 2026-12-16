#pragma once
// fr0gOS 6.6 Spray: 4-1's HUD, sprayed onto a wall. Every readout, label, bar and icon is painted on stroke by
// stroke with a mist at the nozzle; when a value changes, the old paint fades and the new one is sprayed over it.
#include "fr0g_hud_int.h"

typedef struct spray_in_s {
    int thr;                 // 0..100
    int thr_pk;              // throttle peak hold 0..100
    int g10, gpk10;          // G x10, peak this flight
    float st[4];             // yaw, throttle, roll, pitch: -1..1 (smoothed)
    int rpm[4];              // FL, FR, RL, RR
    int rpm_full;            // full scale for the motor bars
    const char *cell;        // "3.93"
    float cell_v;            // volts per cell
    int da10, mah;
    int bat_lvl;             // 0 ok, 1 low, 2 critical
    float beat;              // low-cell heartbeat 0..1 (already weighted)
    fr0g_pack_t radio, gog;
    int lq, dbm, core;       // link quality %, RSSI dBm (0 = none), FC core temp C
    int tenths;              // flight timer
    bool armed, air, angle, horizon, crash;
    const char *name, *model, *spec1, *spec2, *clock;
    const char *pop, *pop2;  // the pop over the picture ("" = none) and its second line
    int pop_kind;            // 0 trick (red), 1 PB (violet), 2 on (green), 3 off (white)
    float popa;              // its opacity 0..1 (it sprays on, and fades when this drops)
} spray_in_t;
void spray_create(int f, lv_obj_t *root);
void spray_tick(int f, uint32_t ms, const spray_in_t *in);
void spray_show(int f, bool on);
