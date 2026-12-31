#include "ar_live.h"
#include "ar_share.h"   /* AR_AIM_Y */
#include "ar_sheet.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif

void ar_green(uint8_t *y, uint8_t *y1, const uint8_t *c, int n, bool v_first) {
    enum { KV = 90, KU = 44 };   /* of 128 */
#ifdef __ARM_NEON
    const int8x8_t kv = vdup_n_s8(KV), ku = vdup_n_s8(KU);
    const int8x16_t none = vdupq_n_s8(0);
    const uint8x8_t mid = vdup_n_u8(128);
    for (int x = 0; x < n; x += 16, c += 16, y += 16, y1 += 16) {
        const uint8x8x2_t q = vld2_u8(c);
        const int8x8_t v = vreinterpret_s8_u8(veor_u8(q.val[!v_first], mid)), u = vreinterpret_s8_u8(veor_u8(q.val[v_first], mid));
        const int8x8_t s = vqshrn_n_s16(vmlal_s8(vmull_s8(v, kv), u, ku), 7);
        const int8x8x2_t two = vzip_s8(s, s);
        const int8x16_t w = vcombine_s8(two.val[0], two.val[1]);
        const uint8x16_t less = vreinterpretq_u8_s8(vmaxq_s8(w, none)), more = vreinterpretq_u8_s8(vqnegq_s8(vminq_s8(w, none)));   /* one of the two is always 0 */
        vst1q_u8(y, vqsubq_u8(vqaddq_u8(vld1q_u8(y), more), less));
        vst1q_u8(y1, vqsubq_u8(vqaddq_u8(vld1q_u8(y1), more), less));
    }
#else
    for (int x = 0; x < n; x++) {
        const int v = c[(x & ~1) + !v_first] - 128, u = c[(x & ~1) + v_first] - 128;
        int s = (KV * v + KU * u) >> 7;
        s = s > 127 ? 127 : s < -127 ? -127 : s;
        const int g = y[x] - s, h = y1[x] - s;
        y[x] = (uint8_t)(g < 0 ? 0 : g > 255 ? 255 : g), y1[x] = (uint8_t)(h < 0 ? 0 : h > 255 ? 255 : h);
    }
#endif
}

#ifndef GAP
#define GAP 12
#endif
#ifndef SUSPECT
#define SUSPECT 3                 /* frames in a row with most of the big markers unread before a full look */
#endif
#ifndef SUSPECT_EVERY
#define SUSPECT_EVERY 4
#endif
#ifndef LOSTWAIT
#define LOSTWAIT 1                /* pictures to skip between full looks while lost. 7.4: every second one. Half of a flight is spent between markers, and looking costs twice what following does */
#endif
#ifndef BLIND_LOOK
#define BLIND_LOOK 100000         /* us without any marker before the slow search helps out now and then */
#endif

#ifndef CLEARLY
#define CLEARLY 1.7f              /* so much worse has the other tilt of a sheet to fit before one picture is enough */
#endif

void ar_live_init(ar_live *a, const ar_lens *l, int n, const int *id, const float X[][4][3]) {
    memset(a, 0, sizeof *a);
    ar_pose_init(&a->pose, l);
    a->full = *l;
    a->full.fx *= 2, a->full.fy *= 2, a->full.cx = l->cx * 2 + .5f, a->full.cy = l->cy * 2 + .5f;
    a->n = n < AR_WALL ? n : AR_WALL, a->at = a->box = -1;
    memcpy(a->id, id, sizeof(int) * (size_t)a->n), memcpy(a->X, X, sizeof(float) * 12 * (size_t)a->n);
    for (int i = 0; i < AR_WALL; i++) a->group[i] = i;
}
/* how far who stands at this wall is from the crosshair, px of 960: 0 with the crosshair on him, and of two like that the nearer one counts. So the boss right in
 * front of you beats a box of shells on the wall behind him. Off the screen counts for a lot */
static float off_middle(const ar_live *a, int wall, const ar_se3 *p) {
    float u, v;
    const float *X = a->aim[wall], z = p->R[6] * X[0] + p->R[7] * X[1] + p->R[8] * X[2] + p->t[2];
    if (!ar_project(&a->full, p, X, &u, &v)) return 2000;
    const float x = u - 480, y = v - (float)AR_AIM_Y(720);
    return fmaxf(0, hypotf(x, .6f * y) - a->wide[wall] * a->full.fx / fmaxf(.3f, z)) + 25 * fminf(6, fmaxf(0, z)) + (fabsf(x) > 470 ? 300.f : 0);
}
/* the same for a sheet the search has just found: who hangs there may be nowhere near the sheet itself. The boss is a metre under his box, and any sheet on the wall
 * behind him is nearer the middle than the box is: it won every time, and he was gone. Of the two ways one sheet can be tilted, the better */
static float tag_off(const ar_live *a, const ar_tag *t, int i) {
    ar_ref r[4];
    ar_se3 c[2];
    float d = 1e9f;
    for (int k = 0; k < 4; k++) r[k].u = (t->u[k] - .5f) * .5f, r[k].v = (t->v[k] - .5f) * .5f, memcpy(r[k].X, a->X[i][k], 12);
    const int m = ar_marker_tilts(&a->pose.lens, r, c);
    for (int k = 0; k < m; k++) d = fminf(d, off_middle(a, a->group[i], &c[k]));
    return d;
}
/* Walls: places that are nowhere near each other, or never measured, with one or more markers each. Keep to the one we are at; go over to
 * another when ours is out of sight, or when the other is plainly the one being looked at. Everything known about the old wall is dropped: it
 * means nothing here. here: ours is in view, whether this search found it or not. Leaves only the markers of the chosen wall in t and says how many. */
static int choose_wall(ar_live *a, ar_tag *t, int f, bool here, bool held) {
    int best = -1, g[32];
    bool ours = false;
    float bd = 1e9f, od = 1e9f;
    for (int q = 0; q < f; q++) {
        g[q] = -1;
        for (int i = 0; i < a->n; i++) {
            if (a->id[i] != t[q].id) continue;
            const float s = hypotf(t[q].u[2] - t[q].u[0], t[q].v[2] - t[q].v[0]), d = tag_off(a, &t[q], i) - s;   /* whoever is there near the middle, and big */
            g[q] = a->group[i];
            if (g[q] == a->at) ours = true, od = d < od ? d : od;
            else if (d < bd) best = g[q], bd = d;
        }
    }
    (void)od;   /* which of two walls counts is settled by who is nearest the middle, once both are followed */
    if (!ours && !here) {
        if (best < 0 || held) return 0;   /* held: his sheets are out of the picture but the corners of the room still say where he is. The other wall is followed beside him, and the swap below decides */
        a->at = best;
        ar_pose_reset(&a->pose);
        for (int i = 0; i < AR_MAXP; i++) a->pose.pt[i].live = 0;
        a->pose.pend_n = 0, a->missed = 0, a->suspect = 0;
    }
    int n = 0;
    for (int q = 0; q < f; q++)
        if (g[q] == a->at) t[n++] = t[q];
    return n;
}
void ar_live_walls(ar_live *a, const int *group) {
    memset(a->wall, 0, sizeof a->wall), memset(a->crossed, 0, sizeof a->crossed), memset(a->cross, 0, sizeof a->cross);
    bool box[AR_WALL] = {0};
    a->walls = true, a->was_at = -1;
    memset(a->aim, 0, sizeof a->aim);
    int k_[AR_WALL] = {0};
    for (int i = 0; i < a->n; i++) {
        const int w = group[i];
        for (int z = 0; z < 3; z++) a->aim[w][z] = (a->aim[w][z] * (float)k_[w] + (a->X[i][0][z] + a->X[i][2][z]) * .5f) / (float)(k_[w] + 1);
        k_[w]++;
    }
    for (int i = 0; i < a->n; i++) {
        ar_wall *w = &a->wall[a->group[i] = group[i]];
        const float(*X)[3] = (const float(*)[3])a->X[i];
        a->slot[i] = w->m;
        if (w->m < AR_WM) {
            for (int k = 0; k < 4; k++) w->l[w->m][0] += X[k][0] * .25f, w->l[w->m][1] += X[k][1] * .25f;
            const float half = (X[1][0] - X[0][0]) * .5f;
            /* The wall learner assumes one common size. Use the fixed geometry
             * solver for mixed-size groups, just like a calibrated box. */
            if (w->m && fabsf(half-w->half) > .001f) box[a->group[i]]=true;
            w->half = half;
        }
        w->m++;
        for (int k = 1; k < 4; k++) box[a->group[i]] |= fabsf(X[k][2] - X[0][2]) > .01f;
    }
    for (int g = 0; g < AR_WALL; g++)   /* the sides of a box are where they were measured: nothing to work out */
        if (box[g]) {
            a->wall[g].m = AR_WM + 1;
            for (int i = 0; i < a->n && a->box < 0; i++)   /* five sides, or four, each looking another way: that is one; a wall with sheets of two sizes isn't */
                for (int k = 1; k < 4 && a->group[i] == g; k++) if (fabsf(a->X[i][k][2] - a->X[i][0][2]) > .05f) a->box = g;
        }
    for (int g = 0; g < AR_WALL; g++)
        if (a->wall[g].m > 1 && a->wall[g].m <= AR_WM) ar_wall_start(&a->wall[g]);
}
void ar_live_aim(ar_live *a, int wall, const float X[3], float wide) {
    if (wall >= 0 && wall < AR_WALL) memcpy(a->aim[wall], X, 12), a->wide[wall] = wide;
}
/* The two sheets of a doorway hung the other way round. By one of them alone he then stands a whole doorway too far to the side, next to the door */
static bool pair_of(const ar_live *a, int g, int *i, int *j) {
    *i = *j = -1;
    if (!a->walls || g < 0 || g >= AR_WALL || a->wall[g].m != 2) return false;
    for (int k = 0; k < a->n; k++)
        if (a->group[k] == g) *(*i < 0 ? i : j) = k;
    return *j >= 0;
}
static void cross_pair(ar_live *a, int g, int i, int j) {
    ar_wall *w = &a->wall[g];
    const int s = a->slot[i], t = a->slot[j];
    float l0[2][3], v[3];
    memcpy(l0[0], w->l0[t], 12), memcpy(l0[1], w->l0[s], 12);
    memcpy(v, w->l[s], 12), memcpy(w->l[s], w->l[t], 12), memcpy(w->l[t], v, 12);
    ar_wall_start(w);
    memcpy(w->l0[s], l0[0], 12), memcpy(w->l0[t], l0[1], 12);
    ar_wall_corners(w, s, a->X[i]), ar_wall_corners(w, t, a->X[j]);
    a->crossed[g] = !a->crossed[g], a->cross[g] = 0;
}
/* both sheets of a pair plain to see in one picture: which of them is on the left? */
static void look_crossed(ar_live *a, const ar_tag *t, int f) {
    for (int q = 0; q < f; q++)
        for (int e = q + 1; e < f; e++) {
            int i = -1, j = -1, g = -1;
            for (int k = 0; k < a->n; k++)
                if (a->id[k] == t[q].id) g = a->group[k];
            if (!pair_of(a, g, &i, &j)) continue;
            const ar_tag *A = &t[q], *B = &t[e];
            if (a->id[i] != A->id) A = &t[e], B = &t[q];
            if (a->id[i] != A->id || a->id[j] != B->id) continue;
            const float want = a->wall[g].l[a->slot[j]][0] - a->wall[g].l[a->slot[i]][0];
            float c[2] = {0}, x[2][2], along[2], over[2], len[2];
            for (int k = 0; k < 4; k++) c[0] += (B->u[k] - A->u[k]) * .25f, c[1] += (B->v[k] - A->v[k]) * .25f;
            for (int k = 0; k < 2; k++) {   /* by the right hand side of each sheet itself, so however the quad leans */
                const ar_tag *T = k ? B : A;
                x[k][0] = (T->u[1] + T->u[2] - T->u[0] - T->u[3]) * .5f, x[k][1] = (T->v[1] + T->v[2] - T->v[0] - T->v[3]) * .5f;
                len[k] = hypotf(x[k][0], x[k][1]);
                if (len[k] < 8) len[k] = 8;
                along[k] = (c[0] * x[k][0] + c[1] * x[k][1]) / len[k], over[k] = fabsf(c[0] * x[k][1] - c[1] * x[k][0]) / len[k];
            }
            const float lean = (x[0][0] * x[1][0] + x[0][1] * x[1][1]) / (len[0] * len[1]);
            if (fabsf(want) < .3f || lean < .6f || along[0] * along[1] <= 0 || fabsf(along[0]) < 1.5f * len[0] || fabsf(along[1]) < 1.5f * len[1] || over[0] > .8f * fabsf(along[0]) || over[1] > .8f * fabsf(along[1])) continue;   /* not plain enough */
            if (along[0] * want > 0) { a->cross[g] = 0; continue; }
            if (++a->cross[g] < 3) continue;
            cross_pair(a, g, i, j);
            if (a->side.wall == g) a->side.on = false;
            if (a->at == g) {   /* where the camera was thought to be was worked out from the wrong one */
                a->at = a->was_at = -1, a->missed = a->suspect = a->tilt_n = 0, a->pose.sure = false;
                ar_pose_reset(&a->pose);
                for (int k = 0; k < AR_MAXP; k++) a->pose.pt[k].live = 0;
                a->pose.pend_n = 0;
            }
        }
}
/* Where the sheets really hang, from one flight to the next: a pair is seldom exactly as far apart as the room file says, and with one of them in view the
 * monster is as far off its middle as that. Only what several pictures with both of them have shown is kept, and it still learns: this is where it starts */
void ar_live_hung(ar_live *a, const char *path, bool save) {
    char next[200];
    snprintf(next, sizeof next, "%s.new", path);
    FILE *f = fopen(save ? next : path, save ? "w" : "r");
    if (!f) return;
    if (save)
        for (int i = 0; i < a->n; i++) {
            const ar_wall *w = &a->wall[a->group[i]];
            const int s = a->slot[i];
            if (a->walls && w->m > 1 && w->m <= AR_WM && (w->seen >= 30 || a->known[a->group[i]] || a->crossed[a->group[i]])) fprintf(f, "%d %.3f %.3f %.4f  %.3f %.3f\n", a->id[i] + (a->crossed[a->group[i]] ? 1000 : 0), w->l[s][0], w->l[s][1], w->l[s][2], w->l0[s][0], w->l0[s][1]);
        }
    else {
        float l[AR_WALL][3];
        bool got[AR_WALL] = {0};
        int id;
        float v[5];
        while (fscanf(f, "%d %f %f %f %f %f", &id, v, v + 1, v + 2, v + 3, v + 4) == 6) {
            const bool over = id >= 1000;   /* the other way round than in the room file */
            if (over) id -= 1000;
            for (int k = 0, i, j; k < a->n && over; k++) {
                const int g = a->group[k];
                if (a->id[k] != id || !pair_of(a, g, &i, &j) || a->crossed[g]) continue;
                const float *o = a->wall[g].l0[a->slot[k == i ? j : i]];
                if (fabsf(v[3] - o[0]) < .002f && fabsf(v[4] - o[1]) < .002f) cross_pair(a, g, i, j);
            }
            for (int i = 0; i < a->n && i < AR_WALL; i++) {
                const ar_wall *w = &a->wall[a->group[i]];
                const int s = a->slot[i];
                if (a->id[i] != id || !a->walls || w->m < 2 || w->m > AR_WM) continue;
                if (fabsf(v[3] - w->l0[s][0]) > .002f || fabsf(v[4] - w->l0[s][1]) > .002f) continue;   /* the room file has changed since */
                if (fabsf(v[0] - v[3]) < .4f && fabsf(v[1] - v[4]) < .4f && fabsf(v[2]) < .4f) memcpy(l[i], v, 12), got[i] = true;
            }
        }
        for (int g = 0; g < AR_WALL; g++) {   /* all the sheets of a wall, or none */
            bool all = a->wall[g].m > 1 && a->wall[g].m <= AR_WM;
            for (int i = 0; i < a->n && i < AR_WALL; i++) all &= a->group[i] != g || got[i];
            a->known[g] = all;
            for (int i = 0; i < a->n && i < AR_WALL && all; i++)
                if (a->group[i] == g) memcpy(a->wall[g].l[a->slot[i]], l[i], 12), ar_wall_corners(&a->wall[g], a->slot[i], a->X[i]);
        }
    }
    if (!fclose(f) && save) rename(next, path);
}
/* ---- the sheets round the box ---- */
static bool near_solve(const ar_near *q, const float own[4][3], float X[4][3]) {
    float P[4][3];
    for (int k = 0; k < 4; k++) {   /* where all the lines of sight to this corner come closest */
        const double *A = q->A[k], *b = q->b[k];
        const double c0 = A[3] * A[5] - A[4] * A[4], c1 = A[2] * A[4] - A[1] * A[5], c2 = A[1] * A[4] - A[2] * A[3], det = A[0] * c0 + A[1] * c1 + A[2] * c2;
        const double d0 = A[0] * A[5] - A[2] * A[2], d1 = A[1] * A[2] - A[0] * A[4], e0 = A[0] * A[3] - A[1] * A[1];
        double m = 0;
        for (int z = 0; z < 4; z++) m += q->A[z][0] + q->A[z][3] + q->A[z][5];
        m /= 8;   /* pictures, old ones counting for less */
        if (!(det > 1e-9) || (c0 + d0 + e0) / det * m > 70) return false;   /* always seen from about the same place: how far away it is doesn't show */
        P[k][0] = (float)((c0 * b[0] + c1 * b[1] + c2 * b[2]) / det), P[k][1] = (float)((c1 * b[0] + d0 * b[1] + d1 * b[2]) / det), P[k][2] = (float)((c2 * b[0] + d1 * b[1] + e0 * b[2]) / det);
    }
    float side = 0, c[3] = {0}, x[3], y[3], l = 0, d = 0, m = 0;
    for (int z = 0; z < 3; z++) side += (own[1][z] - own[0][z]) * (own[1][z] - own[0][z]);
    side = sqrtf(side);
    for (int z = 0; z < 3; z++) c[z] = (P[0][z] + P[1][z] + P[2][z] + P[3][z]) * .25f, x[z] = P[1][z] + P[2][z] - P[0][z] - P[3][z], y[z] = P[0][z] + P[1][z] - P[2][z] - P[3][z];
    for (int z = 0; z < 3; z++) l += x[z] * x[z], m += y[z] * y[z], d += x[z] * y[z];
    l = sqrtf(l), m = sqrtf(m);
    if (fabsf(l * .5f / side - 1) > .12f || fabsf(m * .5f / side - 1) > .12f || fabsf(d) > .15f * l * m) return false;   /* not a square of that size: one of them was read wrong */
    float u[3], v[3], n = 0;
    for (int z = 0; z < 3; z++) u[z] = x[z] / l + y[z] / m, v[z] = x[z] / l - y[z] / m;   /* the two diagonals share out what is left of the angle */
    for (int z = 0; z < 3; z++) l = z ? l + u[z] * u[z] : u[z] * u[z], m = z ? m + v[z] * v[z] : v[z] * v[z];
    l = side * .70710678f / sqrtf(l), m = side * .70710678f / sqrtf(m);
    for (int z = 0; z < 3; z++) X[1][z] = c[z] + u[z] * l, X[3][z] = c[z] - u[z] * l, X[2][z] = c[z] + v[z] * m, X[0][z] = c[z] - v[z] * m;
    for (int k = 0; k < 4; k++) for (int z = 0; z < 3; z++) n += (X[k][z] - P[k][z]) * (X[k][z] - P[k][z]);
    return n < 4 * .035f * .035f;
}
static void near_drop(ar_live *a, int k) {
    const int src = a->near[k].src;
    memset(&a->near[k], 0, sizeof a->near[k]), a->near[k].src = src, a->group[a->n + k] = -1;
}
/* the box and another wall in one picture, both read just now */
static void near_learn(ar_live *a, const ar_se3 *box, const ar_se3 *p, int wall) {
    float eye[3];
    for (int z = 0; z < 3; z++) eye[z] = -(box->R[z] * box->t[0] + box->R[3 + z] * box->t[1] + box->R[6 + z] * box->t[2]);
    for (int i = 0; i < a->n; i++) {
        if (a->group[i] != wall) continue;
        float C[4][3], U[4], V[4];
        bool ok = true;
        for (int k = 0; k < 4 && ok; k++) {
            ok = ar_project(&a->full, p, a->X[i][k], &U[k], &V[k]) && U[k] > 4 && V[k] > 4 && U[k] < 955 && V[k] < (float)a->rows - 5;
            for (int z = 0; z < 3; z++) C[k][z] = p->R[3 * z] * a->X[i][k][0] + p->R[3 * z + 1] * a->X[i][k][1] + p->R[3 * z + 2] * a->X[i][k][2] + p->t[z];
        }
        if (!ok || hypotf(U[2] - U[0], V[2] - V[0]) < 30) continue;
        int k = 0;
        while (k < a->extra && a->near[k].src != i) k++;
        if (k == a->extra) {
            if (k >= AR_NEAR || a->n + k >= AR_WALL) continue;
            a->near[k].src = i, a->id[a->n + k] = a->id[i], a->group[a->n + k] = -1, a->extra++;
        }
        ar_near *q = &a->near[k];
        if (q->known) {   /* still where it was? The box may have been hung somewhere else */
            float e = 0, u, v;
            for (int c = 0; c < 4; c++) e += ar_project(&a->full, box, a->X[a->n + k][c], &u, &v) ? fminf(200, hypotf(u - U[c], v - V[c])) * .25f : 200 * .25f;
            q->off += (e - q->off) * .08f;
            if (q->off > 22) { near_drop(a, k), a->near_lost++; continue; }
        }
        const bool many = q->n >= 400;
        for (int c = 0; c < 4; c++) {
            const float l = 1 / sqrtf(C[c][0] * C[c][0] + C[c][1] * C[c][1] + C[c][2] * C[c][2]);
            double d[3], M[6];
            for (int z = 0; z < 3; z++) d[z] = (double)((box->R[z] * C[c][0] + box->R[3 + z] * C[c][1] + box->R[6 + z] * C[c][2]) * l);
            M[0] = 1 - d[0] * d[0], M[1] = -d[0] * d[1], M[2] = -d[0] * d[2], M[3] = 1 - d[1] * d[1], M[4] = -d[1] * d[2], M[5] = 1 - d[2] * d[2];
            if (many) { for (int z = 0; z < 6; z++) q->A[c][z] *= .998; for (int z = 0; z < 3; z++) q->b[c][z] *= .998; }
            for (int z = 0; z < 6; z++) q->A[c][z] += M[z];
            q->b[c][0] += M[0] * eye[0] + M[1] * eye[1] + M[2] * eye[2], q->b[c][1] += M[1] * eye[0] + M[3] * eye[1] + M[4] * eye[2], q->b[c][2] += M[2] * eye[0] + M[4] * eye[1] + M[5] * eye[2];
        }
        if (++q->n >= 40 && q->n % 20 == 0) {
            float X[4][3];
            if (near_solve(q, (const float (*)[3])a->X[i], X)) memcpy(a->X[a->n + k], X, sizeof X), q->known = true, q->off = 0, a->group[a->n + k] = a->box;
        }
    }
}
void ar_live_near(ar_live *a, const char *path, bool save) {
    char next[200];
    snprintf(next, sizeof next, "%s.new", path);
    if (!a->walls || a->box < 0) return;
    FILE *f = fopen(save ? next : path, save ? "w" : "r");
    if (!f) return;
    int box = -1, id;
    for (int i = 0; i < a->n && box < 0; i++) if (a->group[i] == a->box) box = a->id[i];
    if (save) {
        for (int k = 0; k < a->extra; k++)
            if (a->near[k].known) {
                fprintf(f, "%d %d", box, a->id[a->n + k]);
                for (int z = 0; z < 12; z++) fprintf(f, " %.4f", a->X[a->n + k][z / 3][z % 3]);
                fputc('\n', f);
            }
    } else {
        int b;
        float X[4][3];
        while (fscanf(f, "%d %d %f %f %f %f %f %f %f %f %f %f %f %f", &b, &id, X[0], X[0] + 1, X[0] + 2, X[1], X[1] + 1, X[1] + 2, X[2], X[2] + 1, X[2] + 2, X[3], X[3] + 1, X[3] + 2) == 14)
            for (int i = 0; i < a->n && b == box && a->extra < AR_NEAR && a->n + a->extra < AR_WALL; i++) {
                bool fine = a->id[i] == id && a->group[i] != a->box;
                for (int z = 0; z < 12; z++) fine &= fabsf(X[z / 3][z % 3]) < 12;
                if (!fine) continue;
                const int k = a->extra++;
                a->near[k].src = i, a->near[k].known = true, a->id[a->n + k] = id, a->group[a->n + k] = a->box, memcpy(a->X[a->n + k], X, sizeof X);
                break;
            }
    }
    if (!fclose(f) && save) rename(next, path);
}
/* Lost, and only one sheet of this wall could be read: from where it is, the others must be in one of two places. Look right there: a reader that
 * knows where to look manages with smaller and fainter markers than the search, and two sheets settle everything in one picture. */
static int partners(ar_live *a, const ar_img *pic, int *idx, ar_ref *ref, int nr) {
    ar_se3 g[2];
    const int k = ar_marker_tilts(&a->pose.lens, ref, g), first = idx[0];
    for (int c = 0; c < k; c++)
        for (int i = 0; i < a->n && nr <= 28; i++) {
            float U[4], V[4], area = 0, s = 1e9f, q;
            bool ok = i != first && a->group[i] == a->at;
            for (int z = 4; z < nr && ok; z += 4) ok = idx[z / 4] != i;
            for (int z = 0; z < 4 && ok; z++) ok = ar_project(&a->full, &g[c], a->X[i][z], &U[z], &V[z]) && U[z] > 6 && V[z] > 6 && U[z] < (float)pic->w - 7 && V[z] < (float)pic->h - 7;
            if (!ok) continue;
            for (int z = 0; z < 4; z++) {
                const int e = (z + 1) & 3;
                const float l = hypotf(U[e] - U[z], V[e] - V[z]);
                s = l < s ? l : s, area += U[z] * V[e] - U[e] * V[z];
            }
            if (area <= 0 || s < 13) continue;
            const float step = s * .34f;   /* the tilt of one small sheet is only roughly known: try round about */
            static const int8_t AT[13][2] = {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {2, 0}, {-2, 0}, {1, 1}, {-1, 1}, {1, -1}, {-1, -1}, {3, 0}, {-3, 0}};
            for (int z = 0; z < 13; z++) {
                float u[4], v[4];
                for (int e = 0; e < 4; e++) u[e] = U[e] + step * AT[z][0], v[e] = V[e] + step * AT[z][1];
                if (!ar_tag_guided(pic, a->id[i], u, v, 8, &q)) continue;
                idx[nr / 4] = i, a->last++, a->pairs++;
                for (int e = 0; e < 4; e++, nr++) ref[nr].u = (u[e] - .5f) * .5f, ref[nr].v = (v[e] - .5f) * .5f, memcpy(ref[nr].X, a->X[i][e], 12);
                break;
            }
        }
    return nr;
}
/* Two or more sides of a box in this picture. Where they sit on it is known to the millimetre, so together they leave one place only: be there at once */
static bool box_together(ar_live *a, const ar_ref *ref, int nr, uint64_t t_us) {
    ar_se3 g, c[2], best = {{0}, {0}};
    float off = 0, least = 1e9f;
    if (ar_pose_guess(&a->pose, t_us, &g)) {
        for (int i = 0; i < nr; i++) {
            float u, v;
            off += ar_project(&a->pose.lens, &g, ref[i].X, &u, &v) ? fminf(40, hypotf(u - ref[i].u, v - ref[i].v)) : 40;
        }
        if (off / (float)nr <= 4) return false;   /* it knows already */
    }
    for (int q = 0; q + 4 <= nr; q += 4) {
        const int k = ar_marker_tilts(&a->pose.lens, ref + q, c);
        for (int i = 0; i < k; i++) {
            const float r = ar_refs_fit(&a->pose.lens, ref, nr, &c[i]);
            if (r >= 0 && r < least) least = r, best = c[i];
        }
    }
    if (least > 2) return false;
    ar_pose_set(&a->pose, &best, t_us, least), a->jumps++, a->missed = a->suspect = 0;
    return true;
}
/* Two or more markers of a wall in this picture: solve them together. Learns where the sheets hang, and if the tracker is lost or somewhere
 * else, puts it right at once instead of waiting for it to notice. */
static bool together(ar_live *a, const int *idx, ar_ref *ref, int nr, uint64_t t_us) {
    ar_wall *w = &a->wall[a->at < 0 ? 0 : a->at];
    int who[AR_WALL], n = nr / 4;
    float off = 0;
    ar_se3 g, p;
    if (a->walls && a->at >= 0 && w->m > AR_WM && n >= 2) return box_together(a, ref, nr, t_us);
    if (!a->walls || a->at < 0 || w->m < 2 || w->m > AR_WM || n < 2) return false;
    if (n > w->m) n = w->m;
    for (int q = 0; q < n; q++) who[q] = a->slot[idx[q]];
    const bool know = ar_pose_guess(&a->pose, t_us, &g);
    if (know)
        for (int i = 0; i < 4 * n; i++) {
            float u, v;
            off += ar_project(&a->pose.lens, &g, ref[i].X, &u, &v) ? fminf(40, hypotf(u - ref[i].u, v - ref[i].v)) : 40;
        }
    off /= (float)(4 * n);
    const bool lost = !know || off > 4;
    if (!lost && w->seen > 60 && a->fits++ % 4) return false;   /* all well and the sheets are known: now and then is enough */
    const float r = ar_wall_fit(&a->pose.lens, w, who, ref, n, know ? &g : NULL, true, &p);
    if (r < 0) return false;
    for (int i = 0; i < a->n; i++)
        if (a->group[i] == a->at) ar_wall_corners(w, a->slot[i], a->X[i]);
    for (int q = 0; q < n; q++)
        for (int k = 0; k < 4; k++) memcpy(ref[4 * q + k].X, a->X[idx[q]][k], 12);
    if (!lost) return false;
    ar_pose_set(&a->pose, &p, t_us, r), a->jumps++, a->missed = a->suspect = 0;
    return true;
}
/* The sheets of a wall by their whole pattern (ar_sheet.c), from about where p says. p is made exact. Fills in ref and idx as the reader does: the four corners of
 * each sheet as they must be from there, in the picture or not. Returns how many sheets */
static int by_pattern(ar_live *a, const ar_img *pic, int wall, float slack, int rounds, ar_se3 *p, int *idx, ar_ref *ref, float *err, bool *sure) {
    ar_sheet s[AR_SHEETS], t;
    int who[AR_SHEETS], n = 0;
    const bool box = wall == a->box && wall >= 0;
    for (int i = 0; i < a->n + (box ? a->extra : 0) && n < AR_SHEETS; i++) {
        if (a->group[i] != wall) continue;
        t = (ar_sheet){.id = a->id[i], .X = (const float (*)[3])a->X[i]};
        bool ok = ar_sheet_find(pic, &a->full, p, &t, 0);
        if ((!ok || t.like < .8f) && t.seen > .3f && slack > 0) ok = ar_sheet_find(pic, &a->full, p, &t, slack);
        if (!ok || t.like < .62f || t.seen < .3f) continue;
        int j = n++;
        for (; j && s[j - 1].side * s[j - 1].seen < t.side * t.seen && (i < a->n || who[j - 1] >= a->n); j--) s[j] = s[j - 1], who[j] = who[j - 1];   /* the one that says the most first */
        s[j] = t, who[j] = i;
    }
    if (!n) return 0;
    if (who[0] >= a->n && n < 2 && s[0].side * s[0].seen < 70) {   /* one small sheet across the room says too little about somebody over here. Only this: if it is where it should be, so is he */
        if (hypotf(s[0].du, s[0].dv) < 9) a->vouch = a->frame;
        return 0;
    }
    for (int i = 1; i < n; i++)   /* not where the biggest one says it should be: it hangs somewhere else than we think, or it isn't one at all */
        if (hypotf(s[i].du - s[0].du, s[i].dv - s[0].dv) > fmaxf(4, s[0].side * .12f)) { s[i] = s[n - 1], who[i] = who[n - 1], n--, i--; }
    if (fabsf(s[0].du) + fabsf(s[0].dv) > .7f) {   /* the whole picture has shifted: a small turn of the camera, mostly */
        float c[3] = {0, 0, 0}, u, v, r0[3], r1[3], w[3];
        for (int k = 0; k < 4; k++) for (int z = 0; z < 3; z++) c[z] += s[0].X[k][z] * .25f;
        if (!ar_project(&a->full, p, c, &u, &v)) return 0;
        ar_ray(&a->full, u, v, r0), ar_ray(&a->full, u + s[0].du, v + s[0].dv, r1);
        w[0] = r0[1] * r1[2] - r0[2] * r1[1], w[1] = r0[2] * r1[0] - r0[0] * r1[2], w[2] = r0[0] * r1[1] - r0[1] * r1[0];
        for (int k = 0; k < 4; k++) {   /* solve() squares it up again */
            float *x = k < 3 ? p->R + k : p->t;
            const int q = k < 3 ? 3 : 1;
            const float X[3] = {x[0], x[q], x[2 * q]};
            x[0] += w[1] * X[2] - w[2] * X[1], x[q] += w[2] * X[0] - w[0] * X[2], x[2 * q] += w[0] * X[1] - w[1] * X[0];
        }
    }
    ar_sheet_fit f;
    if (!ar_sheet_solve(pic, &a->full, s, n, rounds, p, &f) || f.rms > 1.3f) return 0;
    *err = f.rms * f.rms + .3f * (1 - (float)f.hit / (float)(f.n > 0 ? f.n : 1));
    if (sure) *sure = f.hit >= 26 && f.hit * 10 >= f.n * 6;
    int got = 0;
    if (box) a->real = 0;
    for (int i = 0; i < n; i++) {
        t = s[i];
        if (!ar_sheet_find(pic, &a->full, p, &t, 0) || t.like < .7f) continue;   /* and is it really there? */
        if (box && who[i] < a->n) a->real += t.side * t.seen;
        float u[4], v[4];
        bool ok = true;
        for (int k = 0; k < 4 && ok; k++) ok = ar_project(&a->pose.lens, p, a->X[who[i]][k], &u[k], &v[k]);
        if (!ok) continue;
        idx[got] = who[i];
        for (int k = 0; k < 4; k++) ref[4 * got + k].u = u[k], ref[4 * got + k].v = v[k], memcpy(ref[4 * got + k].X, a->X[who[i]][k], 12);
        if (t.seen < .97f) a->halves++;
        got++;
    }
    return got;
}
/* Found by the search: which place does that mean? Its four corners say so only roughly, and for one small sheet there are two answers. So try both against every
 * edge printed on it, and on the others of its wall. Returns how many sheets agree, 0 = it isn't there at all; clear: only one of the two answers will do */
static int make_out(ar_live *a, const ar_img *pic, const ar_tag *t, int who, ar_se3 *p, int *idx, ar_ref *ref, bool *clear) {
    ar_ref r[4];
    ar_se3 c[2];
    float least = 1e9f, next = 1e9f;
    int got = 0;
    for (int k = 0; k < 4; k++) r[k].u = (t->u[k] - .5f) * .5f, r[k].v = (t->v[k] - .5f) * .5f, memcpy(r[k].X, a->X[who][k], 12);
    const int m = ar_marker_tilts(&a->pose.lens, r, c);
    for (int k = 0; k < m; k++) {
        int id[AR_SHEETS];
        ar_ref q[4 * AR_SHEETS];
        ar_se3 g = c[k];
        float err = 1;
        bool sure = false, own = false;
        const int n = by_pattern(a, pic, a->group[who], 4, 5, &g, id, q, &err, &sure);
        for (int i = 0; i < n; i++) own |= id[i] == who;
        if (!own) continue;
        err += .06f * g.R[7] * g.R[7];
        float same = 0;
        for (int z = 0; z < 9 && got; z++) same += g.R[z] * p->R[z];
        const bool twin = got && same > 2.97f;   /* both slid to the same place */
        if (err < least) {
            if (!twin) next = least;
            least = err, *p = g, got = n, *clear = sure;
            memcpy(idx, id, sizeof(int) * (size_t)n), memcpy(ref, q, sizeof(ar_ref) * 4 * (size_t)n);
        } else if (!twin && err < next) next = err;
    }
    *clear = got && *clear && next > least * CLEARLY + .03f;
    return got;
}
/* One sheet by itself can be read as tilted two ways. Try the other one now and then: over several pictures its edges tell which fits. True: p was the wrong one and is put right */
static bool other_tilt(ar_live *a, const ar_img *pic, int i, ar_se3 *p, float err, float cost[2], int *cn) {
    ar_sheet s = {.id = a->id[i], .X = (const float (*)[3])a->X[i]};
    ar_se3 o, best;
    float z[2];
    if (!ar_sheet_other(&s, p, &o)) return false;
    ar_sheet_fit f;
    if (!ar_sheet_find(pic, &a->full, &o, &s, 0)) return false;
    best = o;
    if (!ar_sheet_solve(pic, &a->full, &s, 1, 4, &best, &f)) return false;
    const float e = f.rms * f.rms + .3f * (1 - (float)f.hit / (float)(f.n > 0 ? f.n : 1));
    float same = 0;
    for (int k = 0; k < 9; k++) same += best.R[k] * p->R[k];
    if (same > 2.985f) return false;   /* it slid back: there is only one way after all */
    z[0] = err + .10f * p->R[7] * p->R[7], z[1] = e + .10f * best.R[7] * best.R[7];   /* and he is more likely to be about level than on his side */
    const float w = *cn < 6 ? 1 / (float)(*cn + 1) : .16f;
    for (int k = 0; k < 2; k++) cost[k] = *cn ? cost[k] + w * (z[k] - cost[k]) : z[k];
    ++*cn;
    if (*cn < 4 || cost[0] < cost[1] * 1.25f + .012f) return false;
    const float c = cost[0];
    cost[0] = cost[1], cost[1] = c, *p = best, a->tilts++;
    return true;
}
/* two pictures ago, one picture ago: and now, if it goes on like that? */
static void onward(const ar_se3 *o, const ar_se3 *p, ar_se3 *n) {
    float D[9], d[3];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) D[3 * i + j] = p->R[3 * i] * o->R[3 * j] + p->R[3 * i + 1] * o->R[3 * j + 1] + p->R[3 * i + 2] * o->R[3 * j + 2];
    for (int i = 0; i < 3; i++) d[i] = p->t[i] - (D[3 * i] * o->t[0] + D[3 * i + 1] * o->t[1] + D[3 * i + 2] * o->t[2]);
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) n->R[3 * i + j] = D[3 * i] * p->R[j] + D[3 * i + 1] * p->R[3 + j] + D[3 * i + 2] * p->R[6 + j];
        n->t[i] = D[3 * i] * p->t[0] + D[3 * i + 1] * p->t[1] + D[3 * i + 2] * p->t[2] + d[i];
    }
}
static void step_side(ar_live *a, const ar_img *pic, uint64_t t_us) {
    if (a->side.on && a->side.wall == a->at) a->side.on = false;
    if (!a->side.on) return;
    ar_se3 p = a->side.p;
    if (a->pose.state == AR_TRACKING && a->was_at == a->at) {   /* the camera has moved the same for every wall */
        const float *Rn = a->pose.pose.R, *Ro = a->was.R;
        float D[9], d[3];
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 3; j++) D[3 * i + j] = Rn[3 * i] * Ro[3 * j] + Rn[3 * i + 1] * Ro[3 * j + 1] + Rn[3 * i + 2] * Ro[3 * j + 2];
        for (int i = 0; i < 3; i++) d[i] = a->pose.pose.t[i] - (D[3 * i] * a->was.t[0] + D[3 * i + 1] * a->was.t[1] + D[3 * i + 2] * a->was.t[2]);
        ar_se3 q;
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 3; j++) q.R[3 * i + j] = D[3 * i] * p.R[j] + D[3 * i + 1] * p.R[3 + j] + D[3 * i + 2] * p.R[6 + j];
            q.t[i] = D[3 * i] * p.t[0] + D[3 * i + 1] * p.t[1] + D[3 * i + 2] * p.t[2] + d[i];
        }
        p = q;
    }
    /* How the camera moved, going by the wall we are at, is only as good as one small sheet across the room can tell: that can be off by centimetres from one picture to the
     * next, and then he is looked for in the wrong place. So by his own movement too, and right where he was */
    int idx[AR_SHEETS], n = 0;
    ar_ref ref[4 * AR_SHEETS];
    ar_se3 g = p, to[3];
    float err = 0;
    int m = 0;
    to[m++] = p;
    if (a->side.pace && !a->side.miss) onward(&a->side.last, &a->side.p, &to[m++]);
    to[m++] = a->side.p;
    const int first = a->side.own < m ? a->side.own : 0;   /* whichever was right the last time goes first */
    for (int k = 0; k < m && !n; k++) {
        const int c = k == 0 ? first : k <= first ? k - 1 : k;
        g = to[c], n = by_pattern(a, pic, a->side.wall, 10, 4, &g, idx, ref, &err, NULL);
        if (n) a->side.own = c;
    }
    if (n) a->side.pace = a->side.miss == 0 && a->side.seen > 0, a->side.last = a->side.p, a->side.p = g, a->side.miss = 0, a->side.seen++, a->side.err = err;
    else a->side.p = p, a->side.miss++, a->side.pace = false;
    a->side.t = t_us;
    if (a->side.miss > 10) a->side.on = false;
}
/* the tags of a search that belong to another wall: the one nearest the middle is worth following too */
static void find_side(ar_live *a, const ar_img *pic, const ar_tag *t, int f, uint64_t t_us) {
    int best = -1, who = -1;
    float bd = 1e9f;
    for (int q = 0; q < f; q++)
        for (int i = 0; i < a->n; i++) {
            if (a->id[i] != t[q].id || a->group[i] == a->at) continue;
            const float d = tag_off(a, &t[q], i);
            if (d < bd) bd = d, best = q, who = i;
        }
    if (best < 0 || (a->side.on && a->side.miss < 4 && (a->group[who] == a->side.wall || bd > off_middle(a, a->side.wall, &a->side.p) - 80))) return;
    ar_ref r[4 * AR_SHEETS];
    ar_se3 c[2], p = {{0}, {0}};
    for (int k = 0; k < 4; k++) r[k].u = (t[best].u[k] - .5f) * .5f, r[k].v = (t[best].v[k] - .5f) * .5f, memcpy(r[k].X, a->X[who][k], 12);
    const int m = ar_marker_tilts(&a->pose.lens, r, c);
    float least = 1e9f;
    for (int k = 0; k < m; k++) {   /* down is down at both walls */
        int idx[AR_SHEETS];
        float err = 1, s = 0;
        ar_se3 g = c[k];
        if (!by_pattern(a, pic, a->group[who], 4, 4, &g, idx, r, &err, NULL)) continue;
        if (a->pose.state == AR_TRACKING) for (int z = 0; z < 3; z++) s += (g.R[3 * z + 1] - a->pose.pose.R[3 * z + 1]) * (g.R[3 * z + 1] - a->pose.pose.R[3 * z + 1]);
        else s = g.R[7] * g.R[7];
        s += 1.5f * err;
        if (s < least) least = s, p = g;
    }
    if (least > 1e8f) return;
    a->side.on = true, a->side.wall = a->group[who], a->side.p = p, a->side.t = t_us, a->side.miss = a->side.seen = a->side.own = 0, a->side.pace = false;
}
/* the other wall is the one now: what was followed goes along, so nothing starts again */
static void swap_walls(ar_live *a, uint64_t t_us) {
    const ar_se3 p = a->side.p, q = a->pose.pose;
    const int w = a->side.wall, o = a->at;
    const bool had = a->pose.state == AR_TRACKING;
    if (had) ar_pose_move(&a->pose, &p);
    else ar_pose_set(&a->pose, &p, t_us, .3f);
    a->pose.proven = 5, a->pose.tag_us = t_us, a->pose.tag_err = .3f, a->pose.pend_n = 0;
    a->at = w, a->missed = a->suspect = 0, a->tilt_n = 0, a->nearer = 0, a->swaps++;
    a->side.on = had && o >= 0, a->side.wall = o, a->side.p = q, a->side.miss = 0, a->side.seen = 9, a->side.t = t_us, a->side.pace = false, a->side.own = 0;
}
ar_state ar_live_frame(ar_live *a, const ar_img *pic, const uint8_t *half, uint64_t t_us) {
    ar_ref ref[32];
    int nr = 0, near_ = 0, nread = 0, expect = 0, have[32], idx[32];
    ar_se3 g;
    ar_tag all[12];
    int nall = 0;
    bool pattern = false;
    int by = 0;   /* sheets read that way */
    a->frame++, a->pose.sure = false, a->real = 0, a->rows = pic->h;
    uint8_t *own = ar_pose_next(&a->pose);   /* straight to where the corners are followed */
    if (!half) ar_half(pic->px, pic->stride, AR_W * 2, pic->h < AR_VH * 2 ? AR_H * 2 : AR_VH * 2, own);
    else memcpy(own, half, AR_W * AR_VH);
    half = own;
    a->last = 0;
    bool know = ar_pose_guess(&a->pose, t_us, &g);
    /* not sure of the place yet, but there is a candidate from a moment ago: look just there, so every picture gets a vote instead of every other */
    if (!know && a->pose.pend_n > 0 && t_us > a->pose.pend_us && t_us - a->pose.pend_us < 60000) g = a->pose.pend, know = true;
    if (know) {   /* the quick path: we know where they should be */
        const float slack = 3 + 3.0f * (a->pose.tag_err > 2 ? 2 : 1) + (float)(t_us - a->pose.tag_us) * 1e-6f * 12;
        /* biggest first: near markers say the most */
        int ord[AR_WALL], m = 0;
        float sz[AR_WALL], U[AR_WALL][4], V[AR_WALL][4];
        for (int i = 0; i < a->n; i++) {
            bool ok = !a->walls || a->group[i] == a->at;
            float area = 0, s = 1e9f;
            for (int k = 0; k < 4 && ok; k++) ok = ar_project(&a->full, &g, a->X[i][k], &U[i][k], &V[i][k]) && U[i][k] > 6 && V[i][k] > 6 && U[i][k] < (float)pic->w - 7 && V[i][k] < (float)pic->h - 7;
            if (!ok) continue;
            for (int k = 0; k < 4; k++) {
                const int e = (k + 1) & 3;
                const float l = hypotf(U[i][e] - U[i][k], V[i][e] - V[i][k]);
                s = l < s ? l : s, area += U[i][k] * V[i][e] - U[i][e] * V[i][k];
            }
            if (area <= 0 || s < 16) continue;
            int j = m++;
            for (; j && sz[ord[j - 1]] < s; j--) ord[j] = ord[j - 1];
            ord[j] = i, sz[i] = s;
        }
        for (int q = 0; q < m; q++) near_ += sz[ord[q]] >= 26;
        expect = m;
        const ar_wall *many = a->walls && a->at >= 0 && a->wall[a->at].m > 1 && a->wall[a->at].m <= AR_WM ? &a->wall[a->at] : NULL;
        const bool learn = many && m > 1 && a->frame % (many->seen < 150 ? 3 : 16) == 0;   /* where the sheets really hang only shows when each is read by itself */
        for (int pass = learn; pass < 2 + learn && !nr; pass++) {
            if (pass % 2 == 0 && a->walls && a->at >= 0) {   /* every edge printed on them */
                ar_se3 p = g;
                float err = 0;
                int k = by_pattern(a, pic, a->at, slack < 7 ? 14 : 20, 5, &p, idx, ref, &err, &a->pose.sure);
                if (!k && a->was_at == a->at && !a->missed) p = a->was, k = by_pattern(a, pic, a->at, 14, 5, &p, idx, ref, &err, &a->pose.sure), a->stood += k > 0;   /* or it stopped going the way it went: where it was a picture ago */
                if (!k) { a->pose.sure = false; continue; }
                pattern = true, by = k, nr = 4 * k, a->last = k, a->guided += k, a->tried += k;
                for (int q = 0; q < k; q++) have[q] = a->id[idx[q]];
                for (int q = 0; q < m; q++)
                    for (int j = 0; j < k; j++) nread += idx[j] == ord[q] && sz[ord[q]] >= 26;
                if (k > 1) a->tilt_n = 0;
                else if (a->pose.state == AR_TRACKING && (a->frame & 1) && other_tilt(a, pic, idx[0], &p, err, a->tilt, &a->tilt_n)) {
                    if (a->pose.was_sure) ar_pose_move(&a->pose, &p);
                    for (int z = 0; z < 4; z++) ar_project(&a->pose.lens, &p, ref[z].X, &ref[z].u, &ref[z].v);
                }
                a->pose.given = p;
                continue;
            }
        for (int q = 0; q < m && nr < 32; q++) {
            const int i = ord[q];
            float r;
            a->tried++;
            if (!ar_tag_guided(pic, a->id[i], U[i], V[i], slack < 14 ? slack : 14, &r)) continue;
            nread += sz[i] >= 26, have[a->last] = a->id[i], idx[nr / 4] = i;
            a->guided++, a->last++;
            for (int k = 0; k < 4; k++, nr++) ref[nr].u = (U[i][k] - .5f) * .5f, ref[nr].v = (V[i][k] - .5f) * .5f, memcpy(ref[nr].X, a->X[i][k], 12);
        }
        }
    }
    if (nr) a->missed = 0;
    else if (near_ >= 2 || (near_ == 1 && a->missed)) a->missed += near_ >= 2 ? 2 : 1;
    else if (near_ == 1) a->missed = 1;
    /* One marker fits but others that should be plain to see can't be read: either a wall is in the way, or we are in the
     * wrong place and that one marker fits by luck (a small flat square looks nearly the same from two sides). A full
     * look now and then settles it. */
    a->suspect = nr && nread * 2 <= near_ && near_ - nread >= 1 && near_ >= 2 ? a->suspect + 1 : 0;
    a->look = a->walls && nr ? a->look + 1 : 0;
/* A wall with several sheets, and fewer read than should be in view: they may be right there, only not quite where they are expected. Once it
     * is well known where they hang, something is in the way instead: look less often. */
    const ar_wall *wl = a->walls && a->at >= 0 && a->wall[a->at].m > 1 && a->wall[a->at].m <= AR_WM ? &a->wall[a->at] : NULL;
    /* with plenty of the box in view and him under the crosshair nobody else is wanted yet; else a slice costs little, so look more often than when it cost all of a picture */
    const bool busy = a->box >= 0 && a->at == a->box && a->real >= 45 && nr;
    const int gap = busy ? 24 : !wl || nr == 0 ? GAP : nr == 4 ? 6 : nr / 4 < expect ? (wl->seen < 150 ? 5 : 16) : 24;
    const bool others = a->look >= gap;
    const bool check = others || (a->suspect >= SUSPECT && (a->suspect - SUSPECT) % SUSPECT_EVERY == 0);
    /* the slow path: lost, or markers should be here and none can be read (a knock, or something in the way) */
    /* or it has simply been too long: a position that has drifted far enough expects no markers at all, and would never look */
    const uint64_t blind = a->pose.state == AR_LOST || t_us < a->pose.tag_us ? 0 : t_us - a->pose.tag_us;
    const bool need = !nr && (a->pose.state == AR_LOST || a->missed >= 4 || blind > BLIND_LOOK) && a->todo <= 0 && --a->wait < 0;
    if ((check || need) && a->todo <= 0) {   /* that is all of it once, and three of the sharp ones; the near ones first */
        a->todo = a->pose.state == AR_LOST ? 1 : 8;
        if (a->todo > 1) a->part = (a->part + 3) / 4 * 4 % 48;
    }
    if (a->todo > 0) {
        ar_tag t[12];
        /* A slice of the picture at a time, so that no picture has to pay for all of it (that was 14 ms, 22 in a full room):
         *   0      all of it at a quarter of its size: the near ones, from 64 pixels a side
         *   1 - 4  at half its size, 132 rows with 40 to 52 of them shared with the next: down to 32 pixels a side
         *   5 - 16 as sharp as it is, 480 x 110 round about the middle: the far ones. Nobody sees them looking at the floor
         * While something is known about the place: one slice a picture. Just lost: following corners costs nothing then, so two */
        static const uint8_t TURN[24] = {0, 2, 3, 5, 0, 1, 4, 6, 0, 2, 3, 7, 0, 1, 4, 8, 0, 2, 3, 9, 0, 1, 4, 10}, TOP[4] = {0, 80, 160, 228};
        int f = 0;
        for (int more = a->pose.state == AR_LOST && t_us - a->held_us < 1500000 ? 2 : 1; more > 0 && f < 9; more--) {
            int part = TURN[a->part % 24];
            if (part >= 5) part += a->part / 24 % 2 * 6;
            a->part = (a->part + 1) % 48;
            const int had = f;
            if (pic->w < 960 || pic->h < 600 || part == 0) {
                const ar_img q = {ar_pose_quarter(&a->pose), 240, pic->h < AR_VH * 2 ? 150 : 180, 240};
                f += ar_tags_search(&q, pic, a->id, a->n, t, 12);
            } else if (part < 5) {
                const int y = TOP[part - 1], h_ = pic->h / 2 - y < 132 ? pic->h / 2 - y : 132;
                const ar_img h = {half + y * AR_W, AR_W, h_, AR_W}, big = {pic->px + 2 * y * pic->stride, pic->w, pic->h - 2 * y, pic->stride};
                f += ar_tags_search(&h, &big, a->id, a->n, t + f, 12 - f);
                for (int q = had; q < f; q++) for (int k = 0; k < 4; k++) t[q].v[k] += (float)(2 * y);
            } else {
                const int x = 240 * ((part - 5) % 3), y = 140 + 64 * ((part - 5) / 3);
                const ar_img some = {pic->px + y * pic->stride + x, 480, 110, pic->stride};
                f += ar_tags_search(&some, NULL, a->id, a->n, t + f, 12 - f);
                for (int q = had; q < f; q++) for (int k = 0; k < 4; k++) t[q].u[k] += (float)x, t[q].v[k] += (float)y;
            }
            for (int q = had; q < f; q++) for (int i = 0; i < had; i++) if (q < f && t[i].id == t[q].id) t[q--] = t[--f], i = had;   /* one that both slices have */
        }
        if (a->todo > 0) a->todo--;
        a->look = 0;
        if (a->walls && f) {
            const int was = a->at;
            look_crossed(a, t, f);
            if (a->at != was) know = false, nr = a->last = 0, pattern = false, by = 0;
            memcpy(all, t, sizeof all), nall = f;
            f = choose_wall(a, t, f, nr > 0, a->at >= 0 && a->pose.state == AR_TRACKING && a->pose.n3d >= 12 && a->missed < 7 && blind < 4000000);
            if (a->at != was) nr = a->last = 0, a->tilt_n = 0, a->was_at = -1, a->pose.sure = false;
        }
        /* lost: a rest in between only once it has been so for long */
        a->searches++, a->wait = a->pose.state == AR_LOST ? (a->pose.pend_n > 0 && t_us - a->pose.pend_us < 200000 ? 0 : t_us - a->held_us > 60000000 ? LOSTWAIT + 5 : t_us - a->held_us > 20000000 ? LOSTWAIT + 1 : 0) : a->missed >= 4 && a->missed < 24 ? 1 : blind > 500000 ? 3 : 7;
        if (a->walls && !nr && f) {   /* lost: with luck this one picture settles it */
            int best = 0, who = 0;
            for (int q = 1; q < f; q++) if (hypotf(t[q].u[2] - t[q].u[0], t[q].v[2] - t[q].v[0]) > hypotf(t[best].u[2] - t[best].u[0], t[best].v[2] - t[best].v[0])) best = q;
            while (who < a->n && a->id[who] != t[best].id) who++;
            ar_se3 p = {{0}, {0}};
            bool clear = false;
            const int k = who < a->n ? make_out(a, pic, &t[best], who, &p, idx, ref, &clear) : 0;
            if (k) {
                nr = 4 * k, a->last = by = k, f = 0;
                if (clear) pattern = a->pose.sure = true, a->pose.given = p, a->tilt_n = 0, a->at_once++;
            }
        }
        const int had = a->last;
        for (int q = 0; q < f; q++) {
            bool dup = false;
            for (int i = 0; i < had; i++) dup |= have[i] == t[q].id;
            for (int i = 0; i < a->n && !dup; i++)
                if (a->id[i] == t[q].id && nr <= 28) {
                    a->last++, idx[nr / 4] = i;
                    for (int k = 0; k < 4; k++, nr++) ref[nr].u = (t[q].u[k] - .5f) * .5f, ref[nr].v = (t[q].v[k] - .5f) * .5f, memcpy(ref[nr].X, a->X[i][k], 12);
                }
        }
    }
    if (nr == 4 && a->walls && a->at >= 0 && a->wall[a->at].m > 1 && (a->pose.state == AR_LOST || a->pose.proven < 5 || a->missed)) nr = partners(a, pic, idx, ref, nr);
    const bool put = (!pattern || nr > 4 * by) && together(a, idx, ref, nr, t_us);
    if (put) a->pose.sure = false;
    a->pose.tilt_known = pattern;
    if (a->pose.state != AR_LOST || !a->held_us) a->held_us = t_us;
    ar_pose_step(&a->pose, half, AR_W, t_us, ref, nr);
    if (put) a->pose.nhist = a->pose.nhist > 1 ? 1 : a->pose.nhist;   /* the same moment twice: no speed can come from that */
    if (a->walls) {   /* and who else is there? */
        step_side(a, pic, t_us);
        if (a->box >= 0 && a->at >= 0 && nr && pattern && a->pose.state == AR_TRACKING && a->side.on && !a->side.miss && a->side.seen > 2) {
            if (a->at == a->box && !a->real) a->by_near++;
            if (a->real >= 45 && a->at == a->box) near_learn(a, &a->pose.given, &a->side.p, a->side.wall);
            else if (a->real >= 45 && a->side.wall == a->box) near_learn(a, &a->side.p, &a->pose.given, a->at);
        } else if (a->at == a->box && a->box >= 0 && nr && by && !a->real) a->by_near++;
        if (nall) find_side(a, pic, all, nall, t_us);
        if (a->side.on && a->side.miss < 3 && a->side.seen >= 2) {
            const bool lost = a->pose.state != AR_TRACKING || a->at < 0;
            /* his sheets are out of the picture: with plenty of corners held in the room he still stands where he stood, for a while. A second wall that can be read is no
             * reason to drop him: right in front of the boss that is what always happened */
            const float gone = t_us > a->pose.tag_us ? (float)(t_us - a->pose.tag_us) * 1e-6f : 0, unread = a->vouch == a->frame ? 0 : a->missed > 6 || (gone > .25f && a->pose.n3d < 12) ? 250 : gone > .25f ? fminf(250, 45 * gone) : 0;
            const float s = off_middle(a, a->side.wall, &a->side.p), o = lost ? 5000 : off_middle(a, a->at, &a->pose.pose) + unread;
            a->nearer = s + 45 < o ? a->nearer + 1 : 0;
            if (a->nearer >= (lost ? 1 : 4)) swap_walls(a, t_us);
        } else a->nearer = 0;
        a->was = a->pose.pose, a->was_at = a->pose.state == AR_TRACKING ? a->at : -1;
    }
    return a->pose.state;
}
/* markers that should be readable and aren't: blurred by moving, if plenty of corners still agree; a wrong pose, if few do */
static bool believable(const ar_live *a) { return a->missed < (a->pose.n3d >= 12 ? 40 : 6); }
bool ar_live_predict(const ar_live *a, uint64_t t_us, ar_se3 *out) {
    return believable(a) && ar_pose_predict(&a->pose, t_us, out);
}
bool ar_live_motion(const ar_live *a, ar_motion *m) { return believable(a) && ar_pose_motion(&a->pose, m); }
bool ar_live_side(const ar_live *a, ar_motion *m, int *wall) {
    if (!a->walls || !a->side.on || a->side.miss > 5 || a->side.seen < 2) return false;
    memset(m, 0, sizeof *m);
    m->p = a->side.p, m->t = a->side.t, *wall = a->side.wall;
    for (int k = 0; k < 3; k++) m->c[k] = -(m->p.R[k] * m->p.t[0] + m->p.R[3 + k] * m->p.t[1] + m->p.R[6 + k] * m->p.t[2]);
    return true;
}
