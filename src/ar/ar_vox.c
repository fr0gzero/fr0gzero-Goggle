#include "ar_vox.h"
#include "ar_fx.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { N = VOX_N };
static const float DIR[8][2] = {{0, 1}, {.70711f, .70711f}, {1, 0}, {.70711f, -.70711f}, {0, -1}, {-.70711f, -.70711f}, {-1, 0}, {-.70711f, .70711f}};   /* where you stand for each of the views: x, z */
static uint8_t look(const vox_view *v, float unit, int q, float x, float y, float z) {   /* x, z from his middle, y up from his feet, in blocks */
    const float u = x * DIR[q][1] - z * DIR[q][0];
    const int i = (int)floorf(u * unit + (float)v[q].x), j = (int)floorf((float)v[q].y - y * unit);
    return i < 0 || j < 0 || i >= v[q].w || j >= v[q].h ? 0 : v[q].ix[j * v[q].w + i];
}
/* the colour of all of a block's pixels in that view, not of one of them: or it is all speckles */
static uint8_t blend(const vox_view *v, float unit, int q, float x, float y, float z, const uint32_t *pal) {
    const float u = (x * DIR[q][1] - z * DIR[q][0]) * unit + (float)v[q].x, w = (float)v[q].y - y * unit, h = unit * .55f;
    int r = 0, g = 0, b = 0, n = 0, best = 0, far = 1 << 30;
    for (int j = (int)floorf(w - h + .5f); (float)j < w + h - .5f + 1e-3f; j++)
        for (int i = (int)floorf(u - h + .5f); (float)i < u + h - .5f + 1e-3f; i++) {
            const uint8_t k = i < 0 || j < 0 || i >= v[q].w || j >= v[q].h ? 0 : v[q].ix[j * v[q].w + i];
            if (k) r += (int)(pal[k] >> 16 & 255), g += (int)(pal[k] >> 8 & 255), b += (int)(pal[k] & 255), n++;
        }
    if (!n) return look(v, unit, q, x, y, z);
    r /= n, g /= n, b /= n;
    for (int k = 1; k < 256 && pal[k]; k++) {
        const int R = r - (int)(pal[k] >> 16 & 255), G = g - (int)(pal[k] >> 8 & 255), B = b - (int)(pal[k] & 255), d = 2 * R * R + 4 * G * G + B * B;
        if (d < far) far = d, best = k;
    }
    return (uint8_t)best;
}
bool vox_make(vox_model *o, const vox_view v[8], float unit, const uint32_t *pal) {
    static uint8_t in[N][N][N];      /* y, z, x */
    const float mid = N * .5f - .5f;
    int n = 0;
    memset(in, 0, sizeof in);
    for (int y = 0; y < N; y++)
        for (int z = 0; z < N; z++)
            for (int x = 0; x < N; x++) {
                int no = 0;   /* the drawings don't quite agree with each other: one of them may be missing it */
                for (int q = 0; q < 8 && no < 2; q++) no += !look(v, unit, q, (float)x - mid, (float)y + .5f, (float)z - mid);
                in[y][z][x] = no < 2;
            }
#define IN(Y, Z, X) ((Y) >= 0 && (Z) >= 0 && (X) >= 0 && (Y) < N && (Z) < N && (X) < N && in[Y][Z][X])
    for (int pass = 0; pass < 2; pass++) {
        n = 0;
        for (int y = 0; y < N; y++)
            for (int z = 0; z < N; z++)
                for (int x = 0; x < N; x++) {
                    if (!in[y][z][x]) continue;
                    const uint8_t open = (uint8_t)((!IN(y, z, x + 1)) | (!IN(y, z, x - 1)) << 1 | (!IN(y + 1, z, x)) << 2 | (!IN(y - 1, z, x)) << 3 | (!IN(y, z + 1, x)) << 4 | (!IN(y, z - 1, x)) << 5);
                    if (!open) continue;
                    if (!pass) { n++; continue; }
                    float g[3] = {0, 0, 0};   /* away from what is round it */
                    for (int c = -2; c <= 2; c++)
                        for (int b = -2; b <= 2; b++)
                            for (int a = -2; a <= 2; a++)
                                if (IN(y + b, z + c, x + a)) g[0] -= (float)a, g[1] -= (float)b, g[2] -= (float)c;
                    const float l = sqrtf(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]) + 1e-3f;
                    for (int k = 0; k < 3; k++) g[k] /= l;
                    int from = 0;
                    float best = -9;
                    for (int q = 0; q < 8; q++) {   /* the view that looks straight at it and has nothing in between. His face is what matters: the front goes first */
                        const uint8_t c = look(v, unit, q, (float)x - mid, (float)y + .5f, (float)z - mid);
                        if (!c) continue;
                        int in_front = 0;
                        for (int s = 1; s < 30 && in_front < 3; s++) in_front += IN(y, z + (int)lrintf(DIR[q][1] * (float)s), x + (int)lrintf(DIR[q][0] * (float)s));
                        const float d = g[0] * DIR[q][0] + g[2] * DIR[q][1] - .5f * (float)in_front + (q ? q & 1 ? 0 : .1f : .45f);
                        if (d > best) best = d, from = q;
                    }
                    const uint8_t colour = blend(v, unit, from, (float)x - mid, (float)y + .5f, (float)z - mid, pal);
                    const float s = .66f + .22f * g[1] + .10f * g[2] - .14f * g[0];   /* the light comes from above, a little from his right */
                    o->b[n++] = (vox_block){(uint8_t)x, (uint8_t)y, (uint8_t)z, colour, open, (uint8_t)lrintf(fmaxf(0, fminf(1, s)) * 7)};
                }
        if (!pass && (n < 20 || !(o->b = malloc((size_t)n * sizeof *o->b)))) return false;
    }
    o->n = n;
    return true;
}
ad_box vox_draw(const ad_plane *p, const vox_model *m, const vox_place *w, const uint32_t (*pal)[256], int thin, float gone, const uint32_t *hot) {
    enum { BINS = 160, MOST = 12000 };
    static const uint8_t THIN[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    static int16_t next[MOST], first[BINS];
    static struct { int16_t x, y, s; } at[MOST];
    float X[N][3], Y[N][3], Z[N][3];
    const ad_box c = p->clip;
    ad_box all = {c.x1, c.y1, c.x0, c.y0};
    for (int i = 0; i < N; i++)
        for (int k = 0; k < 3; k++) {
            const float a = (float)i - (N * .5f - .5f), b = (float)i + .5f;
            X[i][k] = w->o[k] + w->x[k] * a, Y[i][k] = w->y[k] * b, Z[i][k] = w->z[k] * a;
        }
    /* which sides of a block can be seen at all: the ones that look at the camera from where he stands */
    int mine = 0;
    const float *ax[3] = {w->x, w->y, w->z};
    float size = 0, zmin = 1e9f, zmax = 0;
    for (int k = 0; k < 3; k++) {
        const float d = ax[k][0] * w->o[0] + ax[k][1] * w->o[1] + ax[k][2] * w->o[2], l = sqrtf(ax[k][0] * ax[k][0] + ax[k][1] * ax[k][1] + ax[k][2] * ax[k][2]);
        const float r = l * l * N;   /* from close by you can see both a little */
        if (d < r) mine |= 1 << (2 * k);
        if (d > -r) mine |= 2 << (2 * k);
        size = fmaxf(size, l);
    }
    memset(first, 0xff, sizeof first);
    const float reach = size * N * .95f, dist = w->o[2], step = (float)BINS / (2 * reach);
    const float f = fmaxf(hypotf(w->jx[0], w->jx[1]), hypotf(w->jy[0], w->jy[1]));
    for (int i = 0; i < m->n && i < MOST; i++) {
        const vox_block *b = &m->b[i];
        if (!(b->open & mine)) continue;
        const float *a = X[b->x], *e = Y[b->y], *g = Z[b->z];
        const float z = a[2] + e[2] + g[2];
        if (z < w->near) continue;
        const float r = 1 / z, u = (a[0] + e[0] + g[0]) * r, v = (a[1] + e[1] + g[1]) * r;
        const float s = size * f * r * 1.12f + .85f, x = w->cx + w->jx[0] * u + w->jy[0] * v - s * .5f, y = w->cy + w->jx[1] * u + w->jy[1] * v - s * .5f;
        if (!(x < (float)c.x1) || !(y < (float)c.y1) || !(x + s > (float)c.x0) || !(y + s > (float)c.y0)) continue;
        int q = (int)((z - dist + reach) * step);
        q = q < 0 ? 0 : q >= BINS ? BINS - 1 : q;
        at[i].x = (int16_t)floorf(x + .5f), at[i].y = (int16_t)floorf(y + .5f), at[i].s = (int16_t)(floorf(x + s + .5f) - floorf(x + .5f));
        next[i] = first[q], first[q] = (int16_t)i;
        zmin = z < zmin ? z : zmin, zmax = z > zmax ? z : zmax;
    }
    for (int q = BINS - 1; q >= 0; q--)   /* the far ones first */
        for (int i = first[q]; i >= 0; i = next[i]) {
            const vox_block *b = &m->b[i];
            if (thin < 16 && THIN[(b->x & 3) | ((b->y + b->z) & 3) << 2] >= thin) continue;
            const int s = at[i].s < 1 ? 1 : at[i].s;
            const int x0 = at[i].x < c.x0 ? c.x0 : at[i].x, y0 = at[i].y < c.y0 ? c.y0 : at[i].y, x1 = at[i].x + s > c.x1 ? c.x1 : at[i].x + s, y1 = at[i].y + s > c.y1 ? c.y1 : at[i].y + s;
            if (x1 <= x0 || y1 <= y0) continue;
            uint32_t col = pal[b->lit][b->colour], top = pal[b->lit > 5 ? 7 : b->lit + 2][b->colour], low = pal[b->lit < 2 ? 0 : b->lit - 2][b->colour];
            if (gone > 0) {   /* as the flat ones do (ar_game.c): ash, then a line of fire, then nothing */
                const float left = .62f * (float)fx_lump(b->x * 2 + b->z, b->y * 2 + b->z) / 255 + .14f * (float)((uint32_t)i * 2654435761u >> 24) / 255 + .24f * (1 - (float)b->y / N) - (gone * 1.34f - .34f);
                if (left < 0) continue;
                if (left < .34f) col = top = low = hot[left < .03f ? 6 : left < .07f ? 5 : left < .125f ? 4 : (int)b->lit / 3 + (i & 1)];
            }
            const int edge = s >= 6 ? s / 6 : 0;
            for (int y = y0; y < y1; y++) {
                uint32_t *d = p->px + y * p->stride + x0;
                const int in = y - at[i].y;
                const uint32_t k = edge && in < edge && b->open & 4 ? top : edge && in >= s - edge ? low : col;
                for (int x = x0; x < x1; x++) *d++ = k;
            }
            all.x0 = x0 < all.x0 ? x0 : all.x0, all.y0 = y0 < all.y0 ? y0 : all.y0, all.x1 = x1 > all.x1 ? x1 : all.x1, all.y1 = y1 > all.y1 ? y1 : all.y1;
        }
    return all.x1 > all.x0 ? all : (ad_box){0, 0, 0, 0};
}
