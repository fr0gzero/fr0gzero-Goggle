#include "ar_live.h"

#include <math.h>
#include <string.h>

#ifndef SUSPECT
#define SUSPECT 3                 /* frames in a row with most of the big markers unread before a full look */
#endif
#ifndef SUSPECT_EVERY
#define SUSPECT_EVERY 4
#endif
#ifndef BLIND_LOOK
#define BLIND_LOOK 100000         /* us without any marker before the slow search helps out now and then */
#endif

void ar_live_init(ar_live *a, const ar_lens *l, int n, const int *id, const float X[][4][3]) {
    memset(a, 0, sizeof *a);
    ar_pose_init(&a->pose, l);
    a->full = *l;
    a->full.fx *= 2, a->full.fy *= 2, a->full.cx = l->cx * 2 + .5f, a->full.cy = l->cy * 2 + .5f;
    a->n = n < AR_WALL ? n : AR_WALL, a->at = -1;
    memcpy(a->id, id, sizeof(int) * (size_t)a->n), memcpy(a->X, X, sizeof(float) * 12 * (size_t)a->n);
}
/* Walls: markers that are nowhere near each other, or never measured. Keep to the one we are at; go over to another when ours is out of
 * sight, or when the other is plainly the one being looked at. Everything known about the old wall is dropped: it means nothing here. */
static int choose_wall(ar_live *a, const ar_tag *t, int f) {
    int best = -1, ours = -1;
    float bd = 1e9f, od = 1e9f;
    for (int q = 0; q < f; q++)
        for (int i = 0; i < a->n; i++) {
            if (a->id[i] != t[q].id) continue;
            const float x = (t[q].u[0] + t[q].u[2]) * .5f - 480, y = (t[q].v[0] + t[q].v[2]) * .5f - 360;
            const float s = hypotf(t[q].u[2] - t[q].u[0], t[q].v[2] - t[q].v[0]), d = hypotf(x, y) - s;   /* near the middle, and big */
            if (i == a->at) ours = q, od = d;
            else if (d < bd) best = q, bd = d;
        }
    if (ours >= 0 && !(best >= 0 && bd + 130 < od)) return ours;
    if (best < 0) return -1;
    for (int i = 0; i < a->n; i++)
        if (a->id[i] == t[best].id) a->at = i;
    ar_pose_reset(&a->pose);
    for (int i = 0; i < AR_MAXP; i++) a->pose.pt[i].live = 0;
    a->pose.pend_n = 0, a->missed = 0, a->suspect = 0;
    return best;
}
static void shrink(const ar_img *p, uint8_t *restrict d) {
    for (int y = 0; y < AR_H; y++) {
        const uint8_t *restrict a = p->px + 2 * y * p->stride, *restrict b = a + p->stride;
        for (int x = 0; x < AR_W; x++) d[x] = (uint8_t)((a[2 * x] + a[2 * x + 1] + b[2 * x] + b[2 * x + 1] + 2) >> 2);
        d += AR_W;
    }
}
ar_state ar_live_frame(ar_live *a, const ar_img *pic, const uint8_t *half, uint64_t t_us) {
    ar_ref ref[32];
    int nr = 0, near_ = 0, nread = 0, have[32];
    ar_se3 g;
    if (!half) shrink(pic, a->half), half = a->half;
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
            bool ok = !a->walls || i == a->at;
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
        for (int q = 0; q < m && nr < 32; q++) {
            const int i = ord[q];
            float r;
            a->tried++;
            if (!ar_tag_guided(pic, a->id[i], U[i], V[i], slack < 14 ? slack : 14, &r)) continue;
            nread += sz[i] >= 26, have[a->last] = a->id[i];
            a->guided++, a->last++;
            for (int k = 0; k < 4; k++, nr++) ref[nr].u = (U[i][k] - .5f) * .5f, ref[nr].v = (V[i][k] - .5f) * .5f, memcpy(ref[nr].X, a->X[i][k], 12);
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
    const bool others = a->look >= 24;   /* two or three times a second: is another wall in front of us by now? */
    const bool check = others || (a->suspect >= SUSPECT && (a->suspect - SUSPECT) % SUSPECT_EVERY == 0);
    /* the slow path: lost, or markers should be here and none can be read (a knock, or something in the way) */
    /* or it has simply been too long: a position that has drifted far enough expects no markers at all, and would never look */
    const uint64_t blind = a->pose.state == AR_LOST || t_us < a->pose.tag_us ? 0 : t_us - a->pose.tag_us;
    if (check || (!nr && (a->pose.state == AR_LOST || a->missed >= 4 || blind > BLIND_LOOK) && --a->wait < 0)) {
        const ar_img h = {half, AR_W, AR_H, AR_W};
        ar_tag t[8];
        int f = ar_tags_search(&h, pic, a->id, a->n, t, 8);
        a->look = 0;
        if (a->walls && f) {
            const int was = a->at, q = choose_wall(a, t, f);
            if (a->at != was) nr = a->last = 0;
            if (q >= 0) t[0] = t[q];
            f = q >= 0;
        }
        /* never two frames running: a full look costs most of a frame on the goggles, and the picture and HUD need the time */
        a->searches++, a->wait = a->pose.state == AR_LOST || (a->missed >= 4 && a->missed < 24) ? 1 : blind > 500000 ? 3 : 7;
        const int had = a->last;
        for (int q = 0; q < f; q++) {
            bool dup = false;
            for (int i = 0; i < had; i++) dup |= have[i] == t[q].id;
            for (int i = 0; i < a->n && !dup; i++)
                if (a->id[i] == t[q].id && nr <= 28) {
                    a->last++;
                    for (int k = 0; k < 4; k++, nr++) ref[nr].u = (t[q].u[k] - .5f) * .5f, ref[nr].v = (t[q].v[k] - .5f) * .5f, memcpy(ref[nr].X, a->X[i][k], 12);
                }
        }
    }
    return ar_pose_step(&a->pose, half, AR_W, t_us, ref, nr);
}
/* markers that should be readable and aren't: blurred by moving, if plenty of corners still agree; a wrong pose, if few do */
static bool believable(const ar_live *a) { return a->missed < (a->pose.n3d >= 12 ? 40 : 6); }
bool ar_live_predict(const ar_live *a, uint64_t t_us, ar_se3 *out) {
    return believable(a) && ar_pose_predict(&a->pose, t_us, out);
}
bool ar_live_motion(const ar_live *a, ar_motion *m) { return believable(a) && ar_pose_motion(&a->pose, m); }
