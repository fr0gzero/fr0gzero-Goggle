#include "ar_steady.h"

#include <math.h>
#include <string.h>

/* how much the speed may wander from picture to picture, and how noisy one reading is, both squared: across and down, distance, tilt, roll.
 * Tuned on two flights (Tom, 23 Dec 2026): the smallest shake that doesn't leave the wall when he turns hard */
#ifndef AS_TUNE
#define AS_TUNE {{8e-7f, 4e-6f}, {1e-8f, 1e-5f}, {4e-7f, 1e-4f}, {8e-7f, 4e-6f}}
#endif
static const float TUNE[4][2] = AS_TUNE;
static const uint8_t WHICH[6] = {0, 0, 1, 2, 2, 3};
#define STEP_US 16667.0f

/* What is drawn now is seen two or three pictures after the camera's. Following speeds that far ahead makes a small quad's shaking bigger, so this is fitted to the shaking itself: the place
 * two (three, four) pictures on, out of the last eight readings. Each row adds up to 1. 8100 pictures of 5-1; fitted on either flight it does
 * as well on the other */
static const float NEXT[3][8] = {{0.8286f, 0.5720f, 0.1515f, -0.0965f, -0.1395f, -0.1478f, -0.1006f, -0.0677f},
                                 {0.8805f, 0.6471f, 0.2094f, -0.0835f, -0.2105f, -0.1809f, -0.1760f, -0.0860f},
                                 {0.9310f, 0.7096f, 0.2413f, -0.0912f, -0.2142f, -0.2256f, -0.2143f, -0.1366f}};

/* 11.3. Those keep a hovering quad's shaking down, but they were fitted to the tracker of 23 December and hang back in a turn: 1.8 pictures ahead instead of 2, 2.6 instead of 3. In a fast yaw
 * the monster was 16 px off its place, and came back when he stopped (fr0g, 29 Dec). These are fitted to three flights with today's tracker, and a steady turn comes out exact */
static const float SURE[3][8] = {{1.8121f, 0.0273f, -0.4124f, -0.3480f, -0.1202f, 0.0338f, -0.1018f, 0.1091f},
                                 {2.3623f, -0.2478f, -0.6266f, -0.2614f, -0.2644f, 0.0538f, -0.1850f, 0.1691f},
                                 {2.5713f, -0.0078f, -0.6728f, -0.6468f, -0.2804f, 0.0432f, -0.2464f, 0.2397f}};
#define PX_ (1 / 413.f)   /* a pixel of 960, seen straight on */

static void turn(const float w[3], const float R[9], float o[9]) {   /* o = exp(w) R */
    const float a = sqrtf(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]), s = a > 1e-6f ? sinf(a) / a : 1, c = a > 1e-6f ? (1 - cosf(a)) / (a * a) : .5f;
    const float E[9] = {1 - c * (w[1] * w[1] + w[2] * w[2]), c * w[0] * w[1] - s * w[2], c * w[0] * w[2] + s * w[1],
                        c * w[0] * w[1] + s * w[2], 1 - c * (w[0] * w[0] + w[2] * w[2]), c * w[1] * w[2] - s * w[0],
                        c * w[0] * w[2] - s * w[1], c * w[1] * w[2] + s * w[0], 1 - c * (w[0] * w[0] + w[1] * w[1])};
    float q[9];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) q[3 * i + j] = E[3 * i] * R[j] + E[3 * i + 1] * R[3 + j] + E[3 * i + 2] * R[6 + j];
    memcpy(o, q, sizeof q);
}
static void between(const float A[9], const float B[9], float w[3]) {   /* exp(w) B = A, for small turns up to half a radian or so */
    float D[9];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) D[3 * i + j] = A[3 * i] * B[3 * j] + A[3 * i + 1] * B[3 * j + 1] + A[3 * i + 2] * B[3 * j + 2];
    w[0] = (D[7] - D[5]) * .5f, w[1] = (D[2] - D[6]) * .5f, w[2] = (D[3] - D[1]) * .5f;
    const float s = sqrtf(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]), c = (D[0] + D[4] + D[8] - 1) * .5f, k = s > 1e-6f ? atan2f(s, c) / s : 1;
    for (int i = 0; i < 3; i++) w[i] *= k;
}
static void square_up(float R[9]) {   /* rounding creeps in over thousands of turns */
    float n = 1 / sqrtf(R[0] * R[0] + R[1] * R[1] + R[2] * R[2]);
    for (int k = 0; k < 3; k++) R[k] *= n;
    const float d = R[0] * R[3] + R[1] * R[4] + R[2] * R[5];
    for (int k = 0; k < 3; k++) R[3 + k] -= d * R[k];
    n = 1 / sqrtf(R[3] * R[3] + R[4] * R[4] + R[5] * R[5]);
    for (int k = 0; k < 3; k++) R[3 + k] *= n;
    R[6] = R[1] * R[5] - R[2] * R[4], R[7] = R[2] * R[3] - R[0] * R[5], R[8] = R[0] * R[4] - R[1] * R[3];
}
void ar_steady_step(ar_steady *s, const ar_se3 *p, uint64_t t_us, const float X[3]) {
    float P[3], z[3], e[6];
    for (int i = 0; i < 3; i++) P[i] = p->R[3 * i] * X[0] + p->R[3 * i + 1] * X[1] + p->R[3 * i + 2] * X[2] + p->t[i];
    if (P[2] < .02f) {   /* beside or behind us: nothing to follow */
        s->on = false;
        return;
    }
    z[0] = P[0] / P[2], z[1] = P[1] / P[2], z[2] = logf(P[2]);
    const float dt = t_us > s->t ? (float)(t_us - s->t) / STEP_US : 0;
    if (s->on && dt < .25f) return;   /* the same picture again */
    const int gap = dt < 1.5f ? 1 : (int)(dt + .5f);
    if (!s->on || dt > 12 || memcmp(s->X, X, sizeof s->X)) {
        memset(s, 0, sizeof *s);
        s->on = true, s->t = t_us;
        memcpy(s->X, X, sizeof s->X), memcpy(s->x, z, sizeof z), memcpy(s->R, p->R, sizeof s->R);
        for (int a = 0; a < 6; a++) s->C[a][0] = TUNE[WHICH[a]][1], s->C[a][2] = a == 2 ? 1e-4f : 1e-3f;
        s->h[0][0] = z[0], s->h[0][1] = z[1], s->nh = 1;
        memcpy(s->was[0].R, p->R, sizeof p->R), memcpy(s->was[0].t, p->t, sizeof p->t), s->was[0].at = t_us, s->nw = 1;
        return;
    }
    s->t = t_us;
    float w[3];
    for (int k = 0; k < 3; k++) s->x[k] += s->v[k] * dt, w[k] = s->w[k] * dt, e[k] = z[k] - s->x[k];
    turn(w, s->R, s->R);
    between(p->R, s->R, e + 3);
    if (fabsf(e[0]) + fabsf(e[1]) > .5f || fabsf(e[2]) > .5f || fabsf(e[3]) + fabsf(e[4]) + fabsf(e[5]) > .8f) {   /* it has jumped: so do we */
        s->on = false;
        ar_steady_step(s, p, t_us, X);
        return;
    }
    memmove(&s->was[1], &s->was[0], 2 * sizeof s->was[0]);
    memcpy(s->was[0].R, p->R, sizeof p->R), memcpy(s->was[0].t, p->t, sizeof p->t), s->was[0].at = t_us, s->nw += s->nw < 3;
    float fix[3];
    for (int a = 0; a < 6; a++) {
        const float q = TUNE[WHICH[a]][0] * dt, r = TUNE[WHICH[a]][1];
        float *C = s->C[a];
        const float c0 = C[0] + 2 * dt * C[1] + dt * dt * C[2] + q * dt * dt / 3, c1 = C[1] + dt * C[2] + q * dt * .5f, c2 = C[2] + q, g0 = c0 / (c0 + r), g1 = c1 / (c0 + r);
        if (a < 3) s->x[a] += g0 * e[a], s->v[a] += g1 * e[a];
        else fix[a - 3] = g0 * e[a], s->w[a - 3] += g1 * e[a];
        C[0] = (1 - g0) * c0, C[1] = (1 - g0) * c1, C[2] = c2 - g1 * c1;
    }
    turn(fix, s->R, s->R);
    square_up(s->R);
    const float was[2] = {s->h[0][0], s->h[0][1]};
    if (gap > 4) s->nh = 0;
    for (int i = gap > 4 ? 1 : gap; i > 0; i--) {   /* a picture the tracker had no time for: halfway between its neighbours */
        memmove(s->h[1], s->h[0], sizeof s->h - sizeof s->h[0]);
        const float k = (float)(i - 1) / (float)gap;
        for (int a = 0; a < 2; a++) s->h[0][a] = z[a] + (was[a] - z[a]) * k;
        s->nh += s->nh < 8;
    }
}
bool ar_steady_at(const ar_steady *s, uint64_t t_us, ar_se3 *out) {
    if (!s->on) return false;
    const float dt = t_us > s->t ? (float)(t_us - s->t) / STEP_US : 0;
    float w[3], x[3];
    for (int k = 0; k < 3; k++) x[k] = s->x[k] + s->v[k] * dt, w[k] = s->w[k] * dt;
    turn(w, s->R, out->R);
    const float d = expf(x[2]), P[3] = {x[0] * d, x[1] * d, d};
    for (int i = 0; i < 3; i++) out->t[i] = P[i] - (out->R[3 * i] * s->X[0] + out->R[3 * i + 1] * s->X[1] + out->R[3 * i + 2] * s->X[2]);
    return true;
}
/* where the spot will be if the camera goes on turning and moving as it did over the last two pictures. Out at the side a turn moves things faster and faster across the picture: this knows */
static bool by_turning(const ar_steady *s, float ahead, float at[2]) {
    if (s->nw < 3 || s->was[0].at - s->was[2].at > 5 * (uint64_t)STEP_US || s->was[0].at <= s->was[2].at) return false;
    const float k = ahead * STEP_US / (float)(s->was[0].at - s->was[2].at);
    float w[3], R[9], e[2][3], P[3] = {0, 0, 0};
    between(s->was[0].R, s->was[2].R, w);
    for (int z = 0; z < 3; z++) w[z] *= k;
    turn(w, s->was[0].R, R);
    for (int q = 0; q < 2; q++) {
        const float *Q = s->was[2 * q].R, *t = s->was[2 * q].t;
        for (int z = 0; z < 3; z++) e[q][z] = -(Q[z] * t[0] + Q[3 + z] * t[1] + Q[6 + z] * t[2]);
    }
    for (int i = 0; i < 3; i++)
        for (int z = 0; z < 3; z++) P[i] += R[3 * i + z] * (s->X[z] - e[0][z] - k * (e[0][z] - e[1][z]));
    if (P[2] < .05f) return false;
    at[0] = P[0] / P[2], at[1] = P[1] / P[2];
    return true;
}
static float ramp(float x, float a, float b) { return fmaxf(0, fminf(1, (x - a) / (b - a))); }
bool ar_steady_next(const ar_steady *s, int ahead, ar_se3 *out) {
    if (!ar_steady_at(s, s->t + (uint64_t)((float)ahead * STEP_US), out)) return false;
    const int old = ahead < 2 ? 0 : ahead - 2;
    if (s->nh < 8 || old > 2) return true;   /* only just seen: by its speed */
    float X[3] = {0, 0, 0};
    for (int i = 0; i < 3; i++) X[i] = out->R[3 * i] * s->X[0] + out->R[3 * i + 1] * s->X[1] + out->R[3 * i + 2] * s->X[2];
    const float d = X[2] + out->t[2];
    float at[2] = {0, 0};
    const float px = hypotf(s->h[0][0] - s->h[3][0], s->h[0][1] - s->h[3][1]) / 3 / PX_, go = ramp(px, 1.5f, 5);   /* pixels a picture: hardly moving, the shaking counts; on the move, the lead does */
    for (int k = 0; k < 8; k++) {
        const float w = NEXT[old][k] + (SURE[old][k] - NEXT[old][k]) * go;
        at[0] += w * s->h[k][0], at[1] += w * s->h[k][1];
    }
    float by[2];
    if (px > 12 && by_turning(s, (float)ahead, by)) {
        const float b = .5f * ramp(px, 12, 20) + .5f * ramp(px, 32, 52);
        at[0] += (by[0] - at[0]) * b, at[1] += (by[1] - at[1]) * b;
    }
    /* At rest the turn predictor amplifies alternating subpixel errors.
     * Blend toward the recent centre only while both the short and longer
     * baselines are quiet. Keep the full prediction in a pan. */
    if (px < 1.5f) {
        const float motion = hypotf(s->h[0][0] - s->h[6][0], s->h[0][1] - s->h[6][1]) / (6 * PX_);
        const float move = hypotf(s->h[0][0] - s->h[1][0], s->h[0][1] - s->h[1][1]) / PX_;
        const float still = (1.f - ramp(fmaxf(px,motion),.12f,.55f)) * (1.f-ramp(move,1.25f,3.5f));
        for (int k=0;k<2;k++) {
            const float mean = (s->h[0][k]+s->h[1][k]+s->h[2][k]+s->h[3][k])*.25f;
            at[k] += .62f * still * (mean-at[k]);
        }
    }
    out->t[0] = at[0] * d - X[0], out->t[1] = at[1] * d - X[1];
    return true;
}
