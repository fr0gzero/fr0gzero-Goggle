#include "ar_tags.h"

#include <math.h>
#include <stddef.h>
#include <string.h>
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif

static const uint64_t CODE[100] = {
#include "ar_codes.inc"
};

static inline int at_(const ar_img *im, int x, int y) {   /* bilinear, times 1024; x and y in 1/32 of a pixel; caller keeps it inside */
    const int fx = x & 31, fy = y & 31;
    const uint8_t *p = im->px + (y >> 5) * im->stride + (x >> 5), *q = p + im->stride;
    const int a = (p[0] << 5) + (p[1] - p[0]) * fx, b = (q[0] << 5) + (q[1] - q[0]) * fx;
    return (a << 5) + (b - a) * fy;
}
static inline float at(const ar_img *im, float x, float y) { return (float)at_(im, (int)(x * 32), (int)(y * 32)) * (1 / 1024.0f); }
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
        const int n = len < 24 || slack > 3 ? 8 : len < 60 ? 12 : 16, steps = (int)ceilf(reach * 2) + 2;
        float px[16], py[16], off[16];
        int k = 0;
        for (int i = 0; i < n; i++) {
            const float f = .1f + .8f * ((float)i + .5f) / (float)n, x = u[s] + dx * f, y = v[s] + dy * f, r0 = (float)steps * .5f + 1;
            if (!inside(im, x - nx * r0, y - ny * r0, 1) || !inside(im, x + nx * r0, y + ny * r0, 1)) continue;
            const int DX = (int)(nx * 1024), DY = (int)(ny * 1024), m = steps < 38 ? steps : 38;
            int X = (int)((x - nx * r0) * 1024), Y = (int)((y - ny * r0) * 1024), prev2 = at_(im, X >> 5, Y >> 5), prev = (X += DX, Y += DY, at_(im, X >> 5, Y >> 5)), top = 0, bi = -1, g[40];
            for (int j = 0; j <= m; j++) {   /* 1 px steps, central difference */
                X += DX, Y += DY;
                const int c = at_(im, X >> 5, Y >> 5);
                g[j] = c - prev2, prev2 = prev, prev = c;
                if (g[j] > top) top = g[j], bi = j;
            }
            const float best = (float)top * (1 / 1024.f);
            if (bi < 0 || best < 8) continue;
            float d = (float)bi - r0 + 1;
            if (bi > 0 && bi < m) {
                const float a = (float)g[bi - 1] * (1 / 1024.f), b = (float)g[bi + 1] * (1 / 1024.f), q = a - 2 * best + b;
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
/* the 36 cells, as bright as they are, and what frame and paper are like. returns contrast, negative if it can't be a marker */
static float cells(const ar_img *im, const float *u, const float *v, float c[36], float *black, float *white) {
    float H[8], x, y, wht = 0, blk = 0;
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
    *white = wht /= 32, *black = blk /= 32;
    for (int i = 0; i < 36; i++) {
        hmap(H, ((float)(i % 6) + 1.5f) / 8, ((float)(i / 6) + 1.5f) / 8, &x, &y);
        c[i] = at(im, x, y);
    }
    return wht - blk;
}
/* Before any real work: is it dark just inside this outline and lighter just outside it, on two sides at least? A shelf of books has a hundred dark things that
 * aren't, and telling so by sliding their sides about took half the time of a search. Lenient: the corners are only roughly known here */
#ifndef NICE
#define NICE 3
#define SIDES 2
#endif
static bool framed(const ar_img *im, const float *u, const float *v) {
    float H[8];
    int good = 0, all = 0;
    homog(u, v, H);
    for (int k = 0; k < 4; k++) {
        int d = 0;
        for (int i = 0; i < 5; i++) {
            static const float T[5] = {.12f, .31f, .5f, .69f, .88f}, IN[4] = {.0625f, .9375f, .0625f, .9375f}, OUT[4] = {-.09f, 1.09f, -.09f, 1.09f};
            float x, y, z, w;
            if (k < 2) hmap(H, T[i], IN[k], &x, &y), hmap(H, T[i], OUT[k], &z, &w);
            else hmap(H, IN[k], T[i], &x, &y), hmap(H, OUT[k], T[i], &z, &w);
            if (!inside(im, x, y, 0) || !inside(im, z, w, 0)) return false;   /* cells() would say no as well */
            d += at_(im, (int)(z * 32), (int)(w * 32)) - at_(im, (int)(x * 32), (int)(y * 32));
        }
        good += d > NICE * 5 * 1024, all += d;
    }
    return good >= SIDES && all > 3 * 20 * 1024;
}
/* yes or no for each of them */
static uint64_t bits(const float *u, const float *v, const float c[36], float blk, float wht) {
    /* small markers blur: undo part of what each cell's neighbours leak into it */
    const float side = hypotf(u[1] - u[0], v[1] - v[0]), k = side < 56 ? .12f * (56 - side) / 32 + .04f : 0, mid = .5f * (wht + blk);
    uint64_t z = 0;
    for (int i = 0; i < 36; i++) {
        const int X = i % 6, Y = i / 6;
        const float l = X ? c[i - 1] : blk, r = X < 5 ? c[i + 1] : blk, t = Y ? c[i - 6] : blk, b = Y < 5 ? c[i + 6] : blk;
        const float q = c[i] + k * (4 * c[i] - l - r - t - b);
        z = z << 1 | (q > mid);
    }
    return z;
}
uint64_t ar_tag_code(int id) { return id >= 0 && id < 100 ? CODE[id] : 0; }
static int ham(uint64_t a) { return __builtin_popcountll(a); }

bool ar_tag_guided(const ar_img *im, int id, float u[4], float v[4], float slack, float *quality) {
    float a[4], b[4], r;
    float c[36], blk, wht;
    if (id < 0 || id > 99) return false;
    memcpy(a, u, sizeof a), memcpy(b, v, sizeof b);
    if (!edges(im, a, b, slack, &r)) return false;
    if (slack > 2.5f && !edges(im, a, b, 2, &r)) return false;   /* second look from the better guess */
    if (cells(im, a, b, c, &blk, &wht) < 14 || ham(bits(a, b, c, blk, wht) ^ CODE[id]) > 4) return false;
    memcpy(u, a, sizeof a), memcpy(v, b, sizeof b);
    *quality = r;
    return true;
}

/* ------------------------------------------------------------------ search */
#define TL 4                      /* the size of a tile */
#define SW 480
#define SH 300
#define MAXC 3000

#ifdef __ARM_NEON
/* Four rows by 16 columns. Combine vertical extrema, then adjacent pairs.
 * Add in 16-bit lanes so that a white 4x4 tile sums to 4080 exactly. */
typedef struct { uint8x8_t lo, hi; uint16x4_t sum; } tile4;
static inline tile4 four_tiles(const uint8_t *p, int stride) {
    const uint8x16_t a = vld1q_u8(p), b = vld1q_u8(p + stride);
    const uint8x16_t c = vld1q_u8(p + 2 * stride), d = vld1q_u8(p + 3 * stride);
    const uint8x16_t lo = vminq_u8(vminq_u8(a, b), vminq_u8(c, d));
    const uint8x16_t hi = vmaxq_u8(vmaxq_u8(a, b), vmaxq_u8(c, d));
    const uint16x8_t ab = vpadalq_u8(vpaddlq_u8(a), b);
    const uint16x8_t cd = vpadalq_u8(vpaddlq_u8(c), d);
    const uint16x8_t pairs = vaddq_u16(ab, cd);
    return (tile4){vpmin_u8(vget_low_u8(lo), vget_high_u8(lo)),
                   vpmax_u8(vget_low_u8(hi), vget_high_u8(hi)),
                   vpadd_u16(vget_low_u16(pairs), vget_high_u16(pairs))};
}
/* Eight overlapping 3x3 neighbourhoods, with repeated columns at the edges.
 * Q15 reciprocals are rounded up. On these bounded ranges they give exactly
 * the scalar integer quotients: 2295 / 9 and 255 * 9 / 20 at most. */
static inline uint8x8_t threshold8(const uint8_t *lo, const uint8_t *hi, const uint16_t *sum, bool mean) {
    const uint8x8_t a = vmin_u8(vmin_u8(vld1_u8(lo), vld1_u8(lo + 1)), vld1_u8(lo + 2));
    const uint8x8_t b = vmax_u8(vmax_u8(vld1_u8(hi), vld1_u8(hi + 1)), vld1_u8(hi + 2));
    const uint8x8_t d = vsub_u8(b, a);
    if (mean) {
        const uint16x8_t s = vaddq_u16(vaddq_u16(vld1q_u16(sum), vld1q_u16(sum + 1)), vld1q_u16(sum + 2));
        const int16x8_t q = vqdmulhq_n_s16(vreinterpretq_s16_u16(s), 3641);
        return vand_u8(vcge_u8(d, vdup_n_u8(12)), vqmovun_s16(vsubq_s16(q, vdupq_n_s16(5))));
    }
    const int16x8_t q = vqdmulhq_n_s16(vreinterpretq_s16_u16(vmovl_u8(d)), 14746);
    return vand_u8(vcge_u8(d, vdup_n_u8(22)), vadd_u8(vadd_u8(a, vdup_n_u8(1)), vmovn_u16(vreinterpretq_u16_s16(q))));
}
#endif
/* Which one is it? Not by the cells one at a time, black or white: a small or a shaken one has a few that could be either. All 36 together against every sheet it can
 * be, whatever the light: how alike are they (1 = just so)? The best has to be good, and plainly better than the next one. */
static float alike(const float c[36], const int *want, int nw, int *id, int *turned, float *next) {
    float w[36], m = 0, s = 0, best = -1, second = -1;
    for (int i = 0; i < 36; i++) m += c[i];
    m /= 36;
    for (int i = 0; i < 36; i++) w[i] = c[i] - m, s += w[i] * w[i];
    *id = -1, *turned = 0, *next = -1;
    if (s < 36 * 6) return -1;   /* all the same */
    s = 1 / sqrtf(s);
    for (int t = 0; t < 4; t++) {
        float q[36], sum[6][64];
        for (int y = 0; y < 6; y++)   /* its cells as they would be if it hung turned t times */
            for (int x = 0; x < 6; x++) q[y * 6 + x] = w[t == 0 ? y * 6 + x : t == 1 ? x * 6 + 5 - y : t == 2 ? (5 - y) * 6 + 5 - x : (5 - x) * 6 + y];
        for (int r = 0; r < 6; r++) {   /* six cells at a time: 35 sheets share these sums */
            sum[r][0] = 0;
            for (int k = 0; k < 6; k++)
                for (int z = 0; z < 1 << k; z++) sum[r][1 << k | z] = sum[r][z] + q[r * 6 + 5 - k];
        }
        for (int i = 0; i < nw; i++) {
            if (want[i] < 0 || want[i] > 99) continue;
            const uint64_t z = CODE[want[i]];
            const int n = ham(z);
            float a = 0;
            for (int r = 0; r < 6; r++) a += sum[r][z >> (30 - 6 * r) & 63];
            a *= s / sqrtf((float)n * (float)(36 - n) / 36);
            if (a > best) second = want[i] == *id ? second : best, best = a, *id = want[i], *turned = t;
            else if (a > second && want[i] != *id) second = a;
        }
    }
    *next = second;
    return best;
}
/* Its corners are only roughly known, but which sheet it should be is: slide them about until the whole print lies on the picture, paper, frame and cells. Says how well */
static float line_up(const ar_img *im, int id, int turned, float *u, float *v) {
    float w[100], ww = 0, m = 0, best = -1, step = hypotf(u[2] - u[0], v[2] - v[0]) * .05f;
    const uint64_t code = CODE[id];
    for (int i = 0; i < 100; i++) {
        const int X = i % 10 - 1, Y = i / 10 - 1;
        if (X < 0 || Y < 0 || X > 7 || Y > 7) { w[i] = 1, m += 1; continue; }
        int x = X, y = Y;
        for (int t = 0; t < (4 - turned) % 4; t++) { const int q = x; x = 7 - y, y = q; }
        w[i] = x == 0 || y == 0 || x == 7 || y == 7 || !(code >> (35 - ((y - 1) * 6 + x - 1)) & 1) ? 0.f : 1.f, m += w[i];
    }
    m /= 100;
    for (int i = 0; i < 100; i++) w[i] -= m, ww += w[i] * w[i];
    float U[4], V[4];
    memcpy(U, u, sizeof U), memcpy(V, v, sizeof V);
    for (int round = 0, k = -1; round < 5;) {   /* one corner at a time, one way at a time, k = -1: as it is */
        float H[8], z = 0, zz = 0, wz = 0;
        const int c = k >> 2;
        const float ou = k < 0 ? 0 : U[c], ov = k < 0 ? 0 : V[c];
        if (k >= 0) U[c] += (k & 3) == 0 ? step : (k & 3) == 1 ? -step : 0, V[c] += (k & 3) == 2 ? step : (k & 3) == 3 ? -step : 0;
        homog(U, V, H);
        int i = 0;
        for (; i < 100; i++) {
            const int X = i % 10 - 1, Y = i / 10 - 1;
            float x, y;
            hmap(H, X < 0 ? -.05f : X > 7 ? 1.05f : ((float)X + .5f) / 8, Y < 0 ? -.05f : Y > 7 ? 1.05f : ((float)Y + .5f) / 8, &x, &y);
            if (!inside(im, x, y, 0)) break;
            const float q = at(im, x, y);
            z += q, zz += q * q, wz += w[i] * q;
        }
        const float var = zz - z * z / 100, q = i < 100 || var < 400 ? -1 : wz / sqrtf(var * ww);
        const bool good = q > best + (k < 0 ? 0 : .001f);
        if (good) best = q;
        else if (k >= 0) U[c] = ou, V[c] = ov;
        if (k < 0 && best < .3f) return best;
        if (good && k >= 0) continue;   /* again the same way */
        if (++k == 16) k = 0, round++, step *= .6f;
    }
    memcpy(u, U, sizeof U), memcpy(v, V, sizeof V);
    return best;
}
#ifndef LIKE1
#define LIKE1 .55f
#define NEXT1 .06f
#define LIKE2 .82f
#endif
typedef struct { int16_t x0, y0, x1, y1; int n; } blob;
typedef struct { int16_t y, a, b; } run_t;
static int find(int32_t *p, int i) {
    while (p[i] != i) p[i] = p[p[i]], i = p[i];
    return i;
}
int ar_tags_search(const ar_img *im, const ar_img *full, const int *want, int nw, ar_tag *out, int max) {
    static uint8_t lo[SH / TL + 2][SW / TL + 2], hi[SH / TL + 2][SW / TL + 2], av[SH / TL + 2][SW / TL + 2];   /* one caller, one thread */
    static run_t R[24000];
    static int32_t par[24000];
    static blob B[24000];
    static int32_t more[24000], head[24000];   /* the runs of one shape, one after the other */
    if (!im || !im->px || im->w < TL || im->h < TL || im->stride < im->w) return 0;
    const int w = im->w < SW ? im->w : SW, h = im->h < SH ? im->h : SH, tw = w / TL, th = h / TL;
    const float times = full && full->w >= 4 * im->w ? 4 : 2;
    int nr = 0, found = 0;
    /* How dark is black? Darker than what is round about, on average: that finds a faint frame, a small one, one on a dark wall and one in the sun. One time in four
     * the other way, nearer to the darkest there than to the brightest: that holds for a big one, and for one with little paper round it. */
    static uint8_t turn[2];
    const bool mean = ++turn[full != NULL] & 3;
    /* Min, max and truncated mean of each 4x4 tile. The two 480x300 search
     * paths can reduce all the way to tiles without spilling whole rows. */
    for (int ty = 0; ty < th; ty++) {
        const uint8_t *row = im->px + ty * TL * im->stride;
        int tx = 0;
#ifdef __ARM_NEON
        for (; tx + 8 <= tw; tx += 8) {
            const uint8_t *p = row + tx * TL;
            const tile4 a = four_tiles(p, im->stride), b = four_tiles(p + 16, im->stride);
            vst1_u8(lo[ty] + tx, vpmin_u8(a.lo, b.lo));
            vst1_u8(hi[ty] + tx, vpmax_u8(a.hi, b.hi));
            vst1_u8(av[ty] + tx, vshrn_n_u16(vcombine_u16(a.sum, b.sum), 4));
        }
#endif
        for (; tx < tw; tx++) {
            int mn = 255, mx = 0, sum = 0;
            for (int dy = 0; dy < TL; dy++) {
                const uint8_t *p = row + dy * im->stride + tx * TL;
                for (int dx = 0; dx < TL; dx++) {
                    if (p[dx] < mn) mn = p[dx];
                    if (p[dx] > mx) mx = p[dx];
                    sum += p[dx];
                }
            }
            lo[ty][tx] = (uint8_t)mn, hi[ty][tx] = (uint8_t)mx, av[ty][tx] = (uint8_t)(sum >> 4);
        }
    }
    /* dark runs, joined to the row above */
    int prev = 0, prevn = 0;
    uint8_t thr[SW], above[SW] = {0}, dark[SW + 8];   /* a pixel is dark when it is below thr; 0 = nothing here worth a look */
    memset(thr, 0, sizeof thr), memset(dark, 0, sizeof dark);
    for (int y = 0; y < th * TL; y++) {
        const uint8_t *restrict p = im->px + y * im->stride;
        const int ty = y / TL, start = nr;
        if (y % TL == 0) {
            uint8_t cl[SW / TL + 2], ch[SW / TL + 2];
            uint16_t cs[SW / TL + 2];
            const int up = ty ? ty - 1 : ty, dn = ty + 1 < th ? ty + 1 : ty;
            for (int i = 0; i < tw; i++) {
                const uint8_t a = lo[up][i] < lo[ty][i] ? lo[up][i] : lo[ty][i], b = hi[up][i] > hi[ty][i] ? hi[up][i] : hi[ty][i];
                cl[i+1] = lo[dn][i] < a ? lo[dn][i] : a, ch[i+1] = hi[dn][i] > b ? hi[dn][i] : b, cs[i+1] = (uint16_t)(av[up][i] + av[ty][i] + av[dn][i]);
            }
            if (tw < 1) return 0;
            cl[0] = cl[1], ch[0] = ch[1], cs[0] = cs[1];
            cl[tw+1] = cl[tw], ch[tw+1] = ch[tw], cs[tw+1] = cs[tw];
            int tx = 0;
#ifdef __ARM_NEON
            for (; tx + 8 <= tw; tx += 8) {
                const uint8x8_t z = threshold8(cl + tx, ch + tx, cs + tx, mean);
                const uint8x8x4_t copies = {{z, z, z, z}};
                vst4_u8(thr + tx * TL, copies);
            }
#endif
            for (; tx < tw; tx++) {
                const int l = tx, m = tx + 1, r = tx + 2;
                int a = cl[l] < cl[r] ? cl[l] : cl[r], b = ch[l] > ch[r] ? ch[l] : ch[r];
                a = cl[m] < a ? cl[m] : a, b = ch[m] > b ? ch[m] : b;
                int z = 0;
                if (!mean) z = b - a < 22 ? 0 : a + (b - a) * 45 / 100 + 1;
                else if (b - a >= 12) z = (cs[l] + cs[m] + cs[r]) / 9 - 5;
                memset(thr + tx * TL, z < 0 ? 0 : z, TL);
            }
        }
        for (int x = 0; x < w; x++) dark[x] = p[x] < thr[x] ? 255 : 0;
        /* A speck with nothing dark beside, above or below it is noise. A bare wall has thousands, and each costs as much as a side of a sheet.
         * Below: against this row's own limits, which is near enough */
        if (y + 1 < th * TL) {
            const uint8_t *restrict n = p + im->stride;
            uint8_t in[SW + 8];
            memcpy(in, dark, (size_t)w);
            for (int x = 1; x < w - 1; x++) dark[x] = in[x] & (uint8_t)(in[x - 1] | in[x + 1] | above[x] | (n[x] < thr[x] ? 255 : 0));
            memcpy(above, in, (size_t)w);
        }
        /* only the places where dark starts or stops matter: eight pixels at a time until one turns up */
        const int e = tw * TL;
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
    for (int i = 0; i < nr; i++) B[i] = (blob){32767, 32767, -1, -1, 0}, head[i] = -1;
    for (int i = nr - 1; i >= 0; i--) {
        const int c = find(par, i);
        blob *b = &B[c];
        more[i] = head[c], head[c] = i;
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
        /* four corners: farthest from the middle, farthest from that, then farthest either side of that diagonal. In half pixels, whole numbers */
        const int mx = b.x0 + b.x1, my = b.y0 + b.y1;
        int Q[4][2] = {{0}}, D0 = -1, D1 = -1, D2 = 0, D3 = 0;
        for (int i = head[c]; i >= 0; i = more[i]) {
            const int y = 2 * R[i].y - my, l = 2 * R[i].a - mx, r_ = 2 * R[i].b - mx, x = l * l >= r_ * r_ ? 0 : 1, z = x ? r_ : l, d = z * z + y * y;
            if (d > D0) D0 = d, Q[0][0] = x ? R[i].b : R[i].a, Q[0][1] = R[i].y;
        }
        for (int i = head[c]; i >= 0; i = more[i]) {
            const int y = R[i].y - Q[0][1], l = R[i].a - Q[0][0], r_ = R[i].b - Q[0][0], x = l * l >= r_ * r_ ? 0 : 1, z = x ? r_ : l, d = z * z + y * y;
            if (d > D1) D1 = d, Q[2][0] = x ? R[i].b : R[i].a, Q[2][1] = R[i].y;
        }
        for (int i = head[c], X = Q[2][0] - Q[0][0], Y = Q[2][1] - Q[0][1]; i >= 0; i = more[i]) {
            const int k = X * (R[i].y - Q[0][1]), l = k - Y * (R[i].a - Q[0][0]), r_ = k - Y * (R[i].b - Q[0][0]);
            if (l < D2) D2 = l, Q[1][0] = R[i].a, Q[1][1] = R[i].y;
            if (r_ < D2) D2 = r_, Q[1][0] = R[i].b, Q[1][1] = R[i].y;
            if (l > D3) D3 = l, Q[3][0] = R[i].a, Q[3][1] = R[i].y;
            if (r_ > D3) D3 = r_, Q[3][0] = R[i].b, Q[3][1] = R[i].y;
        }
        const float d1 = (float)D1, d2 = (float)D2, d3 = (float)D3;
        float P[4][2];
        for (int i = 0; i < 4; i++) P[i][0] = (float)Q[i][0], P[i][1] = (float)Q[i][1];
        if (d1 < 60 || d2 > -.25f * d1 * .5f || d3 < .25f * d1 * .5f) continue;   /* too thin for a square */
        float u[4], v[4], r;
        for (int i = 0; i < 4; i++) u[i] = P[i][0], v[i] = P[i][1];   /* 0,1,2,3 is clockwise on screen (y down) by construction of the signs */
        const ar_img *use = im;
        float slack = 2.5f;
        if (full) {
            for (int i = 0; i < 4; i++) u[i] = u[i] * times + .5f * (times - 1), v[i] = v[i] * times + .5f * (times - 1);
            use = full, slack = times * 2.5f;
        }
        if (!framed(use, u, v)) continue;
        float e1[4], e2[4], cell[36], blk, wht, next;
        memcpy(e1, u, sizeof e1), memcpy(e2, v, sizeof e2);
        const bool neat = edges(use, e1, e2, slack, &r) && edges(use, e1, e2, 2, &r);
        if (neat) memcpy(u, e1, sizeof e1), memcpy(v, e2, sizeof e2);
        else r = 2;   /* its sides can't be made out one by one, but it may be read all the same */
        if (cells(use, u, v, cell, &blk, &wht) < 6) continue;
        int bi, br;
        const float like = alike(cell, want, nw, &bi, &br, &next);
        if (bi < 0 || like < (neat ? .70f : LIKE1) || like - next < (neat ? .16f : NEXT1)) continue;
        if (!neat && line_up(use, bi, br, u, v) < LIKE2) continue;
        bool dup = false;
        for (int i = 0; i < found; i++) dup |= out[i].id == bi;
        if (dup) continue;
        ar_tag *o = &out[found++];
        o->id = bi, o->quality = r;
        for (int i = 0; i < 4; i++) o->u[i] = u[(i + br) & 3], o->v[i] = v[(i + br) & 3];
    }
    return found;
}
