/*
 * fr0gOS: ELRS telemetry for analog quads.
 * Quad FC -> ELRS RX -> radio -> TX backpack -(ESP-NOW)-> goggle backpack (fr0gOS build) -> MSP 0x0011 -> here.
 * Each call is one raw CRSF frame: [sync][len][type][payload...][crc]. Only used while the goggle shows analog video,
 * HDZero quads keep using the richer OSD-stream packet.
 */
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>

#include <minIni.h>

#include "fr0g_hud_int.h"
#include "ui/page_common.h"

static uint32_t wall_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (uint32_t)(tv.tv_sec * 1000u + tv.tv_usec / 1000u);
}
// ELRS telemetry is slow (a fr0g frame can be seconds apart at low telemetry ratios), so the flight clock
// runs locally between frames instead of jumping 0:00 -> 0:06 -> 0:12
static int rx_tenths;
static uint32_t rx_tick, tick_ms;
void fr0g_tlm_tick(uint32_t ms) {
    tick_ms = ms;
    if (!D.analog || !D.has_fr0g || !(D.flags & 1) || ms - rx_tick > 15000)
        return;
    const int t = rx_tenths + (int)((ms - rx_tick) / 100);
    if (t > D.tenths)
        D.tenths = t;
}

static uint32_t be(const uint8_t *p, int n) {
    uint32_t v = 0;
    for (int i = 0; i < n; i++)
        v = (v << 8) | p[i];
    return v;
}

// how old the quad's own numbers are, ms (analog quads: they come over the radio link). -1: none yet
static uint32_t fast_ms;
int fr0g_quad_age(void) { return D.analog && D.has_fr0g && fast_ms ? (int)(wall_ms() - fast_ms) : -1; }

int fr0g_tlm_frames, fr0g_tlm_fr0g, fr0g_tlm_last_type = -1;

// ---- fr0gOS 4.2: the radio's own stick positions. The fr0g ELRS TX build sends the handset's channels to its
// backpack about 66 times a second (a CRSF RC channels frame, wrapped like telemetry); the TX backpack forwards
// it over ESP-NOW, the goggle backpack hands it here. Nothing extra crosses the radio link to the quad.
// Channels arrive in the radio's order: AETR (Betaflight's default) unless the sticks the quad reports fit
// TAER better (checked continuously, see fr0g_rs_map_check).
static float rs_raw[4];          // channels 1..4, -1..1
static void modes_from_radio(const float *aux, int n);
static volatile uint32_t rs_ms;  // when the last frame arrived
static int rs_taer;              // 0 AETR, 1 TAER
volatile float fr0g_radio_ch[16];   // every channel of the radio, -1..1 (live AR reads its trigger here)
static void radio_sticks(const uint8_t *p, int pl) {
    if (pl < 22)
        return;
    uint32_t acc = 0;
    int bits = 0, ch = 0;
    float aux[12];
    for (int i = 0; i < 22 && ch < 16; i++) {
        acc |= (uint32_t)p[i] << bits;
        bits += 8;
        while (bits >= 11 && ch < 16) {
            const int v = (int)(acc & 0x7FF);
            float f = (v - 992) / 819.5f;
            f = f < -1 ? -1 : f > 1 ? 1 : f;
            fr0g_radio_ch[ch] = f;
            if (ch < 4)
                rs_raw[ch] = f;
            else
                aux[ch - 4] = f;
            ch++;
            acc >>= 11;
            bits -= 11;
        }
    }
    rs_ms = wall_ms();
    modes_from_radio(aux, ch - 4);
}

// ---- 6.6: mode switches straight from the radio. ELRS telemetry brings the quad's flight mode late (a second or
// more on an analog quad), so the AIR MODE / ANGLE / ACRO pops came late. The radio's own switches arrive in tens of
// milliseconds, so the goggle learns which switch does what: when the quad reports a mode change, the switch that
// moved just before it is that mode's switch, and the position it moved to means that state. From then on, flipping
// it shows the new mode at once; the quad's report confirms it (and wins if it ever disagrees for long).
// What it learns is kept per quad on the SD card (fr0g_modes.ini), so it's instant from the first flip next time.
#define MODES_INI "/mnt/extsd/fr0g_modes4.ini"   // 6.7g: new file (arming added; anything mislearned is dropped)
#define NMB 3
// air mode, angle, horizon (D.flags bits). 6.7i: arming is NOT predicted any more - a wrong guess flashed the
// end-of-flight report mid-flight; armed / disarmed only ever comes from the quad itself
static const int MB[NMB] = {32, 8, 16};
// each one's switch, its state in each switch zone (-1 unknown), and how many times that's been confirmed
static int8_t mm_ch[NMB] = {-1, -1, -1}, mm_st[NMB][3], mm_n[NMB];
static int8_t az[12] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
// 6.7g: the switch flips of the last 20 s. The quad's report can come many seconds after the flip (slow telemetry),
// so a report is matched to the flip that happened one link-delay earlier, and the delay itself is learned
typedef struct {
    uint32_t t;
    int8_t c, from, to, used;
} flip_t;
static flip_t flips[16];
static int nflip;
static uint32_t lat_ms = 1500;         // how late the quad's reports come, learned from matched flips
static bool lat_known;                 // a match has been confirmed: from then on, match by the delay
static int fc_bits = -1;               // the quad's own last report, -1 none yet
static int hold_mask, hold_val;        // predicted bits shown ahead of the quad's report
static uint32_t hold_until;
static char mm_quad[16];
static int8_t zone(float v) { return v < -0.33f ? 0 : v > 0.33f ? 2 : 1; }
// 6.6g: no SD card access on the telemetry path (that stalled the link: flips seemed ignored, telemetry froze).
// The telemetry side only notes what to load or save; fr0g_modes_io() does the file work from the UI, disarmed.
static volatile bool mm_need_load, mm_dirty;
// 10.6: his quads all have the same switches (28 Dec): left trim, channel 12 = air mode, SB, channel 6, in the middle = angle.
// Nothing to learn there. On 6-1 there was never a chance to: its reports came up to 16 s late and air mode looked dead
static bool mm_fixed;
static void modes_load(void) {
    if (!strcmp(mm_quad, D.name))
        return;
    snprintf(mm_quad, sizeof(mm_quad), "%s", D.name);
    for (int b = 0; b < NMB; b++)
        mm_ch[b] = -1, mm_n[b] = 0, mm_st[b][0] = mm_st[b][1] = mm_st[b][2] = -1;
    hold_mask = 0;
    mm_fixed = strstr(mm_quad, "4-1") || strstr(mm_quad, "4-2") || strstr(mm_quad, "5-1") || strstr(mm_quad, "6-1");
    if (mm_fixed) {
        mm_ch[0] = 7, mm_n[0] = 9, mm_st[0][0] = 0, mm_st[0][1] = mm_st[0][2] = 1;
        mm_ch[1] = 1, mm_n[1] = 9, mm_st[1][1] = 1, mm_st[1][0] = mm_st[1][2] = 0;
    }
    mm_need_load = mm_quad[0] != 0 && !mm_fixed;
}
static void modes_save(void) {
    if (mm_quad[0])
        mm_dirty = true;
}
// 6.9f: the SD work moves off the UI thread too. A slow or stuck card (5-1's recording showed one struggling) could
// hold the UI thread inside a file call and freeze the whole HUD for good. Now a short-lived background thread does
// the reading and writing on a copy of the data; the UI only hands jobs over and picks results up, never waits.
typedef struct {
    char quad[16];
    int8_t ch[NMB], n[NMB], st[NMB][3];
} mm_job_t;
static mm_job_t io_job, io_res;
static volatile bool io_busy, io_res_ready;
static int io_kind;   // 1 load, 2 save
static void *modes_io_thread(void *arg) {
    (void)arg;
    char k[8];
    if (io_kind == 1) {
        for (int b = 0; b < NMB; b++) {
            for (int z = 0; z < 3; z++) {
                snprintf(k, sizeof(k), "m%d_z%d", b, z);
                io_res.st[b][z] = (int8_t)ini_getl(io_job.quad, k, -1, MODES_INI);
            }
            snprintf(k, sizeof(k), "m%d_ch", b);
            io_res.ch[b] = (int8_t)ini_getl(io_job.quad, k, -1, MODES_INI);
            snprintf(k, sizeof(k), "m%d_n", b);
            io_res.n[b] = (int8_t)ini_getl(io_job.quad, k, 0, MODES_INI);
        }
        memcpy(io_res.quad, io_job.quad, sizeof(io_res.quad));
        io_res_ready = true;
    } else {
        for (int b = 0; b < NMB; b++) {
            snprintf(k, sizeof(k), "m%d_ch", b);
            ini_putl(io_job.quad, k, io_job.ch[b], MODES_INI);
            snprintf(k, sizeof(k), "m%d_n", b);
            ini_putl(io_job.quad, k, io_job.n[b], MODES_INI);
            for (int z = 0; z < 3; z++) {
                snprintf(k, sizeof(k), "m%d_z%d", b, z);
                ini_putl(io_job.quad, k, io_job.st[b][z], MODES_INI);
            }
        }
    }
    io_busy = false;
    return NULL;
}
static void io_start(int kind) {
    pthread_t t;
    io_kind = kind, io_busy = true;
    if (pthread_create(&t, NULL, modes_io_thread, NULL) == 0)
        pthread_detach(t);
    else
        io_busy = false;
}
void fr0g_modes_io(uint32_t ms, bool armed) {
    static uint32_t last;
    if (io_res_ready) {   // a load finished: take what it found, for the quad it was for
        io_res_ready = false;
        if (!strcmp(io_res.quad, mm_quad))
            for (int b = 0; b < NMB; b++)
                if (mm_ch[b] < 0)   // learned something already this session: keep it
                    memcpy(mm_st[b], io_res.st[b], 3), mm_ch[b] = io_res.ch[b], mm_n[b] = io_res.n[b];
    }
    if (io_busy)
        return;
    if (mm_need_load) {
        mm_need_load = false;
        snprintf(io_job.quad, sizeof(io_job.quad), "%s", mm_quad);
        io_start(1);
        return;
    }
    if (mm_dirty && !armed && ms - last > 5000 && mm_quad[0]) {
        mm_dirty = false, last = ms;
        snprintf(io_job.quad, sizeof(io_job.quad), "%s", mm_quad);
        memcpy(io_job.ch, mm_ch, sizeof(io_job.ch)), memcpy(io_job.n, mm_n, sizeof(io_job.n));
        memcpy(io_job.st, mm_st, sizeof(io_job.st));
        io_start(2);
    }
}
static void modes_from_radio(const float *aux, int n) {
    const uint32_t now = wall_ms();
    modes_load();
    for (int c = 0; c < n && c < 12; c++) {
        const int8_t z = zone(aux[c]);
        if (z == az[c])
            continue;
        const int8_t from = az[c];
        az[c] = z;
        if (from < 0 || fc_bits < 0)
            continue;
        if (nflip == 16)
            memmove(flips, flips + 1, sizeof(flip_t) * 15), nflip--;
        flips[nflip++] = (flip_t){now, (int8_t)c, from, z, 0};
        for (int b = 0; b < NMB; b++)   // a learned switch moved: show its new state now, until the quad catches up
            if (mm_ch[b] == c && mm_n[b] >= 2 && mm_st[b][z] >= 0) {
                const int want = mm_st[b][z] ? MB[b] : 0;
                const uint32_t hold = mm_fixed ? 15000 : lat_ms * 3 / 2 + 1500;
                hold_mask |= MB[b], hold_val = (hold_val & ~MB[b]) | want, hold_until = now + (hold < 15000 ? hold : 15000);
                D.flags = (D.flags & ~MB[b]) | want;
            }
    }
}
// every report of the quad's flags goes through here: learn from it, and keep a fresh prediction until it agrees
static int modes_from_quad(int fl) {
    const uint32_t now = wall_ms();
    modes_load();
    const int bits = fl & (8 | 16 | 32);
    if (fc_bits >= 0 && !mm_fixed)
        for (int b = 0; b < NMB; b++) {
            if (!((bits ^ fc_bits) & MB[b]))
                continue;
            // the flip this report answers. Reports come back in order, one link-delay late: until that delay is
            // known it's the oldest flip not yet answered; after, the unanswered one closest to a delay ago - and
            // only if no other switch flipped near it (otherwise it's a guess: skip it)
            int best = -1;
            uint32_t bd = 0xFFFFFFFF;
            for (int i = 0; i < nflip; i++) {
                const uint32_t age = now - flips[i].t;
                if (age > 20000 || flips[i].used)
                    continue;
                if (mm_ch[b] >= 0 && mm_n[b] >= 2 && flips[i].c != mm_ch[b])
                    continue;   // a known switch: only its own flips answer
                const uint32_t d = !lat_known ? 0xFFFFFFFF - age : age > lat_ms ? age - lat_ms : lat_ms - age;
                if (d < bd)
                    bd = d, best = i;
            }
            if (best < 0)
                continue;
            if (lat_known) {
                const uint32_t tol = lat_ms / 3 + 700;
                bool clear = bd < tol;
                for (int i = 0; i < nflip && clear; i++)
                    if (i != best && !flips[i].used && flips[i].c != flips[best].c) {
                        const uint32_t g = flips[i].t > flips[best].t ? flips[i].t - flips[best].t : flips[best].t - flips[i].t;
                        if (g < tol)
                            clear = false;
                    }
                if (!clear)
                    continue;
            }
            for (int i = 0; i <= best; i++)   // this flip is answered, and anything older is stale
                flips[i].used = 1;
            const flip_t *fp = &flips[best];
            const int8_t s1 = (bits & MB[b]) ? 1 : 0, s0 = (fc_bits & MB[b]) ? 1 : 0;
            if (mm_ch[b] != fp->c)
                mm_ch[b] = fp->c, mm_st[b][0] = mm_st[b][1] = mm_st[b][2] = -1, mm_n[b] = 0;
            mm_n[b] = mm_st[b][fp->to] == s1 || mm_st[b][fp->to] < 0 ? (mm_n[b] < 9 ? mm_n[b] + 1 : 9) : 1;
            mm_st[b][fp->to] = s1, mm_st[b][fp->from] = s0;
            const uint32_t lat = now - fp->t;
            lat_ms = lat_known ? (lat_ms * 3 + lat) / 4 : lat;
            if (mm_n[b] >= 2)
                lat_known = true;
            modes_save();
        }
    fc_bits = bits;
    if (hold_mask) {
        if ((bits & hold_mask) == (hold_val & hold_mask))
            hold_mask = 0;   // the quad agrees: its report rules again
        else if (now > hold_until) {   // it never agreed: that switch was wrong (arming can just be refused)
            for (int b = 0; b < NMB && !mm_fixed; b++)   // fixed: only show what the quad says again
                if (MB[b] != 1 && hold_mask & MB[b] && ((bits ^ hold_val) & MB[b]))
                    mm_ch[b] = -1, mm_n[b] = 0, mm_st[b][0] = mm_st[b][1] = mm_st[b][2] = -1, modes_save();
            hold_mask = 0;
        } else
            fl = (fl & ~hold_mask) | (hold_val & hold_mask);
    }
    return fl;
}
// 6.7j: the radio switched to another quad's model. Everything the HUD knows about the last quad goes, so the new
// one doesn't start under its timer, cell, temperature and modes (4-1 booted showing 4-2's 2:20 and 0.00 V)
volatile uint32_t fr0g_quad_epoch;
void fr0g_quad_reset(void) {
    D = (fr0g_data_t){.stk = {100, 0, 100, 100}, .alt_dm = -999999};
    fc_bits = -1, hold_mask = 0, nflip = 0, mm_quad[0] = '\0';
    for (int c = 0; c < 12; c++)
        az[c] = -1;
    fr0g_quad_epoch++;
}
// 6.9: radio link for the HUD
fr0g_link_t FL = {.rate = -1, .up_mw = -1, .dn_lq = -1, .tlm_denom = -1, .max_mw = -1};
static uint32_t fl_ms, fr_ms;
bool fr0g_link_fresh(void) { return fl_ms && wall_ms() - fl_ms < 3000; }
// MK5-1's front lights: the same switch, SC (channel 7), by the same rule as in the quad. 0 = off, 1 = high beams, 2 = police
int fr0g_lights(void) {
    if (!rs_ms || wall_ms() - rs_ms > 1000 || !strstr(D.name, "5-1"))
        return 0;
    const float v = fr0g_radio_ch[6];
    return v > 0.39f ? 2 : v > -0.39f ? 1 : 0;
}
bool fr0g_radio_fresh(void) { return fr_ms && wall_ms() - fr_ms < 3000; }
const char *fr0g_rate_name(int r) {
    static const char *N24[] = {"25Hz", "50Hz", "100Hz", "100 FULL", "150Hz", "200Hz", "200 FULL", "250Hz", "333 FULL", "500Hz",
                                "D250", "D500", "F500", "F1000", "DK250", "DK500", "K1000"};
    static const char *N9[] = {"25Hz", "50Hz", "100Hz", "100 FULL", "150Hz", "200Hz", "200 FULL", "250Hz", "333 FULL", "500Hz", "D50", "K1000"};
    if (r >= 20 && r <= 36)
        return N24[r - 20];
    if (r >= 0 && r <= 11)
        return N9[r];
    if (r == 100)
        return "X100 FULL";
    if (r == 101)
        return "X150";
    return "--";
}
bool fr0g_rs_fresh(void) { return rs_ms && wall_ms() - rs_ms < 300; }
uint32_t fr0g_rs_stamp(void) { return rs_ms; }
uint32_t fr0g_rs_age(void) { return rs_ms ? wall_ms() - rs_ms : 0xffffffffu; }
// k: 0 yaw, 1 throttle, 2 roll, 3 pitch
float fr0g_rs(int k) {
    static const int AETR[4] = {3, 2, 0, 1}, TAER[4] = {3, 0, 1, 2};
    return rs_raw[(rs_taer ? TAER : AETR)[k & 3]];
}
// the quad's own view of the sticks (when it sends any) decides the channel order
void fr0g_rs_map_check(void) {
    static float err[2];
    static int last[4] = {-1, -1, -1, -1};
    if (!fr0g_rs_fresh())
        return;
    bool fresh = false;
    for (int k = 0; k < 4; k++)
        fresh |= D.stk[k] != last[k], last[k] = D.stk[k];
    if (!fresh)
        return;
    const float fthr = D.stk[1] / 99.5f - 1, froll = D.stk[2] / 99.5f - 1;
    const float ea = (rs_raw[2] - fthr) * (rs_raw[2] - fthr) + (rs_raw[0] - froll) * (rs_raw[0] - froll);
    const float et = (rs_raw[0] - fthr) * (rs_raw[0] - fthr) + (rs_raw[1] - froll) * (rs_raw[1] - froll);
    err[0] += (ea - err[0]) * 0.05f, err[1] += (et - err[1]) * 0.05f;
    if (!rs_taer && err[1] < err[0] * 0.3f && err[0] > 0.05f)
        rs_taer = 1;
    else if (rs_taer && err[0] < err[1] * 0.3f && err[1] > 0.05f)
        rs_taer = 0;
}
void fr0g_tlm_crsf(const uint8_t *f, int len) {
    fr0g_tlm_frames++;   // counted for the "waiting for telemetry" screen, whatever the source
    if (len >= 3)
        fr0g_tlm_last_type = f[2];
    if (len >= 4 && f[2] == 0x0C && f[3] >= 0xF0 && f[3] <= 0xF2)
        fr0g_tlm_fr0g++;
    if (len >= 7 && f[2] == 0x0C && f[3] == 0xF4) {   // 6.4: the radio's own battery, centivolts (fr0gbt Lua script)
        FG.rcv = f[4] << 8 | f[5], FG.r_ms = wall_ms() | 1;
        return;
    }
    if (len >= 6 && f[2] == 0x0C && f[3] == 0xF3) {   // 6.3: the radio's selected model (fr0g ELRS TX build)
        fr0g_model_select(f[4]);
        if (len >= 11 && f[1] >= 9) {   // 6.9: the fr0g TX build also sends its link settings
            static const int PWR_MW[8] = {10, 25, 50, 100, 250, 500, 1000, 2000};
            FL.tlm_denom = f[5];
            FL.max_mw = f[7] < 8 ? PWR_MW[f[7]] : -1;
            FL.dyn = f[8];
            if (!fr0g_link_fresh()) {   // no link statistics yet: the radio's own idea of rate and power
                FL.up_mw = f[6] < 8 ? PWR_MW[f[6]] : -1;
                FL.rate = f[9] != 0xFF ? f[9] : -1;
            }
            fr_ms = wall_ms();
        }
        return;
    }
    if (len >= 26 && f[2] == 0x16 && f[1] >= 24) {   // the radio's sticks: any video source, and not a sign of a quad
        radio_sticks(f + 3, f[1] - 2);
        return;
    }
    if (len < 4 || g_source_info.source != SOURCE_AV_MODULE)
        return;
    const int flen = f[1];   // type + payload + crc
    if (flen < 2 || flen + 2 > len)
        return;
    const uint8_t type = f[2], *p = f + 3;
    const int pl = flen - 2;
    static bool fr0g_seen = false;
    static bool fr0g_v2 = false;   // fr0gOS 3.x FC: compact fast frame
    static int since_fr0g = 0;
    if (++since_fr0g > 300)   // a few seconds of plain ELRS telemetry: this quad isn't running fr0gOS
        fr0g_seen = fr0g_v2 = false;
    switch (type) {
    case 0x08:   // battery: voltage dV, current dA, capacity mAh (24), remaining %
        if (pl < 8)
            return;
        if (!fr0g_v2) {   // the v2 fast frame carries current and mAh
            D.da = (int)be(p + 2, 2);
            D.mah = (int)be(p + 4, 3);
        }
        if (!fr0g_seen) {   // no per-cell voltage from a stock FC: guess the cell count
            const int dv = (int)be(p, 2);
            const int cells = dv > 0 ? (dv + 42) / 43 : 1;
            D.cv = dv * 10 / (cells ? cells : 1);
            fr0g_batt_seen();
        }
        break;
    case 0x14:   // link statistics: rssi1, rssi2, LQ, snr, antenna, mode, power, d-rssi, d-LQ, d-snr
        if (pl < 3)
            return;
    {   // spec says "dBm * -1" (44 = -44 dBm) but ELRS sends it as int8 (-44 -> 212): accept both
        const int r = (int8_t)p[p[4] ? 1 : 0];
        D.rssi_dbm = r < 0 ? r : -r;
    }
        D.lq = p[2];
        if (pl >= 7) {   // 6.9: packet rate and the radio's current power
            static const int CRSF_MW[9] = {0, 10, 25, 100, 500, 1000, 2000, 250, 50};
            FL.rate = p[5];
            FL.up_mw = p[6] < 9 ? CRSF_MW[p[6]] : -1;
            fl_ms = wall_ms();
        }
        if (pl >= 9) {   // telemetry (downlink) RSSI and LQ
            const int r = (int8_t)p[7];
            FL.dn_rssi = r < 0 ? r : -r;
            FL.dn_lq = p[8];
        }
        break;
    case 0x1E: {   // attitude: pitch, roll, yaw, int16 rad * 10000
        if (pl < 6)
            return;
        if (fr0g_v2)
            break;   // the fr0g fast frame carries attitude
        const int16_t pi = (int16_t)be(p, 2), ro = (int16_t)be(p + 2, 2);
        D.roll = (int)(ro * 0.0572958f);
        D.pitch = -(int)(pi * 0.0572958f);   // Betaflight sends nose-down positive; HUD is nose-up positive
        D.att_ok = true;
        break;
    }
    case 0x09: {   // baro altitude: decimetres + 10000, or metres with the top bit set
        if (pl < 2)
            return;
        const uint16_t a = (uint16_t)be(p, 2);
        D.alt_dm = (a & 0x8000) ? (int)(a & 0x7FFF) * 10 : (int)a - 10000;
        break;
    }
    case 0x21: {   // flight mode text; Betaflight adds '*' while disarmed
        if (fr0g_seen)
            break;
        char m[16];
        int n = 0;
        while (n < pl && n < 15 && p[n])
            m[n] = (char)p[n], n++;
        m[n] = '\0';
        const bool armed = n > 0 && m[n - 1] != '*';
        int fl = D.flags & ~(1 | 8 | 16 | 32);
        if (armed)
            fl |= 1;
        if (strstr(m, "ANGL") || strstr(m, "STAB"))
            fl |= 8;
        if (strstr(m, "HOR"))
            fl |= 16;
        if (strstr(m, "AIR"))
            fl |= 32;
        D.flags = modes_from_quad(fl);
        break;
    }
    case 0x0C:   // RPM frame; sources 0xF0..0xF2 are fr0gOS packets (see Betaflight telemetry/crsf.c)
        if (pl >= 7 && p[0] == 0xF2) {   // v2 craft name, sent every ~1.5 s
            char nm[7];
            memcpy(nm, p + 1, 6);
            nm[6] = '\0';
            int n = 6;
            while (n > 0 && (nm[n - 1] == ' ' || nm[n - 1] == '\0'))
                n--;
            nm[n] = '\0';
            memcpy(D.name, nm, (size_t)n + 1);
            if (fr0g_seen)
                since_fr0g = 0;
            break;
        }
        if (pl >= 25 && p[0] == 0xF1) {   // v2 fast frame: everything the HUD draws, 24 bytes
            const uint8_t *q = p + 1;
            D.stk[0] = q[0];
            D.stk[1] = q[1];
            D.stk[2] = q[2];
            D.stk[3] = q[3];
            D.flags = modes_from_quad(q[4]);
            D.disarm_reason = q[5];
            D.roll = (int16_t)be(q + 6, 2);
            D.pitch = -(int)(int16_t)be(q + 8, 2);   // Betaflight nose-down positive; HUD nose-up positive
            D.att_ok = true;
            D.g10 = q[10];
            rx_tenths = (int)be(q + 11, 2);
            rx_tick = tick_ms, fast_ms = wall_ms();
            if (rx_tenths < D.tenths - 20 || rx_tenths > D.tenths || !(D.flags & 1))
                D.tenths = rx_tenths;
            D.cv = (int)be(q + 13, 2);
            fr0g_batt_seen();
            D.thr = q[15];
            int sum = 0;
            for (int i = 0; i < 4; i++)
                sum += (D.mot[i] = q[16 + i] * 250);
            D.rpm200 = sum / 4 / 200;
            D.da = (int)be(q + 20, 2);
            D.mah = (int)be(q + 22, 2);
            if (pl >= 28)
                D.temp_c = q[24];   // fr0gOS 3.5 FC
            D.has_fr0g = fr0g_seen = fr0g_v2 = true;
            since_fr0g = 0;
            break;
        }
        if (pl >= 31 && p[0] == 0xF0) {   // v1 (fr0gOS 2.x FC firmware)
            fr0g_v2 = false;
            uint32_t v[10];
            for (int i = 0; i < 10; i++)
                v[i] = be(p + 1 + i * 3, 3);
            D.stk[0] = (v[0] >> 16) & 0xFF;
            D.stk[1] = (v[0] >> 8) & 0xFF;
            D.stk[2] = v[0] & 0xFF;
            D.stk[3] = (v[1] >> 16) & 0xFF;
            D.flags = modes_from_quad((v[1] >> 8) & 0xFF);
            D.disarm_reason = v[1] & 0xFF;
            D.g10 = (v[2] >> 16) & 0xFF;
            rx_tenths = (int)(v[2] & 0xFFFF);
            rx_tick = tick_ms, fast_ms = wall_ms();
            if (rx_tenths < D.tenths - 20 || rx_tenths > D.tenths || !(D.flags & 1))
                D.tenths = rx_tenths;   // never step the clock backwards while it's running
            char nm[7];
            for (int i = 0; i < 3; i++) {
                nm[i] = (char)((v[3] >> (16 - 8 * i)) & 0xFF);
                nm[3 + i] = (char)((v[4] >> (16 - 8 * i)) & 0xFF);
            }
            nm[6] = '\0';
            int n = 6;
            while (n > 0 && (nm[n - 1] == ' ' || nm[n - 1] == '\0'))
                n--;
            nm[n] = '\0';
            memcpy(D.name, nm, (size_t)n + 1);
            int sum = 0;
            for (int i = 0; i < 4; i++)
                sum += (D.mot[i] = (int)v[5 + i]);
            D.rpm200 = sum / 4 / 200;
            D.cv = (int)(v[9] >> 8);
            fr0g_batt_seen();
            D.thr = (int)(v[9] & 0xFF);
            D.has_fr0g = fr0g_seen = true;
            since_fr0g = 0;
        }
        break;
    default:
        return;
    }
    if (!fr0g_seen) {   // stock FC: no sticks / name; throttle unknown
        D.has_fr0g = false;
        D.name[0] = '\0';
    }
    if (!D.name[0] && fr0g_radio_model > 0) {   // 6.6: no name from the FC - the radio's model says which quad it is (41 -> "4-1")
        if (fr0g_radio_model >= 10)
            snprintf(D.name, sizeof(D.name), "%d-%d", fr0g_radio_model / 10, fr0g_radio_model % 10);
        else
            snprintf(D.name, sizeof(D.name), "%d", fr0g_radio_model);
    }
    D.wtxt[0] = '\0';   // the analog OSD from the FC shows its own warnings
    D.wsev = 0;
    D.analog = true;
    fr0g_hud_seen();
}

// 6.4: the radio's and the goggle's own packs for the power cluster
static void pack_fill(fr0g_pack_t *p, float v, int cells, bool low_flag) {
    p->v = v, p->cells = cells > 0 ? cells : 1;
    const float c = v / p->cells;
    p->pct = c <= 3.30f ? 0 : c >= 4.20f ? 1 : (c - 3.30f) / 0.90f;
    p->low = low_flag || c < 3.45f;
}
void fr0g_packs(fr0g_pack_t *radio, fr0g_pack_t *gog) {
    memset(radio, 0, sizeof(*radio)), memset(gog, 0, sizeof(*gog));
    if (FG.rcv > 0 && FG.r_ms && wall_ms() - FG.r_ms < 5000) {
        const float v = FG.rcv / 100.0f;
        pack_fill(radio, v, v > 9.6f ? 3 : v > 5.0f ? 2 : 1, false);
        radio->have = true;
    }
    if (FG.gmv > 0 && FG.gcells > 0) {
        pack_fill(gog, FG.gmv / 1000.0f, FG.gcells, FG.gbat_low);
        gog->have = true;
        // 6.6e: on a mains supply the goggle reads a dead-steady voltage that its cell count makes look flat (or too
        // high for a pack). A real pack that low sags within a minute or two under the goggle's load, so: steady for
        // 90 s and outside the healthy 3.5-4.25 V/cell band = plugged in, not a low battery
        static uint32_t w0;
        static int vmin, vmax;
        const uint32_t now = wall_ms();
        const int mv = FG.gmv;
        if (!w0 || mv < vmin - 40 || mv > vmax + 40 || (vmax - vmin) > 80)
            w0 = now, vmin = vmax = mv;
        vmin = mv < vmin ? mv : vmin, vmax = mv > vmax ? mv : vmax;
        const float c = gog->v / gog->cells;
        if (now - w0 > 90000 && (c < 3.50f || c > 4.25f))
            gog->plugged = true, gog->low = false, gog->pct = 1;
    }
}
