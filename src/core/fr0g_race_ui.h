#pragma once
// fr0gOS race mode (11.4): the clock (ar/ar_race.c) between the marker tracker and the screen, and everything you see of it
#include <stdbool.h>
#include <stdint.h>
#include "ar/fr0g_ar_pose.h"
#include "lvgl/lvgl.h"
// ---- from the game's thread, for every reading of the tracker and at least 50 times a second
bool fr0g_racing(void);                                   // picked in the menu
void fr0g_race_look(int id, const float c[3], uint64_t t_us);   // the camera, metres from the middle of that sheet
void fr0g_race_aim(int id, const ar_se3 *pose, uint64_t t_us, bool read, const ar_lens *lens, float unit);   // 13.0: where that sheet is in the picture, for the line round it. read: really read, not only followed
void fr0g_race_step(uint64_t now_us, bool armed, const char *quad);
#define RACE_COVERS 4
int fr0g_race_covers(int16_t box[RACE_COVERS][4]);        // where it has drawn, 1280 x 720: not to be followed as scenery
#define RACE_NAMES 100
void fr0g_race_name(int id, const char *name);            // what a gate is called: at most 13 letters
// ---- from the HUD
lv_obj_t *race_create(lv_obj_t *parent, int w, int h, float s);
void race_draw(lv_obj_t *o, uint32_t ms, bool armed, bool hide);
typedef struct {
    char head[14], l[4][8], v[4][16];   // over the clock; and four lines
    uint32_t clock, ink, c[4];          // ms
    bool run;
} fr0g_race_bar_t;
bool fr0g_race_bar(uint32_t ms, bool armed, fr0g_race_bar_t *b);   // for the side bar. False: no race
bool fr0g_race_board(void);                               // the report is up after a flight: nothing else belongs there
bool fr0g_race_flown(void);                               // at least one run this flight
bool fr0g_race_line(int i, char *t, int n);               // for the menu: of the track flown last: 0..4 the best runs, 5 the way round, 6 the best parts together. 7: how many tracks
