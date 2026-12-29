/*
 * fr0gOS shared bits for the themes:
 *  - text over the video (no box, no shadow) that arrives with a glyph-decode or typewriter animation;
 *  - quad spec sheets for the side bars (static, per craft name);
 *  - the low-battery state every theme flashes the same way.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fr0g_hud_int.h"

// ---- text over the video, fr0gOS 3.4: no shadow, no box. Text arrives animated:
//   OT_DECODE  each character cycles through glyphs (accent colour) and locks in, left to right
//   OT_TYPE    typed on with a block cursor that blinks out
// It plays whenever the text changes or the text is shown again; ot_replay() plays it on demand.
#define OT_MAX 512
static otxt_t *REG[OT_MAX];
static int n_reg;
static uint32_t ot_now;
// 4.0: letters scramble through letters and symbols through symbols, but digits count up into place like a
// mechanical counter settling (target-4, -3, -2, -1, target), so a number reads as a number while it arrives
static const char GA[] = "ABCDEFGHJKLMNPRSTVXZ", GS[] = "<>/=+*%$&@|";

void ot_make(otxt_t *t, lv_obj_t *p, const lv_font_t *f, lv_color_t c, int x, int y, int o) {
    (void)o;
    memset(t, 0, sizeof(*t));
    t->l = lv_label_create(p);
    lv_obj_set_style_text_font(t->l, f, 0);
    lv_obj_set_style_text_color(t->l, c, 0);
    lv_label_set_recolor(t->l, true);
    lv_label_set_text(t->l, "");
    lv_obj_set_pos(t->l, x, y);
    t->x = x, t->y = y, t->opa = 255;
    t->acc = lv_color_hex(0x9AA3B0);
    t->mode = OT_DECODE;
    if (n_reg < OT_MAX)
        REG[n_reg++] = t;
}
// accent is ignored since 3.5: coloured text over the video gets a dark fringe from the goggle's OSD blend,
// so the decoding glyphs are a soft grey and the text itself stays white
void ot_mode(otxt_t *t, int mode, lv_color_t accent) { (void)accent, t->mode = (uint8_t)mode, t->acc = lv_color_hex(0x9AA3B0); }
void ot_replay(otxt_t *t) {
    if (!t->l)
        return;
    t->t0 = ot_now, t->anim = true;
}
static bool same_shape(const char *a, const char *b) {   // equal apart from digits: a number ticking over
    for (; *a && *b; a++, b++) {
        const bool da = *a >= '0' && *a <= '9', db = *b >= '0' && *b <= '9';
        if (da != db || (!da && *a != *b))
            return false;
    }
    return *a == *b;
}
void ot_set(otxt_t *t, const char *s) {
    if (!t->l || strcmp(t->tgt, s) == 0)
        return;
    if (t->tgt[0] && same_shape(t->tgt, s)) {   // keep it persistent: no replay for a value update
        snprintf(t->tgt, sizeof(t->tgt), "%s", s);
        if (!t->anim)
            lv_label_set_text(t->l, t->tgt);
        return;
    }
    snprintf(t->tgt, sizeof(t->tgt), "%s", s);
    for (char *q = t->tgt; *q; q++)
        if (*q == '#')
            *q = ' ';   // '#' starts a colour tag
    ot_replay(t);
    if (!t->tgt[0])
        lv_label_set_text(t->l, ""), t->anim = false;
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
}
void ot_hide(otxt_t *t, bool h) {
    if (!t->l || lv_obj_has_flag(t->l, LV_OBJ_FLAG_HIDDEN) == h)
        return;
    if (h)
        lv_obj_add_flag(t->l, LV_OBJ_FLAG_HIDDEN);
    else {
        lv_obj_clear_flag(t->l, LV_OBJ_FLAG_HIDDEN);
        ot_replay(t);   // shown again: arrive again
    }
}
void ot_right(otxt_t *t, int x_right) {
    lv_obj_update_layout(t->l);
    const int x = x_right - lv_obj_get_width(t->l);
    if (x != t->x)
        t->x = x, lv_obj_set_x(t->l, x);
}

void ot_delay(otxt_t *t, int d) {
    if (t->l)
        t->t0 = ot_now + (uint32_t)d, t->anim = true;
}
static void ot_frame(otxt_t *t) {
    if ((int32_t)(ot_now - t->t0) < 0) {   // waiting for its turn
        lv_label_set_text(t->l, "");
        return;
    }
    const int L = (int)strlen(t->tgt);
    const uint32_t el = ot_now - t->t0;
    char out[200];
    char hex[8];
    {   // 24-bit hex of the accent colour
        const uint32_t c32 = lv_color_to32(t->acc);
        snprintf(hex, sizeof(hex), "%06X", (unsigned)(c32 & 0xFFFFFF));
    }
    int n = 0;
    if (t->mode == OT_TYPE) {
        const int step = 28, shown = (int)(el / step);
        const bool done = shown >= L;
        const int k = done ? L : shown;
        memcpy(out, t->tgt, (size_t)k);
        n = k;
        const bool cur = !done || ((el - (uint32_t)L * step) / 120) % 2 == 0;
        if (cur && n + 12 < (int)sizeof(out))
            n += snprintf(out + n, sizeof(out) - n, "#%s _#", hex);
        out[n] = '\0';
        if (done && el > (uint32_t)L * step + 600) {
            lv_label_set_text(t->l, t->tgt);
            t->anim = false;
            return;
        }
    } else {
        // 5.4 refined decode. Each character arrives a little out of step with its neighbours (a few ms of jitter, so
        // it reads as a signal locking on, not a wipe), scrambles through symbols first, then homes in through letters
        // near its own (+-3), dim grey brightening as it closes on the lock. Digits still count up into place.
        const int step = 22;
        int cls_open = 0;   // 0 none, 1 dim, 2 bright
        int last_end = 0;
        bool all_done = true;
        for (int i = 0; i < L && n < (int)sizeof(out) - 16; i++) {
            const uint32_t h = ((uint32_t)i * 2654435761u) ^ (t->t0 * 40503u);
            const int start = i * step + (int)(h % 21), lock = 120 + (int)((h >> 8) % 60);
            const int64_t a = (int64_t)el - start;
            if (a < 0) {
                all_done = false;
                break;
            }
            const char c = t->tgt[i];
            int cls = 0;
            char g = c;
            if (a < lock && c != ' ') {
                all_done = false;
                const uint32_t r = ((ot_now + (uint32_t)i * 13u) / 33u + (uint32_t)i * 7919u) * 2654435761u;
                const bool late = a >= lock * 6 / 10;
                cls = late ? 2 : 1;
                if (c >= '0' && c <= '9') {
                    const int left = (int)((lock - a + 34) / 35);
                    g = (char)('0' + ((c - '0') - left % 10 + 20) % 10);
                } else if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
                    if (late) {   // homing in: a letter a few steps either side of its own
                        const int d = (int)((r >> 16) % 7) - 3, base = c >= 'a' ? 'a' : 'A';
                        g = (char)(base + ((c - base) + d + 26) % 26);
                    } else
                        g = ((r >> 12) & 1) ? GS[(r >> 16) % (sizeof(GS) - 1)] : GA[(r >> 16) % (sizeof(GA) - 1)];
                } else
                    g = GS[(r >> 16) % (sizeof(GS) - 1)];
            }
            if (cls != cls_open) {
                if (cls_open)
                    out[n++] = '#';
                if (cls)
                    n += snprintf(out + n, sizeof(out) - n, "#%s ", cls == 1 ? "6E7682" : "C9D2DE");
                cls_open = cls;
            }
            out[n++] = g;
            last_end = i + 1;
        }
        if (cls_open)
            out[n++] = '#';
        out[n] = '\0';
        (void)hex, (void)last_end;
        if (all_done && last_end == L) {
            lv_label_set_text(t->l, t->tgt);
            t->anim = false;
            return;
        }
    }
    lv_label_set_text(t->l, out);
}
void fr0g_otxt_tick(uint32_t ms) {
    ot_now = ms;
    for (int i = 0; i < n_reg; i++) {
        otxt_t *t = REG[i];
        if (t->anim && t->l && !lv_obj_has_flag(t->l, LV_OBJ_FLAG_HIDDEN))
            ot_frame(t);
    }
}

// ---- spec sheets: label / value, short enough for a 160 px side bar
typedef struct {
    const char *craft;
    const char *l[8], *v[8];
} spec_t;
static const spec_t SPECS[] = {
    {"4-1", {"AIRFRAME", "FC", "RX", "CAM", "VTX", "MOT", "BAT"},
     {"AIR65 FS2", "MATRIX G473", "ELRS 4", "CADDX ANT", "R8 400mW", "0702 25000KV", "1S"}},
    {"7", {"FRAME", "FC", "RX", "BAT"}, {"NAZGUL5 ECO", "BLITZ F722", "ELRS 4", "6S"}},
    {"6-1", {"FC", "RX", "CAM", "VTX", "MOT", "PROP", "BAT"},
     {"TBS LUCID", "ELRS 4", "CADDX ANT", "R8 1000mW", "1504 3800KV", "GF F4019 2B", "3S"}},
    {"5-1", {"CAM", "VTX", "FC", "RX"}, {"NANO 90 V2", "WHOOP LITE", "X14 G473", "ELRS 4"}},
    {"4-2", {"VTX", "CAM", "FC", "RX", "MOT", "PROP"},
     {"HDZ AIO5 200mW", "HDZ ECO 4:3", "CRAZYBEE F4", "ELRS4 SPI", "SE0702 28000KV", "GF 1208 3B 1S"}},
};
const char *fr0g_model(const char *name, bool analog) {
    static const char *M[][2] = {{"4-1", "AIR65 FS2 / ANALOG"}, {"4-2", "MOBULA 6 / HDZ RACE"}, {"5-1", "MOBULA 8 / HDZ 90"},
                                 {"6-1", "ANGEL 35 / ANALOG"}, {"6-2", "BEE35 / ANALOG"}, {"7", "NAZGUL5 / ANALOG"}};
    for (size_t i = 0; name && i < sizeof(M) / sizeof(M[0]); i++)
        if (strcmp(name, M[i][0]) == 0)
            return M[i][1];
    return analog ? "ANALOG" : "HDZERO";
}
int fr0g_specs(const char *name, const char **l, const char **v, int max) {
    if (!name)
        return 0;
    for (size_t i = 0; i < sizeof(SPECS) / sizeof(SPECS[0]); i++)
        if (strcmp(name, SPECS[i].craft) == 0) {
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
// 6.7k: a level counts once it has been there for most of the recent past, not for a straight run: a 1S pack that
// is done sags critical on every bit of throttle and recovers in between, so 6.7j's straight-1.5 s rule never fired
// on 4-1. Time at or past a level fills its meter, time better drains it at half speed; a lone punch (5-1's 0:43
// sag) can't fill it. Low needs 1 s of fill, critical 1.5 s; once up it drops only when the meter is empty.
int fr0g_low_batt(void) {
    const int lv = fr0g_batt_level();
    const int raw = ((D.flags & 4) || lv >= 3) ? 2 : ((D.flags & 2) || lv >= 2) ? 1 : 0;
    static int out = 0;
    static float fill[3];
    static uint32_t last;
    const uint32_t now = lv_tick_get();
    const float dt = last ? fminf((float)(now - last), 200.0f) : 0;
    last = now;
    static const float need[3] = {0, 1000, 1500};
    for (int k = 1; k <= 2; k++) {
        fill[k] += raw >= k ? dt : -dt * 0.5f;
        fill[k] = fminf(fmaxf(fill[k], 0), need[k] * 2);
    }
    if (fill[2] >= need[2])
        out = 2;
    else if (out == 2 && fill[2] > 0)
        ;
    else if (fill[1] >= need[1] || (out >= 1 && fill[1] > 0))
        out = 1;
    else
        out = 0;
    return out;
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
    if (D.wtxt[0] && ct < 0 && !wrn_ignored(D.wtxt) && !strstr(D.wtxt, "BAT") && !strstr(D.wtxt, "LAND") && !strstr(D.wtxt, "FLIP") && !strstr(D.wtxt, "CRASH")) {   // temperature: side bar only
        int k = 0;
        for (const char *q = D.wtxt; *q && k < 15; q++)
            if (!(*q == ' ' && (k == 0 || w[k - 1] == ' ')))
                w[k++] = *q;
        while (k > 0 && w[k - 1] == ' ')
            k--;
        w[k] = '\0';
        sev = (D.wsev >= 3 || ct >= 0 || strstr(D.wtxt, "FLIP") || strstr(D.wtxt, "RX")) ? 2 : 1;
        w_ms = ms;
    } else if (ms - w_ms > 2000)
        w[0] = '\0', sev = 0;
    snprintf(out, n, "%s", w);
    return w[0] ? sev : 0;
}

// ---- one alert block for every theme, bottom-left over the video above like & subscribe:
// low battery (blinking, with voltage and time to 3.30 V) beats Betaflight warnings.
// White text (coloured text fringes over the video); the colour lives in a solid accent stripe beside it.
void alert_make(alert_t *a, lv_obj_t *p, const lv_font_t *big, const lv_font_t *sub, int x, int sh, float s) {
    const int y = sh - (int)lrintf(176 * s), lh = lv_font_get_line_height(big), bw = (int)lrintf(5 * s), gap = (int)lrintf(10 * s);
    a->bar = lv_obj_create(p);
    lv_obj_remove_style_all(a->bar);
    lv_obj_set_pos(a->bar, x, y + lh / 8);
    lv_obj_set_size(a->bar, bw, lh * 3 / 4 + lv_font_get_line_height(sub));
    lv_obj_set_style_bg_opa(a->bar, LV_OPA_COVER, 0);
    lv_obj_add_flag(a->bar, LV_OBJ_FLAG_HIDDEN);
    ot_make(&a->big, p, big, lv_color_hex(0xF2F4F7), x + bw + gap, y, 0);
    ot_make(&a->sub, p, sub, lv_color_hex(0xF2F4F7), x + bw + gap, y + lh + (int)lrintf(1 * s), 0);
    ot_mode(&a->big, OT_DECODE, lv_color_hex(0)), ot_mode(&a->sub, OT_TYPE, lv_color_hex(0));
    ot_hide(&a->big, true), ot_hide(&a->sub, true);
}
bool fr0g_alert_no_batt;
void alert_tick(alert_t *a, uint32_t ms, bool suppress, lv_color_t red, lv_color_t yel, lv_color_t ink) {
    const int lb = fr0g_low_batt();
    char big[24], sub[40];
    int sev = 0;
    if (D.flags & 64) {   // crash mode (turtle): stays up the whole time the switch is on
        snprintf(big, sizeof(big), "CRASH MODE");
        snprintf(sub, sizeof(sub), "FLIP IT, THEN SWITCH OFF TO FLY");
        sev = 1;
    } else if (lb && !fr0g_alert_no_batt) {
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
    if (lv_obj_has_flag(a->bar, LV_OBJ_FLAG_HIDDEN) == show) {
        if (show)
            lv_obj_clear_flag(a->bar, LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_add_flag(a->bar, LV_OBJ_FLAG_HIDDEN);
    }
    if (!show)
        return;
    ot_set(&a->big, big);
    ot_set(&a->sub, sub);
    ot_col(&a->big, ink), ot_col(&a->sub, ink);
    const lv_color_t bc = sev >= 2 ? red : yel;
    if (lv_obj_get_style_bg_color(a->bar, 0).full != bc.full)
        lv_obj_set_style_bg_color(a->bar, bc, 0);
    const bool on = !(sev == 3 && !fr0g_low_blink(ms));
    ot_opa(&a->big, on ? 255 : 0);   // crisp blink: the words and the stripe together
    const lv_opa_t bo = on ? LV_OPA_COVER : LV_OPA_TRANSP;
    if (lv_obj_get_style_bg_opa(a->bar, 0) != bo)
        lv_obj_set_style_bg_opa(a->bar, bo, 0);
}
