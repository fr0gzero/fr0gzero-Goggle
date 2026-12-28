#include "ar_live.h"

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

void ar_live_init(ar_live *a, const ar_lens *l, int n, const int *id, const float X[][4][3]) {
    memset(a, 0, sizeof *a);
    ar_pose_init(&a->pose, l);
    a->full = *l;
    a->full.fx *= 2, a->full.fy *= 2, a->full.cx = l->cx * 2 + .5f, a->full.cy = l->cy * 2 + .5f;
    a->n = n < AR_WALL ? n : AR_WALL, a->at = -1;
    memcpy(a->id, id, sizeof(int) * (size_t)a->n), memcpy(a->X, X, sizeof(float) * 12 * (size_t)a->n);
    for (int i = 0; i < AR_WALL; i++) a->group[i] = i;
}
/* Walls: places that are nowhere near each other, or never measured, with one or more markers each. Keep to the one we are at; go over to
 * another when ours is out of sight, or when the other is plainly the one being looked at. Everything known about the old wall is dropped: it
 * means nothing here. Leaves only the markers of the chosen wall in t and says how many. */
static int choose_wall(ar_live *a, ar_tag *t, int f) {
    int best = -1, g[32];
    bool ours = false;
    float bd = 1e9f, od = 1e9f;
    for (int q = 0; q < f; q++) {
        g[q] = -1;
        for (int i = 0; i < a->n; i++) {
            if (a->id[i] != t[q].id) continue;
            const float x = (t[q].u[0] + t[q].u[2]) * .5f - 480, y = (t[q].v[0] + t[q].v[2]) * .5f - 360;
            const float s = hypotf(t[q].u[2] - t[q].u[0], t[q].v[2] - t[q].v[0]), d = hypotf(x, y) - s;   /* near the middle, and big */
            g[q] = a->group[i];
            if (g[q] == a->at) ours = true, od = d < od ? d : od;
            else if (d < bd) best = g[q], bd = d;
        }
    }
    if (!(ours && !(best >= 0 && bd + 130 < od))) {
        if (best < 0) return 0;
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
    memset(a->wall, 0, sizeof a->wall);
    bool box[AR_WALL] = {0};
    a->walls = true;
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
        if (box[g]) a->wall[g].m = AR_WM + 1;
    for (int g = 0; g < AR_WALL; g++)
        if (a->wall[g].m > 1 && a->wall[g].m <= AR_WM) ar_wall_start(&a->wall[g]);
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
            if (a->walls && w->m > 1 && w->m <= AR_WM && (w->seen >= 30 || a->known[a->group[i]])) fprintf(f, "%d %.3f %.3f %.4f  %.3f %.3f\n", a->id[i], w->l[s][0], w->l[s][1], w->l[s][2], w->l0[s][0], w->l0[s][1]);
        }
    else {
        float l[AR_WALL][3];
        bool got[AR_WALL] = {0};
        int id;
        float v[5];
        while (fscanf(f, "%d %f %f %f %f %f", &id, v, v + 1, v + 2, v + 3, v + 4) == 6)
            for (int i = 0; i < a->n && i < AR_WALL; i++) {
                const ar_wall *w = &a->wall[a->group[i]];
                const int s = a->slot[i];
                if (a->id[i] != id || !a->walls || w->m < 2 || w->m > AR_WM) continue;
                if (fabsf(v[3] - w->l0[s][0]) > .002f || fabsf(v[4] - w->l0[s][1]) > .002f) continue;   /* the room file has changed since */
                if (fabsf(v[0] - v[3]) < .4f && fabsf(v[1] - v[4]) < .4f && fabsf(v[2]) < .4f) memcpy(l[i], v, 12), got[i] = true;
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
ar_state ar_live_frame(ar_live *a, const ar_img *pic, const uint8_t *half, uint64_t t_us) {
    ar_ref ref[32];
    int nr = 0, near_ = 0, nread = 0, expect = 0, have[32], idx[32];
    ar_se3 g;
    if (!half) ar_half(pic->px, pic->stride, AR_W * 2, AR_H * 2, a->half), half = a->half;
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
    const int gap = !wl || nr == 0 ? 24 : nr == 4 ? 6 : nr / 4 < expect ? (wl->seen < 150 ? 5 : 16) : 24;
    const bool others = a->look >= gap;
    const bool check = others || (a->suspect >= SUSPECT && (a->suspect - SUSPECT) % SUSPECT_EVERY == 0);
    /* the slow path: lost, or markers should be here and none can be read (a knock, or something in the way) */
    /* or it has simply been too long: a position that has drifted far enough expects no markers at all, and would never look */
    const uint64_t blind = a->pose.state == AR_LOST || t_us < a->pose.tag_us ? 0 : t_us - a->pose.tag_us;
    if (check || (!nr && (a->pose.state == AR_LOST || a->missed >= 4 || blind > BLIND_LOOK) && --a->wait < 0)) {
        const ar_img h = {half, AR_W, AR_H, AR_W};
        ar_tag t[12];
        int f = ar_tags_search(&h, pic, a->id, a->n, t, 12);
        a->look = 0;
        if (a->walls && f) {
            const int was = a->at;
            f = choose_wall(a, t, f);
            if (a->at != was) nr = a->last = 0;
        }
        /* never two frames running: a full look costs most of a frame on the goggles, and the picture and HUD need the time */
        a->searches++, a->wait = a->pose.state == AR_LOST ? (a->pose.pend_n > 0 && t_us - a->pose.pend_us < 200000 ? 0 : t_us - a->held_us > 8000000 ? LOSTWAIT + 2 : t_us - a->held_us > 2000000 ? LOSTWAIT + 1 : LOSTWAIT) : a->missed >= 4 && a->missed < 24 ? 1 : blind > 500000 ? 3 : 7;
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
    const bool put = together(a, idx, ref, nr, t_us);
    if (a->pose.state != AR_LOST) a->held_us = t_us;
    const ar_state st = ar_pose_step(&a->pose, half, AR_W, t_us, ref, nr);
    if (put) a->pose.nhist = a->pose.nhist > 1 ? 1 : a->pose.nhist;   /* the same moment twice: no speed can come from that */
    return st;
}
/* markers that should be readable and aren't: blurred by moving, if plenty of corners still agree; a wrong pose, if few do */
static bool believable(const ar_live *a) { return a->missed < (a->pose.n3d >= 12 ? 40 : 6); }
bool ar_live_predict(const ar_live *a, uint64_t t_us, ar_se3 *out) {
    return believable(a) && ar_pose_predict(&a->pose, t_us, out);
}
bool ar_live_motion(const ar_live *a, ar_motion *m) { return believable(a) && ar_pose_motion(&a->pose, m); }
