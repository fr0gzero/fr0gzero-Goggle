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
    rc_now *o = &r->now;
    o->state = RC_IDLE, o->n = o->lap = o->ln = 0, o->like = -1, o->last_lap = 0;
    r->last_id = -1, r->last_t = 0, r->was_t = 0;
    memset(r->t, 0, sizeof r->t);
    for (int i = 0; i < 4; i++) r->t[i].id = -1;
}
void rc_cancel(rc_race *r, uint64_t now) {
    const bool on = r->now.state == RC_RUN;
    rc_reset(r);
    if (on) tell(r, RE_CANCEL, now);
}
void rc_forget(rc_race *r) { memset(r->now.c, 0, sizeof r->now.c), r->now.dirty = true, rc_reset(r); }
uint32_t rc_lap_ms(const rc_race *r, uint64_t now) { return r->now.state == RC_RUN && now > r->now.lap_at ? (uint32_t)((now - r->now.lap_at) / 1000) : r->now.last_lap; }
static uint32_t ms_(uint64_t a, uint64_t b) { return a > b ? (uint32_t)((a - b + 500) / 1000) : 0; }
/* of the tracks that begin like this run: the one it was taken for up to now if that still fits, else the one flown last. whole: only one with nothing after it */
static int alike(const rc_now *o, bool whole) {
    int best = -1;
    for (int i = 0; i < RC_TRACKS; i++) {
        const rc_course *c = &o->c[i];
        bool ok = c->end && (whole ? c->n == o->n : c->n >= o->n);
        for (int k = 1; k <= o->n && ok; k++) ok = c->id[k] == o->id[k];
        if (!ok) continue;
        if (i == o->like) return i;
        if (best < 0 || c->used > o->c[best].used) best = i;
    }
    return best;
}
int rc_shown(const rc_race *r) {
    const rc_now *o = &r->now;
    if (o->state == RC_RUN || o->like >= 0) return o->like;
    int best = -1;
    for (int i = 0; i < RC_TRACKS; i++) if (o->c[i].end && (best < 0 || o->c[i].used > o->c[best].used)) best = i;
    return best;
}
int rc_next(const rc_race *r) {
    const rc_now *o = &r->now;
    if (o->state != RC_RUN) return RC_START;
    if (o->like < 0) return 0;
    return o->n < o->c[o->like].n ? o->c[o->like].id[o->n + 1] : o->c[o->like].end;
}
uint32_t rc_leg(const rc_now *o, int from, int to) {
    uint32_t best = 0;
    for (int i = 0; i < RC_TRACKS; i++) {
        const rc_course *c = &o->c[i];
        for (int k = 0; k <= c->n && c->end; k++)
            if (c->id[k] == from && (k < c->n ? c->id[k + 1] : c->end) == to && c->best_sector[k] && (!best || c->best_sector[k] < best)) best = c->best_sector[k];
    }
    return best;
}
static bool as_last(const rc_now *o) {   /* the run before this one went the same way up to here */
    bool ok = o->ln >= o->n;
    for (int k = 1; k <= o->n && ok; k++) ok = o->lid[k] == o->id[k];
    return ok;
}
static void lap_done(rc_race *r, uint64_t t) {
    rc_now *o = &r->now;
    const uint32_t ms = ms_(t, o->lap_at), part = ms_(t, o->part_at);
    const int n = o->n;
    o->leg[n] = rc_leg(o, o->id[n], RC_FINISH);
    int at = alike(o, true);
    const bool fresh = at < 0;
    uint32_t newest = 0;
    for (int i = 0; i < RC_TRACKS; i++) newest = o->c[i].end && o->c[i].used > newest ? o->c[i].used : newest;
    if (fresh) {   /* an empty place, or the one that nobody has flown for the longest time */
        at = 0;
        for (int i = 0; i < RC_TRACKS; i++) {
            if (!o->c[i].end) { at = i; break; }
            if (o->c[i].used < o->c[at].used) at = i;
        }
        memset(&o->c[at], 0, sizeof o->c[at]);
        o->c[at].n = n, o->c[at].end = RC_FINISH, o->c[at].id[0] = RC_START;
        for (int k = 1; k <= n; k++) o->c[at].id[k] = o->id[k];
    }
    rc_course *c = &o->c[at];
    o->like = at, c->used = newest + 1;
    o->split[n] = ms, o->last_lap = ms, o->lap++;
    const uint32_t old = c->top[0].ms, sec = c->best_sector[n];
    int place = 0;
    for (int i = 0; i < RC_TOP && !place; i++) if (!c->top[i].ms || ms < c->top[i].ms) place = i + 1;
    if (place) {
        for (int i = RC_TOP - 1; i >= place; i--) c->top[i] = c->top[i - 1];
        c->top[place - 1].ms = ms, memcpy(c->top[place - 1].quad, r->quad, sizeof r->quad);
        if (place == 1) memcpy(c->best_split, o->split, sizeof c->best_split);
    }
    for (int k = 0; k <= n; k++) {   /* the parts only count for a track once it was flown to the end */
        const uint32_t p = o->split[k] - (k ? o->split[k - 1] : 0);
        if (!c->best_sector[k] || p < c->best_sector[k]) c->best_sector[k] = p;
    }
    o->dirty = true;
    tell(r, RE_LAP, t);
    rc_event *e = &r->ev;
    e->k = o->lap, e->id = RC_FINISH, e->split = ms, e->sector = part, e->place = place, e->best = place == 1, e->purple = sec && part < sec, e->fresh = fresh, e->track = at;
    e->known = old != 0, e->delta = (int32_t)ms - (int32_t)old;
    if (o->ln == n && as_last(o) && o->lap > 1) e->klast = true, e->dlast = (int32_t)ms - (int32_t)o->lsplit[n];
    o->ln = n, memcpy(o->lid, o->id, sizeof o->lid), memcpy(o->lsplit, o->split, sizeof o->lsplit);
    o->state = RC_WAIT;
}
static bool counts(const rc_race *r, int id, uint64_t t) {   /* would passing this one mean anything now? */
    const rc_now *o = &r->now;
    if (id == RC_START) return true;   /* in the middle of a run: a new try */
    if (o->state != RC_RUN) return false;
    if (id == RC_FINISH) return t > o->lap_at + 1500000;   /* the finish may hang next to the start */
    return o->n < RC_CPS && !(o->n && o->id[o->n] == id);  /* past the same one again: it is that one still */
}
static void passed(rc_race *r, int id, uint64_t t) {
    rc_now *o = &r->now;
    r->last_id = id, r->last_t = t;
    if (!counts(r, id, t)) return;
    if (id == RC_START) {
        o->state = RC_RUN, o->n = 0, o->lap_at = o->part_at = o->idle_at = t;
        o->id[0] = id, o->like = alike(o, false);
        tell(r, RE_START, t);
        r->ev.id = id;
        return;
    }
    if (id == RC_FINISH) { lap_done(r, t); return; }
    o->idle_at = t;
    o->id[++o->n] = id;
    o->leg[o->n - 1] = rc_leg(o, o->id[o->n - 1], id);
    o->like = alike(o, false);
    const int k = o->n;
    const rc_course *c = o->like >= 0 ? &o->c[o->like] : NULL;
    const uint32_t split = ms_(t, o->lap_at), part = ms_(t, o->part_at), sec = c ? c->best_sector[k - 1] : 0;
    o->split[k - 1] = split;
    tell(r, RE_SPLIT, t);
    rc_event *e = &r->ev;
    e->k = k, e->id = id, e->split = split, e->sector = part, e->fresh = !c;
    e->known = c && c->best_split[k - 1], e->delta = e->known ? (int32_t)split - (int32_t)c->best_split[k - 1] : 0;
    if (o->lap > 0 && as_last(o)) e->klast = true, e->dlast = (int32_t)split - (int32_t)o->lsplit[k - 1];
    e->purple = sec && part < sec;
    o->part_at = t;
}
bool rc_wanted(const rc_race *r, int id, uint64_t now) {
    if (!counts(r, id, now) || (r->now.state == RC_RUN && id == RC_START)) return false;
    if (id == r->last_id && now < r->last_t + 1200000) return false;   /* he has only just gone through it */
    for (int i = 0; i < 4; i++) if (r->t[i].id == id) return r->t[i].away;
    return false;
}
int rc_ahead(const rc_race *r, uint64_t now, float *m) {
    int id = -1;
    float near_ = 1e9f;
    for (int i = 0; i < 4; i++) {
        const rc_track *k = &r->t[i];
        if (k->id < 0 || k->n < 3 || !k->away || !counts(r, k->id, now)) continue;
        if (r->now.state == RC_RUN && k->id == RC_START && r->now.n) continue;
        const rc_look *z = &k->l[k->n - 1];
        if (now > z->t + 400000 || z->c[2] < .1f) continue;
        const float d = sqrtf(z->c[0] * z->c[0] + z->c[1] * z->c[1] + z->c[2] * z->c[2]);
        if (d < near_) near_ = d, id = k->id;
    }
    if (m) *m = near_;
    return id;
}
static float len(const float *a) { return sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); }
/* a straight line through the last looks: how fast, and when it goes through the sheet's own plane, z = 0 */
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
    if (vv < .35f * .35f) { k->still = true; return; }                      /* hovering in front of it */
    if (v[2] > -.3f) return;                                                /* along it, or away from it. A gate is flown through, not past: cruising by a metre in front of it is nothing */
    const float dt = -at[2] / v[2];
    if (dt < -.25f || dt > .75f) return;
    const float x = at[0] + v[0] * dt, y = at[1] + v[1] * dt;
    k->miss = sqrtf(x * x + y * y);
    if (k->miss > RC_NEAR || (dt > .1f && len(at) > 2.4f)) return;   /* too far off to know that you'll go on like that */
    k->due = z->t + (int64_t)(dt * US);
    k->left = at[2], k->dt = dt;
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
/* close by, it would have counted, and it didn't: worth a line in the log. Once for every time it comes in view */
static void missed(rc_race *r, rc_track *k, rc_miss why, uint64_t now) {
    const float near_ = k->close;
    k->close = 99;
    if (near_ > 1.6f || k->n < 1 || !k->away || !rc_wanted(r, k->id, now)) return;
    r->miss.seq++, r->miss.id = k->id, r->miss.why = why == RM_TURNED && k->miss > RC_NEAR ? RM_WIDE : why;
    r->miss.close = near_, r->miss.last = k->l[k->n - 1].c[2], r->miss.side = k->miss;
}
void rc_see(rc_race *r, int id, const float c[3], uint64_t t) {
    for (int i = 0; i < 3; i++) {   /* not a number, or endless: by its bits, because the compiler is told that there is no such thing */
        uint32_t b;
        memcpy(&b, &c[i], 4);
        if ((b & 0x7f800000u) == 0x7f800000u) return;
    }
    rc_track *k = NULL, *old = &r->t[0];
    for (int i = 0; i < 4; i++) {
        if (r->t[i].id == id) k = &r->t[i];
        const uint64_t a = r->t[i].n ? r->t[i].l[r->t[i].n - 1].t : 0, b = old->n ? old->l[old->n - 1].t : 0;
        if (r->t[i].id < 0 || (old->id >= 0 && a < b)) old = &r->t[i];
    }
    const float d = len(c);
    if (!(d > .02f && d < 12)) return;
    if (!k) k = old, memset(k, 0, sizeof *k), k->id = id, k->away = id != r->last_id || t > r->last_t + 1200000, k->at = t, k->close = 99;
    if (k->n && t <= k->l[k->n - 1].t) return;
    if (t > k->at + 1000000) k->away = true;   /* out of the picture for a second, or far off: it can count again */
    k->at = t;
    if (k->n && t - k->l[k->n - 1].t > 400000) k->n = 0, k->miss = 0, k->due = k->sure = 0;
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
    if (d < k->close) k->close = d;
    work_out(k);
}
#define RC_GONE 250000     /* out of sight for so long: he is past it */
#define RC_BACK 2500000    /* and seen again within this: he wasn't */
static void undo(rc_race *r, uint64_t now) {
    const bool dirty = r->now.dirty;
    r->now = r->was, r->now.dirty |= dirty;
    r->last_id = -1, r->was_t = 0;
    for (int i = 0; i < 4; i++) if (r->t[i].id == r->was_id) r->t[i].away = true;
    tell(r, RE_UNDO, now);
    r->ev.id = r->was_id;
}
void rc_step(rc_race *r, uint64_t now) {
    rc_track *first = NULL;
    for (int i = 0; i < 4; i++) {
        rc_track *k = &r->t[i];
        if (k->id < 0 || !k->n) continue;
        const rc_look *z = &k->l[k->n - 1];
        if (now < z->t) continue;
        if (r->was_t && k->id == r->was_id && k->n >= 5 && z->t > r->was_t + 100000 && z->t - r->was_t < RC_BACK && z->c[2] > .3f) { undo(r, now); return; }   /* still in front of him */
        if (k->due && k->away) {
            const bool gone = now > z->t + RC_GONE && now > k->due + RC_GONE / 2;
            if (gone && (k->left < .6f || (k->left < 1.4f && k->dt < .35f))) { if (!first || k->due < first->due) first = k; }
            else if (gone) missed(r, k, RM_FAR, now), k->due = k->sure = 0;                  /* lost from too far off to know */
        }
        if (now - z->t > 1500000 && !k->due) missed(r, k, RM_TURNED, now), k->n = 0;
    }
    if (first) {
        const uint64_t t = first->due;
        const float left = first->left;
        first->due = first->sure = 0, first->away = false, first->n = 0, first->close = 99;
        if (first->id != r->last_id || t > r->last_t + 1200000) {
            const uint32_t seq = r->ev.seq;
            r->was = r->now, passed(r, first->id, t);
            r->was_id = first->id, r->was_t = r->ev.seq != seq && left > .25f ? t : 0;   /* seen up to a hand's breadth before it: that is certain */
        }
    }
    if (r->now.state == RC_RUN && now > r->now.idle_at && now - r->now.idle_at > 180000000u) rc_cancel(r, now);   /* three minutes without a checkpoint: he has gone to do something else */
}
static bool good(const rc_course *c) {
    bool ok = c->id[0] == RC_START && c->end == RC_FINISH && c->n >= 0 && c->n <= RC_CPS;
    for (int k = 1; k <= c->n && ok; k++) ok = c->id[k] > 0 && c->id[k] < 100 && c->id[k] != RC_START && c->id[k] != RC_FINISH && c->id[k] != c->id[k - 1];
    return ok;
}
bool rc_load(rc_race *r, const char *path) {
    rc_course c = {0};
    int n = 0;
    FILE *f = fopen(path, "r");
    if (!f) return false;
    char l[256];
    bool more = true;
    memset(r->now.c, 0, sizeof r->now.c);
    while (more) {
        more = fgets(l, sizeof l, f) != NULL;
        unsigned a = 0, b;
        if (!more || sscanf(l, "track %u", &a) == 1) {   /* the one before is complete */
            if (good(&c) && n < RC_TRACKS) { if (!c.used) c.used = 1; r->now.c[n++] = c; }
            memset(&c, 0, sizeof c), c.used = a;
            continue;
        }
        int k, id; char q[8] = "";
        if (sscanf(l, "sheet %d %d %u %u", &k, &id, &a, &b) == 4 && k >= 0 && k <= RC_CPS) c.id[k] = id, c.best_split[k] = a, c.best_sector[k] = b, c.n = k > c.n ? k : c.n;
        else if (sscanf(l, "finish %d", &id) == 1) c.end = id;
        else if (sscanf(l, "time %d %u %7s", &k, &a, q) >= 2 && k >= 1 && k <= RC_TOP) c.top[k - 1].ms = a, memcpy(c.top[k - 1].quad, q, sizeof q);
    }
    fclose(f);
    return n > 0;
}
bool rc_save(const rc_course *all, const char *path) {
    char t[160];
    snprintf(t, sizeof t, "%s.new", path);
    FILE *f = fopen(t, "w");
    if (!f) return false;
    fprintf(f, "# every order of checkpoints is a track of its own. track: the one flown last has the highest number. sheet: place (0 = the start), its number, the best run up to the next one, the fastest anybody did that part. thousandths of a second\n");
    for (int i = 0; i < RC_TRACKS; i++) {
        const rc_course *c = &all[i];
        if (!c->end) continue;
        fprintf(f, "track %u\n", (unsigned)c->used);
        for (int k = 0; k <= c->n; k++) fprintf(f, "sheet %d %d %u %u\n", k, c->id[k], (unsigned)c->best_split[k], (unsigned)c->best_sector[k]);
        fprintf(f, "finish %d\n", c->end);
        for (int q = 0; q < RC_TOP; q++) if (c->top[q].ms) fprintf(f, "time %d %u %s\n", q + 1, (unsigned)c->top[q].ms, c->top[q].quad[0] ? c->top[q].quad : "?");
    }
    const bool ok = !ferror(f);
    fflush(f), fsync(fileno(f));
    return fclose(f) == 0 && ok && rename(t, path) == 0;
}
