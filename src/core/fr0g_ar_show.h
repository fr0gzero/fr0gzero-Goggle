#pragma once
// fr0gOS live AR: draws the monsters over the live picture, in the HUD's own framebuffer, between HUD refreshes
#include <stdbool.h>
#include <stdint.h>
#define FR0G_AR_X0 160    // the picture, in a 1280 wide screen: nothing is drawn outside it
#define FR0G_AR_X1 1120
void fr0g_ar_start(void);
extern volatile bool fr0g_ar_osd_trigger;
bool fr0g_ar_on(void);
const char *fr0g_wheel_hint(void);
// for the frog in the HUD: ms since the last shot, kill, pick-up and fireball in the face (a very big number = none)
typedef struct {
    uint32_t shot, kill, got, hurt;
    bool gun;        // the pick-up was the chaingun
    int weapon, light;   // the gun that fired: 0 shotgun, 1 minigun, 2 rocket launcher; light: how bright its fire is right now, 0 to 3
} fr0g_mood_t;
fr0g_mood_t fr0g_ar_mood(void);
void fr0g_ar_takeoff(void);              // armed
bool fr0g_ar_landed(uint32_t secs);      // disarmed after so long. True: Doom's level-complete screen comes up, so leave the flight report out
bool fr0g_ar_tally(void);                // and it is up: nothing else belongs in the middle of the picture
bool fr0g_ar_aiming(void);     // a monster is up or the gun is: the crosshair goes where the shots go
bool fr0g_ar_off(void);        // Doom is switched off in the start menu
bool fr0g_ar_fighting(void);   // the gun is up, or was a moment ago: the HUD hides what he isn't looking at
// the HUD's flush calls these: lock, one call per finished row, unlock. A row that comes back true is already on the screen
void fr0g_ar_lock(void);
bool fr0g_ar_row(int y, const uint32_t *hud, uint32_t *fb, int width, int x0, int x1);
void fr0g_ar_unlock(void);
void fr0g_ar_breathe(void);   // between rows, while holding the lock
