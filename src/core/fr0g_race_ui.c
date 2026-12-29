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
        static const char *const W[] = {"-", "start", "checkpoint", "lap", "missed checkpoint", "new checkpoint", "end"};
        fr0g_note(AR_DIR "/race_log.txt", "%s %d: %u.%03u s, this part %u.%03u%s\n", W[e.what], e.k, (unsigned)(e.split / 1000), (unsigned)(e.split % 1000), (unsigned)(e.sector / 1000), (unsigned)(e.sector % 1000), e.best ? ", best lap" : "");
        if (fr0g_menu_v(MN_RSOUND))
            beep_dur(e.what == RE_LAP ? e.best ? 350 : 180 : e.what == RE_START ? 180 : e.what == RE_MISSED ? 20 : 60);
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
    } else if (i == 5 && c.n)
        snprintf(t, (size_t)n, "%d", c.n);
    else if (i == 6 && c.n) {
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

// ---------------------------------------------------------------- the brush
enum { INK = 0xF2F4F7, FAINT = 0x7C8391, C_RED = 0xFF2A3A, C_GRN = 0x2FE28A, C_YEL = 0xFFD23F, C_PUR = 0xB05CFF, C_CYA = 0x35C6FF, PLATE = 0x131519, DEEP = 0x0C0D10 };
typedef struct { lv_color_t *p; int x0, y0, x1, y1, w; } brush;   // where we may paint, on the screen's own numbers
static lv_color_t rgb(uint32_t c) {
    lv_color_t k = lv_color_make((uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c);
    k.ch.alpha = 255;
    return k;
}
#define LEAN 5   // everything leans like the letters: one to the side for five up
static void plate(const brush *b, int x, int y, int w, int h, uint32_t c) {   // x: its left edge in the middle of its height
    const lv_color_t k = rgb(c);
    for (int r = y > b->y0 ? y : b->y0; r < y + h && r <= b->y1; r++) {
        const int s = (h / 2 - (r - y)) / LEAN, a = x + s > b->x0 ? x + s : b->x0, e = x + s + w - 1 < b->x1 ? x + s + w - 1 : b->x1;
        lv_color_t *p = b->p + (ptrdiff_t)(r - b->y0) * b->w - b->x0;
        for (int i = a; i <= e; i++)
            p[i] = k;
    }
}
typedef struct { uint32_t fg, bg; lv_color_t mix[16]; } ink;
static const ink *mixed(uint32_t fg, uint32_t bg) {
    static ink I[16];
    static int next;
    for (int i = 0; i < 16; i++)
        if (I[i].fg == fg && I[i].bg == bg && I[i].mix[15].ch.alpha)
            return &I[i];
    ink *k = &I[next++ & 15];
    k->fg = fg, k->bg = bg;
    for (int a = 0; a < 16; a++) {
        uint32_t o = 0;
        for (int s = 0; s < 24; s += 8)
            o |= (((fg >> s & 255) * (uint32_t)a + (bg >> s & 255) * (uint32_t)(15 - a) + 7) / 15) << s;
        k->mix[a] = rgb(o);
    }
    return k;
}
static int wide(const lv_font_t *f, char c) {   // figures all as wide as a nought: the clock doesn't dance about
    lv_font_glyph_dsc_t g;
    if (c >= '1' && c <= '9')
        c = '0';
    return lv_font_get_glyph_dsc(f, &g, (uint32_t)c, 0) ? g.adv_w : 0;
}
static int long_(const lv_font_t *f, const char *t) {
    int w = 0;
    while (*t)
        w += wide(f, *t++);
    return w;
}
static int tall(const lv_font_t *f) {   // of a capital
    lv_font_glyph_dsc_t g;
    return lv_font_get_glyph_dsc(f, &g, 'H', 0) ? g.box_h : 0;
}
static void letters(const brush *b, const lv_font_t *f, int x, int y, const char *t, uint32_t fg, uint32_t bg) {   // y: the foot of the letters
    const ink *k = mixed(fg, bg);
    for (; *t; t++) {
        lv_font_glyph_dsc_t g;
        const int adv = wide(f, *t);
        if (!lv_font_get_glyph_dsc(f, &g, (uint32_t)*t, 0)) {
            x += adv;
            continue;
        }
        const int gx = x + (adv - g.adv_w) / 2 + g.ofs_x, gy = y - g.box_h - g.ofs_y;
        const uint8_t *m = g.box_w ? lv_font_get_glyph_bitmap(f, (uint32_t)*t) : NULL;
        x += adv;
        if (!m || gx > b->x1 || gx + g.box_w <= b->x0 || gy > b->y1 || gy + g.box_h <= b->y0 || g.bpp != 4)
            continue;
        for (int r = 0; r < g.box_h; r++) {
            const int sy = gy + r;
            if (sy < b->y0 || sy > b->y1)
                continue;
            lv_color_t *p = b->p + (ptrdiff_t)(sy - b->y0) * b->w - b->x0;
            uint32_t at = (uint32_t)(r * g.box_w);
            for (int i = 0; i < g.box_w; i++, at++) {
                const int a = at & 1 ? m[at >> 1] & 15 : m[at >> 1] >> 4;
                if (a && gx + i >= b->x0 && gx + i <= b->x1)
                    p[gx + i] = k->mix[a];
            }
        }
    }
}

// ---------------------------------------------------------------- what there is to see
typedef struct { bool on; int x, y, w, h, dx; uint32_t c, c2; char a[28], b[28], d[20]; } card;   // a plate: a small word, a big one, and a coloured tail
enum { SEG_WAIT, SEG_NEXT, SEG_DONE, SEG_GOOD, SEG_BAD, SEG_BEST, SEG_MISS };
typedef struct {
    bool clock, board;
    char t[16], lap[16], best[24];
    uint32_t tc;
    int nseg;
    uint8_t seg[RC_CPS + 1];
    card pop, say;
    int fill;              // how near the start is, 0..100
    int rows, mine;
    char row[RC_TOP + 2][3][20];
    uint32_t rowc[RC_TOP + 2];
    char title[24], foot[48];
} look;
typedef struct {
    lv_obj_t base;
    int W, H;
    float s;
    look now;
    const lv_font_t *huge, *big, *mid, *small;
    lv_area_t box[4];      // the clock, the pop-up, the message, the board
} race_t;
static const lv_obj_class_t race_class = {.base_class = &lv_obj_class, .instance_size = sizeof(race_t)};
static int16_t covers[2][4];
#define S(v) ((int)lrintf((v) * o->s))
static uint32_t seg_ink(int k) {
    static const uint32_t C[] = {0x343943, INK, 0x9AA2B0, C_GRN, C_YEL, C_PUR, C_RED};
    return C[k];
}
static void draw_card(const race_t *o, const brush *b, const card *c) {
    if (!c->on)
        return;
    const int x = c->x + c->dx, cy = c->y + c->h / 2, tail = c->d[0] ? long_(o->big, c->d) + S(34) : 0;
    plate(b, x - S(3), c->y - S(3), c->w + S(6), c->h + S(6), 0x000000);
    plate(b, x, c->y, c->w, c->h, PLATE);
    plate(b, x, c->y, S(8), c->h, c->c);
    if (tail) {
        plate(b, x + c->w - tail, c->y, tail, c->h, c->c2);
        letters(b, o->big, x + c->w - tail + S(17), cy + tall(o->big) / 2, c->d, DEEP, c->c2);
    }
    letters(b, o->mid, x + S(24), cy + tall(o->mid) / 2, c->a, c->c, PLATE);
    if (c->b[0])
        letters(b, o->big, x + S(40) + long_(o->mid, c->a), cy + tall(o->big) / 2, c->b, INK, PLATE);
}
static void draw_cb(lv_event_t *e) {
    const race_t *o = (const race_t *)lv_event_get_target(e);
    lv_draw_ctx_t *dc = lv_event_get_draw_ctx(e);
    if (!dc || !dc->buf || !dc->clip_area || !dc->buf_area)
        return;
    const lv_area_t *a = dc->buf_area, *c = dc->clip_area;
    lv_area_t me;
    lv_obj_get_coords(&o->base, &me);
    brush b = {(lv_color_t *)dc->buf, LV_MAX(LV_MAX(a->x1, c->x1), me.x1), LV_MAX(LV_MAX(a->y1, c->y1), me.y1), LV_MIN(LV_MIN(a->x2, c->x2), me.x2), LV_MIN(LV_MIN(a->y2, c->y2), me.y2), a->x2 - a->x1 + 1};
    if (b.x0 > b.x1 || b.y0 > b.y1)
        return;
    b.p += (ptrdiff_t)(b.y0 - a->y1) * b.w + (b.x0 - a->x1);
    const look *k = &o->now;
    const int cx = o->W / 2;
    if (k->clock && b.y0 <= o->box[0].y2) {
        const int w = S(264), h = S(60), y = S(12), x = cx - w / 2;
        plate(&b, x - S(3) - S(16) / LEAN, y - S(3), w + S(6), h + S(38), 0x000000);
        plate(&b, x, y, w, h, PLATE);
        letters(&b, o->huge, cx - long_(o->huge, k->t) / 2, y + h / 2 + tall(o->huge) / 2, k->t, k->tc, PLATE);
        const int by = y + h + S(3), n = k->nseg, gap = S(3);
        if (n > 0) {
            const int each = (w - gap * (n - 1)) / n;
            for (int i = 0; i < n; i++)
                plate(&b, x - S(6) + i * (each + gap), by, i == n - 1 ? w - (each + gap) * (n - 1) : each, S(8), seg_ink(k->seg[i]));
        } else
            plate(&b, x - S(6), by, w, S(8), seg_ink(SEG_WAIT));
        plate(&b, x - S(10), by + S(11), w, S(20), DEEP);
        letters(&b, o->small, x + S(2), by + S(21) + tall(o->small) / 2, k->lap, INK, DEEP);
        letters(&b, o->small, x + w - S(20) - long_(o->small, k->best), by + S(21) + tall(o->small) / 2, k->best, FAINT, DEEP);
    }
    draw_card(o, &b, &k->pop);
    draw_card(o, &b, &k->say);
    if (k->say.on && k->fill > 0)
        plate(&b, k->say.x + S(8) - S(6), k->say.y + k->say.h - S(6), (k->say.w - S(8)) * k->fill / 100, S(6), C_GRN);
    if (k->board) {
        const int w = S(560), rh = S(44), x = cx - w / 2, y = o->box[3].y1 + S(3);
        const int h = S(70) + rh * k->rows + S(40);
        plate(&b, x - S(3), y - S(3), w + S(6), h + S(6), 0x000000), plate(&b, x, y, w, h, PLATE);
        const int off = (h / 2 - S(28)) / LEAN;
        letters(&b, o->big, x + off + S(24), y + S(34) + tall(o->big) / 2, k->title, C_YEL, PLATE);
        for (int i = 0; i < k->rows; i++) {
            const int ry = y + S(66) + i * rh, rx = x + (h / 2 - (ry - y) - rh / 2) / LEAN, base = ry + rh / 2 + tall(o->mid) / 2;
            const uint32_t bg = i == k->mine ? 0x2A2140 : i & 1 ? 0x1A1D23 : PLATE;
            plate(&b, rx + S(14), ry + S(2), w - S(28), rh - S(4), bg);
            letters(&b, o->mid, rx + S(32), base, k->row[i][0], k->rowc[i], bg);
            letters(&b, o->mid, rx + S(110), base, k->row[i][1], INK, bg);
            letters(&b, o->big, rx + w - S(40) - long_(o->big, k->row[i][2]), ry + rh / 2 + tall(o->big) / 2, k->row[i][2], INK, bg);
        }
        letters(&b, o->small, x - off + S(24) + S(4), y + h - S(18) + tall(o->small) / 2, k->foot, FAINT, PLATE);
    }
}
lv_obj_t *race_create(lv_obj_t *parent, int w, int h, float s) {
    LV_FONT_DECLARE(fr0g_tbi_46); LV_FONT_DECLARE(fr0g_tbi_69); LV_FONT_DECLARE(fr0g_tbi_30); LV_FONT_DECLARE(fr0g_tbi_20); LV_FONT_DECLARE(fr0g_tbi_16); LV_FONT_DECLARE(fr0g_tbi_24);
    lv_obj_t *q = lv_obj_class_create_obj(&race_class, parent);
    if (!q)
        return NULL;
    lv_obj_class_init_obj(q);
    race_t *o = (race_t *)q;
    const bool f = s >= 1.25f;
    o->W = w, o->H = h, o->s = s;
    o->huge = f ? &fr0g_tbi_69 : &fr0g_tbi_46, o->big = f ? &fr0g_tbi_46 : &fr0g_tbi_30, o->mid = f ? &fr0g_tbi_30 : &fr0g_tbi_20, o->small = f ? &fr0g_tbi_24 : &fr0g_tbi_16;
    lv_obj_remove_style_all(q);
    lv_obj_clear_flag(q, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(q, LV_OBJ_FLAG_FLOATING);
    lv_obj_set_size(q, w, h), lv_obj_set_pos(q, 0, 0);
    o->box[0] = (lv_area_t){w / 2 - S(160), S(6), w / 2 + S(160), S(114)};
    o->box[1] = (lv_area_t){w / 2 - S(330), S(122), w / 2 + S(330), S(196)};
    o->box[2] = (lv_area_t){w / 2 - S(330), S(200), w / 2 + S(330), S(270)};
    o->box[3] = (lv_area_t){w / 2 - S(330), S(130), w / 2 + S(330), S(560)};
    lv_obj_add_event_cb(q, draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_flag(q, LV_OBJ_FLAG_HIDDEN);
    return q;
}
static void centred(const race_t *o, card *c, int y, int h) {
    const int tail = c->d[0] ? long_(o->big, c->d) + S(34) : 0;
    c->on = true, c->h = h, c->y = y;
    c->w = S(24) + long_(o->mid, c->a) + (c->b[0] ? S(16) + long_(o->big, c->b) : 0) + S(24) + tail;
    c->x = o->W / 2 - c->w / 2;
}
static void delta_text(char *t, size_t n, int32_t d, bool fine) {
    const uint32_t a = (uint32_t)(d < 0 ? -d : d);
    if (fine) {
        snprintf(t, n, "%c%u.%03u", d < 0 ? '-' : '+', (unsigned)(a / 1000), (unsigned)(a % 1000));
        return;
    }
    snprintf(t, n, "%c%u.%02u", d < 0 ? '-' : '+', (unsigned)(a / 1000), (unsigned)(a % 1000 / 10));
}
static float ease(float x) { return x <= 0 ? 0 : x >= 1 ? 1 : 1 - (1 - x) * (1 - x) * (1 - x); }
static bool board_up;
bool fr0g_race_board(void) { return board_up; }
int fr0g_race_covers(int16_t b[2][4]) {
    memcpy(b, covers, sizeof covers);
    return 2;
}
static uint8_t seg_was[RC_CPS + 1];
static void events(const rc_race *r, const rc_event *e) {   // the row of parts under the clock
    if (e->what == RE_START || e->what == RE_LAP)
        memset(seg_was, 0, sizeof seg_was);
    const int k = e->k - 1;
    if (k < 0 || k > RC_CPS)
        return;
    if (e->what == RE_COURSE)
        seg_was[k] = SEG_DONE;
    else if (e->what == RE_SPLIT)
        seg_was[k] = e->purple ? SEG_BEST : !e->known ? SEG_DONE : e->delta <= 0 ? SEG_GOOD : SEG_BAD;
    else if (e->what == RE_MISSED)
        for (int i = k; i < r->next - 1 && i <= RC_CPS; i++)
            seg_was[i] = i < r->next - 2 ? SEG_MISS : SEG_DONE;
}
void race_draw(lv_obj_t *q, uint32_t ms, bool armed, bool hide) {
    race_t *o = (race_t *)q;
    if (!o)
        return;
    const bool on = fr0g_racing() && loaded && !hide;
    if (lv_obj_has_flag(q, LV_OBJ_FLAG_HIDDEN) == on)
        on ? lv_obj_clear_flag(q, LV_OBJ_FLAG_HIDDEN) : lv_obj_add_flag(q, LV_OBJ_FLAG_HIDDEN);
    if (!on) {
        board_up = false, memset(covers, 0, sizeof covers);
        return;
    }
    static rc_race r;
    static uint32_t seq, ev_ms, ev_n, down_ms, up_ms;
    pthread_mutex_lock(&mx);
    r = R;
    pthread_mutex_unlock(&mx);
    const uint64_t now = ar_now_us();
    if (r.ev.seq != seq)
        seq = r.ev.seq, ev_ms = ms, ev_n++, events(&r, &r.ev);
    if (armed)
        up_ms = up_ms ? up_ms : ms | 1, down_ms = 0;
    else
        down_ms = down_ms ? down_ms : ms | 1, up_ms = 0;
    look k;
    memset(&k, 0, sizeof k);
    k.mine = -1;
    static const uint32_t STAY[3] = {1500, 2500, 4000};
    const rc_event *e = &r.ev;
    const uint32_t age = ev_n ? ms - ev_ms : 1000000, stay = e->what == RE_LAP ? 4000 : e->what == RE_START ? 1100 : STAY[fr0g_menu_v(MN_POPUP) % 3];
    // the clock
    if (armed) {
        k.clock = true;
        const bool lap_now = e->what == RE_LAP && age < 1200;   // the lap's own time stands still for a moment, then the next one is running
        const uint32_t t = lap_now ? e->split : r.state == RC_RUN ? rc_lap_ms(&r, now) : r.state == RC_END ? r.last_lap : 0;
        time_text(k.t, sizeof k.t, t, 2);
        k.tc = lap_now ? e->best ? C_PUR : e->known && e->delta <= 0 ? C_GRN : C_YEL : r.state == RC_RUN || r.state == RC_END ? INK : FAINT;
        if (r.state == RC_RUN)
            r.learning ? snprintf(k.lap, sizeof k.lap, "NEW COURSE") : r.laps ? snprintf(k.lap, sizeof k.lap, "LAP %d/%d", r.lap + 1, r.laps) : snprintf(k.lap, sizeof k.lap, "LAP %d", r.lap + 1);
        else
            snprintf(k.lap, sizeof k.lap, r.state == RC_END ? "FINISH" : "READY");
        if (r.c.top[0].ms) {
            char b[16];
            time_text(b, sizeof b, r.c.top[0].ms, 2);
            snprintf(k.best, sizeof k.best, "BEST %s", b);
        }
        k.nseg = r.learning ? r.c.n + 1 : r.c.n + 1;
        for (int i = 0; i < k.nseg && i <= RC_CPS; i++)
            k.seg[i] = seg_was[i] ? seg_was[i] : r.state == RC_RUN && i == r.next - 1 ? SEG_NEXT : SEG_WAIT;
    }
    // what just happened: in from the left in a tenth of a second and out to the right
    if (armed && age < stay && e->what != RE_NONE) {
        card *c = &k.pop;
        if (e->what == RE_START)
            snprintf(c->a, sizeof c->a, "GO"), c->c = C_GRN;
        else if (e->what == RE_MISSED)
            snprintf(c->a, sizeof c->a, "MISSED"), snprintf(c->b, sizeof c->b, "CP %d", e->k), c->c = C_RED;
        else {
            snprintf(c->a, sizeof c->a, e->what == RE_LAP ? "LAP %d" : "CP %d", e->k);
            time_text(c->b, sizeof c->b, e->split, e->what == RE_LAP ? 3 : 2);
            c->c = e->purple || e->best ? C_PUR : e->known ? e->delta <= 0 ? C_GRN : C_RED : INK, c->c2 = c->c;
            if (e->known)
                delta_text(c->d, sizeof c->d, e->delta, e->what == RE_LAP), c->c2 = e->delta <= 0 ? e->best || e->purple ? C_PUR : C_GRN : C_RED;
            else if (e->what == RE_LAP)
                snprintf(c->d, sizeof c->d, e->place < 0 ? "NO TIME" : "BEST"), c->c2 = e->place < 0 ? C_RED : C_PUR;
            else if (e->what == RE_COURSE)
                snprintf(c->d, sizeof c->d, "NEW"), c->c2 = C_CYA, c->c = C_CYA;
        }
        centred(o, c, S(130), S(54));
        const float in = ease((float)age / 130), out = ease((float)(int32_t)(age - (stay - 130)) / 130);
        c->dx = -(int)((1 - in) * S(120)) + (int)(out * S(120));
    }
    // and what to do next
    if (armed && (r.state == RC_READY || r.state == RC_IDLE || r.state == RC_END)) {
        card *c = &k.say;
        if (r.state == RC_READY)
            snprintf(c->a, sizeof c->a, "START"), snprintf(c->b, sizeof c->b, "FLY PAST IT"), c->c = C_GRN, k.fill = r.seen_m > 4.5f ? 0 : (int)((4.5f - r.seen_m) / 4.0f * 100);
        else if (r.state == RC_IDLE && ms - up_ms < 9000)
            r.c.n ? snprintf(c->a, sizeof c->a, "FLY TO THE START  (SHEET %02d)", r.c.id[0]) : snprintf(c->a, sizeof c->a, "FLY TO A RACE SHEET"), c->c = C_YEL;
        if (c->a[0])
            centred(o, c, S(206), S(50)), k.fill = k.fill > 100 ? 100 : k.fill;
        const int m = k.fill - k.fill % 4;
        k.fill = c->a[0] ? m : 0;
    }
    // back on the ground: the times
    board_up = !armed && r.c.top[0].ms && down_ms && ms - down_ms > 700 && ms - down_ms < 45000 && ev_n && !fr0g_menu_open() && r.lap > 0;
    if (board_up) {
        k.board = true;
        snprintf(k.title, sizeof k.title, "BEST LAPS");
        for (int i = 0; i < RC_TOP && r.c.top[i].ms; i++, k.rows++) {
            snprintf(k.row[i][0], 20, "%d", i + 1), snprintf(k.row[i][1], 20, "%s", r.c.top[i].quad), time_text(k.row[i][2], 20, r.c.top[i].ms, 3);
            k.rowc[i] = i ? FAINT : C_PUR;
            if (r.c.top[i].ms == r.last_lap && k.mine < 0)
                k.mine = i;
        }
        char a[20], b[20] = "";
        time_text(a, sizeof a, r.last_lap, 3);
        fr0g_race_line(6, b, sizeof b);
        snprintf(k.foot, sizeof k.foot, "LAST %s    BEST PARTS %s", a, b);
    }
    // only what is different is drawn again
    const look *w = &o->now;
    const bool d0 = k.clock != w->clock || strcmp(k.t, w->t) || strcmp(k.lap, w->lap) || strcmp(k.best, w->best) || k.tc != w->tc || k.nseg != w->nseg || memcmp(k.seg, w->seg, sizeof k.seg);
    const bool rest = k.clock != w->clock || strcmp(k.lap, w->lap) || strcmp(k.best, w->best) || k.nseg != w->nseg || memcmp(k.seg, w->seg, sizeof k.seg);
    const bool d1 = memcmp(&k.pop, &w->pop, sizeof k.pop) != 0, d2 = memcmp(&k.say, &w->say, sizeof k.say) != 0 || k.fill != w->fill;
    const bool d3 = k.board != w->board || k.rows != w->rows || memcmp(k.row, w->row, sizeof k.row) || strcmp(k.foot, w->foot);
    lv_area_t clk = o->box[0];
    if (!rest)
        clk.y2 = S(12) + S(60), clk.x1 = o->W / 2 - S(110), clk.x2 = o->W / 2 + S(110);
    o->now = k;
    if (d0) lv_obj_invalidate_area(q, &clk);
    if (d1) lv_obj_invalidate_area(q, &o->box[1]);
    if (d2) lv_obj_invalidate_area(q, &o->box[2]);
    if (d3) lv_obj_invalidate_area(q, &o->box[3]);
    const float z = 1280.0f / (float)o->W;
    const lv_area_t *v[2] = {k.clock ? &o->box[0] : NULL, k.pop.on ? &o->box[1] : k.say.on ? &o->box[2] : NULL};
    for (int i = 0; i < 2; i++) {
        const int16_t c[4] = {v[i] ? (int16_t)((float)v[i]->x1 * z) : 0, v[i] ? (int16_t)((float)v[i]->y1 * z) : 0, v[i] ? (int16_t)((float)v[i]->x2 * z) : 0, v[i] ? (int16_t)((float)v[i]->y2 * z) : 0};
        memcpy(covers[i], c, sizeof c);
    }
}
