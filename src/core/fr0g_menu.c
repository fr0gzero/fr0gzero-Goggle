/*
 * fr0gOS 7.1, a lot bigger since 10.4: the start menu. Not armed, throttle down and the right stick held right for a second opens it; up and down picks a line, left and
 * right changes it; let go and it closes. Arming shuts it.
 *
 * That stick position was picked because Betaflight has no command on it and HDZero's transmitter only listens to it with
 * its own menu already open. The yaw stick stays in the middle all the time: every one of Betaflight's own commands wants it to a side.
 * The bars change as you pick, so there is no preview to draw. The choices are kept on the SD card.
 */
#include "fr0g_menu.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include <minIni.h>

#include "fr0g_hud_int.h"

#define LOW(v)  ((v) < -0.70f)
#define MID(v)  (fabsf(v) < 0.35f)
static const struct {
    const char *key, *name, *val[4], *what[4];   // what: one for all of them, or one for each
    uint8_t n, first;
} ROW[MN_ROWS] = {
    [MN_DOOM] = {"doom", "DOOM MODE", {"OFF", "ON"}, {"NO MONSTERS, NO GUNS: JUST FLYING", "MONSTERS IN YOUR HOUSE"}, 2, 1},
    [MN_THEME] = {"theme", "THEME", {"RETRO", "APEX"}, {"HOW THE BARS BESIDE THE PICTURE LOOK"}, 2, THEME_RETRO},
    [MN_MUSIC] = {"doom_music", "MUSIC", {"OFF", "ON"}, {"DOOM'S LEVEL MUSIC"}, 2, 0},
    [MN_SKILL] = {"skill", "SKILL", {"EASY", "NORMAL", "HARD", "NIGHTMARE"}, {"THEY HURT LESS AND SHOOT LESS", "THE WAY IT SHOULD BE", "THEY HURT MORE, SHOOT MORE AND COME BACK SOONER", "GOOD LUCK"}, 4, 1},
    [MN_BOSS] = {"boss", "BOSS", {"FROM THE START", "AFTER 5 KILLS", "AFTER 10 KILLS", "AFTER 20 KILLS"}, {"WHEN THE BOSS COMES"}, 4, BOSS_10},
    [MN_GOD] = {"iddqd", "IDDQD", {"OFF", "ON"}, {"GOD MODE: NOTHING CAN HURT YOU"}, 2, 0},
    [MN_GUNS] = {"idkfa", "IDKFA", {"OFF", "ON"}, {"ALL WEAPONS AND FULL AMMO FROM THE START"}, 2, 0},
    [MN_AMMO] = {"ammo", "ENDLESS AMMO", {"OFF", "ON"}, {"YOUR GUNS NEVER RUN DRY"}, 2, 0},
    [MN_AUTO] = {"auto", "AUTO SHOOT", {"OFF", "ON"}, {"FIRES BY ITSELF AT WHOEVER IS IN YOUR SIGHTS"}, 2, 0},
    [MN_SLIM] = {"slim", "HUD IN A FIGHT", {"FULL", "SLIM"}, {"SLIM: ONLY WHAT YOU NEED. A SMOOTHER GAME"}, 2, 1}};

int menu_step(menu_t *m, uint32_t ms, const float *st, bool armed, uint32_t boot) {
    if (boot != m->boot)   // a quad has just been powered up
        m->boot = boot, m->open = m->centred = false, m->hold = 0;
    if (armed || !boot || !st) {
        if (armed || !boot || ms - m->idle >= MENU_IDLE_MS)
            m->open = false;
        m->hold = 0;
        return -1;
    }
    const bool safe = LOW(st[1]) && MID(st[0]);   // throttle down, and the rudder left alone
    const int side = !safe || !MID(st[3]) ? 0 : st[2] > 0.70f ? 1 : st[2] < -0.70f ? -1 : 0, up = !safe || !MID(st[2]) ? 0 : st[3] > 0.70f ? 1 : st[3] < -0.70f ? -1 : 0;
    const bool rest = MID(st[2]) && MID(st[3]);
    if (rest)
        m->centred = true;
    if (!m->open) {
        if (side != 1 || !m->centred)
            return m->hold = 0, -1;
        if (!m->hold)
            m->hold = ms ? ms : 1;
        if (ms - m->hold >= MENU_HOLD_MS)
            m->open = true, m->centred = false, m->hold = 0, m->idle = ms, m->again = ms + 100000, m->row = 0;   // still held right: that isn't a choice yet
        return -1;
    }
    if (!rest)
        m->idle = ms;
    int changed = -1;
    if ((side || up) && (m->centred || (int32_t)(ms - m->again) >= 0)) {
        m->again = ms + (m->centred ? 500 : 220), m->centred = false;
        if (up)
            m->row = (m->row + MN_ROWS - up) % MN_ROWS;
        else {
            const int n = ROW[m->row].n, was = m->v[m->row], now = n == 2 ? !was : was + side < 0 ? 0 : was + side >= n ? n - 1 : was + side;
            if (now != was)
                m->v[m->row] = (uint8_t)now, changed = m->row;
        }
    }
    if (ms - m->idle >= MENU_IDLE_MS)
        m->open = false;
    return changed;
}

// ---- kept on the card, on a short-lived thread: a slow card must never hold up the HUD
#define THEME_FILE "/mnt/extsd/fr0g/theme.ini"
static uint8_t io_v[MN_ROWS];
static volatile bool io_got, io_busy;   // got: loaded and waiting to be used
static bool io_save;
static void *io_run(void *arg) {
    (void)arg;
    if (io_save)
        mkdir("/mnt/extsd/fr0g", 0755);
    for (int i = 0; i < MN_ROWS; i++) {
        const char *part = i == MN_THEME ? "hud" : "game";
        if (io_save) {
            ini_putl(part, ROW[i].key, io_v[i], THEME_FILE);
            continue;
        }
        const long v = ini_getl(part, ROW[i].key, ROW[i].first, THEME_FILE);
        io_v[i] = v >= 0 && v < ROW[i].n ? (uint8_t)v : ROW[i].first;
    }
    io_got = !io_save;
    io_busy = false;
    return NULL;
}
static bool io_start(bool save) {
    pthread_t t;
    if (io_busy)
        return false;
    io_save = save, io_busy = true;
    if (pthread_create(&t, NULL, io_run, NULL) != 0)
        return io_busy = false;
    pthread_detach(t);
    return true;
}

static menu_t M;
static volatile uint32_t serial;
static uint32_t off_ms = 1;   // since when it isn't armed any more
static bool flown;            // this quad has been armed
bool fr0g_menu_open(void) { return M.open; }
bool fr0g_menu_slim(void) { return M.v[MN_SLIM]; }
uint32_t fr0g_menu_get(uint8_t v[MN_ROWS]) {
    memcpy(v, M.v, MN_ROWS);
    return serial;
}
fr0g_theme_t fr0g_menu_theme(uint32_t ms, bool armed) {
    static bool asked, touched, unsaved;
    static uint32_t boot;
    if (!asked) {
        for (int i = 0; i < MN_ROWS; i++)
            M.v[i] = ROW[i].first;
        asked = io_start(false);
    }
    if (io_got) {
        if (!touched)
            memcpy(M.v, io_v, sizeof M.v), serial++;
        io_got = false;
    }
    float st[4];
    const bool radio = fr0g_rs_age() < 1000, quad = !D.analog && D.name[0];   // a still radio only speaks four times a second
    for (int k = 0; k < 4; k++)
        st[k] = radio ? fr0g_rs(k) : D.stk[k] / 99.5f - 1;
    const uint32_t b = D.name[0] || D.analog ? BOOT.ms0 : 0;
    if (b != boot)
        boot = b, flown = false;
    flown |= armed;
    if (armed)
        off_ms = ms;
    if (menu_step(&M, ms, (radio || quad) && ms - off_ms > 1500 ? st : NULL, armed, b) >= 0)
        touched = unsaved = true, serial++;
    if (unsaved && !M.open && !io_busy) {   // once, when it closes
        memcpy(io_v, M.v, sizeof io_v);
        unsaved = !io_start(true);
    }
    return (fr0g_theme_t)M.v[MN_THEME];
}

// ---- the panel, in the start-up screen's own style
static lv_obj_t *box(lv_obj_t *in, int x, int y, int w, int h, uint32_t c, lv_opa_t opa) {
    lv_obj_t *o = lv_obj_create(in);
    lv_obj_remove_style_all(o);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(o, lv_color_hex(c), 0), lv_obj_set_style_bg_opa(o, opa, 0);
    lv_obj_set_pos(o, x, y), lv_obj_set_size(o, w, h);
    return o;
}
static lv_obj_t *words(lv_obj_t *in, const lv_font_t *f, uint32_t c, const char *t) {
    lv_obj_t *l = lv_label_create(in);
    lv_obj_set_style_text_font(l, f, 0), lv_obj_set_style_text_color(l, lv_color_hex(c), 0);
    lv_label_set_text(l, t);
    return l;
}
#define GREEN 0x55FF55
void menu_make(menu_ui_t *u, lv_obj_t *parent, uint8_t fhd, int sw, int sh) {
    LV_FONT_DECLARE(fr0g_dos_32);
    const lv_font_t *f = &fr0g_dos_32;
    const int k = 1, W = 860, H = 580;
    (void)fhd;
    memset(u, 0, sizeof(*u));
    u->p = box(parent, (sw - W) / 2, (sh - H) / 2, W, H, 0x07080A, 235);
    lv_obj_set_style_border_color(u->p, lv_color_hex(GREEN), 0), lv_obj_set_style_border_width(u->p, 2 * k, 0);
    lv_obj_align(words(u->p, &fr0g_dos_32, GREEN, "fr0gOS LIVE AR MENU"), LV_ALIGN_TOP_MID, 0, 16 * k);
    for (int i = 0; i < MN_ROWS; i++) {
        u->line[i] = box(u->p, 20 * k, (62 + 40 * i) * k, W - 44 * k, 38 * k, GREEN, LV_OPA_TRANSP);
        lv_obj_align(u->name[i] = words(u->line[i], f, 0xAAAAAA, ROW[i].name), LV_ALIGN_LEFT_MID, 10 * k, 0);
        lv_obj_align(u->val[i] = words(u->line[i], f, 0xFFFFFF, ""), LV_ALIGN_RIGHT_MID, -10 * k, 0);
    }
    lv_obj_align(u->what = words(u->p, f, 0xFFFF55, ""), LV_ALIGN_TOP_MID, 0, 472 * k);
    lv_obj_align(words(u->p, f, 0x8A9098, "RIGHT STICK: UP/DOWN PICKS, LEFT/RIGHT CHANGES"), LV_ALIGN_TOP_MID, 0, 516 * k);
    u->bw = W - 40 * k;
    u->bar = box(u->p, 18 * k, 562 * k, u->bw, 6 * k, GREEN, LV_OPA_COVER);
    lv_obj_add_flag(u->p, LV_OBJ_FLAG_HIDDEN);
    // how to get here: big and green, right under the start-up screen, and it stays for a while after that
    const int hw = 760 * k, hh = 48 * k;
    u->hint = box(parent, (sw - hw) / 2, sh / 2 + 190 * k, hw, hh, 0x0C3A0C, 240);
    lv_obj_set_style_border_color(u->hint, lv_color_hex(GREEN), 0), lv_obj_set_style_border_width(u->hint, 2 * k, 0);
    u->fill = box(u->hint, 0, 0, 1, hh - 4 * k, 0x2A9A2A, LV_OPA_COVER);
    lv_obj_center(words(u->hint, &fr0g_dos_32, 0xFFFFFF, "MENU: THROTTLE DOWN, RIGHT STICK RIGHT"));
    u->hw = hw - 4 * k;
    lv_obj_add_flag(u->hint, LV_OBJ_FLAG_HIDDEN);
    u->shown = -1;
}
static void show(lv_obj_t *o, bool on) {
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) == on)
        on ? lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN) : lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}
#define HINT_MS 25000u
void menu_draw(menu_ui_t *u, uint32_t ms) {
    const bool hint = !M.open && M.boot && ((!flown && ms - M.boot < HINT_MS && ms - M.boot > 600) || (M.hold && ms - M.hold > 250));
    show(u->hint, hint);
    if (hint) {
        const int w = M.hold ? u->hw * (int)(ms - M.hold) / MENU_HOLD_MS : 1;
        if (lv_obj_get_width(u->fill) != w)
            lv_obj_set_width(u->fill, w < 1 ? 1 : w > u->hw ? u->hw : w);
    }
    show(u->p, M.open);
    if (!M.open)
        return;
    int now = M.row;
    for (int i = 0; i < MN_ROWS; i++)
        now = now * 5 + M.v[i];
    if (u->shown != now) {
        u->shown = now;
        for (int i = 0; i < MN_ROWS; i++) {
            const bool on = i == M.row;
            char t[40];
            snprintf(t, sizeof t, on ? "< %s >" : "%s", ROW[i].val[M.v[i]]);
            lv_label_set_text(u->val[i], t);
            lv_obj_align(u->val[i], LV_ALIGN_RIGHT_MID, lv_obj_get_style_border_width(u->p, 0) * -5, 0);
            lv_obj_set_style_bg_opa(u->line[i], on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
            lv_obj_set_style_text_color(u->name[i], lv_color_hex(on ? 0x000000 : 0xAAAAAA), 0);
            lv_obj_set_style_text_color(u->val[i], lv_color_hex(on ? 0x000000 : M.v[i] != ROW[i].first ? 0xFFFF55 : 0xFFFFFF), 0);   // yellow: you have changed this one
        }
        lv_label_set_text(u->what, ROW[M.row].what[1] ? ROW[M.row].what[M.v[M.row]] : ROW[M.row].what[0]);
    }
    const int left = MENU_IDLE_MS - (int)(ms - M.idle), w = left <= 0 ? 1 : u->bw * left / MENU_IDLE_MS / 4 * 4 + 1;   // time left, in small steps
    if (lv_obj_get_width(u->bar) != w)
        lv_obj_set_width(u->bar, w > u->bw ? u->bw : w);
}
