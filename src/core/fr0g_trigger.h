// Live AR's trigger. Two ways in:
// 1. the radio's own channels, over our ELRS builds. Fast; always used when they are there.
// 2. stock ELRS and stock Betaflight: a switch picks the OSD profile (adjrange, function 29) and the OSD shows which one it is ("OSD PROFILE NAME").
//    HDZero sends the OSD as text beside the video, so OSD_3 is simply read: 1 = nothing, 3 = fire, 2 held = change gun. Two quick taps change gun too.
// It only ever reads. Nothing goes back to the quad or the radio.
#ifndef FR0G_TRIGGER_H
#define FR0G_TRIGGER_H
#include <stdbool.h>
#include <stdint.h>
typedef struct {
    bool fire;
    int weapon;     // 0 shotgun, 1 minigun, 2 rocket launcher
    int from;       // 0 = nothing is heard, 1 = radio, 2 = OSD
} fr0g_trig_t;
void fr0g_trig_row(uint16_t *line, int n, bool hide, uint32_t ms);    // every row of OSD text that comes in; hide: blank the profile's name in it
fr0g_trig_t fr0g_trig(uint32_t ms, bool radio, float trigger, float weapon, const int ammo[3]);
bool fr0g_trig_lag(int *mean, int *worst, int *n);                    // ms the OSD comes after the radio, when both are there; false = nothing measured
#endif
