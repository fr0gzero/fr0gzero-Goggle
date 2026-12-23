/*
 * fr0gOS live AR: the drawing half (HDZero Goggle 2, 720p sources).
 *
 * The tracker (in the recorder process, src/record/fr0g_ar_tap.c) leaves the camera's newest position and speed in
 * shared memory. This thread works out where the camera will be when the picture is shown, draws the monsters into its
 * own plane and copies only the rows that changed into the HUD's framebuffer. HUD text always stays on top.
 * The HUD rewrites the whole screen on every refresh, so it calls in here for each row and the monsters go straight
 * back on: nothing blinks.
 *
 * Visual only. It reads one radio channel as a trigger; nothing goes back to the quad or the radio.
 */
#include "fr0g_ar_show.h"
#include "fr0g_ar_snd.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <log/log.h>

#include "driver/fbtools.h"

#include "ar/ar_game.h"
#include "ar/ar_share.h"
#include "ar/ar_steady.h"
#include "core/fr0g_note.h"

#define W  1280
#define H  720
#define PX FR0G_AR_X0
#define PW (FR0G_AR_X1 - FR0G_AR_X0)

extern FBDEV fbdev;
extern volatile float fr0g_radio_ch[16];

static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static volatile bool on, want;       // want: the monsters are waiting for the screen
#define KEY 0xff7f7f7fu               // the HUD's empty colour (style_osd): the screen hardware swaps it for the video
#define EMPTY(p) (((p) & 0xffffffu) == 0x7f7f7fu)
#define MAXB (AG_BOXES + 1)           // monsters and their shells, the gun with its flash, smoke and shell, ammo, a message, plus the score

static uint32_t *plane, *under;      // monsters (0 = nothing here); the HUD's own pixels in the picture area
static int16_t text_x[H][2];         // from where to where each row of the picture has HUD on it
static uint32_t *fb_row[H];          // where each row went last time (follows the screen-shift that protects the OLEDs)
static bool video;                   // the HUD is in its 720p layout
static ad_box now_b[MAXB], old_b[MAXB];   // what is on the screen now, and what was before
static int n_now, n_old;
static volatile uint32_t glow_c = 0xffffd23fu;   // red when he's hit
#define GLOW glow_c
static int glow_now, glow_old;       // picked shells up: every how many rows the picture gets a yellow one; 0 = none. Rows, so you can still see where you fly
static volatile uint32_t ev_shot, ev_kill, ev_got, ev_hurt;   // ms, 0 = never
static volatile bool ev_gat, ev_gun;
static ar_room room;
static ar_game game;

// the stretches of row y that these boxes cover, left to right, joined up
static int spans(int y, const ad_box *a, int na, const ad_box *b, int nb, int16_t (*s)[2]) {
    int n = 0;
    for (int i = 0; i < na + nb; i++) {
        const ad_box *q = i < na ? &a[i] : &b[i - na];
        if (y < q->y0 || y >= q->y1)
            continue;
        int j = n++;
        for (; j && s[j - 1][0] > q->x0; j--)
            s[j][0] = s[j - 1][0], s[j][1] = s[j - 1][1];
        s[j][0] = (int16_t)q->x0, s[j][1] = (int16_t)q->x1;
    }
    int m = 0;
    for (int i = 0; i < n; i++) {
        if (m && s[i][0] <= s[m - 1][1] + 8) {
            if (s[i][1] > s[m - 1][1])
                s[m - 1][1] = s[i][1];
        } else
            s[m][0] = s[i][0], s[m][1] = s[i][1], m++;
    }
    return m;
}
static bool glows(int y, int step) {
    return step && y % step == 0;
}
static bool put_row(int y) {   // monsters + HUD -> screen, each pixel written once with its final colour
    if (!fb_row[y])   // pushed off the edge by the screen shift
        return false;
    int16_t s[2 * MAXB][2];
    static uint32_t line[W];
    const uint32_t *restrict p = plane + y * W, *restrict u = under + y * W;
    int n = spans(y, now_b, n_now, old_b, n_old, s);
    const uint32_t back = glows(y, glow_now) ? GLOW : KEY;
    if (glows(y, glow_now) || glows(y, glow_old))
        s[0][0] = PX, s[0][1] = PX + PW, n = 1;
    for (int i = 0; i < n; i++) {
        const int x0 = s[i][0], x1 = s[i][1];
        for (int x = x0; x < x1; x++)
            line[x] = p[x] ? p[x] : back;
        const int t0 = text_x[y][0] > x0 ? text_x[y][0] : x0, t1 = text_x[y][1] < x1 ? text_x[y][1] : x1;
        for (int x = t0; x < t1; x++)
            line[x] = EMPTY(u[x]) ? line[x] : u[x];
        memcpy(fb_row[y] + x0, line + x0, (size_t)(x1 - x0) * 4);
    }
    return n > 0;
}
static uint32_t ago(uint32_t at) { return on && at ? (uint32_t)(ar_now_us() / 1000) - at : 1u << 30; }
fr0g_mood_t fr0g_ar_mood(void) { return (fr0g_mood_t){ago(ev_shot), ago(ev_kill), ago(ev_got), ago(ev_hurt), ev_gat, ev_gun}; }
bool fr0g_ar_on(void) { return on; }
void fr0g_ar_lock(void) {
    if (on)
        pthread_mutex_lock(&mx);
}
// The HUD hands over x0..x1 of one row. Only that stretch is looked at: a thin frame down the side of the picture used to drag the whole row
// through memory, 1 500 rows for every HUD picture. False = nothing of ours there, copy it as it is
bool fr0g_ar_row(int y, const uint32_t *hud, uint32_t *fb, int width, int x0, int x1) {
    if (!on)
        return false;
    video = width == W;
    if (!video || y < 0 || y >= H)
        return false;
    fb_row[y] = fb;
    const int p0 = x0 > PX ? x0 : PX, p1 = x1 < PX + PW ? x1 : PX + PW;
    if (p1 <= p0)
        return false;
    int a = p0, b = p1;   // where there is HUD in this stretch
    while (a < b && EMPTY(hud[a]))
        a++;
    while (b > a && EMPTY(hud[b - 1]))
        b--;
    int16_t *t = text_x[y];
    if (p0 <= PX && p1 >= PX + PW)
        t[0] = (int16_t)a, t[1] = (int16_t)b;   // the whole row: start afresh
    else if (b > a) {
        if (t[1] <= t[0])
            t[0] = (int16_t)a, t[1] = (int16_t)b;
        else {   // what lies between two bits of HUD has not been kept until now
            for (int x = b; x < t[0]; x++)
                under[y * W + x] = KEY;
            for (int x = t[1]; x < a; x++)
                under[y * W + x] = KEY;
            t[0] = (int16_t)(a < t[0] ? a : t[0]), t[1] = (int16_t)(b > t[1] ? b : t[1]);
        }
    }
    const int u0 = p0 > t[0] ? p0 : t[0], u1 = p1 < t[1] ? p1 : t[1];
    if (u1 > u0)
        memcpy(under + y * W + u0, hud + u0, (size_t)(u1 - u0) * 4);
    int16_t s[MAXB][2];
    int n = spans(y, now_b, n_now, NULL, 0, s);
    const bool glow = glows(y, glow_now);
    if (glow)
        s[0][0] = PX, s[0][1] = PX + PW, n = 1;
    bool ours = false;
    for (int i = 0; i < n; i++)
        ours |= s[i][0] < p1 && s[i][1] > p0;
    if (!ours)
        return false;
    static uint32_t line[W];
    const uint32_t *restrict p = plane + y * W;
    memcpy(line + x0, hud + x0, (size_t)(x1 - x0) * 4);
    for (int i = 0; i < n; i++)
        for (int x = s[i][0] > p0 ? s[i][0] : p0; x < s[i][1] && x < p1; x++)
            line[x] = !EMPTY(line[x]) ? line[x] : p[x] ? p[x] : glow ? GLOW : line[x];
    memcpy(fb + x0, line + x0, (size_t)(x1 - x0) * 4);
    return true;
}
void fr0g_ar_unlock(void) {
    if (on)
        pthread_mutex_unlock(&mx);
}

// The HUD copies the whole screen in one go, which can take longer than a picture lasts. Called between its rows: if the monsters are waiting, they go first
void fr0g_ar_breathe(void) {
    if (!on || !want)
        return;
    pthread_mutex_unlock(&mx);
    for (int i = 0; i < 30 && want; i++)
        usleep(40);
    pthread_mutex_lock(&mx);
}

// 5 x 7 digits for the score
static const uint8_t DIG[10][7] = {{14, 17, 19, 21, 25, 17, 14}, {4, 12, 4, 4, 4, 4, 14}, {14, 17, 1, 6, 8, 16, 31}, {31, 2, 4, 2, 1, 17, 14}, {2, 6, 10, 18, 31, 2, 2}, {31, 16, 30, 1, 1, 17, 14}, {6, 8, 16, 30, 17, 17, 14}, {31, 1, 2, 4, 8, 8, 8}, {14, 17, 17, 14, 17, 17, 14}, {14, 17, 17, 15, 1, 2, 12}};
static ad_box digits(uint32_t v, int x, int y, int k, uint32_t c) {
    char t[12];
    snprintf(t, sizeof(t), "%05u", v);
    const int x0 = x;
    for (const char *p = t; *p; p++, x += 6 * k)
        for (int j = 0; j < 7 * k; j++)
            for (int i = 0; i < 5 * k; i++)
                if (DIG[*p - '0'][j / k] >> (4 - i / k) & 1)
                    plane[(y + j) * W + x + i] = c, plane[(y + j + 2) * W + x + i + 2] = plane[(y + j + 2) * W + x + i + 2] ? plane[(y + j + 2) * W + x + i + 2] : 0xff101810;
    return (ad_box){x0, y, x + 2, y + 7 * k + 2};
}
static void sync_rows(int y0, int y1) {
    if (!fb_cached(&fbdev)) {   // the Goggle 2: nothing waits in a cache, so there is nothing to hand over
        __sync_synchronize();
        return;
    }
    if (y1 <= y0 || !fb_row[y0] || !fb_row[y1 - 1])
        return;
    void *a[2] = {fb_row[y0], (uint8_t *)(fb_row[y1 - 1] + W)};
    ioctl(fbdev.fb, 0x4630 /* FBIO_CACHE_SYNC */, a);
}
static void *show_proc(void *arg) {
    (void)arg;
    ar_share *sh = ar_share_open();
    if (!sh)
        return NULL;
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), -6);   // ahead of the menus and the HUD, behind the camera
    const ad_plane p = {plane, W, {PX, 0, PX + PW, H}};
    uint32_t seen = 0, n = 0, late = 0, wmax = 0, shown_n = 0, box_n = 0;
    ad_box guns[14] = {{0, 0, 0, 0}};
    uint32_t gi = 0, seen_q = 0;
    int steady_wall = -1;
    uint32_t live_n = sh->frames;
    uint64_t part[4] = {0}, wsum = 0, t_log = ar_now_us(), t_draw = 0, t_live = 0;
    while (on) {
        const uint32_t q = sh->seq;
        const uint64_t now = ar_now_us();
        if ((q & 1) || (q == seen && now - t_draw < 20000)) {   // wait for a new position; carry on alone if none comes
            usleep(700);
            continue;
        }
        ar_motion m = sh->motion;
        const bool v = sh->valid;
        const int wall = sh->wall;
        __sync_synchronize();
        if (sh->seq != q)
            continue;
        seen = q, t_draw = now;
        ar_se3 pose;
        const bool ok = v && now - m.t < 90000;   // stale: hide everything
        static ar_steady steady;   // follows the spot where this wall's monster hangs
        // The camera takes its pictures as regular as a clock, but the tracker is sometimes quick and sometimes slow. Aim for the usual moment after
        // the picture was taken, not for a moment after it was dealt with, or the monster jumps about with the tracker's workload
        static float age = 9000;
        const float since = (float)(now - m.t);
        if (ok && q != seen_q)
            age += (fminf(since, 30000) - age) * .02f;
        const uint64_t show_at = fabsf(since - age) < 12000 ? m.t + (uint64_t)age + (uint64_t)room.lead_us : now + (uint64_t)room.lead_us;
        if (ok) {
            float X[3] = {0, 0, 0};
            for (int i = 0; i < room.nmon; i++)
                if (room.mon_wall[i] == wall) {
                    const float up = ag_middle((ag_kind)room.mon_kind[i]) * room.unit;
                    for (int k = 0; k < 3; k++)
                        X[k] = room.mon[i][k] + room.up[k] * up;
                    break;
                }
            if (steady_wall != wall)
                steady.on = false, steady_wall = wall;
            ar_steady_step(&steady, &m.p, m.t, X);
            if (!ar_steady_at(&steady, show_at, &pose))
                ar_motion_at(&m, show_at, &pose);
        } else
            steady.on = false;
        seen_q = q;
        if (sh->frames != live_n)
            live_n = sh->frames, t_live = now;
        // the wall in view has gone or changed: what stood there thins out where it was, instead of blinking off
        static ar_steady last, gone;
        static int last_wall;
        static bool have;
        static uint64_t gone_at;
        if (ok) {
            if (have && last_wall != wall)
                gone = last, game.gwall = last_wall, gone_at = now;
            else if (game.gwall == wall)
                gone_at = 0;   // it's back
            last = steady, last_wall = wall, have = true;
        } else if (have)
            gone = last, game.gwall = last_wall, gone_at = now, have = false;
        game.ghost = gone_at && now - gone_at < 300000;
        if (game.ghost) {
            const uint64_t t = now + (uint64_t)room.lead_us, end = gone_at + (uint64_t)room.lead_us + 50000;   // carried on a little, then left standing
            if (!ar_steady_at(&gone, t < end ? t : end, &game.gpose))
                game.ghost = false;
        }
        game.flat = room.flat;
        game.gun = room.gun && now - t_live < 700000;   // only while the DVR records: nothing owns the camera otherwise
        if (ok)
            game.wall = wall;
        const float w3 = fr0g_radio_ch[room.weapon_ch - 1];   // MK5-1's right trim: up 1190 = shotgun, left 2000 = minigun; right 1508 is kept for a third one, down 1000 changes nothing
        static int trim_was = -1;   // only a change counts: a chaingun picked up goes straight into his hands, wherever the trim happens to be
        const int trim = w3 > -.85f && w3 < -.35f ? AG_SHOTGUN : w3 > .6f ? AG_MINIGUN : -1;
        if (trim >= 0 && trim != trim_was)
            game.next = (ag_weapon)trim;
        trim_was = trim >= 0 ? trim : trim_was;
        const bool trig = fr0g_radio_ch[room.trigger_ch - 1] > 0.3f;
        const uint64_t c0 = ar_now_us();
        want = true;
        pthread_mutex_lock(&mx);
        want = false;
        const uint64_t cl = ar_now_us();
        for (int i = 0; i < n_now; i++)
            ad_wipe(&p, old_b[i] = now_b[i]);
        n_old = n_now, n_now = 0, glow_old = glow_now;
        ag_frame(&game, (uint32_t)(now / 1000), ok ? &pose : NULL, trig, W / 2, H / 2, &p);
        const uint64_t c1 = ar_now_us();
        uint64_t c2 = c1, c3 = c1;
        bool red;
        glow_now = ag_flash(&game, (uint32_t)(now / 1000), &red);
        if (glow_now)
            glow_c = red ? 0xffff2a1cu : 0xffffd23fu;
        for (int i = 0; i < game.nbox; i++)
            now_b[n_now++] = game.box[i];
        fr0g_ar_snd_live(game.gun);
        for (int i = 0; i < game.nev; i++) {   // the frog plays along
            const uint32_t t = (uint32_t)(now / 1000) | 1;
            const ag_event e = game.ev[i];
            if (e == AGE_SHOT || e == AGE_GAT)
                ev_shot = t, ev_gat = e == AGE_GAT;
            else if (e == AGE_KILL || e == AGE_BURST)
                ev_kill = t;
            else if (e == AGE_GOT || e == AGE_BOX || e == AGE_GUN)
                ev_got = t, ev_gun = e == AGE_GUN;
            else if (e == AGE_OUCH)
                ev_hurt = t;
        }
        for (int i = 0; i < game.nev; i++)
            switch (game.ev[i]) {
            case AGE_FIRE: fr0g_ar_snd_play(ARS_FIRE, 0, 150); break;
            case AGE_BOOM: fr0g_ar_snd_play(ARS_BOOM, 0, 170); break;
            case AGE_OUCH: fr0g_ar_snd_play(ARS_BOOM, 0, 150), fr0g_ar_snd_play(ARS_PAIN, 40, 190); break;
            case AGE_GUN: fr0g_ar_snd_play(ARS_GUN, 0, 220), fr0g_ar_snd_play(ARS_RACK, 350, 150); break;
            case AGE_BEAM: fr0g_ar_snd_play(ARS_TELE, 0, 110); break;
            case AGE_SHOT: fr0g_ar_snd_play(ARS_SHOT, 0, 210), fr0g_ar_snd_play(ARS_RACK, 400, 170); break;   // the rack lands with the picture
            case AGE_HIT: fr0g_ar_snd_play(ARS_THUD, 25, 120), fr0g_ar_snd_play(ARS_HURT, 60, 130); break;
            case AGE_KILL: fr0g_ar_snd_play(ARS_THUD, 25, 120), fr0g_ar_snd_play(ARS_DIE, 90, 160); break;
            case AGE_BURST: fr0g_ar_snd_play(ARS_THUD, 25, 120), fr0g_ar_snd_play(ARS_DIE, 60, 110), fr0g_ar_snd_play(ARS_BURST, 190, 190); break;
            case AGE_RAISE: fr0g_ar_snd_play(ARS_SPOT, 0, 90), fr0g_ar_snd_play(ARS_RACK, 120, 110); break;
            case AGE_GAT: fr0g_ar_snd_play(ARS_GAT, 0, 170); break;
            case AGE_SWAP: fr0g_ar_snd_play(ARS_RACK, 60, 110); break;
            case AGE_BOX:
            case AGE_GOT: fr0g_ar_snd_play(ARS_GOT, 0, 200); break;
            case AGE_EMPTY: fr0g_ar_snd_play(ARS_EMPTY, 0, 150); break;
            case AGE_OVER: fr0g_ar_snd_play(ARS_DIE, 0, 150); break;
            case AGE_AGAIN: fr0g_ar_snd_play(ARS_RACK, 0, 170); break;
            default: break;
            }
        if (game.gun ? game.lift > 0 && game.shots : game.shots && ok)
            now_b[n_now++] = digits(game.score, PX + 24, 96, 4, 0xff9bee42);
        ad_box dirty = {0, 0, 0, 0};
        for (int i = 0; i < n_now; i++)
            dirty = ad_join(dirty, now_b[i]);
        for (int i = 0; i < n_old; i++)
            dirty = ad_join(dirty, old_b[i]);
        if (glow_now || glow_old)
            dirty = (ad_box){PX, 0, PX + PW, H};
        if (video && dirty.y1 > dirty.y0) {
            int from = -1, to = -1;   // one hand-over from the first changed row to the last: it takes the goggles 2 ms whatever the size, so never do it in pieces
            for (int y = dirty.y0; y < dirty.y1; y++)
                if (put_row(y))
                    from = from < 0 ? y : from, to = y;
            c2 = c3 = ar_now_us();
            if (from >= 0)
                sync_rows(from, to + 1), c3 = ar_now_us();
        }
        // The gun moves with the screen, not the room: tell the tracker where it has been lately (the camera's picture runs a few behind)
        guns[gi++ % 14] = game.gun_box;
        ad_box all = {0, 0, 0, 0};
        for (int i = 0; i < 14; i++)
            all = ad_join(all, guns[i]);
        int16_t *o = (int16_t *)sh->box[0];
        o[0] = (int16_t)all.x0, o[1] = (int16_t)all.y0, o[2] = (int16_t)all.x1, o[3] = (int16_t)all.y1;
        for (int k = 0; k < 3; k++) {   // the ammo counter, the message and the health don't move about: a box each, held a little longer than they show
            static ad_box last[3];
            static uint64_t at[3];
            if (game.hud_box[k].x1 > game.hud_box[k].x0)
                last[k] = game.hud_box[k], at[k] = now;
            const ad_box b = now - at[k] < 250000 ? last[k] : (ad_box){0, 0, 0, 0};
            int16_t *e = (int16_t *)sh->box[k + 1];
            e[0] = (int16_t)b.x0, e[1] = (int16_t)b.y0, e[2] = (int16_t)b.x1, e[3] = (int16_t)b.y1;
        }
        n_old = 0;
        shown_n += ok, box_n += (uint32_t)n_now;
        pthread_mutex_unlock(&mx);
        const uint32_t w = (uint32_t)(ar_now_us() - now);
        n++, wsum += w, part[0] += c1 - cl, part[3] += cl - c0, part[1] += c2 - c1, part[2] += c3 - c2, wmax = w > wmax ? w : wmax, late += w > 8000;
        if (now - t_log > 10000000u) {
            fr0g_note(AR_DIR "/show.txt", "drawn %.1f times/s, %u us each (worst %u), over 8 ms %u | position valid %u of %u, monsters per picture %.1f, tracker %u us, waited %u us, frame period %u us | score %u | draw %u, copy %u, hand over %u, waited for the HUD %u us, screen reads at %u MB/s\n", (double)n * 1e6 / (double)(now - t_log),
                      n ? (uint32_t)(wsum / n) : 0, wmax, late, shown_n, n, n ? (double)box_n / n : 0.0, sh->track_us, sh->wait_us, sh->period_us, game.score, n ? (uint32_t)(part[0] / n) : 0, n ? (uint32_t)(part[1] / n) : 0, n ? (uint32_t)(part[2] / n) : 0, n ? (uint32_t)(part[3] / n) : 0, fb_read_speed());
            n = 0, wsum = part[0] = part[1] = part[2] = part[3] = 0, wmax = 0, late = 0, shown_n = 0, box_n = 0, t_log = ar_now_us();
        }
    }
    return NULL;
}
void pilot_faces(const uint8_t *art, int n);   // fr0g_pilot.c
static void load_faces(void) {   // the frog's faces for the game, from the card: the app has no room for them
    FILE *f = fopen(AR_DIR "/faces.bin", "rb");
    if (!f)
        return;
    char id[4];
    uint32_t h[2], sum = 0;
    if (fread(id, 1, 4, f) == 4 && !memcmp(id, "FRF1", 4) && fread(h, 4, 2, f) == 2 && h[0] > 0 && h[0] <= 32) {
        const size_t n = h[0] * 144u * 150u;
        uint8_t *b = malloc(n);
        if (b && fread(b, 1, n, f) == n)
            for (size_t i = 0; i < n; i++)
                sum += b[i];
        if (b && sum == h[1])
            pilot_faces(b, (int)h[0]);
        else
            free(b);
    }
    fclose(f);
}
void fr0g_ar_start(void) {
    if (!ar_room_load(&room, AR_ROOM_PATH))
        return;
    load_faces();
    plane = calloc(W * H, 4), under = calloc(W * H, 4);
    if (!plane || !under)
        return;
    ar_lens l = room.lens;   // tracking picture -> full 720p pixels
    l.fx *= 2, l.fy *= 2, l.cx = l.cx * 2 + .5f, l.cy = l.cy * 2 + .5f;
    ag_init(&game, &l, PX, 0, room.up, room.unit);
    game.nsee = room.nsee, game.see = (const float (*)[3])room.see, game.see_mask = room.see_mask;
    game.respawn_ms = (uint32_t)room.respawn_ms, game.reach = room.reach;
    game.hostile = room.hostile;
    for (int i = 0; i < room.nmon; i++)
        if (ag_add(&game, (ag_kind)room.mon_kind[i], room.mon[i], room.mon[i] + 3, room.mon[i][6]))
            game.m[game.n - 1].wall = room.mon_wall[i];
    if (!ag_art_load(AR_DIR "/art.bin")) {
        FILE *f = fopen(AR_DIR "/show.txt", "a");
        if (f)
            fprintf(f, "art.bin is missing or doesn't match this build: no monsters\n"), fclose(f);
        return;
    }
    fr0g_ar_snd_start();
    on = true;
    pthread_t t;
    pthread_create(&t, NULL, show_proc, NULL);
    LOGI("fr0g AR: %d markers, %d monsters", room.ntag, room.nmon);
}
