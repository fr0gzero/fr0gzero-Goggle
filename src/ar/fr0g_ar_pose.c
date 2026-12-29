#include "fr0g_ar_pose.h"

#include <math.h>
#include <string.h>

#ifndef KEYLOCK
#define KEYLOCK 1
#endif
#ifndef WIN
#define WIN 4                     /* 9 x 9 patch */
#endif
#define PN ((2 * WIN + 1) * (2 * WIN + 1))
#ifdef AR_DEBUG
int ar_kill[8];
#define KILL(n) ar_kill[n]++
#else
#define KILL(n) (void)0
#endif
#ifndef CORNER_MIN
#define CORNER_MIN 3000
#endif
#ifndef PERCELL
#define PERCELL 2
#endif
#ifndef BAC
#define BAC 2
#endif
#ifndef KFMOVE
#define KFMOVE 9.0f
#endif
#ifndef KFMIN
#define KFMIN 2
#endif
#ifndef LOOSE
#define LOOSE .7f
#endif
#ifndef TAGW
#define TAGW 20
#endif
#ifndef FARAWAY
#define FARAWAY .12f
#endif
#ifndef PULL
#define PULL .1f                  /* how much of what is left between the two is made good in every picture */
#endif
#ifndef FEW
#define FEW 10
#endif
#ifndef REFSTOP
#define REFSTOP 1e-4f
#endif
#ifndef ITERS
#define ITERS 2
#endif
#ifndef PLAIN
#define PLAIN 1
#endif
#ifndef SOFTI
#define SOFTI 1
#endif
#ifndef DOUBT
#define DOUBT 2                   /* frames in a row the markers must object before we listen */
#endif
#ifndef DOUBTX
#define DOUBTX 3.0f
#endif
#ifndef HARD
#define HARD 8
#endif
#ifndef W0
#define W0 .0005f                  /* pull of a corner whose distance is still a guess */
#endif
#ifndef RELQ
#define RELQ .04f                 /* a corner whose distance is known to 4 % counts half */
#endif
#ifndef HOLD
#define HOLD 4                    /* key pictures held still while no marker is in view: they are the ruler */
#endif
#ifndef UNPROVEN
#define UNPROVEN (2 * W0)
#endif
#ifndef FORGET
#define FORGET .8f
#endif
#ifndef OLDW
#define OLDW .5f
#endif
#ifndef LOOK
#define LOOK 14
#endif
#define MAX_PREDICT_US 120000     /* never guess further than this */

/* ------------------------------------------------------------------ small maths */
static void mv(const float *R, const float *x, float *o) {
    for (int i = 0; i < 3; i++)
        o[i] = R[3 * i] * x[0] + R[3 * i + 1] * x[1] + R[3 * i + 2] * x[2];
}
static void mtv(const float *R, const float *x, float *o) {
    for (int i = 0; i < 3; i++)
        o[i] = R[i] * x[0] + R[3 + i] * x[1] + R[6 + i] * x[2];
}
static void mm(const float *A, const float *B, float *o) {
    float r[9];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            r[3 * i + j] = A[3 * i] * B[j] + A[3 * i + 1] * B[3 + j] + A[3 * i + 2] * B[6 + j];
    memcpy(o, r, sizeof r);
}
static void mmt(const float *A, const float *B, float *o) {   /* A * B^T */
    float r[9];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            r[3 * i + j] = A[3 * i] * B[3 * j] + A[3 * i + 1] * B[3 * j + 1] + A[3 * i + 2] * B[3 * j + 2];
    memcpy(o, r, sizeof r);
}
static float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void rexp(const float *w, float *R) {
    const float t2 = dot3(w, w), t = sqrtf(t2);
    const float a = t < 1e-4f ? 1 - t2 / 6 : sinf(t) / t, b = t < 1e-4f ? .5f - t2 / 24 : (1 - cosf(t)) / t2;
    const float x = w[0], y = w[1], z = w[2];
    const float r[9] = {1 - b * (y * y + z * z), b * x * y - a * z, b * x * z + a * y,
                        b * x * y + a * z, 1 - b * (x * x + z * z), b * y * z - a * x,
                        b * x * z - a * y, b * y * z + a * x, 1 - b * (x * x + y * y)};
    memcpy(R, r, sizeof r);
}
static void rlog(const float *R, float *w) {
    float c = (R[0] + R[4] + R[8] - 1) * .5f;
    c = c > 1 ? 1 : c < -1 ? -1 : c;
    const float t = acosf(c), s = t < 1e-3f ? .5f + t * t / 12 : t / (2 * sinf(t));
    w[0] = s * (R[7] - R[5]), w[1] = s * (R[2] - R[6]), w[2] = s * (R[3] - R[1]);
}
static void ortho(float *R) {   /* tidy rounding drift */
    float n = 1 / sqrtf(dot3(R, R));
    for (int i = 0; i < 3; i++) R[i] *= n;
    const float d = dot3(R, R + 3);
    for (int i = 0; i < 3; i++) R[3 + i] -= d * R[i];
    n = 1 / sqrtf(dot3(R + 3, R + 3));
    for (int i = 0; i < 3; i++) R[3 + i] *= n;
    R[6] = R[1] * R[5] - R[2] * R[4], R[7] = R[2] * R[3] - R[0] * R[5], R[8] = R[0] * R[4] - R[1] * R[3];
}
static void nudge(ar_pose *a, const ar_se3 *is, float k);
static void centre(const ar_se3 *p, float *c) {
    mtv(p->R, p->t, c);
    c[0] = -c[0], c[1] = -c[1], c[2] = -c[2];
}
static bool chol_solve(double *A, double *b, int n) {   /* A n x n, symmetric positive; b becomes the answer */
    for (int i = 0; i < n; i++)
        for (int j = 0; j <= i; j++) {
            double s = A[i * n + j];
            for (int k = 0; k < j; k++) s -= A[i * n + k] * A[j * n + k];
            if (i == j) {
                if (s <= 1e-12) return false;
                A[i * n + i] = sqrt(s);
            } else
                A[i * n + j] = s / A[j * n + j];
        }
    for (int i = 0; i < n; i++) {
        for (int k = 0; k < i; k++) b[i] -= A[i * n + k] * b[k];
        b[i] /= A[i * n + i];
    }
    for (int i = n - 1; i >= 0; i--) {
        for (int k = i + 1; k < n; k++) b[i] -= A[k * n + i] * b[k];
        b[i] /= A[i * n + i];
    }
    return true;
}

/* ------------------------------------------------------------------ lens */
static float bent(const ar_lens *l, float t) { const float q = t * t; return t * (1 + q * (l->k[0] + q * (l->k[1] + q * (l->k[2] + q * l->k[3])))); }
static float steep(const ar_lens *l, float t) { const float q = t * t; return 1 + q * (3 * l->k[0] + q * (5 * l->k[1] + q * (7 * l->k[2] + q * 9 * l->k[3]))); }
static bool lens_px(const ar_lens *l, const float *x, float *u, float *v) {
    const float r = sqrtf(x[0] * x[0] + x[1] * x[1]);
    if (x[2] <= 0 && r < 1e-6f) return false;
    const float th = atan2f(r, x[2]);
    if (th > 1.45f) return false;
    float d = bent(l, th);
    /* 10.9: beyond the edge of the glass the curve is only a guess, and 4-1's turns back at 77 degrees: whatever went out at the side came to a stop just past it and hung on there.
     * From where it flattens it goes on straight. Inside the picture nothing changes */
    if (th > .9f && steep(l, th) < .45f) {
        float a = .9f, b = th;
        for (int i = 0; i < 12; i++) { const float m = (a + b) * .5f; if (steep(l, m) < .45f) b = m; else a = m; }
        d = bent(l, a) + .45f * (th - a);
    }
    const float s = r > 1e-6f ? d / r : 1 / x[2];
    *u = l->fx * x[0] * s + l->cx, *v = l->fy * x[1] * s + l->cy;
    return true;
}
static void lens_ray(const ar_lens *l, float u, float v, float *b) {   /* unit direction */
    const float x = (u - l->cx) / l->fx, y = (v - l->cy) / l->fy, d = sqrtf(x * x + y * y);
    float th = d;
    for (int i = 0; i < 4; i++) {
        const float t2 = th * th;
        const float f = th * (1 + t2 * (l->k[0] + t2 * (l->k[1] + t2 * (l->k[2] + t2 * l->k[3])))) - d;
        const float g = 1 + t2 * (3 * l->k[0] + t2 * (5 * l->k[1] + t2 * (7 * l->k[2] + t2 * 9 * l->k[3])));
        th -= f / g;
    }
    const float s = d > 1e-6f ? sinf(th) / d : 1;
    b[0] = x * s, b[1] = y * s, b[2] = cosf(th);
}
bool ar_project(const ar_lens *l, const ar_se3 *p, const float X[3], float *u, float *v) {
    float x[3];
    mv(p->R, X, x);
    for (int i = 0; i < 3; i++) x[i] += p->t[i];
    return lens_px(l, x, u, v);
}

/* ------------------------------------------------------------------ picture pyramid + corner following */
static uint8_t *lev(ar_pose *a, int which, int l) {
    return a->pyr[which] + (l == 0 ? 0 : l == 1 ? AR_W * AR_VH : AR_W * AR_VH + AR_W * AR_VH / 4);
}
uint8_t *ar_pose_next(ar_pose *a) {   /* the one buffer nobody needs */
    int k = 0;
    while (k == a->cur || k == a->key) k++;
    a->small[k] = 0;
    return a->pyr[k];
}
/* half size, each pixel the average of four. Sixteen at a time on the goggles; the plain version gives the very same numbers */
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif
void ar_half(const uint8_t *restrict s, int stride, int w, int h, uint8_t *restrict d) {
    for (int y = 0; y < h / 2; y++) {
        const uint8_t *restrict p = s + 2 * y * stride, *restrict q = p + stride;
        int x = 0;
#ifdef __ARM_NEON
        for (; x + 16 <= w / 2; x += 16) {
            __builtin_prefetch(p + 2 * x + 160), __builtin_prefetch(q + 2 * x + 160);
            const uint16x8_t a = vpadalq_u8(vpaddlq_u8(vld1q_u8(p + 2 * x)), vld1q_u8(q + 2 * x));
            const uint16x8_t b = vpadalq_u8(vpaddlq_u8(vld1q_u8(p + 2 * x + 16)), vld1q_u8(q + 2 * x + 16));
            vst1q_u8(d + x, vcombine_u8(vrshrn_n_u16(a, 2), vrshrn_n_u16(b, 2)));
        }
#endif
        for (; x < w / 2; x++) d[x] = (uint8_t)((p[2 * x] + p[2 * x + 1] + q[2 * x] + q[2 * x + 1] + 2) >> 2);
        d += w / 2;
    }
}
/* the smaller ones: only made when something asks for them, which is seldom once a sheet says where the camera is */
static void levels(ar_pose *a, int which) {
    if (a->small[which] >= 2) return;
    if (!a->small[which]) ar_half(lev(a, which, 0), AR_W, AR_W, AR_VH, lev(a, which, 1));
    ar_half(lev(a, which, 1), AR_W / 2, AR_W / 2, AR_VH / 2, lev(a, which, 2)), a->small[which] = 2;
}
const uint8_t *ar_pose_quarter(ar_pose *a) {   /* of the picture that is being made ready, 240 x 180 */
    int k = 0;
    while (k == a->cur || k == a->key) k++;
    if (!a->small[k]) ar_half(lev(a, k, 0), AR_W, AR_W, AR_VH, lev(a, k, 1)), a->small[k] = 1;
    return lev(a, k, 1);
}
/* The patch round a corner is 8 wide and 9 high: one vector a row. Brightness times 32, at a spot between the pixels. n: 8, or 16 for the first look, which needs a
 * border. On the A7 floats go through the vector unit one at a time, 16-bit whole numbers eight in two cycles: so everything here is whole numbers.
 * The plain version gives the very same numbers */
#define PH 9
#undef PN
#define PN (8 * PH)
#ifdef __ARM_NEON
static inline int16x8_t across(const uint8_t *p, uint8x8_t f, uint8x8_t g) { return vreinterpretq_s16_u16(vmlal_u8(vmull_u8(vld1_u8(p), g), vld1_u8(p + 1), f)); }
#endif
static inline void grab(const uint8_t *im, int w, float x, float y, int left, int up, int n, int rows, int16_t *restrict o) {   /* x, y > 8 */
    const int X = (int)(x * 64), Y = (int)(y * 64), fx = X & 63, fy = (Y & 63) * 512;
    const uint8_t *p = im + ((Y >> 6) - up) * w + (X >> 6) - left;
#ifdef __ARM_NEON
    const uint8x8_t f = vdup_n_u8((uint8_t)fx), g = vdup_n_u8((uint8_t)(64 - fx));
    for (int c = 0; c < n; c += 8) {
        const uint8_t *q = p + c;
        int16x8_t a = across(q, f, g);
        for (int j = 0; j < rows; j++) {
            q += w;
            const int16x8_t b = across(q, f, g);
            vst1q_s16(o + j * n + c, vshrq_n_s16(vaddq_s16(a, vqrdmulhq_n_s16(vsubq_s16(b, a), (int16_t)fy)), 1));
            a = b;
        }
    }
#else
    for (int j = 0; j < rows; j++, p += w)
        for (int i = 0; i < n; i++) {
            const int a = p[i] * (64 - fx) + p[i + 1] * fx, b = p[i + w] * (64 - fx) + p[i + w + 1] * fx;
            o[j * n + i] = (int16_t)((a + ((2 * (b - a) * fy + 32768) >> 16)) >> 1);
        }
#endif
}
static inline void slopes(const int16_t *t, int16_t *restrict gx, int16_t *restrict gy, int16_t *restrict tt, float G[3]) {   /* t: 16 x 11 */
#ifdef __ARM_NEON
    int32x4_t xx = vdupq_n_s32(0), xy = xx, yy = xx;
    for (int j = 0; j < PH; j++) {
        const int16_t *r = t + (j + 1) * 16 + 1;
        const int16x8_t a = vshrq_n_s16(vsubq_s16(vld1q_s16(r + 1), vld1q_s16(r - 1)), 1), b = vshrq_n_s16(vsubq_s16(vld1q_s16(r + 16), vld1q_s16(r - 16)), 1);
        vst1q_s16(gx + 8 * j, a), vst1q_s16(gy + 8 * j, b), vst1q_s16(tt + 8 * j, vld1q_s16(r));
        xx = vmlal_s16(vmlal_s16(xx, vget_low_s16(a), vget_low_s16(a)), vget_high_s16(a), vget_high_s16(a));
        xy = vmlal_s16(vmlal_s16(xy, vget_low_s16(a), vget_low_s16(b)), vget_high_s16(a), vget_high_s16(b));
        yy = vmlal_s16(vmlal_s16(yy, vget_low_s16(b), vget_low_s16(b)), vget_high_s16(b), vget_high_s16(b));
    }
    const int64x2_t A = vpaddlq_s32(xx), B = vpaddlq_s32(xy), C = vpaddlq_s32(yy);
    G[0] = (float)(vgetq_lane_s64(A, 0) + vgetq_lane_s64(A, 1)), G[1] = (float)(vgetq_lane_s64(B, 0) + vgetq_lane_s64(B, 1)), G[2] = (float)(vgetq_lane_s64(C, 0) + vgetq_lane_s64(C, 1));
#else
    int64_t A = 0, B = 0, C = 0;
    for (int j = 0; j < PH; j++) {
        const int16_t *r = t + (j + 1) * 16 + 1;
        for (int i = 0; i < 8; i++) {
            const int a = (r[i + 1] - r[i - 1]) >> 1, b = (r[i + 16] - r[i - 16]) >> 1;
            gx[8 * j + i] = (int16_t)a, gy[8 * j + i] = (int16_t)b, tt[8 * j + i] = r[i], A += a * a, B += a * b, C += b * b;
        }
    }
    G[0] = (float)A, G[1] = (float)B, G[2] = (float)C;
#endif
}
static inline void differ(const int16_t *tt, const int16_t *im, const int16_t *gx, const int16_t *gy, float *bx, float *by) {
#ifdef __ARM_NEON
    int32x4_t ex = vdupq_n_s32(0), ey = ex;
    for (int j = 0; j < PN; j += 8) {
        const int16x8_t e = vsubq_s16(vld1q_s16(tt + j), vld1q_s16(im + j)), a = vld1q_s16(gx + j), b = vld1q_s16(gy + j);
        ex = vmlal_s16(vmlal_s16(ex, vget_low_s16(e), vget_low_s16(a)), vget_high_s16(e), vget_high_s16(a));
        ey = vmlal_s16(vmlal_s16(ey, vget_low_s16(e), vget_low_s16(b)), vget_high_s16(e), vget_high_s16(b));
    }
    const int64x2_t A = vpaddlq_s32(ex), B = vpaddlq_s32(ey);
    *bx = (float)(vgetq_lane_s64(A, 0) + vgetq_lane_s64(A, 1)), *by = (float)(vgetq_lane_s64(B, 0) + vgetq_lane_s64(B, 1));
#else
    int64_t A = 0, B = 0;
    for (int j = 0; j < PN; j++) { const int e = tt[j] - im[j]; A += e * gx[j], B += e * gy[j]; }
    *bx = (float)A, *by = (float)B;
#endif
}
/* follow one corner from picture p to picture c; (u,v) old spot, (*gu,*gv) first guess in, answer out */
static bool follow(ar_pose *a, int p, int c, int top, float u, float v, float *gu, float *gv) {
    float dx = *gu - u, dy = *gv - v;
    if (top) levels(a, p), levels(a, c);
    for (int l = top; l >= 0; l--) {
        const int w = AR_W >> l, h = AR_H >> l;
        const float s = 1.0f / (float)(1 << l), x = (u + .5f) * s - .5f, y = (v + .5f) * s - .5f, m = 7;
        if (x < m || y < m || x > (float)w - 4 - m || y > (float)h - 2 - m) {   /* sixteen wide the first time: three more on the right */
            if (l) continue;
            KILL(0);
            return false;
        }
        int16_t t[16 * (PH + 2)], gx[PN], gy[PN], tt[PN], im[PN];
        float G[3], bx, by;
        grab(lev(a, p, l), w, x, y, 5, PH / 2 + 1, 16, PH + 2, t), slopes(t, gx, gy, tt, G);
        const float det = G[0] * G[2] - G[1] * G[1], tr = G[0] + G[2];
        if (det < 1e-3f * tr * tr || tr < 1.8e4f) {
            if (l) continue;
            KILL(1);
            return false;
        }
        const float id = 1 / det;
        float qx = x + dx * s, qy = y + dy * s;
        for (int it = 0; it < 8; it++) {
            if (!(qx > m && qy > m && qx < (float)w - 2 - m && qy < (float)h - 2 - m)) {
                if (l) break;
                KILL(2);
                return false;
            }
            grab(lev(a, c, l), w, qx, qy, 4, PH / 2, 8, PH, im), differ(tt, im, gx, gy, &bx, &by);
            const float mx = (G[2] * bx - G[1] * by) * id, my = (G[0] * by - G[1] * bx) * id;
            qx += mx, qy += my;
            if (mx * mx + my * my < .0009f) break;
        }
        if (l == 0) {   /* does it still look the same? */
            if (!(qx > m && qy > m && qx < (float)w - 2 - m && qy < (float)h - 2 - m)) return false;
            grab(lev(a, c, 0), w, qx, qy, 4, PH / 2, 8, PH, im);
            int32_t e = 0, mean = 0;
            for (int i = 0; i < PN; i++) mean += tt[i] - im[i];
            mean /= PN;
            for (int i = 0; i < PN; i++) {
                const int d = tt[i] - im[i] - mean;
                e += d < 0 ? -d : d;
            }
            if (e > LOOK * 32 * PN) { KILL(3); return false; }
        }
        if (qx > m && qy > m && qx < (float)w - 2 - m && qy < (float)h - 2 - m) dx = (qx - x) / s, dy = (qy - y) / s;
    }
    *gu = u + dx, *gv = v + dy;
    return true;
}
/* best corner inside one empty grid cell: smallest eigenvalue of the gradient over 5 x 5, sampled every 2nd pixel */
static float corner(const uint8_t *im, int x0, int y0, int x1, int y1, int *bx, int *by) {
    float best = 0;
    for (int y = y0; y < y1; y += 2)
        for (int x = x0; x < x1; x += 2) {
            const uint8_t *c = im + y * AR_W + x;
            const int q = c[3] - c[-3], r = c[3 * AR_W] - c[-3 * AR_W], s1 = c[2 * AR_W + 2] - c[-2 * AR_W - 2], s2 = c[2 * AR_W - 2] - c[-2 * AR_W + 2];
            if (q * q + r * r + s1 * s1 + s2 * s2 < 500) continue;   /* flat: skip the real work */
            int32_t a = 0, b = 0, d = 0;
            for (int j = -2; j <= 2; j++)
                for (int i = -2; i <= 2; i++) {
                    const uint8_t *p = c + j * AR_W + i;
                    const int gx = p[1] - p[-1], gy = p[AR_W] - p[-AR_W];
                    a += gx * gx, b += gx * gy, d += gy * gy;
                }
            const float m = (a + d) * .5f - sqrtf((a - d) * .5f * (a - d) * .5f + (float)b * b);
            if (m > best) best = m, *bx = x, *by = y;
        }
    return best;
}

/* ------------------------------------------------------------------ pose from known points */
typedef struct { float b[3], X[3], w; int src; float e; } obs;
/* weighted Gauss-Newton on direction error; robust. Returns rms in px, negative on failure */
static float solve(const obs *o, int n, float f, ar_se3 *p, int iters) {
    float rms = -1;
    for (int it = 0; it < iters; it++) {
        double H[36] = {0}, g[6] = {0};
        float se = 0, sw = 0;
        for (int i = 0; i < n;) {   /* sixteen at a time in single numbers: a double multiply takes four times as long */
        float h_[36] = {0}, g_[6] = {0};
        for (const int end = i + 16 < n ? i + 16 : n; i < end; i++) {
            float x[3], h[3];
            mv(p->R, o[i].X, x);
            for (int k = 0; k < 3; k++) x[k] += p->t[k];
            const float d = sqrtf(dot3(x, x));
            if (d < 1e-3f) continue;
            for (int k = 0; k < 3; k++) h[k] = x[k] / d;
            float e[3] = {h[0] - o[i].b[0], h[1] - o[i].b[1], h[2] - o[i].b[2]};
            const float r = sqrtf(dot3(e, e)) * f, c = it < 2 ? 6.0f : 2.5f;
            const float w = o[i].w / (1 + (r / c) * (r / c)) / (1 + (r / c) * (r / c));
            se += w * r * r, sw += w;
            /* J = (I - h h^T)/d * [ I | -[x]x ] */
            float J[3][6];
            for (int k = 0; k < 3; k++) {
                float P[3];
                for (int m = 0; m < 3; m++) P[m] = ((k == m) - h[k] * h[m]) / d;
                J[k][0] = P[0], J[k][1] = P[1], J[k][2] = P[2];
                J[k][3] = P[2] * x[1] - P[1] * x[2];
                J[k][4] = P[0] * x[2] - P[2] * x[0];
                J[k][5] = P[1] * x[0] - P[0] * x[1];
            }
            for (int r_ = 0; r_ < 6; r_++) {
                for (int c_ = 0; c_ <= r_; c_++)
                    h_[r_ * 6 + c_] += w * (J[0][r_] * J[0][c_] + J[1][r_] * J[1][c_] + J[2][r_] * J[2][c_]);
                g_[r_] -= w * (J[0][r_] * e[0] + J[1][r_] * e[1] + J[2][r_] * e[2]);
            }
        }
        for (int k = 0; k < 6; k++) { g[k] += (double)g_[k]; for (int m = 0; m <= k; m++) H[k * 6 + m] += (double)h_[k * 6 + m]; }
        }
        if (sw <= 0) return -1;
        rms = sqrtf(se / sw);
        for (int i = 0; i < 6; i++) H[i * 7] *= 1.0001, H[i * 7] += 1e-9;
        if (!chol_solve(H, g, 6)) return -1;
        const float w3[3] = {(float)g[3], (float)g[4], (float)g[5]};
        float dR[9], t[3];
        rexp(w3, dR);
        mv(dR, p->t, t);
        mm(dR, p->R, p->R);
        for (int k = 0; k < 3; k++) p->t[k] = t[k] + (float)g[k];
        ortho(p->R);
        if (fabs(g[0]) + fabs(g[1]) + fabs(g[2]) + fabs(g[3]) + fabs(g[4]) + fabs(g[5]) < 1e-5) break;
    }
    return rms;
}
/* first pose from one square marker, no prior: homography from its four corners */
static bool from_marker(const obs *o, int cnt, ar_se3 *p) {   /* cnt: 4, or every corner of several markers on one wall */
    float e1[3], e2[3], e3[3];
    for (int k = 0; k < 3; k++) e1[k] = o[1].X[k] - o[0].X[k], e2[k] = o[3].X[k] - o[0].X[k];
    const float s1 = sqrtf(dot3(e1, e1)), s2 = sqrtf(dot3(e2, e2));
    if (s1 < 1e-6f || s2 < 1e-6f) return false;
    for (int k = 0; k < 3; k++) e1[k] /= s1, e2[k] /= s2;
    e3[0] = e1[1] * e2[2] - e1[2] * e2[1], e3[1] = e1[2] * e2[0] - e1[0] * e2[2], e3[2] = e1[0] * e2[1] - e1[1] * e2[0];
    double A[64] = {0}, b[8] = {0};
    for (int i = 0; i < cnt; i++) {
        if (o[i].b[2] < .1f) return false;
        float d[3];
        for (int k = 0; k < 3; k++) d[k] = o[i].X[k] - o[0].X[k];
        const double x = dot3(d, e1), y = dot3(d, e2), u = o[i].b[0] / o[i].b[2], v = o[i].b[1] / o[i].b[2];
        const double r[2][9] = {{x, y, 1, 0, 0, 0, -u * x, -u * y, u}, {0, 0, 0, x, y, 1, -v * x, -v * y, v}};
        for (int q = 0; q < 2; q++)
            for (int m = 0; m < 8; m++) {
                for (int n = 0; n < 8; n++) A[m * 8 + n] += r[q][m] * r[q][n];
                b[m] += r[q][m] * r[q][8];
            }
    }
    if (!chol_solve(A, b, 8)) return false;
    float h1[3] = {(float)b[0], (float)b[3], (float)b[6]}, h2[3] = {(float)b[1], (float)b[4], (float)b[7]}, h3[3] = {(float)b[2], (float)b[5], 1};
    const float s = 2 / (sqrtf(dot3(h1, h1)) + sqrtf(dot3(h2, h2)));
    for (int k = 0; k < 3; k++) h1[k] *= s, h2[k] *= s, h3[k] *= s;
    float L[9] = {h1[0], h1[1], h1[2], h2[0], h2[1], h2[2], 0, 0, 0};   /* rows: marker axes in camera */
    ortho(L);
    const float E[9] = {e1[0], e1[1], e1[2], e2[0], e2[1], e2[2], e3[0], e3[1], e3[2]};
    for (int i = 0; i < 3; i++)      /* R = L^T E */
        for (int j = 0; j < 3; j++) p->R[3 * i + j] = L[i] * E[j] + L[3 + i] * E[3 + j] + L[6 + i] * E[6 + j];
    float t[3];
    mv(p->R, o[0].X, t);
    for (int k = 0; k < 3; k++) p->t[k] = h3[k] - t[k];
    return true;
}

/* lock from markers alone. One small square can be read as tilted two ways: try both, and refuse if they fit about equally */
static float lock_on(const obs *o, int n, float f, ar_se3 *out, float *ratio) {
    float best = 1e9f, second = 1e9f;
    for (int m = 0; m + 4 <= n; m += 4) {
        ar_se3 c[2];
        if (!from_marker(o + m, 4, &c[0])) continue;
        float C[3], x[3], e1[3], e2[3], nw[3], nc[3], v[3];
        for (int k = 0; k < 3; k++) {
            C[k] = (o[m].X[k] + o[m + 1].X[k] + o[m + 2].X[k] + o[m + 3].X[k]) * .25f;
            e1[k] = o[m + 1].X[k] - o[m].X[k], e2[k] = o[m + 3].X[k] - o[m].X[k];
        }
        nw[0] = e1[1] * e2[2] - e1[2] * e2[1], nw[1] = e1[2] * e2[0] - e1[0] * e2[2], nw[2] = e1[0] * e2[1] - e1[1] * e2[0];
        const float l = 1 / sqrtf(dot3(nw, nw));
        for (int k = 0; k < 3; k++) nw[k] *= l;
        mv(c[0].R, C, x), mv(c[0].R, nw, nc);
        for (int k = 0; k < 3; k++) x[k] += c[0].t[k];
        const float d = 1 / sqrtf(dot3(x, x));
        for (int k = 0; k < 3; k++) v[k] = x[k] * d;
        const float vn = dot3(v, nc);
        float g[3], ax[3], dR[9], t[3];
        for (int k = 0; k < 3; k++) g[k] = 2 * vn * v[k] - nc[k];
        ax[0] = nc[1] * g[2] - nc[2] * g[1], ax[1] = nc[2] * g[0] - nc[0] * g[2], ax[2] = nc[0] * g[1] - nc[1] * g[0];
        const float sn = sqrtf(dot3(ax, ax)), an = atan2f(sn, dot3(nc, g));
        for (int k = 0; k < 3; k++) ax[k] *= sn > 1e-6f ? an / sn : 0;
        rexp(ax, dR), mm(dR, c[0].R, c[1].R), mv(c[1].R, C, t);
        for (int k = 0; k < 3; k++) c[1].t[k] = x[k] - t[k];
        for (int k = 0; k < 2; k++) {
            const float r = solve(o, n, f, &c[k], 12);
            if (r < 0) continue;
            float w[3], q[9], a_[3], b_[3];
            mmt(c[k].R, out->R, q), rlog(q, w), centre(&c[k], a_), centre(out, b_);
            const float df[3] = {a_[0] - b_[0], a_[1] - b_[1], a_[2] - b_[2]};
            const bool same = best < 1e8f && dot3(w, w) < .003f && dot3(df, df) * d * d < .003f;
            if (r < best) { if (!same) second = best; best = r, *out = c[k]; }
            else if (!same && r < second) second = r;
        }
    }
    *ratio = second < 1e8f ? (best + .02f) / (second + .02f) : 0;   /* 0 = no rival at all, near 1 = can't tell */
    return best > 1.5f ? -1 : best;
}
/* A small flat square looks almost the same from two sides, so one picture can lie. Believe a place at once only if its rival
 * fits far worse; otherwise wait until the same place has won several pictures running. A sudden different answer starts over. */
#ifndef LOCKR
#define LOCKR .3f
#endif
#ifndef LOCKN1
#define LOCKN1 6                  /* wins needed with one marker in view, */
#endif
#ifndef LOCKN2
#define LOCKN2 3                  /* and with two or more */
#endif
static float settle(ar_pose *a, const obs *o, int n, float f, uint64_t t_us, ar_se3 *out) {
    float ratio;
    const float r = lock_on(o, n, f, out, &ratio);
    if (r < 0) return -1;
    float c[3], z[3], q[9], w[3];
    centre(out, c), centre(&a->pend, z), mmt(out->R, a->pend.R, q), rlog(q, w);
    const float d[3] = {c[0] - z[0], c[1] - z[1], c[2] - z[2]}, m[3] = {o[0].X[0] - c[0], o[0].X[1] - c[1], o[0].X[2] - c[2]};
    const float dt = t_us > a->pend_us ? (float)(t_us - a->pend_us) * 1e-6f : 1;
    const bool same = a->pend_n > 0 && dt < .25f && dot3(d, d) < dot3(m, m) * (.0036f + 2 * dt * dt) && dot3(w, w) < .02f + 80 * dt * dt;
    if (same) a->pend_sum += ratio, a->pend_n++;
    else if (a->pend_n >= 3 && dt < .15f && ratio > .1f) { a->pend_n -= 2; return -1; }   /* one odd picture against several: wait */
    else a->pend_sum = ratio, a->pend_n = 1;
    a->pend = *out, a->pend_us = t_us;
    const float mean = a->pend_sum / (float)a->pend_n;
    if (ratio < LOCKR && mean < .5f) return r;
    return a->pend_n >= (n >= 8 ? LOCKN2 : LOCKN1) && mean < .75f && ratio < .85f ? r : -1;
}

/* ------------------------------------------------------------------ public */
void ar_pose_init(ar_pose *a, const ar_lens *lens) {
    memset(a, 0, sizeof *a);
    a->lens = *lens, a->key = 1, a->max_blind_us = 1500000;
}
void ar_pose_reset(ar_pose *a) {
    a->state = AR_LOST, a->nhist = 0, a->weak = a->tagoff = a->proven = 0;
    a->nkf = a->since = a->twin_n = 0;
    for (int i = 0; i < AR_MAXP; i++) a->pt[i].w = 0;
}
#ifndef NW
#define NW 5
#endif
#ifndef NV
#define NV 6
#endif
#ifndef GW
#define GW .3f
#endif
#ifndef GV
#define GV .3f
#endif
/* slope from the newest nl samples, bend from all n of them; gain = how much of the bend to believe */
static void curve(const float *t, const float x[][3], int nl, int n, float gain, float *v, float *ac) {
    float tm = 0, stt = 0, a[3] = {0};
    if (gain > 0 && n >= 5) {   /* least squares for x = p + q t + r t^2, times in milliseconds x 10 for good numbers */
        double s0 = n, s1 = 0, s2 = 0, s3 = 0, s4 = 0, b0[3] = {0}, b1[3] = {0}, b2[3] = {0};
        for (int i = 0; i < n; i++) {
            const double u = t[i] * 100, u2 = u * u;
            s1 += u, s2 += u2, s3 += u2 * u, s4 += u2 * u2;
            for (int k = 0; k < 3; k++) b0[k] += x[i][k], b1[k] += u * x[i][k], b2[k] += u2 * x[i][k];
        }
        const double A = s2 - s1 * s1 / s0, B = s3 - s1 * s2 / s0, C = s4 - s2 * s2 / s0, D = A * C - B * B;
        if (D > 1e-9)
            for (int k = 0; k < 3; k++) {
                const double p = b1[k] - s1 * b0[k] / s0, q = b2[k] - s2 * b0[k] / s0;
                a[k] = gain * (float)(2 * (A * q - B * p) / D * 1e4);
            }
    }
    for (int i = 0; i < nl; i++) tm += t[i] / (float)nl;
    float s[3] = {0}, xm[3] = {0};
    for (int i = 0; i < nl; i++) for (int k = 0; k < 3; k++) xm[k] += (x[i][k] - .5f * a[k] * t[i] * t[i]) / (float)nl;
    for (int i = 0; i < nl; i++) {
        stt += (t[i] - tm) * (t[i] - tm);
        for (int k = 0; k < 3; k++) s[k] += (t[i] - tm) * (x[i][k] - .5f * a[k] * t[i] * t[i] - xm[k]);
    }
    const float g = stt < 1e-9f ? 0 : 1 / stt;
    for (int k = 0; k < 3; k++) v[k] = s[k] * g, ac[k] = a[k];
}
static bool motion(const ar_pose *a, ar_motion *m) {
    if (a->state != AR_TRACKING || a->nhist < 1) return false;
    const ar_se3 *p = &a->hist[0].p;
    memset(m, 0, sizeof *m);
    m->p = *p, m->t = a->hist[0].t;
    centre(p, m->c);
    /* A curve through the recent poses: how fast, and how the speed itself is changing.
     * A straight line gives the speed in the middle of the window, already late; a hard stick input then swings the
     * monsters past their place. Turns are measured cleanly, so they may use most of the curve; moves are noisier. */
    const int n = a->nhist;
    if (n < 3) return true;
    float w[AR_HIST][3], c[AR_HIST][3], t[AR_HIST];
    for (int i = 0; i < n; i++) {
        float d[9], ci[3];
        mmt(a->hist[i].p.R, p->R, d);
        rlog(d, w[i]);
        centre(&a->hist[i].p, ci);
        for (int k = 0; k < 3; k++) c[i][k] = ci[k] - m->c[k];
        t[i] = -(float)(a->hist[0].t - a->hist[i].t) * 1e-6f;
    }
    curve(t, w, n < NW ? n : NW, n, GW, m->w, m->aw);
    curve(t, c, n < NV ? n : NV, n, GV, m->v, m->av);
    return true;
}
void ar_motion_at(const ar_motion *m, uint64_t t_us, ar_se3 *out) {
    const float dt = t_us > m->t ? (float)(t_us - m->t) * 1e-6f : 0;
    const float h = .5f * (dt < .04f ? dt * dt : .04f * (2 * dt - .04f));   /* a bend is only believed for a little while */
    float w[3], c[3];
    for (int k = 0; k < 3; k++) w[k] = m->w[k] * dt + m->aw[k] * h, c[k] = m->c[k] + m->v[k] * dt + m->av[k] * h;
    float dR[9], tt[3];
    rexp(w, dR), mm(dR, m->p.R, out->R), mv(out->R, c, tt);
    for (int k = 0; k < 3; k++) out->t[k] = -tt[k];
}
static bool predict(const ar_pose *a, uint64_t t_us, ar_se3 *out) {
    ar_motion m;
    if (!motion(a, &m) || (t_us > m.t && t_us - m.t > MAX_PREDICT_US)) return false;
    ar_motion_at(&m, t_us, out);
    return true;
}
static bool trusted(const ar_pose *a) {
    if (a->state != AR_TRACKING || a->nhist < 1) return false;
    if (a->max_blind_us) {   /* 0 = show regardless (tests) */
        const float c = a->n3d > 24 ? 1 : a->n3d < 10 ? .4f : (float)a->n3d / 24.0f;   /* fewer corners, less patience */
        if (a->proven < 5 || a->tag_err > 4) return false;
        if (a->hist[0].t > a->tag_us + (uint64_t)((float)a->max_blind_us * c)) return false;   /* following, but drifted too long to show */
    }
    return true;
}
bool ar_pose_motion(const ar_pose *a, ar_motion *m) { return trusted(a) && motion(a, m); }
bool ar_pose_predict(const ar_pose *a, uint64_t t_us, ar_se3 *out) { return trusted(a) && predict(a, t_us, out); }
bool ar_pose_guess(const ar_pose *a, uint64_t t_us, ar_se3 *out) { return predict(a, t_us, out); }
static bool masked(const ar_pose *a, float x, float y) {
    for (int i = 0; i < a->nmask; i++)
        if (x >= a->mask[i][0] && y >= a->mask[i][1] && x < a->mask[i][2] && y < a->mask[i][3]) return true;
    return false;
}
static void clear_vis(ar_pose *a, int i) {
    for (int k = 0; k < a->nkf; k++) a->kf[k].vis[i >> 5] &= ~(1u << (i & 31));
}
static bool sees(const ar_kf *k, int i) { return k->vis[i >> 5] >> (i & 31) & 1; }
static bool inv3(const double *A, double *o) {   /* symmetric 00 01 02 11 12 22 */
    const double c0 = A[3] * A[5] - A[4] * A[4], c1 = A[2] * A[4] - A[1] * A[5], c2 = A[1] * A[4] - A[2] * A[3], d = A[0] * c0 + A[1] * c1 + A[2] * c2;
    if (!(d > 1e-30)) return false;
    o[0] = c0 / d, o[1] = c1 / d, o[2] = c2 / d, o[3] = (A[0] * A[5] - A[2] * A[2]) / d, o[4] = (A[1] * A[2] - A[0] * A[4]) / d, o[5] = (A[0] * A[3] - A[1] * A[1]) / d;
    return true;
}
/* residual h - b of a world point in a camera, and its derivatives by pose (J) and by point (P * R) */
static bool lin(const ar_se3 *p, const float *X, const float *b, float *e, float J[3][6], float Q[3][3]) {
    float x[3];
    mv(p->R, X, x);
    for (int k = 0; k < 3; k++) x[k] += p->t[k];
    const float d = sqrtf(dot3(x, x));
    if (d < 1e-3f) return false;
    const float h[3] = {x[0] / d, x[1] / d, x[2] / d};
    for (int k = 0; k < 3; k++) {
        float P[3];
        e[k] = h[k] - b[k];
        for (int m = 0; m < 3; m++) P[m] = ((k == m) - h[k] * h[m]) / d;
        J[k][0] = P[0], J[k][1] = P[1], J[k][2] = P[2];
        J[k][3] = P[2] * x[1] - P[1] * x[2], J[k][4] = P[0] * x[2] - P[2] * x[0], J[k][5] = P[1] * x[0] - P[0] * x[1];
        mtv(p->R, P, Q[k]);
    }
    return true;
}
static float robust(const float *e, float f, float c) {
    const float r2 = dot3(e, e) * f * f / (c * c), w = 1 / (1 + r2);
    return w * w;
}
#define PRIOR 2e-5f               /* a new corner's guessed distance counts for almost nothing */
/* refine the recent key pictures and every corner's position together.
 * Hand-shaped for the goggles: single precision, four numbers at a time, only the upper half of the symmetric system. */
typedef float v4 __attribute__((vector_size(16)));
typedef struct { v4 a[2]; } v6;          /* six numbers, padded to eight */
static inline v4 dup4(float x) { return (v4){x, x, x, x}; }
static bool chol_f(float *A, float *b, int n, int st) {   /* rows are st apart, st a multiple of 4; uses the upper half */
    for (int i = 0; i < n; i++) {
        float *ri = A + i * st;
        if (!(ri[i] > 1e-9f)) return false;
        const float d = 1 / sqrtf(ri[i]);
        const int j0 = i & ~3;
        for (int j = j0; j < st; j += 4) *(v4 *)(ri + j) *= dup4(d);
        b[i] *= d;
        for (int k = i + 1; k < n; k++) {
            const float f = ri[k];
            if (f == 0) continue;
            const v4 F = dup4(f);
            float *rk = A + k * st;
            for (int j = k & ~3; j < st; j += 4) *(v4 *)(rk + j) -= F * *(v4 *)(ri + j);
            b[k] -= f * b[i];
        }
    }
    for (int i = n - 1; i >= 0; i--) {
        const float *ri = A + i * st;
        float t = b[i];
        for (int k = i + 1; k < n; k++) t -= ri[k] * b[k];
        b[i] = t / ri[i];
    }
    return true;
}
static void refine(ar_pose *a, int iters, bool loose) {
    const float f = (a->lens.fx + a->lens.fy) * .5f;
    if (a->nkf <= 0 || a->nkf > AR_KF) return;
    const int K = a->nkf, D = 6 * K, ST = (D + 3) & ~3;
    /* one tracker, one thread */
    static v6 B[AR_KF][AR_KF][6];              /* block (k, l), l >= k: rows of six */
    static v6 W[AR_KF][3];                     /* for the corner in hand: pose-by-point, stored by point axis */
    static v6 WS[AR_MAXP][AR_KF][3];
    static float S[(6 * AR_KF + 4) * (6 * AR_KF + 4)] __attribute__((aligned(16)));
    static float Vi[AR_MAXP][6], gp[AR_MAXP][3];
    float g[6 * AR_KF + 4];
    if (K < 2) return;
    /* what is held still: with a marker about, only the oldest picture; without one, all but the newest few, because the
     * distances between those pictures are the only ruler left */
    ar_se3 p0[AR_KF];
    int nh = 1;
    for (int k = 0; k < K; k++) p0[k] = a->kf[k].p;
    if (HOLD > 1 && !loose) {
        int r = 0;
        for (int k = K - 1; k >= 0 && k >= K - 2; k--) r += a->kf[k].nref;
        if (!r) nh = K - 2 < HOLD ? K - 2 : HOLD;
        if (nh < 1) nh = 1;
    }
    for (int it = 0; it < iters; it++) {
        memset(B, 0, sizeof B), memset(g, 0, sizeof g);
        for (int k = 0; k < K; k++)
            for (int r = 0; r < a->kf[k].nref; r++) {
                float e[3], J[3][6], Q[3][3];
                if (!lin(&a->kf[k].p, a->kf[k].rX[r], a->kf[k].rb[r], e, J, Q)) continue;
                const float w = TAGW * .7f * robust(e, f, 4);
                for (int i = 0; i < 6; i++) {
                    float *q = (float *)B[k][k][i].a;
                    for (int j = i; j < 6; j++) q[j] += w * (J[0][i] * J[0][j] + J[1][i] * J[1][j] + J[2][i] * J[2][j]);
                    g[6 * k + i] -= w * (J[0][i] * e[0] + J[1][i] * e[1] + J[2][i] * e[2]);
                }
            }
        for (int k = 0; k < nh; k++) {   /* softly, so nothing floats when no marker is in view */
            float d[9], w3[3];
            mmt(p0[k].R, a->kf[k].p.R, d), rlog(d, w3);
            const float wr = loose ? 1e-4f : nh > 1 ? 4000 : 40, wt = wr / (a->depth * a->depth + 1e-9f);
            for (int i = 0; i < 3; i++) ((float *)B[k][k][i].a)[i] += wt, ((float *)B[k][k][i + 3].a)[i + 3] += wr, g[6 * k + i + 3] += wr * w3[i], g[6 * k + i] += wt * (p0[k].t[i] - a->kf[k].p.t[i]);
        }
        for (int i = 0; i < AR_MAXP; i++) {
            ar_pt *q = &a->pt[i];
            if (!q->live || q->w <= 0) continue;
            float V[6], *G = gp[i];
            for (int k = 0; k < 6; k++) V[k] = q->A[k];
            G[0] = q->b[0] - (V[0] * q->X[0] + V[1] * q->X[1] + V[2] * q->X[2]);
            G[1] = q->b[1] - (V[1] * q->X[0] + V[3] * q->X[1] + V[4] * q->X[2]);
            G[2] = q->b[2] - (V[2] * q->X[0] + V[4] * q->X[1] + V[5] * q->X[2]);
            int see[AR_KF], ns = 0;
            for (int k = 0; k < K; k++) {
                if (!sees(&a->kf[k], i)) continue;
                float e[3], J[3][6], Q[3][3];
                memset(W[k], 0, sizeof W[k]);
                see[ns++] = k;
                if (!lin(&a->kf[k].p, q->X, a->kf[k].b[i], e, J, Q)) continue;
                const float w = robust(e, f, BAC);
                v6 j[3];
                for (int m = 0; m < 3; m++) j[m].a[0] = (v4){J[m][0], J[m][1], J[m][2], J[m][3]}, j[m].a[1] = (v4){J[m][4], J[m][5], 0, 0};
                for (int r = 0; r < 6; r++) {
                    const float x = w * J[0][r], y = w * J[1][r], z = w * J[2][r];
                    v6 *o = &B[k][k][r];
                    o->a[0] += dup4(x) * j[0].a[0] + dup4(y) * j[1].a[0] + dup4(z) * j[2].a[0];
                    o->a[1] += dup4(x) * j[0].a[1] + dup4(y) * j[1].a[1] + dup4(z) * j[2].a[1];
                    g[6 * k + r] -= x * e[0] + y * e[1] + z * e[2];
                }
                for (int c = 0; c < 3; c++) {
                    const v4 x = dup4(w * Q[0][c]), y = dup4(w * Q[1][c]), z = dup4(w * Q[2][c]);
                    W[k][c].a[0] = x * j[0].a[0] + y * j[1].a[0] + z * j[2].a[0];
                    W[k][c].a[1] = x * j[0].a[1] + y * j[1].a[1] + z * j[2].a[1];
                }
                for (int r = 0, z = 0; r < 3; r++)
                    for (int c = r; c < 3; c++, z++) V[z] += w * (Q[0][r] * Q[0][c] + Q[1][r] * Q[1][c] + Q[2][r] * Q[2][c]);
                for (int r = 0; r < 3; r++) G[r] -= w * (Q[0][r] * e[0] + Q[1][r] * e[1] + Q[2][r] * e[2]);
            }
            {
                const float tr = (V[0] + V[3] + V[5]) * 1e-6f;
                const double v[6] = {(double)(V[0] + tr), V[1], V[2], (double)(V[3] + tr), V[4], (double)(V[5] + tr)};
                double o[6];
                if (!inv3(v, o)) { memset(Vi[i], 0, sizeof Vi[i]); continue; }
                for (int k = 0; k < 6; k++) Vi[i][k] = (float)o[k];
            }
            const float *I = Vi[i], M[9] = {I[0], I[1], I[2], I[1], I[3], I[4], I[2], I[4], I[5]};
            for (int s = 0; s < ns; s++) {
                const int k = see[s];
                memcpy(WS[i][k], W[k], sizeof W[k]);
                v6 T[3];
                for (int c = 0; c < 3; c++)
                    for (int h = 0; h < 2; h++) T[c].a[h] = W[k][0].a[h] * dup4(M[c]) + W[k][1].a[h] * dup4(M[3 + c]) + W[k][2].a[h] * dup4(M[6 + c]);
                const float *t0 = (const float *)T[0].a, *t1 = (const float *)T[1].a, *t2 = (const float *)T[2].a;
                for (int r = 0; r < 6; r++) g[6 * k + r] -= t0[r] * G[0] + t1[r] * G[1] + t2[r] * G[2];
                for (int z = s; z < ns; z++) {
                    const int l = see[z];
                    v6 *o = B[k][l];
                    const v6 *u = W[l];
                    for (int r = 0; r < 6; r++) {
                        const v4 x = dup4(t0[r]), y = dup4(t1[r]), w_ = dup4(t2[r]);
                        o[r].a[0] -= x * u[0].a[0] + y * u[1].a[0] + w_ * u[2].a[0];
                        o[r].a[1] -= x * u[0].a[1] + y * u[1].a[1] + w_ * u[2].a[1];
                    }
                }
            }
        }
        for (int k = 0; k < K; k++)
            for (int r = 0; r < 6; r++) {
                float *row = S + (6 * k + r) * ST;
                memset(row, 0, sizeof(float) * (size_t)ST);
                for (int l = k; l < K; l++) memcpy(row + 6 * l, &B[k][l][r], 6 * sizeof *row);
                row[6 * k + r] = row[6 * k + r] * 1.0003f + 1e-6f;
            }
        if (!chol_f(S, g, D, ST)) return;
        float big = 0;
        for (int i = 0; i < AR_MAXP; i++) {
            ar_pt *q = &a->pt[i];
            if (!q->live || q->w <= 0) continue;
            float r[3] = {gp[i][0], gp[i][1], gp[i][2]};
            for (int k = 0; k < K; k++)
                if (sees(&a->kf[k], i))
                    for (int c = 0; c < 3; c++) {
                        const float *w = (const float *)WS[i][k][c].a, *u = g + 6 * k;
                        r[c] -= w[0] * u[0] + w[1] * u[1] + w[2] * u[2] + w[3] * u[3] + w[4] * u[4] + w[5] * u[5];
                    }
            const float *I = Vi[i], d[3] = {I[0] * r[0] + I[1] * r[1] + I[2] * r[2], I[1] * r[0] + I[3] * r[1] + I[4] * r[2], I[2] * r[0] + I[4] * r[1] + I[5] * r[2]};
            const float lim = sqrtf(dot3(d, d)), s = lim > .5f * a->depth ? .5f * a->depth / lim : 1;
            for (int c = 0; c < 3; c++) q->X[c] += s * d[c];
        }
        for (int k = 0; k < K; k++) {
            const float *u = g + 6 * k, w3[3] = {u[3], u[4], u[5]};
            float dR[9], t[3];
            rexp(w3, dR), mv(dR, a->kf[k].p.t, t), mm(dR, a->kf[k].p.R, a->kf[k].p.R), ortho(a->kf[k].p.R);
            for (int c = 0; c < 3; c++) a->kf[k].p.t[c] = t[c] + u[c];
            for (int c = 0; c < 6; c++) big = fabsf(u[c]) > big ? fabsf(u[c]) : big;
        }
        if (big < REFSTOP) break;
    }
    /* how far to trust each corner: how well its distance along the line of sight is pinned down */
    float c[3];
    centre(&a->pose, c);
    for (int i = 0; i < AR_MAXP; i++) {
        ar_pt *q = &a->pt[i];
        if (!q->live || q->w <= 0) continue;
        const float d[3] = {q->X[0] - c[0], q->X[1] - c[1], q->X[2] - c[2]}, n2 = dot3(d, d), n = 1 / sqrtf(n2);
        const float *I = Vi[i], x = d[0] * n, y = d[1] * n, z = d[2] * n;
        const float var = I[0] * x * x + I[3] * y * y + I[5] * z * z + 2 * (I[1] * x * y + I[2] * x * z + I[4] * y * z);   /* x noise^2 */
        const float rel = var > 0 ? sqrtf(var / n2) * .0025f : 1;   /* relative distance error for half a pixel of noise */
        q->w = rel > .4f ? W0 : 1 / (1 + rel * rel / (RELQ * RELQ));   /* noisy distances make the camera seem to move less than it did: lean on the sure ones */
    }
}
/* where do all the sightings of a young corner cross? Straight arithmetic, no first guess needed.
 * Refining from a guessed distance could settle at the wrong scale: a room that looks right but too small. */
#ifndef YOUNG
#define YOUNG 6
#endif
#ifndef MINPAR
#define MINPAR .02f               /* radians of real sideways view change before a crossing means anything */
#endif
static void seed(ar_pose *a, ar_pt *q);
static void cross(ar_pose *a) {
    if (a->nkf <= 0 || a->nkf > AR_KF) return;
    const int K = a->nkf;
    float c[AR_KF][3];
    for (int k = 0; k < K; k++) centre(&a->kf[k].p, c[k]);
    for (int i = 0; i < AR_MAXP; i++) {
        ar_pt *q = &a->pt[i];
        if (!q->live || q->w <= 0 || q->nk < 2 || q->nk > YOUNG) continue;
        float r[AR_KF][3], x[3] = {q->X[0], q->X[1], q->X[2]}, spread = 1;
        int see[AR_KF], n = 0;
        for (int k = 0; k < K; k++)
            if (sees(&a->kf[k], i)) mtv(a->kf[k].p.R, a->kf[k].b[i], r[n]), see[n++] = k;
        if (n < 2) continue;
        for (int m = 0; m < n - 1; m++) { const float d = dot3(r[m], r[n - 1]); spread = d < spread ? d : spread; }
        if (spread > 1 - .5f * MINPAR * MINPAR) { q->w = W0; continue; }   /* rays still side by side */
        bool good = true;
        for (int it = 0; it < 2 && good; it++) {
            double A[6] = {0}, b[3] = {0}, I[6];
            for (int m = 0; m < n; m++) {
                const float *C = c[see[m]], *z = r[m], d[3] = {x[0] - C[0], x[1] - C[1], x[2] - C[2]};
                const double s = it ? 1 / (dot3(d, d) + 1e-6f) : 1;
                const double M[6] = {s * (1 - z[0] * z[0]), -s * z[0] * z[1], -s * z[0] * z[2], s * (1 - z[1] * z[1]), -s * z[1] * z[2], s * (1 - z[2] * z[2])};
                for (int k = 0; k < 6; k++) A[k] += M[k];
                b[0] += M[0] * C[0] + M[1] * C[1] + M[2] * C[2], b[1] += M[1] * C[0] + M[3] * C[1] + M[4] * C[2], b[2] += M[2] * C[0] + M[4] * C[1] + M[5] * C[2];
            }
            if (!inv3(A, I)) { good = false; break; }
            x[0] = (float)(I[0] * b[0] + I[1] * b[1] + I[2] * b[2]), x[1] = (float)(I[1] * b[0] + I[3] * b[1] + I[4] * b[2]), x[2] = (float)(I[2] * b[0] + I[4] * b[1] + I[5] * b[2]);
        }
        for (int m = 0; m < n && good; m++) {   /* in front of every camera that saw it */
            const float *C = c[see[m]], d[3] = {x[0] - C[0], x[1] - C[1], x[2] - C[2]};
            good = dot3(d, r[m]) > .05f * a->depth;
        }
        if (good) memcpy(q->X, x, sizeof q->X);
        else q->w = W0;
    }
}
/* The key pictures' places are certain: then each corner is a sum by itself. Where do its sightings cross, and how sure is that? */
static void measure(ar_pose *a) {
    float c[AR_KF][3], me[3];
    for (int k = 0; k < a->nkf; k++) centre(&a->kf[k].p, c[k]);
    centre(&a->pose, me);
    for (int i = 0; i < AR_MAXP; i++) {
        ar_pt *q = &a->pt[i];
        if (!q->live || q->w <= 0) continue;
        double A[6], b[3], I[6];
        float X[3];
        memcpy(X, q->X, sizeof X);
        bool good = true;
        for (int it = 0; it < 2 && good; it++) {   /* twice: a near sighting counts for more, and how near it was only shows after the first */
            for (int k = 0; k < 6; k++) A[k] = q->A[k];
            for (int k = 0; k < 3; k++) b[k] = q->b[k];
            for (int k = 0; k < a->nkf; k++) {
                if (!sees(&a->kf[k], i)) continue;
                float z[3];
                mtv(a->kf[k].p.R, a->kf[k].b[i], z);
                const float d[3] = {X[0] - c[k][0], X[1] - c[k][1], X[2] - c[k][2]};
                const double s = 1 / (dot3(d, d) + 1e-4f);
                const double M[6] = {s * (1 - z[0] * z[0]), -s * z[0] * z[1], -s * z[0] * z[2], s * (1 - z[1] * z[1]), -s * z[1] * z[2], s * (1 - z[2] * z[2])};
                for (int j = 0; j < 6; j++) A[j] += M[j];
                b[0] += M[0] * c[k][0] + M[1] * c[k][1] + M[2] * c[k][2], b[1] += M[1] * c[k][0] + M[3] * c[k][1] + M[4] * c[k][2], b[2] += M[2] * c[k][0] + M[4] * c[k][1] + M[5] * c[k][2];
            }
            if (!inv3(A, I)) { good = false; break; }
            X[0] = (float)(I[0] * b[0] + I[1] * b[1] + I[2] * b[2]), X[1] = (float)(I[1] * b[0] + I[3] * b[1] + I[4] * b[2]), X[2] = (float)(I[2] * b[0] + I[4] * b[1] + I[5] * b[2]);
        }
        if (!good) { q->w = W0; continue; }
        const float d[3] = {X[0] - me[0], X[1] - me[1], X[2] - me[2]}, n2 = dot3(d, d), n = 1 / sqrtf(n2 + 1e-9f), x = d[0] * n, y = d[1] * n, z = d[2] * n;
        const float *R = a->pose.R;
        if (R[6] * d[0] + R[7] * d[1] + R[8] * d[2] < .05f * a->depth) { seed(a, q); continue; }   /* behind you: it was no real corner */
        memcpy(q->X, X, sizeof X);
        const float var = (float)(I[0] * x * x + I[3] * y * y + I[5] * z * z + 2 * (I[1] * x * y + I[2] * x * z + I[4] * y * z)), rel = var > 0 ? sqrtf(var / n2) * .0025f : 1;
        q->w = rel > .4f ? W0 : 1 / (1 + rel * rel / (RELQ * RELQ));
    }
}
/* oldest key picture leaves: keep what it knew about the corners */
static void drop_oldest(ar_pose *a) {
    const ar_kf *k = &a->kf[0];
    float c[3];
    centre(&k->p, c);
    for (int i = 0; i < AR_MAXP; i++) {
        ar_pt *q = &a->pt[i];
        if (!q->live || q->w <= 0 || !sees(k, i)) continue;
        float r[3];
        mtv(k->p.R, k->b[i], r);
        const float d[3] = {q->X[0] - c[0], q->X[1] - c[1], q->X[2] - c[2]}, s = OLDW / dot3(d, d);
        const float m[6] = {s * (1 - r[0] * r[0]), -s * r[0] * r[1], -s * r[0] * r[2], s * (1 - r[1] * r[1]), -s * r[1] * r[2], s * (1 - r[2] * r[2])};
        if (FORGET < 1) {   /* old news fades, so it can never outvote a marker */
            for (int z = 0; z < 6; z++) q->A[z] *= FORGET;
            for (int z = 0; z < 3; z++) q->b[z] *= FORGET;
        }
        for (int z = 0; z < 6; z++) q->A[z] += m[z];
        q->b[0] += m[0] * c[0] + m[1] * c[1] + m[2] * c[2];
        q->b[1] += m[1] * c[0] + m[3] * c[1] + m[4] * c[2];
        q->b[2] += m[2] * c[0] + m[4] * c[1] + m[5] * c[2];
    }
    memmove(&a->kf[0], &a->kf[1], sizeof a->kf[0] * (size_t)(a->nkf - 1));
    a->nkf--;
}
/* give a corner without a position a first guess: the usual distance, straight ahead of it */
static void seed(ar_pose *a, ar_pt *q) {
    float r[3], b[3], c[3];
    lens_ray(&a->lens, q->u, q->v, b);
    mtv(a->pose.R, b, r), centre(&a->pose, c);
    const float s = PRIOR / (a->depth * a->depth);
    for (int k = 0; k < 3; k++) q->X[k] = c[k] + r[k] * a->depth;
    const float x = dot3(r, q->X) * s;
    q->A[0] = s * r[0] * r[0], q->A[1] = s * r[0] * r[1], q->A[2] = s * r[0] * r[2], q->A[3] = s * r[1] * r[1], q->A[4] = s * r[1] * r[2], q->A[5] = s * r[2] * r[2];
    for (int k = 0; k < 3; k++) q->b[k] = r[k] * x;
    q->w = W0, q->nk = 0;
}
static void add_key(ar_pose *a, const ar_ref *refs, int nref) {
    if (a->nkf == AR_KF) drop_oldest(a);
    ar_kf *k = &a->kf[a->nkf++];
    memset(k, 0, sizeof *k);
    k->p = a->pose;
    float dep[AR_MAXP], c[3];
    int n = 0;
    centre(&a->pose, c);
    for (int i = 0; i < AR_MAXP; i++) {   /* typical distance from the corners we trust */
        const ar_pt *q = &a->pt[i];
        if (!q->live || q->w < .3f) continue;
        const float d[3] = {q->X[0] - c[0], q->X[1] - c[1], q->X[2] - c[2]};
        float v = sqrtf(dot3(d, d));
        int j = n++;
        for (; j && dep[j - 1] > v; j--) dep[j] = dep[j - 1];
        dep[j] = v;
    }
    if (n >= 8) a->depth = dep[n / 2];
    for (int i = 0; i < AR_MAXP; i++) {
        ar_pt *q = &a->pt[i];
        if (!q->live) continue;
        if (q->w <= 0) seed(a, q);
        lens_ray(&a->lens, q->u, q->v, k->b[i]);
        k->vis[i >> 5] |= 1u << (i & 31), q->ku = q->u, q->kv = q->v;
        if (q->nk < 255) q->nk++;
    }
    for (int i = 0; i < nref && i < AR_KREF; i++, k->nref++) lens_ray(&a->lens, refs[i].u, refs[i].v, k->rb[i]), memcpy(k->rX[i], refs[i].X, sizeof k->rX[i]);
    a->since = 0, a->key = a->cur;
}

void ar_ray(const ar_lens *l, float u, float v, float r[3]) { lens_ray(l, u, v, r); }
/* Several markers on one flat wall, solved together from one picture: where the camera is AND where each sheet really hangs. Together they span a
 * metre or so, so there is none of the "tilted which way?" doubt a single small square has. What is known about the sheets builds up in `info`
 * (inverse variances), starting loose, so they can be hung by eye. lay: x, y, turn of each of the wall's m markers. Returns the fit in px, < 0 = no. */
#define WPX .6f                   /* corner noise, px */
#define WGAIN .12f                /* neighbouring pictures share their errors: count each for less than one */
static void put(const float *l, float h, float X[4][3], float D[4][3]) {   /* corners, and how they move with the turn */
    static const float S[4][2] = {{-1, 1}, {1, 1}, {1, -1}, {-1, -1}};
    const float c = cosf(l[2]) * h, s = sinf(l[2]) * h;
    for (int k = 0; k < 4; k++) {
        X[k][0] = l[0] + c * S[k][0] - s * S[k][1], X[k][1] = l[1] + s * S[k][0] + c * S[k][1], X[k][2] = 0;
        D[k][0] = -s * S[k][0] - c * S[k][1], D[k][1] = c * S[k][0] - s * S[k][1], D[k][2] = 0;
    }
}
void ar_wall_start(ar_wall *w) {
    memset(w->info, 0, sizeof w->info), memcpy(w->l0, w->l, sizeof w->l0), w->seen = 0;
    for (int i = 0; i < 3 * w->m; i++) w->info[i][i] = i % 3 == 2 ? 1 / (.12f * .12f) : 1 / (.15f * .15f);
}
float ar_wall_fit(const ar_lens *lens, ar_wall *w, const int *who, const ar_ref *r, int n, const ar_se3 *guess, bool keep, ar_se3 *out) {
    const int M = 3 * w->m, D = 6 + M;
    const float f = (lens->fx + lens->fy) * .5f, G = keep ? WGAIN / (WPX * WPX) : 1 / (WPX * WPX);
    obs o[4 * AR_WM];
    float best = -1, bl[AR_WM][3];
    static double A[(6 + 3 * AR_WM) * (6 + 3 * AR_WM)], Q[(6 + 3 * AR_WM) * (6 + 3 * AR_WM)];   /* one caller, one thread */
    if (n < 2 || w->m > AR_WM) return -1;
    for (int q = 0; q < n; q++) {
        float X[4][3], d[4][3];
        put(w->l[who[q]], w->half, X, d);
        for (int k = 0; k < 4; k++) lens_ray(lens, r[4 * q + k].u, r[4 * q + k].v, o[4 * q + k].b), memcpy(o[4 * q + k].X, X[k], 12), o[4 * q + k].w = 1, o[4 * q + k].src = -1;
    }
    for (int c = guess ? 0 : 1; c < 2; c++) {
        ar_se3 p;
        float l[AR_WM][3];
        if (c == 0) p = *guess;
        else if (best >= 0 && best < 1.2f) break;   /* the guess was right: done */
        else if (!from_marker(o, 4 * n, &p)) continue;
        memcpy(l, w->l, sizeof l);
        float rms = -1;
        bool good = true;
        for (int it = 0; it < (c ? 12 : 5) && good; it++) {
            double g[6 + 3 * AR_WM] = {0};
            float se = 0, big = 0;
            memset(A, 0, sizeof(double) * (size_t)(D * D));
            for (int q = 0; q < n; q++) {
                const int b = 6 + 3 * who[q];
                float X[4][3], T[4][3];
                put(l[who[q]], w->half, X, T);
                for (int k = 0; k < 4; k++) {
                    float e[3], J[3][6], P[3][3];
                    if (!lin(&p, X[k], o[4 * q + k].b, e, J, P)) { good = false; break; }
                    const float r2 = dot3(e, e) * f * f, c2 = it < 3 ? 900 : 9, wt = G * f * f / (1 + r2 / c2);
                    se += r2;
                    float F[3][9];
                    for (int m = 0; m < 3; m++) {
                        for (int i = 0; i < 6; i++) F[m][i] = J[m][i];
                        F[m][6] = P[m][0], F[m][7] = P[m][1], F[m][8] = P[m][0] * T[k][0] + P[m][1] * T[k][1];
                    }
                    for (int i = 0; i < 9; i++) {
                        const int I = i < 6 ? i : b + i - 6;
                        g[I] -= wt * (F[0][i] * e[0] + F[1][i] * e[1] + F[2][i] * e[2]);
                        for (int j = 0; j <= i; j++) A[I * D + (j < 6 ? j : b + j - 6)] += wt * (F[0][i] * F[0][j] + F[1][i] * F[1][j] + F[2][i] * F[2][j]);
                    }
                }
            }
            if (!good) break;
            rms = sqrtf(se / (float)(4 * n));
            memcpy(Q, A, sizeof(double) * (size_t)(D * D));   /* what this picture alone says */
            for (int i = 0; i < M; i++)
                for (int j = 0; j < M; j++) {
                    const float v = w->info[i][j];
                    g[6 + i] -= v * (l[j / 3][j % 3] - w->l[j / 3][j % 3]);
                    if (j <= i) A[(6 + i) * D + 6 + j] += v;
                }
            for (int i = 0; i < D; i++) A[i * D + i] = A[i * D + i] * 1.00001 + 1e-6;
            if (!chol_solve(A, g, D)) { good = false; break; }
            const float w3[3] = {(float)g[3], (float)g[4], (float)g[5]};
            float dR[9], t[3];
            rexp(w3, dR), mv(dR, p.t, t), mm(dR, p.R, p.R), ortho(p.R);
            for (int k = 0; k < 3; k++) p.t[k] = t[k] + (float)g[k];
            for (int i = 0; i < M; i++) l[i / 3][i % 3] += (float)g[6 + i];
            for (int i = 0; i < D; i++) big = fmaxf(big, fabsf((float)g[i]));
            if (it > 2 && big < 2e-4f) break;
        }
        if (!good || rms < 0 || rms > 40) continue;
        if (best < 0 || rms < best) best = rms, *out = p, memcpy(bl, l, sizeof bl);
        if (c == 1 && best != rms) keep = false;   /* Q belongs to the other try */
    }
    if (best < 0 || best > 1.8f) return -1;
    for (int i = 0; i < w->m; i++)   /* sheets don't walk: half a metre out is a misreading */
        if (fabsf(bl[i][0] - w->l0[i][0]) > .6f || fabsf(bl[i][1] - w->l0[i][1]) > .6f || fabsf(bl[i][2]) > .6f) return -1;
    float back[3];
    centre(out, back);
    if (back[2] < .1f) return -1;   /* behind the wall */
    if (keep) {
        /* fold the camera out of what this picture said, and add the rest to what is known. Old news fades slowly, down to the loose start */
        double P[36], K[6];
        for (int i = 0; i < 6; i++)
            for (int j = 0; j < 6; j++) P[i * 6 + j] = j <= i ? Q[i * D + j] : Q[j * D + i];
        for (int i = 0; i < 6; i++) P[i * 7] = P[i * 7] * 1.00001 + 1e-6;
        static float add[3 * AR_WM][3 * AR_WM];
        for (int c = 0; c < M; c++) {
            double Z[36];
            memcpy(Z, P, sizeof Z);
            for (int k = 0; k < 6; k++) K[k] = Q[(6 + c) * D + k];
            if (!chol_solve(Z, K, 6)) return best;
            for (int i = 0; i < M; i++) {
                double v = i >= c ? Q[(6 + i) * D + 6 + c] : Q[(6 + c) * D + 6 + i];
                for (int k = 0; k < 6; k++) v -= Q[(6 + i) * D + k] * K[k];
                add[i][c] = (float)v;
            }
        }
        for (int i = 0; i < M; i++)
            for (int j = 0; j < M; j++) {
                const float s = i != j ? 0 : i % 3 == 2 ? 1 / (.12f * .12f) : 1 / (.15f * .15f);
                w->info[i][j] = .997f * w->info[i][j] + .003f * s + .5f * (add[i][j] + add[j][i]);
            }
        memcpy(w->l, bl, sizeof w->l), w->seen++;
    }
    return best;
}
void ar_wall_corners(const ar_wall *w, int i, float X[4][3]) {
    float d[4][3];
    put(w->l[i], w->half, X, d);
}
/* All that is known, the camera with it, over from where it was thought to be to a little further along towards where it is: k = 0 nothing, 1 all the way */
static void nudge(ar_pose *a, const ar_se3 *is, float k) {
    const ar_se3 o = a->pose;
    float D[9], w[3], x[3], y[3], co[3], cn[3];
    ar_se3 p;
    mmt(is->R, o.R, D), rlog(D, w);
    for (int i = 0; i < 3; i++) w[i] *= k;
    rexp(w, D), mm(D, o.R, p.R), ortho(p.R);
    centre(&o, co), centre(is, cn);
    for (int i = 0; i < 3; i++) cn[i] = co[i] + (cn[i] - co[i]) * k;
    mv(p.R, cn, x);
    for (int i = 0; i < 3; i++) p.t[i] = -x[i];
    const float d[3] = {p.t[0] - o.t[0], p.t[1] - o.t[1], p.t[2] - o.t[2]};
    for (int q = 0; q < a->nhist + a->nkf; q++) {
        ar_se3 *h = q < a->nhist ? &a->hist[q].p : &a->kf[q - a->nhist].p;
        mmt(h->R, o.R, D), mv(D, d, x), mm(D, p.R, h->R);
        for (int i = 0; i < 3; i++) h->t[i] += x[i];
    }
    for (int i = 0; i < AR_MAXP; i++) {
        ar_pt *q = &a->pt[i];
        if (!q->live || q->w <= 0) continue;
        mv(o.R, q->X, x);
        for (int z = 0; z < 3; z++) x[z] -= d[z];
        mtv(p.R, x, y), memcpy(q->X, y, sizeof y);
        q->b[0] = q->A[0] * y[0] + q->A[1] * y[1] + q->A[2] * y[2], q->b[1] = q->A[1] * y[0] + q->A[3] * y[1] + q->A[4] * y[2], q->b[2] = q->A[2] * y[0] + q->A[4] * y[1] + q->A[5] * y[2];
    }
    a->pose = p;
}
/* the place is certain (several markers agree): start from here */
void ar_pose_set(ar_pose *a, const ar_se3 *p, uint64_t t_us, float err) {
    float c[3];
    ar_pose_reset(a);
    centre(p, c);
    a->state = AR_TRACKING, a->pose = *p, a->hist[0].p = *p, a->hist[0].t = t_us, a->nhist = 1, a->t_us = t_us, a->tag_us = t_us, a->tag_err = err, a->proven = 5, a->pend_n = 0, a->doubt = 0;
    a->depth = sqrtf(dot3(c, c)) + .1f;
}
void ar_pose_move(ar_pose *a, const ar_se3 *p) {
    const ar_se3 o = a->pose;
    float D[9], d[3], x[3], y[3];
    for (int k = 0; k < 3; k++) d[k] = p->t[k] - o.t[k];
    for (int i = 0; i < a->nhist; i++) {   /* the camera moved just as it did, only seen from the other room */
        ar_se3 *h = &a->hist[i].p;
        mmt(h->R, o.R, D), mv(D, d, x), mm(D, p->R, h->R);
        for (int k = 0; k < 3; k++) h->t[k] += x[k];
    }
    for (int i = 0; i < AR_MAXP; i++) {
        ar_pt *q = &a->pt[i];
        if (!q->live || q->w <= 0) continue;
        mv(o.R, q->X, x);
        for (int k = 0; k < 3; k++) x[k] -= d[k];
        mtv(p->R, x, y), memcpy(q->X, y, sizeof y);
        memset(q->A, 0, sizeof q->A);
        const float s = PRIOR * 50 / (a->depth * a->depth);
        q->A[0] = q->A[3] = q->A[5] = s;
        for (int k = 0; k < 3; k++) q->b[k] = s * q->X[k];
    }
    a->pose = *p, a->nkf = 0, a->twin_n = 0, a->tagoff = a->doubt = 0;
}
float ar_refs_fit(const ar_lens *lens, const ar_ref *r, int n, ar_se3 *p) {
    if(n<1) return -1;
    obs o[32];
    n = n < 32 ? n : 32;
    for (int i = 0; i < n; i++) lens_ray(lens, r[i].u, r[i].v, o[i].b), memcpy(o[i].X, r[i].X, 12), o[i].w = 1, o[i].src = -1;
    if (solve(o, n, (lens->fx + lens->fy) * .5f, p, 12) < 0) return -1;
    float off = 0;   /* every corner counts the same here: solve() looks away from the ones that don't fit */
    for (int i = 0; i < n; i++) {
        float u, v;
        off += ar_project(lens, p, r[i].X, &u, &v) ? fminf(40, hypotf(u - r[i].u, v - r[i].v)) : 40;
    }
    return off / (float)n;
}
/* one marker, and the two ways it can be tilted: both places the camera may be */
int ar_marker_tilts(const ar_lens *lens, const ar_ref r[4], ar_se3 out[2]) {
    const float f = (lens->fx + lens->fy) * .5f;
    obs o[4];
    for (int i = 0; i < 4; i++) lens_ray(lens, r[i].u, r[i].v, o[i].b), memcpy(o[i].X, r[i].X, 12), o[i].w = 1, o[i].src = -1;
    if (!from_marker(o, 4, &out[0])) return 0;
    float C[3], x[3], nc[3], v[3], g[3], ax[3], dR[9], t[3], e1[3], e2[3];
    for (int k = 0; k < 3; k++) e1[k] = o[1].X[k] - o[0].X[k], e2[k] = o[3].X[k] - o[0].X[k];
    float nw[3] = {e2[1] * e1[2] - e2[2] * e1[1], e2[2] * e1[0] - e2[0] * e1[2], e2[0] * e1[1] - e2[1] * e1[0]};   /* which way it faces: on a box, any way */
    const float nl = 1 / sqrtf(dot3(nw, nw));
    for (int k = 0; k < 3; k++) nw[k] *= nl;
    for (int k = 0; k < 3; k++) C[k] = (o[0].X[k] + o[1].X[k] + o[2].X[k] + o[3].X[k]) * .25f;
    mv(out[0].R, C, x), mv(out[0].R, nw, nc);
    for (int k = 0; k < 3; k++) x[k] += out[0].t[k];
    const float d = 1 / sqrtf(dot3(x, x));
    for (int k = 0; k < 3; k++) v[k] = x[k] * d;
    const float vn = dot3(v, nc);
    for (int k = 0; k < 3; k++) g[k] = 2 * vn * v[k] - nc[k];
    ax[0] = nc[1] * g[2] - nc[2] * g[1], ax[1] = nc[2] * g[0] - nc[0] * g[2], ax[2] = nc[0] * g[1] - nc[1] * g[0];
    const float sn = sqrtf(dot3(ax, ax)), an = atan2f(sn, dot3(nc, g));
    for (int k = 0; k < 3; k++) ax[k] *= sn > 1e-6f ? an / sn : 0;
    rexp(ax, dR), mm(dR, out[0].R, out[1].R), mv(out[1].R, C, t);
    for (int k = 0; k < 3; k++) out[1].t[k] = x[k] - t[k];
    int n = 0;
    for (int k = 0; k < 2; k++) {
        ar_se3 p = out[k];
        const float e = solve(o, 4, f, &p, 10);
        if (e >= 0 && e < 2) out[n++] = p;
    }
    return n;
}
static float marker_err(const ar_pose *a, const ar_ref *refs, int nref) {
    float off = 0;
    for (int i = 0; i < nref; i++) {
        float u, v;
        off += ar_project(&a->lens, &a->pose, refs[i].X, &u, &v) ? fminf(100, hypotf(u - refs[i].u, v - refs[i].v)) : 100;
    }
    return nref ? off / nref : 0;
}

/* A small flat square looks nearly the same tilted one way or the other, and what is wrong at the first look used to stay wrong: from then on only the
 * places near the present one were tried. So with one marker in view the other way is tried as well, in every picture. The corners' errors are averaged
 * over ten pictures or so, each with its sign: noise goes away in that, and so does the half line an analog picture jumps up and down. What is
 * left is what a wrong tilt can't explain. True: change over, *p is the place */
#ifndef TWIN
#define TWIN .3f     /* and he is more likely to be looking at the wall than along it: this much, in px squared */
#endif
#ifndef TWINUP
#define TWINUP .5f   /* and to be about level: the world is never on its side while he sits on the floor. Up close the corners say a hundred times more than this */
#endif
static bool twin(ar_pose *a, const obs *o, const ar_ref *r, float f, ar_se3 *p) {
    ar_se3 c[2];
    float e1[3], e2[3], n[3], C[3], x[3], nc[3], g[3], ax[3], dR[9], t[3], s[2] = {0, 0}, z[2];
    const float mx = r[0].X[0] + r[2].X[0], my = r[0].X[1] + r[2].X[1] + 7 * (r[0].X[2] + r[2].X[2]);
    if (a->twin_n && (fabsf(mx - a->twin_x[0]) > .1f || fabsf(my - a->twin_x[1]) > .1f)) a->twin_n = 0;
    a->twin_x[0] = mx, a->twin_x[1] = my;
    c[0] = a->pose;
    if (solve(o, 4, f, &c[0], 6) < 0) return false;
    for (int k = 0; k < 3; k++) e1[k] = r[1].X[k] - r[0].X[k], e2[k] = r[3].X[k] - r[0].X[k], C[k] = (r[0].X[k] + r[1].X[k] + r[2].X[k] + r[3].X[k]) * .25f;
    n[0] = e2[1] * e1[2] - e2[2] * e1[1], n[1] = e2[2] * e1[0] - e2[0] * e1[2], n[2] = e2[0] * e1[1] - e2[1] * e1[0];   /* out of the sheet */
    const float l = 1 / sqrtf(dot3(n, n));
    for (int k = 0; k < 3; k++) n[k] *= l;
    mv(c[0].R, C, x), mv(c[0].R, n, nc);
    for (int k = 0; k < 3; k++) x[k] += c[0].t[k];
    const float d2 = dot3(x, x), vn = dot3(x, nc) / d2;
    for (int k = 0; k < 3; k++) g[k] = 2 * vn * x[k] - nc[k];   /* turned over the line we look along */
    ax[0] = nc[1] * g[2] - nc[2] * g[1], ax[1] = nc[2] * g[0] - nc[0] * g[2], ax[2] = nc[0] * g[1] - nc[1] * g[0];
    const float sn = sqrtf(dot3(ax, ax)), an = atan2f(sn, dot3(nc, g));
    for (int k = 0; k < 3; k++) ax[k] *= sn > 1e-6f ? an / sn : 0;
    rexp(ax, dR), mm(dR, c[0].R, c[1].R), mv(c[1].R, C, t);
    for (int k = 0; k < 3; k++) c[1].t[k] = x[k] - t[k];
    if (solve(o, 4, f, &c[1], 10) < 0) return false;
    mv(c[1].R, n, g), mv(c[0].R, n, nc);
    if (dot3(g, nc) > .97f) return false;   /* square on to it: there is only one way */
    const float w = a->twin_n < 9 ? 1 / (float)(a->twin_n + 1) : .1f;
    for (int q = 0; q < 2; q++) {
        for (int i = 0; i < 4; i++) {
            float u, v;
            if (!ar_project(&a->lens, &c[q], r[i].X, &u, &v)) u = v = 99;
            u = fmaxf(-6, fminf(6, u - r[i].u)), v = fmaxf(-6, fminf(6, v - r[i].v));
            if (!a->twin_n) a->twin[q][2 * i] = a->twin[q][2 * i + 1] = 0;
            a->twin[q][2 * i] += w * (u - a->twin[q][2 * i]), a->twin[q][2 * i + 1] += w * (v - a->twin[q][2 * i + 1]);
            s[q] += a->twin[q][2 * i] * a->twin[q][2 * i] + a->twin[q][2 * i + 1] * a->twin[q][2 * i + 1];
        }
        z[q] = q ? g[2] : nc[2], s[q] += TWIN * (1 - fabsf(z[q])) + TWINUP * c[q].R[7] * c[q].R[7];
    }
    a->twin_n += a->twin_n < 1000;
    if (a->twin_n < 8 || s[0] < 1.6f * s[1] + .08f) return false;
    for (int i = 0; i < 8; i++) { const float q = a->twin[0][i]; a->twin[0][i] = a->twin[1][i], a->twin[1][i] = q; }
    *p = c[1], a->flips++;
    return true;
}

ar_state ar_pose_step(ar_pose *a, const uint8_t *luma, int stride, uint64_t t_us, const ar_ref *refs, int nref) {
#ifndef KEEP_LOST
    if (a->state == AR_LOST && nref < 4 && !(a->pend_n > 0 && t_us - a->pend_us < 200000)) {   /* no place and no marker lately: corners would be work for nothing. The time goes to looking for markers */
        for (int i = 0; i < AR_MAXP; i++) a->pt[i].live = 0;
        a->t_us = t_us, a->ntracked = a->n3d = 0;
        return AR_LOST;
    }
#endif
    const float f = (a->lens.fx + a->lens.fy) * .5f;
    const int prev = a->cur;
    uint8_t *to = lev(a, 0, 0);
    int cur = 0;
    while (cur == prev || cur == a->key) cur++;
    to = lev(a, cur, 0);
    if (luma != to) {   /* it wasn't put there right away */
        for (int y = 0; y < AR_H; y++) memcpy(to + y * AR_W, luma + y * stride, AR_W);
        a->small[cur] = 0;
    }
    a->cur = cur;

    ar_se3 guess = a->pose;
    const bool had = a->state == AR_TRACKING && predict(a, t_us, &guess);
    /* 1. follow the corners, starting where the expected camera move would put them */
    float dRot[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    /* a sheet has just said where the camera is, a good deal better than going on as before could */
    float df = 9;
    if (a->sure && had) { float q[9], w_[3]; mmt(a->given.R, guess.R, q), rlog(q, w_), df = dot3(w_, w_); }
    const ar_se3 *to_ = df < .09f ? &a->given : &guess;
    if (had) mmt(to_->R, a->pose.R, dRot);
    int alive = 0;
    for (int i = 0; i < AR_MAXP; i++) {
        ar_pt *q = &a->pt[i];
        if (!q->live) continue;
        if (a->nmask && masked(a, q->u, q->v)) { q->live = 0, clear_vis(a, i); continue; }
        float gu = q->u, gv = q->v;
        bool plain = false;
        if (had) {
            float u0, v0, u1, v1;
            if (q->w > 0 && ar_project(&a->lens, &a->pose, q->X, &u0, &v0) && ar_project(&a->lens, to_, q->X, &u1, &v1)) gu += u1 - u0, gv += v1 - v0, plain = q->w > .3f;
            else {
                float r[3], x[3];
                lens_ray(&a->lens, q->u, q->v, r);
                mv(dRot, r, x);
                if (lens_px(&a->lens, x, &u1, &v1)) gu = u1, gv = v1;
            }
        }
        /* Its distance is known, so it must be right there: straight from the last key picture then, in full size only. That is all the work for most of them */
        if (PLAIN && plain && KEYLOCK && q->nk && a->key != prev) {
            float ku = gu, kv = gv;
            if (follow(a, a->key, cur, 0, q->ku, q->kv, &ku, &kv) && fabsf(ku - gu) + fabsf(kv - gv) < 2.5f) { q->u = ku, q->v = kv, alive++; continue; }
        }
        if (follow(a, prev, cur, plain && to_ == &a->given ? 1 : AR_LV - 1, q->u, q->v, &gu, &gv)) {
            q->u = gu, q->v = gv, alive++;
            if (KEYLOCK && q->nk && a->key != prev && !plain) {   /* then line it up with the last key picture, so small errors don't add up */
                float ku = gu, kv = gv;
                if (follow(a, a->key, cur, 0, q->ku, q->kv, &ku, &kv) && fabsf(ku - gu) + fabsf(kv - gv) < 1.5f) q->u = ku, q->v = kv;
            }
        }
        else q->live = 0, clear_vis(a, i);
    }
    a->ntracked = alive;

    /* 2. the camera pose, from corners with known depth plus any marker */
    obs o[AR_MAXP + 32];
    int n = 0;
    if (nref > 32) nref = 32;
    for (int i = 0; i < nref; i++, n++) {
        lens_ray(&a->lens, refs[i].u, refs[i].v, o[n].b);
        memcpy(o[n].X, refs[i].X, sizeof o[n].X), o[n].w = TAGW, o[n].src = -1;
    }
    bool ok = false, relock = false;
    /* One picture's edges are right, but tremble a little with the picture's noise. The corners on the wall are steady from picture to picture, but creep away.
     * So: go by the corners from one picture to the next, and draw the lot towards what the sheet says, a bit at a time. Only when they are far apart, or
     * there are no corners to go by, what the sheet says is it */
    float apart = 9;
    if (a->sure && had) {
        float dR[9], w_[3], c1[3], c2[3];
        mmt(a->given.R, guess.R, dR), rlog(dR, w_), centre(&guess, c1), centre(&a->given, c2);
        const float dc[3] = {c2[0] - c1[0], c2[1] - c1[1], c2[2] - c1[2]};
        apart = sqrtf(dot3(w_, w_)) + sqrtf(dot3(dc, dc)) / (a->depth + .1f);
    }
    a->far = a->sure && apart > FARAWAY ? a->far + 1 : 0;
    const bool soft = a->sure && nref >= 4 && had && (a->n3d - nref >= FEW || a->was_soft) && a->far < 4 && apart < .5f;
    const bool sure = a->sure && nref >= 4 && !soft;
    if (sure) {
        ok = true, a->rms = 0;
        if (!had) ar_pose_reset(a), a->pose = a->given, a->proven = 5, a->pend_n = 0;
        else if (!a->was_sure) a->pose = guess, ar_pose_move(a, &a->given);   /* it had to do without for a while: what it was off by is no movement */
        else a->pose = a->given;
        float c[3];
        centre(&a->pose, c);
        const float d[3] = {refs[0].X[0] - c[0], refs[0].X[1] - c[1], refs[0].X[2] - c[2]};
        if (!had) a->depth = sqrtf(dot3(d, d));
        int good = nref;
        for (int i = 0; i < AR_MAXP; i++) {   /* a corner that isn't where it should be is no corner of the room: a monster, a shadow, a reflection */
            ar_pt *q = &a->pt[i];
            float u, v;
            if (!q->live || q->w <= 0) continue;
            const float r = ar_project(&a->lens, &a->pose, q->X, &u, &v) ? hypotf(u - q->u, v - q->v) : 99;
            if (r < 2) good += q->w > .3f, q->bad = 0;
            else if (q->w > .3f && (r > 9 || ++q->bad > 5)) q->live = 0, clear_vis(a, i);
        }
        a->n3d = good, a->tagoff = a->doubt = 0;
    } else if (had) {
        for (int i = 0; i < AR_MAXP; i++)
            if (a->pt[i].live && a->pt[i].w > 0) {
                lens_ray(&a->lens, a->pt[i].u, a->pt[i].v, o[n].b);
                memcpy(o[n].X, a->pt[i].X, sizeof o[n].X);
                o[n].w = a->pt[i].w, o[n].src = i, n++;
            }
        ar_se3 p = guess;
        if (n >= 6) {
            a->rms = solve(o, n, f, &p, 6);
            ok = a->rms >= 0 && a->rms < 2.5f;
        }
        int good = 0, tbad = 0, twild = 0;
        if (ok)
            for (int i = 0; i < n; i++) {
                float x[3];
                mv(p.R, o[i].X, x);
                for (int k = 0; k < 3; k++) x[k] += p.t[k];
                const float d = 1 / sqrtf(dot3(x, x)), e[3] = {x[0] * d - o[i].b[0], x[1] * d - o[i].b[1], x[2] * d - o[i].b[2]};
                const float r = sqrtf(dot3(e, e)) * f;
                if (o[i].src < 0) { good += r < 3, tbad += r > 4, twild += r > 10; continue; }
                ar_pt *q = &a->pt[o[i].src];
                if (r < 2) good++, q->bad = 0;
                else if (q->w <= UNPROVEN && r < 40) continue;   /* its distance is only a guess: no blame until it is known */
                else if (r > 8 || ++q->bad > 3) q->live = 0, clear_vis(a, o[i].src);
            }
        a->n3d = good;
        if (good < 7) ok = false;
        if (ok) a->pose = p;
        /* would the markers alone put the camera somewhere that fits them far better? then the corners are pulling us off */
        if (ok && nref >= 4 && DOUBT) {
            ar_se3 only = a->pose;
            const float all = marker_err(a, refs, nref);
            if (all > .12f && solve(o, nref, f, &only, 4) >= 0) {
                const ar_se3 keep = a->pose;
                a->pose = only;
                const float alone = marker_err(a, refs, nref);
                a->pose = keep;
                a->doubt = all > DOUBTX * alone + .1f ? a->doubt + 1 : 0;
            } else a->doubt = 0;
        }
        a->tagoff = tbad > 1 ? a->tagoff + 1 : nref ? 0 : a->tagoff;
        relock = !soft && nref >= 4 && (a->tagoff >= 3 || a->doubt >= HARD || (twild >= 3 && twild * 2 > nref));   /* the marker keeps disagreeing: we have drifted, trust the marker */
    }
    ar_se3 other;
    const bool over = !sure && !soft && ok && nref == 4 && !a->tilt_known && twin(a, o, refs, f, &other);
    if (nref > 4) a->twin_n = 0;
    if (!ok || relock || over) {
        ar_se3 p = {{1, 0, 0, 0, 1, 0, 0, 0, 1}, {0, 0, 0}};
        if (over) p = other;
        if (nref >= 4) {
            const float r = over ? .1f : settle(a, o, nref, f, t_us, &p);
            if (r >= 0) {
                if (ok) {   /* carry the corners across so they keep their place relative to the camera */
                    float dR[9], dt[3], y[3];   /* world shift: X' = Rn^T (Ro X + to - tn) */
                    const float d[3] = {a->pose.t[0] - p.t[0], a->pose.t[1] - p.t[1], a->pose.t[2] - p.t[2]};
                    mtv(p.R, d, dt);
                    for (int i = 0; i < 3; i++)
                        for (int j = 0; j < 3; j++) dR[3 * i + j] = p.R[i] * a->pose.R[j] + p.R[3 + i] * a->pose.R[3 + j] + p.R[6 + i] * a->pose.R[6 + j];
                    for (int i = 0; i < AR_MAXP; i++) {
                        ar_pt *q = &a->pt[i];
                        if (!q->live || q->w <= 0) continue;
                        mv(dR, q->X, y);
                        for (int k = 0; k < 3; k++) q->X[k] = y[k] + dt[k];
                        memset(q->A, 0, sizeof q->A), memset(q->b, 0, sizeof q->b);
                        const float s_ = PRIOR * 50 / (a->depth * a->depth);
                        q->A[0] = q->A[3] = q->A[5] = s_;
                        for (int k = 0; k < 3; k++) q->b[k] = s_ * q->X[k];
                    }
                    a->nkf = 0;
                } else {
                    float c[3];
                    centre(&p, c);
                    const float d[3] = {refs[0].X[0] - c[0], refs[0].X[1] - c[1], refs[0].X[2] - c[2]};
                    a->depth = sqrtf(dot3(d, d));
                    ar_pose_reset(a);
                }
                a->pose = p, a->rms = r, a->nhist = 0, a->n3d = nref, a->tagoff = 0, a->doubt = 0, a->proven = ok && a->proven >= 5 ? 5 : 0, a->pend_n = 0, ok = true;   /* put right by its marker while following: that place has been voted for already, no need to blink */
            }
        }
    }
    if (soft && !ok) ok = true, a->pose = a->given, a->n3d = nref;   /* the corners make no sense together: a monster walked in front of them, or it was all a blur */
    if (ok) {
        a->state = AR_TRACKING, a->weak = 0;
        const int m = a->nhist < AR_HIST ? a->nhist : AR_HIST - 1;
        memmove(&a->hist[1], &a->hist[0], sizeof a->hist[0] * (size_t)m);
        a->hist[0].p = a->pose, a->hist[0].t = t_us;
        a->nhist = m + 1;
        /* a new key picture when the view has moved on enough */
        float mv_ = 0;
        int nm = 0, fresh = 0;
        for (int i = 0; i < AR_MAXP; i++)
            if (a->pt[i].live) {
                if (a->pt[i].nk) mv_ += fabsf(a->pt[i].u - a->pt[i].ku) + fabsf(a->pt[i].v - a->pt[i].kv), nm++;
                else fresh++;
            }
        a->since++;
        const bool pulled = DOUBT && a->doubt >= DOUBT && nref >= 4 && a->since >= 2;
        if (!a->nkf || pulled || (a->since >= KFMIN && (mv_ > KFMOVE * nm || nm < 25 || fresh > nm)) || a->since > 45 || (nref >= 4 && a->since >= 2 && a->nkf && a->kf[a->nkf - 1].nref == 0)) {
            add_key(a, refs, nref);
            if (sure) { measure(a); goto kept; }
            const float off = marker_err(a, refs, nref);
            int seen = 0;
            for (int q = 0; q < a->nkf; q++) seen += a->kf[q].nref >= 4;
            const ar_se3 was = a->pose;
            ar_se3 kp[AR_KF];
            static float bX[AR_MAXP][10];
            for (int q = 0; q < a->nkf; q++) kp[q] = a->kf[q].p;
            for (int q = 0; q < AR_MAXP; q++) memcpy(bX[q], a->pt[q].X, 12), memcpy(bX[q] + 3, a->pt[q].A, 24), bX[q][9] = a->pt[q].w;
            const bool loose = nref >= 4 && (off > LOOSE || pulled) && seen >= 1;
            if (loose)   /* what older pictures said was in the drifted frame: keep the shape, drop the grip */
                for (int i = 0; i < AR_MAXP; i++) {
                    ar_pt *q = &a->pt[i];
                    if (!q->live || q->w <= 0) continue;
                    const float s_ = PRIOR * 5 / (a->depth * a->depth);
                    memset(q->A, 0, sizeof q->A), q->A[0] = q->A[3] = q->A[5] = s_;
                    for (int k = 0; k < 3; k++) q->b[k] = s_ * q->X[k];
                }
            if (YOUNG) cross(a);
            refine(a, loose ? 2 * ITERS : soft ? SOFTI : ITERS, loose);   /* a sheet has the last word anyway: once is enough then */
            a->pose = a->kf[a->nkf - 1].p;
            {   /* never accept a correction that fits worse, or throws the camera somewhere else */
                float dR_[9], w_[3], a_[3], b_[3];
                mmt(a->pose.R, was.R, dR_), rlog(dR_, w_), centre(&a->pose, a_), centre(&was, b_);
                const float df[3] = {a_[0] - b_[0], a_[1] - b_[1], a_[2] - b_[2]}, lim = loose ? .35f : .08f;
                const bool sane = dot3(w_, w_) < lim * lim && dot3(df, df) < a->depth * a->depth * lim * lim;
                if (!sane || !(marker_err(a, refs, nref) <= off + .3f)) {
                    a->pose = was;
                    for (int q = 0; q < a->nkf; q++) a->kf[q].p = kp[q];
                    for (int q = 0; q < AR_MAXP; q++) memcpy(a->pt[q].X, bX[q], 12), memcpy(a->pt[q].A, bX[q] + 3, 24), a->pt[q].w = bX[q][9];
                    for (int q = 0; q < AR_MAXP; q++) {   /* b must match A again */
                        ar_pt *z = &a->pt[q];
                        const float *A = z->A, *X = z->X;
                        z->b[0] = A[0] * X[0] + A[1] * X[1] + A[2] * X[2], z->b[1] = A[1] * X[0] + A[3] * X[1] + A[4] * X[2], z->b[2] = A[2] * X[0] + A[4] * X[1] + A[5] * X[2];
                    }
                }
            }
            if (a->nhist > 1) {   /* move the recent history with it, so the correction isn't read as motion */
                const ar_se3 o0 = a->hist[0].p;
                float dR[9], c0[3], c1[3];
                mmt(a->pose.R, o0.R, dR), centre(&o0, c0), centre(&a->pose, c1);
                for (int i = 1; i < a->nhist; i++) {
                    float ci[3], R[9], t[3];
                    centre(&a->hist[i].p, ci);
                    for (int k_ = 0; k_ < 3; k_++) ci[k_] += c1[k_] - c0[k_];
                    /* keep each old turn relative to the newest */
                    float rel[9];
                    mmt(a->hist[i].p.R, o0.R, rel), mm(rel, a->pose.R, R), mv(R, ci, t);
                    memcpy(a->hist[i].p.R, R, sizeof R);
                    for (int k_ = 0; k_ < 3; k_++) a->hist[i].p.t[k_] = -t[k_];
                }
                (void)dR;
            }
            a->hist[0].p = a->pose;
        kept:;
        }
        if (soft) nudge(a, &a->given, apart > FARAWAY * .6f ? .3f : PULL);
        if (nref >= 4) {
            a->tag_err = marker_err(a, refs, nref);
            if (a->tag_err < 2.5f) a->tag_us = t_us, a->proven += nref >= 8 ? 3 : 1, a->proven = a->proven < 100 ? a->proven : 100;   /* two markers saying the same is worth more than one saying it twice */
            else a->proven = a->proven > 3 ? a->proven - 3 : 0;
        }
    } else if (a->state == AR_TRACKING && ++a->weak > 2)
        ar_pose_reset(a);   /* three misses in a row: lost, until a marker is seen again */
    a->t_us = t_us, a->was_sure = sure || soft, a->was_soft = soft;

    /* 3. top up with new corners in empty parts of the picture */
    memset(a->cell, 0, sizeof a->cell);
    for (int i = 0; i < AR_MAXP; i++)
        if (a->pt[i].live) {
            const int c = (int)a->pt[i].v / 30 * 15 + (int)a->pt[i].u / 32;
            if (a->cell[c] >= PERCELL && a->pt[i].w < .1f) KILL(4), a->pt[i].live = 0, clear_vis(a, i), a->ntracked--;
            else a->cell[c]++;
        }
    int slot = 0, budget = 14;
    static const uint8_t order[10] = {4, 5, 3, 6, 2, 7, 1, 8, 0, 9};
    const int phase = (int)(t_us / 1000 % 15);
    for (int r = 0; r < 10 && budget; r++)
        for (int q = 0; q < 15 && budget; q++) {
            const int cy = order[r], cx = (q + phase) % 15;
            if (a->cell[cy * 15 + cx]) continue;
            while (slot < AR_MAXP && a->pt[slot].live) slot++;
            if (slot >= AR_MAXP) goto done;
            const int x0 = cx * 32 < 8 ? 8 : cx * 32, y0 = cy * 30 < 8 ? 8 : cy * 30;
            const int x1 = cx * 32 + 32 > AR_W - 8 ? AR_W - 8 : cx * 32 + 32, y1 = cy * 30 + 30 > AR_H - 8 ? AR_H - 8 : cy * 30 + 30;
            int bx = 0, by = 0;
            budget--;
            if (corner(lev(a, cur, 0), x0, y0, x1, y1, &bx, &by) > CORNER_MIN && !(a->nmask && masked(a, (float)bx, (float)by))) {
                memset(&a->pt[slot], 0, sizeof a->pt[slot]), clear_vis(a, slot);
                a->pt[slot].u = bx, a->pt[slot].v = by, a->pt[slot].live = 1, a->pt[slot].id = ++a->next_id;
                if (a->state == AR_TRACKING) seed(a, &a->pt[slot]);
            }
        }
done:
    return a->state;
}
