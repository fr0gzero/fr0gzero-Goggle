#include "ar_race.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
enum { LOOKS = RC_LOOKS };
#define US 1000000.0
static void tell(rc_race *r, rc_what w, uint64_t t) {
    const uint32_t s = r->ev.seq + 1;
    memset(&r->ev, 0, sizeof r->ev);
    r->ev.seq = s, r->ev.what = w, r->ev.at = (uint32_t)(t / 1000);
}
void rc_reset(rc_race *r) {
    r->state = RC_IDLE, r->next = r->lap = 0, r->last_id = -1, r->near_at = 0, r->last_t = 0, r->last_lap = 0, r->was.t = 0;
    memset(r->t, 0, sizeof r->t);
    for (int i = 0; i < 4; i++) r->t[i].id = -1;
    r->learning = !r->c.end;
}
void rc_forget(rc_race *r) { memset(&r->c, 0, sizeof r->c), r->dirty = true, rc_reset(r); }
uint32_t rc_lap_ms(const rc_race *r, uint64_t now) { return r->state == RC_RUN && now > r->lap_at ? (uint32_t)((now - r->lap_at) / 1000) : r->last_lap; }
static uint32_t ms_(uint64_t a, uint64_t b) { return a > b ? (uint32_t)((a - b + 500) / 1000) : 0; }
static void lap_done(rc_race *r, uint64_t t) {
    rc_course *c = &r->c;
    const uint32_t ms = ms_(t, r->lap_at), part = ms_(t, r->part_at);
    const int n = c->n;
    if (r->learning) r->learning = false, r->dirty = true;
    r->split[n] = ms, r->last_lap = ms, r->lap++;
    const uint32_t old = c->top[0].ms, sec = c->best_sector[n];
    int place = 0;
    if (r->fair) {
        for (int i = 0; i < RC_TOP && !place; i++)
            if (!c->top[i].ms || ms < c->top[i].ms) place = i + 1;
        if (place) {
            for (int i = RC_TOP - 1; i >= place; i--) c->top[i] = c->top[i - 1];
            c->top[place - 1].ms = ms, memcpy(c->top[place - 1].quad, r->quad, sizeof r->quad);
            if (place == 1) memcpy(c->best_split, r->split, sizeof c->best_split);
            r->dirty = true;
        }
        if (!sec || part < sec) c->best_sector[n] = part, r->dirty = true;
    }
    tell(r, RE_LAP, t);
    r->ev.k = r->lap, r->ev.split = ms, r->ev.sector = part, r->ev.place = place, r->ev.best = place == 1, r->ev.purple = r->fair && sec && part < sec;
    r->ev.known = old != 0, r->ev.delta = (int32_t)ms - (int32_t)old;
    if (!r->fair) r->ev.known = false, r->ev.place = -1;
    r->state = r->laps && r->lap >= r->laps ? RC_END : c->end != c->id[0] ? RC_WAIT : RC_RUN;
    r->lap_at = r->part_at = t, r->next = 1, r->fair = true;
}
static void passed(rc_race *r, int id, uint64_t t) {
    rc_course *c = &r->c;
    r->last_id = id, r->last_t = t;
    if (id == RC_START && (r->state != RC_RUN || (r->learning ? c->n < 2 : c->end != id || r->next <= 1))) {   /* and once more through the start in the middle of a lap: a new try */
        if (r->learning) memset(c, 0, sizeof *c);
        c->id[0] = id;
        if (r->state != RC_WAIT && r->state != RC_RUN) r->lap = 0;
        r->state = RC_RUN, r->next = 1, r->fair = true, r->lap_at = r->part_at = r->idle_at = t;
        tell(r, RE_START, t);
        return;
    }
    if (r->state != RC_RUN) return;
    r->idle_at = t;
    const bool home = id == RC_FINISH || id == RC_START;
    if (home && t - r->lap_at < 1500000) return;   /* the finish hangs next to the start */
    if (r->learning) {
        if (home) {
            c->end = id;
            lap_done(r, t);
            return;
        }
        for (int i = 1; i <= c->n; i++) if (c->id[i] == id) return;   /* past the same one again: it is that one still */
        if (c->n >= RC_CPS) return;
        c->id[++c->n] = id;
        c->best_sector[c->n] = 0;
        r->next = c->n + 1;
        r->split[c->n - 1] = ms_(t, r->lap_at);
        tell(r, RE_COURSE, t);
        r->ev.k = c->n, r->ev.split = r->split[c->n - 1], r->ev.sector = ms_(t, r->part_at);
        if (r->fair) c->best_sector[c->n - 1] = r->ev.sector;
        r->part_at = t;
        return;
    }
    if (home) {
        if (id != c->end) return;
        if (r->next <= c->n) r->fair = false;
        lap_done(r, t);
        return;
    }
    int k = 0;
    for (int i = r->next; i <= c->n && !k; i++) if (c->id[i] == id) k = i;
    if (!k) return;
    const bool missed = k > r->next;
    if (missed) r->fair = false;
    const uint32_t split = ms_(t, r->lap_at), part = ms_(t, r->part_at), sec = c->best_sector[k - 1];
    r->split[k - 1] = split;
    tell(r, missed ? RE_MISSED : RE_SPLIT, t);
    r->ev.k = missed ? r->next : k, r->ev.split = split, r->ev.sector = part;
    r->ev.known = !missed && r->fair && c->best_split[k - 1], r->ev.delta = (int32_t)split - (int32_t)c->best_split[k - 1];
    r->ev.purple = !missed && r->fair && sec && part < sec;
    if (!missed && r->fair && (!sec || part < sec)) c->best_sector[k - 1] = part, r->dirty = true;
    r->part_at = t, r->next = k + 1;
}
static float len(const float *a) { return sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); }
/* a straight line through the last looks: how fast, and when it is nearest to 0 0 0 */
static void line_through(rc_track *k, uint64_t back) {
    k->due = 0, k->still = false;
    if (k->n < 4) return;
    const rc_look *z = &k->l[k->n - 1];
    int from = k->n - 1;
    while (from > 0 && z->t - k->l[from - 1].t < back) from--;
    const int n = k->n - from;
    if (n < 4 || z->t - k->l[from].t < 45000) return;
    float v[3] = {0}, at[3] = {0};
    bool out[LOOKS] = {0};
    for (int pass = 0; pass < 2; pass++) {
        double tm = 0, tt = 0, cm[3] = {0}, ct[3] = {0};
        int m = 0;
        for (int i = from; i < k->n; i++) if (!out[i]) { m++, tm += (double)(z->t - k->l[i].t) / -US; for (int a = 0; a < 3; a++) cm[a] += k->l[i].c[a]; }
        if (m < 4) return;
        tm /= m; for (int a = 0; a < 3; a++) cm[a] /= m;
        for (int i = from; i < k->n; i++) if (!out[i]) { const double d = (double)(z->t - k->l[i].t) / -US - tm; tt += d * d; for (int a = 0; a < 3; a++) ct[a] += d * (k->l[i].c[a] - cm[a]); }
        if (tt < 1e-7) return;
        for (int a = 0; a < 3; a++) v[a] = (float)(ct[a] / tt), at[a] = (float)(cm[a] - v[a] * tm);   /* at: now, at the last look */
        for (int i = from; i < k->n && !pass; i++) {
            const float q = (float)(z->t - k->l[i].t) / -1e6f, e[3] = {k->l[i].c[0] - at[0] - v[0] * q, k->l[i].c[1] - at[1] - v[1] * q, k->l[i].c[2] - at[2] - v[2] * q};
            out[i] = len(e) > .09f;
        }
    }
    const float vv = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
    if (vv < .7f * .7f) { k->still = true; return; }                        /* hovering in front of it */
    const float dt = -(at[0] * v[0] + at[1] * v[1] + at[2] * v[2]) / vv;
    if (dt < -.25f || dt > .75f) return;
    const float p[3] = {at[0] + v[0] * dt, at[1] + v[1] * dt, at[2] + v[2] * dt};
    k->miss = len(p);
    if (k->miss > RC_NEAR || (dt > .1f && len(at) > 2.4f)) return;   /* too far off to know that you'll go on like that */
    k->due = z->t + (int64_t)(dt * US);
    k->left = sqrtf(vv) * dt, k->side = sqrtf((v[0] * v[0] + v[1] * v[1]) / vv);
}
/* a long look back is steadier; in a tight turn only the last bit points the right way */
static void work_out(rc_track *k) {
    line_through(k, 350000);
    const bool still = k->still;
    if (!k->due) line_through(k, 180000);
    const uint64_t now = k->l[k->n - 1].t;
    if (k->due) k->sure = k->due, k->sure_at = now;
    else if (k->sure && !still && !k->still && now < k->sure_at + 200000) k->due = k->sure;
    else k->sure = 0;
}
void rc_see(rc_race *r, int id, const float c[3], uint64_t t) {
    rc_track *k = NULL, *old = &r->t[0];
    for (int i = 0; i < 4; i++) {
        if (r->t[i].id == id) k = &r->t[i];
        const uint64_t a = r->t[i].n ? r->t[i].l[r->t[i].n - 1].t : 0, b = old->n ? old->l[old->n - 1].t : 0;
        if (r->t[i].id < 0 || (old->id >= 0 && a < b)) old = &r->t[i];
    }
    const float d = len(c);
    if (!(d > .02f && d < 12)) return;
    if (!k) k = old, memset(k, 0, sizeof *k), k->id = id, k->away = id != r->last_id || t > r->last_t + 1200000, k->at = t;
    if (k->n && t <= k->l[k->n - 1].t) return;
    if (t > k->at + 1000000) k->away = true;   /* out of the picture for a second, or far off: it can count again */
    k->at = t;
    if (k->n && t - k->l[k->n - 1].t > 400000) k->n = 0, k->due = k->sure = 0;
    if (k->n) {   /* a sheet can be read as leaning the other way for a moment: then you seem to jump. That one doesn't count; if it goes on, it was the ones before that were wrong */
        const rc_look *z = &k->l[k->n - 1];
        const float j[3] = {c[0] - z->c[0], c[1] - z->c[1], c[2] - z->c[2]};
        if (len(j) > .16f + 14.f * (float)(t - z->t) / 1e6f) {
            if (++k->odd < 4) return;
            k->n = 0, k->due = k->sure = 0;
        }
        k->odd = 0;
    }
    if (k->n == LOOKS) memmove(k->l, k->l + 1, sizeof k->l[0] * (LOOKS - 1)), k->n--;
    k->l[k->n].t = t, memcpy(k->l[k->n].c, c, 12), k->n++;
    if (d > 2.2f) k->away = true;
    work_out(k);
    if (id == RC_START && d < 4.5f) r->near_m = d, r->near_at = t;
}
#define RC_GONE 250000     /* out of sight for so long: he is past it */
#define RC_BACK 1200000    /* and seen again within this: he wasn't */
static void keep(rc_race *r) {
    r->was.state = r->state, r->was.c = r->c, r->was.learning = r->learning, r->was.fair = r->fair, r->was.dirty = r->dirty, r->was.next = r->next, r->was.lap = r->lap;
    r->was.lap_at = r->lap_at, r->was.part_at = r->part_at, r->was.idle_at = r->idle_at, memcpy(r->was.split, r->split, sizeof r->split), r->was.last_lap = r->last_lap;
}
static void undo(rc_race *r, uint64_t now) {
    r->state = r->was.state, r->c = r->was.c, r->learning = r->was.learning, r->fair = r->was.fair, r->dirty = r->was.dirty || r->dirty, r->next = r->was.next, r->lap = r->was.lap;
    r->lap_at = r->was.lap_at, r->part_at = r->was.part_at, r->idle_at = r->was.idle_at, memcpy(r->split, r->was.split, sizeof r->split), r->last_lap = r->was.last_lap;
    r->last_id = -1, r->was.t = 0;
    for (int i = 0; i < 4; i++) if (r->t[i].id == r->was.id) r->t[i].away = true;
    tell(r, RE_UNDO, now);
}
void rc_step(rc_race *r, uint64_t now) {
    rc_track *first = NULL;
    bool seen = false;
    for (int i = 0; i < 4; i++) {
        rc_track *k = &r->t[i];
        if (k->id < 0 || !k->n) continue;
        const rc_look *z = &k->l[k->n - 1];
        if (r->was.t && k->id == r->was.id && k->n >= 5 && z->t > r->was.t + 100000 && z->t - r->was.t < RC_BACK && z->c[2] > .3f) { undo(r, now); return; }   /* still in front of him */
        if (k->due && k->away) {
            const bool watched = z->t > k->due + 60000;                           /* seen going away: along a wall it is past; straight back it was never reached */
            const bool gone = now > z->t + RC_GONE && now > k->due + RC_GONE / 2;
            if (watched ? k->side > .7f : gone && (k->left < 1.0f || (k->left < 1.4f && k->due < z->t + 400000))) { if (!first || k->due < first->due) first = k, seen = watched; }
            else if (gone) k->due = k->sure = 0;                                            /* lost from too far off to know */
        }
        if (now - z->t > 1500000 && !k->due) k->n = 0;
    }
    if (first) {
        const uint64_t t = first->due;
        first->due = first->sure = 0, first->away = false, first->n = 0;
        if (first->id != r->last_id || t > r->last_t + 1200000) {
            const uint32_t seq = r->ev.seq;
            keep(r), passed(r, first->id, t);
            r->was.id = first->id, r->was.t = r->ev.seq != seq && !seen ? t : 0;
        }
    }
    if (r->state == RC_RUN && now - r->idle_at > 180000000u) rc_reset(r);   /* three minutes without a checkpoint: he has gone to do something else */
}
bool rc_load(rc_race *r, const char *path) {
    rc_course c = {0};
    FILE *f = fopen(path, "r");
    if (!f) return false;
    char l[256];
    while (fgets(l, sizeof l, f)) {
        int k, id; unsigned a, b; char q[8] = "";
        if (sscanf(l, "sheet %d %d %u %u", &k, &id, &a, &b) == 4 && k >= 0 && k <= RC_CPS) c.id[k] = id, c.best_split[k] = a, c.best_sector[k] = b, c.n = k > c.n ? k : c.n;
        else if (sscanf(l, "finish %d", &id) == 1) c.end = id;
        else if (sscanf(l, "time %d %u %7s", &k, &a, q) >= 2 && k >= 1 && k <= RC_TOP) c.top[k - 1].ms = a, memcpy(c.top[k - 1].quad, q, sizeof q);
    }
    fclose(f);
    if (c.id[0] != RC_START || (c.end != RC_START && c.end != RC_FINISH)) return false;
    r->c = c;
    return true;
}
bool rc_save(const rc_course *c, const char *path) {
    char t[160];
    snprintf(t, sizeof t, "%s.new", path);
    FILE *f = fopen(t, "w");
    if (!f) return false;
    fprintf(f, "# the course as it was flown. sheet: place (0 = the start), its number, the best lap up to the next one, the fastest anybody did that part. thousandths of a second\n");
    for (int k = 0; k <= c->n; k++) fprintf(f, "sheet %d %d %u %u\n", k, c->id[k], (unsigned)c->best_split[k], (unsigned)c->best_sector[k]);
    if (c->end) fprintf(f, "finish %d\n", c->end);
    for (int i = 0; i < RC_TOP; i++) if (c->top[i].ms) fprintf(f, "time %d %u %s\n", i + 1, (unsigned)c->top[i].ms, c->top[i].quad[0] ? c->top[i].quad : "?");
    const bool ok = !ferror(f);
    fflush(f), fsync(fileno(f));
    return fclose(f) == 0 && ok && rename(t, path) == 0;
}
