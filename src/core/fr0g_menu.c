/*
 * fr0gOS 7.1, bigger in 10.4, and in 11.4 with pages: the start menu. Not armed, throttle down and the right stick held right for a second opens it; up and down picks a line, left and
 * right changes it or goes into a page; let go and it closes. Arming shuts it.
 *
 * That stick position was picked because Betaflight has no command on it and HDZero's transmitter only listens to it with
 * its own menu already open. The yaw stick stays in the middle all the time: every one of Betaflight's own commands wants it to a side.
 * Everything changes as you pick, so you see what you get. The choices are kept on the SD card, the goggles' own settings where the goggles keep them.
 */
#include "fr0g_menu.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include <minIni.h>

#include "battery.h"
#include "driver/beep.h"
#include "driver/hardware.h"
#include "driver/nct75.h"
#include "driver/screen.h"
#include "fr0g_hud_int.h"
#include "fr0g_race_ui.h"
#include "settings.h"
#include "ui/page_common.h"
#include "ui/page_fans.h"
#include "util/sdcard.h"

#define LOW(v)  ((v) < -0.70f)
#define MID(v)  (fabsf(v) < 0.35f)
#define OFF_ON {"OFF", "ON"}
static const struct {
    const char *key, *val[7], *what[4];   // what: one for all of them, or one for each
    uint8_t n, first;
} OPT[MN_ROWS] = {
    [MN_MODE] = {"mode", {"JUST FLY", "DOOM", "RACE"}, {"NO GAME: JUST YOU AND THE QUAD", "MONSTERS IN YOUR HOUSE", "SET START GATE IN RACE. FINISH AT 81"}, 3, MODE_FLY},
    [MN_THEME] = {"theme", {"RETRO", "APEX"}, {"HOW THE BARS BESIDE THE PICTURE LOOK. RACING IS APEX"}, 2, THEME_RETRO},
    [MN_MUSIC] = {"doom_music", OFF_ON, {"DOOM'S LEVEL MUSIC"}, 2, 0},
    [MN_SKILL] = {"skill", {"EASY", "NORMAL", "HARD", "NIGHTMARE"}, {"THEY HURT LESS AND SHOOT LESS", "THE WAY IT SHOULD BE", "THEY HURT AND SHOOT MORE, AND COME BACK SOONER", "GOOD LUCK"}, 4, 1},
    [MN_BOSS] = {"boss", {"FROM THE START", "AFTER 5 KILLS", "AFTER 10 KILLS", "AFTER 20 KILLS"}, {"WHEN THE BOSS COMES"}, 4, BOSS_10},
    [MN_GOD] = {"iddqd", OFF_ON, {"GOD MODE: NOTHING CAN HURT YOU"}, 2, 0},
    [MN_GUNS] = {"idkfa", OFF_ON, {"ALL WEAPONS AND FULL AMMO FROM THE START"}, 2, 0},
    [MN_AMMO] = {"ammo", OFF_ON, {"YOUR GUNS NEVER RUN DRY"}, 2, 0},
    [MN_AUTO] = {"auto", OFF_ON, {"FIRES BY ITSELF AT WHOEVER IS IN YOUR SIGHTS"}, 2, 0},
    [MN_SLIM] = {"slim", {"FULL", "SLIM"}, {"SLIM: STICKS AND WHAT YOU NEED. A SMOOTHER GAME"}, 2, 1},
    [MN_RSOUND] = {"race_sound", OFF_ON, {"A BEEP AT EVERY CHECKPOINT"}, 2, 1},
    [MN_POPUP] = {"split", {"0.8 S", "1.2 S", "2 S"}, {"TIME ALONE AT THE BOTTOM"}, 3, 1},
    [MN_GATE] = {"race_gate", {"80 ESTIMATE", "80 + 88  1 M", "80 + 88  1.5 M", "80 + 88  FILE"},
        {"ONE SHEET. A CLOSE TURN CAN TRIGGER IT", "88 ONE METRE BEYOND 80, BOTH FACING YOU",
         "88 1.5 METRES BEYOND 80, BOTH FACING YOU", "DISTANCE FROM AR/START_GATE.TXT"}, 4, 1},
    [MN_CROSS] = {"crosshair", {"OFF", "ON"}, {"THE CROSS IN THE MIDDLE WHEN YOU AREN'T SHOOTING"}, 2, 1},
    [MN_TIMER] = {"timer", {"OFF", "2 MIN", "3 MIN", "4 MIN", "5 MIN", "6 MIN", "8 MIN"}, {"BEEPS WHEN YOU HAVE BEEN IN THE AIR THIS LONG"}, 7, 0},
    [MN_LOWV] = {"lowv", {"NORMAL", "EARLIER", "EARLIEST"}, {"WHEN THE QUAD'S BATTERY IS CALLED LOW", "0.1 V A CELL SOONER", "0.2 V A CELL SOONER"}, 3, 0}};
static const int TIMER_S[7] = {0, 120, 180, 240, 300, 360, 480};

// ---- the goggles' own settings: the same ones as in HDZero's pages, kept where those keep them
enum { SY_OLED, SY_BRIGHT, SY_CONTRAST, SY_COLOUR, SY_DARK, SY_FAN, SY_VOLT, SY_ALARM, SY_REC, SY_QUAL, SY_SOUND, SY_N };
static const struct { int lo, hi, step; const char *what; } SYS[SY_N] = {
    [SY_OLED] = {MIN_SCREEN_BRIGHTNESS, MAX_SCREEN_BRIGHTNESS, 1, "THE SCREENS THEMSELVES"},
    [SY_BRIGHT] = {0, 78, 3, "THE CAMERA'S PICTURE"},
    [SY_CONTRAST] = {0, 47, 2, "THE CAMERA'S PICTURE"},
    [SY_COLOUR] = {0, 47, 2, "THE CAMERA'S PICTURE"},
    [SY_DARK] = {0, 4, 1, "SCREENS OFF WHEN THE GOGGLES LIE STILL THIS LONG"},
    [SY_FAN] = {0, MAX_FAN_TOP, 1, "AUTO FOLLOWS THE HEAT. HIGHER IS LOUDER AND COOLER"},
    [SY_VOLT] = {2800, 4200, 50, "THE GOGGLES' OWN BATTERY, A CELL"},
    [SY_ALARM] = {0, 2, 1, "HOW THE GOGGLES SAY THEIR BATTERY IS LOW"},
    [SY_REC] = {0, 1, 1, "AUTO RECORDS AS SOON AS THERE IS A PICTURE"},
    [SY_QUAL] = {0, 2, 1, "FROM THE NEXT RECORDING. SMALLER FILES LOOK WORSE"},
    [SY_SOUND] = {0, 1, 1, "FROM THE NEXT RECORDING"}};
static int sys_get(int i) {
    switch (i) {
    case SY_OLED: return g_setting.image.oled;
    case SY_BRIGHT: return g_setting.image.brightness;
    case SY_CONTRAST: return g_setting.image.contrast;
    case SY_COLOUR: return g_setting.image.saturation;
    case SY_DARK: return g_setting.image.auto_off;
    case SY_FAN: return g_setting.fans.auto_mode ? 0 : g_setting.fans.top_speed;
    case SY_VOLT: return g_setting.power.voltage;
    case SY_ALARM: return g_setting.power.warning_type;
    case SY_REC: return g_setting.record.mode_manual;
    case SY_QUAL: return g_setting.record.bitrate_scale;
    default: return g_setting.record.audio;
    }
}
static uint32_t sys_new;   // which ones are to be kept
static void sys_set(int i, int v) {
    sys_new |= 1u << i;
    switch (i) {
    case SY_OLED: g_setting.image.oled = (uint8_t)v, screen.brightness((uint8_t)v); break;
    case SY_BRIGHT: g_setting.image.brightness = (uint8_t)v, Set_Brightness((uint8_t)v); break;
    case SY_CONTRAST: g_setting.image.contrast = (uint8_t)v, Set_Contrast((uint8_t)v); break;
    case SY_COLOUR: g_setting.image.saturation = (uint8_t)v, Set_Saturation((uint8_t)v); break;
    case SY_DARK: g_setting.image.auto_off = (uint8_t)v; break;
    case SY_FAN:   // the goggles pick it up by themselves, and still take over when it gets too hot
        g_setting.fans.auto_mode = !v;
        if (v)
            g_setting.fans.top_speed = (uint8_t)v, g_setting.fans.left_speed = g_setting.fans.right_speed = (uint8_t)(MIN_FAN_SIDE + (MAX_FAN_SIDE - MIN_FAN_SIDE) * (v - 1) / (MAX_FAN_TOP - 1));
        break;
    case SY_VOLT: g_setting.power.voltage = v; break;
    case SY_ALARM: g_setting.power.warning_type = v; break;
    case SY_REC: g_setting.record.mode_manual = v; break;
    case SY_QUAL: g_setting.record.bitrate_scale = v; break;
    default: g_setting.record.audio = v; break;
    }
}
static void sys_keep(void) {   // when the menu closes, and only what was changed: this is the goggles' own memory chip
#define KEEP(bit, part, key, val) if (sys_new & 1u << (bit)) ini_putl(part, key, val, SETTING_INI)
#define KEEPB(bit, part, key, val) if (sys_new & 1u << (bit)) settings_put_bool(part, key, val)
    KEEP(SY_OLED, "image", "oled", g_setting.image.oled);
    KEEP(SY_BRIGHT, "image", "brightness", g_setting.image.brightness);
    KEEP(SY_CONTRAST, "image", "contrast", g_setting.image.contrast);
    KEEP(SY_COLOUR, "image", "saturation", g_setting.image.saturation);
    KEEP(SY_DARK, "image", "auto_off", g_setting.image.auto_off);
    KEEPB(SY_FAN, "fans", "auto", g_setting.fans.auto_mode);
    KEEP(SY_FAN, "fans", "top_speed", g_setting.fans.top_speed);
    KEEP(SY_FAN, "fans", "left_speed", g_setting.fans.left_speed);
    KEEP(SY_FAN, "fans", "right_speed", g_setting.fans.right_speed);
    KEEP(SY_VOLT, "power", "voltage_mv", g_setting.power.voltage);
    KEEP(SY_ALARM, "power", "warning_type", g_setting.power.warning_type);
    KEEPB(SY_REC, "record", "mode_manual", g_setting.record.mode_manual);
    KEEP(SY_QUAL, "record", "bitrate_scale", g_setting.record.bitrate_scale);
    KEEPB(SY_SOUND, "record", "audio", g_setting.record.audio);
    sys_new = 0;
}
static void sys_text(int i, char *t, size_t n) {
    const int v = sys_get(i);
    static const char *const AL[3] = {"BEEP", "ON SCREEN", "BOTH"}, *const Q[3] = {"FULL", "HALF SIZE", "QUARTER SIZE"};
    switch (i) {
    case SY_DARK: v == 4 ? snprintf(t, n, "NEVER") : snprintf(t, n, "%d MIN", v * 2 + 1); break;
    case SY_FAN: v ? snprintf(t, n, "%d", v) : snprintf(t, n, "AUTO"); break;
    case SY_VOLT: snprintf(t, n, "%d.%02d V", v / 1000, v % 1000 / 10); break;
    case SY_ALARM: snprintf(t, n, "%s", AL[v < 0 || v > 2 ? 0 : v]); break;
    case SY_REC: snprintf(t, n, v ? "BY HAND" : "AUTO"); break;
    case SY_QUAL: snprintf(t, n, "%s", Q[v < 0 || v > 2 ? 0 : v]); break;
    case SY_SOUND: snprintf(t, n, v ? "ON" : "OFF"); break;
    default: snprintf(t, n, "%d", v - SYS[i].lo); break;
    }
}

// ---- the pages
typedef enum { K_END, K_BACK, K_PAGE, K_OPT, K_SYS, K_INFO, K_WIPE } kind_t;
enum { PG_HOME, PG_DOOM, PG_RACE, PG_TIMES, PG_FLIGHT, PG_HUD, PG_SCREEN, PG_REC, PG_GOGGLES, PG_INFO, PG_N };
enum { IN_FW, IN_CARD, IN_BATT, IN_HEAT, IN_QUAD, IN_RADIO };
typedef struct { uint8_t kind, i; const char *name, *what; } line_t;
#define BACK {K_BACK, 0, "< BACK", "TO THE PAGE BEFORE"}
static const struct { const char *name; uint8_t up; line_t l[MENU_LINES + 1]; } PAGE[PG_N] = {
    [PG_HOME] = {"fr0gOS", PG_HOME, {
        {K_OPT, MN_MODE, "MODE", 0},
        {K_PAGE, PG_DOOM, "DOOM", "SKILL, BOSS, CHEATS, MUSIC"},
        {K_PAGE, PG_RACE, "RACE", "TRACKS, TIMES, BEEPS"},
        {K_PAGE, PG_FLIGHT, "FLIGHT", "TIMER AND BATTERY WARNINGS"},
        {K_PAGE, PG_HUD, "HUD", "THEME AND WHAT IS ON SCREEN"},
        {K_PAGE, PG_SCREEN, "SCREEN", "BRIGHTNESS, CONTRAST, COLOUR"},
        {K_PAGE, PG_REC, "RECORDING", "WHEN, HOW GOOD, WITH SOUND"},
        {K_PAGE, PG_GOGGLES, "GOGGLES", "FAN AND BATTERY"},
        {K_PAGE, PG_INFO, "STATUS", "CARD SPACE, VOLTS, HEAT, RADIO"}}},
    [PG_DOOM] = {"DOOM", PG_HOME, {BACK, {K_OPT, MN_SKILL, "SKILL", 0}, {K_OPT, MN_BOSS, "BOSS", 0}, {K_OPT, MN_MUSIC, "MUSIC", 0}, {K_OPT, MN_SLIM, "HUD IN A FIGHT", 0}, {K_OPT, MN_AUTO, "AUTO SHOOT", 0},
        {K_OPT, MN_AMMO, "ENDLESS AMMO", 0}, {K_OPT, MN_GOD, "IDDQD", 0}, {K_OPT, MN_GUNS, "IDKFA", 0}}},
    [PG_RACE] = {"RACE", PG_HOME, {BACK, {K_OPT, MN_GATE, "START GATE", 0}, {K_OPT, MN_POPUP, "TIME POPUP", 0}, {K_OPT, MN_RSOUND, "BEEPS", 0}, {K_PAGE, PG_TIMES, "BEST TIMES", "THE FIVE FASTEST RUNS OF YOUR LAST TRACK"},
        {K_WIPE, 0, "FORGET TRACKS", "WIPES ALL TRACKS AND THEIR TIMES"}}},
    [PG_TIMES] = {"BEST TIMES", PG_RACE, {BACK, {K_INFO, 10, "1", 0}, {K_INFO, 11, "2", 0}, {K_INFO, 12, "3", 0}, {K_INFO, 13, "4", 0}, {K_INFO, 14, "5", 0}, {K_INFO, 16, "BEST POSSIBLE", 0}, {K_INFO, 15, "TRACK", 0}, {K_INFO, 17, "TRACKS", 0}}},
    [PG_FLIGHT] = {"FLIGHT", PG_HOME, {BACK, {K_OPT, MN_TIMER, "FLIGHT TIMER", 0}, {K_OPT, MN_LOWV, "LOW BATTERY CALL", 0}}},
    [PG_HUD] = {"HUD", PG_HOME, {BACK, {K_OPT, MN_THEME, "THEME", 0}, {K_OPT, MN_CROSS, "CROSSHAIR", 0}, {K_OPT, MN_SLIM, "HUD IN A FIGHT", 0}}},
    [PG_SCREEN] = {"SCREEN", PG_HOME, {BACK, {K_SYS, SY_OLED, "SCREEN BRIGHTNESS", 0}, {K_SYS, SY_BRIGHT, "PICTURE BRIGHTNESS", 0}, {K_SYS, SY_CONTRAST, "CONTRAST", 0}, {K_SYS, SY_COLOUR, "COLOUR", 0}, {K_SYS, SY_DARK, "SCREEN OFF AFTER", 0}}},
    [PG_REC] = {"RECORDING", PG_HOME, {BACK, {K_SYS, SY_REC, "START", 0}, {K_SYS, SY_QUAL, "QUALITY", 0}, {K_SYS, SY_SOUND, "SOUND", 0}, {K_INFO, IN_CARD, "CARD SPACE LEFT", 0}}},
    [PG_GOGGLES] = {"GOGGLES", PG_HOME, {BACK, {K_SYS, SY_FAN, "FAN", 0}, {K_SYS, SY_VOLT, "BATTERY LOW AT", 0}, {K_SYS, SY_ALARM, "BATTERY WARNING", 0}, {K_INFO, IN_BATT, "BATTERY NOW", 0}, {K_INFO, IN_HEAT, "HEAT", 0}}},
    [PG_INFO] = {"STATUS", PG_HOME, {BACK, {K_INFO, IN_QUAD, "QUAD", 0}, {K_INFO, IN_RADIO, "RADIO", 0}, {K_INFO, IN_BATT, "GOGGLES BATTERY", 0}, {K_INFO, IN_HEAT, "GOGGLES HEAT", 0}, {K_INFO, IN_CARD, "CARD SPACE LEFT", 0}, {K_INFO, IN_FW, "FIRMWARE", 0}}}};
static int lines(int page) {
    int n = 0;
    while (n < MENU_LINES && PAGE[page].l[n].kind != K_END)
        n++;
    return n;
}
static bool reading(int page) {
    for (int i = 0; i < MENU_LINES; i++) {
        const int k = PAGE[page].l[i].kind;
        if (k != K_BACK && k != K_INFO && k != K_END)
            return false;
    }
    return true;
}
static uint32_t idle_ms(const menu_t *m) { return reading(m->page) ? MENU_READ_MS : MENU_IDLE_MS; }
static volatile uint32_t wipes;

bool menu_step(menu_t *m, uint32_t ms, const float *st, bool armed, uint32_t boot) {
    if (boot != m->boot)   // a quad has just been powered up
        m->boot = boot, m->open = m->centred = false, m->hold = 0;
    if (armed || !boot || !st) {
        if (armed || !boot || ms - m->idle >= idle_ms(m))
            m->open = false;
        m->hold = 0;
        return false;
    }
    const bool safe = LOW(st[1]) && MID(st[0]);   // throttle down, and the rudder left alone
    const int side = !safe || !MID(st[3]) ? 0 : st[2] > 0.70f ? 1 : st[2] < -0.70f ? -1 : 0, up = !safe || !MID(st[2]) ? 0 : st[3] > 0.70f ? 1 : st[3] < -0.70f ? -1 : 0;
    const bool rest = MID(st[2]) && MID(st[3]);
    if (rest)
        m->centred = true;
    if (!m->open) {
        if (side != 1 || !m->centred)
            return m->hold = 0, false;
        if (!m->hold)
            m->hold = ms ? ms : 1;
        if (ms - m->hold >= MENU_HOLD_MS)
            m->open = true, m->centred = false, m->hold = 0, m->idle = ms, m->again = ms + 100000, m->page = PG_HOME, m->row = m->sure = 0;   // still held right: that isn't a choice yet
        return false;
    }
    if (!rest)
        m->idle = ms;
    bool changed = false;
    if ((side || up) && (m->centred || (int32_t)(ms - m->again) >= 0)) {
        const bool fresh = m->centred;
        m->again = ms + (fresh ? 400 : 130), m->centred = false;
        const int n = lines(m->page);
        const line_t *l = &PAGE[m->page].l[m->row];
        if (up) {
            m->sure = 0;
            do
                m->row = (m->row + n - up) % n;
            while (PAGE[m->page].l[m->row].kind == K_INFO);
        } else if (l->kind == K_PAGE || l->kind == K_BACK) {   // the stick has to be let go in between: never two pages at once
            if (fresh && (l->kind == K_BACK || side > 0)) {
                const int from = m->page;
                m->page = l->kind == K_BACK ? PAGE[from].up : l->i, m->row = m->sure = 0;
                if (l->kind == K_BACK) {   // back on the line it came from
                    for (int i = 0; i < lines(m->page); i++)
                        if (PAGE[m->page].l[i].kind == K_PAGE && PAGE[m->page].l[i].i == from)
                            m->row = i;
                } else if (!reading(m->page))
                    m->row = 1;
            }
        } else if (l->kind == K_WIPE) {
            if (fresh && m->sure < 2)
                m->sure = side > 0 ? m->sure + 1 : 0, wipes += m->sure == 2;
        } else if (l->kind == K_OPT) {
            const int k = OPT[l->i].n, was = m->v[l->i], now = k == 2 ? (fresh ? !was : was) : was + side < 0 ? 0 : was + side >= k ? k - 1 : was + side;
            if (now != was)
                m->v[l->i] = (uint8_t)now, changed = true;
        } else if (l->kind == K_SYS) {
            const int was = sys_get(l->i), lo = SYS[l->i].lo, hi = SYS[l->i].hi;
            int now = lo == 0 && hi == 1 ? (fresh ? !was : was) : was + side * SYS[l->i].step;
            now = now < lo ? lo : now > hi ? hi : now;
            if (now != was)
                sys_set(l->i, now);
        }
    }
    if (ms - m->idle >= idle_ms(m))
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
        const char *part = i == MN_THEME || i == MN_CROSS ? "hud" : i == MN_TIMER || i == MN_LOWV ? "flight" : "game";
        if (io_save) {
            ini_putl(part, OPT[i].key, io_v[i], THEME_FILE);
            continue;
        }
        const long v = ini_getl(part, OPT[i].key, OPT[i].first, THEME_FILE);
        io_v[i] = v >= 0 && v < OPT[i].n ? (uint8_t)v : OPT[i].first;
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
static bool panel_open;
bool fr0g_menu_open(void) { return __atomic_load_n(&panel_open, __ATOMIC_ACQUIRE); }
bool fr0g_menu_slim(void) { return M.v[MN_SLIM]; }
int fr0g_menu_v(int which) { return M.v[which]; }
int fr0g_menu_mode(void) { return M.v[MN_MODE]; }
uint32_t fr0g_menu_wipe(void) { return wipes; }
static uint32_t up_ms, told_ms;   // the flight timer: since when it is armed, and when it said so
static void flight_timer(uint32_t ms, bool armed) {
    static uint32_t gap;
    static int beeps;
    if (!armed)
        up_ms = told_ms = 0, beeps = 0;
    else if (!up_ms)
        up_ms = ms ? ms : 1, gap = ms;
    const uint32_t s = (uint32_t)TIMER_S[M.v[MN_TIMER]];
    if (armed && s && !told_ms && ms - up_ms >= s * 1000)
        told_ms = ms ? ms : 1, beeps = 3, gap = ms;
    if (beeps && (int32_t)(ms - gap) >= 0)
        beep_dur(180), beeps--, gap = ms + 400;
}
uint32_t fr0g_menu_get(uint8_t v[MN_ROWS]) {
    memcpy(v, M.v, MN_ROWS);
    return serial;
}
fr0g_theme_t fr0g_menu_theme(uint32_t ms, bool armed) {
    static bool asked, touched, unsaved;
    static uint32_t boot;
    if (!asked) {
        for (int i = 0; i < MN_ROWS; i++)
            M.v[i] = OPT[i].first;
        serial++, asked = io_start(false);   // what it starts with counts too, card or no card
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
    flight_timer(ms, armed);
    if (menu_step(&M, ms, (radio || quad) && ms - off_ms > 1500 ? st : NULL, armed, b))
        touched = unsaved = true, serial++;
    __atomic_store_n(&panel_open, M.open, __ATOMIC_RELEASE);
    if (unsaved && !M.open && !io_busy) {   // once, when it closes
        memcpy(io_v, M.v, sizeof io_v);
        unsaved = !io_start(true);
    }
    if (sys_new && !M.open && !armed)
        sys_keep();
    return M.v[MN_MODE] == MODE_RACE ? THEME_APEX : (fr0g_theme_t)M.v[MN_THEME];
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
#define LINE 38
void menu_make(menu_ui_t *u, lv_obj_t *parent, uint8_t fhd, int sw, int sh) {
    LV_FONT_DECLARE(fr0g_dos_32);
    const lv_font_t *f = &fr0g_dos_32;
    const int W = 880, H = 580;
    (void)fhd;
    memset(u, 0, sizeof(*u));
    u->p = box(parent, (sw - W) / 2, (sh - H) / 2, W, H, 0x07080A, 235);
    lv_obj_set_style_border_color(u->p, lv_color_hex(GREEN), 0), lv_obj_set_style_border_width(u->p, 2, 0);
    lv_obj_align(u->head = words(u->p, f, GREEN, ""), LV_ALIGN_TOP_MID, 0, 14);
    for (int i = 0; i < MENU_LINES; i++) {
        u->line[i] = box(u->p, 20, 56 + LINE * i, W - 44, LINE - 2, GREEN, LV_OPA_TRANSP);
        lv_obj_align(u->name[i] = words(u->line[i], f, 0xAAAAAA, ""), LV_ALIGN_LEFT_MID, 10, 0);
        lv_obj_align(u->val[i] = words(u->line[i], f, 0xFFFFFF, ""), LV_ALIGN_RIGHT_MID, -10, 0);
    }
    lv_obj_align(u->what = words(u->p, f, 0xFFFF55, ""), LV_ALIGN_TOP_MID, 0, 482);
    lv_obj_align(words(u->p, f, 0x8A9098, "RIGHT STICK: UP/DOWN PICKS, LEFT/RIGHT CHANGES"), LV_ALIGN_TOP_MID, 0, 522);
    u->bw = W - 40;
    u->bar = box(u->p, 18, 564, u->bw, 6, GREEN, LV_OPA_COVER);
    lv_obj_add_flag(u->p, LV_OBJ_FLAG_HIDDEN);
    // how to get here: big and green, right under the start-up screen, and it stays for a while after that
    const int hw = 760, hh = 48;
    u->hint = box(parent, (sw - hw) / 2, sh / 2 + 190, hw, hh, 0x0C3A0C, 240);
    lv_obj_set_style_border_color(u->hint, lv_color_hex(GREEN), 0), lv_obj_set_style_border_width(u->hint, 2, 0);
    u->fill = box(u->hint, 0, 0, 1, hh - 4, 0x2A9A2A, LV_OPA_COVER);
    lv_obj_center(words(u->hint, f, 0xFFFFFF, "MENU: THROTTLE DOWN, RIGHT STICK RIGHT"));
    u->hw = hw - 4;
    lv_obj_add_flag(u->hint, LV_OBJ_FLAG_HIDDEN);
    u->time = words(parent, f, 0xFFDE28, "");
    lv_obj_set_style_bg_color(u->time, lv_color_hex(0x07080A), 0), lv_obj_set_style_bg_opa(u->time, 235, 0), lv_obj_set_style_pad_hor(u->time, 14, 0), lv_obj_set_style_pad_ver(u->time, 4, 0);
    lv_obj_add_flag(u->time, LV_OBJ_FLAG_HIDDEN);
    u->shown = -1;
}
static void show(lv_obj_t *o, bool on) {
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) == on)
        on ? lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN) : lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}
static void set_words(lv_obj_t *o, const char *t) {
    if (strcmp(lv_label_get_text(o), t))
        lv_label_set_text(o, t);
}
static void set_ink(lv_obj_t *o, uint32_t c) {
    const lv_color_t k = lv_color_hex(c);
    if (lv_obj_get_style_text_color(o, 0).full != k.full)
        lv_obj_set_style_text_color(o, k, 0);
}
static void info(int i, char *t, size_t n) {
    switch (i) {
    case IN_FW: snprintf(t, n, "fr0gOS %s", FR0G_VERSION); break;
    case IN_CARD: {
        const int mb = sdcard_free_size();
        mb > 0 ? snprintf(t, n, "%d.%d GB, ABOUT %d MIN", mb / 1024, mb % 1024 * 10 / 1024, (int)(mb / (258 >> (g_setting.record.bitrate_scale & 3)))) : snprintf(t, n, "NO CARD");
        break;
    }
    case IN_BATT: snprintf(t, n, "%d.%02d V, %d.%02d A CELL", battery_get_millivolts(false) / 1000, battery_get_millivolts(false) % 1000 / 10, battery_get_millivolts(true) / 1000, battery_get_millivolts(true) % 1000 / 10); break;
    case IN_HEAT: snprintf(t, n, "%d C", g_temperature.top / 10); break;
    case IN_QUAD: snprintf(t, n, "%s, %d.%02d V A CELL", D.name[0] ? D.name : "?", D.cv / 100, D.cv % 100); break;
    case IN_RADIO: fr0g_rs_age() < 1000 ? snprintf(t, n, "STICKS ARRIVE") : snprintf(t, n, "NO STICKS FROM THE RADIO"); break;
    default: fr0g_race_line(i - 10, t, (int)n); break;
    }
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
    const bool time = told_ms && ms - told_ms < 5000 && (ms - told_ms) / 250 % 4 != 3;
    show(u->time, time);
    if (time) {
        char t[40];
        snprintf(t, sizeof t, "%s IN THE AIR", OPT[MN_TIMER].val[M.v[MN_TIMER]]);
        set_words(u->time, t), lv_obj_align(u->time, LV_ALIGN_TOP_MID, 0, 120);
    }
    show(u->p, M.open);
    if (!M.open)
        return;
    if (u->shown != M.page) {
        u->shown = M.page;
        char t[48];
        M.page ? snprintf(t, sizeof t, "fr0gOS / %s", PAGE[M.page].name) : snprintf(t, sizeof t, "fr0gOS %s", FR0G_VERSION);
        set_words(u->head, t);
    }
    const int n = lines(M.page);
    for (int i = 0; i < MENU_LINES; i++) {
        const line_t *l = &PAGE[M.page].l[i];
        show(u->line[i], i < n);
        if (i >= n)
            continue;
        const bool on = i == M.row;
        char t[48] = "", v[40] = "";
        bool other = false;   // you have changed this one
        if (l->kind == K_OPT)
            snprintf(v, sizeof v, "%s", OPT[l->i].val[M.v[l->i]]), other = M.v[l->i] != OPT[l->i].first;
        else if (l->kind == K_SYS)
            sys_text(l->i, v, sizeof v);
        else if (l->kind == K_INFO)
            info(l->i, v, sizeof v);
        else if (l->kind == K_WIPE)
            snprintf(v, sizeof v, "%s", !on || !M.sure ? "" : M.sure == 1 ? "SURE? RIGHT AGAIN" : "DONE");
        else if (l->kind == K_PAGE)
            snprintf(v, sizeof v, ">");
        snprintf(t, sizeof t, on && (l->kind == K_OPT || l->kind == K_SYS) ? "< %s >" : "%s", v);
        set_words(u->name[i], l->name), set_words(u->val[i], t);
        const lv_opa_t o = on ? LV_OPA_COVER : LV_OPA_TRANSP;
        if (lv_obj_get_style_bg_opa(u->line[i], 0) != o)
            lv_obj_set_style_bg_opa(u->line[i], o, 0);
        set_ink(u->name[i], on ? 0x000000 : l->kind == K_INFO ? 0x8A9098 : 0xAAAAAA);
        set_ink(u->val[i], on ? 0x000000 : other ? 0xFFFF55 : l->kind == K_PAGE ? GREEN : 0xFFFFFF);
    }
    const line_t *l = &PAGE[M.page].l[M.row];
    set_words(u->what, l->kind == K_SYS ? SYS[l->i].what : l->kind == K_OPT ? OPT[l->i].what[1] ? OPT[l->i].what[M.v[l->i]] : OPT[l->i].what[0] : l->what);
    const int full = (int)idle_ms(&M), left = full - (int)(ms - M.idle), w = left <= 0 ? 1 : u->bw * left / full / 4 * 4 + 1;   // time left, in small steps
    if (lv_obj_get_width(u->bar) != w)
        lv_obj_set_width(u->bar, w > u->bw ? u->bw : w);
}
