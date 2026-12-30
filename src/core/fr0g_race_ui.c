/*
 * Race mode's screen. One object draws all of it, in plain C into the picture LVGL is putting together, the way the crosshair does: plates are filled rows, and letters go through a table of
 * 256 ready mixed colours. Only the rectangles that changed are drawn again; the clock's digits are the only ones that change all the time.
 * 11.6: everything over the picture is at the bottom, in the middle, and only while there is a race: ready, the running clock, what is coming up, what was passed, and the flag.
 */
#include "fr0g_race_ui.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include "ar/ar_race.h"
#include "ar/ar_share.h"
#include "driver/beep.h"
#include "fr0g_hud_int.h"
#include "fr0g_menu.h"
#include "fr0g_note.h"

// ---------------------------------------------------------------- the clock
#define RACE_FILE AR_DIR "/tracks.txt"   // 11.6: up to 11.5 one course in race.txt, timed by the nearest moment and not by going through: those times cannot be compared
static rc_race R;
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static volatile bool loaded;
static uint64_t down_at;   // disarmed since; 0 = in the air
bool fr0g_racing(void) { return fr0g_menu_mode() == MODE_RACE; }
static rc_course to_save[RC_TRACKS];
static volatile bool saving;
static void *save_run(void *a) {
    (void)a;
    rc_save(to_save, RACE_FILE);
    saving = false;
    return NULL;
}
static void *load_run(void *a) {
    (void)a;
    rc_race t;
    memset(&t, 0, sizeof t);
    const bool ok = rc_load(&t, RACE_FILE);
    pthread_mutex_lock(&mx);
    if (ok)
        memcpy(R.now.c, t.now.c, sizeof R.now.c);
    rc_reset(&R);
    loaded = true;
    pthread_mutex_unlock(&mx);
    return NULL;
}
static bool thread(void *(*f)(void *)) {
    pthread_t t;
    if (pthread_create(&t, NULL, f, NULL))
        return false;
    pthread_detach(t);
    return true;
}
void fr0g_race_look(int id, const float c[3], uint64_t t) {
    if (!loaded || id < 0)
        return;
    pthread_mutex_lock(&mx);
    rc_see(&R, id, c, t);
    pthread_mutex_unlock(&mx);
}
void fr0g_race_step(uint64_t now, bool armed, const char *quad) {
    static bool asked;
    static uint32_t wiped, told;
    if (!asked)
        asked = true, down_at = now, thread(load_run);
    if (!loaded)
        return;
    pthread_mutex_lock(&mx);
    if (wiped != fr0g_menu_wipe())
        wiped = fr0g_menu_wipe(), rc_forget(&R);
    snprintf(R.quad, sizeof R.quad, "%s", quad && quad[0] ? quad : "?");
    if (armed && down_at)   // up again: nothing is running, a race begins at the start
        rc_reset(&R), down_at = 0;
    else if (!armed && !down_at)   // disarmed in the middle of one: that one is over
        rc_cancel(&R, now), down_at = now;
    if (!down_at)
        rc_step(&R, now);
    const rc_event e = R.ev;
    const bool save = R.now.dirty && !saving;
    if (save)
        memcpy(to_save, R.now.c, sizeof to_save), R.now.dirty = false, saving = true;
    pthread_mutex_unlock(&mx);
    if (save && !thread(save_run))
        saving = false;
    if (e.seq != told) {
        told = e.seq;
        static const char *const W[] = {"-", "start", "checkpoint", "finish, run", "cancelled", "taken back: he was still in front of it"};
        fr0g_note(AR_DIR "/race_log.txt", "%s %d (sheet %d): %u.%03u s, this part %u.%03u%s%s\n", W[e.what], e.k, e.id, (unsigned)(e.split / 1000), (unsigned)(e.split % 1000), (unsigned)(e.sector / 1000), (unsigned)(e.sector % 1000), e.what == RE_LAP && e.fresh ? ", new track" : "", e.best ? ", best" : "");
        if (fr0g_menu_v(MN_RSOUND))
            beep_dur(e.what == RE_UNDO || e.what == RE_CANCEL ? 20 : e.what == RE_LAP ? e.best ? 350 : 180 : e.what == RE_START ? 180 : 60);
    }
}
// ---------------------------------------------------------------- what the gates are called
static char given[RACE_NAMES][14];   // from "name" lines in room.txt
void fr0g_race_name(int id, const char *n) {
    if (id < 0 || id >= RACE_NAMES)
        return;
    int k = 0;
    for (; n[k] && k < 12; k++)
        given[id][k] = n[k] >= 'a' && n[k] <= 'z' ? (char)(n[k] - 32) : n[k];
    given[id][k] = 0;
}
static const char *name_of(int id, char t[14]) {
    static const char *const OURS[] = {"START", "FINISH", "TOAD HOLE", "DEAD DROP", "WIDOWMAKER", "SWAMP GATE", "CROAK CORNER", "LILY PAD"};
    if (id >= 0 && id < RACE_NAMES && given[id][0])
        return given[id];
    if (id >= RC_START && id < RC_START + 8)
        return OURS[id - RC_START];
    snprintf(t, 14, "GATE %d", id);
    return t;
}
static void track_text(char *t, size_t n, const rc_course *c) {   // the way round, in names
    size_t at = 0;
    t[0] = 0;
    for (int k = 1; k <= c->n && at < n; k++) {
        char q[14];
        at += (size_t)snprintf(t + at, n - at, "%s%s", k > 1 ? " > " : "", name_of(c->id[k], q));
    }
    if (!c->n)
        snprintf(t, n, "STRAIGHT THROUGH");
}
static void time_text(char *t, size_t n, uint32_t ms, int digits) {
    if (digits == 3) snprintf(t, n, "%u:%02u.%03u", (unsigned)(ms / 60000), (unsigned)(ms / 1000 % 60), (unsigned)(ms % 1000));
    else snprintf(t, n, "%u:%02u.%02u", (unsigned)(ms / 60000), (unsigned)(ms / 1000 % 60), (unsigned)(ms % 1000 / 10));
}
bool fr0g_race_flown(void) { return fr0g_racing() && R.now.lap > 0; }
bool fr0g_race_line(int i, char *t, int n) {
    pthread_mutex_lock(&mx);
    const int at = rc_shown(&R);
    const rc_course c = at >= 0 ? R.now.c[at] : (rc_course){0};
    int all = 0;
    for (int k = 0; k < RC_TRACKS; k++)
        all += R.now.c[k].end != 0;
    pthread_mutex_unlock(&mx);
    snprintf(t, (size_t)n, "-");
    if (i >= 0 && i < RC_TOP && c.top[i].ms) {
        char q[20];
        time_text(q, sizeof q, c.top[i].ms, 3);
        snprintf(t, (size_t)n, "%s  %s", c.top[i].quad, q);
    } else if (i == 5 && c.end)
        track_text(t, (size_t)(n < 27 ? n : 27), &c);   // as much of it as a line of the menu holds
    else if (i == 6 && c.end) {
        uint32_t sum = 0;
        for (int k = 0; k <= c.n; k++) {
            if (!c.best_sector[k])
                return false;
            sum += c.best_sector[k];
        }
        time_text(t, (size_t)n, sum, 3);
    } else if (i == 7)
        snprintf(t, (size_t)n, "%d", all);
    return t[0] != '-';
}

#include "fr0g_brush.inc"
// ---------------------------------------------------------------- what there is to see
#define SEGS 3
typedef struct { char t[SEGS][30]; uint32_t bg[SEGS], fg[SEGS]; int n, tick, dy; } strip;   // tick: 1 = a tick in front of it, 2 = a small flag
typedef struct { bool on; char way[60], time[14], d[14], what[20], last[20], row[RC_TOP][26]; uint32_t c, cd; int hit, dy; } board;
typedef struct {
    lv_obj_t base;
    int W, H;
    float s;
    strip top, low;           // the message, and under it the clock (or what to do)
    board fin;
    int wave;
    const lv_font_t *big, *mid, *small;
    lv_area_t box_top, box_low, box_fin, box_flag;
} race_t;
static const lv_obj_class_t race_class = {.base_class = &lv_obj_class, .instance_size = sizeof(race_t)};
static int16_t covers[2][4];
#define S(v) ((int)lrintf((v) * o->s))
enum { TOP_Y = 634, TOP_H = 30, LOW_Y = 668, LOW_H = 40, FIN_W = 452, FIN_H = 112, FIN_Y = 596, FLAG_W = 54, FLAG_H = 38 };   // of 1280 x 720
static void block(const brush *b, int x, int y, int w, int h, uint32_t c) {
    const lv_color_t k = rgb(c);
    const int x0 = LV_MAX(x, b->x0), x1 = LV_MIN(x + w - 1, b->x1), y1 = LV_MIN(y + h - 1, b->y1);
    for (int r = LV_MAX(y, b->y0); r <= y1; r++) {
        lv_color_t *p = b->p + (ptrdiff_t)(r - b->y0) * b->w - b->x0;
        for (int i = x0; i <= x1; i++)
            p[i] = k;
    }
}
static void tick(const brush *b, int x, int y, int h, uint32_t c) {   // h high; about as wide
    const int t = LV_MAX(2, h / 4);
    for (int i = 0; i < h / 3; i++)
        block(b, x + i, y + h - h / 3 - t + i, 1, t + 1, c);
    for (int i = 0; i < h * 2 / 3; i++)
        block(b, x + h / 3 + i, y + h - t - 1 - i, 1, t + 1, c);
}
static void flag(const brush *b, int x, int y, int w, int h, int wave) {   // black and white, on a stick, moving in the wind
    enum { NX = 6, NY = 4 };
    const int cw = w / NX, ch = h / NY;
    for (int i = 0; i < NX; i++) {
        const int d = (int)lrintf(sinf((float)i * .9f - (float)wave * .785f) * (float)ch * .3f * (float)(i + 1) / NX);
        for (int j = 0; j < NY; j++)
            block(b, x + i * cw, y + j * ch + d, cw, ch, (i + j) & 1 ? 0x101010 : 0xFFFFFF);
    }
}
static int seg_w(const race_t *o, const strip *k, int i, const lv_font_t *f) {
    const int h = tall(f);
    return long_(f, k->t[i]) + S(20) + (!i && k->tick ? h * (k->tick == 2 ? 2 : 1) + S(8) : 0);
}
static void draw_strip(const race_t *o, const brush *b, const strip *k, int y, int h, const lv_font_t *f) {
    int w = 0;
    for (int i = 0; i < k->n; i++)
        w += seg_w(o, k, i, f);
    int x = (o->W - w) / 2;
    for (int i = 0; i < k->n; i++) {
        const int q = seg_w(o, k, i, f), cap = tall(f), ty = y + k->dy + (h - cap) / 2;
        int tx = x + S(10);
        plate(b, x, y + k->dy, q, h, k->bg[i]);
        if (!i && k->tick == 1)
            tick(b, tx, ty, cap, k->fg[i]), tx += cap + S(8);
        else if (!i && k->tick == 2)
            flag(b, tx, ty, cap * 2, cap, 0), tx += cap * 2 + S(8);
        letters(b, f, tx, ty + cap, k->t[i], k->fg[i], k->bg[i]);
        x += q;
    }
}
static void draw_board(const race_t *o, const brush *b) {
    const board *k = &o->fin;
    const int w = S(FIN_W), h = S(FIN_H), x = (o->W - w) / 2, y = S(FIN_Y) + k->dy;
    block(b, x, y, w, h, PLATE);
    block(b, x, y, w, S(3), k->c);
    const int l = x + S(12), m = l + S(FLAG_W + 12), r = x + S(286);
    flag(b, l, y + S(14), S(FLAG_W), S(FLAG_H), o->wave);
    letters(b, o->small, m, y + S(24), "FINISH LINE CROSSED", FAINT, PLATE);
    letters(b, o->big, m, y + S(56), k->time, INK, PLATE);
    letters(b, o->mid, l, y + S(82), k->what, k->c, PLATE);
    if (k->d[0])
        letters(b, o->mid, l + long_(o->mid, k->what) + S(12), y + S(82), k->d, k->cd, PLATE);
    letters(b, o->small, l, y + S(103), k->last, FAINT, PLATE);
    block(b, r - S(10), y + S(10), LV_MAX(1, S(1)), h - S(20), 0x33373F);
    letters(b, o->small, r, y + S(19), k->way, C_CYA, PLATE);
    for (int i = 0; i < RC_TOP; i++) {
        const bool hit = k->hit == i + 1;
        const int ry = y + S(25 + 16.6f * (float)i);
        if (hit)
            block(b, r - S(4), ry, S(166), S(16), k->c);
        letters(b, o->small, r, ry + (S(16) + tall(o->small)) / 2, k->row[i], hit ? DEEP : INK, hit ? k->c : PLATE);
    }
}
static void draw_cb(lv_event_t *e) {
    const race_t *o = (const race_t *)lv_event_get_target(e);
    lv_draw_ctx_t *dc = lv_event_get_draw_ctx(e);
    if (!dc || !dc->buf || !dc->clip_area || !dc->buf_area)
        return;
    const lv_area_t *a = dc->buf_area, *c = dc->clip_area;
    brush b = {(lv_color_t *)dc->buf, LV_MAX(a->x1, c->x1), LV_MAX(a->y1, c->y1), LV_MIN(a->x2, c->x2), LV_MIN(a->y2, c->y2), a->x2 - a->x1 + 1};
    if (b.x0 > b.x1 || b.y0 > b.y1)
        return;
    b.p += (ptrdiff_t)(b.y0 - a->y1) * b.w + (b.x0 - a->x1);
    if (o->fin.on) {
        draw_board(o, &b);
        return;
    }
    if (o->top.n)
        draw_strip(o, &b, &o->top, S(TOP_Y), S(TOP_H), o->mid);
    if (o->low.n)
        draw_strip(o, &b, &o->low, S(LOW_Y), S(LOW_H), o->low.tick < 0 ? o->mid : o->big);
}
lv_obj_t *race_create(lv_obj_t *parent, int w, int h, float s) {
    LV_FONT_DECLARE(fr0g_tbi_46); LV_FONT_DECLARE(fr0g_tbi_30); LV_FONT_DECLARE(fr0g_tbi_20); LV_FONT_DECLARE(fr0g_tb_18); LV_FONT_DECLARE(fr0g_tb_12);
    lv_obj_t *q = lv_obj_class_create_obj(&race_class, parent);
    if (!q)
        return NULL;
    lv_obj_class_init_obj(q);
    race_t *o = (race_t *)q;
    o->W = w, o->H = h, o->s = s;
    const bool full = s >= 1.25f;
    o->big = full ? &fr0g_tbi_46 : &fr0g_tbi_30, o->mid = full ? &fr0g_tbi_30 : &fr0g_tbi_20, o->small = full ? &fr0g_tb_18 : &fr0g_tb_12;
    lv_obj_remove_style_all(q);
    lv_obj_clear_flag(q, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(q, LV_OBJ_FLAG_FLOATING);
    lv_obj_set_size(q, w, h), lv_obj_set_pos(q, 0, 0);
    o->box_top = (lv_area_t){w / 2 - S(330), S(TOP_Y) - 1, w / 2 + S(330), S(TOP_Y + TOP_H + 14)};
    o->box_low = (lv_area_t){w / 2 - S(190), S(LOW_Y) - 1, w / 2 + S(190), S(LOW_Y + LOW_H) + 1};
    o->box_fin = (lv_area_t){w / 2 - S(FIN_W / 2) - 2, S(FIN_Y) - 1, w / 2 + S(FIN_W / 2) + 2, S(FIN_Y + FIN_H + 12)};
    o->box_flag = (lv_area_t){w / 2 - S(FIN_W / 2 - 12), S(FIN_Y + 4), w / 2 - S(FIN_W / 2 - 12 - FLAG_W), S(FIN_Y + 14 + FLAG_H + 6)};
    lv_obj_add_event_cb(q, draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_flag(q, LV_OBJ_FLAG_HIDDEN);
    return q;
}
static void delta_text(char *t, size_t n, int32_t d) {
    const uint32_t a = (uint32_t)(d < 0 ? -d : d);
    snprintf(t, n, "%c%u.%02u", d < 0 ? '-' : '+', (unsigned)(a / 1000), (unsigned)(a % 1000 / 10));
}
static uint32_t good_bad(const rc_event *e) { return e->purple || e->best ? C_PUR : e->known ? e->delta <= 0 ? C_GRN : C_RED : INK; }
bool fr0g_race_board(void) { return false; }   // the flag and the times stay at the bottom: nothing has to make room
int fr0g_race_covers(int16_t b[2][4]) {
    memcpy(b, covers, sizeof covers);
    return 2;
}
static rc_race r;             // as it is now, for the HUD's thread
static uint32_t ev_seq, ev_ms, ev_n;
static void take(uint32_t ms) {   // what has happened since the last picture: into the log
    pthread_mutex_lock(&mx);
    r = R;
    pthread_mutex_unlock(&mx);
    const rc_event *e = &r.ev;
    if (e->seq == ev_seq)
        return;
    ev_seq = e->seq, ev_ms = ms, ev_n++;
    char v[24], q[14];
    const char *who = name_of(e->id, q);
    time_text(v, sizeof v, e->split, e->what == RE_LAP ? 3 : 2);
    if (e->what == RE_START)
        fr0g_log_c(ms, "START", "", lv_color_hex(C_GRN));
    else if (e->what == RE_UNDO)
        fr0g_log_c(ms, who, "TAKEN BACK", lv_color_hex(C_YEL));
    else if (e->what == RE_CANCEL)
        fr0g_log_c(ms, "RACE", "CANCELLED", lv_color_hex(C_RED));
    else if (e->what == RE_LAP)
        fr0g_log_c(ms, "FINISH", v, lv_color_hex(good_bad(e)));
    else if (e->what == RE_SPLIT) {
        if (e->known)
            delta_text(v, sizeof v, e->delta);
        fr0g_log_c(ms, who, v, lv_color_hex(good_bad(e)));
    }
}
bool fr0g_race_bar(uint32_t ms, bool armed, fr0g_race_bar_t *b) {
    memset(b, 0, sizeof *b);
    if (!fr0g_racing() || !loaded)
        return false;
    take(ms);
    const rc_event *e = &r.ev;
    const rc_now *o = &r.now;
    const bool on = o->state == RC_RUN && armed;
    b->clock = on ? rc_lap_ms(&r, ar_now_us()) : o->last_lap;
    b->ink = on ? C_GRN : o->state == RC_WAIT ? good_bad(e) : FAINT;
    b->run = on;
    snprintf(b->head, sizeof b->head, on ? "RACING" : o->state == RC_WAIT ? "FINISHED" : "NOT RACING");
    static const char *const L[4] = {"NEXT", "SPLIT", "LAST", "BEST"};
    for (int i = 0; i < 4; i++)
        snprintf(b->l[i], sizeof b->l[i], "%s", L[i]), snprintf(b->v[i], sizeof b->v[i], "-"), b->c[i] = INK;
    const int next = rc_next(&r), at = rc_shown(&r);
    char q[14];
    snprintf(b->v[0], sizeof b->v[0], "%s", next ? name_of(next, q) : "ANY GATE"), b->c[0] = on ? C_CYA : C_YEL;
    if (on && o->n && (e->what == RE_SPLIT || e->what == RE_UNDO)) {
        static int32_t delta;
        static uint32_t dc, of;
        if (e->what == RE_SPLIT && of != ev_seq)
            delta = e->known ? e->delta : 0, dc = e->known ? good_bad(e) : 0, of = ev_seq;
        if (dc)
            delta_text(b->v[1], sizeof b->v[1], delta), b->c[1] = dc;
        else
            time_text(b->v[1], sizeof b->v[1], o->split[o->n - 1], 2);
    } else if (e->what == RE_LAP && e->known)
        delta_text(b->v[1], sizeof b->v[1], e->delta), b->c[1] = good_bad(e);
    if (o->last_lap)
        time_text(b->v[2], sizeof b->v[2], o->last_lap, 2);
    if (at >= 0 && o->c[at].top[0].ms)
        time_text(b->v[3], sizeof b->v[3], o->c[at].top[0].ms, 2), b->c[3] = C_PUR;
    return true;
}
static void seg(strip *k, const char *t, uint32_t bg, uint32_t fg) {
    if (k->n >= SEGS)
        return;
    snprintf(k->t[k->n], sizeof k->t[0], "%s", t), k->bg[k->n] = bg, k->fg[k->n] = fg, k->n++;
}
static int rise(const race_t *o, uint32_t age) {   // up from below in a tenth of a second
    const float x = (float)age / 120;
    return x < 1 ? (int)((1 - x) * (1 - x) * S(12)) : 0;
}
void race_draw(lv_obj_t *q, uint32_t ms, bool armed, bool hide) {
    race_t *o = (race_t *)q;
    if (!o)
        return;
    const bool on = fr0g_racing() && loaded && !hide;
    if (lv_obj_has_flag(q, LV_OBJ_FLAG_HIDDEN) == on)
        on ? lv_obj_clear_flag(q, LV_OBJ_FLAG_HIDDEN) : lv_obj_add_flag(q, LV_OBJ_FLAG_HIDDEN);
    if (!on) {
        memset(covers, 0, sizeof covers);
        return;
    }
    take(ms);
    strip t, l;
    board f;
    memset(&t, 0, sizeof t), memset(&l, 0, sizeof l), memset(&f, 0, sizeof f);   // they are compared byte by byte
    static const uint32_t STAY[3] = {1500, 2500, 4000};
    const uint64_t now = ar_now_us();
    const rc_event *e = &r.ev;
    const rc_now *w = &r.now;
    const uint32_t age = ev_n ? ms - ev_ms : 1000000, stay = STAY[fr0g_menu_v(MN_POPUP) % 3];
    const bool racing = w->state == RC_RUN && armed;
    // what is coming up. The sheet leaves the picture before he is past it: the words stay until then
    static int ahead = -1;
    static uint32_t since, seen, of;
    if (of != ev_seq)
        of = ev_seq, ahead = -1;   // passed, or everything is different now
    const int id = rc_ahead(&r, now, NULL);
    if (id >= 0 && (id != ahead || ms - seen > 1300))
        ahead = id, since = ms;
    if (id >= 0)
        seen = ms;
    if (ahead >= 0 && ms - seen > (ahead == RC_START ? 2000u : 1200u))
        ahead = -1;
    char a[64], n[14];
    if (e->what == RE_LAP && w->state == RC_WAIT && age < (ahead == RC_START ? 2500u : 8000u)) {   // the flag
        const rc_course *c = &w->c[e->track];
        f.on = true, f.hit = e->place, f.c = e->best ? C_PUR : e->place ? C_GRN : INK, f.cd = good_bad(e), f.dy = rise(o, age);
        time_text(f.time, sizeof f.time, e->split, 3);
        snprintf(f.what, sizeof f.what, "%s", e->fresh ? "NEW TRACK" : e->best ? "TRACK RECORD" : e->place ? "TOP 5" : "FINISHED");
        if (e->known)
            delta_text(f.d, sizeof f.d, e->delta);
        if (e->klast)
            delta_text(a, sizeof a, e->dlast), snprintf(f.last, sizeof f.last, "LAST RUN %.10s", a);
        else
            snprintf(f.last, sizeof f.last, "RUN %d", e->k);
        track_text(f.way, sizeof f.way, c);
        while (long_(o->small, f.way) > S(166) && f.way[0]) {   // as much of the way as there is room for
            const size_t k = strlen(f.way);
            k > 3 && !strcmp(f.way + k - 2, "..") ? memcpy(f.way + k - 3, "..", 3) : (void)memcpy(f.way + (k > 2 ? k - 2 : 0), "..", 3);
        }
        for (int i = 0; i < RC_TOP; i++) {
            if (c->top[i].ms)
                time_text(a, 20, c->top[i].ms, 3), snprintf(f.row[i], sizeof f.row[i], "%d  %.10s  %.7s", i + 1, a, c->top[i].quad);
            else
                snprintf(f.row[i], sizeof f.row[i], "%d  -", i + 1);
        }
    } else if (racing) {
        // the clock: green and running means racing. There is none at any other time
        time_text(a, 20, rc_lap_ms(&r, now), 2);
        seg(&l, a, DEEP, C_GRN);
        if (age < stay && (e->what == RE_SPLIT || e->what == RE_START) && !(ahead >= 0 && age > 1000)) {
            t.dy = rise(o, age);
            if (e->what == RE_START)
                seg(&t, "GO", C_GRN, DEEP);
            else {
                t.tick = 1;
                snprintf(a, sizeof a, "%s PASSED", name_of(e->id, n)), seg(&t, a, C_GRN, DEEP);
                time_text(a, 20, e->split, 2), seg(&t, a, PLATE, INK);
                if (e->known)
                    delta_text(a, 14, e->delta), seg(&t, a, PLATE, good_bad(e));
            }
        } else if (ahead == RC_FINISH)
            t.tick = 2, t.dy = rise(o, ms - since), snprintf(a, sizeof a, "%s APPROACHING", name_of(ahead, n)), seg(&t, a, C_YEL, DEEP);
        else if (ahead >= 0)
            t.dy = rise(o, ms - since), snprintf(a, sizeof a, "APPROACHING %s", name_of(ahead, n)), seg(&t, a, C_YEL, DEEP);
        else if (e->what == RE_UNDO && age < 1500)
            snprintf(a, sizeof a, "%s NOT PASSED", name_of(e->id, n)), seg(&t, a, C_RED, INK);
    } else if (e->what == RE_CANCEL && age < 3000)
        t.dy = rise(o, age), seg(&t, "RACE CANCELLED", C_RED, INK);
    else if (ahead == RC_START) {
        t.dy = rise(o, ms - since), seg(&t, "RACE READY", C_YEL, DEEP);
        l.tick = -1, seg(&l, "PASS START GATE TO BEGIN", DEEP, INK);
    }
    const int wave = f.on ? (int)(ms / 90 % 8) : 0;
    if (memcmp(&f, &o->fin, sizeof f)) {
        const bool both = f.on != o->fin.on;
        o->fin = f, o->wave = wave;
        lv_obj_invalidate_area(q, &o->box_fin);
        if (both)
            lv_obj_invalidate_area(q, &o->box_top), lv_obj_invalidate_area(q, &o->box_low);
    } else if (f.on && wave != o->wave)
        o->wave = wave, lv_obj_invalidate_area(q, &o->box_flag);
    if (memcmp(&t, &o->top, sizeof t))
        o->top = t, lv_obj_invalidate_area(q, &o->box_top);
    if (memcmp(&l, &o->low, sizeof l))
        o->low = l, lv_obj_invalidate_area(q, &o->box_low);
    memset(covers, 0, sizeof covers);
    const float z = 1280.0f / (float)o->W;
    const lv_area_t *m[2] = {f.on ? &o->box_fin : t.n ? &o->box_top : NULL, !f.on && l.n ? &o->box_low : NULL};
    for (int i = 0; i < 2; i++)
        if (m[i])
            covers[i][0] = (int16_t)((float)m[i]->x1 * z), covers[i][1] = (int16_t)((float)m[i]->y1 * z), covers[i][2] = (int16_t)((float)m[i]->x2 * z), covers[i][3] = (int16_t)((float)m[i]->y2 * z);
}
