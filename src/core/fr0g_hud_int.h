#pragma once
// fr0gOS HUD internals shared between the themes (fr0g_hud.c = Science Teal LCARS, fr0g_gouache.c = gouache almanac)
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <lvgl/lvgl.h>
#include <math.h>
// the library's hypotf guards against overflow and costs several times this; every use here is a distance in pixels
static inline float fr0g_hypot(float x, float y) { return sqrtf(x * x + y * y); }
#define hypotf fr0g_hypot

typedef struct {
    int stk[4];
    int cv, da, mah, lq, thr, rpm200, g10, tenths, flags;
    int wsev;
    char wtxt[16];
    char name[8];
    int roll, pitch;   // decidegrees
    int mot[4];        // RPM, Betaflight motor order
    bool att_ok;
    int disarm_reason;   // Betaflight flightLogDisarmReason_e + 1, 0 = none / old FC firmware
    // analog quads (ELRS telemetry via the backpacks)
    bool analog;         // data came from ELRS telemetry, not the HDZero OSD stream
    bool has_fr0g;       // fr0gOS telemetry frame seen (sticks, motors, name)
    int temp_c;          // FC core temperature, C (fr0gOS FC), 0 = unknown
    int rssi_dbm;        // uplink RSSI, dBm (negative), 0 = unknown
    int alt_dm;          // baro altitude, decimetres, -999999 = unknown
} fr0g_data_t;
extern fr0g_data_t D;

typedef struct {
    char e[16], v[12];
    lv_color_t c;
    uint16_t tenths;
    uint32_t born;
} ev_t;
#define NLOG 5
extern ev_t EV[NLOG];
extern int n_ev;

#define CPU_HOT_C 78   // Betaflight warns at 70 C; only bother Tom from 78 C
int core_temp(const char *raw);
bool wrn_ignored(const char *raw);
void wrn_map(const char *raw, char *title, size_t tn, char *hint, size_t hn);

#define FR0G_VERSION "7.3"
extern int fr0g_tlm_frames, fr0g_tlm_fr0g, fr0g_tlm_last_type;
void fr0g_hud_seen(void);                        // mark the HUD data fresh
void fr0g_log(uint32_t ms, const char *e, const char *v);   // add a line to the combat log
void fr0g_batt_seen(void);                       // 6.9l: stamp a received FC battery value
uint32_t fr0g_batt_age_ms(void);                 // 6.9l: ms since the last FC battery value (UINT32_MAX = never)
float fr0g_batt_cv(void);                        // smoothed cell voltage, V (<0 = none)

// ---- fr0gOS 3.0 engine (fr0g3.c)
#define F3_HIST 150   // stick history: 5 s at 30 Hz
enum { F3_POP_TRICK, F3_POP_PB, F3_POP_ON, F3_POP_OFF };   // stripe: red, purple, green, white
typedef struct {
    uint8_t sh[4][F3_HIST];   // stick history (yaw, throttle, roll, pitch; 0..199)
    int sh_n, sh_i;
    bool sticks;              // stick data available
    float rot;                // rotation rate, deg/s (smoothed)
    int pop_seq, pop_kind;    // a new pop each time pop_seq changes
    uint32_t pop_ms;
    char pop1[16], pop2[16], pop3[24];   // e.g. "POWER" / "LOOP" / "640 DEG/S"
    int tricks, spin, peak_g10;          // this flight: trick count, fastest spin (deg/s), peak G x10
    bool recap, legend, first_arm_done;
    uint32_t recap_until, legend_until;
    int rc_n;
    char rc_l[8][16], rc_v[8][24], rc_combo[40];
    int pace_s;               // seconds to 3.30 V/cell at the current rate, -1 = unknown
} f3_t;
extern f3_t F3;
typedef struct {
    lv_color_t *b;
    int w, h;
} f3cv_t;
void fr0g3_tick(uint32_t ms, bool live);
void f3_reset_pack(void);
void f3_clear(f3cv_t *c, lv_color_t col);
void f3_dot(f3cv_t *c, float x, float y, float r, lv_color_t col);
void f3_line(f3cv_t *c, float x0, float y0, float x1, float y1, float w, lv_color_t col);
float f3_stk(int ch, int back);
void f3_trace(f3cv_t *c, int ch, int x0, int y0, int w, int h, lv_color_t col, float thick);
void f3_xy(f3cv_t *c, int k, lv_color_t col, lv_color_t bg, float r, int trail);
// fr0gOS 4.0 anti-aliased canvas helpers (fr0g_aa.c)
void aa_px(f3cv_t *c, int x, int y, lv_color_t col, float a);
void aa_disc(f3cv_t *c, float x, float y, float r, lv_color_t col, float a);
void aa_ring(f3cv_t *c, float cx, float cy, float r, float w, lv_color_t col, float a);
void aa_glow(f3cv_t *c, float x, float y, float r, lv_color_t col, float a);
void aa_line(f3cv_t *c, float x0, float y0, float x1, float y1, float w, lv_color_t col, float a);
void aa_poly(f3cv_t *c, const float *xs, const float *ys, int n, float w, lv_color_t col, float a);
void fr0g_pinball_create(uint8_t fhd, lv_obj_t *parent);
void fr0g_pinball_tick(uint32_t ms, int64_t card_t, bool show);
void fr0g_scope_create(uint8_t fhd, lv_obj_t *parent);
void fr0g_scope_tick(uint32_t ms, int64_t card_t, bool show);
void fr0g_tlm_tick(uint32_t ms);
void fr0g_tlm_crsf(const uint8_t *f, int len);
void fr0g_modes_io(uint32_t ms, bool armed);   // 6.6g: the learned mode switches, read/written off the link
extern int fr0g_radio_model;          // 6.6: receiver number of the model picked on the radio, -1 unknown
// 6.9: radio link for the HUD. From ELRS link statistics (any ELRS radio) and the fr0g TX build's model frame.
typedef struct {
    int rate;        // packet rate, expresslrs_RFrates_e, -1 unknown
    int up_mw;       // radio's current transmit power, mW, -1 unknown
    int dn_rssi;     // telemetry (quad -> radio) RSSI, dBm, 0 unknown
    int dn_lq;       // telemetry link quality, %, -1 unknown
    int tlm_denom;   // telemetry ratio 1:n (1 = off), -1 unknown (needs the fr0g TX build)
    int max_mw;      // radio's power setting, mW, -1 unknown
    int dyn;         // dynamic power on
} fr0g_link_t;
extern fr0g_link_t FL;
bool fr0g_link_fresh(void);    // link statistics seen in the last 3 s
bool fr0g_radio_fresh(void);   // the fr0g TX build's link settings seen in the last 3 s
const char *fr0g_rate_name(int rate);
void fr0g_quad_reset(void);           // 6.7j (fr0g_tlm.c): the radio picked another quad - forget the last one
extern volatile uint32_t fr0g_quad_epoch;
void fr0g_model_select(uint8_t id);   // 6.3 (elrs.c): radio model -> HDZero / analog
// fr0gOS 4.2 radio sticks (fr0g_tlm.c): straight from the handset via the TX backpack, ~66 Hz
bool fr0g_rs_fresh(void);
uint32_t fr0g_rs_stamp(void);
float fr0g_rs(int k);   // 0 yaw, 1 throttle, 2 roll, 3 pitch; -1..1
void fr0g_rs_map_check(void);
int fr0g_stick(int k);  // 0..199 like D.stk: the radio's when fresh, else the quad's   // one CRSF telemetry frame from the goggle's ELRS backpack
#include "fr0g_gog.h"
typedef struct {
    bool show;
    int visible;   // how many lines have typed in so far (title = line -1)
    int n;
    char title[24], craft[32], line[4][16], val[4][16];
    uint8_t ok[4];   // 0 = waiting / bad, 2 = good
    uint32_t ms0;    // when this boot sequence started (first contact with the quad)
} fr0g_boot_t;
extern fr0g_boot_t BOOT;

void fr0g_gouache_create(uint8_t fhd, lv_obj_t *parent);
void fr0g_gouache_tick(uint32_t ms, int64_t card_t, bool show);
void fr0g_amber_create(uint8_t fhd, lv_obj_t *parent);
void fr0g_amber_tick(uint32_t ms, int64_t card_t, bool show);
void fr0g_arcade_create(uint8_t fhd, lv_obj_t *parent);
void fr0g_arcade_tick(uint32_t ms, int64_t card_t, bool show);
void fr0g_swiss_create(uint8_t fhd, lv_obj_t *parent);
void fr0g_swiss_tick(uint32_t ms, int64_t card_t, bool show);
void fr0g_pit_create(uint8_t fhd, lv_obj_t *parent);
void fr0g_pit_tick(uint32_t ms, int64_t card_t, bool show);
void fr0g_an_create(uint8_t fhd, lv_obj_t *parent);
void fr0g_an_tick(uint32_t ms, int64_t card_t, int theme);   // 0 glass, 1 blueprint, 2 night vision, -1 off

// battery colour ramp, all themes: base >= 3.70 V/cell, yellow >= 3.50, orange >= 3.30, red flashing below.
// Runs on a smoothed cell voltage so a punch-out sag doesn't flash the colours.
void fr0g_batt_update(uint32_t ms);
int fr0g_batt_level(void);   // 0 ok, 1 yellow, 2 orange, 3 red
lv_color_t fr0g_batt_col(lv_color_t base, uint32_t ms);

// ---- fr0gOS 3.1 shared (fr0g_otxt.c)
#define OT_SH 6
typedef struct {
    lv_obj_t *l;
    char tgt[48];
    uint32_t t0;
    uint8_t mode;
    bool anim;
    lv_color_t acc;
    int o, x, y;
    lv_opa_t opa;
} otxt_t;   // outlined text over the video: no box
void ot_make(otxt_t *t, lv_obj_t *p, const lv_font_t *f, lv_color_t c, int x, int y, int o);
void ot_set(otxt_t *t, const char *s);
void ot_col(otxt_t *t, lv_color_t c);
void ot_opa(otxt_t *t, lv_opa_t a);
void ot_hide(otxt_t *t, bool h);
void ot_right(otxt_t *t, int x_right);
#define OT_DECODE 0
#define OT_TYPE 1
void ot_mode(otxt_t *t, int mode, lv_color_t accent);
void ot_replay(otxt_t *t);
void ot_delay(otxt_t *t, int d);
const char *fr0g_model(const char *name, bool analog);
void fr0g_otxt_tick(uint32_t ms);
int fr0g_specs(const char *name, const char **l, const char **v, int max);
typedef struct {
    otxt_t big, sub;
    lv_obj_t *bar;
} alert_t;
int fr0g_warn_text(char *out, size_t n, uint32_t ms);
void alert_make(alert_t *a, lv_obj_t *p, const lv_font_t *big, const lv_font_t *sub, int x, int sh, float s);
void alert_tick(alert_t *a, uint32_t ms, bool suppress, lv_color_t red, lv_color_t yel, lv_color_t ink);
int fr0g_low_batt(void);          // 0 fine, 1 low, 2 critical
bool fr0g_low_blink(uint32_t ms); // false = the "off" half of the low-battery blink
void fr0g_navy_create(uint8_t fhd, lv_obj_t *parent);
void fr0g_navy_tick(uint32_t ms, int64_t card_t, bool show);
// ---- fr0gOS 4.1 boot console (fr0g_dos.c)
#define DOS_COLS 60
#define DOS_ROWS 20
#define DOS_T_MOT 2700      // the motors line: the motors chirp while it runs
#define DOS_CHIRP0 150
#define DOS_CHIRP_STEP 170
#define DOS_T_LOAD 5600     // loading the HUD: the gauges sweep
#define DOS_T_OFF 7600      // the CRT switches off
typedef struct {
    const char *theme;   // its name, for the command line
    lv_obj_t *p, *row[DOS_ROWS];
    int W, H, cx, cy, cw, lh, pad;
    uint32_t ms0, off_ms;
    bool was;
} dos_t;
// ---- fr0gOS 7.1 theme menu (fr0g_menu.c)
#include "fr0g_menu.h"
typedef struct {
    lv_obj_t *p, *box[2], *name[2], *bar;
    int bw, shown;
} menu_ui_t;
void menu_make(menu_ui_t *u, lv_obj_t *parent, uint8_t fhd, int sw, int sh);
void menu_draw(menu_ui_t *u, uint32_t ms);
bool fr0g_menu_open(void);
fr0g_theme_t fr0g_menu_theme(uint32_t ms, bool armed);   // once a tick: works the menu, returns the look to draw
uint32_t fr0g_rs_age(void);                              // ms since the radio's sticks last arrived (fr0g_tlm.c)
void dos_make(dos_t *d, lv_obj_t *parent, uint8_t fhd, int sw, int sh);
bool dos_tick(dos_t *d, uint32_t ms, bool show, uint32_t ms0, int core_c);   // true while on screen
void f3_records(int *g10, int *spin, int *tenths);
// ---- fr0gOS 4.1 like & subscribe card (fr0g_card.c)
typedef struct {
    lv_obj_t *frog, *heart, *t[24], *u[48];
    const lv_img_dsc_t *idle, *wink;
    int16_t tx[24], ux[48], uyy[48];
    int nt, nu, fx, fy, ty, uy, gy, hx, hy;
    float s;
    bool shown;
} subcard_t;
void subcard_make(subcard_t *c, lv_obj_t *p, uint8_t fhd, int x, int sh);
void subcard_tick(subcard_t *c, int64_t t);
extern bool fr0g_alert_no_batt;   // the theme announces the battery itself
void fr0g_apex_create(uint8_t fhd, lv_obj_t *parent);
void fr0g_apex_tick(uint32_t ms, int64_t card_t, bool show);

// ---- fr0gOS 3.3 stick gimbals (fr0g_gimbal.c)
typedef struct {
    lv_color_t bg, plate, grid, ring, dot, glow, trail, axis;
    bool round;
} gimbal_style_t;
typedef struct {
    f3cv_t c;
    lv_obj_t *cv;
    lv_color_t *bg;
    bool bg_ok;
    int stick;   // 0 left (yaw / throttle), 1 right (roll / pitch)
    gimbal_style_t st;
    float s, lx, ly, lt;   // last drawn: skip the redraw when nothing moved
    uint32_t lms;          // 6.5: when it last drew (idle breathing, ripples)
    float spin;            //      the puck's outer ring turns with the stick's energy
    lv_obj_t *tfill;       //      throttle stick: a faint fill from the floor up to the throttle line
} gimbal_t;
void fr0g_gimbal_tick(uint32_t ms);
float fr0g_gimbal_x(int stick);
float fr0g_gimbal_y(int stick);
void gimbal_make(gimbal_t *g, lv_obj_t *parent, lv_color_t *buf, lv_color_t *bgbuf, int x, int y, int size, int stick, const gimbal_style_t *st, float s);
void gimbal_draw(gimbal_t *g);
