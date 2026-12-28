/* Pictures and sounds out of the Doom files on the player's card: DOOM1.WAD (the shareware, which id Software lets anyone pass on), and DOOM.WAD, DOOM2.WAD,
 * TNT.WAD or PLUTONIA.WAD from a copy of the game he owns. They are only ever read, straight off the card, like any Doom port does. Nothing of them is in this program */
#ifndef AR_WAD_H
#define AR_WAD_H
#include <stdbool.h>
#include <stdint.h>
typedef struct { int w, h, x, y; uint32_t *px; } aw_pic;   /* x, y: Doom's own offsets. 0xffRRGGBB, 0 = clear. The caller frees px */
typedef struct aw_wads aw_wads;
aw_wads *aw_open(const char *const *dirs, int n);          /* every Doom file in there, the one with the most in it first; NULL if there is none */
void aw_close(aw_wads *w);
const char *aw_names(const aw_wads *w);                    /* "DOOM2.WAD DOOM1.WAD" */
bool aw_has(const aw_wads *w, const char *name);
bool aw_get(aw_wads *w, const char *name, aw_pic *o);
bool aw_frame_side(aw_wads *w, const char *who, char frame, int side, aw_pic *o);
bool aw_frame(aw_wads *w, const char *who, char frame, aw_pic *o);   /* a monster seen from the front: POSS, 'A' */
bool aw_sound(aw_wads *w, const char *name, int8_t **v, int *n, int *rate);
bool aw_raw(aw_wads *w, const char *file, const char *with, const char *name, uint8_t **b, uint32_t *n);   /* the bytes; the caller frees them */
#endif
