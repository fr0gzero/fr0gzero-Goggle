#include "ar_card.h"

#include <math.h>
#include <string.h>

void cd_rim(const uint8_t *ix, int w, int h, int deep, uint8_t *rim) {   /* everything within `deep` of nothing */
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            bool near = x < deep || y < deep || x >= w - deep || y >= h - deep;
            for (int j = y - deep; j <= y + deep && !near; j++)
                for (int i = x - deep; i <= x + deep && !near; i++) near = !ix[j * w + i];
            rim[y * w + x] = near ? ix[y * w + x] : 0;
        }
}
static void at(const float *m, float x, float y, float *u, float *v) {
    const float w = 1 / (m[6] * x + m[7] * y + m[8]);
    *u = (m[0] * x + m[1] * y + m[2]) * w, *v = (m[3] * x + m[4] * y + m[5]) * w;
}
/* the same map with its columns and rows as they lie on the screen: c = (0, 0) of that, dc and dr one column and one row on */
static void turned(const float *H, int w, int h, bool swap, bool fc, bool fr, float *o) {
    const float cx = swap ? 0 : fc ? -1 : 1, cy = swap ? fc ? -1 : 1 : 0, rx = swap ? fr ? -1 : 1 : 0, ry = swap ? 0 : fr ? -1 : 1;
    const float x0 = (swap ? fr : fc) ? (float)w : 0, y0 = (swap ? fc : fr) ? (float)h : 0;
    for (int k = 0; k < 9; k += 3) o[k] = H[k] * cx + H[k + 1] * cy, o[k + 1] = H[k] * rx + H[k + 1] * ry, o[k + 2] = H[k] * x0 + H[k + 1] * y0 + H[k + 2];
}
static inline int32_t fix(float v) { return (int32_t)fmaxf(-1.3e8f, fminf(1.3e8f, v * 4096)); }
static bool lines(cd_card *c, const float *H, int layer, int table) {
    const int n = c->n, m = c->m;
    for (int k = 0; k <= n; k++) {   /* the line between two columns, from the top of the picture to its foot */
        float xa, ya, xb, yb;
        const float w0 = H[6] * (float)k + H[8], w1 = w0 + H[7] * (float)m;
        if (w0 <= 1e-4f || w1 <= 1e-4f) return false;
        at(H, (float)k, 0, &xa, &ya), at(H, (float)k, (float)m, &xb, &yb);
        if (yb - ya < .5f) return false;
        const float s = (xb - xa) / (yb - ya), x = xa + (.5f - ya) * s;   /* a row is looked at in its middle */
        if (!(fabsf(x) < 30000) || !(fabsf(s) < 30)) return false;
        c->xs[layer][k] = fix(s), c->xa[layer][k] = fix(x);
    }
    for (int k = 0; k < n; k++) {
        const float K = (float)k + .5f, A = H[4], B = H[3] * K + H[5], C = H[7], D = H[6] * K + H[8];
        int16_t *t = c->top[table][k];
        for (int j = 0; j <= m; j++) {
            const float y = (A * (float)j + B) / (C * (float)j + D);
            t[j] = (int16_t)(y < -30000 ? -30000 : y > 30000 ? 30000 : (int)floorf(y + .5f));
        }
    }
    return true;
}
bool cd_place(cd_card *c, const cd_pic *p, const float front[9], const float back[9], const int clip[4], const uint32_t tone[3][256], int thin) {
    c->on = false;
    if (p->w < 1 || p->h < 1 || p->w > CD_W || p->h > CD_H || thin <= 0) return false;
    const float w = (float)p->w, h = (float)p->h;
    float q[2][4][2], H[9], x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, apart = 0;
    for (int b = 0; b < (back ? 2 : 1); b++)
        for (int i = 0; i < 4; i++) {
            const float *m = b ? back : front, X = i == 1 || i == 2 ? w : 0, Y = i > 1 ? h : 0;
            if (m[6] * X + m[7] * Y + m[8] <= 1e-4f) return false;
            at(m, X, Y, &q[b][i][0], &q[b][i][1]);
            x0 = fminf(x0, q[b][i][0]), x1 = fmaxf(x1, q[b][i][0]), y0 = fminf(y0, q[b][i][1]), y1 = fmaxf(y1, q[b][i][1]);
            if (b) apart = fmaxf(apart, hypotf(q[1][i][0] - q[0][i][0], q[1][i][1] - q[0][i][1]));
        }
    if (!(x1 > (float)clip[0]) || !(x0 < (float)clip[2]) || !(y1 > (float)clip[1]) || !(y0 < (float)clip[3])) return false;
    /* which way does it lie? Its columns are what crosses a row of the screen; hanging upside down or on its side they are the other way round, or its rows */
    const float *a = q[0][0], *b = q[0][1], *d = q[0][3], *e = q[0][2];
    const float ax = b[0] - a[0] + e[0] - d[0], ay = b[1] - a[1] + e[1] - d[1], dx = d[0] - a[0] + e[0] - b[0], dy = d[1] - a[1] + e[1] - b[1];
    const bool swap = fabsf(ax) * h < fabsf(dx) * w || (fabsf(ax) < 1 && fabsf(ay) > 1);
    const bool fc = (swap ? dx : ax) < 0, fr = (swap ? ay : dy) < 0;
    c->n = swap ? p->h : p->w, c->m = swap ? p->w : p->h;
    if (c->n > CD_W || c->m > CD_H) return false;
    c->sn = (swap ? p->w : 1) * (fc ? -1 : 1), c->sm = (swap ? 1 : p->w) * (fr ? -1 : 1);
    const int px = (swap ? fr : fc) ? p->w - 1 : 0, py = (swap ? fc : fr) ? p->h - 1 : 0;
    c->front = p->ix + py * p->w + px, c->rim = p->rim ? p->rim + py * p->w + px : NULL;
    turned(front, p->w, p->h, swap, fc, fr, H);
    if (!lines(c, H, 0, 0)) return false;
    const float cell = fminf(hypotf(ax, ay) * .5f / w, hypotf(dx, dy) * .5f / h);
    c->layers = !back || !c->rim || apart < 1.2f ? 0 : apart < 5 ? 1 : (int)ceilf(apart / fmaxf(5, cell * 1.3f));
    if (c->layers > CD_BACK) c->layers = CD_BACK;
    if (c->layers) {
        turned(back, p->w, p->h, swap, fc, fr, H);
        if (!lines(c, H, c->layers, 1)) c->layers = 0;
        for (int l = 1; l < c->layers; l++)   /* what lies between, evenly */
            for (int k = 0; k <= c->n; k++) {
                c->xa[l][k] = c->xa[0][k] + (int32_t)((int64_t)(c->xa[c->layers][k] - (int64_t)c->xa[0][k]) * l / c->layers);
                c->xs[l][k] = c->xs[0][k] + (int32_t)((int64_t)(c->xs[c->layers][k] - (int64_t)c->xs[0][k]) * l / c->layers);
            }
    }
    memcpy(c->tone, tone, sizeof c->tone);
    memset(c->now, 0, sizeof c->now), memset(c->lo, 0, sizeof c->lo), memset(c->hi, 0, sizeof c->hi);
    c->a0 = clip[0], c->a1 = clip[2];
    c->x0 = (int)fmaxf((float)clip[0], floorf(x0)), c->x1 = (int)fminf((float)clip[2], ceilf(x1) + 1);
    c->y0 = (int)fmaxf((float)clip[1], floorf(y0)), c->y1 = (int)fminf((float)clip[3], ceilf(y1) + 1);
    c->thin = thin > 16 ? 16 : thin, c->pairs = cell >= 3.4f;
    return c->on = c->y1 > c->y0 && c->x1 > c->x0;
}
bool cd_span(const cd_card *c, int Y, int *x0, int *x1) {
    if (!c->on || Y < c->y0 || Y >= c->y1) return false;
    int32_t lo = INT32_MAX, hi = INT32_MIN;
    for (int l = 0; l <= c->layers; l += c->layers ? c->layers : 1) {
        const int32_t a = c->xa[l][0] + c->xs[l][0] * Y, b = c->xa[l][c->n] + c->xs[l][c->n] * Y;
        lo = a < lo ? a : lo, hi = b > hi ? b : hi;
    }
    int a = (lo >> 12) - 1, b = (hi >> 12) + 2;
    a = a < c->a0 ? c->a0 : a, b = b > c->a1 ? c->a1 : b;
    *x0 = a, *x1 = b;
    return b > a;
}
/* the next pixel of this column that has anything to do with row Y */
static void look_up(cd_card *c, int l, int k, int Y) {
    static const uint8_t THIN[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    const int16_t *t = c->top[0][k], *u = c->top[1][k];
    const int f = l ? l * 256 / c->layers : 0, m = c->m;   /* how far back, of 256 */
#define TOP(J) (f ? t[J] + ((u[J] - t[J]) * f >> 8) : t[J])
    int j = c->now[l][k];
    while (j < m && TOP(j + 1) <= Y) j++;
    while (j > 0 && TOP(j) > Y) j--;
    c->now[l][k] = (uint8_t)(j < m ? j : m - 1);
    c->col[l][k] = 0;
    if (j >= m) { c->lo[l][k] = (int16_t)TOP(m), c->hi[l][k] = INT16_MAX; return; }
    const int from = TOP(j);
    if (from > Y) { c->lo[l][k] = INT16_MIN, c->hi[l][k] = (int16_t)from; return; }
    int to = j + 1;
    const uint8_t *p = (l ? c->rim : c->front) + k * c->sn;
    const uint8_t v = p[j * c->sm];
    if (!v) while (to < m && !p[to * c->sm]) to++;   /* all of the emptiness at once */
    c->lo[l][k] = (int16_t)from, c->hi[l][k] = (int16_t)TOP(to);
#undef TOP
    if (v && (c->thin >= 16 || THIN[(k & 3) | (j & 3) << 2] < c->thin)) c->col[l][k] = c->tone[!l ? 0 : l == c->layers && l > 1 ? 2 : 1][v];
}
void cd_row(cd_card *c, int Y, uint32_t *line) {
    if (!c->on || Y < c->y0 || Y >= c->y1) return;
    const int n = c->n;
    int32_t x[CD_W + 1];
    for (int l = c->layers; l >= 0; l--) {   /* the back first */
        const int32_t *restrict xa = c->xa[l], *restrict xs = c->xs[l], a0 = c->a0, a1 = c->a1;
        for (int k = 0; k <= n; k++) {   /* where every column begins on this row: four at a time */
            const int32_t v = (xa[k] + xs[k] * Y) >> 12, w = v < a0 ? a0 : v;
            x[k] = w > a1 ? a1 : w;
        }
        const int16_t *lo = c->lo[l], *hi = c->hi[l];
        const uint32_t *cols = c->col[l];
        for (int k = 0; k < n; k++) {
            if (Y >= hi[k] || Y < lo[k]) look_up(c, l, k, Y);
            const uint32_t col = cols[k];
            const int e = x[k + 1];
            if (!col) continue;
            for (int i = x[k]; i < e; i++) line[i] = col;
        }
    }
}
