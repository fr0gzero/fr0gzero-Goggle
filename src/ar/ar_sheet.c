#include "ar_sheet.h"

#include <math.h>
#include <string.h>

static float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void cross3(const float *a, const float *b, float *o) { o[0] = a[1] * b[2] - a[2] * b[1], o[1] = a[2] * b[0] - a[0] * b[2], o[2] = a[0] * b[1] - a[1] * b[0]; }
static float look(const ar_img *im, float x, float y) {   /* bilinear; the caller keeps it inside */
    const int ix = (int)x, iy = (int)y, fx = (int)((x - (float)ix) * 32), fy = (int)((y - (float)iy) * 32);
    const uint8_t *p = im->px + iy * im->stride + ix, *q = p + im->stride;
    return (float)((p[0] * (32 - fx) + p[1] * fx) * (32 - fy) + (q[0] * (32 - fx) + q[1] * fx) * fy) * (1 / 1024.0f);
}
static bool inside(const ar_img *im, float x, float y, float m) { return x >= m && y >= m && x < (float)im->w - 1 - m && y < (float)im->h - 1 - m; }
/* where a point in front of the camera is seen, and how that moves when the point does (J: u by x y z, v by x y z) */
static bool seen_at(const ar_lens *l, const float x[3], float *u, float *v, float *J) {
    const float r = sqrtf(x[0] * x[0] + x[1] * x[1]), q = x[0] * x[0] + x[1] * x[1] + x[2] * x[2];
    if (q < 1e-8f || (x[2] <= 0 && r < 1e-6f)) return false;
    if (r < 1e-5f * x[2]) {
        const float z = 1 / x[2];
        *u = l->cx + l->fx * x[0] * z, *v = l->cy + l->fy * x[1] * z;
        if (J) J[0] = l->fx * z, J[1] = 0, J[2] = -l->fx * x[0] * z * z, J[3] = 0, J[4] = l->fy * z, J[5] = -l->fy * x[1] * z * z;
        return true;
    }
    const float t = atan2f(r, x[2]);
    if (t > 1.45f) return false;   /* past the edge of the glass */
    const float t2 = t * t, *k = l->k, c = x[0] / r, d = x[1] / r;
    const float s = t * (1 + t2 * (k[0] + t2 * (k[1] + t2 * (k[2] + t2 * k[3]))));
    *u = l->cx + l->fx * s * c, *v = l->cy + l->fy * s * d;
    if (J) {
        const float ds = 1 + t2 * (3 * k[0] + t2 * (5 * k[1] + t2 * (7 * k[2] + t2 * 9 * k[3])));
        const float tx = x[2] * c / q, ty = x[2] * d / q, tz = -r / q, m = s / r;
        J[0] = l->fx * (ds * tx * c + m * d * d), J[1] = l->fx * (ds * ty * c - m * c * d), J[2] = l->fx * ds * tz * c;
        J[3] = l->fy * (ds * tx * d - m * c * d), J[4] = l->fy * (ds * ty * d + m * c * c), J[5] = l->fy * ds * tz * d;
    }
    return true;
}
/* ink or paper? cells -1 to 8 each way: paper, the black frame, six of the code, the frame, paper */
static int paper(uint64_t code, int x, int y) {
    if (x < 0 || y < 0 || x > 7 || y > 7) return 1;
    if (x == 0 || y == 0 || x == 7 || y == 7) return 0;
    return (int)(code >> (35 - ((y - 1) * 6 + x - 1)) & 1);
}
typedef struct { float O[3], a[3], b[3]; } board;   /* the sheet as the camera sees it: its top left corner, along the top and down the side, all of it */
static board board_of(const ar_sheet *s, const ar_se3 *p) {
    board d;
    for (int i = 0; i < 3; i++) {
        const float *R = p->R + 3 * i;
        d.O[i] = dot3(R, s->X[0]) + p->t[i];
        d.a[i] = R[0] * (s->X[1][0] - s->X[0][0]) + R[1] * (s->X[1][1] - s->X[0][1]) + R[2] * (s->X[1][2] - s->X[0][2]);
        d.b[i] = R[0] * (s->X[3][0] - s->X[0][0]) + R[1] * (s->X[3][1] - s->X[0][1]) + R[2] * (s->X[3][2] - s->X[0][2]);
    }
    return d;
}
static bool facing(const board *d) {   /* its printed side */
    float n[3], m[3];
    cross3(d->a, d->b, n);
    for (int i = 0; i < 3; i++) m[i] = d->O[i] + .5f * (d->a[i] + d->b[i]);
    return dot3(n, m) > 0;
}
static void spot(const board *d, float s, float t, float x[3]) { for (int i = 0; i < 3; i++) x[i] = d->O[i] + d->a[i] * s + d->b[i] * t; }

bool ar_sheet_find(const ar_img *im, const ar_lens *l, const ar_se3 *p, ar_sheet *s, float slack) {
    enum { N = 100 };
    const uint64_t code = ar_tag_code(s->id);
    const board d = board_of(s, p);
    float U[N], V[N], w[N], c[4][2];
    int n = 0, ink = 0;
    s->like = -1, s->seen = s->du = s->dv = s->contrast = s->side = 0, s->hit = 0;
    if (!facing(&d)) return false;
    for (int y = -1; y < 9; y++)
        for (int x = -1; x < 9; x++) {
            float q[3], u, v;
            if ((x < 0 || x > 7) && (y < 0 || y > 7)) continue;
            spot(&d, x < 0 ? -.045f : x > 7 ? 1.045f : ((float)x + .5f) / 8, y < 0 ? -.045f : y > 7 ? 1.045f : ((float)y + .5f) / 8, q);   /* the paper round the frame is narrow, tape and all: close to the frame */
            if (!seen_at(l, q, &u, &v, NULL) || !inside(im, u, v, 1)) continue;
            U[n] = u, V[n] = v, w[n] = paper(code, x, y) ? 1.f : -1.f, ink += w[n] < 0, n++;
        }
    s->seen = (float)n / 96;
    if (n < 24 || ink < 8 || n - ink < 6) return false;
    float side = 0;
    int sides = 0;
    for (int k = 0; k < 4; k++) {
        float q[3];
        spot(&d, k == 1 || k == 2, k > 1, q);
        if (!seen_at(l, q, &c[k][0], &c[k][1], NULL)) c[k][0] = 1e9f;
    }
    for (int k = 0; k < 4; k++) {
        const float *a = c[k], *b = c[(k + 1) & 3];
        if (a[0] < 1e8f && b[0] < 1e8f) side += hypotf(a[0] - b[0], a[1] - b[1]), sides++;
    }
    if (!sides || (side /= (float)sides) < 12) return false;
    s->side = side;
    /* the pattern against the picture: how alike they are, whatever the light */
    float mw = 0, ww = 0;
    for (int i = 0; i < n; i++) mw += w[i];
    mw /= (float)n;
    for (int i = 0; i < n; i++) w[i] -= mw, ww += w[i] * w[i];
    const float cell = side / 8, step = fmaxf(1, cell * .45f);
    const int R = slack <= 0 ? 0 : (int)fminf(9, ceilf(slack / step));
    float best = -1, bx = 0, by = 0, bd = 0;
    for (int pass = 0; pass < 2; pass++) {   /* round about, then finer round the best */
        const float g = pass ? step * .5f : step, ox = bx, oy = by;
        const int r = pass ? 1 : R;
        if (pass && (R == 0 || best < .3f)) break;
        for (int j = -r; j <= r; j++)
            for (int i = -r; i <= r; i++) {
                const float dx = ox + g * (float)i, dy = oy + g * (float)j;
                float m = 0, mm = 0, wm = 0;
                int k = 0;
                for (; k < n; k++) {
                    const float x = U[k] + dx, y = V[k] + dy;
                    if (!inside(im, x, y, 0)) break;
                    const float z = look(im, x, y);
                    m += z, mm += z * z, wm += w[k] * z;
                }
                if (k < n) continue;
                const float var = mm - m * m / (float)n;
                if (var < 4 * (float)n) continue;   /* nothing there at all */
                const float q = wm / sqrtf(var * ww) - .004f * (float)(i * i + j * j) * (pass ? 0.f : 1.f) * (R ? 9.f / (float)(R * R + 1) : 0);   /* of two alike, the nearer one */
                if (q > best) best = q, bx = dx, by = dy, bd = wm / ww * 2;
            }
    }
    s->like = best, s->du = bx, s->dv = by, s->contrast = bd;
    return best > .55f && bd > 5;
}
/* one printed edge, a cell long, seen from here */
typedef struct { float x[3]; float g[3]; float off; int who; } edge_t;
bool ar_sheet_solve(const ar_img *im, const ar_lens *l, ar_sheet *s, int n, int rounds, ar_se3 *p, ar_sheet_fit *f) {
    enum { MOST = 128 * AR_SHEETS };
    static edge_t E[MOST];   /* one caller, one thread */
    float rms = 0;
    int all = 0, hit = 0;
    double A[21];
    for (int it = 0; it < rounds; it++) {
        int m = 0;
        all = 0;
        for (int q = 0; q < n; q++) {
            const uint64_t code = ar_tag_code(s[q].id);
            const board d = board_of(&s[q], p);
            const float cell = s[q].side / 8;
            /* never as far as the next edge */
            const float reach = fmaxf(1.2f, fminf(it == 0 ? .62f * cell : it == 1 ? .45f * cell : .34f * cell, it == 0 ? 9.f : it == 1 ? 5.f : 3.f)), least = fmaxf(2.2f, s[q].contrast * .16f);
            const int k = (int)ceilf(reach) + 1;
            s[q].hit = 0;
            if (!facing(&d)) continue;
            for (int dir = 0; dir < 2; dir++)
                for (int i = 0; i < 9; i++)
                    for (int j = 0; j < 8; j++) {
                        const int one = dir ? paper(code, j, i - 1) : paper(code, i - 1, j), two = dir ? paper(code, j, i) : paper(code, i, j);
                        if (one == two || m >= MOST) continue;
                        const float a = (float)i / 8, b = ((float)j + .5f) / 8;
                        float x[3], x2[3], J[6], u, v, u2, v2;
                        spot(&d, dir ? b : a, dir ? a : b, x);
                        for (int z = 0; z < 3; z++) x2[z] = x[z] + (dir ? d.a[z] : d.b[z]) * .04f;
                        if (!seen_at(l, x, &u, &v, J) || !inside(im, u, v, 2) || !seen_at(l, x2, &u2, &v2, NULL)) continue;
                        float nx = -(v2 - v), ny = u2 - u;   /* across the edge as it is seen */
                        const float len = sqrtf(nx * nx + ny * ny);
                        if (len < 1e-4f) continue;
                        nx /= len, ny /= len;
                        /* from ink to paper: which way is that on the screen? */
                        const float *t = dir ? d.b : d.a;
                        const float tu = J[0] * t[0] + J[1] * t[1] + J[2] * t[2], tv = J[3] * t[0] + J[4] * t[1] + J[5] * t[2];
                        if ((tu * nx + tv * ny > 0) != (two > one)) nx = -nx, ny = -ny;
                        all++;
                        if (!inside(im, u + nx * (float)(k + 1), v + ny * (float)(k + 1), 1) || !inside(im, u - nx * (float)(k + 1), v - ny * (float)(k + 1), 1)) continue;
                        float G[28], a0 = look(im, u - nx * (float)(k + 1), v - ny * (float)(k + 1)), a1 = look(im, u - nx * (float)k, v - ny * (float)k), top = least;
                        int bi = -1;
                        for (int z = 0; z <= 2 * k; z++) {
                            const float o = (float)(z - k + 1), c = look(im, u + nx * o, v + ny * o);
                            G[z] = c - a0, a0 = a1, a1 = c;
                            if (G[z] > top) top = G[z], bi = z;
                        }
                        if (bi < 1 || bi > 2 * k - 1) continue;
                        const float lo = G[bi - 1], hi = G[bi + 1], bend = lo - 2 * top + hi;
                        const float off = (float)(bi - k) + (bend < -1e-3f ? .5f * (lo - hi) / bend : 0);
                        if (fabsf(off) > reach) continue;
                        edge_t *e = &E[m++];
                        memcpy(e->x, x, 12), e->off = off, e->who = q;
                        for (int z = 0; z < 3; z++) e->g[z] = nx * J[z] + ny * J[3 + z];
                        s[q].hit++;
                    }
        }
        hit = m;
        if (m < 14) return false;
        const float c2 = it == 0 ? 6.f : it == 1 ? 1.5f : .5f;
        double g[6] = {0}, se = 0, sw = 0;
        memset(A, 0, sizeof A);
        for (int i = 0; i < m; i++) {
            const edge_t *e = &E[i];
            float J[6];
            memcpy(J, e->g, 12), cross3(e->x, e->g, J + 3);
            const float w = 1 / (1 + e->off * e->off / c2), W = w * w;
            se += W * e->off * e->off, sw += W;
            for (int a = 0, z = 0; a < 6; a++) {
                g[a] += W * J[a] * e->off;
                for (int b = 0; b <= a; b++, z++) A[z] += W * J[a] * J[b];
            }
        }
        rms = (float)sqrt(se / (sw + 1e-9));
        double L[6][6], y[6];
        for (int a = 0, z = 0; a < 6; a++)
            for (int b = 0; b <= a; b++, z++) {
                double q = A[z] + (a == b ? A[z] * 1e-5 + 1e-4 : 0);
                for (int k = 0; k < b; k++) q -= L[a][k] * L[b][k];
                if (a == b) {
                    if (q <= 1e-10) return false;
                    L[a][a] = sqrt(q);
                } else L[a][b] = q / L[b][b];
            }
        for (int a = 0; a < 6; a++) {
            y[a] = g[a];
            for (int k = 0; k < a; k++) y[a] -= L[a][k] * y[k];
            y[a] /= L[a][a];
        }
        for (int a = 5; a >= 0; a--) {
            for (int k = a + 1; k < 6; k++) y[a] -= L[k][a] * y[k];
            y[a] /= L[a][a];
        }
        /* move: x' = turn(w) x + t */
        const float w[3] = {(float)y[3], (float)y[4], (float)y[5]}, an = sqrtf(dot3(w, w)), sn = an > 1e-6f ? sinf(an) / an : 1, cs = an > 1e-6f ? (1 - cosf(an)) / (an * an) : .5f;
        if (!(an < .7f)) return false;
        const float M[9] = {1 - cs * (w[1] * w[1] + w[2] * w[2]), cs * w[0] * w[1] - sn * w[2], cs * w[0] * w[2] + sn * w[1],
                            cs * w[0] * w[1] + sn * w[2], 1 - cs * (w[0] * w[0] + w[2] * w[2]), cs * w[1] * w[2] - sn * w[0],
                            cs * w[0] * w[2] - sn * w[1], cs * w[1] * w[2] + sn * w[0], 1 - cs * (w[0] * w[0] + w[1] * w[1])};
        ar_se3 o;
        for (int r = 0; r < 3; r++) {
            for (int c = 0; c < 3; c++) o.R[3 * r + c] = M[3 * r] * p->R[c] + M[3 * r + 1] * p->R[3 + c] + M[3 * r + 2] * p->R[6 + c];
            o.t[r] = dot3(M + 3 * r, p->t) + (float)y[r];
        }
        float k = 1 / sqrtf(dot3(o.R, o.R));
        for (int i = 0; i < 3; i++) o.R[i] *= k;
        k = dot3(o.R, o.R + 3);
        for (int i = 0; i < 3; i++) o.R[3 + i] -= k * o.R[i];
        k = 1 / sqrtf(dot3(o.R + 3, o.R + 3));
        for (int i = 0; i < 3; i++) o.R[3 + i] *= k;
        cross3(o.R, o.R + 3, o.R + 6);
        *p = o;
        const float moved = fabsf((float)y[0]) + fabsf((float)y[1]) + fabsf((float)y[2]) + an;
        if (it >= 2 && moved < 2e-4f) break;
    }
    f->n = all, f->hit = hit, f->rms = rms;
    return hit >= 14 && hit * 10 >= all * 4;
}
bool ar_sheet_other(const ar_sheet *s, const ar_se3 *p, ar_se3 *o) {
    const board d = board_of(s, p);
    float n[3], x[3], g[3], ax[3];
    cross3(d.a, d.b, n);
    const float nl = 1 / sqrtf(dot3(n, n));
    for (int i = 0; i < 3; i++) n[i] *= nl, x[i] = d.O[i] + .5f * (d.a[i] + d.b[i]);
    const float vn = dot3(x, n) / dot3(x, x);
    for (int i = 0; i < 3; i++) g[i] = 2 * vn * x[i] - n[i];   /* turned over the line we look along */
    cross3(n, g, ax);
    const float sn = sqrtf(dot3(ax, ax)), cs = dot3(n, g);
    if (cs > .985f || sn < 1e-3f) return false;   /* square on: there is only one way */
    const float an = atan2f(sn, cs);
    for (int i = 0; i < 3; i++) ax[i] /= sn;
    const float c = cosf(an), z = sinf(an), k = 1 - c;
    const float M[9] = {c + k * ax[0] * ax[0], k * ax[0] * ax[1] - z * ax[2], k * ax[0] * ax[2] + z * ax[1],
                        k * ax[0] * ax[1] + z * ax[2], c + k * ax[1] * ax[1], k * ax[1] * ax[2] - z * ax[0],
                        k * ax[0] * ax[2] - z * ax[1], k * ax[1] * ax[2] + z * ax[0], c + k * ax[2] * ax[2]};
    for (int r = 0; r < 3; r++)
        for (int q = 0; q < 3; q++) o->R[3 * r + q] = M[3 * r] * p->R[q] + M[3 * r + 1] * p->R[3 + q] + M[3 * r + 2] * p->R[6 + q];
    for (int r = 0; r < 3; r++) {   /* its middle stays where it is */
        const float q[3] = {p->t[0] - x[0], p->t[1] - x[1], p->t[2] - x[2]};
        o->t[r] = dot3(M + 3 * r, q) + x[r];
    }
    return true;
}
