#pragma once
// fr0gOS start menu: opens with a stick command while the quad isn't armed. How the side bars look, and everything there is to choose about the game
#include <stdbool.h>
#include <stdint.h>
typedef enum { THEME_RETRO, THEME_APEX, THEME_N } fr0g_theme_t;   // Retro is the default: what a missing or broken file gives
enum { MN_DOOM, MN_THEME, MN_MUSIC, MN_SKILL, MN_BOSS, MN_GOD, MN_GUNS, MN_AMMO, MN_AUTO, MN_SLIM, MN_ROWS };
enum { BOSS_FIRST, BOSS_5, BOSS_10, BOSS_20 };
typedef struct {
    bool open, centred;        // centred: the stick has been let go since the last time it did something
    uint32_t boot, hold, idle; // which start-up this is; since when the stick is held; when it was last used in the menu
    uint32_t again;            // held in the menu: it goes on by itself from here
    int row;
    uint8_t v[MN_ROWS];
} menu_t;
#define MENU_HOLD_MS 1000   // this long to the right opens it
#define MENU_IDLE_MS 5000   // let go this long: it closes and the choices stay
// One step. st: yaw, throttle, roll, pitch, -1..1; NULL = no fresh sticks. boot: when this quad was first heard (0 = not yet).
// Returns the row that was changed, or -1. It only ever reads the sticks: nothing is sent anywhere
int menu_step(menu_t *m, uint32_t ms, const float *st, bool armed, uint32_t boot);
uint32_t fr0g_menu_get(uint8_t v[MN_ROWS]);   // for the game: what has been chosen. The number goes up when something changes
