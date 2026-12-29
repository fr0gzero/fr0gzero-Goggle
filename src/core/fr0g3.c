/*
 * fr0gOS 3.0 engine: everything the 3.0 themes show that isn't a raw number.
 *   - trick detector, real and obvious only (4.0): ROLL, FLIP, SPIN; air mode on / off pops like a trick
 *   - each trick pops with how fast it spun (peak deg/s); peak G and fastest spin kept as records
 *   - flight recap on disarm, per-quad records on the goggle SD card, battery pace
 *   - stick history for ribbons/traces, rotation rate for "attitude that wakes up"
 *   - a small software rasteriser the themes draw their canvases with
 * Works the same from the HDZero OSD stream and from ELRS telemetry (analog quads); analog needs a telemetry
 * ratio of 1:4 or better at 250 Hz+ or flips are sampled too coarsely to see.
 */
#include <pthread.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include <minIni.h>

#include "fr0g_ar_show.h"
#include "fr0g_hud_int.h"
#include "fr0g_race_ui.h"

f3_t F3;

// ---------------- rasteriser ----------------
void f3_clear(f3cv_t *c, lv_color_t col) {
    for (int i = 0; i < c->w * c->h; i++)
        c->b[i] = col;
}
void f3_dot(f3cv_t *c, float x, float y, float r, lv_color_t col) {
    const int x0 = (int)floorf(x - r), x1 = (int)ceilf(x + r), y0 = (int)floorf(y - r), y1 = (int)ceilf(y + r);
    const float r2 = r * r;
    for (int yy = y0; yy <= y1; yy++) {
        if (yy < 0 || yy >= c->h)
            continue;
        for (int xx = x0; xx <= x1; xx++) {
            if (xx < 0 || xx >= c->w)
                continue;
            const float dx = xx + 0.5f - x, dy = yy + 0.5f - y;
            if (dx * dx + dy * dy <= r2)
                c->b[yy * c->w + xx] = col;
        }
    }
}
void f3_line(f3cv_t *c, float x0, float y0, float x1, float y1, float w, lv_color_t col) {
    const float len = hypotf(x1 - x0, y1 - y0);
    const int steps = (int)(len / (w * 0.5f + 0.4f)) + 1;
    for (int i = 0; i <= steps; i++) {
        const float t = (float)i / steps;
        f3_dot(c, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, w, col);
    }
}
// stick channel value -1..1 (throttle 0..1) from the history, i samples back (0 = newest)
float f3_stk(int ch, int back) {
    if (F3.sh_n == 0)
        return ch == 1 ? 0.0f : 0.0f;
    if (back >= F3.sh_n)
        back = F3.sh_n - 1;
    const int i = (F3.sh_i - 1 - back + F3_HIST * 2) % F3_HIST;
    const float v = F3.sh[ch][i] / 199.0f;
    return ch == 1 ? v : v * 2.0f - 1.0f;
}
// one channel as a scrolling trace across a lane, newest at the right
void f3_trace(f3cv_t *c, int ch, int x0, int y0, int w, int h, lv_color_t col, float thick) {
    const int n = F3.sh_n < F3_HIST ? F3.sh_n : F3_HIST;
    if (n < 2)
        return;
    float px = 0, py = 0;
    for (int k = n - 1; k >= 0; k--) {
        const float v = f3_stk(ch, k);
        const float x = x0 + (float)(w - 1) * (n - 1 - k) / (F3_HIST - 1) + (float)(w - 1) * (F3_HIST - n) / (F3_HIST - 1);
        const float y = ch == 1 ? y0 + (h - 1) * (1 - v) : y0 + (h - 1) * (0.5f - v * 0.5f);
        if (k != n - 1)
            f3_line(c, px, py, x, y, thick, col);
        px = x, py = y;
    }
}
// stick pair k (0 = yaw/throttle, 1 = roll/pitch) as an XY plot with a fading trail
void f3_xy(f3cv_t *c, int k, lv_color_t col, lv_color_t bg, float r, int trail) {
    const int n = F3.sh_n < trail ? F3.sh_n : trail;
    const float m = r + 2;
    float px = 0, py = 0;
    for (int b = n - 1; b >= 0; b--) {
        const float sx = k ? f3_stk(2, b) : f3_stk(0, b);
        const float sy = k ? f3_stk(3, b) : f3_stk(1, b) * 2 - 1;
        const float x = m + (c->w - 2 * m) * (sx * 0.5f + 0.5f), y = m + (c->h - 2 * m) * (0.5f - sy * 0.5f);
        const uint8_t mix = (uint8_t)(255 * (1.0f - (float)b / (n ? n : 1)) * 0.75f);
        if (b != n - 1)
            f3_line(c, px, py, x, y, r * 0.35f, lv_color_mix(col, bg, mix));
        px = x, py = y;
    }
    if (n)
        f3_dot(c, px, py, r, col);
}

// ---------------- helpers ----------------
static void pop(uint32_t ms, int kind, const char *a, const char *b, const char *c3) {
    snprintf(F3.pop1, sizeof(F3.pop1), "%s", a ? a : "");
    snprintf(F3.pop2, sizeof(F3.pop2), "%s", b ? b : "");
    snprintf(F3.pop3, sizeof(F3.pop3), "%s", c3 ? c3 : "");
    F3.pop_kind = kind;
    F3.pop_ms = ms;
    F3.pop_seq++;
}
static const struct {
    const char *name, *l1, *l2;
    int pts;
} TR[] = {   // 4.0: only what's real and obvious (Tom: roll, flip, spin; more cues as they come up)
    {"FLIP", "FLIP", "", 100},
    {"ROLL", "ROLL", "", 100},
    {"SPIN", "SPIN", "", 150},
};
#define NTR ((int)(sizeof(TR) / sizeof(TR[0])))
enum { T_FLIP, T_ROLL, T_YAW };

// ---------------- records (per craft, goggle SD card) ----------------
#define REC_FILE "/mnt/extsd/fr0g/records.ini"
static char rec_name[8] = "";
static int rec_g10, rec_spin, rec_tricks, rec_tenths, rec_air;   // rec_air: this craft's total airtime, tenths
// 6.9f: the file work runs on a short-lived background thread, on a copy - a slow SD card must never hold the UI
// thread (a stuck file call there freezes the whole HUD). Loads land a moment later; a save asked for while one is
// running goes out once it's done.
typedef struct {
    char name[8];
    int g10, spin, tricks, tenths, air;
} rec_t;
static rec_t rec_job, rec_got;
static volatile bool rec_busy, rec_got_ready, rec_save_pending;
static int rec_kind;   // 1 load, 2 save
static void *rec_thread(void *arg) {
    (void)arg;
    if (rec_kind == 1) {
        rec_got = rec_job;
        rec_got.g10 = ini_getl(rec_job.name, "max_g10", 0, REC_FILE);
        rec_got.spin = ini_getl(rec_job.name, "fastest_spin", 0, REC_FILE);
        rec_got.tricks = ini_getl(rec_job.name, "tricks", 0, REC_FILE);
        rec_got.tenths = ini_getl(rec_job.name, "flight_tenths", 0, REC_FILE);
        rec_got.air = ini_getl(rec_job.name, "airtime_tenths", 0, REC_FILE);
        rec_got_ready = true;
    } else {
        mkdir("/mnt/extsd/fr0g", 0755);
        ini_putl(rec_job.name, "max_g10", rec_job.g10, REC_FILE);
        ini_putl(rec_job.name, "fastest_spin", rec_job.spin, REC_FILE);
        ini_putl(rec_job.name, "tricks", rec_job.tricks, REC_FILE);
        ini_putl(rec_job.name, "flight_tenths", rec_job.tenths, REC_FILE);
        ini_putl(rec_job.name, "airtime_tenths", rec_job.air, REC_FILE);
    }
    rec_busy = false;
    return NULL;
}
static bool rec_start(int kind) {
    pthread_t t;
    rec_kind = kind, rec_busy = true;
    if (pthread_create(&t, NULL, rec_thread, NULL) == 0) {
        pthread_detach(t);
        return true;
    }
    rec_busy = false;
    return false;
}
static bool rec_want_load;
static void rec_load(const char *cn) {
    if (!cn[0] || strcmp(cn, rec_name) == 0)
        return;
    snprintf(rec_name, sizeof(rec_name), "%s", cn);
    rec_g10 = rec_spin = rec_tricks = rec_tenths = rec_air = 0;
    rec_want_load = true;
}
static void rec_save(void) {
    if (rec_name[0])
        rec_save_pending = true;
}
static void rec_io(void) {   // every tick, from the UI: hand jobs over, take results, never wait
    if (rec_got_ready) {
        rec_got_ready = false;
        if (!strcmp(rec_got.name, rec_name)) {   // keep anything this session already beat
            if (rec_got.g10 > rec_g10) rec_g10 = rec_got.g10;
            if (rec_got.spin > rec_spin) rec_spin = rec_got.spin;
            if (rec_got.tricks > rec_tricks) rec_tricks = rec_got.tricks;
            if (rec_got.tenths > rec_tenths) rec_tenths = rec_got.tenths;
            if (rec_got.air > rec_air) rec_air = rec_got.air;
        }
    }
    if (rec_busy)
        return;
    if (rec_want_load) {
        rec_want_load = false;
        memset(&rec_job, 0, sizeof(rec_job));
        snprintf(rec_job.name, sizeof(rec_job.name), "%s", rec_name);
        rec_start(1);
    } else if (rec_save_pending && rec_name[0]) {
        rec_save_pending = false;
        rec_job = (rec_t){.g10 = rec_g10, .spin = rec_spin, .tricks = rec_tricks, .tenths = rec_tenths, .air = rec_air};
        snprintf(rec_job.name, sizeof(rec_job.name), "%s", rec_name);
        rec_start(2);
    }
}

// the current craft's records (for the boot console)
void f3_records(int *g10, int *spin, int *tenths) { *g10 = rec_g10, *spin = rec_spin, *tenths = rec_tenths; }

// ---------------- the flight ----------------
static int fl_tricks, fl_g10, fl_min_cv, fl_spin, fl_count[NTR], fl_rpm;
static bool pb_g, pb_spin;
static float seq_peak;   // fastest rotation in the trick being detected, deg/s

static void trick(uint32_t ms, int id, int spin) {
    fl_tricks++;
    fl_count[id]++;
    F3.tricks = fl_tricks;
    char sub[24];
    if (spin > 0) {
        snprintf(sub, sizeof(sub), "%d DEG/S", spin);
        if (spin > fl_spin)
            fl_spin = spin;
        F3.spin = fl_spin;
        if (rec_spin > 0 && spin > rec_spin && !pb_spin) {
            pb_spin = true;
            pop(ms, F3_POP_PB, "NEW PB", "SPIN", sub);
            rec_spin = spin;
            snprintf(sub, sizeof(sub), "%d/S", spin);
            fr0g_log(ms, TR[id].name, sub);
            return;
        }
        if (spin > rec_spin)
            rec_spin = spin;
    } else
        sub[0] = '\0';
    pop(ms, F3_POP_TRICK, TR[id].l1, TR[id].l2, sub);
    if (spin > 0)
        snprintf(sub, sizeof(sub), "%d/S", spin);
    fr0g_log(ms, TR[id].name, sub);
}

void f3_reset_pack(void) {
    F3.sh_n = F3.sh_i = 0;
    F3.tricks = F3.spin = F3.peak_g10 = 0;
    F3.recap_until = 0;
    F3.pace_s = -1;
    F3.legend_until = 0;
    F3.first_arm_done = false;
}

void fr0g3_tick(uint32_t ms, bool live) {
    static uint32_t last_live = 0, stk_ms = 0, last_ms = 0;
    if (!live) {
        if (ms - last_live > 8000 && last_live)
            f3_reset_pack(), last_live = 0;
        return;
    }
    if (!last_live || ms - last_live > 8000)
        f3_reset_pack();
    last_live = ms;
    const uint32_t dt = ms - last_ms < 500 ? ms - last_ms : 0;
    last_ms = ms;

    const char *cn = D.name;
    if (cn[0] == 'M' && cn[1] == 'K')
        cn += cn[2] == '.' ? 3 : 2;
    rec_load(cn);
    rec_io();
    const bool armed = D.flags & 1;
    const bool sticks = !D.analog || D.has_fr0g || fr0g_rs_fresh();

    // stick history, 30 Hz
    if (sticks && ms - stk_ms >= 33) {
        stk_ms = ms;
        for (int k = 0; k < 4; k++) {   // 4.2: the radio's own sticks when they're coming in
            const int v = fr0g_stick(k);
            F3.sh[k][F3.sh_i] = (uint8_t)(v < 0 ? 0 : v > 199 ? 199 : v);
        }
        F3.sh_i = (F3.sh_i + 1) % F3_HIST;
        if (F3.sh_n < F3_HIST)
            F3.sh_n++;
    }
    F3.sticks = sticks;

    // arming edges: legend on the pack's first arm, recap on disarm
    static bool was_armed = false;
    static int arm_tenths0 = 0;
    static uint32_t arm_ms = 0;
    if (armed && !was_armed) {
        fr0g_ar_takeoff();
        arm_ms = ms;
        arm_tenths0 = D.tenths;
        fl_tricks = fl_g10 = fl_spin = fl_rpm = 0;
        memset(fl_count, 0, sizeof(fl_count));
        fl_min_cv = 9999;
        pb_g = pb_spin = false;
        F3.tricks = F3.spin = F3.peak_g10 = 0;
        F3.recap_until = 0;
        if (!F3.first_arm_done) {
            F3.first_arm_done = true;
            F3.legend_until = ms + 4000;
        }
    }
    if (!armed && was_armed) {
        // this flight only: the FC's armed timer runs across a whole pack; stock FCs on analog send none
        const int tenths = D.tenths > arm_tenths0 ? D.tenths - arm_tenths0 : (int)((ms - arm_ms) / 100);
        const bool doom = fr0g_ar_landed((uint32_t)tenths / 10) || fr0g_race_flown();   // he played: Doom counts it up, not us
        if (tenths >= 100 || ms - arm_ms > 10000) {
            int n = 0;
            char v[24];
            snprintf(v, sizeof(v), "%d:%02d", tenths / 600, (tenths / 10) % 60);
            snprintf(F3.rc_l[n], 16, "TIME"), snprintf(F3.rc_v[n++], 24, "%s%s", v, rec_tenths > 0 && tenths > rec_tenths ? " PB" : "");
            rec_air += tenths;   // every flight adds to the craft's total airtime
            {
                const int t = rec_air / 10;
                if (t >= 3600)
                    snprintf(v, sizeof(v), "%d:%02d:%02d", t / 3600, (t / 60) % 60, t % 60);
                else
                    snprintf(v, sizeof(v), "%d:%02d", t / 60, t % 60);
                snprintf(F3.rc_l[n], 16, "TOTAL AIRTIME"), snprintf(F3.rc_v[n++], 24, "%s", v);
            }
            snprintf(F3.rc_l[n], 16, "TRICKS"), snprintf(F3.rc_v[n++], 24, "%d%s", fl_tricks, rec_tricks > 0 && fl_tricks > rec_tricks ? " PB" : "");
            if (fl_spin)
                snprintf(F3.rc_l[n], 16, "FASTEST SPIN"), snprintf(F3.rc_v[n++], 24, "%d/S%s", fl_spin, pb_spin ? " PB" : "");
            else if (fl_rpm > 0)   // 4.5: no spins this flight: the hardest the motors worked instead of a dash
                snprintf(F3.rc_l[n], 16, "TOP RPM"), snprintf(F3.rc_v[n++], 24, "%d.%dK", fl_rpm / 1000, (fl_rpm / 100) % 10);
            snprintf(F3.rc_l[n], 16, "PEAK G"), snprintf(F3.rc_v[n++], 24, "%d.%d%s", fl_g10 / 10, fl_g10 % 10, pb_g ? " PB" : "");
            if (fl_min_cv < 9999)
                snprintf(F3.rc_l[n], 16, "LOW CELL"), snprintf(F3.rc_v[n++], 24, "%d.%02dV", fl_min_cv / 100, fl_min_cv % 100);
            F3.rc_n = n;
            // which tricks, most first
            F3.rc_combo[0] = '\0';
            for (int k = 0; k < 3; k++) {
                int best = -1;
                for (int i = 0; i < NTR; i++)
                    if (fl_count[i] > 0 && (best < 0 || fl_count[i] > fl_count[best]))
                        best = i;
                if (best < 0)
                    break;
                char t[20];
                snprintf(t, sizeof(t), "%s%s X%d", F3.rc_combo[0] ? "  " : "", TR[best].name, fl_count[best]);
                strncat(F3.rc_combo, t, sizeof(F3.rc_combo) - strlen(F3.rc_combo) - 1);
                fl_count[best] = -fl_count[best];   // taken
            }
            for (int i = 0; i < NTR; i++)
                if (fl_count[i] < 0)
                    fl_count[i] = -fl_count[i];
            F3.recap_until = doom ? 0 : ms + 8000;
            if (fl_tricks > rec_tricks)
                rec_tricks = fl_tricks;
            if (tenths > rec_tenths)
                rec_tenths = tenths;
            rec_save();
        }
    }
    was_armed = armed;
    F3.recap = ms < F3.recap_until && !armed;
    F3.legend = ms < F3.legend_until;

    // flight stats
    if (armed) {
        if (D.g10 > fl_g10) {
            fl_g10 = D.g10;
            F3.peak_g10 = fl_g10;
            if (rec_g10 > 0 && fl_g10 > rec_g10 && !pb_g && fl_g10 >= 30) {
                pb_g = true;
                char v[16];
                snprintf(v, sizeof(v), "%d.%dG", fl_g10 / 10, fl_g10 % 10);
                pop(ms, F3_POP_PB, "NEW PB", "MAX G", v);
            }
            if (fl_g10 > rec_g10)
                rec_g10 = fl_g10;
        }
        if (ms - arm_ms > 3000 && D.cv > 250 && D.cv < fl_min_cv)
            fl_min_cv = D.cv;
        {
            const int avg = (D.mot[0] + D.mot[1] + D.mot[2] + D.mot[3]) / 4;
            if (avg > fl_rpm && avg < 90000)
                fl_rpm = avg;
        }
    }

    // ---- mode switches (angle, horizon, air mode): pop like a trick on a real change, with fresh data.
    // 4.5: angle and horizon join air mode. If two flip at once (angle -> horizon) the one switching on wins.
    {
        static const struct {
            int bit;
            const char *name;
        } SW[] = {{32, "AIR MODE"}, {8, "ANGLE MODE"}, {16, "HORIZON"}};
        static int sw_prev = -1;
        static uint32_t sw_seen = 0;
        const int cur = D.flags & (8 | 16 | 32);
        // 6.7l: the quiet window is a flag plus a start time; 6.7j compared against 0 on a wall clock that is
        // past 2^31 half the time, which silenced every mode pop
        static uint32_t sw_epoch, sw_quiet_t;
        static bool sw_quiet;
        if (sw_epoch != fr0g_quad_epoch)   // 6.7j: another quad picked on the radio - 3 s of settling, no pops
            sw_epoch = fr0g_quad_epoch, sw_quiet = true, sw_quiet_t = ms, sw_prev = -1;
        if (sw_quiet && ms - sw_quiet_t >= 3000)
            sw_quiet = false;
        if (ms - sw_seen > 2000 || sw_quiet)
            sw_prev = -1;   // data gap / new quad: don't pop the first reading
        sw_seen = ms;
        if (sw_prev >= 0 && cur != sw_prev) {
            int pick = -1;
            for (int i = 0; i < 3; i++)
                if ((cur ^ sw_prev) & SW[i].bit)
                    if (pick < 0 || ((cur & SW[i].bit) && !(cur & SW[pick].bit)))
                        pick = i;
            for (int i = 0; i < 3; i++)
                if ((cur ^ sw_prev) & SW[i].bit) {
                    if (i > 0 && !(cur & SW[i].bit) && !(cur & (8 | 16)))
                        fr0g_log(ms, "ACRO MODE", "ON");
                    else
                        fr0g_log(ms, SW[i].name, (cur & SW[i].bit) ? "ON" : "OFF");
                }
            const bool on = cur & SW[pick].bit;
            if (!on && pick > 0 && !(cur & (8 | 16)))   // 5.7: angle/horizon off = acro on
                pop(ms, F3_POP_ON, "ACRO MODE", "ON", "");
            else
                pop(ms, on ? F3_POP_ON : F3_POP_OFF, SW[pick].name, on ? "ON" : "OFF", "");
        }
        sw_prev = cur;
    }

    // ---- trick detector: travel of the gravity direction in the body frame
    static float gx, gy, gz, acc, Sx, Sy, thr_sum;
    static int thr_n;
    static bool have = false;
    static uint32_t seq_t0, last_rot, last_sample;
    static int last_roll = 99999, last_pitch = 99999;
    if (D.att_ok && (D.roll != last_roll || D.pitch != last_pitch || ms - last_sample > 300)) {
        const float sdt = (ms - last_sample) / 1000.0f;
        last_sample = ms;
        last_roll = D.roll, last_pitch = D.pitch;
        const float r = D.roll * 0.00174533f, p = D.pitch * 0.00174533f;   // decidegrees -> rad; pitch nose-up +
        const float x = -sinf(p), y = sinf(r) * cosf(p), z = cosf(r) * cosf(p);
        if (have && sdt > 0 && sdt < 1.0f) {
            float d = gx * x + gy * y + gz * z;
            d = d > 1 ? 1 : d < -1 ? -1 : d;
            const float step = acosf(d) * 57.2958f, rate = step / sdt;
            F3.rot += (rate - F3.rot) * 0.35f;
            if (armed && rate > 150) {
                if (!acc)
                    seq_t0 = ms, thr_sum = 0, thr_n = 0, Sx = Sy = 0, seq_peak = 0;
                if (rate > seq_peak)
                    seq_peak = rate;
                acc += step;
                Sx += -(gy * z - gz * y);   // roll rate share  (-(g x g')_x)
                Sy += -(gz * x - gx * z);   // pitch rate share (-(g x g')_y), nose up +
                thr_sum += D.thr, thr_n++;
                last_rot = ms;
                if (acc >= 330) {
                    const float ax = fabsf(Sx), ay = fabsf(Sy), dur = (ms - seq_t0) / 1000.0f, thr = thr_n ? thr_sum / thr_n : 0;
                    // around the roll axis = ROLL, around pitch = FLIP (front or back, it's a flip)
                    (void)dur, (void)thr;
                    const int id = ax >= ay ? T_ROLL : T_FLIP;
                    trick(ms, id, (int)(seq_peak / 10) * 10);
                    acc -= 360;
                    seq_peak = 0;
                    if (acc < 0)
                        acc = 0;
                    Sx = Sy = 0, seq_t0 = ms, thr_sum = 0, thr_n = 0;
                }
            } else if (ms - last_rot > 400)
                acc = 0;
        } else if (sdt >= 1.0f)
            F3.rot = 0;
        gx = x, gy = y, gz = z, have = true;
    }
    if (ms - last_sample > 600)
        F3.rot *= 0.9f;

    if (armed) {
        // yaw spin: yaw stick held hard over 0.6 s
        static uint32_t yaw_t = 0;
        static bool yaw_done = false;
        if (sticks && (D.stk[0] < 15 || D.stk[0] > 184)) {
            if (!yaw_t)
                yaw_t = ms;
            if (!yaw_done && ms - yaw_t > 600)
                trick(ms, T_YAW, 0), yaw_done = true;
        } else
            yaw_t = 0, yaw_done = false;
    }

    // battery pace: slope of the smoothed cell voltage over the last minute while armed
    static float pv[30], pt[30];
    static int pn = 0, pi = 0;
    static uint32_t p_ms = 0;
    const float cv = fr0g_batt_cv();
    if (armed && cv > 2.5f && ms - p_ms >= 2000) {
        p_ms = ms;
        pv[pi] = cv, pt[pi] = ms / 1000.0f;
        pi = (pi + 1) % 30;
        if (pn < 30)
            pn++;
    }
    if (!armed)
        pn = 0, pi = 0;
    F3.pace_s = -1;
    if (pn >= 10 && cv < 3.85f) {
        float mt = 0, mv = 0;
        for (int i = 0; i < pn; i++)
            mt += pt[i], mv += pv[i];
        mt /= pn, mv /= pn;
        float sxy = 0, sxx = 0;
        for (int i = 0; i < pn; i++)
            sxy += (pt[i] - mt) * (pv[i] - mv), sxx += (pt[i] - mt) * (pt[i] - mt);
        const float slope = sxx > 0 ? sxy / sxx : 0;   // V per second
        if (slope < -0.0004f) {
            const float s = (cv - 3.30f) / -slope;
            F3.pace_s = s < 0 ? 0 : s > 900 ? 900 : (int)(s / 10) * 10;
        }
    }
    (void)dt;
}
