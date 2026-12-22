/* fr0gOS live AR: monster renderer. Portable C11, no heap, no floating point per pixel.
 *
 * One clear 32-bit plane over the live picture (0 = see-through). Art is 8-bit indexed, stored as solid spans, in
 * several sizes: far monsters use small art, near ones big art, and the size on screen always changes smoothly.
 * Upright monsters take the quick path (whole rows at a time); leaning ones take the turning path. */
#ifndef FR0G_AR_DRAW_H
#define FR0G_AR_DRAW_H
#include "fr0g_ar_pose.h"
#define AD_TIERS 4
#define AD_MAXN 128                 /* biggest art, px */
typedef struct { uint8_t n; const uint8_t *px; } ad_art;                    /* n x n, 0 = clear */
typedef struct { ad_art tier[AD_TIERS]; int tiers; const uint32_t *pal; } ad_sprite;   /* smallest first */
typedef struct { int x0, y0, x1, y1; } ad_box;                              /* x1, y1 not included */
typedef struct { uint32_t *px; int stride; ad_box clip; } ad_plane;
typedef struct {                    /* where a monster stands on screen */
    float fx, fy, hx, hy;           /* feet, head */
    float dist, size;               /* room units; px feet to head */
    bool ok;
} ad_spot;
/* project a monster: feet at X in the room, `tall` high along `up`. lens and offsets are for the plane's pixels */
ad_spot ad_place(const ar_lens *l, float ox, float oy, const ar_se3 *pose, const float X[3], const float up[3], float tall);
ad_box ad_draw(const ad_plane *p, const ad_sprite *s, const ad_spot *a, int light);   /* light 0..256; returns pixels touched */
bool ad_hit(const ad_sprite *s, const ad_spot *a, float x, float y);                /* is (x, y) on a solid pixel? */
void ad_wipe(const ad_plane *p, ad_box b);
ad_box ad_join(ad_box a, ad_box b);
#endif
