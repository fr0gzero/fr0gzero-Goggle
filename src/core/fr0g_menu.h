#pragma once
// fr0gOS theme menu: opens with a stick command while the quad starts up, and picks how the side bars look. Nothing else
#include <stdbool.h>
#include <stdint.h>
typedef enum { THEME_RETRO, THEME_APEX, THEME_N } fr0g_theme_t;   // Retro is the default: what a missing or broken file gives
typedef struct {
    bool open, armed_once, centred;   // centred: the stick has been let go since the last time it did something
    uint32_t boot, hold, idle;        // which start-up this is; since when the stick is held; when it was last used in the menu
    fr0g_theme_t theme;
} menu_t;
#define MENU_HOLD_MS 1000   // this long to the right opens it
#define MENU_IDLE_MS 3000   // let go this long: it closes and the choice stays
// One step. st: yaw, throttle, roll, pitch, -1..1; NULL = no fresh sticks. boot: when this quad was first heard (0 = not yet).
// Returns true when the theme was changed. It only ever reads the sticks: nothing is sent anywhere
bool menu_step(menu_t *m, uint32_t ms, const float *st, bool armed, uint32_t boot);
