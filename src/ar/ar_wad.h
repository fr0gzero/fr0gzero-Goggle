/* The real chainsaw, out of a Doom file the player has: DOOM1.WAD (the shareware, free to copy), DOOM.WAD, DOOM2.WAD or any WAD with a chainsaw in it.
 * It is only ever read, straight off the card, like any Doom port does. Nothing of it is in this program */
#ifndef AR_WAD_H
#define AR_WAD_H
#include <stdbool.h>
#include <stdint.h>
typedef struct { int w, h, x, y; uint32_t *px; } aw_pic;   /* x, y: Doom's own offsets. 0xffRRGGBB, 0 = clear */
const char *aw_find(const char *dir, char *path, int n);   /* the first WAD there with a chainsaw in it, or NULL */
bool aw_saw(const char *path, aw_pic hand[4], aw_pic *item);   /* four pictures in the hands, two resting and two cutting; one lying on the floor. The caller frees px */
#endif
