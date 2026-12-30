#pragma once
// fr0gOS start menu: opens with a stick command while the quad isn't armed. What you fly today (nothing, Doom, a race), everything there is to choose about each, and the handy things of the goggles
#include <stdbool.h>
#include <stdint.h>
typedef enum { THEME_RETRO, THEME_APEX, THEME_N } fr0g_theme_t;   // Retro is the default: what a missing or broken file gives
enum { MODE_FLY, MODE_DOOM, MODE_RACE };
// what is chosen, and kept on the card
enum { MN_MODE, MN_THEME, MN_MUSIC, MN_SKILL, MN_BOSS, MN_GOD, MN_GUNS, MN_AMMO, MN_AUTO, MN_SLIM, MN_RSOUND, MN_POPUP, MN_CROSS, MN_TIMER, MN_LOWV, MN_GATE, MN_ROWS };
enum { BOSS_FIRST, BOSS_5, BOSS_10, BOSS_20 };
#define MENU_LINES 11         // at most, on one page
typedef struct {
    bool open, centred;        // centred: the stick has been let go since the last time it did something
    uint32_t boot, hold, idle; // which start-up this is; since when the stick is held; when it was last used in the menu
    uint32_t again;            // held in the menu: it goes on by itself from here
    int page, row, sure;       // sure: asked once more
    uint8_t v[MN_ROWS];
} menu_t;
#define MENU_HOLD_MS 1000   // this long to the right opens it
#define MENU_IDLE_MS 5000   // let go this long: it closes and the choices stay
#define MENU_READ_MS 9000   // on a page there is only something to read on
// One step. st: yaw, throttle, roll, pitch, -1..1; NULL = no fresh sticks. boot: when this quad was first heard (0 = not yet).
// True if something was changed. It only ever reads the sticks: nothing is sent anywhere
bool menu_step(menu_t *m, uint32_t ms, const float *st, bool armed, uint32_t boot);
uint32_t fr0g_menu_get(uint8_t v[MN_ROWS]);   // for the game: what has been chosen. The number goes up when something changes
int fr0g_menu_v(int which);
int fr0g_menu_mode(void);                     // MODE_
uint32_t fr0g_menu_wipe(void);                // goes up when he wants a new course

bool fr0g_menu_open(void);
