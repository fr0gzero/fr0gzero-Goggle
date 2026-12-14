#pragma once
#include "fr0g_hud_int.h"
void zero_create(int f, lv_obj_t *root);
// beat: low-cell heartbeat 0..15 (the pack panel's frame pulses red)
void zero_tick(int f, uint32_t ms, int core, int battery, uint32_t recovered, int beat);
void zero_show(int f, bool on);   // fr0gOS 6.1: the Arcade bars are 5-1's; hidden on every other quad
