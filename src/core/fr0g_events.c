// What goes into the log besides tricks, modes, warnings and the reason for a disarm: things that were measured, once each, when they mean something.
// Two rules keep it from chattering. Everything waits its turn: one line at a time, so each is seen typing in, and what has waited too long is dropped.
// And every kind has a pause of its own before it may come again, with one pause for all of them together. Only what matters now goes straight in
#include "core/fr0g_events.h"
#include "core/fr0g_hud_int.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

volatile int fr0g_cpu_pct = -1;
volatile uint32_t fr0g_sheet_n;
volatile int fr0g_sheet_id, fr0g_sheet_us;

#define TECH lv_color_hex(0x35C6FF)
#define GOOD lv_color_hex(0x2FE28A)
#define CARE lv_color_hex(0xFFD23F)
#define BAD lv_color_hex(0xFF2A3A)
#define ONE_MS 1100      // from one line to the next
#define CHAT_MS 5000     // and between two that are only interesting

typedef struct {
    char e[16], v[12];
    lv_color_t c;
    uint32_t till;
} line_t;
static line_t Q[10];
static int nq;
static uint32_t chat_at;
static bool chatted;
static void put(uint32_t ms, uint32_t keep, lv_color_t c, const char *e, const char *f, va_list a) {
    if (nq >= (int)(sizeof(Q) / sizeof(Q[0])))
        return;
    line_t *q = &Q[nq++];
    snprintf(q->e, sizeof(q->e), "%s", e);
    vsnprintf(q->v, sizeof(q->v), f, a);
    q->c = c, q->till = ms + keep;
}
static void say(uint32_t ms, lv_color_t c, const char *e, const char *f, ...) {   // in its turn
    va_list a;
    va_start(a, f), put(ms, 9000, c, e, f, a), va_end(a);
}
static void now_(uint32_t ms, lv_color_t c, const char *e, const char *f, ...) {   // at once
    char v[12];
    va_list a;
    va_start(a, f), vsnprintf(v, sizeof(v), f, a), va_end(a);
    fr0g_log_c(ms, e, v, c);
}
// only interesting: when nothing else is waiting and its own pause is over. True: it was said
static bool chat(uint32_t ms, uint32_t *at, uint32_t pause, lv_color_t c, const char *e, const char *f, ...) {
    const bool rare = pause <= 10000;   // it only happens if you make it happen: it doesn't wait for the rest
    if (nq > (rare ? 2 : 0) || (!rare && chatted && ms - chat_at < CHAT_MS) || (*at && ms - *at < pause))
        return false;
    va_list a;
    va_start(a, f), put(ms, 3000, c, e, f, a), va_end(a);
    *at = ms ? ms : 1, chat_at = ms, chatted = true;
    return true;
}
static void next_line(uint32_t ms) {
    while (nq && (int32_t)(ms - Q[0].till) > 0)
        memmove(Q, Q + 1, sizeof(Q[0]) * (size_t)--nq);
    if (!nq || (n_ev && ms - EV[0].born < ONE_MS))
        return;
    fr0g_log_c(ms, Q[0].e, Q[0].v, Q[0].c);
    memmove(Q, Q + 1, sizeof(Q[0]) * (size_t)--nq);
}

// a new highest: said when it has stopped climbing, and only if it is a good step above the last one said
typedef struct {
    int top, said;
    uint32_t t, at;
} peak_t;
static bool peaked(peak_t *p, uint32_t ms, int x, int least) {
    if (x > p->top)
        p->top = x, p->t = ms;
    return p->top >= least && p->top * 10 >= p->said * 11 && p->top > p->said && ms - p->t > 900;
}

void fr0g_events(uint32_t ms, bool armed) {
    static bool was, lifted, rec, rec_said, turtle, crash, lock, heavy_known;
    static uint32_t arm_ms, lift_ms, low_t, inv_t, t[24], stall_t[4], spun_t[4], bal_t, sec_t, gap_t, sheet, quad;
    static int mah0, mah_mark, core_mark, vtx_mark, mw, range, vid_min, sag_n, sag_said, bal_n, ticks, hz, gap;
    static float bal[4], res;
    static peak_t amps, rpm, load;
    static char block[16];
    static struct { uint32_t t; int cv, da; } s[24];
    enum { T_FALL, T_INV, T_SAG, T_BAL, T_MW, T_RANGE, T_VID, T_CPU, T_TAG, T_TEL, T_AMP, T_RPM, T_G, T_IR, T_HZ, T_LOCK, T_BLOCK, T_PACE, T_STALL };
    const bool hd = !D.analog;

    ticks++;
    if (ms - sec_t >= 1000)
        hz = (int)((uint32_t)ticks * 1000 / (ms - sec_t)), ticks = 0, sec_t = ms;
    if (quad != fr0g_quad_epoch)   // another quad: nothing of the last one counts
        quad = fr0g_quad_epoch, nq = 0, mw = 0, core_mark = 0, vtx_mark = 0, gap = 0, turtle = crash = false, rec = FG.rec, block[0] = 0;

    // ---- turtle and crash, from what the quad says (HDZero; on analog it doesn't send its warnings)
    const bool tu = strstr(D.wtxt, "CRASH FLIP") != NULL, cr = !tu && strstr(D.wtxt, "CRASH") && !strstr(D.wtxt, "SW");
    if (tu != turtle)
        turtle = tu, now_(ms, tu ? CARE : GOOD, "TURTLE MODE", tu ? "ON" : "OFF");
    if (cr != crash) {
        crash = cr;
        if (cr)
            now_(ms, BAD, "CRASH MODE", "%s", "");
    }
    // ---- why it won't arm
    if (!armed && D.wtxt[0] && !tu && !wrn_ignored(D.wtxt) && core_temp(D.wtxt) < 0 && !strstr(D.wtxt, "BAT") && !strstr(D.wtxt, "LAND") && !strstr(D.wtxt, "GRACE") && !strstr(D.wtxt, "BEACON")) {
        if (strcmp(block, D.wtxt) && (!t[T_BLOCK] || ms - t[T_BLOCK] > 3000)) {
            snprintf(block, sizeof(block), "%s", D.wtxt);
            t[T_BLOCK] = ms | 1, say(ms, CARE, "NO ARM", "%.11s", D.wtxt);
        }
    } else if (armed)
        block[0] = 0;

    // ---- arming: the state of everything, one line after another
    if (armed && !was) {
        nq = 0;
        arm_ms = ms, lifted = rec_said = false, low_t = inv_t = 0;
        memset(&amps, 0, sizeof(amps)), memset(&rpm, 0, sizeof(rpm)), memset(&load, 0, sizeof(load));
        memset(t, 0, sizeof(t)), memset(s, 0, sizeof(s)), memset(bal, 0, sizeof(bal)), memset(stall_t, 0, sizeof(stall_t)), memset(spun_t, 0, sizeof(spun_t));
        bal_n = 0, bal_t = ms, heavy_known = false, sag_n = sag_said = 0, res = 0, range = -80, vid_min = 1000, gap = 0;
        mah0 = D.mah, mah_mark = D.mah / 100, chatted = false;
        if (D.cv > 250)
            say(ms, D.cv >= 400 ? GOOD : CARE, "PACK", "%d.%02dV", D.cv / 100, D.cv % 100);
        if (fr0g_link_fresh() && FL.rate >= 0) {
            if (D.rssi_dbm)
                say(ms, TECH, "RC LINK", "%d DBM", D.rssi_dbm);
            say(ms, TECH, "RC RATE", "%s", fr0g_rate_name(FL.rate));
        }
        if (D.temp_c > 0)
            say(ms, TECH, "FC CORE", "%dC", D.temp_c), core_mark = D.temp_c / 10;
    }
    if (!armed && was) {
        nq = 0;
        const uint32_t secs = (ms - arm_ms) / 1000;
        const int used = D.mah - mah0;
        if (secs >= 15 && used > 5) {
            say(ms, TECH, "PACK USED", "%d MAH", used);
            const int avg = (int)((uint32_t)used * 36 / secs);   // tenths of an amp
            say(ms, TECH, "AVG DRAW", "%d.%dA", avg / 10, avg % 10);
        }
        if (sag_n >= 3 && res > 0)
            say(ms, TECH, "CELL IR", "%d MOHM", (int)(res + .5f));
    }
    // ---- the recording: nothing is worse than flying the best line of the day without it
    if (armed && !rec_said && ms - arm_ms > 5000)
        rec_said = true, FG.rec ? (void)0 : now_(ms, BAD, "RECORDER", "NOT ROLLING");
    if (FG.rec != rec) {
        rec = FG.rec;
        say(ms, rec ? GOOD : TECH, "RECORDER", rec ? "ROLLING" : "STOPPED");
    }
    if (hd && FG.llock != lock) {
        lock = FG.llock;
        if (armed)
            chat(ms, &t[T_LOCK], 20000, TECH, "LATENCY LOCK", lock ? "ON" : "OFF");
    }
    // ---- the numbers from the quad stopped, and came back
    const int age = fr0g_quad_age();
    if (armed && age > 1200) {
        if (!gap)
            now_(ms, CARE, "TELEMETRY", "LOST"), gap_t = ms - (uint32_t)age;
        gap = age;
    } else if (gap && age >= 0 && age < 400) {
        const int g = (int)((ms - gap_t) / 100);
        now_(ms, GOOD, "TELEMETRY", "BACK %d.%dS", g / 10, g % 10);
        gap = 0;
    }
    was = armed;
    if (!armed || gap) {   // old numbers prove nothing
        low_t = inv_t = 0, bal_n = 0, bal_t = ms, memset(bal, 0, sizeof(bal));
        next_line(ms);
        return;
    }

    // ---- off the ground
    if (!lifted && D.thr >= 25 && ms - arm_ms > 300)
        lifted = true, lift_ms = ms | 1;
    if (lift_ms && ms - lift_ms > 500) {
        lift_ms = 0;
        if (D.da > 0)
            say(ms, GOOD, "LIFTOFF", "%d.%dA", D.da / 10, D.da % 10);
        else
            say(ms, GOOD, "LIFTOFF", "%s", "");
    }
    // ---- the motors: the hardest they worked, one that has to work harder than the rest, and one that stopped
    const int all = D.mot[0] + D.mot[1] + D.mot[2] + D.mot[3];
    if (peaked(&amps, ms, D.da, 80) && chat(ms, &t[T_AMP], 15000, TECH, "PEAK DRAW", "%d.%dA", amps.top / 10, amps.top % 10))
        amps.said = amps.top;
    if (peaked(&rpm, ms, all / 4 < 90000 ? all / 4 : 0, 20000) && chat(ms, &t[T_RPM], 20000, TECH, "MOTOR PEAK", "%d.%dK", rpm.top / 1000, rpm.top / 100 % 10))
        rpm.said = rpm.top;
    if (peaked(&load, ms, D.g10 < 60 ? D.g10 : 0, 30) && chat(ms, &t[T_G], 12000, TECH, "G LOAD", "%d.%dG", load.top / 10, load.top % 10))
        load.said = load.top;
    for (int i = 0; i < 4; i++) {
        const int rest = (all - D.mot[i]) / 3;
        if (D.mot[i] > 8000)
            spun_t[i] = ms | 1, stall_t[i] = 0;
        else if (rest > 14000 && D.mot[i] < rest / 5 && spun_t[i] && ms - spun_t[i] < 1500) {
            if (!stall_t[i])
                stall_t[i] = ms | 1;
            else if (ms - stall_t[i] > 250 && (!t[T_STALL] || ms - t[T_STALL] > 5000))
                t[T_STALL] = ms | 1, now_(ms, BAD, "MOTOR STALL", "M%d", i + 1);
        } else
            stall_t[i] = 0;
    }
    if (all > 32000 && F3.rot < 90 && lifted)
        for (int i = 0; i < 4; i++)
            bal[i] += (float)D.mot[i] / (float)all, bal_n += i == 3;
    if (ms - bal_t > 12000) {
        int w = 0;
        for (int i = 1; i < 4; i++)
            w = bal[i] > bal[w] ? i : w;
        const float more = bal_n > 150 ? bal[w] / (float)bal_n * 400 - 100 : 0;   // per cent above the four's average
        if (more >= 8 && !heavy_known)
            heavy_known = chat(ms, &t[T_BAL], 60000, more >= 15 ? CARE : TECH, "MOTOR LOAD", "M%d +%d%%", w + 1, (int)(more + .5f));
        bal_n = 0, bal_t = ms, memset(bal, 0, sizeof(bal));
    }
    // ---- the pack: how far it drops when it is asked for a lot, and from that what is in its way inside
    if (D.cv > 250 && D.da >= 0) {
        const int n = (int)(sizeof(s) / sizeof(s[0]));
        if (s[0].cv != D.cv || s[0].da != D.da || ms - s[0].t > 200)
            memmove(s + 1, s, sizeof(s[0]) * (size_t)(n - 1)), s[0].t = ms | 1, s[0].cv = D.cv, s[0].da = D.da;
        int lo = 0, hi = 0;
        for (int i = 1; i < n && s[i].t && ms - s[i].t < 1500; i++)
            lo = s[i].da < s[lo].da ? i : lo, hi = s[i].da > s[hi].da ? i : hi;
        const int di = s[hi].da - s[lo].da, dv = s[lo].cv - s[hi].cv;
        if (lo > hi && hi && di >= 50 && dv >= 5 && (!t[T_IR] || ms - t[T_IR] > 1600)) {   // calm first, then the punch, and it is over
            t[T_IR] = ms | 1;
            const float r = (float)dv * 100 / (float)di;
            res = sag_n++ ? res + (r - res) / (float)(sag_n < 8 ? sag_n : 8) : r;
            if (dv >= 15 && dv >= sag_said + 5 && chat(ms, &t[T_SAG], 25000, dv >= 40 ? CARE : TECH, "VOLT SAG", "-%d.%02dV", dv / 100, dv % 100))
                sag_said = dv;
        }
    }
    if (D.mah / 100 < mah_mark)
        mah_mark = D.mah / 100;
    if (D.mah / 100 > mah_mark) {
        mah_mark = D.mah / 100;
        if (mah_mark <= 5 || mah_mark % 5 == 0)
            say(ms, TECH, "DRAWN", "%d MAH", mah_mark * 100);
    }
    if (F3.pace_s > 0 && F3.pace_s <= 90 && !t[T_PACE])
        chat(ms, &t[T_PACE], 600000, CARE, "PACK LEFT", "%d:%02d", F3.pace_s / 60, F3.pace_s % 60);
    // ---- flying: falling with the motors off, and upside down
    if (D.thr <= 6 && lifted && D.g10 <= 7) {
        if (!low_t)
            low_t = ms | 1;
    } else {
        const uint32_t d = low_t ? ms - low_t : 0;
        low_t = 0;
        if (d >= 700)
            chat(ms, &t[T_FALL], 8000, TECH, "FREEFALL", "%d.%dS", (int)(d / 1000), (int)(d / 100 % 10));
    }
    if (D.att_ok && cosf((float)D.roll * .00174533f) * cosf((float)D.pitch * .00174533f) < -.35f) {
        if (!inv_t)
            inv_t = ms | 1;
    } else {
        const uint32_t d = inv_t ? ms - inv_t : 0;
        inv_t = 0;
        if (d >= 700)
            chat(ms, &t[T_INV], 8000, TECH, "INVERTED", "%d.%dS", (int)(d / 1000), (int)(d / 100 % 10));
    }
    // ---- heat
    if (D.temp_c > 0 && D.temp_c / 10 > core_mark && D.temp_c >= 50)
        core_mark = D.temp_c / 10, say(ms, D.temp_c >= CPU_HOT_C ? BAD : D.temp_c >= 70 ? CARE : TECH, "FC CORE", "%dC", D.temp_c);
    if (hd && FG.vtx_temp > vtx_mark && FG.vtx_temp >= 4)
        vtx_mark = FG.vtx_temp, say(ms, FG.vtx_temp >= 7 ? BAD : CARE, "VTX HEAT", "%d/8", FG.vtx_temp);
    // ---- both radio links
    if (fr0g_link_fresh() && FL.up_mw > 0) {
        if (mw > 0 && FL.up_mw != mw)
            chat(ms, &t[T_MW], 12000, FL.up_mw > mw ? CARE : TECH, "TX POWER", "%d>%dMW", mw, FL.up_mw);
        mw = FL.up_mw;
    }
    if (D.rssi_dbm < range && D.rssi_dbm > -125 && chat(ms, &t[T_RANGE], 10000, CARE, "RC RANGE", "%d DBM", D.rssi_dbm))
        range = D.rssi_dbm - 5;
    const int vid = FG.hdz ? FG.vlq * 100 / 8 : FG.arssi;
    if (vid >= 0) {
        if (vid < 35 && vid < vid_min)
            vid_min = vid;
        else if (vid_min < 1000 && vid >= 60) {
            chat(ms, &t[T_VID], 10000, vid_min < 15 ? BAD : CARE, "VIDEO DIP", "%d%%", vid_min);
            vid_min = 1000;
        }
    }
    // ---- the goggles themselves
    if (fr0g_cpu_pct >= 88)
        chat(ms, &t[T_CPU], 60000, CARE, "GOGGLE CPU", "%d%%", fr0g_cpu_pct);
    else if (fr0g_cpu_pct > 0 && !t[T_CPU] && ms - arm_ms > 25000)
        chat(ms, &t[T_CPU], 60000, TECH, "GOGGLE CPU", "%d%%", fr0g_cpu_pct);
    if (hz > 0 && !t[T_HZ] && ms - arm_ms > 45000)
        chat(ms, &t[T_HZ], 600000, TECH, "HUD RATE", "%d HZ", hz);
    if (fr0g_sheet_n != sheet) {
        sheet = fr0g_sheet_n;
        chat(ms, &t[T_TAG], 25000, TECH, fr0g_sheet_us > 0 ? "TAG LOCK" : "TAG SEEN", fr0g_sheet_us > 0 ? "%02d %d.%dMS" : "%02d", fr0g_sheet_id, fr0g_sheet_us / 1000, fr0g_sheet_us / 100 % 10);
    }
    next_line(ms);
}
