/* fr0gOS live AR: monsters coming and going. They beam in, and what is left of them burns away to nothing; if the camera loses its place they
 * thin out instead of blinking off. Works on the art itself, a small square picture made fresh each time, so it lies on the wall like the monster. */
#ifndef AR_FX_H
#define AR_FX_H
#include "fr0g_ar_draw.h"
typedef struct {
    float in;       /* beaming in: 0 = not here yet, 1 = all here */
    float out;      /* burning away: 0 = whole, 1 = gone */
    float here;     /* 0..1: how surely it is in view at all */
    uint32_t ms;
    uint32_t seed;
    int grid;       /* cubes across: the art to work on is the first with at least so many pixels */
} fx_state;
/* the picture to draw instead: s with the effect in it. size: height on screen, px. Good until the next call. */
const ad_sprite *fx_make(const ad_sprite *s, float size, const fx_state *f);
/* a ball of fire (or of blue plasma) on its way: made fresh every frame, flickering. n x n art for one of `size` px on screen */
const ad_sprite *fx_ball(int colour, float size, uint32_t ms);
uint8_t fx_lump(int x, int y);               /* 0..255 in soft patches, every value equally often; 96 x 96, then again */
bool fx_solid(float here, int x, int y);     /* is this pixel still there, for small things that only thin out */
/* a cracked visor: one more crack each time you are hit, up to three at once. It holds a moment, then closes up from its tips and is gone.
 * It keeps off the middle of the picture, so you can still see where you fly. One game at a time: it is kept in here */
/* flown into one: it is all over the visor, and the picture rushes past. The middle stays clear, he has to see where he flies */
#define FX_SPLASH_MS 2300
void fx_splash_clear(void);
void fx_splash_make(const ad_plane *p);   /* works three of them out beforehand: too slow to do in flight */
void fx_splash_add(const ad_plane *p, uint32_t ms, uint32_t seed);
int fx_splash_draw(const ad_plane *p, uint32_t ms, ad_box *out);   /* at most FX_CRACK_BOXES */
ad_box fx_rush(const ad_plane *p, uint32_t age);   /* streaks from the middle outwards, for the first quarter of a second */
#define FX_CRACK_MS 3400
#define FX_CRACK_BOXES 24
void fx_crack_clear(void);
void fx_crack_add(const ad_plane *p, uint32_t ms, uint32_t seed);
int fx_crack_draw(const ad_plane *p, uint32_t ms, ad_box *out);   /* boxes it covered, at most FX_CRACK_BOXES; 0 = no cracks */
#endif
