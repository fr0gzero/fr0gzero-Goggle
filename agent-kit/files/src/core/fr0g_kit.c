// fr0gOS agent kit: the glue between a stock HDZero goggle program and single fr0gOS features.
// Which features: KIT_RACE, KIT_MONSTERS (set by kit.cmake, which agent-kit/apply.py writes).
// Without /mnt/extsd/AR on the SD card nothing in here starts.
//
// Race mode and the monsters are fr0g's own files, unchanged. What they expect from the rest of fr0gOS (its menu, HUD data, log)
// is stood in for here. Nothing in here sends anything to the quad, the radio or the video transmitter.
#include "fr0g_kit.h"

#ifndef KIT_RACE
#define KIT_RACE 0
#endif
#ifndef KIT_MONSTERS
#define KIT_MONSTERS 0
#endif

#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <lvgl/lvgl.h>

#include "ar/ar_share.h"
#include "core/app_state.h"
#include "core/fr0g_ar_show.h"
#include "core/fr0g_hud_int.h"
#include "core/fr0g_menu.h"
#include "core/fr0g_packet.h"
#include "core/fr0g_race_ui.h"
#include "ui/page_common.h"
#include "util/time.h"
#if KIT_MONSTERS
#include "core/fr0g_alive.h"
#include "core/fr0g_events.h"
#include "core/fr0g_trigger.h"
#include "driver/fbtools.h"
#endif

extern pthread_mutex_t lvgl_mutex;

// ---------------------------------------------------------------- settings: extra lines in AR/room.txt (the room loader skips them)
enum { A_AUTO, A_ALWAYS, A_FR0G, A_SWITCH, A_OSD };
static struct { int armed, mode, skill, boss, music, automatic, god, beep; } cfg = {.armed = A_AUTO, .mode = -1, .skill = 1, .boss = BOSS_10, .beep = 1};
static void read_config(void) {
    FILE *f = fopen(AR_ROOM_PATH, "r");
    char l[256], w[16];
    int v;
    while (f && fgets(l, sizeof l, f)) {
        if (sscanf(l, "armed %15s", w) == 1) {
            static const char *const A[] = {"auto", "always", "fr0g", "switch", "osd"};
            for (int i = 0; i < 5; i++)
                if (!strcmp(w, A[i]))
                    cfg.armed = i;
        } else if (sscanf(l, "kit_mode %15s", w) == 1)
            cfg.mode = !strcmp(w, "race") ? MODE_RACE : !strcmp(w, "doom") ? MODE_DOOM : MODE_FLY;
        else if (sscanf(l, "kit_skill %d", &v) == 1 && v >= 0 && v <= 3)
            cfg.skill = v;
        else if (sscanf(l, "kit_boss %d", &v) == 1 && v >= 0 && v <= 3)
            cfg.boss = v;
        else if (sscanf(l, "kit_music %d", &v) == 1)
            cfg.music = v != 0;
        else if (sscanf(l, "kit_auto %d", &v) == 1)
            cfg.automatic = v != 0;
        else if (sscanf(l, "kit_god %d", &v) == 1)
            cfg.god = v != 0;
        else if (sscanf(l, "kit_beep %d", &v) == 1)
            cfg.beep = v != 0;
    }
    if (f)
        fclose(f);
#if KIT_MONSTERS
    if (cfg.mode < 0 || (cfg.mode == MODE_RACE && !KIT_RACE))
        cfg.mode = MODE_DOOM;
#else
    cfg.mode = MODE_RACE;
#endif
}

// ---------------------------------------------------------------- is the quad armed? Three ways to know, none of them needs this kit to flash anything
static volatile uint64_t fr0g_at;       // fr0g Betaflight's data row: when it last came
static volatile int fr0g_flags;
static volatile int rec_state = -1;     // the backpack's record switch: -1 = never heard
static volatile uint64_t said_at[32];   // per OSD row: when it last said DISARMED (or showed the flight statistics); 0 = it doesn't
static volatile uint64_t row_at;        // when any OSD row last came
static volatile bool osd_seen;

// a row that said it and hasn't come again while others kept coming for 2 s is old news. With no rows at all (no video) nothing changes
static bool says_disarmed(void) {
    for (int i = 0; i < 32; i++)
        if (said_at[i] && row_at - said_at[i] < 2000000)
            return true;
    return false;
}

static int armed_now(void) {   // 1, 0, or -1: nobody has said
    if (cfg.armed == A_ALWAYS)
        return 1;
    if ((cfg.armed == A_AUTO || cfg.armed == A_FR0G) && fr0g_at && ar_now_us() - fr0g_at < 2000000)
        return fr0g_flags & 1;
    if ((cfg.armed == A_AUTO || cfg.armed == A_SWITCH) && rec_state >= 0)
        return rec_state;
    if ((cfg.armed == A_AUTO || cfg.armed == A_OSD) && osd_seen)
        return !says_disarmed();
    return cfg.armed == A_AUTO ? -1 : 0;
}

void kit_rec_switch(uint8_t on) { rec_state = on != 0; }

static bool row_has(const uint16_t *p, int n, const char *word) {
    const int len = (int)strlen(word);
    for (int i = 0; i + len <= n; i++) {
        int k = 0;
        while (k < len && p[i + k] == (uint16_t)word[k])
            k++;
        if (k == len)
            return true;
    }
    return false;
}
static int cell(uint16_t ch) {   // one hidden fr0g data cell
    const int v = (int)ch - 0x130;
    return ch < 0x100 || v < 0 ? 0 : v > 199 ? 199 : v;
}
static void blank(uint16_t *p, int from, int to) {
    for (int i = from; i < to; i++)
        p[i] = 0x20;
}
void kit_osd_row(uint16_t *line, int n, int row) {
    if (row < 0 || row >= 32)
        return;
#if KIT_MONSTERS
    if (fr0g_ar_osd_trigger)   // "osd_trigger 1" in room.txt: the RC channel numbers in the OSD pull the trigger
        fr0g_trig_row(line, n, row, time_ms());
#endif
    row_at = ar_now_us();
    if (row_has(line, n, "DISARMED") || row_has(line, n, "--- STATS ---"))
        said_at[row] = row_at, osd_seen = true;
    else
        said_at[row] = 0;
    if (!fr0g_packet(row, line, n))
        return;
    if (row == 17) {
        const uint16_t *p = line + 23;
        fr0g_flags = cell(p[13]);
        fr0g_at = ar_now_us();
#if KIT_MONSTERS
        char name[8];
        int k = 0;
        for (int i = 0; i < 6; i++) {
            const int c = p[14 + i] & 0xFF;
            if (c > 0x20 && c < 0x7F)
                name[k++] = (char)c;
            else if (c == 0x20 && k)
                name[k++] = ' ';
        }
        while (k > 0 && name[k - 1] == ' ')
            k--;
        name[k] = 0;
        memcpy(D.name, name, (size_t)k + 1);
#endif
        if (line[17] == 0x1fe)
            blank(line, 17, 22);
        if (line[0] == 0x1fc)
            blank(line, 0, 17);
        blank(line, 23, 43);
    } else
        blank(line, 0, 11);
}

// ---------------------------------------------------------------- stand-ins for the parts of fr0gOS that race mode and the game talk to
int fr0g_menu_mode(void) { return cfg.mode; }
bool fr0g_menu_open(void) { return false; }
uint32_t fr0g_menu_wipe(void) { return 0; }
int fr0g_menu_v(int which) { return which == MN_MODE ? cfg.mode : which == MN_RSOUND ? cfg.beep : which == MN_POPUP ? 1 : 0; }

#if KIT_RACE
void fr0g_log_c(uint32_t ms, const char *e, const char *v, lv_color_t c) { (void)ms, (void)e, (void)v, (void)c; }   // the HUD's side-panel log: not part of this feature
#else
bool fr0g_racing(void) { return false; }
void fr0g_race_look(int id, const float c[3], uint64_t t_us) { (void)id, (void)c, (void)t_us; }
void fr0g_race_aim(int id, const ar_se3 *pose, uint64_t t_us, bool read, const ar_lens *lens, float unit) { (void)id, (void)pose, (void)t_us, (void)read, (void)lens, (void)unit; }
void fr0g_race_step(uint64_t now_us, bool armed, const char *quad) { (void)now_us, (void)armed, (void)quad; }
void fr0g_race_name(int id, const char *name) { (void)id, (void)name; }
int fr0g_race_covers(int16_t box[RACE_COVERS][4]) { return memset(box, 0, sizeof(int16_t) * 4 * RACE_COVERS), RACE_COVERS; }
#endif

#if KIT_MONSTERS
volatile uint32_t fr0g_beat[ALIVE_N];
void fr0g_alive_start(void) {}
volatile int fr0g_cpu_pct = -1, fr0g_sheet_id, fr0g_sheet_us;
volatile uint32_t fr0g_sheet_n;
fr0g_data_t D;
volatile float fr0g_radio_ch[16];   // fr0g's radio builds fill this in. Here: the OSD trigger only
uint32_t fr0g_rs_age(void) { return 0xffffffffu; }
int fr0g_lights(void) { return 0; }
bool fr0g_hud_in_view(void) { return g_app_state == APP_STATE_VIDEO; }
void pilot_faces(const uint8_t *art, const uint32_t *pal) { (void)pal, free((void *)art); }   // the HUD's frog: not part of this feature
bool fb_cached(PFBDEV f) { return (void)f, false; }   // the Goggle 2's screen memory isn't cached
uint32_t fb_read_speed(void) { return 0; }
uint32_t fr0g_menu_get(uint8_t v[MN_ROWS]) {
    memset(v, 0, MN_ROWS);
    v[MN_MODE] = (uint8_t)cfg.mode, v[MN_SKILL] = (uint8_t)cfg.skill, v[MN_BOSS] = (uint8_t)cfg.boss, v[MN_MUSIC] = (uint8_t)cfg.music;
    v[MN_AUTO] = (uint8_t)cfg.automatic, v[MN_GOD] = (uint8_t)cfg.god, v[MN_RSOUND] = (uint8_t)cfg.beep, v[MN_POPUP] = 1;
    return 1;
}

// arming and disarming, for the level-complete screen. Only when something really says so
static void flight_tick(lv_timer_t *t) {
    (void)t;
    static bool up;
    static uint32_t since, began;
    const uint32_t ms = time_ms();
    const int a = armed_now();
    D.flags = a != 0;   // the game's thread hands this to the race clock
    D.analog = g_source_info.source != SOURCE_HDZERO;
    if (!began)
        began = ms;
    if (ms - began < 1000)
        return;
    if (a == 1 && !up)
        up = true, since = ms, fr0g_ar_takeoff();
    else if (a == 0 && up)
        up = false, fr0g_ar_landed((ms - since) / 1000);
}

// a plain crosshair where the shots go, up only while there is something to shoot with
static void cross_tick(lv_timer_t *t) {
    (void)t;
    static lv_obj_t *bar[2];
    static int res = -1, shown = -1;
    const int big = lv_disp_get_hor_res(NULL) > 1500, w = big ? 1920 : 1280, h = big ? 1080 : 720, len = big ? 39 : 27, th = big ? 5 : 3;
    if (big != res) {
        res = big, shown = -1;
        for (int i = 0; i < 2; i++) {
            if (bar[i])
                lv_obj_del(bar[i]);
            bar[i] = lv_obj_create(lv_layer_top());
            lv_obj_remove_style_all(bar[i]);
            lv_obj_set_size(bar[i], i ? th : len, i ? len : th);
            lv_obj_set_style_bg_color(bar[i], lv_color_white(), 0);
            lv_obj_set_style_bg_opa(bar[i], LV_OPA_COVER, 0);
            lv_obj_set_style_outline_color(bar[i], lv_color_black(), 0);
            lv_obj_set_style_outline_width(bar[i], 1, 0);
            lv_obj_set_pos(bar[i], (w - (i ? th : len)) / 2, AR_AIM_Y(h) - (i ? len : th) / 2);
        }
    }
    const int on = g_app_state == APP_STATE_VIDEO && fr0g_ar_aiming() && !fr0g_ar_tally();
    if (on != shown) {
        shown = on;
        for (int i = 0; i < 2; i++)
            on ? lv_obj_clear_flag(bar[i], LV_OBJ_FLAG_HIDDEN) : lv_obj_add_flag(bar[i], LV_OBJ_FLAG_HIDDEN);
    }
}
#endif

#if KIT_RACE
static void race_tick(lv_timer_t *t) {
    (void)t;
    static lv_obj_t *o;
    static int res;
    const int big = lv_disp_get_hor_res(NULL) > 1500;
    if (!o || big != res) {
        if (o)
            lv_obj_del(o);
        res = big;
        o = race_create(lv_layer_top(), big ? 1920 : 1280, big ? 1080 : 720, big ? 1.5f : 1.0f);
    }
    race_draw(o, time_ms(), armed_now() != 0, g_app_state != APP_STATE_VIDEO);
}
#if !KIT_MONSTERS
// Without the game, this hands the tracker's readings to the race clock. (With it, the game's thread does: core/fr0g_ar_show.c)
static void *race_feed(void *arg) {
    static ar_room room;
    ar_share *sh = ar_share_open();
    (void)arg;
    if (!sh)
        return NULL;
    if (!ar_room_load(&room, AR_ROOM_PATH))   // the same stand-in the recorder's tracker uses (HDZero Nano 90 V2 lens)
        room.lens = (ar_lens){206.898827f, 206.379665f, 239.5f, 179.5f, {.143718302f, -.0686195374f, .00809450565f, .00247017504f}}, room.unit = 1;
    sh->race = 1, sh->off = 0, sh->analog = 0, sh->quad[0] = 0;
    __sync_synchronize();
    sh->quad_seq++;   // tells the tracker to look for the race sheets
    uint32_t seen = sh->seq;
    const float per = room.unit > 0 ? 1 / room.unit : 1;
    for (;;) {
        const uint32_t q = sh->seq;
        const uint64_t now = ar_now_us();
        if (!(q & 1) && q != seen) {
            __sync_synchronize();
            const ar_motion m[2] = {sh->motion, sh->side};
            const bool detected = sh->tags > 0, second = sh->sok && sh->swall >= 0;
            const int id[2] = {sh->valid ? (int)sh->rid : -1, second ? (int)sh->rsid : -1};
            const bool fresh = (uint32_t)now - sh->pic < 150000;
            __sync_synchronize();
            if (sh->seq != q)
                continue;
            seen = q;
            for (int i = 0; i < 2 && fresh; i++) {
                const ar_se3 *e = &m[i].p;
                if (id[i] < 0 || now < m[i].t || now - m[i].t > 150000)
                    continue;
                const bool read = i || detected;
                fr0g_race_aim(id[i], e, m[i].t, read, &room.lens, room.unit > 0 ? room.unit : 1);
                if (!read)
                    continue;
                float c[3];
                for (int k = 0; k < 3; k++)
                    c[k] = -(e->R[k] * e->t[0] + e->R[3 + k] * e->t[1] + e->R[6 + k] * e->t[2]) * per;
                fr0g_race_look(id[i], c, m[i].t);
            }
        }
        fr0g_race_step(now, armed_now() != 0, "");
        int16_t c[RACE_COVERS][4];
        fr0g_race_covers(c);
        memcpy((void *)sh->box[1], c, sizeof c);   // where the race's own drawing is, so the tracker doesn't follow it
        usleep(2000);
    }
    return NULL;
}
#endif
#endif

void kit_start(void) {
    struct stat st;
    if (stat(AR_DIR, &st) != 0)
        return;
    read_config();
    ar_stay_in_memory();
#if KIT_MONSTERS
    fr0g_ar_start();   // does nothing without a lens and at least one sheet in AR/room.txt; it also reads the gate names
#elif KIT_RACE
    {
        static ar_room names;
        ar_room_load(&names, AR_ROOM_PATH);
        for (int i = 0; i < names.nname; i++)
            fr0g_race_name(names.name[i].id, names.name[i].s);
        pthread_t t;
        if (!pthread_create(&t, NULL, race_feed, NULL))
            pthread_detach(t);
    }
#endif
    pthread_mutex_lock(&lvgl_mutex);
#if KIT_RACE
    lv_timer_create(race_tick, 33, NULL);
#endif
#if KIT_MONSTERS
    lv_timer_create(cross_tick, 50, NULL);
    lv_timer_create(flight_tick, 100, NULL);
#endif
    pthread_mutex_unlock(&lvgl_mutex);
}
