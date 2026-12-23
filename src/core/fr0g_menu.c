/*
 * fr0gOS 7.1: the theme menu. While a quad starts up, throttle down and the right stick held right for a second opens it;
 * right stick left = Apex, right = Retro; let go and it closes. Only before the first arming, and arming shuts it.
 *
 * That stick position was picked because Betaflight has no command on it and HDZero's transmitter only listens to it with
 * its own menu already open. The bars change as you pick, so there is no preview to draw. The choice is kept on the SD card.
 */
#include "fr0g_menu.h"

#include <math.h>
#include <pthread.h>
#include <string.h>
#include <sys/stat.h>

#include <minIni.h>

#include "fr0g_hud_int.h"

#define LOW(v)  ((v) < -0.70f)
#define MID(v)  (fabsf(v) < 0.35f)
bool menu_step(menu_t *m, uint32_t ms, const float *st, bool armed, uint32_t boot) {
    if (boot != m->boot)   // a quad has just been powered up
        m->boot = boot, m->armed_once = m->open = m->centred = false, m->hold = 0;
    m->armed_once |= armed;
    if (!boot || m->armed_once || !st) {
        if (armed || !boot)
            m->open = false;
        m->hold = 0;
        if (m->open && ms - m->idle >= MENU_IDLE_MS)
            m->open = false;
        return false;
    }
    const bool safe = LOW(st[1]) && MID(st[0]) && MID(st[3]);   // throttle down, nothing else moved
    const int side = !safe ? 0 : st[2] > 0.70f ? 1 : st[2] < -0.70f ? -1 : 0;
    if (MID(st[2]))
        m->centred = true;
    if (!m->open) {
        if (side != 1 || !m->centred)
            return m->hold = 0, false;
        if (!m->hold)
            m->hold = ms ? ms : 1;
        if (ms - m->hold >= MENU_HOLD_MS)
            m->open = true, m->centred = false, m->hold = 0, m->idle = ms;   // still held right: that isn't a choice yet
        return false;
    }
    if (side || !MID(st[2]))
        m->idle = ms;
    if (side && m->centred) {
        const fr0g_theme_t t = side < 0 ? THEME_APEX : THEME_RETRO;
        if (t != m->theme)
            return m->theme = t, true;
    }
    if (ms - m->idle >= MENU_IDLE_MS)
        m->open = false;
    return false;
}

// ---- kept on the card, on a short-lived thread: a slow card must never hold up the HUD
#define THEME_FILE "/mnt/extsd/fr0g/theme.ini"
static volatile int io_theme = -1;   // loaded and waiting to be used; -1 = nothing
static volatile bool io_busy;
static int io_job;                   // what to save, or -1 to load
static void *io_run(void *arg) {
    (void)arg;
    if (io_job < 0) {
        const long v = ini_getl("hud", "theme", THEME_RETRO, THEME_FILE);
        io_theme = v == THEME_APEX ? THEME_APEX : THEME_RETRO;
    } else {
        mkdir("/mnt/extsd/fr0g", 0755);
        ini_putl("hud", "theme", io_job, THEME_FILE);
    }
    io_busy = false;
    return NULL;
}
static bool io_start(int job) {
    pthread_t t;
    if (io_busy)
        return false;
    io_job = job, io_busy = true;
    if (pthread_create(&t, NULL, io_run, NULL) != 0)
        return io_busy = false;
    pthread_detach(t);
    return true;
}

static menu_t M;
bool fr0g_menu_open(void) { return M.open; }
fr0g_theme_t fr0g_menu_theme(uint32_t ms, bool armed) {
    static bool asked, touched, unsaved;
    if (!asked)
        asked = io_start(-1);
    if (io_theme >= 0) {
        if (!touched)
            M.theme = (fr0g_theme_t)io_theme;
        io_theme = -1;
    }
    float st[4];
    const bool radio = fr0g_rs_age() < 1000, quad = !D.analog && D.name[0];   // a still radio only speaks four times a second
    for (int k = 0; k < 4; k++)
        st[k] = radio ? fr0g_rs(k) : D.stk[k] / 99.5f - 1;
    if (menu_step(&M, ms, radio || quad ? st : NULL, armed, D.name[0] || D.analog ? BOOT.ms0 : 0))
        touched = unsaved = true;
    if (unsaved && !M.open)   // once, when it closes
        unsaved = !io_start(M.theme);
    return M.theme;
}

// ---- the panel, in the start-up screen's own style
void menu_make(menu_ui_t *u, lv_obj_t *parent, uint8_t fhd, int sw, int sh) {
    LV_FONT_DECLARE(fr0g_dos_16);
    LV_FONT_DECLARE(fr0g_dos_32);
    const lv_font_t *f = fhd ? &fr0g_dos_32 : &fr0g_dos_16;
    const int k = fhd ? 2 : 1, W = 400 * k, H = 176 * k;
    memset(u, 0, sizeof(*u));
    u->p = lv_obj_create(parent);
    lv_obj_remove_style_all(u->p);
    lv_obj_clear_flag(u->p, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(u->p, lv_color_hex(0x07080A), 0), lv_obj_set_style_bg_opa(u->p, 225, 0);
    lv_obj_set_style_border_color(u->p, lv_color_hex(0x2C3038), 0), lv_obj_set_style_border_width(u->p, k, 0);
    lv_obj_set_size(u->p, W, H), lv_obj_set_pos(u->p, (sw - W) / 2, (sh - H) / 2);
    static const char *const NAME[2] = {"< APEX", "RETRO >"};
    for (int i = 0; i < 4; i++) {   // title, the two names, the line below
        lv_obj_t *l;
        if (i == 1 || i == 2) {
            lv_obj_t *b = u->box[i - 1] = lv_obj_create(u->p);
            lv_obj_remove_style_all(b);
            lv_obj_set_size(b, 172 * k, 64 * k), lv_obj_set_pos(b, (i == 1 ? 20 : 208) * k, 52 * k);
            lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0), lv_obj_set_style_border_width(b, 2 * k, 0);
            l = u->name[i - 1] = lv_label_create(b);
            lv_label_set_text(l, NAME[i - 1]);
        } else {
            l = lv_label_create(u->p);
            lv_label_set_text(l, i ? "LET GO TO KEEP IT" : "CHOOSE THEME");
            lv_obj_set_style_text_color(l, lv_color_hex(i ? 0xAAAAAA : 0xFFFFFF), 0);
        }
        lv_obj_set_style_text_font(l, f, 0);
        if (i == 1 || i == 2)
            lv_obj_center(l);
        else
            lv_obj_align(l, LV_ALIGN_TOP_MID, 0, (i ? 132 : 20) * k);
    }
    u->bar = lv_obj_create(u->p);
    lv_obj_remove_style_all(u->bar);
    lv_obj_set_style_bg_opa(u->bar, LV_OPA_COVER, 0), lv_obj_set_style_bg_color(u->bar, lv_color_hex(0x55FF55), 0);
    u->bw = 360 * k, lv_obj_set_pos(u->bar, 20 * k, 158 * k), lv_obj_set_size(u->bar, u->bw, 3 * k);
    u->shown = -1;
    lv_obj_add_flag(u->p, LV_OBJ_FLAG_HIDDEN);
}
void menu_draw(menu_ui_t *u, uint32_t ms) {
    if (!M.open) {
        if (!lv_obj_has_flag(u->p, LV_OBJ_FLAG_HIDDEN))
            lv_obj_add_flag(u->p, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    if (lv_obj_has_flag(u->p, LV_OBJ_FLAG_HIDDEN))
        lv_obj_clear_flag(u->p, LV_OBJ_FLAG_HIDDEN);
    if (u->shown != (int)M.theme) {
        u->shown = (int)M.theme;
        for (int i = 0; i < 2; i++) {
            const bool on = (i == 0) == (M.theme == THEME_APEX);
            lv_obj_set_style_bg_color(u->box[i], lv_color_hex(on ? 0x55FF55 : 0x14161B), 0);
            lv_obj_set_style_border_color(u->box[i], lv_color_hex(on ? 0x55FF55 : 0x3A3F48), 0);
            lv_obj_set_style_text_color(u->name[i], lv_color_hex(on ? 0x000000 : 0xAAAAAA), 0);
        }
    }
    const int left = MENU_IDLE_MS - (int)(ms - M.idle), w = left <= 0 ? 1 : u->bw * left / MENU_IDLE_MS / 4 * 4 + 1;   // time left, in small steps
    if (lv_obj_get_width(u->bar) != w)
        lv_obj_set_width(u->bar, w > u->bw ? u->bw : w);
}
