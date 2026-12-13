/*
 * fr0gOS 5.0 "Fortu" theme: Mark 4-2 only (craft name 4-2). Fortu is the emperor of the fleet.
 * Designed from a blank canvas with Bree: only battery and signal had to stay.
 *
 * Left bar = the treasury (power). Fortu, a crowned dragon, breathes fire whose size IS the battery:
 *   above 75 % a roaring loop, 50..75 medium, 25..50 a short flame that sputters, under 25 % only smoke.
 *   Arming: he roars upward. Crash mode: his crown is knocked sideways. Landed on a low pack: he yawns and sleeps.
 *   Under him: cell voltage (colour ramp shared with every theme), mAh / amps, flight time, FC temperature
 *   (red above 80 C), armed state and flight mode.
 * Right bar = the herald (signal). A royal banner carries four gold bars = the weaker of the radio link (LQ)
 *   and the HDZero video link; all four lit and armed, it waves; link gone, it hangs torn.
 *   Under it: LQ + RSSI, video quality + channel, mode pops, the goggle's battery, DVR and clock.
 * Boot: the fr0gOS POST console in the court's colours, every line still a real check (fr0g_dos.c, theme 1).
 * Sprites: misc/fr0g/fortu (made in ChatGPT / Grok from Tom and Bree's prompts) -> misc/fr0g/fortugen.py -> SD card fr0g/fortu/.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fr0g_hud_int.h"

LV_FONT_DECLARE(fr0g_gserb_16); LV_FONT_DECLARE(fr0g_gserb_24);
LV_FONT_DECLARE(fr0g_gserb_22); LV_FONT_DECLARE(fr0g_gserb_33);
LV_FONT_DECLARE(fr0g_gserb_30); LV_FONT_DECLARE(fr0g_gserb_45);
LV_FONT_DECLARE(fr0g_gserb_34); LV_FONT_DECLARE(fr0g_gserb_51);
LV_FONT_DECLARE(fr0g_gcaps_15); LV_FONT_DECLARE(fr0g_gcaps_22); LV_FONT_DECLARE(fr0g_gcaps_33);
LV_FONT_DECLARE(fr0g_gser_13); LV_FONT_DECLARE(fr0g_gser_20);

// sprites: loaded from the SD card on first use (the 8 MB app partition can't hold them).
// fr0g/fortu/<kind>_<name>_<s|l>.bin = "FR0G" + uint16 w + uint16 h + w*h BGRA; made by misc/fr0g/fortugen.py.
// Missing files: the bars still run, text only.
#define FT_DIR "/mnt/extsd/fr0g/fortu/"
enum { DR_FULL1, DR_FULL2, DR_FULL3, DR_SPARKS, DR_MED1, DR_MED2, DR_MED3, DR_MEDS, DR_LOW, DR_SPUTTER, DR_SMOKE, DR_WISP,
       DR_YAWN, DR_SLEEP, DR_CRASH, DR_ARM, DR_N };
static const char *DR_NAME[DR_N] = {"full1", "full2", "full3", "full_sparks", "med1", "med2", "med3", "med_small",
                                    "low", "sputter", "smoke", "wisp", "yawn", "sleep", "crash", "arm"};
enum { BN_0, BN_1, BN_2, BN_3, BN_4, BN_W1, BN_W2, BN_W3, BN_W4, BN_LOST, BN_N };
static const char *BN_NAME[BN_N] = {"sig0", "sig1", "sig2", "sig3", "sig4", "wave1", "wave2", "wave3", "wave4", "lost"};
static const int DR_W[2] = {160, 240}, DR_H[2] = {119, 179}, BN_W[2] = {124, 186}, BN_H[2] = {130, 195};
static lv_img_dsc_t DRG[DR_N][2], BAN[BN_N][2];
static bool sprites_tried[2], sprites_ok[2];
static bool load_one(lv_img_dsc_t *d, const char *kind, const char *name, int f) {
    char path[96];
    snprintf(path, sizeof(path), FT_DIR "%s_%s_%c.bin", kind, name, f ? 'l' : 's');
    FILE *fp = fopen(path, "rb");
    if (!fp)
        return false;
    uint8_t h[8];
    bool ok = fread(h, 1, 8, fp) == 8 && !memcmp(h, "FR0G", 4);
    const uint32_t w = h[4] | h[5] << 8, ht = h[6] | h[7] << 8, n = w * ht * 4;
    uint8_t *px = ok && w && ht && w <= 512 && ht <= 512 ? malloc(n) : NULL;
    ok = px && fread(px, 1, n, fp) == n;
    fclose(fp);
    if (!ok) {
        free(px);
        return false;
    }
    memset(d, 0, sizeof(*d));
    d->header.w = w, d->header.h = ht, d->header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;
    d->data_size = n, d->data = px;
    return true;
}
static bool load_sprites(int f) {
    if (sprites_tried[f])
        return sprites_ok[f];
    sprites_tried[f] = true;
    bool ok = true;
    for (int i = 0; i < DR_N && ok; i++)
        ok = load_one(&DRG[i][f], "dragon", DR_NAME[i], f);
    for (int i = 0; i < BN_N && ok; i++)
        ok = load_one(&BAN[i][f], "banner", BN_NAME[i], f);
    sprites_ok[f] = ok;
    return ok;
}

// the court: royal purple-black bars, gold for what matters, lavender for labels
#define FT_BG lv_color_hex(0x120A1C)
#define FT_EDGE lv_color_hex(0x5A4712)
#define FT_RULE lv_color_hex(0x2A1B3D)
#define FT_GOLD lv_color_hex(0xE0B12F)
#define FT_PALE lv_color_hex(0xFFE9A8)
#define FT_LAB lv_color_hex(0x9A86B5)
#define FT_INK lv_color_hex(0xF2ECFF)
#define FT_RED lv_color_hex(0xFF5A6E)
#define FT_AMB lv_color_hex(0xFFB347)
#define FT_GRN lv_color_hex(0x6FE3A0)

extern int fr0g_dos_theme;

typedef struct {
    float s;
    int SW, SH, BAR;
    lv_obj_t *root;
    lv_obj_t *name, *model, *dragon, *volt, *pack, *tim, *temp, *state, *mode, *land;
    lv_obj_t *banner, *lq, *rssi, *vid, *vch, *pop1, *pop2, *gbat, *rec, *clk;
    int dr_cur, bn_cur;
    alert_t al;
    dos_t dos;
    subcard_t card;
} ft_t;
static ft_t T[2];
static bool made[2];

static lv_obj_t *box(lv_obj_t *p) {
    lv_obj_t *o = lv_obj_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return o;
}
static lv_obj_t *fill(lv_obj_t *p, int x, int y, int w, int h, lv_color_t c) {
    lv_obj_t *o = box(p);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, c, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    return o;
}
static lv_obj_t *txt(lv_obj_t *p, const lv_font_t *f, lv_color_t c, int x, int y, const char *s) {
    lv_obj_t *l = lv_label_create(p);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, c, 0);
    lv_label_set_text(l, s ? s : "");
    lv_obj_set_pos(l, x, y);
    return l;
}
static void set_txt(lv_obj_t *l, const char *s) {
    if (l && strcmp(lv_label_get_text(l), s) != 0)
        lv_label_set_text(l, s);
}
static void set_tc(lv_obj_t *o, lv_color_t c) {
    if (o && lv_obj_get_style_text_color(o, 0).full != c.full)
        lv_obj_set_style_text_color(o, c, 0);
}
static void set_hidden(lv_obj_t *o, bool h) {
    if (o && lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) != h) {
        if (h)
            lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    }
}

void fr0g_fortu_create(uint8_t fhd, lv_obj_t *parent) {
    ft_t *u = &T[fhd];
    const float s = fhd ? 1.5f : 1.0f;
#define S(v) ((int)lrintf((v) * s))
#define F(a, b) (fhd ? &b : &a)
    u->s = s;
    u->SW = fhd ? 1920 : 1280, u->SH = fhd ? 1080 : 720, u->BAR = S(160);
    const lv_font_t *cap = F(fr0g_gcaps_15, fr0g_gcaps_22), *capL = F(fr0g_gcaps_22, fr0g_gcaps_33), *ser = F(fr0g_gser_13, fr0g_gser_20),
                    *b16 = F(fr0g_gserb_16, fr0g_gserb_24), *b22 = F(fr0g_gserb_22, fr0g_gserb_33), *b30 = F(fr0g_gserb_30, fr0g_gserb_45),
                    *b34 = F(fr0g_gserb_34, fr0g_gserb_51);
    const int x0 = S(13), gapR = S(5);   // 5.1: x0 clears the flight barcode on the outer edge   // 4.5/4.8: the right bar reaches 5 px over the sliver beside the picture
    const int xR = u->SW - u->BAR;
    u->root = box(parent);
    lv_obj_set_size(u->root, u->SW, u->SH);
    lv_obj_set_pos(u->root, -lv_obj_get_style_pad_left(parent, LV_PART_MAIN), -lv_obj_get_style_pad_top(parent, LV_PART_MAIN));
    lv_obj_t *R = u->root;
    lv_obj_t *L = fill(R, 0, 0, u->BAR, u->SH, FT_BG), *Rb = fill(R, xR - gapR, 0, u->BAR + gapR, u->SH, FT_BG);
    fill(R, u->BAR - S(2), 0, S(2), u->SH, FT_EDGE), fill(R, xR - gapR, 0, S(2), u->SH, FT_EDGE);
    const int iw = u->BAR - 2 * x0, rx = x0 + gapR;

    // ---- left: the treasury
    u->name = txt(L, capL, FT_GOLD, x0, S(8), "FORTU");
    u->model = txt(L, ser, FT_LAB, x0, S(36), "MK 4-2  MOBULA 6");
    fill(L, x0, S(60), iw, 1, FT_RULE);
    u->dragon = lv_img_create(L);
    lv_obj_set_pos(u->dragon, S(9), S(72));
    lv_obj_add_flag(u->dragon, LV_OBJ_FLAG_HIDDEN);
    u->dr_cur = -1;
    const int yt = S(72) + DR_H[fhd] + S(10);
    txt(L, cap, FT_LAB, x0, yt, "TREASURY");
    u->volt = txt(L, b34, FT_PALE, x0, yt + S(18), "");
    u->pack = txt(L, ser, FT_LAB, x0, yt + S(60), "");
    fill(L, x0, yt + S(84), iw, 1, FT_RULE);
    txt(L, cap, FT_LAB, x0, yt + S(94), "REIGN");
    u->tim = txt(L, b30, FT_INK, x0, yt + S(110), "0:00");
    txt(L, cap, FT_LAB, x0, yt + S(156), "FORGE");
    u->temp = txt(L, b22, FT_INK, x0 + S(70), yt + S(150), "--");
    u->state = txt(L, b16, FT_GRN, x0, yt + S(188), "");
    u->mode = txt(L, b16, FT_PALE, x0, yt + S(210), "");
    u->land = txt(L, b22, FT_RED, x0, yt + S(244), "");
    lv_obj_set_width(u->land, iw), lv_label_set_long_mode(u->land, LV_LABEL_LONG_WRAP);

    // ---- right: the herald
    u->banner = lv_img_create(Rb);
    lv_obj_set_pos(u->banner, gapR + (u->BAR - BN_W[fhd]) / 2, S(10));
    lv_obj_add_flag(u->banner, LV_OBJ_FLAG_HIDDEN);
    u->bn_cur = -1;
    const int ys = S(10) + BN_H[fhd] + S(12);
    txt(Rb, cap, FT_LAB, rx, ys, "HERALD  RADIO");
    u->lq = txt(Rb, b30, FT_INK, rx, ys + S(16), "");
    u->rssi = txt(Rb, ser, FT_LAB, rx, ys + S(56), "");
    txt(Rb, cap, FT_LAB, rx, ys + S(84), "SCRYING  VIDEO");
    u->vid = txt(Rb, b30, FT_INK, rx, ys + S(100), "");
    u->vch = txt(Rb, ser, FT_LAB, rx, ys + S(140), "");
    fill(Rb, rx, ys + S(166), iw, 1, FT_RULE);
    u->pop1 = txt(Rb, b22, FT_GOLD, rx, ys + S(176), "");
    u->pop2 = txt(Rb, b16, FT_PALE, rx, ys + S(206), "");
    fill(Rb, rx, u->SH - S(74), iw, 1, FT_RULE);
    u->gbat = txt(Rb, ser, FT_LAB, rx, u->SH - S(64), "");
    u->rec = txt(Rb, ser, FT_RED, rx, u->SH - S(42), "");
    u->clk = txt(Rb, ser, FT_LAB, rx + S(80), u->SH - S(42), "");

    // shared: centre alerts (crash mode, Betaflight warnings), the like & sub card, the boot console
    const int vx = u->BAR + S(36);
    subcard_make(&u->card, R, fhd, vx, u->SH);
    alert_make(&u->al, R, b34, ser, vx, u->SH, s);
    dos_make(&u->dos, R, fhd, u->SW, u->SH);
    lv_obj_add_flag(u->root, LV_OBJ_FLAG_HIDDEN);
    made[fhd] = true;
#undef S
#undef F
}

// battery -> fire. Smoothed cell voltage, 3.30 V = empty, 4.15 V = full (a 1S whoop pack sits ~4.2 rested),
// with hysteresis so a punch-out sag doesn't flick the dragon between levels.
static int fire_level(void) {
    static int lvl = 0;
    const float cv = fr0g_batt_cv();
    if (cv <= 0)
        return lvl;
    const float p = (cv - 3.30f) / (4.15f - 3.30f) * 100.0f;
    static const float up[4] = {0, 27, 52, 77}, dn[4] = {0, 23, 48, 73};   // enter level k above up[k], leave below dn[k]
    int want = p >= 75 ? 3 : p >= 50 ? 2 : p >= 25 ? 1 : 0;
    if (want > lvl && p < up[want])
        want = lvl;
    if (want < lvl && p > dn[lvl])
        want = lvl;
    lvl = want;
    return lvl;   // 3 roar, 2 medium, 1 sputter, 0 smoke
}

void fr0g_fortu_tick(uint32_t ms, int64_t card_t, bool show) {
    for (int f = 0; f < 2; f++)
        if (made[f])
            set_hidden(T[f].root, !show);
    if (!show)
        return;
    const bool armed = D.flags & 1, crash = D.flags & 64;
    const int lvl = fire_level();

    // ---- the dragon
    static bool was_armed = false, flew = false;
    static uint32_t arm_ms = 0, land_ms = 0;
    if (armed && !was_armed)
        arm_ms = ms ? ms : 1, flew = true;
    if (!armed && was_armed)
        land_ms = ms ? ms : 1;
    was_armed = armed;
    int dr;
    if (crash)
        dr = DR_CRASH;
    else if (arm_ms && ms - arm_ms < 1200)
        dr = DR_ARM;
    else if (!armed && flew && land_ms && lvl == 0)
        dr = ms - land_ms < 1600 ? DR_YAWN : DR_SLEEP;
    else {
        // flicker: quick while flying, lazy on the bench
        static const uint8_t LOOP[4][4] = {{DR_SMOKE, DR_SMOKE, DR_WISP, DR_WISP},
                                           {DR_LOW, DR_SPUTTER, DR_LOW, DR_SPUTTER},
                                           {DR_MED1, DR_MED2, DR_MED3, DR_MEDS},
                                           {DR_FULL1, DR_FULL2, DR_FULL3, DR_SPARKS}};
        const uint32_t step = lvl == 0 ? 600 : armed ? 110 : 260;
        dr = LOOP[lvl][(ms / step) % 4];
    }

    // ---- the banner: bars = the weaker of radio and video
    const int rb = D.lq >= 90 ? 4 : D.lq >= 70 ? 3 : D.lq >= 50 ? 2 : D.lq >= 25 ? 1 : 0;
    const int vb = FG.vlq < 0 ? 0 : FG.vlq >= 7 ? 4 : FG.vlq >= 5 ? 3 : FG.vlq >= 3 ? 2 : FG.vlq >= 1 ? 1 : 0;
    const bool lost = D.lq <= 0 || FG.vlq < 0;
    const int bars = rb < vb ? rb : vb;
    int bn;
    if (lost)
        bn = BN_LOST;
    else if (bars == 4 && armed)
        bn = BN_W1 + (int)((ms / 240) % 4);   // wind while flying (the torn frame stays in the loop: Bree's call)
    else
        bn = BN_0 + bars;

    // ---- numbers
    char b[48];
    static int core_c = -1;
    {
        const int ct = core_temp(D.wtxt);
        if (ct >= 0)
            core_c = ct;
        if (D.temp_c > 0)
            core_c = D.temp_c;
    }
    const int lbat = fr0g_low_batt();

    for (int f = 0; f < 2; f++) {
        if (!made[f])
            continue;
        ft_t *u = &T[f];
        if (lv_obj_has_flag(lv_obj_get_parent(u->root), LV_OBJ_FLAG_HIDDEN) && made[!f])
            continue;   // only the resolution on screen does the work
        fr0g_dos_theme = 1;
        const bool bt_on = dos_tick(&u->dos, ms, BOOT.show, BOOT.ms0, core_c);
        fr0g_dos_theme = 0;
        if (load_sprites(f)) {
            if (u->dr_cur != dr)
                lv_img_set_src(u->dragon, &DRG[dr][f]), u->dr_cur = dr, set_hidden(u->dragon, false);
            if (u->bn_cur != bn)
                lv_img_set_src(u->banner, &BAN[bn][f]), u->bn_cur = bn, set_hidden(u->banner, false);
        }

        // treasury
        if (D.cv > 0)
            snprintf(b, sizeof(b), "%d.%02dV", D.cv / 100, D.cv % 100);
        else
            snprintf(b, sizeof(b), "-.--V");
        set_txt(u->volt, b);
        set_tc(u->volt, fr0g_batt_col(FT_PALE, ms));
        snprintf(b, sizeof(b), "%d MAH   %d.%dA", D.mah, D.da / 10, D.da % 10);
        set_txt(u->pack, b);
        snprintf(b, sizeof(b), "%d:%02d", D.tenths / 600, (D.tenths / 10) % 60);
        set_txt(u->tim, b);
        if (core_c >= 0)
            snprintf(b, sizeof(b), "%d C", core_c);
        else
            snprintf(b, sizeof(b), "--");
        set_txt(u->temp, b);
        set_tc(u->temp, core_c > 80 ? FT_RED : FT_INK);
        {
            set_txt(u->state, crash ? "CRASH MODE" : armed ? "ARMED" : "DISARMED");
            snprintf(b, sizeof(b), "%s%s", D.flags & 8 ? "ANGLE" : D.flags & 16 ? "HORIZON" : "ACRO", D.flags & 32 ? "  AIR" : "");
            set_txt(u->mode, b);
            set_tc(u->state, crash ? FT_AMB : armed ? FT_RED : FT_GRN);
        }
        if (lbat == 2)
            set_txt(u->land, "LAND, YOUR MAJESTY");
        else if (lbat == 1 && F3.pace_s >= 0) {
            snprintf(b, sizeof(b), "BAT LOW  %d:%02d", F3.pace_s / 60, F3.pace_s % 60);
            set_txt(u->land, b);
        } else if (lbat == 1)
            set_txt(u->land, "BAT LOW");
        else
            set_txt(u->land, "");
        set_tc(u->land, lbat == 2 ? FT_RED : FT_AMB);

        // herald
        snprintf(b, sizeof(b), "LQ %d", D.lq);
        set_txt(u->lq, b);
        set_tc(u->lq, D.lq >= 70 ? FT_INK : D.lq >= 50 ? FT_AMB : FT_RED);
        if (D.rssi_dbm)
            snprintf(b, sizeof(b), "%d DBM", D.rssi_dbm);
        else
            b[0] = '\0';
        set_txt(u->rssi, b);
        if (FG.vlq >= 0)
            snprintf(b, sizeof(b), "%d/8", FG.vlq);
        else
            snprintf(b, sizeof(b), "NO LINK");
        set_txt(u->vid, b);
        set_tc(u->vid, FG.vlq >= 5 ? FT_INK : FG.vlq >= 3 ? FT_AMB : FT_RED);
        snprintf(b, sizeof(b), "CH %s%s", FG.ch, FG.llock ? "  LOCK" : "");
        set_txt(u->vch, b);
        {   // mode pops (air / angle / horizon on-off, tricks) from the shared engine, two seconds each
            const bool pop = F3.pop_ms && ms - F3.pop_ms < 2000;
            set_txt(u->pop1, pop ? F3.pop1 : "");
            set_txt(u->pop2, pop ? F3.pop2 : "");
            set_tc(u->pop1, F3.pop_kind == F3_POP_OFF ? FT_LAB : FT_GOLD);
        }
        snprintf(b, sizeof(b), "GOGGLE %s", FG.gbat);
        set_txt(u->gbat, b);
        set_tc(u->gbat, FG.gbat_low ? FT_RED : FT_LAB);
        set_txt(u->rec, FG.nosd ? "NO SD" : FG.rec ? "REC" : "");
        set_txt(u->clk, FG.clock);

        subcard_tick(&u->card, bt_on ? -1 : card_t);
        alert_tick(&u->al, ms, bt_on, FT_RED, FT_AMB, FT_INK);
    }
}
