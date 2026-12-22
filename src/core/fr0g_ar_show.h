#pragma once
// fr0gOS live AR: draws the monsters over the live picture, in the HUD's own framebuffer, between HUD refreshes
#include <stdint.h>
void fr0g_ar_start(void);
// the HUD's flush calls these: lock, one call per finished row, unlock
void fr0g_ar_lock(void);
void fr0g_ar_row(int y, const uint32_t *hud, uint32_t *fb, int width);
void fr0g_ar_unlock(void);
