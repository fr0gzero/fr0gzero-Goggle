#ifndef FR0G_POLICE_H
#define FR0G_POLICE_H
#include "ar/ar_game.h"
/* fr0gOS 8.3: the police HUD. Up while MK5-1's front lights are on police; the monster game is off for as long. Drawn into the game's half-size plane:
 * a light bar along the top that runs the quad's own pattern, red and blue light down the sides, and a tape across when it starts. The two round panels
 * with the turning beacons are in fr0g_ar_cowl.c */
#define POL_BEAT_MS 60                    /* the quad's beat (fr0gOS on MK5-1): sixteen to a round, three flashes one way, three the other */
#define POL_TAPE_MS 2600
#define POL_BW 52                         /* a beacon, in the game's pixels: two of the screen's */
#define POL_BH 56
#define POL_TURNS 16
void pol_init(void);
int pol_side(uint32_t ms);                /* 1 = red's half of the round, 2 = blue's */
uint32_t pol_key(uint32_t ms, uint32_t since);   /* as long as this stays the same there is nothing to draw */
int pol_draw(uint32_t *plane, int stride, int x0, int x1, int h, uint32_t ms, uint32_t since, ad_box out[4]);   /* returns how many boxes it drew in */
const uint32_t *pol_beacon(int turn, bool blue);   /* POL_BW x POL_BH, 0 = nothing */
#endif
