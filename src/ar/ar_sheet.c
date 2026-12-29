#include "ar_sheet.h"

#include <math.h>
#include <string.h>

static float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void cross3(const float *a, const float *b, float *o) { o[0] = a[1] * b[2] - a[2] * b[1], o[1] = a[2] * b[0] - a[0] * b[2], o[2] = a[0] * b[1] - a[1] * b[0]; }
/* Brightness between the pixels, times 1024. x and y in 1/1024 of a pixel; the caller keeps it inside. Whole numbers: the A7 needs a third of the time it takes with floats */
static inline int look(const ar_img *im, int x, int y) {
    const int fx = x >> 5 & 31, fy = y >> 5 & 31;
    const uint8_t *p = im->px + (y >> 10) * im->stride + (x >> 10), *q = p + im->stride;
    const int a = (p[0] << 5) + (p[1] - p[0]) * fx, b = (q[0] << 5) + (q[1] - q[0]) * fx;
    return (a << 5) + (b - a) * fy;
}
static bool inside(const ar_img *im, float x, float y, float m) { return x >= m && y >= m && x < (float)im->w - 1 - m && y < (float)im->h - 1 - m; }
/* Where a point in front of the camera is seen, and how that moves when the point does (J: u by x y z, v by x y z).
 * u = cx + fx * x / z * F, with F = (angle on the glass) / tan(angle). F goes by sin^2 of the angle, which needs no arc tangent and no root: a table of it, made
 * once for every lens, is right to .01 px out to 75 degrees and .1 px at the very edge. One division for all of it */
enum { LN = 512 };
static const float *lens_table(const ar_lens *l) {
    static ar_lens have;   /* one caller, one thread */
    static float F[LN + 2];
    if (memcmp(&have, l, sizeof have)) {
        for (int i = 0; i < LN + 2; i++) {
            const float w = (float)(i < LN ? i : LN - 1) / LN, t = asinf(sqrtf(w)), t2 = t * t, *k = l->k;
            F[i] = i ? t * (1 + t2 * (k[0] + t2 * (k[1] + t2 * (k[2] + t2 * k[3])))) / tanf(t) : 1;
        }
        have = *l;
    }
    return F;
}
static inline bool seen_at(const ar_lens *l, const float *F, const float x[3], float *u, float *v, float *J) {
    const float r2 = x[0] * x[0] + x[1] * x[1], n = r2 + x[2] * x[2];
    if (x[2] <= 0 || n < 1e-8f || r2 > .9855f * n) return false;   /* behind, or past the edge of the glass */
    const float inv = 1 / (x[2] * n), iz = inv * n, in = inv * x[2], w = r2 * in, q = w * LN;
    const int i = (int)q;
    const float d = F[i + 1] - F[i], f = F[i] + (q - (float)i) * d, X = x[0] * iz, Y = x[1] * iz;
    *u = l->cx + l->fx * X * f, *v = l->cy + l->fy * Y * f;
    if (J) {
        const float s = 2 * LN * d * in, a = s * (1 - w), wx = a * x[0], wy = a * x[1], wz = -s * w * x[2], b = iz * f, fX = l->fx * X, fY = l->fy * Y;
        J[0] = l->fx * b + fX * wx, J[1] = fX * wy, J[2] = fX * (wz - b);
        J[3] = fY * wx, J[4] = l->fy * b + fY * wy, J[5] = fY * (wz - b);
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
    const float *F = lens_table(l);
    const board d = board_of(s, p);
    float U[N], V[N], c[4][2], u0 = 1e9f, u1 = -1e9f, v0 = 1e9f, v1 = -1e9f;
    int8_t w[N];
    int n = 0, ink = 0;
    s->like = -1, s->seen = s->du = s->dv = s->contrast = s->side = 0, s->hit = 0;
    if (!facing(&d)) return false;
    for (int y = -1; y < 9; y++) {
        const float t = y < 0 ? -.045f : y > 7 ? 1.045f : ((float)y + .5f) / 8, r[3] = {d.O[0] + d.b[0] * t, d.O[1] + d.b[1] * t, d.O[2] + d.b[2] * t};
        for (int x = -1; x < 9; x++) {
            float q[3], u, v;
            if ((x < 0 || x > 7) && (y < 0 || y > 7)) continue;
            const float e = x < 0 ? -.045f : x > 7 ? 1.045f : ((float)x + .5f) / 8;   /* the paper round the frame is narrow, tape and all: close to the frame */
            for (int i = 0; i < 3; i++) q[i] = r[i] + d.a[i] * e;
            if (!seen_at(l, F, q, &u, &v, NULL) || !inside(im, u, v, 1)) continue;
            u0 = u < u0 ? u : u0, u1 = u > u1 ? u : u1, v0 = v < v0 ? v : v0, v1 = v > v1 ? v : v1;
            U[n] = u, V[n] = v, w[n] = paper(code, x, y) ? 1 : -1, ink += w[n] < 0, n++;
        }
    }
    s->seen = (float)n / 96;
    if (n < 24 || ink < 8 || n - ink < 6) return false;
    float side = 0;
    int sides = 0;
    for (int k = 0; k < 4; k++) {
        float q[3];
        spot(&d, k == 1 || k == 2, k > 1, q);
        if (!seen_at(l, F, q, &c[k][0], &c[k][1], NULL)) c[k][0] = 1e9f;
    }
    for (int k = 0; k < 4; k++) {
        const float *a = c[k], *b = c[(k + 1) & 3];
        if (a[0] < 1e8f && b[0] < 1e8f) side += hypotf(a[0] - b[0], a[1] - b[1]), sides++;
    }
    if (!sides || (side /= (float)sides) < 12) return false;
    s->side = side;
    /* the pattern against the picture: how alike they are, whatever the light */
    const float cell = side / 8, step = fmaxf(1, cell * .45f), wide = (float)im->w - 1, high = (float)im->h - 1;
    const int R = slack <= 0 ? 0 : (int)fminf(9, ceilf(slack / step));
    float best = -1, bx = 0, by = 0, bd = 0;
    if (R > 1 && cell >= 3) {   /* Far off, perhaps: first with every other point, to the nearest pixel. That is a sixth of the work, and a cell is three pixels at least */
        int off[N], pn = 0;
        int8_t g[N];
        int sg = 0;
        for (int i = 0; i < n; i += 2) off[pn] = (int)(V[i] + .5f) * im->stride + (int)(U[i] + .5f), g[pn] = w[i], sg += w[i], pn++;
        const float mw = (float)sg / (float)pn, iww = 1 / ((float)pn * (1 - mw * mw)), pen = .036f / (float)(R * R + 1);
        for (int j = -R; j <= R; j++)
            for (int i = -R; i <= R; i++) {
                const int dx = (int)lrintf(step * (float)i), dy = (int)lrintf(step * (float)j);
                if (u0 + (float)dx < 0 || v0 + (float)dy < 0 || u1 + (float)dx >= wide - 1 || v1 + (float)dy >= high - 1) continue;
                const uint8_t *px = im->px + dy * im->stride + dx;
                int m = 0, mm = 0, wm = 0;
                for (int k = 0; k < pn; k++) { const int z = px[off[k]]; m += z, mm += z * z, wm += g[k] * z; }
                const float M = (float)m, var = (float)mm - M * M / (float)pn;
                if (var < 4 * (float)pn) continue;
                const float a = (float)wm - mw * M;
                if (a <= 0) continue;
                const float q = a * sqrtf(iww / var) - pen * (float)(i * i + j * j);
                if (q > best) best = q, bx = (float)dx, by = (float)dy;
            }
        if (best < .3f) { s->like = best; return false; }
    }
    int sg = 0;
    for (int i = 0; i < n; i++) sg += w[i];
    const float mw = (float)sg / (float)n, ww = (float)n * (1 - mw * mw);
    const int from = best > -1;   /* the rough look has been done */
    best = -1;
    for (int pass = from; pass < 2; pass++) {   /* round about, then finer round the best */
        const float g = pass ? step * .5f : step, ox = bx, oy = by;
        const int r = pass ? 1 : R;
        if (pass && !from && (R == 0 || best < .3f)) break;
        for (int j = -r; j <= r; j++)
            for (int i = -r; i <= r; i++) {
                const float dx = ox + g * (float)i, dy = oy + g * (float)j;
                if (u0 + dx < 0 || v0 + dy < 0 || u1 + dx >= wide || v1 + dy >= high) continue;
                const int X = (int)(dx * 1024), Y = (int)(dy * 1024);
                int m = 0, wm = 0;
                float mm = 0;
                for (int k = 0; k < n; k++) {
                    const int z = look(im, (int)(U[k] * 1024) + X, (int)(V[k] * 1024) + Y) >> 4;   /* 1/64 */
                    m += z, mm += (float)(z * z), wm += w[k] * z;
                }
                const float M = (float)m * (1 / 64.f), var = mm * (1 / 4096.f) - M * M / (float)n, wM = (float)wm * (1 / 64.f) - mw * M;
                if (var < 4 * (float)n) continue;   /* nothing there at all */
                const float q = wM / sqrtf(var * ww) - .004f * (float)(i * i + j * j) * (pass ? 0.f : 1.f) * (R ? 9.f / (float)(R * R + 1) : 0);   /* of two alike, the nearer one */
                if (q > best) best = q, bx = dx, by = dy, bd = wM / ww * 2;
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
    const float *F = lens_table(l);
    const bool many = n > 1;
    for (int it = 0; it < rounds; it++) {
        int m = 0;
        all = 0;
        for (int q = 0; q < n; q++) {
            const uint64_t code = ar_tag_code(s[q].id);
            const board d = board_of(&s[q], p);
            const float cell = s[q].side / 8;
            /* never as far as the next edge */
            const float reach = fmaxf(1.2f, fminf(it == 0 ? .62f * cell : it == 1 ? .45f * cell : .34f * cell, it == 0 ? 9.f : it == 1 ? 5.f : 3.f)), least = fmaxf(2.2f, s[q].contrast * .16f);
            const int k = (int)ceilf(reach) + 1, low = (int)(least * 1024);
            s[q].hit = 0;
            if (!facing(&d)) continue;
            for (int dir = 0; dir < 2; dir++) {
                const float *along = dir ? d.a : d.b, *over = dir ? d.b : d.a;   /* the way the edge runs, and across it */
                for (int i = 0; i < 9; i++)
                    for (int j = it < 2 && many ? (i + dir) & 1 : 0; j < 8; j += it < 2 && many ? 2 : 1) {   /* plenty of edges: every other one will do to come near */
                        const int one = dir ? paper(code, j, i - 1) : paper(code, i - 1, j), two = dir ? paper(code, j, i) : paper(code, i, j);
                        if (one == two || m >= MOST) continue;
                        const float a = (float)i * .125f, b = ((float)j + .5f) * .125f;
                        float x[3], J[6], u, v;
                        for (int z = 0; z < 3; z++) x[z] = d.O[z] + over[z] * a + along[z] * b;
                        if (!seen_at(l, F, x, &u, &v, J) || !inside(im, u, v, 2)) continue;
                        const float au = J[0] * along[0] + J[1] * along[1] + J[2] * along[2], av = J[3] * along[0] + J[4] * along[1] + J[5] * along[2];
                        const float len = au * au + av * av;
                        if (len < 1e-2f) continue;
                        const float il = 1 / sqrtf(len);
                        float nx = -av * il, ny = au * il;   /* across the edge as it is seen */
                        /* from ink to paper: which way is that on the screen? */
                        const float tu = J[0] * over[0] + J[1] * over[1] + J[2] * over[2], tv = J[3] * over[0] + J[4] * over[1] + J[5] * over[2];
                        if ((tu * nx + tv * ny > 0) != (two > one)) nx = -nx, ny = -ny;
                        all++;
                        const float far_ = (float)(k + 1), fu = u - nx * far_, fv = v - ny * far_;
                        if (!inside(im, fu, fv, 1) || !inside(im, u + nx * far_, v + ny * far_, 1)) continue;
                        const int DX = (int)(nx * 1024), DY = (int)(ny * 1024);
                        int X = (int)(fu * 1024) + 16, Y = (int)(fv * 1024) + 16, a0 = look(im, X, Y), a1 = look(im, X += DX, Y += DY), G[28], top = low, bi = -1;
                        for (int z = 0; z <= 2 * k; z++) {
                            const int c = look(im, X += DX, Y += DY);
                            G[z] = c - a0, a0 = a1, a1 = c;
                            if (G[z] > top) top = G[z], bi = z;
                        }
                        if (bi < 1 || bi > 2 * k - 1) continue;
                        const float lo = (float)G[bi - 1], hi = (float)G[bi + 1], bend = lo - 2 * (float)top + hi;
                        const float off = (float)(bi - k) + (bend < -1.f ? .5f * (lo - hi) / bend : 0);
                        if (fabsf(off) > reach) continue;
                        edge_t *e = &E[m++];
                        e->x[0] = x[0], e->x[1] = x[1], e->x[2] = x[2], e->off = off, e->who = q;
                        for (int z = 0; z < 3; z++) e->g[z] = nx * J[z] + ny * J[3 + z];
                        s[q].hit++;
                    }
            }
        }
        hit = m;
        if (m < 14) return false;
        const float c2 = it == 0 ? 6.f : it == 1 ? 1.5f : .5f;
        double g[6] = {0}, se = 0, sw = 0;
        memset(A, 0, sizeof A);
        for (int i = 0; i < m;) {   /* single numbers, 48 edges at a time, then into the double ones: a double multiply takes the A7 four times as long, and nothing is lost this way */
            float B[21] = {0}, h[6] = {0}, fe = 0, fw = 0;
            for (const int end = i + 48 < m ? i + 48 : m; i < end; i++) {
                const edge_t *e = &E[i];
                const float J[6] = {e->g[0], e->g[1], e->g[2], e->x[1] * e->g[2] - e->x[2] * e->g[1], e->x[2] * e->g[0] - e->x[0] * e->g[2], e->x[0] * e->g[1] - e->x[1] * e->g[0]};
                const float w = c2 / (c2 + e->off * e->off), W = w * w, wo = W * e->off;
                fe += wo * e->off, fw += W;
                for (int a = 0, z = 0; a < 6; a++) {
                    const float wj = W * J[a];
                    h[a] += J[a] * wo;
                    for (int b = 0; b <= a; b++, z++) B[z] += wj * J[b];
                }
            }
            for (int a = 0; a < 21; a++) A[a] += (double)B[a];
            for (int a = 0; a < 6; a++) g[a] += (double)h[a];
            se += (double)fe, sw += (double)fw;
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
