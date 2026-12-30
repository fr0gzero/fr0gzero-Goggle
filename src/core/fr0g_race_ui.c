/*
 * Race mode's screen. One object draws all of it, in plain C into the picture LVGL is putting together, the way the crosshair does: plates are filled rows, and letters go through a table of
 * 256 ready mixed colours. Only the rectangles that changed are drawn again; the clock's digits are the only ones that change all the time.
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
#define RACE_FILE AR_DIR "/race.txt"
static rc_race R;
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static volatile bool loaded;
static uint64_t down_at;   // disarmed since; 0 = in the air
static const int LAPS[5] = {0, 1, 3, 5, 10};
bool fr0g_racing(void) { return fr0g_menu_mode() == MODE_RACE; }
static rc_course to_save;
static volatile bool saving;
static void *save_run(void *a) {
    (void)a;
    rc_save(&to_save, RACE_FILE);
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
        R.c = t.c;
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
    if (!loaded || down_at || id < 0)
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
    R.laps = LAPS[fr0g_menu_v(MN_LAPS) % 5];
    snprintf(R.quad, sizeof R.quad, "%s", quad && quad[0] ? quad : "?");
    if (armed && down_at) {   // up again soon after a crash: the lap goes on, the clock never stopped
        if (now - down_at > 15000000u || R.state != RC_RUN)
            rc_reset(&R);
        down_at = 0;
    } else if (!armed && !down_at)
        down_at = now;
    if (!down_at)
        rc_step(&R, now);
    const rc_event e = R.ev;
    const bool save = R.dirty && !saving && (down_at || R.c.top[0].ms);
    if (save)
        to_save = R.c, R.dirty = false, saving = true;
    pthread_mutex_unlock(&mx);
    if (save && !thread(save_run))
        saving = false;
    if (e.seq != told) {
        told = e.seq;
        static const char *const W[] = {"-", "start", "checkpoint", "lap", "missed checkpoint", "new checkpoint", "end", "taken back: he was still in front of it"};
        fr0g_note(AR_DIR "/race_log.txt", "%s %d: %u.%03u s, this part %u.%03u%s\n", W[e.what], e.k, (unsigned)(e.split / 1000), (unsigned)(e.split % 1000), (unsigned)(e.sector / 1000), (unsigned)(e.sector % 1000), e.best ? ", best lap" : "");
        if (fr0g_menu_v(MN_RSOUND))
            beep_dur(e.what == RE_UNDO ? 20 : e.what == RE_LAP ? e.best ? 350 : 180 : e.what == RE_START ? 180 : e.what == RE_MISSED ? 20 : 60);
    }
}
static void time_text(char *t, size_t n, uint32_t ms, int digits) {
    if (digits == 3) snprintf(t, n, "%u:%02u.%03u", (unsigned)(ms / 60000), (unsigned)(ms / 1000 % 60), (unsigned)(ms % 1000));
    else snprintf(t, n, "%u:%02u.%02u", (unsigned)(ms / 60000), (unsigned)(ms / 1000 % 60), (unsigned)(ms % 1000 / 10));
}
bool fr0g_race_flown(void) { return fr0g_racing() && R.lap > 0; }
bool fr0g_race_line(int i, char *t, int n) {
    pthread_mutex_lock(&mx);
    const rc_course c = R.c;
    pthread_mutex_unlock(&mx);
    snprintf(t, (size_t)n, "-");
    if (i >= 0 && i < RC_TOP && c.top[i].ms) {
        char q[20];
        time_text(q, sizeof q, c.top[i].ms, 3);
        snprintf(t, (size_t)n, "%s  %s", c.top[i].quad, q);
    } else if (i == 5 && c.end)
        snprintf(t, (size_t)n, "%d", c.n);
    else if (i == 6 && c.end) {
        uint32_t sum = 0;
        for (int k = 0; k <= c.n; k++) {
            if (!c.best_sector[k])
                return false;
            sum += c.best_sector[k];
        }
        time_text(t, (size_t)n, sum, 3);
    }
    return t[0] != '-';
}

#include "fr0g_brush.inc"
// ---------------------------------------------------------------- what there is to see
// 11.5: over the picture nothing but the time you just flew, for a moment, at the very bottom and with nothing behind it. All the rest is in the side bar (fr0g_race_bar) and in the log
typedef struct { char a[24], d[16]; uint32_t c, c2; int dy; } look;
typedef struct {
    lv_obj_t base;
    int W, H;
    float s;
    look now;
    const lv_font_t *big;
    lv_area_t box;
} race_t;
static const lv_obj_class_t race_class = {.base_class = &lv_obj_class, .instance_size = sizeof(race_t)};
static int16_t covers[2][4];
#define S(v) ((int)lrintf((v) * o->s))
static void free_letters(const race_t *o, const brush *b, int x, int y, const char *t, uint32_t c) {   // no plate: a thin black edge round every letter
    const int e = S(2);
    for (int k = 0; k < 8; k++) {
        static const int8_t D[8][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1}};
        letters(b, o->big, x + D[k][0] * e, y + D[k][1] * e, t, 0, 0);
    }
    letters(b, o->big, x, y, t, c, 0);
}
static void draw_cb(lv_event_t *e) {
    const race_t *o = (const race_t *)lv_event_get_target(e);
    lv_draw_ctx_t *dc = lv_event_get_draw_ctx(e);
    if (!dc || !dc->buf || !dc->clip_area || !dc->buf_area || !o->now.a[0])
        return;
    const lv_area_t *a = dc->buf_area, *c = dc->clip_area, *m = &o->box;
    brush b = {(lv_color_t *)dc->buf, LV_MAX(LV_MAX(a->x1, c->x1), m->x1), LV_MAX(LV_MAX(a->y1, c->y1), m->y1), LV_MIN(LV_MIN(a->x2, c->x2), m->x2), LV_MIN(LV_MIN(a->y2, c->y2), m->y2), a->x2 - a->x1 + 1};
    if (b.x0 > b.x1 || b.y0 > b.y1)
        return;
    b.p += (ptrdiff_t)(b.y0 - a->y1) * b.w + (b.x0 - a->x1);
    const look *k = &o->now;
    const int gap = k->d[0] ? S(16) : 0, w = long_(o->big, k->a) + gap + long_(o->big, k->d), x = (o->W - w) / 2, y = S(698) + k->dy;
    free_letters(o, &b, x, y, k->a, k->c);
    if (k->d[0])
        free_letters(o, &b, x + long_(o->big, k->a) + gap, y, k->d, k->c2);
}
lv_obj_t *race_create(lv_obj_t *parent, int w, int h, float s) {
    LV_FONT_DECLARE(fr0g_tbi_46); LV_FONT_DECLARE(fr0g_tbi_30);
    lv_obj_t *q = lv_obj_class_create_obj(&race_class, parent);
    if (!q)
        return NULL;
    lv_obj_class_init_obj(q);
    race_t *o = (race_t *)q;
    o->W = w, o->H = h, o->s = s;
    o->big = s >= 1.25f ? &fr0g_tbi_46 : &fr0g_tbi_30;
    lv_obj_remove_style_all(q);
    lv_obj_clear_flag(q, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(q, LV_OBJ_FLAG_FLOATING);
    lv_obj_set_size(q, w, h), lv_obj_set_pos(q, 0, 0);
    o->box = (lv_area_t){w / 2 - S(200), S(662), w / 2 + S(200), S(712)};
    lv_obj_add_event_cb(q, draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_flag(q, LV_OBJ_FLAG_HIDDEN);
    return q;
}
static void delta_text(char *t, size_t n, int32_t d) {
    const uint32_t a = (uint32_t)(d < 0 ? -d : d);
    snprintf(t, n, "%c%u.%02u", d < 0 ? '-' : '+', (unsigned)(a / 1000), (unsigned)(a % 1000 / 10));
}
static uint32_t good_bad(const rc_event *e) { return e->purple || e->best ? C_PUR : e->known ? e->delta <= 0 ? C_GRN : C_RED : INK; }
bool fr0g_race_board(void) { return false; }   // the best laps are in the menu, the last and the best one in the side bar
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
    char n[16], v[24], d[12];
    time_text(v, sizeof v, e->split, e->what == RE_LAP ? 3 : 2);
    if (e->what == RE_START)
        fr0g_log_c(ms, "START", "", lv_color_hex(C_GRN));
    else if (e->what == RE_UNDO)
        fr0g_log_c(ms, "START", "TAKEN BACK", lv_color_hex(C_YEL));
    else if (e->what == RE_MISSED)
        snprintf(n, sizeof n, "CP %d", e->k), fr0g_log_c(ms, n, "MISSED", lv_color_hex(C_RED));
    else if (e->what == RE_COURSE)
        snprintf(n, sizeof n, "NEW CP %d", e->k), fr0g_log_c(ms, n, v, lv_color_hex(C_CYA));
    else if (e->what == RE_LAP)
        snprintf(n, sizeof n, "LAP %d", e->k), fr0g_log_c(ms, n, v, lv_color_hex(good_bad(e)));
    else if (e->what == RE_SPLIT) {
        if (e->known)
            delta_text(d, sizeof d, e->delta), snprintf(v, sizeof v, "%s", d);
        snprintf(n, sizeof n, "CP %d", e->k), fr0g_log_c(ms, n, v, lv_color_hex(good_bad(e)));
    }
}
bool fr0g_race_bar(uint32_t ms, bool armed, fr0g_race_bar_t *b) {
    memset(b, 0, sizeof *b);
    if (!fr0g_racing() || !loaded)
        return false;
    take(ms);
    const rc_event *e = &r.ev;
    const bool lap_now = e->what == RE_LAP && ev_n && ms - ev_ms < 1500;   // the lap's own time stands still for a moment, then the next one is running
    b->clock = lap_now ? e->split : r.state == RC_RUN && armed ? rc_lap_ms(&r, ar_now_us()) : r.last_lap;
    b->ink = lap_now ? good_bad(e) : INK;
    b->run = r.state == RC_RUN && armed;
    if (r.state == RC_RUN)
        r.learning ? snprintf(b->head, sizeof b->head, "NEW COURSE") : r.laps ? snprintf(b->head, sizeof b->head, "LAP %d/%d", r.lap + 1, r.laps) : snprintf(b->head, sizeof b->head, "LAP %d", r.lap + 1);
    else
        snprintf(b->head, sizeof b->head, r.state == RC_END ? "FINISHED" : "RACE");
    static const char *const L[4] = {"NEXT", "SPLIT", "LAST", "BEST"};
    for (int i = 0; i < 4; i++)
        snprintf(b->l[i], sizeof b->l[i], "%s", L[i]), snprintf(b->v[i], sizeof b->v[i], "-"), b->c[i] = INK;
    if (r.state != RC_RUN)
        snprintf(b->v[0], sizeof b->v[0], "START %d", RC_START), b->c[0] = C_YEL;
    else if (r.learning)
        snprintf(b->v[0], sizeof b->v[0], "ANY / %d", RC_FINISH), b->c[0] = C_CYA;
    else if (r.next > r.c.n)
        snprintf(b->v[0], sizeof b->v[0], "FINISH %d", r.c.end);
    else
        snprintf(b->v[0], sizeof b->v[0], "CP %d OF %d", r.next, r.c.n);
    static int32_t delta;
    static uint32_t dc, of;
    if (of != ev_seq && (e->what == RE_SPLIT || e->what == RE_LAP) && e->known)
        delta = e->delta, dc = good_bad(e), of = ev_seq;
    if (of)
        delta_text(b->v[1], sizeof b->v[1], delta), b->c[1] = dc;
    if (r.last_lap)
        time_text(b->v[2], sizeof b->v[2], r.last_lap, 2);
    if (r.c.top[0].ms)
        time_text(b->v[3], sizeof b->v[3], r.c.top[0].ms, 2), b->c[3] = C_PUR;
    return true;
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
    look k;
    memset(&k, 0, sizeof k);
    static const uint32_t STAY[3] = {1500, 2500, 4000};
    const rc_event *e = &r.ev;
    const uint32_t age = ev_n ? ms - ev_ms : 1000000, stay = e->what == RE_LAP ? 4000 : e->what == RE_START ? 1000 : STAY[fr0g_menu_v(MN_POPUP) % 3];
    if (age < stay && (armed || e->what == RE_LAP)) {
        if (e->what == RE_START)
            snprintf(k.a, sizeof k.a, "GO"), k.c = C_GRN;
        else if (e->what == RE_MISSED)
            snprintf(k.a, sizeof k.a, "MISSED %d", e->k), k.c = C_RED;
        else if (e->what == RE_SPLIT || e->what == RE_COURSE || e->what == RE_LAP) {
            time_text(k.a, sizeof k.a, e->split, e->what == RE_LAP ? 3 : 2), k.c = e->best ? C_PUR : INK;
            if (e->known)
                delta_text(k.d, sizeof k.d, e->delta), k.c2 = good_bad(e);
        }
        const float x = (float)age / 120;   // up from below in a tenth of a second
        k.dy = x < 1 ? (int)((1 - x) * (1 - x) * S(14)) : 0;
    }
    if (memcmp(&k, &o->now, sizeof k)) {
        o->now = k;
        lv_obj_invalidate_area(q, &o->box);
    }
    memset(covers, 0, sizeof covers);
    if (k.a[0]) {
        const float z = 1280.0f / (float)o->W;
        covers[0][0] = (int16_t)((float)o->box.x1 * z), covers[0][1] = (int16_t)((float)o->box.y1 * z), covers[0][2] = (int16_t)((float)o->box.x2 * z), covers[0][3] = (int16_t)((float)o->box.y2 * z);
    }
}
