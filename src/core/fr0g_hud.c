#include "core/fr0g_alive.h"
#include "core/fr0g_ar_show.h"
#include "fr0g_hud.h"
#include "fr0g_hud_int.h"
#include "core/fr0g_events.h"
#include "core/app_state.h"
#include "core/fr0g_note.h"
#include "ui/page_common.h"
#include "ui/ui_porting.h"

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

/*
 * fr0gOS goggle HUD: takes in the quad's data, keeps the clock and the log, and runs the theme (fr0g_apex.c, with fr0g_cab.c for Retro).
 * Packet (OSD row 17, font page 1; each value cell 0x30 + v, v = 0..199; two-cell values hi * 200 + lo):
 *   col 0:  0xFC, severity, Betaflight warning text (15)
 *   col 17: 0xFE, yaw, throttle, roll, pitch (0..199)
 *   col 23: 0xFD, cell cV (2), current dA (2), mAh (2), LQ %, throttle %, RPM / 200, G x10, armed tenths (2),
 *           flags (1 armed, 2 batt warn, 4 batt crit, 8 angle, 16 horizon, 32 air), craft name (6)
 */
#define ROW 17
#define STK_COL 17
#define STK_LEN 5
#define DAT_COL 23
#define DAT_LEN 20
#define MARK_STK (0x100 + 0xFE)
#define MARK_DAT (0x100 + 0xFD)
#define WRN_COL 0
#define WRN_LEN 17
#define MARK_WRN (0x100 + 0xFC)

#define C_FRAME lv_color_hex(0x00CEAC)
#define C_LAB lv_color_hex(0x749090)
#define C_VAL lv_color_hex(0x90FFCE)
#define C_VAL2 lv_color_hex(0xFFAC74)
#define C_WARN lv_color_hex(0xFFCE00)
#define C_RED lv_color_hex(0xCE0000)
#define C_BLK lv_color_hex(0x000000)

static lv_timer_t *timer;
static void tick(lv_timer_t *tm);
static float render_ms = 20;   // smoothed full-screen redraw time, from LVGL
static void hud_monitor(lv_disp_drv_t *drv, uint32_t time, uint32_t px) {
    (void)drv, (void)px;
    render_ms += ((float)time - render_ms) * 0.1f;
}
static lv_obj_t *diag[2];

fr0g_data_t D = {.stk = {100, 0, 100, 100}, .alt_dm = -999999};
static volatile uint32_t seen_ms;

static uint32_t now_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (uint32_t)(tv.tv_sec * 1000u + tv.tv_usec / 1000u);
}
static float clampf(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }

// nothing here scrolls: without this, where the scrollbars would go is worked out for every box in every picture
static void still(lv_obj_t *o) {
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(o); i++)
        still(lv_obj_get_child(o, (int32_t)i));
}
void fr0g_hud_create(uint8_t fhd, lv_obj_t *parent) {
    fhd = FR0G_ONLY_720 ? 0 : fhd;
    const float s = fhd ? 1.5f : 1.0f;
#define S(v) ((int)lrintf((v) * s))
    fr0g_apex_create(fhd, parent);
    {   // analog with no ELRS telemetry yet: say so, with counters, instead of blank bars
        LV_FONT_DECLARE(fr0g_dvb_13);
        LV_FONT_DECLARE(fr0g_dvb_20);
        diag[fhd] = lv_label_create(parent);
        lv_obj_set_style_text_font(diag[fhd], fhd ? &fr0g_dvb_20 : &fr0g_dvb_13, 0);
        lv_obj_set_style_text_color(diag[fhd], lv_color_hex(0xFFD21F), 0);
        lv_obj_set_style_bg_color(diag[fhd], lv_color_hex(0x000000), 0);
        lv_obj_set_style_bg_opa(diag[fhd], LV_OPA_COVER, 0);
        lv_obj_set_pos(diag[fhd], S(10) - lv_obj_get_style_pad_left(parent, LV_PART_MAIN), S(10) - lv_obj_get_style_pad_top(parent, LV_PART_MAIN));
        lv_label_set_text(diag[fhd], "");
        lv_obj_add_flag(diag[fhd], LV_OBJ_FLAG_HIDDEN);
    }
    if (!timer) {
        // 4.1: the HUD runs as fast as this goggle can redraw it. LVGL reports how long each full-screen
        // refresh takes; the tick period follows it (16..33 ms, i.e. 60 down to 30 Hz), always leaving the
        // goggle more than half its time for video and DVR (the 3.5 flicker was a timing race, fixed in 3.52)
        timer = lv_timer_create(tick, 33, NULL);
        lv_disp_t *dp = lv_disp_get_default();
        if (dp && dp->driver && !dp->driver->monitor_cb)
            dp->driver->monitor_cb = hud_monitor;
    }
    still(parent);
#undef S
}

// ---------------- combat log ----------------
ev_t EV[NLOG];
int n_ev;
static void log_push(uint32_t ms, const char *e, const char *v, lv_color_t c) {
    memmove(&EV[1], &EV[0], sizeof(ev_t) * (NLOG - 1));
    snprintf(EV[0].e, sizeof(EV[0].e), "%s", e);
    snprintf(EV[0].v, sizeof(EV[0].v), "%s", v ? v : "");
    EV[0].c = c;
    EV[0].tenths = (uint16_t)D.tenths;
    EV[0].born = ms;
    if (n_ev < NLOG)
        n_ev++;
}
static void log_events(uint32_t ms) {
    static bool init = false, p_armed, p_air;
    static int p_mode, p_batt;
    static uint32_t imp_t = 0, imp_cool = 0, send_t = 0, send_cool = 0, low_t = 0, punch_t = 0, punch_cool = 0, wrn_cool = 0;
    static int imp_peak = 0, dip_min = 101, low_thr_prev = 0, pk_g = 0, pk_da = 0, pk_rpm = 0, minute = 0, batt_pct_mark = 100;
    static bool lifted = false;
    static char p_wrn[16] = "";
    const bool armed = D.flags & 1, air = D.flags & 32;
    const int mode = (D.flags & 8) ? 1 : (D.flags & 16) ? 2 : 0, batt = (D.flags & 4) ? 2 : (D.flags & 2) ? 1 : 0;
    static const char *MODES[] = {"ACRO", "ANGLE", "HORIZON"};
    char v[12];
    if (!init) {
        init = true;
        p_armed = armed;
        p_air = air;
        p_mode = mode;
        p_batt = batt;
        return;
    }
    if (armed && !p_armed) {
        n_ev = 0;   // 4.5: each flight starts a clean log (old entries carried the last flight's clock)
        log_push(ms, "ARMED", MODES[mode], lv_color_hex(0x2FE28A));
        lifted = false;
        pk_g = pk_da = pk_rpm = 0;
        if (D.cv >= 380)
            batt_pct_mark = 100;   // fresh pack
    }
    if (!armed && p_armed) {
        // why: Betaflight's own disarm reason (needs fr0gOS 2.9+ on the quad)
        static const char *WHY[] = {"ARM-OFF", "FAILSAFE", "THR-TIME", "STICKS", "SWITCH", "CRASH", "RUNAWAY", "RESCUE", "MSP", "LANDING", "CRASHFLP"};
        const int r = D.disarm_reason - 1;
        const char *why = D.disarm_reason == 0 ? "" : (r >= 0 && r < (int)(sizeof(WHY) / sizeof(WHY[0]))) ? WHY[r] : "SYSTEM";
        if (why[0])
            snprintf(v, sizeof(v), "%s", why);
        else
            snprintf(v, sizeof(v), "%02d:%02d", D.tenths / 600, (D.tenths / 10) % 60);
        log_push(ms, why[0] ? "DISARM" : "DISARMED", v, (r == 3 || r == 4 || !why[0]) ? C_LAB : C_RED);
        // flight summary, newest on top
        if (pk_da) {
            snprintf(v, sizeof(v), "%d.%dA", pk_da / 10, pk_da % 10);
            log_push(ms, "MAX AMPS", v, C_VAL2);
        }
        (void)pk_rpm, (void)pk_g;   // 3.5: MAX RPM / MAX G dropped from the log (Tom)
    }
    // a new warning while flying (not turtle / arming stuff) goes in the log too
    if (armed && D.wtxt[0] && strcmp(D.wtxt, p_wrn) != 0 && ms >= wrn_cool && !strstr(D.wtxt, "CRASH") && !strstr(D.wtxt, "FLIP") && !wrn_ignored(D.wtxt)) {
        const int ct = core_temp(D.wtxt);
        if (ct < 0 && !strstr(D.wtxt, "BAT") && (!strstr(D.wtxt, "LAND") || fr0g_low_batt() == 2)) {   // 3.5 + 6.7j (LAND NOW only once it holds): temperature lives in the side bar, battery in the alert
            char title[24], hint[40];
            wrn_map(D.wtxt, title, sizeof(title), hint, sizeof(hint));
            if (ct >= 0) {
                snprintf(title, sizeof(title), "CPU HOT");
                snprintf(v, sizeof(v), "%dC", ct);
            } else
                v[0] = '\0';
            title[12] = '\0';
            log_push(ms, title, v, D.wsev >= 3 || ct >= 0 ? C_RED : C_WARN);
            wrn_cool = ms + 4000;
        }
    }
    if (!(armed && strstr(D.wtxt, "LAND") && fr0g_low_batt() != 2))   // 6.7j: an unconfirmed LAND NOW can still log once it holds
        snprintf(p_wrn, sizeof(p_wrn), "%s", D.wtxt);
    (void)MODES;   // 2.16: AIR MODE / MODE entries dropped from the log (Tom: noise)
    if (batt > p_batt) {
        snprintf(v, sizeof(v), "%d.%02dV", D.cv / 100, D.cv % 100);
        (void)0;   // 3.5: BATT LOW dropped from the log (the alert covers it)
    }
    p_armed = armed;
    p_air = air;
    p_mode = mode;
    p_batt = batt;
    if (!armed)
        return;
    if (D.g10 > pk_g)
        pk_g = D.g10;
    if (D.da > pk_da)
        pk_da = D.da;
    if (D.rpm200 * 200 > pk_rpm)
        pk_rpm = D.rpm200 * 200;
    // liftoff: first real throttle after arming
    if (!lifted && D.thr >= 25) {
        lifted = true;   // 2.16: LIFTOFF no longer logged
    }
    // flight time milestones
    if (D.tenths / 600 > minute) {
        minute = D.tenths / 600;
        snprintf(v, sizeof(v), "%dMIN", minute);
        log_push(ms, "FLIGHT TIME", v, C_LAB);
    } else if (D.tenths / 600 < minute)
        minute = D.tenths / 600;
    // battery milestones (same 3.40-4.15 V scale as the gauge)
    {
        const int bp = (int)(100 * clampf((D.cv - 340) / 75.0f));
        if (bp <= 50 && batt_pct_mark > 50) {
            batt_pct_mark = 50;   // 2.16: the voltage colours cover this now
        } else if (bp <= 25 && batt_pct_mark > 25) {
            batt_pct_mark = 25;
        }
    }
    // 4.0: no punch-outs (only real, tangible events: roll, flip, spin, air mode, impact)
    (void)punch_t, (void)punch_cool, (void)low_thr_prev;
    // freefall / dive: throttle near zero for a while (logged when the throttle comes back)
    if (D.thr <= 5) {
        if (!low_t)
            low_t = ms;
    } else {
        if (low_t && ms - low_t >= 800) {
            const uint32_t d = ms - low_t;
            snprintf(v, sizeof(v), "%d.%dS", (int)(d / 1000), (int)(d % 1000) / 100);
            (void)d;   // 2.16: FREEFALL dropped (Tom)
        }
        low_t = 0;
    }
    // impact: a G spike, logged with its peak once it settles
    if (D.g10 >= 60 && ms >= imp_cool) {   // 2.16: 6 G, real hits only (3 G fired on hard turns)
        if (!imp_t)
            imp_t = ms;
        if (D.g10 > imp_peak)
            imp_peak = D.g10;
    }
    if (imp_t && (D.g10 < 40 || ms - imp_t > 600)) {
        snprintf(v, sizeof(v), "%d.%dG", imp_peak / 10, imp_peak % 10);
        log_push(ms, "IMPACT", v, C_RED);
        imp_t = 0;
        imp_peak = 0;
        imp_cool = ms + 1500;
    }
    // send it: pinned throttle for a third of a second
    if (D.thr >= 98) {
        if (!send_t)
            send_t = ms;
        if (ms - send_t > 300 && ms >= send_cool) {
            ;   // 2.16: SEND IT dropped, PUNCH OUT covers it
            send_cool = ms + 6000;
        }
    } else
        send_t = 0;
    // link dip: logged with its lowest point when it recovers
    if (D.lq < 85 && D.lq < dip_min)
        dip_min = D.lq;
    if (dip_min <= 100 && D.lq >= 95) {
        snprintf(v, sizeof(v), "%d%%", dip_min);
        log_push(ms, dip_min == 0 ? "LINK LOST" : "LINK DIP", v, dip_min < 50 ? C_RED : C_WARN);
        dip_min = 101;
    }
}

// ---------------- warnings: Betaflight's terse text -> plain English + a hint ----------------
static const struct { const char *bf, *title, *hint; } WMAP[] = {
    {"CRASH FLIP", "TURTLE MODE", "FLIP IT BACK WITH THE STICKS"},
    {"CRASHFLIP SW", "TURTLE SWITCH ON", "TURN IT OFF TO ARM"},
    {"FLIP_SWITCH", "TURTLE SWITCH ON", "TURN IT OFF TO ARM"},
    {"LOW BATTERY", "BATTERY LOW", "BRING IT HOME"},
    {"LAND NOW", "LAND NOW", "BATTERY CRITICAL"},
    {"BATT < FULL", "PACK NOT FULL", "PLUGGED IN A USED PACK?"},
    {"RXLOSS", "SIGNAL LOST", "NO LINK TO THE RADIO"},
    {"FAIL SAFE", "FAILSAFE", "LINK LOST"},
    {"FAILSAFE", "FAILSAFE", "LINK LOST"},
    {"BOXFAILSAFE", "FAILSAFE SWITCH ON", "TURN IT OFF TO ARM"},
    {"LINK QUALITY", "WEAK LINK", "TURN BACK"},
    {"RSSI LOW", "WEAK SIGNAL", "TURN BACK"},
    {"RSNR LOW", "WEAK SIGNAL", "TURN BACK"},
    {"THROTTLE", "THROTTLE UP", "LOWER THE THROTTLE TO ARM"},
    {"ANGLE", "TOO TILTED", "LEVEL THE QUAD TO ARM"},
    {"NOGYRO", "NO GYRO", "POWER CYCLE THE QUAD"},
    {"RUNAWAY", "RUNAWAY TAKEOFF", "DISARMED FOR SAFETY"},
    {"CRASH", "CRASH DETECTED", "DISARM TO RESET"},
    {"BOOTGRACE", "STARTING UP", "ONE MOMENT"},
    {"CALIB", "CALIBRATING", "KEEP IT STILL"},
    {"CLI", "CLI OPEN", "CLOSE THE CONFIGURATOR"},
    {"MSP", "USB CONNECTED", "CLOSE THE CONFIGURATOR"},
    {"CMS", "MENU OPEN", "EXIT THE OSD MENU"},
    {"ARM_SWITCH", "ARM SWITCH ON", "SWITCH IT OFF FIRST"},
    {"NOPREARM", "PREARM OFF", "FLICK PREARM FIRST"},
    {"LOAD", "CPU OVERLOAD", "LOWER THE PID LOOP"},
    {"CPU OVERLOAD", "CPU OVERLOAD", "LOWER THE PID LOOP"},
    {"REBOOT_REQD", "REBOOT NEEDED", "POWER CYCLE THE QUAD"},
    {"DSHOT_TELEM", "NO MOTOR TELEMETRY", "CHECK BIDIR DSHOT"},
    {"MOTOR_PROTO", "NO MOTOR PROTOCOL", "SET ONE IN CONFIGURATOR"},
    {"PARALYZE", "PARALYZED", "POWER CYCLE TO CLEAR"},
    {"NO_ACC_CAL", "ACCEL NOT CALIBRATED", "CALIBRATE IN CONFIGURATOR"},
    {"BEACON ON", "BEACON ON", "BUZZER ACTIVE"},
    {"NOT_DISARMED", "NOT DISARMED", "DISARM FIRST"},
};
bool wrn_ignored(const char *raw) {   // the visual beeper's "* * * *" is noise
    return strchr(raw, '*') != NULL;
}
int core_temp(const char *raw) {   // "CORE ?:  81?" -> 81, or -1 if not a core temperature warning
    const char *p = strstr(raw, "CORE");
    if (!p)
        return -1;
    for (p += 4; *p; p++)
        if (*p >= '0' && *p <= '9')
            return atoi(p);
    return -1;
}
void wrn_map(const char *raw, char *title, size_t tn, char *hint, size_t hn) {
    char k[16];
    int n = 0;
    for (const char *p = raw; *p && n < 15; p++)
        k[n++] = *p;
    k[n] = '\0';
    if (n && k[n - 1] == '<')   // ">CRASH FLIP<"
        k[--n] = '\0';
    if (k[0] == '>')
        memmove(k, k + 1, (size_t)n--);
    while (n > 0 && k[n - 1] == ' ')
        k[--n] = '\0';
    const char *kk = k;
    while (*kk == ' ')
        kk++;
    const int t = core_temp(kk);
    if (t >= 0) {
        snprintf(title, tn, "CPU OVERHEAT");
        snprintf(hint, hn, "CORE CPU TEMPERATURE %d C", t);
        return;
    }
    for (size_t i = 0; i < sizeof(WMAP) / sizeof(WMAP[0]); i++)
        if (strcmp(kk, WMAP[i].bf) == 0) {
            snprintf(title, tn, "%s", WMAP[i].title);
            snprintf(hint, hn, "%s", WMAP[i].hint);
            return;
        }
    snprintf(title, tn, "%s", kk);
    hint[0] = '\0';
}

// ---------------- frame tick ----------------
static int64_t first_arm_ms = -1;
// ---------------- boot screen (once per pack, until arming) ----------------
fr0g_boot_t BOOT;
static uint32_t boot_ms;
static void boot_update(uint32_t ms, bool armed) {
    const uint32_t t = ms - boot_ms;
    BOOT.show = !armed && t < 8000;   // 4.1: the boot console runs ~7.6 s
    BOOT.visible = (int)(t / 280) - 1;   // lines type in one after another
    BOOT.ms0 = boot_ms;
    const char *nm = D.name;
    if (nm[0] == 'M' && nm[1] == 'K')
        nm += nm[2] == '.' ? 3 : 2;
    const char *model = !strcmp(nm, "4-1") ? "AIR65" : !strcmp(nm, "4-2") ? "MOBULA 6" : !strcmp(nm, "5-1") ? "MOBULA 8"
                      : !strcmp(nm, "6-1") ? "ANGEL 35" : !strcmp(nm, "6-2") ? "BEE35" : "";
    snprintf(BOOT.title, sizeof(BOOT.title), "fr0gOS %s", FR0G_VERSION);
    snprintf(BOOT.craft, sizeof(BOOT.craft), "%s  %s", nm, model);
    int n = 0;
    snprintf(BOOT.line[n], sizeof(BOOT.line[n]), "RADIO LINK");
    snprintf(BOOT.val[n], sizeof(BOOT.val[n]), D.lq > 0 ? "OK %d%%" : "WAIT", D.lq);
    BOOT.ok[n++] = D.lq > 0 ? 1 : 0;
    snprintf(BOOT.line[n], sizeof(BOOT.line[n]), "BATTERY");
    snprintf(BOOT.val[n], sizeof(BOOT.val[n]), "%d.%02dV %s", D.cv / 100, D.cv % 100, D.cv >= 370 ? "OK" : D.cv >= 330 ? "LOW" : "USB");
    BOOT.ok[n++] = D.cv >= 370 ? 2 : 0;
    snprintf(BOOT.line[n], sizeof(BOOT.line[n]), "ATTITUDE");
    snprintf(BOOT.val[n], sizeof(BOOT.val[n]), D.att_ok ? "OK" : "OLD FC FW");
    BOOT.ok[n++] = D.att_ok ? 2 : 0;
    snprintf(BOOT.line[n], sizeof(BOOT.line[n]), "HUD LINK");
    snprintf(BOOT.val[n], sizeof(BOOT.val[n]), "OK");
    BOOT.ok[n++] = 2;
    if (D.lq > 0)
        BOOT.ok[0] = 2;
    BOOT.n = n;
}
static bool in_view;
static int cpu_file(const char *name, int set) {   // the processor's clock settings, kHz; set = 0 reads
    char p[96];
    int v = 0;
    snprintf(p, sizeof(p), "/sys/devices/system/cpu/cpu0/cpufreq/%s", name);
    FILE *f = fopen(p, set ? "w" : "r");
    if (!f)
        return 0;
    if (set)
        fprintf(f, "%d", set);
    else if (fscanf(f, "%d", &v) != 1)
        v = 0;
    fclose(f);
    return v;
}
bool fr0g_hud_in_view(void) { return in_view; }
// 7.2: what the rest of the goggles does while the HUD is up. Only changes are drawn, and the processor runs at its full 1.1 GHz
// instead of waiting to be asked; in the menus it goes back to saving power
static void set_view(bool on) {
    lvgl_partial_refresh(on);
    if (on == in_view)
        return;
    in_view = on;
    static int slow, fast;   // kHz
    if (!fast)
        slow = cpu_file("scaling_min_freq", 0), fast = cpu_file("cpuinfo_max_freq", 0);
    if (slow > 0 && fast > slow)
        cpu_file("scaling_min_freq", on ? fast : slow);   // the goggles' own overheating limit still wins
}

// Real numbers from real flights: every 10 s, how often the HUD was drawn and what it cost
static struct {
    uint32_t n, late, gap_max, think, draw, draw_max, whole;
    uint32_t outside_max, think_max, transitions;
    bool armed;
    uint64_t px, t0, last, cpu;
} perf;
static uint64_t cpu_us(void) {   // what this thread has really worked, without the time it was made to wait
    struct timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return (uint64_t)t.tv_sec * 1000000 + (uint64_t)t.tv_nsec / 1000;
}
static uint64_t cpu_from;
static uint64_t now_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000 + (uint64_t)t.tv_nsec / 1000;
}
static void perf_note(uint64_t a, uint64_t b, uint64_t c) {   // started, worked out, drawn
    const uint32_t gap = perf.last ? (uint32_t)(c - perf.last) : 0, d = (uint32_t)(c - b);
    const uint32_t outside = perf.last && a > perf.last ? (uint32_t)(a - perf.last) : 0;
    const bool armed = (D.flags & 1) != 0;
    if (perf.n && perf.armed != armed) perf.transitions++;
    perf.armed = armed;
    if (outside > perf.outside_max) perf.outside_max = outside;
    if (b - a > perf.think_max) perf.think_max = (uint32_t)(b - a);
    fr0g_beat[ALIVE_HUD]++;
    perf.last = c, perf.t0 = perf.t0 ? perf.t0 : c, perf.cpu += cpu_us() - cpu_from;
    perf.n++, perf.late += gap > 25000, perf.gap_max = gap > perf.gap_max ? gap : perf.gap_max;
    perf.think += (uint32_t)(b - a), perf.draw += d, perf.draw_max = d > perf.draw_max ? d : perf.draw_max, perf.px += lvgl_handed_px();
    if (c - perf.t0 < 10000000u)
        return;
    const uint32_t n = perf.n;
    fr0g_note("/mnt/extsd/AR/hud.txt", "HUD %.1f times/s, longest gap %u ms, late %u | work it out %u us, draw and copy %u us (worst %u) | real work %u us, whole pictures %u%% | %u%% of the screen touched | cpu %d MHz | %s, %s | before HUD max %u us, calculation max %u us, arm transitions %u\n",
              (n - 1) * 1e6 / (double)(c - perf.t0), perf.gap_max / 1000, perf.late, perf.think / n, perf.draw / n, perf.draw_max, (unsigned)(perf.cpu / n), perf.whole * 100 / n,
              (unsigned)(perf.px * 100 / n / (uint64_t)(lv_disp_get_hor_res(NULL) * lv_disp_get_ver_res(NULL))),
              cpu_file("scaling_cur_freq", 0) / 1000, armed ? "armed" : "on the ground", lv_disp_get_hor_res(NULL) > 1400 ? "1080p" : "720p",
              perf.outside_max, perf.think_max, perf.transitions);
    memset(&perf, 0, sizeof(perf));
}
static void hud_tick(lv_timer_t *tm);
static void tick(lv_timer_t *tm) {
    const uint64_t a = now_us();
    cpu_from = cpu_us();
    if (in_view && !BOOT.show && lvgl_is_partial() && fr0g_ar_fighting() && fr0g_menu_slim()) {   // 10.4: while he shoots, the game has the processor. The bars are worked out and drawn 15 times a second
        static uint32_t last;
        const uint32_t ms = now_ms();
        if (ms - last < 62) {
            fr0g_tlm_tick(ms);
            fr0g_gimbal_tick(ms);
            lvgl_partial_refresh(true);
            static uint32_t st;
            if (ms - st >= 31 && fr0g_apex_sticks(ms)) {   // 11.5: but the sticks go on, 30 times a second
                st = ms;
                if (!lvgl_nothing_to_do())
                    lv_refr_now(lv_disp_get_default());
            }
            return;
        }
        last = ms;
    }
    {   // 7.4: everything is worked out and drawn 30 times a second; in between, only the sticks move
        static bool between;
        between = !between && in_view && !BOOT.show && lvgl_is_partial();
        if (between) {
            const uint32_t ms = now_ms();
            fr0g_tlm_tick(ms);
            fr0g_gimbal_tick(ms);
            lvgl_partial_refresh(true);   // the screen shift, and live AR starting
            if (fr0g_apex_sticks(ms)) {
                const uint64_t b = now_us();
                if (!lvgl_nothing_to_do())
                    lv_refr_now(lv_disp_get_default());
                perf_note(a, b, now_us());
            }
            return;
        }
    }
    hud_tick(tm);
    if (!in_view) {
        memset(&perf, 0, sizeof perf);
        return;
    }
    const uint64_t b = now_us();
    lv_refr_now(lv_disp_get_default());   // now, not up to 10 ms later
    perf.whole++;
    perf_note(a, b, now_us());
}
static void hud_tick(lv_timer_t *tm) {
    const uint32_t ms = now_ms();
    {   // adapt the HUD rate to the measured redraw cost: 60 a second unless this goggle can't keep up
        static uint32_t adapt_ms = 0;
        if (tm && ms - adapt_ms > 500) {
            adapt_ms = ms;
            int want = (int)(render_ms * 2.2f + 2);
            want = want < 16 ? 16 : want > 22 ? 22 : want;   // 7.4: only every other one is a whole picture
            if (want < (int)tm->period - 2 || want > (int)tm->period)
                lv_timer_set_period(tm, (uint32_t)want);
        }
    }
    fr0g_tlm_tick(ms);
    fr0g_gimbal_tick(ms);
    fr0g_otxt_tick(ms);
    // hold the HUD through short video/OSD dropouts instead of blinking it off
    const bool live = seen_ms && (int32_t)(ms - seen_ms) < 3000;
    set_view(live && g_app_state == APP_STATE_VIDEO);
    static uint32_t prev_seen = 0;
    if (seen_ms != prev_seen) {
        if (!prev_seen || seen_ms - prev_seen > 8000) {
            // first contact, or the quad was unplugged for a while: new pack, new flight, boot screen
            first_arm_ms = -1;
            n_ev = 0;
            boot_ms = seen_ms;
        }
        prev_seen = seen_ms;
    }
    fr0g_own_osd = live;
    {
        const bool an_src = g_source_info.source == SOURCE_AV_MODULE;
        for (int f = 0; f < 2; f++)
            if (diag[f]) {
                const bool sh = an_src && !live;
                if (sh) {
                    char t[160];
                    snprintf(t, sizeof(t), "fr0gOS %s\nANALOG\nNO ELRS\nTELEMETRY\n\nframes %d\nfr0g %d\nlast %s%02X", FR0G_VERSION,
                             fr0g_tlm_frames, fr0g_tlm_fr0g, fr0g_tlm_last_type < 0 ? "--" : "0x",
                             fr0g_tlm_last_type < 0 ? 0 : fr0g_tlm_last_type);
                    if (strcmp(lv_label_get_text(diag[f]), t))
                        lv_label_set_text(diag[f], t);
                }
                if (lv_obj_has_flag(diag[f], LV_OBJ_FLAG_HIDDEN) == sh) {
                    if (sh)
                        lv_obj_clear_flag(diag[f], LV_OBJ_FLAG_HIDDEN);
                    else
                        lv_obj_add_flag(diag[f], LV_OBJ_FLAG_HIDDEN);
                }
            }
    }
    if (!live) {
        fr0g_apex_tick(ms, -1, false);
        fr0g3_tick(ms, false);
        return;
    }

    const bool armed = D.flags & 1;
    if (armed && first_arm_ms < 0)
        first_arm_ms = ms;
    boot_update(ms, armed);
    const int64_t card_t = first_arm_ms < 0 ? -1 : (int64_t)ms - first_arm_ms - 10000;   // 4.1: ten seconds after the first arm
    log_events(ms);
    fr0g_events(ms, armed);
    fr0g_batt_update(ms);
    fr0g3_tick(ms, true);
    fr0g_apex_tick(ms, card_t, true);
}

// ---------------- hidden-cell decoder ----------------
static int dec(uint16_t ch) {
    if (ch < 0x100)
        return 0;
    const int v = (int)ch - 0x100 - 0x30;
    return v < 0 ? 0 : v > 199 ? 199 : v;
}

uint16_t fr0g_hud_filter(int row, int col, uint16_t ch, const uint16_t *rb) {
    if (row == ROW - 1) {
        if (col < 11 && rb[0] == 0x100 + 0xFB) {
            if (col == 0) {
                D.roll = dec(rb[1]) * 200 + dec(rb[2]) - 1800;
                D.pitch = -(dec(rb[3]) * 200 + dec(rb[4]) - 1800);   // Betaflight: nose down positive; HUD: nose up positive
                for (int i = 0; i < 4; i++)
                    D.mot[i] = dec(rb[5 + i]) * 250;
                D.disarm_reason = dec(rb[9]);
                D.temp_c = dec(rb[10]);   // fr0gOS 3.5 FC: core temperature (older FCs: 0 = unknown)
                D.att_ok = true;
            }
            return 0x20;
        }
        return ch;
    }
    if (row != ROW)
        return ch;
    if (col >= STK_COL && col < STK_COL + STK_LEN && rb[STK_COL] == MARK_STK) {
        if (col == STK_COL)
            for (int i = 0; i < 4; i++)
                D.stk[i] = dec(rb[STK_COL + 1 + i]);
        return 0x20;
    }
    if (col >= WRN_COL && col < WRN_COL + WRN_LEN && rb[WRN_COL] == MARK_WRN) {
        if (col == WRN_COL) {
            D.wsev = dec(rb[WRN_COL + 1]);
            char t[16];
            int n = 0;
            for (int i = 0; i < 15; i++) {
                const int c = rb[WRN_COL + 2 + i] & 0xFF;
                t[n++] = (c >= 0x20 && c < 0x7F) ? (char)c : ' ';
            }
            while (n > 0 && t[n - 1] == ' ')
                n--;
            int b0 = 0;
            while (b0 < n && t[b0] == ' ')
                b0++;
            t[n] = '\0';
            memcpy(D.wtxt, t + b0, (size_t)(n - b0 + 1));
        }
        return 0x20;
    }
    if (col >= DAT_COL && col < DAT_COL + DAT_LEN && rb[DAT_COL] == MARK_DAT) {
        if (col == DAT_COL) {
            const uint16_t *p = rb + DAT_COL;
            D.cv = dec(p[1]) * 200 + dec(p[2]);
            fr0g_batt_seen();
            D.da = dec(p[3]) * 200 + dec(p[4]);
            D.mah = dec(p[5]) * 200 + dec(p[6]);
            D.lq = dec(p[7]);
            D.thr = dec(p[8]);
            D.rpm200 = dec(p[9]);
            D.g10 = dec(p[10]);
            D.tenths = dec(p[11]) * 200 + dec(p[12]);
            D.flags = dec(p[13]);
            int n = 0;
            for (int i = 0; i < 6; i++) {
                const int c = p[14 + i] & 0xFF;
                if (c > 0x20 && c < 0x7F)
                    D.name[n++] = (char)c;
                else if (c == 0x20 && n)
                    D.name[n++] = ' ';
            }
            while (n > 0 && D.name[n - 1] == ' ')
                n--;
            D.name[n] = '\0';
            D.analog = false;
            seen_ms = now_ms();
        }
        return 0x20;
    }
    return ch;
}

void fr0g_hud_seen(void) { seen_ms = now_ms(); }
void fr0g_log(uint32_t ms, const char *e, const char *v) { log_push(ms, e, v, lv_color_hex(0xF2F4F7)); }
void fr0g_log_c(uint32_t ms, const char *e, const char *v, lv_color_t c) { log_push(ms, e, v, c); }
// armed quad with fresh HUD data in the last 10 s (also covers a brief video/telemetry dropout)
bool fr0g_hud_flying(void) {
    static uint32_t last_armed = 0;
    const uint32_t ms = now_ms();
    if ((D.flags & 1) && (int32_t)(ms - seen_ms) < 3000)
        last_armed = ms ? ms : 1;
    return last_armed && ms - last_armed < 10000;
}

// ---- battery colour ramp (fr0gOS 2.14), shared by every theme
static float batt_cv = -1;
static int batt_lvl = 0;
void fr0g_batt_update(uint32_t ms) {
    static uint32_t last = 0;
    const float dt = (ms - last < 500) ? (ms - last) / 1000.0f : 0;
    last = ms;
    if (D.cv < 250) {   // no pack / USB
        batt_cv = -1;
        batt_lvl = 0;
        return;
    }
    if (batt_cv < 0)
        batt_cv = D.cv;
    // ~1.5 s smoothing going down (sag), faster coming back up
    const float k = D.cv < batt_cv ? dt / 1.5f : dt / 0.4f;
    batt_cv += (D.cv - batt_cv) * (k > 1 ? 1 : k);
    // 3 cV hysteresis so the colour doesn't chatter on a threshold
    static const int TH[3] = {370, 350, 330};
    int lv = 0;
    const int sooner = 10 * fr0g_menu_v(MN_LOWV);   // 11.4: the menu can have the last two come earlier, never later
    for (int i = 0; i < 3; i++)
        if (batt_cv < TH[i] + (i ? sooner : 0) - (batt_lvl > i ? -3 : 0))
            lv = i + 1;
    batt_lvl = lv;
}
int fr0g_batt_level(void) { return batt_lvl; }
float fr0g_batt_cv(void) { return batt_cv / 100.0f; }
// 6.9l: battery packet freshness for the centre dot (same clock as now_ms)
static volatile uint32_t batt_seen_ms;
static volatile bool batt_seen_any;
void fr0g_batt_seen(void) { batt_seen_ms = now_ms(), batt_seen_any = true; }
uint32_t fr0g_batt_age_ms(void) { return batt_seen_any ? now_ms() - batt_seen_ms : UINT32_MAX; }
lv_color_t fr0g_batt_col(lv_color_t base, uint32_t ms) {
    switch (batt_lvl) {
    case 1:
        return lv_color_hex(0xFFD21F);
    case 2:
        return lv_color_hex(0xFF8A1F);
    case 3:
        (void)ms;
        return lv_color_hex(0xFF2A2A);   // 4.1: steady, no flashing
    default:
        return base;
    }
}
