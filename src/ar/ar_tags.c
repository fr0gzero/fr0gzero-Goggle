#include "ar_tags.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

static const uint64_t CODE[100] = {
#include "ar_codes.inc"
};

static inline float at(const ar_img *im, float x, float y) {   /* bilinear; caller keeps it inside */
    const int ix = (int)x, iy = (int)y, fx = (int)((x - (float)ix) * 32), fy = (int)((y - (float)iy) * 32);
    const uint8_t *p = im->px + iy * im->stride + ix, *q = p + im->stride;
    return (float)((p[0] * (32 - fx) + p[1] * fx) * (32 - fy) + (q[0] * (32 - fx) + q[1] * fx) * fy) * (1 / 1024.0f);
}
static bool inside(const ar_img *im, float x, float y, float m) { return x >= m && y >= m && x < (float)im->w - 1 - m && y < (float)im->h - 1 - m; }

/* square (0..1, 0..1) -> picture */
static void homog(const float *u, const float *v, float *H) {
    const float sx = u[0] - u[1] + u[2] - u[3], sy = v[0] - v[1] + v[2] - v[3];
    const float dx1 = u[1] - u[2], dx2 = u[3] - u[2], dy1 = v[1] - v[2], dy2 = v[3] - v[2], d = dx1 * dy2 - dx2 * dy1;
    const float g = (sx * dy2 - dx2 * sy) / d, h = (dx1 * sy - sx * dy1) / d;
    H[0] = u[1] - u[0] + g * u[1], H[1] = u[3] - u[0] + h * u[3], H[2] = u[0];
    H[3] = v[1] - v[0] + g * v[1], H[4] = v[3] - v[0] + h * v[3], H[5] = v[0], H[6] = g, H[7] = h;
}
static void hmap(const float *H, float s, float t, float *x, float *y) {
    const float w = 1 / (H[6] * s + H[7] * t + 1);
    *x = (H[0] * s + H[1] * t + H[2]) * w, *y = (H[3] * s + H[4] * t + H[5]) * w;
}

/* slide each side onto the dark-to-light edge nearest the guess. false = not a marker's outline */
static bool edges(const ar_img *im, float *u, float *v, float slack, float *resid) {
    float L[4][3], rs = 0;
    for (int s = 0; s < 4; s++) {
        const int e = (s + 1) & 3;
        const float dx = u[e] - u[s], dy = v[e] - v[s], len = sqrtf(dx * dx + dy * dy);
        if (len < 8) return false;
        const float tx = dx / len, ty = dy / len, nx = ty, ny = -tx;   /* outward for clockwise corners */
        const float reach = slack < len * .22f ? slack : len * .22f;
        const int n = len < 24 ? 8 : len < 60 ? 12 : 16, steps = (int)ceilf(reach * 2) + 2;
        float px[16], py[16], off[16];
        int k = 0;
        for (int i = 0; i < n; i++) {
            const float f = .1f + .8f * ((float)i + .5f) / (float)n, x = u[s] + dx * f, y = v[s] + dy * f, r0 = (float)steps * .5f + 1;
            if (!inside(im, x - nx * r0, y - ny * r0, 1) || !inside(im, x + nx * r0, y + ny * r0, 1)) continue;
            float g[40], prev2 = at(im, x - nx * r0, y - ny * r0), prev = at(im, x - nx * (r0 - 1), y - ny * (r0 - 1)), best = 0;
            const int m = steps < 38 ? steps : 38;
            int bi = -1;
            for (int j = 0; j <= m; j++) {   /* 1 px steps, central difference */
                const float o = (float)j - r0 + 2, c = at(im, x + nx * o, y + ny * o);
                g[j] = c - prev2, prev2 = prev, prev = c;
                if (g[j] > best) best = g[j], bi = j;
            }
            if (bi < 0 || best < 8) continue;
            float d = (float)bi - r0 + 1;
            if (bi > 0 && bi < m) {
                const float a = g[bi - 1], b = g[bi + 1], q = a - 2 * best + b;
                if (q < -1e-3f) d += .5f * (a - b) / q;
            }
            px[k] = x + nx * d, py[k] = y + ny * d, off[k] = d, k++;
        }
        if (k < n / 2) return false;
        /* line: median offset first, then least squares on what agrees */
        float so[16];
        memcpy(so, off, sizeof(float) * (size_t)k);
        for (int i = 1; i < k; i++) {
            const float t = so[i];
            int j = i;
            for (; j && so[j - 1] > t; j--) so[j] = so[j - 1];
            so[j] = t;
        }
        const float med = so[k / 2];
        float a = tx, b = ty, cx = 0, cy = 0, tol = 1.6f + len * .05f, res = 0;
        int cnt = 0;
        for (int pass = 0; pass < 3; pass++) {
            float mx = 0, my = 0, xx = 0, xy = 0, yy = 0;
            cnt = 0, res = 0;
            for (int i = 0; i < k; i++) {
                const float r = pass ? (px[i] - cx) * -b + (py[i] - cy) * a : off[i] - med;
                if (fabsf(r) > tol) continue;
                mx += px[i], my += py[i], cnt++, res += r * r;
            }
            if (cnt < n / 2) return false;
            mx /= (float)cnt, my /= (float)cnt;
            for (int i = 0; i < k; i++) {
                const float r = pass ? (px[i] - cx) * -b + (py[i] - cy) * a : off[i] - med;
                if (fabsf(r) > tol) continue;
                const float X = px[i] - mx, Y = py[i] - my;
                xx += X * X, xy += X * Y, yy += Y * Y;
            }
            const float th = .5f * atan2f(2 * xy, xx - yy);
            a = cosf(th), b = sinf(th), cx = mx, cy = my;
            tol = pass ? .7f : 1.1f;
        }
        if (fabsf(a * tx + b * ty) < .93f) return false;   /* turned too far from the guess */
        L[s][0] = -b, L[s][1] = a, L[s][2] = b * cx - a * cy, rs += res / (float)cnt;
    }
    for (int s = 0; s < 4; s++) {   /* corner s = side s-1 meets side s */
        const float *p = L[(s + 3) & 3], *q = L[s], d = p[0] * q[1] - p[1] * q[0];
        if (fabsf(d) < .15f) return false;
        const float x = (p[1] * q[2] - p[2] * q[1]) / d, y = (p[2] * q[0] - p[0] * q[2]) / d;
        if (hypotf(x - u[s], y - v[s]) > slack * 2 + 4) return false;
        u[s] = x, v[s] = y;
    }
    *resid = sqrtf(rs * .25f);
    return true;
}
/* read the 36 cells. returns contrast, negative if it can't be a marker */
static float cells(const ar_img *im, const float *u, const float *v, uint64_t *code) {
    float H[8], x, y, wht = 0, blk = 0, c[36];
    homog(u, v, H);
    for (int i = 0; i < 8; i++) {   /* the black frame, and the white paper just outside it */
        const float t = ((float)i + .5f) / 8;
        const float bk[4][2] = {{t, .0625f}, {t, .9375f}, {.0625f, t}, {.9375f, t}}, wh[4][2] = {{t, -.07f}, {t, 1.07f}, {-.07f, t}, {1.07f, t}};
        for (int k = 0; k < 4; k++) {
            hmap(H, bk[k][0], bk[k][1], &x, &y);
            if (!inside(im, x, y, 0)) return -1;
            blk += at(im, x, y);
            hmap(H, wh[k][0], wh[k][1], &x, &y);
            if (!inside(im, x, y, 0)) return -1;
            wht += at(im, x, y);
        }
    }
    wht /= 32, blk /= 32;
    if (wht - blk < 14) return -1;
    for (int i = 0; i < 36; i++) {
        hmap(H, ((float)(i % 6) + 1.5f) / 8, ((float)(i / 6) + 1.5f) / 8, &x, &y);
        c[i] = at(im, x, y);
    }
    /* small markers blur: undo part of what each cell's neighbours leak into it */
    const float side = hypotf(u[1] - u[0], v[1] - v[0]), k = side < 56 ? .12f * (56 - side) / 32 + .04f : 0, mid = .5f * (wht + blk);
    uint64_t z = 0;
    for (int i = 0; i < 36; i++) {
        const int X = i % 6, Y = i / 6;
        const float l = X ? c[i - 1] : blk, r = X < 5 ? c[i + 1] : blk, t = Y ? c[i - 6] : blk, b = Y < 5 ? c[i + 6] : blk;
        const float q = c[i] + k * (4 * c[i] - l - r - t - b);
        z = z << 1 | (q > mid);
    }
    *code = z;
    return wht - blk;
}
uint64_t ar_tag_code(int id) { return id >= 0 && id < 100 ? CODE[id] : 0; }
static int ham(uint64_t a) { return __builtin_popcountll(a); }

bool ar_tag_guided(const ar_img *im, int id, float u[4], float v[4], float slack, float *quality) {
    float a[4], b[4], r;
    uint64_t code;
    if (id < 0 || id > 99) return false;
    memcpy(a, u, sizeof a), memcpy(b, v, sizeof b);
    if (!edges(im, a, b, slack, &r)) return false;
    if (slack > 2.5f && !edges(im, a, b, 2, &r)) return false;   /* second look from the better guess */
    if (cells(im, a, b, &code) < 0 || ham(code ^ CODE[id]) > 4) return false;
    memcpy(u, a, sizeof a), memcpy(v, b, sizeof b);
    *quality = r;
    return true;
}

/* ------------------------------------------------------------------ search */
#define SW 480
#define SH 300
#define MAXC 3000
static uint64_t rot90(uint64_t c) {   /* the same marker, starting from the next corner clockwise */
    uint64_t o = 0;
    for (int y = 0; y < 6; y++)
        for (int x = 0; x < 6; x++) {
            const int sx = 5 - y, sy = x;   /* cell (x,y) of the turned view */
            o = o << 1 | (c >> (35 - (sy * 6 + sx)) & 1);
        }
    return o;
}
typedef struct { int16_t x0, y0, x1, y1; int n; } blob;
typedef struct { int16_t y, a, b; int32_t c; } run_t;
static int find(int32_t *p, int i) {
    while (p[i] != i) p[i] = p[p[i]], i = p[i];
    return i;
}
int ar_tags_search(const ar_img *im, const ar_img *full, const int *want, int nw, ar_tag *out, int max) {
    static uint8_t lo[SH / 6 + 2][SW / 6 + 2], hi[SH / 6 + 2][SW / 6 + 2];   /* one caller, one thread */
    static run_t R[24000];
    static int32_t par[24000];
    static blob B[24000];
    const int w = im->w < SW ? im->w : SW, h = im->h < SH ? im->h : SH, tw = w / 6, th = h / 6;
    int nr = 0, found = 0;
    /* How dark is black? Between the darkest and the brightest nearby. A small, blurred marker's frame is a good bit lighter than that: at 45% it falls
     * apart, at 60% it holds. But one that hangs in a dark place grows into it at 60%. So: one search this way, the next that way (8.2's two recorded
     * flights: found in 26% more pictures on MK5-1, twice as many of the smallest) */
    static bool turn;
    const int cut = (turn = !turn) ? 60 : 45;
    /* darkest and brightest of every 6 x 6 tile: six rows squeezed into one first (16 pixels per instruction), then sideways */
    for (int ty = 0; ty < th; ty++) {
        uint8_t mn[SW], mx[SW];
        memset(mn, 255, sizeof mn), memset(mx, 0, sizeof mx);
        for (int y = 0; y < 6; y++) {
            const uint8_t *restrict p = im->px + (ty * 6 + y) * im->stride;
            for (int x = 0; x < SW; x++) mn[x] = p[x] < mn[x] ? p[x] : mn[x];
            for (int x = 0; x < SW; x++) mx[x] = p[x] > mx[x] ? p[x] : mx[x];
        }
        for (int tx = 0; tx < tw; tx++) {
            const uint8_t *p = mn + tx * 6, *q = mx + tx * 6;
            uint8_t a = 255, b = 0;
            for (int x = 0; x < 6; x++) a = p[x] < a ? p[x] : a, b = q[x] > b ? q[x] : b;
            lo[ty][tx] = a, hi[ty][tx] = b;
        }
    }
    /* dark runs, joined to the row above */
    int prev = 0, prevn = 0;
    uint8_t thr[SW], dark[SW + 8];   /* a pixel is dark when it is below thr; 0 = nothing here worth a look */
    memset(thr, 0, sizeof thr), memset(dark, 0, sizeof dark);
    for (int y = 0; y < th * 6; y++) {
        const uint8_t *restrict p = im->px + y * im->stride;
        const int ty = y / 6, start = nr;
        if (y % 6 == 0) {
            uint8_t cl[SW / 6 + 2], ch[SW / 6 + 2];
            for (int i = 0; i < tw; i++) {
                cl[i] = lo[ty][i], ch[i] = hi[ty][i];
                if (ty) cl[i] = lo[ty - 1][i] < cl[i] ? lo[ty - 1][i] : cl[i], ch[i] = hi[ty - 1][i] > ch[i] ? hi[ty - 1][i] : ch[i];
                if (ty + 1 < th) cl[i] = lo[ty + 1][i] < cl[i] ? lo[ty + 1][i] : cl[i], ch[i] = hi[ty + 1][i] > ch[i] ? hi[ty + 1][i] : ch[i];
            }
            for (int tx = 0; tx < tw; tx++) {
                int a = cl[tx], b = ch[tx];
                if (tx) a = cl[tx - 1] < a ? cl[tx - 1] : a, b = ch[tx - 1] > b ? ch[tx - 1] : b;
                if (tx + 1 < tw) a = cl[tx + 1] < a ? cl[tx + 1] : a, b = ch[tx + 1] > b ? ch[tx + 1] : b;
                memset(thr + tx * 6, b - a < 22 ? 0 : a + (b - a) * cut / 100 + 1, 6);
            }
        }
        for (int x = 0; x < SW; x++) dark[x] = p[x] < thr[x] ? 255 : 0;
        /* only the places where dark starts or stops matter: eight pixels at a time until one turns up */
        const int e = tw * 6;
        for (int x = 0; x < e;) {
            uint64_t z;
            memcpy(&z, dark + x, 8);
            if (!z) { x += 8; continue; }
            x += __builtin_ctzll(z) >> 3;
            if (x >= e) break;
            const int open = x;
            for (; x < e; x += 8) {
                memcpy(&z, dark + x, 8);
                if (~z) { x += __builtin_ctzll(~z) >> 3; break; }
            }
            if (x > e) x = e;
            if (nr < 24000) R[nr].y = (int16_t)y, R[nr].a = (int16_t)open, R[nr].b = (int16_t)(x - 1), par[nr] = nr, nr++;
        }
        for (int i = start, j = prev; i < nr && j < prev + prevn;) {
            if (R[i].a <= R[j].b && R[j].a <= R[i].b) {
                const int a = find(par, i), b = find(par, j);
                if (a != b) par[a > b ? a : b] = a > b ? b : a;
            }
            if (R[i].b < R[j].b) i++;
            else j++;
        }
        prev = start, prevn = nr - start;
    }
    for (int i = 0; i < nr; i++) B[i] = (blob){32767, 32767, -1, -1, 0};
    for (int i = 0; i < nr; i++) {
        const int c = find(par, i);
        blob *b = &B[c];
        R[i].c = c;
        if (R[i].a < b->x0) b->x0 = R[i].a;
        if (R[i].b > b->x1) b->x1 = R[i].b;
        if (R[i].y < b->y0) b->y0 = R[i].y;
        if (R[i].y > b->y1) b->y1 = R[i].y;
        b->n += R[i].b - R[i].a + 1;
    }
    for (int c = 0; c < nr && found < max; c++) {
        const blob b = B[c];
        const int bw = b.x1 - b.x0 + 1, bh = b.y1 - b.y0 + 1;
        if (b.n < 20 || bw < 7 || bh < 7 || bw > 5 * bh || bh > 5 * bw || b.x0 < 2 || b.y0 < 2 || b.x1 > w - 3 || b.y1 > h - 3 || b.n < bw * bh / 6) continue;
        /* four corners: farthest from the middle, farthest from that, then farthest either side of that diagonal */
        const float mx = (float)(b.x0 + b.x1) * .5f, my = (float)(b.y0 + b.y1) * .5f;
        float P[4][2] = {{0}}, d0 = -1, d1 = -1, d2 = 0, d3 = 0;
        /* runs of one shape are spread through the list but lie within its rows: walk from its first run */
        int first = c, last = c;
        while (last + 1 < nr && R[last + 1].y <= b.y1) last++;
        for (int pass = 0; pass < 3; pass++)
            for (int i = first; i <= last; i++) {
                if (R[i].c != c) continue;
                for (int e = 0; e < 2; e++) {
                    const float x = (float)(e ? R[i].b : R[i].a), y = (float)R[i].y;
                    if (pass == 0) {
                        const float d = (x - mx) * (x - mx) + (y - my) * (y - my);
                        if (d > d0) d0 = d, P[0][0] = x, P[0][1] = y;
                    } else if (pass == 1) {
                        const float d = (x - P[0][0]) * (x - P[0][0]) + (y - P[0][1]) * (y - P[0][1]);
                        if (d > d1) d1 = d, P[2][0] = x, P[2][1] = y;
                    } else {
                        const float d = (P[2][0] - P[0][0]) * (y - P[0][1]) - (P[2][1] - P[0][1]) * (x - P[0][0]);
                        if (d < d2) d2 = d, P[1][0] = x, P[1][1] = y;
                        if (d > d3) d3 = d, P[3][0] = x, P[3][1] = y;
                    }
                }
            }
        if (d1 < 60 || d2 > -.25f * d1 * .5f || d3 < .25f * d1 * .5f) continue;   /* too thin for a square */
        float u[4], v[4], r;
        for (int i = 0; i < 4; i++) u[i] = P[i][0], v[i] = P[i][1];   /* 0,1,2,3 is clockwise on screen (y down) by construction of the signs */
        const ar_img *use = im;
        float slack = 2.5f;
        if (full) {
            for (int i = 0; i < 4; i++) u[i] = u[i] * 2 + .5f, v[i] = v[i] * 2 + .5f;
            use = full, slack = 5;
        }
        if (!edges(use, u, v, slack, &r) || !edges(use, u, v, 2, &r)) continue;
        uint64_t code;
        if (cells(use, u, v, &code) < 0) continue;
        int bi = -1, br = 0, bd = 3;
        uint64_t q = code;
        for (int t = 0; t < 4; t++, q = rot90(q))
            for (int i = 0; i < nw; i++) {
                const int d = want[i] >= 0 && want[i] < 100 ? ham(q ^ CODE[want[i]]) : 99;
                if (d < bd) bd = d, bi = want[i], br = t;
            }
        if (bi < 0) continue;
        bool dup = false;
        for (int i = 0; i < found; i++) dup |= out[i].id == bi;
        if (dup) continue;
        ar_tag *o = &out[found++];
        o->id = bi, o->quality = r;
        for (int i = 0; i < 4; i++) o->u[i] = u[(i + br) & 3], o->v[i] = v[(i + br) & 3];
    }
    return found;
}
