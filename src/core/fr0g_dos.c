/*
 * fr0gOS 4.1 boot console: a DOS / BIOS POST screen in the middle of the picture while the quad comes up.
 * VGA 8x16 cells (GNU Unifont), the VGA 16-colour palette, and a CRT that switches on (a line opens into the
 * screen) and off (the picture squeezes to a line, then a dot). Every line is real: the craft, its MCU and
 * firmware, the radio link and its LQ, the video link and channel, camera, motors (they chirp one by one, in
 * Betaflight order, while their line runs), battery, FC temperature, the goggle and its DVR, this craft's
 * records. Loading the HUD runs the gauge sweep in the side bars.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fr0g_hud_int.h"

LV_FONT_DECLARE(fr0g_dos_16);
LV_FONT_DECLARE(fr0g_dos_32);

// VGA palette
#define C_W "FFFFFF"
#define C_G "AAAAAA"
#define C_D "6A7078"
#define C_OK "55FF55"
#define C_Y "FFFF55"
#define C_R "FF5555"
#define C_C "55FFFF"
#define C_M "FF55FF"

#define T_ON 230
#define T_TEXT 260
#define T_OFF_LEN 300

typedef struct {
    const char *craft, *mcu, *target;
    int mhz, ram_k, cells;
} craft_t;
static const craft_t CRAFTS[] = {
    {"4-1", "STM32G473", "BETAFPVG473_V2", 170, 128, 1},
    {"4-2", "STM32F411", "CRAZYBEEF4SX1280", 100, 128, 1},
    {"5-1", "STM32G473", "CRAZYBEE473", 170, 128, 2},
    {"6-1", "AT32F435", "TBS_LUCID_FC", 288, 384, 3},
    {"7", "STM32F722", "IFLIGHT_BLITZ_F722", 216, 256, 6},
};
static const craft_t *craft_of(const char *cn) {
    for (size_t i = 0; i < sizeof(CRAFTS) / sizeof(CRAFTS[0]); i++)
        if (!strcmp(cn, CRAFTS[i].craft))
            return &CRAFTS[i];
    return NULL;
}
static const char *spec(const char *cn, const char *label) {
    const char *l[8], *v[8];
    const int n = fr0g_specs(cn, l, v, 8);
    for (int i = 0; i < n; i++)
        if (!strcmp(l[i], label))
            return v[i];
    return NULL;
}

// ---- a line of coloured runs (LVGL recolour tags), counting visible columns
typedef struct {
    char s[400];
    int n;
} dl_t;
static void dl_put(dl_t *l, const char *hex, const char *t) {
    if (!t || !*t)
        return;
    const size_t len = strlen(l->s);
    if (hex)
        snprintf(l->s + len, sizeof(l->s) - len, "#%s %s#", hex, t);
    else
        snprintf(l->s + len, sizeof(l->s) - len, "%s", t);
    for (const char *p = t; *p; p++)
        if (((uint8_t)*p & 0xC0) != 0x80)
            l->n++;
}
static void dl_fill(dl_t *l, const char *hex, const char *ch, int col) {   // repeat ch up to column col
    char b[260] = "";
    for (int k = l->n; k < col && strlen(b) + strlen(ch) < sizeof(b) - 1; k++)
        strcat(b, ch);
    dl_put(l, hex, b);
}
// the first k visible columns of a recoloured line (tags kept balanced)
static void dl_cut(const char *src, int k, char *dst, size_t dn) {
    size_t o = 0;
    int vis = 0;
    bool open = false;
    for (const char *p = src; *p && o + 12 < dn;) {
        if (*p == '#') {
            if (!open && p[1] && p[7] == ' ') {   // "#RRGGBB "
                if (vis >= k)
                    break;
                memcpy(dst + o, p, 8), o += 8, p += 8, open = true;
            } else {
                dst[o++] = '#', p++, open = false;
            }
            continue;
        }
        if (vis >= k)
            break;
        // one visible character (UTF-8 aware)
        dst[o++] = *p++;
        while (((uint8_t)*p & 0xC0) == 0x80 && o + 2 < dn)
            dst[o++] = *p++;
        vis++;
    }
    if (open)
        dst[o++] = '#';
    dst[o] = '\0';
}
static int clampi(int v, int a, int b) { return v < a ? a : v > b ? b : v; }

void dos_make(dos_t *d, lv_obj_t *parent, uint8_t fhd, int sw, int sh) {
    memset(d, 0, sizeof(*d));
    const lv_font_t *f = fhd ? &fr0g_dos_32 : &fr0g_dos_16;
    d->cw = lv_font_get_glyph_width(f, 'M', 'M'), d->lh = f->line_height;
    d->pad = d->cw * 2;
    d->W = DOS_COLS * d->cw + 2 * d->pad, d->H = DOS_ROWS * d->lh + 2 * d->pad;
    d->cx = sw / 2, d->cy = sh / 2;
    d->p = lv_obj_create(parent);
    lv_obj_remove_style_all(d->p);
    lv_obj_clear_flag(d->p, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(d->p, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(d->p, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(d->p, lv_color_hex(0x2C3038), 0);
    lv_obj_set_style_border_width(d->p, 0, 0);
    for (int i = 0; i < DOS_ROWS; i++) {
        d->row[i] = lv_label_create(d->p);
        lv_obj_set_style_text_font(d->row[i], f, 0);
        lv_obj_set_style_text_color(d->row[i], lv_color_hex(0xAAAAAA), 0);
        lv_label_set_recolor(d->row[i], true);
        lv_label_set_text(d->row[i], "");
    }
    lv_obj_add_flag(d->p, LV_OBJ_FLAG_HIDDEN);
}

// panel geometry: width w, height h around the centre; rows stay put on the screen while it squeezes
// 5.3: the console is glass: the picture shows through (about 20 %), the text stays crisp and readable
#define DOS_BG lv_color_hex(0x07080A)
#define DOS_OPA 186
static void dos_geom_a(dos_t *d, int w, int h, lv_color_t bg, lv_opa_t opa);
static void dos_geom(dos_t *d, int w, int h, lv_color_t bg) { dos_geom_a(d, w, h, bg, LV_OPA_COVER); }
static void dos_geom_a(dos_t *d, int w, int h, lv_color_t bg, lv_opa_t opa) {
    w = w < 1 ? 1 : w, h = h < 1 ? 1 : h;
    const int x = d->cx - w / 2, y = d->cy - h / 2;
    if (lv_obj_get_width(d->p) != w || lv_obj_get_height(d->p) != h)
        lv_obj_set_size(d->p, w, h);
    if (lv_obj_get_x(d->p) != x || lv_obj_get_y(d->p) != y) {
        lv_obj_set_pos(d->p, x, y);
        const int x0 = d->cx - d->W / 2 + d->pad, y0 = d->cy - d->H / 2 + d->pad;
        for (int i = 0; i < DOS_ROWS; i++)
            lv_obj_set_pos(d->row[i], x0 - x, y0 - y + i * d->lh);
    }
    if (lv_obj_get_style_bg_color(d->p, 0).full != bg.full)
        lv_obj_set_style_bg_color(d->p, bg, 0);
    if (lv_obj_get_style_bg_opa(d->p, 0) != opa)
        lv_obj_set_style_bg_opa(d->p, opa, 0);
    const int bw = w > 40 && h > 40 ? 1 : 0;   // a fine edge once it's open
    if (lv_obj_get_style_border_width(d->p, 0) != bw)
        lv_obj_set_style_border_width(d->p, bw, 0);
}
static void row_set(dos_t *d, int i, const char *s) {
    if (strcmp(lv_label_get_text(d->row[i]), s))
        lv_label_set_text(d->row[i], s);
}

// one checked line: LABEL NAME value .......... [STATUS]; dots run in over 240 ms, the status lands after them
static void check_line(char *out, size_t on, int t, int t0, int t_ok, const char *label, const char *name, const char *val,
                       const char *st, const char *st_col) {
    dl_t l = {"", 0};
    char b[64];
    snprintf(b, sizeof(b), "%-8s", label);
    dl_put(&l, C_G, b);
    dl_put(&l, C_W, name);
    if (val && *val) {
        dl_put(&l, NULL, "  ");
        dl_put(&l, C_C, val);
    }
    dl_put(&l, NULL, " ");
    const int dots_end = DOS_COLS - 9;
    const int head = l.n, shown = clampi((t - t0) * (dots_end - head) / 240, 0, dots_end - head);
    dl_fill(&l, C_D, ".", head + shown);
    if (t >= t_ok && shown >= dots_end - head) {
        dl_put(&l, NULL, " ");
        snprintf(b, sizeof(b), "[%s]", st);
        dl_put(&l, st_col, b);
    }
    snprintf(out, on, "%s", l.s);
}

bool dos_tick(dos_t *d, uint32_t ms, bool show, uint32_t ms0, int core_c) {
    const int32_t t = (int32_t)(ms - ms0);
    const bool live = show && t >= 0 && t < DOS_T_OFF;
    if (ms0 != d->ms0)
        d->ms0 = ms0, d->off_ms = 0, d->was = false;
    if (live)
        d->was = true;
    if (!live) {
        if (!d->was) {
            if (!lv_obj_has_flag(d->p, LV_OBJ_FLAG_HIDDEN))
                lv_obj_add_flag(d->p, LV_OBJ_FLAG_HIDDEN);
            return false;
        }
        // CRT off: the picture squeezes to a bright line, the line to a dot, gone
        if (!d->off_ms)
            d->off_ms = ms ? ms : 1;
        const int32_t a = (int32_t)(ms - d->off_ms);
        if (a >= T_OFF_LEN) {
            lv_obj_add_flag(d->p, LV_OBJ_FLAG_HIDDEN);
            d->was = false;
            return false;
        }
        if (a < 160) {
            const float p = a / 160.0f, e = p * p;
            dos_geom_a(d, d->W, (int)lrintf(d->H * (1 - e)) + 2, lv_color_mix(lv_color_hex(0xDDEBFF), DOS_BG, (uint8_t)(255 * e)), (lv_opa_t)(DOS_OPA + (255 - DOS_OPA) * e));
        } else {
            const float p = (a - 160) / 120.0f;
            dos_geom(d, (int)lrintf(d->W * (1 - p) * (1 - p)) + 2, 2, lv_color_hex(0xDDEBFF));
        }
        return true;
    }
    if (lv_obj_has_flag(d->p, LV_OBJ_FLAG_HIDDEN))
        lv_obj_clear_flag(d->p, LV_OBJ_FLAG_HIDDEN);
    // CRT on: a line draws across, opens into the screen, the white falls to black
    if (t < T_ON) {
        if (t < 90)
            dos_geom(d, (int)lrintf(d->W * (t / 90.0f)), 2, lv_color_hex(0xDDEBFF));
        else {
            const float p = (t - 90) / (float)(T_ON - 90), e = 1 - (1 - p) * (1 - p);
            dos_geom_a(d, d->W, (int)lrintf(d->H * e) + 2, lv_color_mix(DOS_BG, lv_color_hex(0xDDEBFF), (uint8_t)(255 * e)), (lv_opa_t)(255 - (255 - DOS_OPA) * e));
        }
        for (int i = 0; i < DOS_ROWS; i++)
            row_set(d, i, "");
        return true;
    }
    dos_geom_a(d, d->W, d->H, DOS_BG, DOS_OPA);

    const char *cn = D.name;
    if (cn[0] == 'M' && cn[1] == 'K')
        cn += cn[2] == '.' ? 3 : 2;
    const craft_t *cr = craft_of(cn);
    const bool an = D.analog;
    char r[DOS_ROWS][400];
    for (int i = 0; i < DOS_ROWS; i++)
        r[i][0] = '\0';
    char b[96], v[64];
    dl_t l;

    // 0-1 header
    if (t >= T_TEXT) {
        l = (dl_t){"", 0};
        dl_put(&l, C_W, "fr0gOS");
        snprintf(b, sizeof(b), " POST %s", FR0G_VERSION);
        dl_put(&l, C_G, b);
        dl_fill(&l, NULL, " ", DOS_COLS - 20);
        dl_put(&l, C_D, "(C) 2026 FR0G ZERO ");
        dl_put(&l, C_R, "\xe2\x99\xa5");
        snprintf(r[0], sizeof(r[0]), "%s", l.s);
        l = (dl_t){"", 0};
        dl_fill(&l, C_D, "\xe2\x94\x80", DOS_COLS);
        dl_cut(l.s, clampi((t - 300) * DOS_COLS / 180, 0, DOS_COLS), r[1], sizeof(r[1]));
    }
    // 2 craft
    if (t >= 520) {
        l = (dl_t){"", 0};
        dl_put(&l, C_G, "CRAFT   ");
        snprintf(b, sizeof(b), "MK%s", cn[0] ? cn : "?");
        dl_put(&l, C_W, b);
        dl_put(&l, NULL, "  ");
        dl_put(&l, C_C, fr0g_model(cn, an));
        snprintf(r[2], sizeof(r[2]), "%s", l.s);
    }
    // 3 cpu / target
    if (t >= 700) {
        l = (dl_t){"", 0};
        dl_put(&l, C_G, "CPU     ");
        if (cr && cr->mhz)
            snprintf(b, sizeof(b), "%s @ %dMHZ", cr->mcu, cr->mhz);
        else
            snprintf(b, sizeof(b), "UNKNOWN");
        dl_put(&l, C_W, b);
        if (cr && cr->target) {
            dl_fill(&l, NULL, " ", 34);
            dl_put(&l, C_G, "TARGET ");
            dl_put(&l, C_W, cr->target);
        }
        snprintf(r[3], sizeof(r[3]), "%s", l.s);
    }
    // 4 memory count, firmware
    if (t >= 880) {
        const int ram = cr && cr->ram_k ? cr->ram_k : 128;
        const int k = clampi((t - 880) * ram / 520, 0, ram) / 4 * 4;
        l = (dl_t){"", 0};
        dl_put(&l, C_G, "MEMORY  ");
        snprintf(b, sizeof(b), "%5dK", t >= 1400 ? ram : k);
        dl_put(&l, C_W, b);
        if (t >= 1400) {
            dl_put(&l, NULL, " ");
            dl_put(&l, C_OK, "OK");
            dl_fill(&l, NULL, " ", 34);
            dl_put(&l, C_G, "FW ");
            dl_put(&l, C_W, "BETAFLIGHT 2026.6.2");
        }
        snprintf(r[4], sizeof(r[4]), "%s", l.s);
    }
    // 6.. checks
    if (t >= 1500)
        check_line(r[6], sizeof(r[6]), t, 1500, 1780, "IMU", "ATTITUDE", "", D.att_ok ? "  OK  " : " ---- ", D.att_ok ? C_OK : C_D);
    if (t >= 1800) {
        const char *rx = spec(cn, "RX");
        if (D.rssi_dbm)
            snprintf(v, sizeof(v), "LQ %d  %dDBM", D.lq, D.rssi_dbm);
        else
            snprintf(v, sizeof(v), "LQ %d", D.lq);
        check_line(r[7], sizeof(r[7]), t, 1800, 2080, "RADIO", rx ? rx : "ELRS", v, D.lq > 0 ? "  OK  " : " WAIT ", D.lq > 0 ? C_OK : C_Y);
    }
    if (t >= 2100) {
        if (an) {
            snprintf(v, sizeof(v), "%s", FG.ch);
            check_line(r[8], sizeof(r[8]), t, 2100, 2380, "VIDEO", "ANALOG", v, "  OK  ", C_OK);
        } else {
            const char *vt = spec(cn, "VTX");
            if (FG.vlq >= 0)
                snprintf(v, sizeof(v), "%s  %d/8", FG.ch, FG.vlq);
            else
                snprintf(v, sizeof(v), "%s", FG.ch);
            const bool ok = FG.vlq < 0 || FG.vlq >= 5;
            check_line(r[8], sizeof(r[8]), t, 2100, 2380, "VIDEO", vt ? vt : "HDZERO", v, ok ? "  OK  " : " WEAK ", ok ? C_OK : C_Y);
        }
    }
    if (t >= 2400) {
        const char *cam = spec(cn, "CAM");
        check_line(r[9], sizeof(r[9]), t, 2400, 2680, "CAMERA", cam ? cam : (an ? "ANALOG" : "HDZERO"), "", "  OK  ", C_OK);
    }
    if (t >= DOS_T_MOT) {
        const char *mot = spec(cn, "MOT");
        l = (dl_t){"", 0};
        for (int m = 0; m < 4; m++) {   // each lights as its motor chirps
            snprintf(b, sizeof(b), "M%d", m + 1);
            dl_put(&l, t >= DOS_T_MOT + DOS_CHIRP0 + m * DOS_CHIRP_STEP ? C_W : C_D, b);
            if (m < 3)
                dl_put(&l, NULL, " ");
        }
        char mv[200];
        snprintf(mv, sizeof(mv), "%s", l.s);
        // check_line colours the value cyan; the motors carry their own colours, so build this one by hand
        dl_t m2 = {"", 0};
        dl_put(&m2, C_G, "MOTORS  ");
        dl_put(&m2, C_W, mot ? mot : "4X ESC");
        dl_put(&m2, NULL, "  ");
        strncat(m2.s, mv, sizeof(m2.s) - strlen(m2.s) - 1), m2.n += l.n;
        dl_put(&m2, NULL, " ");
        const int head = m2.n, dots_end = DOS_COLS - 9;
        dl_fill(&m2, C_D, ".", head + clampi((t - DOS_T_MOT) * (dots_end - head) / 900, 0, dots_end - head));
        if (t >= DOS_T_MOT + 950)
            dl_put(&m2, NULL, " "), dl_put(&m2, C_OK, "[  OK  ]");
        snprintf(r[10], sizeof(r[10]), "%s", m2.s);
    }
    if (t >= 3700) {
        const int cells = cr ? cr->cells : 0;
        if (cells > 0)
            snprintf(v, sizeof(v), "%dS  %d.%02dV", cells, D.cv * cells / 100, D.cv * cells % 100);
        else
            snprintf(v, sizeof(v), "%d.%02dV PER CELL", D.cv / 100, D.cv % 100);
        const char *st = D.cv < 250 ? " USB  " : D.cv >= 370 ? "  OK  " : D.cv >= 350 ? " LOW  " : " FLAT ";
        const char *sc = D.cv < 250 ? C_Y : D.cv >= 370 ? C_OK : D.cv >= 350 ? C_Y : C_R;
        check_line(r[11], sizeof(r[11]), t, 3700, 3960, "BATTERY", "", v, st, sc);
    }
    if (t >= 3950) {
        if (core_c >= 0)
            snprintf(v, sizeof(v), "%dC", core_c);
        else
            snprintf(v, sizeof(v), "--");
        const char *st = core_c < 0 ? " ---- " : core_c > 80 ? " HOT  " : core_c > 70 ? " WARM " : "  OK  ";
        const char *sc = core_c < 0 ? C_D : core_c > 80 ? C_R : core_c > 70 ? C_Y : C_OK;
        check_line(r[12], sizeof(r[12]), t, 3950, 4200, "FC TEMP", "", v, st, sc);
    }
    if (t >= 4200) {
        snprintf(v, sizeof(v), "DVR %s  %s", FG.nosd ? "NO SD" : FG.rec ? "REC" : "OFF", FG.gbat);
        check_line(r[13], sizeof(r[13]), t, 4200, 4460, "GOGGLE", "HDZERO GOGGLE 2", v, FG.nosd ? "NO SD " : "  OK  ", FG.nosd ? C_Y : C_OK);
    }
    // 15 how to get to the menu: early and bright, there are only seven seconds to read it
    if (t >= 700) {
        l = (dl_t){"", 0};
        dl_put(&l, C_Y, "MENU    ");
        dl_put(&l, C_W, "THROTTLE DOWN, HOLD RIGHT STICK RIGHT");
        dl_cut(l.s, clampi((t - 700) / 8, 0, DOS_COLS), r[15], sizeof(r[15]));
    }
    // 16 records
    if (t >= 4550) {
        int g10, spin, ten;
        f3_records(&g10, &spin, &ten);
        l = (dl_t){"", 0};
        dl_put(&l, C_G, "RECORDS ");
        if (g10 || spin || ten) {
            snprintf(b, sizeof(b), "MAX G %d.%d", g10 / 10, g10 % 10);
            dl_put(&l, C_M, b);
            snprintf(b, sizeof(b), "   SPIN %d/S", spin);
            dl_put(&l, C_M, b);
            snprintf(b, sizeof(b), "   LONGEST %d:%02d", ten / 600, (ten / 10) % 60);
            dl_put(&l, C_M, b);
        } else
            dl_put(&l, C_D, "NONE YET. GO SET SOME.");
        dl_cut(l.s, clampi((t - 4550) / 12, 0, DOS_COLS), r[16], sizeof(r[16]));
    }
    // 17 command
    if (t >= 4900) {
        l = (dl_t){"", 0};
        dl_put(&l, C_G, "C:\\FR0G> ");
        snprintf(b, sizeof(b), "HUD /QUAD:%s /THEME:%s", cn[0] ? cn : "?", d->theme);
        dl_put(&l, C_W, b);
        const int k = clampi(9 + (t - 5050) / 30, 9, l.n);
        dl_cut(l.s, k, r[17], sizeof(r[17]));
        if (t < DOS_T_LOAD && (t / 260) % 2 == 0)
            strncat(r[17], "#" C_W " _#", sizeof(r[17]) - strlen(r[17]) - 1);
    }
    // 18 loading (the side bars sweep with it)
    if (t >= DOS_T_LOAD) {
        const int N = 36;
        float p = (t - DOS_T_LOAD) / 900.0f;
        p = p > 1 ? 1 : p;
        p = 1 - (1 - p) * (1 - p);
        const int k = (int)lrintf(p * N);
        l = (dl_t){"", 0};
        dl_put(&l, C_G, "LOADING ");
        char bar[200] = "";
        for (int i = 0; i < k; i++)
            strcat(bar, "\xe2\x96\x88");
        dl_put(&l, C_W, bar);
        bar[0] = '\0';
        for (int i = k; i < N; i++)
            strcat(bar, "\xe2\x96\x91");
        dl_put(&l, C_D, bar);
        snprintf(b, sizeof(b), " %3d%%", (int)lrintf(p * 100));
        dl_put(&l, k >= N ? C_OK : C_W, b);
        snprintf(r[18], sizeof(r[18]), "%s", l.s);
    }
    // 19 ready
    if (t >= DOS_T_LOAD + 1000) {
        l = (dl_t){"", 0};
        dl_put(&l, C_W, "READY.");
        dl_put(&l, C_G, " ARM TO FLY");
        if ((t / 260) % 2 == 0)
            dl_put(&l, C_W, "_");
        snprintf(r[19], sizeof(r[19]), "%s", l.s);
    }
    for (int i = 0; i < DOS_ROWS; i++)
        row_set(d, i, r[i]);
    return true;
}
