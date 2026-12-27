// Live AR's trigger. Two ways in:
// 1. the radio's own channels, over our ELRS builds. Fast; used when they are there.
// 2. stock ELRS and stock Betaflight (4.2 and up): the OSD item "RC channels" prints what the switches say, and HDZero sends the OSD as text beside
//    the video. "set osd_rcchannels = 8,8,9,9" prints the trigger (AUX 5) twice and the gun switch (AUX 6) twice, one under the other. Four numbers
//    of that shape are found wherever they stand, and hidden. Said twice, a number that got lost on the way can't fire. Without a gun switch
//    (8,8,8,8) two quick taps change gun.
// It only ever reads. Nothing goes back to the quad or the radio.
#ifndef FR0G_TRIGGER_H
#define FR0G_TRIGGER_H
#include <stdbool.h>
#include <stdint.h>
typedef struct {
    bool fire;
    float dial_value;    // -1..1 for proportional sources
    bool has_dial;
    int weapon;     // an ag_weapon
    int from;       // 0 = nothing is heard, 1 = radio, 2 = OSD
} fr0g_trig_t;
void fr0g_trig_row(uint16_t *line, int n, int row, uint32_t ms);      // every row of OSD text that comes in; the switches' numbers are blanked in it
fr0g_trig_t fr0g_trig(uint32_t ms, bool radio, float trigger, float weapon, const bool *can, int held);   // held: the gun in hand; then every move of the gun switch is one gun on. -1: switch, -2: proportional wheel
bool fr0g_trig_lag(int *mean, int *worst, int *n);                    // ms the OSD comes after the radio, when both are there; false = nothing measured
#endif
