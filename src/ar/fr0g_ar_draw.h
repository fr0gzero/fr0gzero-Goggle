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
/* a monster lying flat against something: turns and narrows with the wall as you move around it */
typedef struct {
    float to[9], from[9];           /* screen -> picture (0..1 across, 0..1 down) and back; the third number divides */
    float q[4][2];                  /* corners on screen: top left, top right, bottom right, bottom left */
    float size;
    bool ok;                        /* false also when seen from behind the wall */
} ad_flat;
ad_flat ad_place_card(float x, float y, float size, float ux, float uy, bool mirror);   /* a picture held up to the camera: it can be anywhere, any size and turned, but never bent */
ad_flat ad_place_flat(const ar_lens *l, float ox, float oy, const ar_se3 *pose, const float feet[3], const float right[3], const float up[3], float tall);
ad_box ad_draw_flat(const ad_plane *p, const ad_sprite *s, const ad_flat *f, int light, bool rough);   /* rough: half the look-ups each way, for what is mostly hidden */
/* The same monster as a body: it bulges out from the wall between two flat pictures of it, `far` on the wall and `near` as far out as it comes.
 * deep: how far out each art pixel is, 0 (nothing there) .. 255 (at near). lit: how the light falls on it, 0 .. 15. */
typedef struct { ad_flat near, far; } ad_solid;
typedef struct {
    const ad_art *art;              /* one pixel a cube */
    const uint32_t *pal;
    const uint8_t *deep, *lit;
    const uint8_t *skin, *under;    /* finer pictures for the cubes' faces, or NULL: the sprite itself, and what is under it where it is torn open */
    int skin_z, under_z;            /* so many of their pixels to a cube, each way */
} ad_body;
void ad_make_body(const ad_art *a, const uint32_t *pal, float round, uint8_t *deep, uint8_t *lit);   /* from the picture alone. round: art pixels from the rim to the top */
void ad_half_body(const ad_art *big, const ad_art *small, const uint8_t *D, const uint8_t *L, uint8_t *deep, uint8_t *lit);
void ad_cubes(int n, int levels, uint8_t *deep, uint8_t *lit);
#define AD_GLOWS 224                /* colours from here on are light, not surface */
#define AD_GORE 247                 /* and from here on they are meat and bone (ar_gore.c), surface again */
#define AD_SHADE 0x01000000u        /* a pixel that only darkens what is behind it. The game mixes it in (fr0g_ar_show.c) */
/* the shadow the body throws on the wall: only where nothing has been drawn yet. f: the wall, moved a little to where the shadow falls */
ad_box ad_draw_shade(const ad_plane *p, const ad_body *s, const ad_flat *f);
ad_box ad_cube(const ad_plane *p, float x, float y, float size, uint32_t c);
ad_solid ad_finer(const ad_solid *f);
#define AD_FINE 192
ad_box ad_draw_cut(const ad_plane *p, const uint8_t *px, const uint8_t *close, const ad_art *small, const uint32_t *pal, const ad_solid *f, int light, float here);   /* px: the sprite, AD_FINE each way; small: the same, 48; close: which of those 48 have something within two of them */
ad_box ad_draw_solid(const ad_plane *p, const ad_body *s, const ad_solid *f, int light);
bool ad_hit_solid(const ad_body *s, const ad_solid *f, float x, float y, float *u, float *v);   /* where on the body, 0..1 */
void ad_solid_at(const ad_body *s, const ad_solid *f, float u, float v, float *x, float *y);     /* and back to the screen */
const ad_art *ad_pick(const ad_sprite *s, float size);
extern struct ad_fresh { const uint8_t *px; uint8_t box[4]; } ad_fresh[2];     /* art made fresh for every frame (0: ar_fx.c, 1: ar_gore.c), and the part of it with something in it */
const uint8_t *ad_filled(const ad_art *a);   /* x0, y0, x1, y1 of the part with anything in it, a pixel to spare */
void ad_flat_map(const float m[9], float x, float y, float *u, float *v);
bool ad_hit_flat(const ad_sprite *s, const ad_flat *f, float x, float y);
ad_box ad_draw(const ad_plane *p, const ad_sprite *s, const ad_spot *a, int light);   /* light 0..256; returns pixels touched */
bool ad_hit(const ad_sprite *s, const ad_spot *a, float x, float y);                /* is (x, y) on a solid pixel? */
void ad_wipe(const ad_plane *p, ad_box b);
ad_box ad_join(ad_box a, ad_box b);
#endif
