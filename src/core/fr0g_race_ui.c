/* 12.1. The Apex side columns own the race state. Only the just-earned
 * split or finish time is drawn in the camera area. */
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
#include <stdatomic.h>
static atomic_bool loaded;
static float file_metres;
static float gate_metres(void) {
    switch (fr0g_menu_v(MN_GATE)) {
    case 0: return 0;
    case 1: return 1.f;
    case 2: return 1.5f;
    case 3: return file_metres > 0 ? file_metres : -1;
    default: return -1;
    }
}
static uint64_t down_at;   // disarmed since; 0 = in the air
bool fr0g_racing(void) { return fr0g_menu_mode() == MODE_RACE; }
static rc_course to_save[RC_TRACKS];
static atomic_bool saving;
static void *save_run(void *a) {
    (void)a;
    if (!rc_save(to_save, RACE_FILE)) {
        pthread_mutex_lock(&mx);
        R.now.dirty = true;
        pthread_mutex_unlock(&mx);
    }
    saving = false;
    return NULL;
}
static void *load_run(void *a) {
    (void)a;
    rc_race t;
    memset(&t, 0, sizeof t);
    const bool ok = rc_load(&t, RACE_FILE);
    // Optional second plane. A malformed opt-in must never silently allow a one-sheet start.
    t.confirm_m = rc_setback(AR_DIR "/start_gate.txt");
    pthread_mutex_lock(&mx);
    if (ok)
        memcpy(R.now.c, t.now.c, sizeof R.now.c);
    rc_reset(&R);
    file_metres=t.confirm_m;
    R.confirm_m=gate_metres();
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
void fr0g_race_step(uint64_t now, bool armed, const char *quad, bool fresh) {
    static bool asked;
    static uint32_t wiped, told;
    if (!asked)
        down_at = now, asked = thread(load_run);
    if (!loaded)
        return;
    pthread_mutex_lock(&mx);
    if (wiped != fr0g_menu_wipe())
        wiped = fr0g_menu_wipe(), rc_forget(&R);
    if (down_at && R.confirm_m != gate_metres()) {
        rc_drop_views(&R);
        R.confirm_m = gate_metres();
    }
    snprintf(R.quad, sizeof R.quad, "%s", quad && quad[0] ? quad : "?");
    if (armed && down_at)   // up again: nothing is running, a race begins at the start
        rc_reset(&R), down_at = 0;
    else if (!armed && !down_at)   // disarmed in the middle of one: that one is over
        rc_cancel(&R, now), down_at = now;
    if (!fresh) rc_drop_views(&R);
    if (!down_at)
        rc_step(&R, now);
    const rc_event e = R.ev;
    static uint64_t retry;
    const bool save = R.now.dirty && !saving && now>=retry;
    if (save) retry=now+2000000;
    if (save)
        memcpy(to_save, R.now.c, sizeof to_save), R.now.dirty = false, saving = true;
    pthread_mutex_unlock(&mx);
    if (save && !thread(save_run)) {
        pthread_mutex_lock(&mx);
        saving=false; R.now.dirty=true;
        pthread_mutex_unlock(&mx);
    }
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
    static const char *const OURS[] = {"START", "FINISH", "TOAD HOLE", "JEDDA", "WIDOWMAKER", "SWAMP GATE", "CROAK CORNER", "LILY PAD"};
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
bool fr0g_race_flown(void) {
    if (!fr0g_racing()) return false;
    pthread_mutex_lock(&mx); bool any=R.now.lap>0; pthread_mutex_unlock(&mx);
    return any;
}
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
typedef struct { char a[24]; uint32_t c; } look;
typedef struct {
    lv_obj_t base;
    int W, H;
    float s;
    look now;
    const lv_font_t *big;
    lv_area_t box;
} race_t;
static const lv_obj_class_t race_class = {.base_class = &lv_obj_class, .instance_size = sizeof(race_t)};
static atomic_bool showing;
#define S(v) ((int)lrintf((v) * o->s))
static void free_letters(const race_t *o, const brush *b, int x, int y, const char *t, uint32_t c) {   // no plate: a thin black edge round every letter
    const int e = 1;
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
    free_letters(o, &b, (o->W-long_(o->big,k->a))/2, o->H-S(15), k->a, k->c);
}
lv_obj_t *race_create(lv_obj_t *parent, int w, int h, float s) {
    LV_FONT_DECLARE(fr0g_tbi_20); LV_FONT_DECLARE(fr0g_tbi_30);
    lv_obj_t *q = lv_obj_class_create_obj(&race_class, parent);
    if (!q)
        return NULL;
    lv_obj_class_init_obj(q);
    race_t *o = (race_t *)q;
    o->W = w, o->H = h, o->s = s;
    o->big = s >= 1.25f ? &fr0g_tbi_30 : &fr0g_tbi_20;
    lv_obj_remove_style_all(q);
    lv_obj_clear_flag(q, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(q, LV_OBJ_FLAG_FLOATING);
    o->box = (lv_area_t){w/2-S(82),h-S(42),w/2+S(82)-1,h-S(8)-1};
    lv_obj_set_size(q,lv_area_get_width(&o->box),lv_area_get_height(&o->box));
    lv_obj_set_pos(q,o->box.x1,o->box.y1);
    lv_obj_add_event_cb(q, draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_flag(q, LV_OBJ_FLAG_HIDDEN);
    return q;
}
static void delta_text(char *t, size_t n, int32_t d) {
    const uint32_t a = (uint32_t)(d < 0 ? -d : d);
    snprintf(t, n, "%c%u.%02u", d < 0 ? '-' : '+', (unsigned)(a / 1000), (unsigned)(a % 1000 / 10));
}
static uint32_t good_bad(const rc_event *e) { return e->purple || e->best ? C_PUR : e->known ? e->delta <= 0 ? C_GRN : C_RED : INK; }
bool fr0g_race_board(void) { return false; }
int fr0g_race_covers(int16_t b[2][4]) {
    memset(b,0,2*4*sizeof(int16_t));
    if (!showing) return 0;
    b[0][0]=558; b[0][1]=678; b[0][2]=722; b[0][3]=712;
    return 1;
}
static rc_race r;             // as it is now, for the HUD's thread
static uint32_t ev_seq, ev_ms;
static void take(uint32_t ms) {   // what has happened since the last picture: into the log
    pthread_mutex_lock(&mx);
    r = R;
    pthread_mutex_unlock(&mx);
    const rc_event *e = &r.ev;
    if (e->seq == ev_seq)
        return;
    ev_seq = e->seq, ev_ms = ms;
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
    const int ahead=armed ? rc_ahead(&r,ar_now_us(),NULL) : -1;
    bool witness=false;
    if (!on && r.confirm_m>0 && ahead==RC_START)
        for(int i=0;i<4;i++)
            if(r.t[i].id==RC_CONFIRM && r.t[i].n>=2 && r.t[i].at+200000>=ar_now_us())
                witness=true;
    const char *head = on ? "RACING" : r.confirm_m<0 ? "CHECK 88" :
                       ahead==RC_START ? (r.confirm_m>0 ? (witness?"READY 88":"NEED 88") : "READY") :
                       o->state==RC_WAIT ? "FINISHED" : r.confirm_m>0 ? "RACE 88" : "RACE EST";
    snprintf(b->head,sizeof b->head,"%s",head);
    static const char *const L[4] = {"NEXT", "SPLIT", "LAST", "BEST"};
    for (int i = 0; i < 4; i++)
        snprintf(b->l[i], sizeof b->l[i], "%s", L[i]), snprintf(b->v[i], sizeof b->v[i], "-"), b->c[i] = INK;
    const int next = ahead>=0 ? ahead : rc_next(&r), at = rc_shown(&r);
    char q[14];
    snprintf(b->v[0], sizeof b->v[0], "%s", next ? name_of(next, q) : "ANY GATE"), b->c[0] = on ? C_CYA : C_YEL;
    if (on && o->n && (e->what == RE_SPLIT || e->what == RE_UNDO)) {
        if (e->what == RE_SPLIT && e->known) {
            delta_text(b->v[1],sizeof b->v[1],e->delta);
            b->c[1]=good_bad(e);
        } else time_text(b->v[1],sizeof b->v[1],o->split[o->n-1],2);
    } else if (e->what == RE_LAP && e->known)
        delta_text(b->v[1], sizeof b->v[1], e->delta), b->c[1] = good_bad(e);
    if (o->last_lap)
        time_text(b->v[2], sizeof b->v[2], o->last_lap, 2);
    if (at >= 0 && o->c[at].top[0].ms)
        time_text(b->v[3], sizeof b->v[3], o->c[at].top[0].ms, 2), b->c[3] = C_PUR;
    return true;
}
void race_draw(lv_obj_t *q, uint32_t ms, bool armed, bool hide) {
    race_t *o=(race_t *)q;
    if (!o) return;
    look k={0};
    if (fr0g_racing() && loaded) {
        take(ms);
        const rc_event *e=&r.ev;
        const uint32_t duration[]={800,1200,2000};
        const unsigned option=(unsigned)fr0g_menu_v(MN_POPUP);
        const bool split=e->what==RE_SPLIT && armed && r.now.state==RC_RUN;
        const bool finish=e->what==RE_LAP && r.now.state==RC_WAIT;
        if (!hide && !fr0g_menu_open() && e->seq && (split || finish) &&
            ms-ev_ms<duration[option<3?option:1]) {
            time_text(k.a,sizeof k.a,e->split,finish?3:2);
            k.c=INK;   // consistent contrast over video; Apex carries the colour
        }
    }
    if (o->now.c!=k.c || strcmp(k.a,o->now.a)) {
        o->now=k;
        if (k.a[0]) lv_obj_clear_flag(q,LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(q,LV_OBJ_FLAG_HIDDEN);
        lv_obj_invalidate(q);
    }
    showing=k.a[0]!=0;
}
