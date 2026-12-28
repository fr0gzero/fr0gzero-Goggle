/* fr0gOS live AR: the ones you can fly round, as little blocks. Worked out from the eight views Doom has of a monster, once, before the game starts:
 * a block stays only where all of them have something, and has the colour of the view it faces */
#ifndef AR_VOX_H
#define AR_VOX_H
#include "fr0g_ar_draw.h"
#define VOX_N 48                     /* blocks across, and from head to foot */
typedef struct { int w, h, x, y; const uint8_t *ix; } vox_view;   /* x, y: where its middle and its feet are, as Doom has it */
typedef struct { uint8_t x, y, z, colour, open, lit; } vox_block; /* open: which of its six sides nothing stands against */
typedef struct { int n; vox_block *b; } vox_model;
bool vox_make(vox_model *o, const vox_view v[8], float unit, const uint32_t *pal);     /* unit: Doom's pixels to a block. From the front, then round him to his left */
/* at: a block's middle on the picture is at[0] + right * (x) ..: his own axes seen by the camera, room units a block. pal: 8 lights of 256 colours, the brightest last */
typedef struct { float o[3], x[3], y[3], z[3], cx, cy, jx[2], jy[2], near; } vox_place;
ad_box vox_draw(const ad_plane *p, const vox_model *m, const vox_place *w, const uint32_t (*pal)[256], int thin, float gone, const uint32_t *hot);   /* gone: 0..1, burnt away so far. hot: 4 of ash, 3 of embers */
#endif
