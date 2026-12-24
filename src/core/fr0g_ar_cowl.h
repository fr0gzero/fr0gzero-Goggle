#ifndef FR0G_AR_COWL_H
#define FR0G_AR_COWL_H
#include "ar/ar_game.h"
#include <stdbool.h>
/* fr0gOS live AR: Doom's status bar as two round panels, one from each side, over the prop guards and the front lights (measured on a flown recording of
 * MK5-1). They are drawn at the screen's full size into a picture of their own, and only what changed is drawn again: standing still they cost nothing. */
#define COWL_Y0 556                       /* the first row they touch; down to 720 */
#define COWL_H (720 - COWL_Y0)
typedef struct { int x0, y0, x1, y1; } cowl_box;          /* screen pixels, x1 y1 not included */
extern uint32_t cowl_px[COWL_H][1280];     /* 0 = nothing here. Always at rest, whatever `cowl_drop` says */
extern int16_t cowl_x[COWL_H][2][2];       /* row, left/right panel: from where to where */
void cowl_init(void);
/* brings the panels up to date with the game; returns how many boxes changed (at most 2 x COWL_PARTS) */
#define COWL_PARTS 12
int cowl_step(const ar_game *g, uint32_t ms, cowl_box out[COWL_PARTS]);
/* 8.3: the same two panels as a police car's: navy with a chequered band, a beacon turning in each. cowl_dress() only while they are out of sight */
void cowl_dress(bool police);
bool cowl_police_on(void);           /* which of the two they wear */
int cowl_police(const char *unit, uint32_t ms, uint32_t since, cowl_box out[COWL_PARTS]);
const uint8_t *cowl_glyph(char c);          /* 5 x 7, a byte a row; NULL = a space */
#endif
