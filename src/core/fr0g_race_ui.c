/*
 * Race mode's screen. One object draws all of it, in plain C into the picture LVGL is putting together, the way the crosshair does: plates are filled rows, and letters go through a table of
 * 256 ready mixed colours. Only the rectangles that changed are drawn again; the clock's digits are the only ones that change all the time.
 * 13.0: a thin red line round the sheet that counts next, with its name. A clock at the bottom while a race is on, and at the left one line for every part of it: a part's time stops at the
 * gate, and the next one starts running under it. A frame flies past him at every gate. No plates behind any of it. After landing: the race report (fr0g_circuit.inc).
 * 13.1: for a few seconds after the start, and with the report, where the code is. At the top of the picture, so that recordings carry it. 13.2: and a third line, to tell your agent.
 */
#include "fr0g_race_ui.h"

#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "ar/ar_race.h"
#include "ar/ar_steady.h"
#include "ar/ar_share.h"
#include "driver/beep.h"
#include "fr0g_ar_show.h"
#include "fr0g_hud_int.h"
#include "fr0g_menu.h"
#include "fr0g_note.h"
#include "fr0g_report.h"

// ---------------------------------------------------------------- the clock
#ifndef RACE_FILE
#define RACE_FILE AR_DIR "/tracks.txt"   // 11.6: up to 11.5 one course in race.txt, timed by the nearest moment and not by going through: those times cannot be compared
#endif
static rc_race R;
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static atomic_bool loaded;
static rr_store reports;   // the last run that was flown to the end: for after landing
static uint64_t down_at;   // disarmed since; 0 = in the air
bool fr0g_racing(void) { return fr0g_menu_mode() == MODE_RACE; }
static rc_course to_save[RC_TRACKS];
static atomic_bool saving;
static void *save_run(void *a) {
    (void)a;
    if (!rc_save(to_save, RACE_FILE)) {   // a busy or full card: it is tried again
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
// where the sheets in view are, each followed by the same filter that holds the monsters still
typedef struct {
    int id;
    uint64_t since, read;   // in view since, and last really read
    int n;
    ar_steady at;
    ar_lens lens;
    float unit;
} aim_t;
static aim_t aims[3] = {{.id = -1}, {.id = -1}, {.id = -1}};
void fr0g_race_aim(int id, const ar_se3 *pose, uint64_t t, bool read, const ar_lens *lens, float unit) {
    if (!loaded || id < 0)
        return;
    static const float MIDDLE[3];
    pthread_mutex_lock(&mx);
    aim_t *a = NULL, *old = &aims[0];
    for (int i = 0; i < 3; i++) {
        if (aims[i].id == id)
            a = &aims[i];
        if (aims[i].read < old->read)
            old = &aims[i];
    }
    if (!a || t > a->read + 600000) {   // new, or back again
        if (!read) {
            pthread_mutex_unlock(&mx);
            return;
        }
        a = a ? a : old;
        memset(a, 0, sizeof *a);
        a->id = id, a->since = t;
    }
    if (read)
        a->read = t, a->n++;
    a->lens = *lens, a->unit = unit;
    ar_steady_step(&a->at, pose, t, MIDDLE);
    pthread_mutex_unlock(&mx);
}
void fr0g_race_step(uint64_t now, bool armed, const char *quad) {
    static bool asked;
    static uint32_t wiped, told, told_miss;
    static uint64_t again;
    if (!asked)
        down_at = now, asked = thread(load_run);
    if (!loaded)
        return;
    pthread_mutex_lock(&mx);
    if (wiped != fr0g_menu_wipe())
        wiped = fr0g_menu_wipe(), rc_forget(&R), memset(&reports, 0, sizeof reports);
    snprintf(R.quad, sizeof R.quad, "%s", quad && quad[0] ? quad : "?");
    if (armed && down_at)   // up again: nothing is running, a race begins at the start
        rc_reset(&R), down_at = 0;
    else if (!armed && !down_at)   // disarmed in the middle of one: that one is over
        rc_cancel(&R, now), down_at = now;
    if (!down_at)
        rc_step(&R, now);
    rr_update(&reports, &R, armed);
    const rc_event e = R.ev;
    const rc_near f = R.miss;
    const bool save = R.now.dirty && !saving && now >= again;
    if (save)
        again = now + 1500000;
    if (save)
        memcpy(to_save, R.now.c, sizeof to_save), R.now.dirty = false, saving = true;
    pthread_mutex_unlock(&mx);
    if (save && !thread(save_run)) {
        pthread_mutex_lock(&mx);
        R.now.dirty = true;
        saving = false;
        pthread_mutex_unlock(&mx);
    }
    if (f.seq != told_miss) {   // why a gate did nothing: he sees only that it didn't
        told_miss = f.seq;
        static const char *const Y[] = {"", "lost from sight too far in front of it", "went by too far to the side", "never flown through"};
        fr0g_note(AR_DIR "/race_log.txt", "not counted (sheet %d): %s. Nearest %.1f m, last seen %.1f m in front of it, %.1f m to the side\n", f.id, Y[f.why], (double)f.close, (double)f.last, (double)f.side);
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
    for (; n[k] && k < 13; k++)
        given[id][k] = n[k] >= 'a' && n[k] <= 'z' ? (char)(n[k] - 32) : n[k];
    given[id][k] = 0;
}
// What each gate is called. To change one: here, or without a new build with "name <sheet> <words>" in the room file on the card
static const char *const GATES[] = {
    "START",           // 80
    "FINISH",          // 81
    "OPS",             // 82: a guess, from the order he flew them in
    "JEDDA'S WATCH",   // 83
    "GATE 84",         // 84: not hanging
    "GATE 85",         // 85: not hanging
    "ROCK BOTTOM",     // 86: a guess
    "QUARK'S",         // 87: a guess
};
static const char *name_of(int id, char t[14]) {
    static const char *const BEFORE[] = {"TOAD HOLE", "DEAD DROP", "JEDDA", "WIDOWMAKER", "SWAMP GATE", "CROAK CORNER", "LILY PAD"};   // names we made up for the room file on his card: ours are newer
    bool his = id >= 0 && id < RACE_NAMES && given[id][0];
    for (size_t i = 0; i < sizeof BEFORE / sizeof *BEFORE && his; i++)
        his = strcmp(given[id], BEFORE[i]) != 0;
    if (his)
        return given[id];
    if (id >= RC_START && id < RC_START + (int)(sizeof GATES / sizeof *GATES))
        return GATES[id - RC_START];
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
    if (!fr0g_racing())
        return false;
    pthread_mutex_lock(&mx);
    const bool any = reports.last.valid || R.now.lap > 0;
    pthread_mutex_unlock(&mx);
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
static void delta_text(char *t, size_t n, int32_t d) {
    const uint32_t a = (uint32_t)(d < 0 ? -d : d);
    snprintf(t, n, "%c%u.%02u", d < 0 ? '-' : '+', (unsigned)(a / 1000), (unsigned)(a % 1000 / 10));
}
static uint32_t good_bad(const rc_event *e) { return e->purple || e->best ? C_PUR : e->known ? e->delta <= 0 ? C_GRN : C_RED : INK; }

// ---------------------------------------------------------------- as it is now, for the HUD's thread. Only what is drawn: the tracks and the looks at the sheets stay where they are
#define REPORT_MS 12000
typedef struct {
    rc_state state;
    rc_event ev;
    uint32_t seen_ms;   // when we heard of it
    int n, id[RC_CPS + 1], next;
    uint32_t split[RC_CPS + 1], leg[RC_CPS + 1], last, best;
    uint64_t lap_at, part_at;
    rc_time top[RC_TOP];   // of the track that was just finished
    int gate;              // the sheet that counts next and is in view. -1 = none
    aim_t aim;
    bool down;
    uint64_t down_at;
    rr_result report;
} view;
static view V;
static uint32_t ev_seq, ev_ms, ev_n, start_ms;
static bool started;
static uint64_t gate_since;   // the line round the gate began then
static void take(uint32_t ms, uint64_t now) {
    pthread_mutex_lock(&mx);
    const rc_now *o = &R.now;
    V.state = o->state, V.ev = R.ev, V.n = o->n, V.last = o->last_lap, V.lap_at = o->lap_at, V.part_at = o->part_at;
    memcpy(V.id, o->id, sizeof V.id), memcpy(V.split, o->split, sizeof V.split), memcpy(V.leg, o->leg, sizeof V.leg);
    V.next = rc_next(&R);
    const int at = rc_shown(&R);
    V.best = at >= 0 ? o->c[at].top[0].ms : 0;
    if (V.ev.what == RE_LAP && V.ev.seq != ev_seq)
        memcpy(V.top, o->c[V.ev.track].top, sizeof V.top);
    const int was = V.gate;
    float near_ = 1e9f;
    V.gate = -1;
    for (int i = 0; i < 3 && !down_at; i++) {
        const aim_t *a = &aims[i];
        if (a->id < 0 || a->n < 4 || !a->at.on || now > a->read + 250000 || now > a->at.t + 120000 || !rc_wanted(&R, a->id, now))
            continue;
        const float d = a->at.x[2] - (a->id == was ? .3f : 0);   // the log of how far off; the one that has the line keeps it until another is clearly nearer
        if (d < near_)
            near_ = d, V.gate = a->id, V.aim = *a;
    }
    V.down = down_at != 0, V.down_at = down_at;
    if (down_at)
        V.report = reports.last;
    pthread_mutex_unlock(&mx);
    if (V.gate != was)
        gate_since = now;
    const rc_event *e = &V.ev;
    if (e->seq == ev_seq)
        return;
    ev_seq = e->seq, ev_ms = ms, ev_n++;
    char v[24], q[14];
    const char *who = name_of(e->id, q);
    time_text(v, sizeof v, e->split, e->what == RE_LAP ? 3 : 2);
    if (e->what == RE_START)
        start_ms = ms, started = true, fr0g_log_c(ms, "START", "", lv_color_hex(C_GRN));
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
    const uint64_t now = ar_now_us();
    take(ms, now);
    const rc_event *e = &V.ev;
    const bool on = V.state == RC_RUN && armed;
    b->clock = on ? (uint32_t)((now > V.lap_at ? now - V.lap_at : 0) / 1000) : V.last;
    b->ink = on ? C_GRN : V.state == RC_WAIT ? good_bad(e) : FAINT;
    b->run = on;
    snprintf(b->head, sizeof b->head, on ? "RACING" : V.state == RC_WAIT ? "FINISHED" : "NOT RACING");
    static const char *const L[4] = {"NEXT", "SPLIT", "LAST", "BEST"};
    for (int i = 0; i < 4; i++)
        snprintf(b->l[i], sizeof b->l[i], "%s", L[i]), snprintf(b->v[i], sizeof b->v[i], "-"), b->c[i] = INK;
    char q[14];
    snprintf(b->v[0], sizeof b->v[0], "%s", V.next ? name_of(V.next, q) : "ANY GATE"), b->c[0] = on ? C_CYA : C_YEL;
    if (on && V.n && (e->what == RE_SPLIT || e->what == RE_UNDO)) {
        static int32_t delta;
        static uint32_t dc, of;
        if (e->what == RE_SPLIT && of != ev_seq)
            delta = e->known ? e->delta : 0, dc = e->known ? good_bad(e) : 0, of = ev_seq;
        if (dc)
            delta_text(b->v[1], sizeof b->v[1], delta), b->c[1] = dc;
        else
            time_text(b->v[1], sizeof b->v[1], V.split[V.n - 1], 2);
    } else if (e->what == RE_LAP && e->known)
        delta_text(b->v[1], sizeof b->v[1], e->delta), b->c[1] = good_bad(e);
    if (V.last)
        time_text(b->v[2], sizeof b->v[2], V.last, 2);
    if (V.best)
        time_text(b->v[3], sizeof b->v[3], V.best, 2), b->c[3] = C_PUR;
    return true;
}

// ---------------------------------------------------------------- what there is to see
// Of 1280 x 720. The picture is 160 to 1120
enum { CARD_W = 912, CARD_H = 574,                                                                 // the report
       CLK_Y = 700, CLK_W = 300, MSG_Y = 656, MSG_W = 620, FIN_W = 500, FIN_H = 122, FIN_Y = 590,  // at the bottom: the clock, the words over it, and the flag card in their place
       TWR_X = 172, TWR_Y = 96, TWR_ROW = 25, TWR_ROWS = 8, TWR_W = 292, T_NAME = 18, T_TIME = 220, T_DELTA = 229,   // at the left: a line for every part
       FLY_MS = 420, FLY_LAG = 90,
       CTA_Y = 4, CTA_H = 69, CTA_Y1 = 26, CTA_BAR = 30, CTA_Y2 = 49, CTA_Y3 = 69,   // three lines at the top, out of the way of the flying, and above the report
       CTA_STEP = 30, CTA_MESS = 5, CTA_URL = 18, CTA_ASK = 37, CTA_IN = 64, CTA_OUT = 150, CTA_END = 160 };   // in steps of CTA_STEP ms: when each line starts; all there at CTA_IN; leaves at CTA_OUT
static const char CTA_SAY[] = "ALL CODE FREE ON GITHUB", CTA_AT[] = "github.com/fr0gzero", CTA_TELL[] = "TELL YOUR AI AGENT TO ADD IT TO YOUR GOGGLE FIRMWARE";
typedef struct { char t[3][44]; uint32_t c[3]; int n, tick, dy; } message;   // tick: 1 = a tick in front of it, 2 = a small flag
typedef struct { char name[14], time[12], d[10]; uint32_t cn, ct, cd, dot; bool on, live; } row_t;
typedef struct { bool on; char way[60], time[14], d[14], what[20], last[20], row[RC_TOP][34]; uint32_t c, cd; int hit, dy; } board;
typedef struct { bool on; int x[4], y[4], part; char name[14]; int nx, ny, nw; } outline;   // on the screen's own numbers. part: how far it has been drawn round, of 1000
typedef struct {
    lv_obj_t base;
    int W, H;
    float s;
    message msg;
    char clock[12];
    row_t row[TWR_ROWS];
    int rows;
    board fin;
    int wave;
    outline out;
    int fly;             // the frame that flies past at a gate: how old, ms. -1 = none
    uint32_t fly_c;
    int cta;             // where the code is: how old, in steps. -1 = not there
    bool report;
    rr_result result;
    const lv_font_t *small, *text, *bold, *label, *digit, *headline, *hero;   // for the report
    const lv_font_t *f_clk, *f_msg, *f_time, *f_name, *f_tag;
    lv_area_t box, box_msg, box_clk, box_fin, box_flag, box_cta;
} race_t;
static const lv_obj_class_t race_class = {.base_class = &lv_obj_class, .instance_size = sizeof(race_t)};
static int16_t covers[RACE_COVERS][4];
static atomic_bool report_up;
#define S(v) ((int)lrintf((float)(v) * o->s))
#include "fr0g_circuit.inc"
static bool meets(const brush *b, const lv_area_t *r) { return b->x0 <= r->x2 && b->x1 >= r->x1 && b->y0 <= r->y2 && b->y1 >= r->y1; }
static void tick(const brush *b, int x, int y, int h, uint32_t c) {   // h high; about as wide
    for (int edge = 1; edge >= 0; edge--) {
        const int t = LV_MAX(2, h / 4), e = edge;
        const uint32_t k = edge ? DEEP : c;
        for (int i = 0; i < h / 3; i++)
            block_px(b, x + i - e, y + h - h / 3 - t + i - e, 1 + 2 * e, t + 1 + 2 * e, k);
        for (int i = 0; i < h * 2 / 3; i++)
            block_px(b, x + h / 3 + i - e, y + h - t - 1 - i - e, 1 + 2 * e, t + 1 + 2 * e, k);
    }
}
static void flag(const brush *b, int x, int y, int w, int h, int wave) {   // black and white, moving in the wind
    enum { NX = 6, NY = 4 };
    const int cw = w / NX, ch = h / NY;
    for (int i = 0; i < NX; i++) {
        const int d = (int)lrintf(sinf((float)i * .9f - (float)wave * .785f) * (float)ch * .3f * (float)(i + 1) / NX);
        for (int j = 0; j < NY; j++)
            block_px(b, x + i * cw, y + j * ch + d, cw, ch, (i + j) & 1 ? 0x101010 : 0xFFFFFF);
    }
}
static int msg_w(const race_t *o, const message *k) {
    int w = k->tick ? tall(o->f_msg) * (k->tick == 2 ? 2 : 1) + S(10) : 0;
    for (int i = 0; i < k->n; i++)
        w += long_(o->f_msg, k->t[i]) + (i ? S(14) : 0);
    return w;
}
static void draw_msg(const race_t *o, const brush *b) {
    const message *k = &o->msg;
    const int y = S(MSG_Y) + k->dy, h = tall(o->f_msg);
    int x = (o->W - msg_w(o, k)) / 2;
    if (k->tick == 1)
        tick(b, x, y - h, h, k->c[0]), x += h + S(10);
    else if (k->tick == 2)
        flag(b, x, y - h, h * 2, h, 0), x += h * 2 + S(10);
    for (int i = 0; i < k->n; i++)
        words(b, o->f_msg, x, y, k->t[i], k->c[i]), x += long_(o->f_msg, k->t[i]) + S(14);
}
static int clock_x(const race_t *o, int *lead) {   // where the light is, and how far from it the digits begin
    *lead = tall(o->f_clk) / 2 + S(10) + long_(o->f_time, "T+") + S(8);
    return (o->W - *lead - long_(o->f_clk, "0:00.00")) / 2;
}
static void draw_clock(const race_t *o, const brush *b) {   // a red light and T+: the race is on
    int lead;
    const int d = tall(o->f_clk), y = S(CLK_Y), r = d / 4;
    int x = clock_x(o, &lead);
    roundel(b, x + r, y - d / 2, r + 1, DEEP), roundel(b, x + r, y - d / 2, r, C_RED), x += d / 2 + S(10);
    words(b, o->f_time, x, y, "T+", INK), x += long_(o->f_time, "T+") + S(8);
    words(b, o->f_clk, x, y, o->clock, C_GRN);
}
static lv_area_t row_box(const race_t *o, int i) { return (lv_area_t){S(TWR_X) - 2, S(TWR_Y + i * TWR_ROW) - 2, S(TWR_X + TWR_W), S(TWR_Y + (i + 1) * TWR_ROW) + 1}; }
static void draw_row(const race_t *o, const brush *b, int i) {
    const row_t *k = &o->row[i];
    const int y0 = S(TWR_Y + i * TWR_ROW), h = S(TWR_ROW), y = y0 + (h + tall(o->f_time)) / 2, r = S(4), cx = S(TWR_X) + r + 1, cy = y0 + h / 2;
    if (i)
        block_px(b, cx - S(1), y0 - 1, S(2), h / 2, 0xB4BAC6);
    if (i + 1 < o->rows)
        block_px(b, cx - S(1), cy, S(2), h - h / 2 + 1, 0xB4BAC6);
    roundel(b, cx, cy, r + 1, DEEP), roundel(b, cx, cy, r, k->dot);
    if (k->live)
        roundel(b, cx, cy, r / 2, DEEP);
    words(b, o->f_name, S(TWR_X + T_NAME), y, k->name, k->cn);
    words(b, o->f_time, S(TWR_X + T_TIME) - long_(o->f_time, k->time), y, k->time, k->ct);
    if (k->d[0])
        words(b, o->label, S(TWR_X + T_DELTA), y, k->d, k->cd);
}
static void draw_board(const race_t *o, const brush *b) {
    const board *k = &o->fin;
    const int w = S(FIN_W), x = (o->W - w) / 2, y = S(FIN_Y) + k->dy;
    const int l = x + S(4), m = l + S(66), r = x + S(312);
    flag(b, l, y + S(10), S(54), S(38), o->wave);
    words(b, o->f_name, m, y + S(16), "FINISH LINE CROSSED", INK);
    words(b, o->f_clk, m, y + S(52), k->time, INK);
    words(b, o->f_time, l, y + S(82), k->what, k->c);
    if (k->d[0])
        words(b, o->f_time, l + long_(o->f_time, k->what) + S(12), y + S(82), k->d, k->cd);
    words(b, o->f_name, l, y + S(105), k->last, INK);
    words(b, o->f_name, r, y + S(16), k->way, C_CYA);
    for (int i = 0; i < RC_TOP; i++)
        words(b, o->f_name, r, y + S(36 + 18 * i), k->row[i], k->hit == i + 1 ? k->c : INK);
}
// a line of so many pixels, straight, hard edges, never outside the picture
static void line(const race_t *o, const brush *b, float x0, float y0, float x1, float y1, int t, uint32_t c) {
    const float dx = x1 - x0, dy = y1 - y0;
    const bool flat = fabsf(dx) >= fabsf(dy);
    const float n = flat ? fabsf(dx) : fabsf(dy);
    const int L = S(FR0G_AR_X0), Rr = S(FR0G_AR_X1);
    if (n < 1 || LV_MAX(x0, x1) + (float)t < (float)b->x0 || LV_MIN(x0, x1) - (float)t > (float)b->x1 || LV_MAX(y0, y1) + (float)t < (float)b->y0 || LV_MIN(y0, y1) - (float)t > (float)b->y1)
        return;
    const float lo = flat ? LV_MIN(x0, x1) : LV_MIN(y0, y1), k = flat ? dy / dx : dx / dy, from = flat ? x0 : y0, at = flat ? y0 : x0;
    const int a = LV_MAX((int)lrintf(lo), flat ? LV_MAX(b->x0, L) : b->y0), z = LV_MIN((int)lrintf(lo + n), flat ? LV_MIN(b->x1, Rr - 1) : b->y1);
    for (int i = a; i <= z; i++) {
        const int q = (int)lrintf(at + ((float)i - from) * k) - t / 2;
        if (flat)
            block_px(b, i, q, 1, t, c);
        else {
            const int s = LV_MAX(q, L), e = LV_MIN(q + t, Rr);
            block_px(b, s, i, e - s, 1, c);
        }
    }
}
static void draw_outline(const race_t *o, const brush *b) {
    const outline *k = &o->out;
    const int t = LV_MAX(2, S(3));
    int left = k->part * 4;   // round it from the top left corner, 1000 a side
    for (int i = 0; i < 4 && left > 0; i++, left -= 1000) {
        const int j = (i + 1) & 3;
        const float q = left >= 1000 ? 1 : (float)left / 1000;
        line(o, b, (float)k->x[i], (float)k->y[i], (float)k->x[i] + q * (float)(k->x[j] - k->x[i]), (float)k->y[i] + q * (float)(k->y[j] - k->y[i]), t, C_RED);
    }
    if (k->name[0])
        words(b, o->f_tag, k->nx, k->ny, k->name, INK);
}
static bool fly_frame(const race_t *o, int age, int which, lv_area_t *a) {   // where the frame is that he flies through
    const int t = age - which * FLY_LAG;
    if (age < 0 || t < 0 || t >= FLY_MS)
        return false;
    const float u = 1 - (float)t / FLY_MS, e = 1 - u * u * u;
    const int w = S(180 + 740 * e), h = S(120 + 520 * e);
    *a = (lv_area_t){(o->W - w) / 2, (o->H - h) / 2, (o->W - w) / 2 + w - 1, (o->H - h) / 2 + h - 1};
    return true;
}
// One line of it. A letter comes every step, looks like something else for `mess` steps and then is itself. gone: so many have left again, from the front. hl, hn: letters in another colour
static void decode(const brush *b, const lv_font_t *f, int x, int y, const char *t, int step, int mess, int gone, uint32_t c, int hl, int hn) {
    static const char ANY[] = "0123456789ACEFHKLNPRSTVXZ#<>/=+";
    for (int pass = 0; pass < 2; pass++) {   // every dark edge first, so that no letter's edge cuts into its neighbour
        int at = x;
        for (int i = 0; t[i]; i++) {
            const int w = wide(f, t[i]);
            if (i >= gone && i <= step && t[i] != ' ') {
                const bool raw = step < i + mess;
                const char q[2] = {raw ? ANY[(unsigned)(i * 7 + step * 11) % (sizeof ANY - 1)] : t[i], 0};
                const int gx = at + (w - wide(f, q[0])) / 2;
                if (pass)
                    letters(b, f, gx, y, q, raw || (i >= hl && i < hl + hn) ? C_GRN : c, DEEP);
                else
                    for (int u = -1; u <= 1; u++)
                        for (int v = -1; v <= 1; v++)
                            if (u || v)
                                letters(b, f, gx + u, y + v, q, DEEP, DEEP);
            }
            at += w;
        }
    }
}
// the cursor, after the letter it has just typed
static void cursor(const race_t *o, const brush *b, const lv_font_t *f, int x, int y, const char *t, int n, uint32_t c) {
    for (int i = 0; i <= n && t[i]; i++)
        x += wide(f, t[i]);
    const int h = tall(f), w = S(7);
    block_px(b, x + S(1), y - h - 1, w + 2, h + 2, DEEP), block_px(b, x + S(1) + 1, y - h, w, h, c);
}
// Where the code is, and what to tell your agent. The first line scrambles into place, the other two are typed; all leave together, from the front
static void draw_cta(const race_t *o, const brush *b) {
    const int k = o->cta, out = k > CTA_OUT ? k - CTA_OUT : 0;
    const int l1 = (int)sizeof CTA_SAY - 1, l2 = (int)sizeof CTA_AT - 1, l3 = (int)sizeof CTA_TELL - 1;
    const int n = k - CTA_URL, m = 2 * (k - CTA_ASK) + 1;   // the last letter there is of each: the third comes two a step
    const int x2 = (o->W - long_(o->digit, CTA_AT)) / 2, x3 = (o->W - long_(o->label, CTA_TELL)) / 2;
    decode(b, o->headline, (o->W - long_(o->headline, CTA_SAY)) / 2, S(CTA_Y1), CTA_SAY, k, CTA_MESS, l1 * out / 8, INK, 9, 4);   // FREE in green
    if (n < 0)
        return;
    decode(b, o->digit, x2, S(CTA_Y2), CTA_AT, n, 0, l2 * out / 8, C_CYA, 0, 0);
    if (k >= CTA_ASK)
        decode(b, o->label, x3, S(CTA_Y3), CTA_TELL, m, 0, l3 * out / 8, INK, 10, 8);   // AI AGENT in green
    if (out)
        return;
    const int half = long_(o->digit, CTA_AT) / 2 * LV_MIN(n + 1, l2) / l2, t = LV_MAX(2, S(2)), y = S(CTA_BAR);   // a thin line that opens from the middle while the address is typed
    block_px(b, o->W / 2 - half, y, 2 * half, t, C_GRN);
    if (n < l2 - 1)
        cursor(o, b, o->digit, x2, S(CTA_Y2), CTA_AT, n, C_CYA);
    else if (k >= CTA_ASK && m < l3 - 1)
        cursor(o, b, o->label, x3, S(CTA_Y3), CTA_TELL, m, C_GRN);
}
static void draw_words(const race_t *o, const brush *b) {
    if (o->cta >= 0 && meets(b, &o->box_cta))
        draw_cta(o, b);
    for (int i = 0; i < o->rows; i++) {
        const lv_area_t r = row_box(o, i);
        if (meets(b, &r))
            draw_row(o, b, i);
    }
    if (o->fin.on && meets(b, &o->box_fin))
        draw_board(o, b);
    if (o->msg.n && meets(b, &o->box_msg))
        draw_msg(o, b);
    if (o->clock[0] && meets(b, &o->box_clk))
        draw_clock(o, b);
}
static lv_area_t sheet_box(const outline *k) {
    lv_area_t a = {k->x[0], k->y[0], k->x[0], k->y[0]};
    for (int i = 1; i < 4; i++)
        a.x1 = LV_MIN(a.x1, k->x[i]), a.x2 = LV_MAX(a.x2, k->x[i]), a.y1 = LV_MIN(a.y1, k->y[i]), a.y2 = LV_MAX(a.y2, k->y[i]);
    return a;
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
    if (o->report) {
        if (o->cta >= 0 && meets(&b, &o->box_cta))
            draw_cta(o, &b);
        if (!meets(&b, &o->box))
            return;
        const int x = LV_MAX(b.x0, o->box.x1), y = LV_MAX(b.y0, o->box.y1);
        b.p += (ptrdiff_t)(y - b.y0) * b.w + (x - b.x0);
        b.x0 = x, b.y0 = y, b.x1 = LV_MIN(b.x1, o->box.x2), b.y1 = LV_MIN(b.y1, o->box.y2);
        draw_circuit(o, &b);
        return;
    }
    for (int i = 1; i >= 0; i--) {
        lv_area_t f;
        if (!fly_frame(o, o->fly, i, &f) || !meets(&b, &f))
            continue;
        const int t = S(i ? 2 : 4), w = lv_area_get_width(&f), h = lv_area_get_height(&f);
        block_px(&b, f.x1, f.y1, w, t, o->fly_c), block_px(&b, f.x1, f.y2 - t + 1, w, t, o->fly_c);
        block_px(&b, f.x1, f.y1, t, h, o->fly_c), block_px(&b, f.x2 - t + 1, f.y1, t, h, o->fly_c);
    }
    if (!o->out.on) {
        draw_words(o, &b);
        return;
    }
    // The sheet has the right of way: nothing is written on it or beside it, inside the line. The tracker has to read it to the last moment, and he passes it at the side, where the times are
    const lv_area_t h = sheet_box(&o->out);
    const lv_area_t part[4] = {{b.x0, b.y0, b.x1, h.y1 - 1}, {b.x0, h.y2 + 1, b.x1, b.y1}, {b.x0, LV_MAX(b.y0, h.y1), h.x1 - 1, LV_MIN(b.y1, h.y2)}, {h.x2 + 1, LV_MAX(b.y0, h.y1), b.x1, LV_MIN(b.y1, h.y2)}};
    for (int i = 0; i < 4; i++) {
        brush k = b;
        k.x0 = LV_MAX(b.x0, part[i].x1), k.y0 = LV_MAX(b.y0, part[i].y1), k.x1 = LV_MIN(b.x1, part[i].x2), k.y1 = LV_MIN(b.y1, part[i].y2);
        if (k.x0 > k.x1 || k.y0 > k.y1)
            continue;
        k.p += (ptrdiff_t)(k.y0 - b.y0) * b.w + (k.x0 - b.x0);
        draw_words(o, &k);
    }
    draw_outline(o, &b);
}
static lv_area_t area(const race_t *o, int x, int y, int w, int h) { return (lv_area_t){S(x), S(y), S(x + w) - 1, S(y + h) - 1}; }
lv_obj_t *race_create(lv_obj_t *parent, int w, int h, float s) {
    LV_FONT_DECLARE(fr0g_tb_11); LV_FONT_DECLARE(fr0g_tb_13); LV_FONT_DECLARE(fr0g_tb_16); LV_FONT_DECLARE(fr0g_tb_20); LV_FONT_DECLARE(fr0g_tbi_16); LV_FONT_DECLARE(fr0g_tbi_20); LV_FONT_DECLARE(fr0g_tbi_24);
    LV_FONT_DECLARE(fr0g_tbi_26); LV_FONT_DECLARE(fr0g_tbi_30); LV_FONT_DECLARE(fr0g_tbi_34); LV_FONT_DECLARE(fr0g_tbi_39); LV_FONT_DECLARE(fr0g_tbi_46); LV_FONT_DECLARE(fr0g_tbi_51); LV_FONT_DECLARE(fr0g_tbi_69);
    lv_obj_t *q = lv_obj_class_create_obj(&race_class, parent);
    if (!q)
        return NULL;
    lv_obj_class_init_obj(q);
    race_t *o = (race_t *)q;
    o->W = w, o->H = h, o->s = s, o->fly = -1, o->cta = -1;
    const bool hd = s >= 1.25f;
    o->small = hd ? &fr0g_tb_16 : &fr0g_tb_11, o->text = hd ? &fr0g_tb_20 : &fr0g_tb_13, o->bold = hd ? &fr0g_tbi_24 : &fr0g_tb_16, o->label = hd ? &fr0g_tbi_24 : &fr0g_tbi_16;
    o->digit = hd ? &fr0g_tbi_30 : &fr0g_tbi_20, o->headline = hd ? &fr0g_tbi_39 : &fr0g_tbi_26, o->hero = hd ? &fr0g_tbi_69 : &fr0g_tbi_46;
    o->f_clk = hd ? &fr0g_tbi_51 : &fr0g_tbi_39, o->f_msg = hd ? &fr0g_tbi_34 : &fr0g_tbi_24, o->f_time = hd ? &fr0g_tbi_30 : &fr0g_tbi_20, o->f_name = o->text, o->f_tag = hd ? &fr0g_tbi_30 : &fr0g_tbi_20;
    lv_obj_remove_style_all(q);
    lv_obj_clear_flag(q, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(q, LV_OBJ_FLAG_FLOATING);
    lv_obj_set_size(q, w, h), lv_obj_set_pos(q, 0, 0);
    o->box = area(o, (1280 - CARD_W) / 2, (720 - CARD_H) / 2, CARD_W, CARD_H);
    o->box_msg = area(o, (1280 - MSG_W) / 2, MSG_Y - 24, MSG_W, 24 + 14);
    o->box_clk = area(o, (1280 - CLK_W) / 2, CLK_Y - 34, CLK_W, 34 + 8);
    o->box_fin = area(o, (1280 - FIN_W) / 2 - 2, FIN_Y - 2, FIN_W + 4, FIN_H + 4);
    o->box_flag = area(o, (1280 - FIN_W) / 2, FIN_Y + 2, 64, 58);
    const int cw = LV_MAX(long_(o->label, CTA_TELL), LV_MAX(long_(o->headline, CTA_SAY), long_(o->digit, CTA_AT))) + S(24);   // as wide as its widest line
    o->box_cta = (lv_area_t){(w - cw) / 2, S(CTA_Y), (w - cw) / 2 + cw - 1, S(CTA_Y + CTA_H) - 1};
    lv_obj_add_event_cb(q, draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_flag(q, LV_OBJ_FLAG_HIDDEN);
    return q;
}
bool fr0g_race_board(void) { return fr0g_racing() && report_up; }
int fr0g_race_covers(int16_t b[RACE_COVERS][4]) {
    memcpy(b, covers, sizeof covers);
    return RACE_COVERS;
}
static int rise(const race_t *o, uint32_t age) {   // up from below in a tenth of a second
    const float x = (float)age / 120;
    return x < 1 ? (int)((1 - x) * (1 - x) * (float)S(12)) : 0;
}
static void say(message *m, const char *t, uint32_t c) {
    if (m->n < 3)
        snprintf(m->t[m->n], sizeof m->t[0], "%s", t), m->c[m->n++] = c;
}
// Round the sheet, as it hangs there, in the place where it will be when this is on the screen. Always outside the paper, and well clear of the print: the tracker reads the picture with our line in it
static void find_outline(const race_t *o, uint64_t now, int rows, outline *k) {
    if (V.gate < 0)
        return;
    ar_se3 p;
    const aim_t *a = &V.aim;
    if (!ar_steady_at(&a->at, now + 18000, &p) || p.t[2] < .12f * a->unit)
        return;
    const float h = .095f * a->unit;
    float x[4], y[4], u, v, size = 0;
    for (int pass = 0; pass < 2; pass++) {
        const float grow = pass ? fmaxf(1.62f, 1 + 24 / size) : 1;
        for (int i = 0; i < 4; i++) {
            const float X[3] = {(i == 0 || i == 3 ? -h : h) * grow, (i < 2 ? h : -h) * grow, 0};
            if (!ar_project(&a->lens, &p, X, &u, &v) || !(fabsf(u) < 2000 && fabsf(v) < 2000))
                return;
            x[i] = 2 * u + FR0G_AR_X0 + .5f, y[i] = 2 * v + .5f;
        }
        if (!pass) {
            for (int i = 0; i < 4; i++)
                size += hypotf(x[i] - x[(i + 1) & 3], y[i] - y[(i + 1) & 3]) / 8;
            if (size < 4)
                return;
        }
    }
    float top = y[0], low = y[0], mid = 0;
    for (int i = 0; i < 4; i++)
        k->x[i] = (int)lrintf(x[i] * o->s), k->y[i] = (int)lrintf(y[i] * o->s), top = fminf(top, y[i]), low = fmaxf(low, y[i]), mid += x[i] / 4;
    k->on = true;
    const uint64_t t = now - gate_since;
    k->part = t >= 300000 ? 1000 : (int)(t / 300);
    snprintf(k->name, sizeof k->name, "%s", V.gate == RC_START ? "START GATE" : name_of(V.gate, (char[14]){0}));
    k->nw = long_(o->f_tag, k->name);
    const int cap = tall(o->f_tag), L = S(FR0G_AR_X0 + 6), Rr = S(FR0G_AR_X1 - 6);
    k->nx = (int)lrintf(mid * o->s) - k->nw / 2, k->nx = LV_MAX(L, LV_MIN(k->nx, Rr - k->nw));
    k->ny = (int)lrintf(top * o->s) - S(8);
    if (k->ny - cap < S(10) || (rows && k->nx < S(TWR_X + TWR_W) && k->ny > S(TWR_Y) && k->ny - cap < S(TWR_Y + rows * TWR_ROW))
        || (o->cta >= 0 && k->ny - cap < o->box_cta.y2 && k->nx < o->box_cta.x2 && k->nx + k->nw > o->box_cta.x1))   // no room, or other words are there
        k->ny = (int)lrintf(low * o->s) + S(8) + cap;
    if (k->ny > S(620))   // it fills the picture: he knows where he is going
        k->name[0] = 0;
}
static void redo_outline(lv_obj_t *q, const race_t *o, const outline *k) {   // only along the line: not all of the picture inside it
    if (!k->on)
        return;
    const int t = S(3) + 1;
    const lv_area_t in = {S(FR0G_AR_X0), 0, S(FR0G_AR_X1) - 1, o->H - 1};
    lv_area_t a;
    for (int i = 0; i < 4; i++) {
        const int j = (i + 1) & 3, dx = k->x[j] - k->x[i], dy = k->y[j] - k->y[i], n = LV_MIN(LV_ABS(dx), LV_ABS(dy)) > 3 * t ? 4 : 1;
        for (int s = 0; s < n; s++) {
            const int xa = k->x[i] + dx * s / n, xb = k->x[i] + dx * (s + 1) / n, ya = k->y[i] + dy * s / n, yb = k->y[i] + dy * (s + 1) / n;
            const lv_area_t w = {LV_MIN(xa, xb) - t, LV_MIN(ya, yb) - t, LV_MAX(xa, xb) + t, LV_MAX(ya, yb) + t};
            if (_lv_area_intersect(&a, &w, &in))
                lv_obj_invalidate_area(q, &a);
        }
    }
    const lv_area_t hole = sheet_box(k), words_[5] = {{S(TWR_X) - 2, S(TWR_Y) - 2, S(TWR_X + TWR_W), S(TWR_Y + o->rows * TWR_ROW) + 1}, o->box_fin, o->box_msg, o->box_clk, o->box_cta};
    const bool there[5] = {o->rows > 0, o->fin.on, o->msg.n > 0, o->clock[0] != 0, o->cta >= 0};
    for (int i = 0; i < 5; i++)   // the words make way for the sheet
        if (there[i] && _lv_area_intersect(&a, &words_[i], &hole))
            lv_obj_invalidate_area(q, &a);
    if (k->name[0]) {
        const lv_area_t w = {k->nx - 2, k->ny - o->f_tag->line_height, k->nx + k->nw + 2, k->ny + S(6)};
        if (_lv_area_intersect(&a, &w, &in))
            lv_obj_invalidate_area(q, &a);
    }
}
static void redo_fly(lv_obj_t *q, const race_t *o, int age) {
    lv_area_t f;
    for (int i = 0; i < 2; i++) {
        if (!fly_frame(o, age, i, &f))
            continue;
        const int t = S(4);
        const lv_area_t w[4] = {{f.x1, f.y1, f.x2, f.y1 + t}, {f.x1, f.y2 - t, f.x2, f.y2}, {f.x1, f.y1, f.x1 + t, f.y2}, {f.x2 - t, f.y1, f.x2, f.y2}};
        for (int k = 0; k < 4; k++)
            lv_obj_invalidate_area(q, &w[k]);
    }
}
static int find_rows(row_t *w, uint64_t now, uint32_t age, bool racing) {   // one for every part flown, the running one under them. The newest eight
    row_t all[RC_CPS + 2];
    memset(all, 0, sizeof all);
    const int done = racing ? V.n : V.n + 1;
    int n = 0;
    char q[14];
    for (int i = 0; i < done && i <= RC_CPS; i++, n++) {
        row_t *k = &all[n];
        const uint32_t t = V.split[i] - (i ? V.split[i - 1] : 0);
        const bool fresh = i == done - 1 && age < 900 && (V.ev.what == RE_SPLIT || V.ev.what == RE_LAP);
        snprintf(k->name, sizeof k->name, "%s", name_of(i < V.n ? V.id[i + 1] : RC_FINISH, q));
        time_text(k->time, sizeof k->time, t, 3);
        const bool best = V.leg[i] && t < V.leg[i];
        if (V.leg[i])   // against the fastest he ever was from that gate to this one, whatever the rest of the track was
            delta_text(k->d, sizeof k->d, (int32_t)t - (int32_t)V.leg[i]);
        k->cd = best ? C_PUR : C_YEL, k->dot = best ? C_PUR : C_GRN, k->cn = INK, k->ct = fresh ? best ? C_PUR : C_CYA : INK, k->on = true;
    }
    if (racing) {
        row_t *k = &all[n++];
        if (V.gate >= 0)
            snprintf(k->name, sizeof k->name, "%s", name_of(V.gate, q));
        else
            snprintf(k->name, sizeof k->name, "SECTOR %d", V.n + 1);
        time_text(k->time, sizeof k->time, (uint32_t)((now > V.part_at ? now - V.part_at : 0) / 1000), 2);
        k->cn = k->ct = C_GRN, k->dot = C_RED, k->on = k->live = true;
    }
    const int skip = n > TWR_ROWS ? n - TWR_ROWS : 0;
    memcpy(w, all + skip, sizeof *w * (size_t)(n - skip));
    return n - skip;
}
void race_draw(lv_obj_t *q, uint32_t ms, bool armed, bool hide) {
    race_t *o = (race_t *)q;
    if (!o)
        return;
    const bool on = fr0g_racing() && loaded && !hide && !fr0g_menu_open();
    if (lv_obj_has_flag(q, LV_OBJ_FLAG_HIDDEN) == on)
        on ? lv_obj_clear_flag(q, LV_OBJ_FLAG_HIDDEN) : lv_obj_add_flag(q, LV_OBJ_FLAG_HIDDEN);
    if (!on) {
        memset(covers, 0, sizeof covers), report_up = false;
        return;
    }
    const uint64_t now = ar_now_us();
    take(ms, now);
    const bool rep = V.down && !armed && V.report.valid && now >= V.down_at && now - V.down_at < REPORT_MS * 1000ull;
    if (rep != o->report || (rep && memcmp(&o->result, &V.report, sizeof V.report))) {
        o->report = rep, o->result = V.report;
        lv_obj_invalidate_area(q, &o->box);
    }
    report_up = rep;
    message t;
    board f;
    outline g;
    row_t w[TWR_ROWS];
    char clk[12] = "", a[64], n[14];
    int rows = 0, fly = -1;
    uint32_t fly_c = C_GRN;
    memset(&t, 0, sizeof t), memset(&f, 0, sizeof f), memset(&g, 0, sizeof g), memset(w, 0, sizeof w);   // they are compared byte by byte
    static const uint32_t STAY[3] = {1500, 2500, 4000};
    const rc_event *e = &V.ev;
    const uint32_t age = ev_n ? ms - ev_ms : 1000000, stay = STAY[fr0g_menu_v(MN_POPUP) % 3];
    const bool racing = V.state == RC_RUN && armed && !V.down;
    if (!rep) {
        if (armed)
            find_outline(o, now, o->rows, &g);
        if ((e->what == RE_START || e->what == RE_SPLIT || e->what == RE_LAP) && age < FLY_MS + FLY_LAG && armed)
            fly = (int)age, fly_c = e->what == RE_LAP ? e->best ? C_PUR : INK : e->purple ? C_PUR : C_GRN;
        if (e->what == RE_LAP && V.state == RC_WAIT && age < (V.gate == RC_START ? 2500u : 8000u)) {   // the flag
            f.on = true, f.hit = e->place, f.c = e->best ? C_PUR : e->place ? C_GRN : INK, f.cd = good_bad(e), f.dy = rise(o, age);
            time_text(f.time, sizeof f.time, e->split, 3);
            snprintf(f.what, sizeof f.what, "%s", e->fresh ? "NEW TRACK" : e->best ? "TRACK RECORD" : e->place ? "TOP 5" : "FINISHED");
            if (e->known)
                delta_text(f.d, sizeof f.d, e->delta);
            if (e->klast)
                delta_text(a, sizeof a, e->dlast), snprintf(f.last, sizeof f.last, "LAST RUN %.10s", a);
            else
                snprintf(f.last, sizeof f.last, "RUN %d", e->k);
            snprintf(f.way, sizeof f.way, V.n ? "%d CHECKPOINT%s" : "STRAIGHT THROUGH", V.n, V.n == 1 ? "" : "S");   // their names are at the left
            for (int i = 0; i < RC_TOP; i++)
                if (V.top[i].ms)
                    time_text(a, 20, V.top[i].ms, 3), snprintf(f.row[i], sizeof f.row[i], "%d  %.10s  %.7s", i + 1, a, V.top[i].quad);
                else
                    snprintf(f.row[i], sizeof f.row[i], "%d  -", i + 1);
            rows = find_rows(w, now, age, false);
        } else if (racing) {   // the clock is there while there is a race, and at no other time
            time_text(clk, sizeof clk, (uint32_t)((now > V.lap_at ? now - V.lap_at : 0) / 1000), 2);
            rows = find_rows(w, now, age, true);
            if (age < stay && e->what == RE_START)
                t.dy = rise(o, age), say(&t, "RACE ON", C_GRN);
            else if (age < stay && e->what == RE_SPLIT) {
                t.tick = 1, t.dy = rise(o, age), say(&t, name_of(e->id, n), C_GRN);
                time_text(a, 20, e->sector, 3), say(&t, a, INK);
                const uint32_t leg = V.n ? V.leg[V.n - 1] : 0;
                if (leg)
                    delta_text(a, 14, (int32_t)e->sector - (int32_t)leg), say(&t, a, e->sector < leg ? C_PUR : C_YEL);
            } else if (e->what == RE_UNDO && age < 1500)
                snprintf(a, sizeof a, "%s NOT PASSED", name_of(e->id, n)), say(&t, a, C_RED);
            else if (V.gate == RC_FINISH)
                t.tick = 2, t.dy = rise(o, (uint32_t)((now - gate_since) / 1000)), say(&t, "FINISH APPROACHING", INK);
        } else if (e->what == RE_CANCEL && age < 3000 && !V.down)
            say(&t, "RACE CANCELLED", C_RED);
        else if (armed && V.gate == RC_START)
            t.dy = rise(o, (uint32_t)((now - gate_since) / 1000)), say(&t, "PASS THE START GATE TO START THE RACE", INK);
        else if (e->what == RE_CANCEL && age < 3000)
            say(&t, "RACE CANCELLED", C_RED);
    }
    int cta = -1;   // where the code is: with the report, and for a few seconds after the start
    if (rep)
        cta = (int)LV_MIN((now - V.down_at) / 1000 / CTA_STEP, (uint64_t)CTA_IN);
    else if (racing && started && (ms - start_ms) / CTA_STEP < CTA_END)
        cta = (int)((ms - start_ms) / CTA_STEP);
    if (cta != o->cta)
        o->cta = cta, lv_obj_invalidate_area(q, &o->box_cta);
    const int wave = f.on ? (int)(ms / 90 % 8) : 0;
    if (memcmp(&f, &o->fin, sizeof f))
        o->fin = f, o->wave = wave, lv_obj_invalidate_area(q, &o->box_fin);
    else if (f.on && wave != o->wave)
        o->wave = wave, lv_obj_invalidate_area(q, &o->box_flag);
    if (memcmp(&t, &o->msg, sizeof t))
        o->msg = t, lv_obj_invalidate_area(q, &o->box_msg);
    if (strcmp(clk, o->clock)) {
        lv_area_t r = o->box_clk;
        int lead;
        if (clk[0] && o->clock[0])   // only the digits
            r.x1 = clock_x(o, &lead), r.x1 += lead - 2, r.x2 = r.x1 + long_(o->f_clk, "0:00.00") + S(6);
        snprintf(o->clock, sizeof o->clock, "%s", clk), lv_obj_invalidate_area(q, &r);
    }
    for (int i = 0; i < TWR_ROWS; i++) {
        const bool chain = i + 1 == LV_MIN(rows, o->rows) && rows != o->rows;   // the line down to the next one
        if (!memcmp(&w[i], &o->row[i], sizeof w[i]) && !chain)
            continue;
        lv_area_t r = row_box(o, i);
        row_t was = o->row[i];
        memcpy(was.time, w[i].time, sizeof was.time);
        if (!chain && !memcmp(&was, &w[i], sizeof was))   // only the running digits
            r.x1 = S(TWR_X + T_TIME) - long_(o->f_time, "0:00.000") - 2, r.x2 = S(TWR_X + T_TIME) + 2;
        o->row[i] = w[i];
        lv_obj_invalidate_area(q, &r);
    }
    o->rows = rows;
    if (memcmp(&g, &o->out, sizeof g))
        redo_outline(q, o, &o->out), o->out = g, redo_outline(q, o, &g);
    if (fly != o->fly || fly_c != o->fly_c)
        redo_fly(q, o, o->fly), o->fly = fly, o->fly_c = fly_c, redo_fly(q, o, fly);
    memset(covers, 0, sizeof covers);
    const float z = 1280.0f / (float)o->W;
    const lv_area_t tower = {S(TWR_X) - 2, S(TWR_Y) - 2, S(TWR_X + TWR_W), S(TWR_Y + rows * TWR_ROW)}, tag = {g.nx - 2, g.ny - tall(o->f_tag) - 2, g.nx + g.nw + 2, g.ny + 2};
    const lv_area_t *m[RACE_COVERS] = {rep ? &o->box : f.on ? &o->box_fin : t.n ? &o->box_msg : NULL, clk[0] ? &o->box_clk : NULL, rows ? &tower : NULL, g.on && g.name[0] ? &tag : NULL, cta >= 0 ? &o->box_cta : NULL};   // never what is inside the red line: that is what the tracker looks at
    for (int i = 0; i < RACE_COVERS; i++)
        if (m[i])
            covers[i][0] = (int16_t)((float)m[i]->x1 * z), covers[i][1] = (int16_t)((float)m[i]->y1 * z), covers[i][2] = (int16_t)((float)m[i]->x2 * z), covers[i][3] = (int16_t)((float)m[i]->y2 * z);
}
