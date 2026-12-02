/*
 * fr0gOS 3.1 shared bits for the themes:
 *  - outlined text: a label with four dark copies behind it, so pops, cards and the recap read over the video
 *    without a box behind them;
 *  - quad spec sheets for the side bars (static, per craft name);
 *  - the low-battery state every theme flashes the same way.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fr0g_hud_int.h"

static lv_obj_t *mk(lv_obj_t *p, const lv_font_t *f, lv_color_t c) {
    lv_obj_t *l = lv_label_create(p);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, c, 0);
    lv_label_set_text(l, "");
    return l;
}

void ot_make(otxt_t *t, lv_obj_t *p, const lv_font_t *f, lv_color_t c, int x, int y, int o) {
    static const int DX[OT_SH] = {-1, 1, -1, 1, 0, 0}, DY[OT_SH] = {-1, -1, 1, 1, 2, 3};
    t->o = o > 0 ? o : 1;
    t->x = x, t->y = y;
    for (int i = 0; i < OT_SH; i++) {
        t->sh[i] = mk(p, f, lv_color_hex(0x000000));
        lv_obj_set_pos(t->sh[i], x + DX[i] * t->o, y + DY[i] * t->o);
        lv_obj_set_style_text_opa(t->sh[i], i < 4 ? 200 : 140, 0);
    }
    t->l = mk(p, f, c);
    lv_obj_set_pos(t->l, x, y);
    t->opa = 255;
}
void ot_set(otxt_t *t, const char *s) {
    if (!t->l || strcmp(lv_label_get_text(t->l), s) == 0)
        return;
    lv_label_set_text(t->l, s);
    for (int i = 0; i < OT_SH; i++)
        lv_label_set_text(t->sh[i], s);
}
void ot_col(otxt_t *t, lv_color_t c) {
    if (t->l && lv_obj_get_style_text_color(t->l, 0).full != c.full)
        lv_obj_set_style_text_color(t->l, c, 0);
}
void ot_opa(otxt_t *t, lv_opa_t a) {
    if (!t->l || t->opa == a)
        return;
    t->opa = a;
    lv_obj_set_style_text_opa(t->l, a, 0);
    for (int i = 0; i < OT_SH; i++)
        lv_obj_set_style_text_opa(t->sh[i], (lv_opa_t)(a * (i < 4 ? 200 : 140) / 255), 0);
}
void ot_hide(otxt_t *t, bool h) {
    if (!t->l || lv_obj_has_flag(t->l, LV_OBJ_FLAG_HIDDEN) == h)
        return;
    for (int i = 0; i <= OT_SH; i++) {
        lv_obj_t *o = i < OT_SH ? t->sh[i] : t->l;
        if (h)
            lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    }
}
// right-align the whole stack to x_right
void ot_right(otxt_t *t, int x_right) {
    lv_obj_update_layout(t->l);
    const int w = lv_obj_get_width(t->l), x = x_right - w;
    if (x == t->x)
        return;
    const int d = x - t->x;
    t->x = x;
    lv_obj_set_x(t->l, x);
    for (int i = 0; i < OT_SH; i++)
        lv_obj_set_x(t->sh[i], lv_obj_get_x(t->sh[i]) + d);
}

// ---- spec sheets: label / value, short enough for a 160 px side bar
typedef struct {
    const char *craft;
    const char *l[8], *v[8];
} spec_t;
static const spec_t SPECS[] = {
    {"4-1", {"AIRFRAME", "FC", "RX", "CAM", "VTX", "MOT", "BAT"},
     {"AIR65 FS2", "MATRIX G473", "ELRS 4", "CADDX ANT", "R8 200mW", "0702 25000KV", "1S"}},
    {"5-1", {"CAM", "VTX", "FC", "RX"}, {"NANO 90 V2", "WHOOP LITE", "X14 G473", "ELRS 4"}},
    {"4-2", {"VTX", "CAM", "FC", "RX", "MOT", "PROP"},
     {"HDZ AIO5 200mW", "HDZ ECO 4:3", "CRAZYBEE F4", "ELRS4 SPI", "SE0702 28000KV", "GF 1208 3B 1S"}},
};
int fr0g_specs(const char *name, const char **l, const char **v, int max) {
    if (!name)
        return 0;
    for (size_t i = 0; i < sizeof(SPECS) / sizeof(SPECS[0]); i++)
        if (strstr(name, SPECS[i].craft)) {
            int n = 0;
            while (n < max && n < 8 && SPECS[i].l[n]) {
                l[n] = SPECS[i].l[n], v[n] = SPECS[i].v[n];
                n++;
            }
            return n;
        }
    return 0;
}

// 0 fine, 1 low (warning / under 3.50 V), 2 critical (under 3.30 V / FC critical)
int fr0g_low_batt(void) {
    const int lv = fr0g_batt_level();
    if ((D.flags & 4) || lv >= 3)
        return 2;
    if ((D.flags & 2) || lv >= 2)
        return 1;
    return 0;
}
// blink phase for low battery text: 2 Hz when low, 4 Hz when critical, steady otherwise
bool fr0g_low_blink(uint32_t ms) {
    const int lb = fr0g_low_batt();
    if (!lb)
        return true;
    return lb == 2 ? (ms / 125) % 2 : (ms / 250) % 2;
}

// ---- Betaflight warning text for the HUD: collapsed spaces, our own battery handling wins (no doubled
// "LOW BATTERY"), core temperature only from CPU_HOT_C, held 2 s after it clears. Returns 0 none, 1 caution, 2 red.
int fr0g_warn_text(char *out, size_t n, uint32_t ms) {
    static char w[24];
    static int sev = 0;
    static uint32_t w_ms = 0;
    const int ct = core_temp(D.wtxt);
    if (D.wtxt[0] && (ct < 0 || ct >= CPU_HOT_C) && !wrn_ignored(D.wtxt) && !strstr(D.wtxt, "BAT")) {
        int k = 0;
        for (const char *q = D.wtxt; *q && k < 15; q++)
            if (!(*q == ' ' && (k == 0 || w[k - 1] == ' ')))
                w[k++] = *q;
        while (k > 0 && w[k - 1] == ' ')
            k--;
        w[k] = '\0';
        if (ct >= 0)
            snprintf(w, sizeof(w), "FC HOT %dC", ct);
        sev = (D.wsev >= 3 || ct >= 0 || strstr(D.wtxt, "FLIP") || strstr(D.wtxt, "RX")) ? 2 : 1;
        w_ms = ms;
    } else if (ms - w_ms > 2000)
        w[0] = '\0', sev = 0;
    snprintf(out, n, "%s", w);
    return w[0] ? sev : 0;
}

// ---- one alert block for every theme, bottom-left over the video above like & subscribe:
// low battery (blinking, with voltage and time to 3.30 V) beats Betaflight warnings.
void alert_make(alert_t *a, lv_obj_t *p, const lv_font_t *big, const lv_font_t *sub, int x, int sh, float s) {
    ot_make(&a->big, p, big, lv_color_hex(0xFF2A3A), x, sh - (int)lrintf(176 * s), (int)lrintf(2 * s));
    ot_make(&a->sub, p, sub, lv_color_hex(0xFFFFFF), x, sh - (int)lrintf(176 * s) + lv_font_get_line_height(big) + (int)lrintf(2 * s), (int)lrintf(1 * s));
    ot_hide(&a->big, true), ot_hide(&a->sub, true);
}
void alert_tick(alert_t *a, uint32_t ms, bool suppress, lv_color_t red, lv_color_t yel, lv_color_t ink) {
    const int lb = fr0g_low_batt();
    char big[24], sub[40];
    int sev = 0;
    if (lb) {
        snprintf(big, sizeof(big), "%s", lb == 2 ? "LAND NOW" : "LOW BATT");
        if (F3.pace_s >= 0 && lb == 1)
            snprintf(sub, sizeof(sub), "%d.%02dV   ~%d:%02d TO 3.30", D.cv / 100, D.cv % 100, F3.pace_s / 60, F3.pace_s % 60);
        else
            snprintf(sub, sizeof(sub), "%d.%02dV PER CELL", D.cv / 100, D.cv % 100);
        sev = 3;
    } else {
        sev = fr0g_warn_text(big, sizeof(big), ms);
        sub[0] = '\0';
    }
    const bool show = sev && !suppress;
    ot_hide(&a->big, !show), ot_hide(&a->sub, !show || !sub[0]);
    if (!show)
        return;
    ot_set(&a->big, big);
    ot_set(&a->sub, sub);
    ot_col(&a->big, sev >= 2 ? red : yel);
    ot_col(&a->sub, ink);
    if (sev == 3 && !fr0g_low_blink(ms))
        ot_hide(&a->big, true);   // crisp on/off blink, no faded ghost
}
