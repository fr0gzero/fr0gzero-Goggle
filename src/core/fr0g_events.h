#pragma once
#include <stdbool.h>
#include <stdint.h>
void fr0g_events(uint32_t ms, bool armed);   // once a HUD picture: what was measured goes into the log
extern volatile int fr0g_cpu_pct;            // how busy both of the goggles' cores are, per cent; -1 = not known
extern volatile uint32_t fr0g_sheet_n;       // goes up when a printed sheet has been found again after a while: its number, and what the reader took, us
extern volatile int fr0g_sheet_id, fr0g_sheet_us;
