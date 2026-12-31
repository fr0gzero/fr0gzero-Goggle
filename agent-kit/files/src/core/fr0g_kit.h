#pragma once
// fr0gOS agent kit: everything a stock HDZero goggle program has to call to get single fr0gOS features.
// See agent-kit/README.md. These are the hook points agent-kit/hooks.patch adds.
#include <stdint.h>

void kit_start(void);                             // core/main.c: once, after LVGL is up, before the main loop
void kit_osd_row(uint16_t *line, int n, int row); // core/msp_displayport.c update_osd: every OSD row, before it is stored. It may blank cells
void kit_rec_switch(uint8_t on);                  // core/elrs.c, MSP_SET_REC_STATE: the goggle backpack's "DVR Rec" switch
