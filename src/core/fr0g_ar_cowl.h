#ifndef FR0G_AR_COWL_H
#define FR0G_AR_COWL_H
#include "ar/ar_game.h"
#include <stdbool.h>
/* fr0gOS live AR: a low bar across the bottom of the picture, like Doom's: ammo, health, guns, the kills until the boss. It lies below everything the marker reader looks at
 * (the camera's rows 0 to 599), so it never hides a marker. Drawn at the screen's full size into a picture of its own, and only what changed is drawn again:
 * standing still it costs nothing. It stands in front of the gun. */
#define COWL_Y0 666                       /* its first row; down to 720 */
#define COWL_H (720 - COWL_Y0)
typedef struct { int x0, y0, x1, y1; } cowl_box;          /* screen pixels, x1 y1 not included */
extern uint32_t cowl_px[COWL_H][1280];     /* 0 = nothing here. Always at rest, whatever `cowl_drop` says */
extern int16_t cowl_x[COWL_H][2][2];       /* row, left/right half: from where to where */
void cowl_init(void);
/* brings it up to date with the game; returns how many boxes changed (at most 2 x COWL_PARTS) */
#define COWL_PARTS 8
int cowl_step(const ar_game *g, uint32_t ms, cowl_box out[COWL_PARTS]);
#endif
