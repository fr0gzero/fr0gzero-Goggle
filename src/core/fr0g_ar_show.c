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

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <log/log.h>

#include "driver/fbtools.h"

#include "ar/ar_game.h"
#include "ar/ar_share.h"

#define W  1280
#define H  720
#define PX 160
#define PW 960

extern FBDEV fbdev;
extern volatile float fr0g_radio_ch[16];

static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static volatile bool on;
static uint32_t *plane, *under;      // monsters; the HUD's own pixels in the picture area
static uint8_t text_row[H];          // rows of the picture where the HUD has anything
static uint32_t *fb_row[H];          // where each row went last time (follows the screen-shift that protects the OLEDs)
static ad_box shown;                 // what is on the screen now
static ar_room room;
static ar_game game;

static void put_row(int y, int x0, int x1) {   // plane + HUD text -> screen
    uint32_t *d = fb_row[y];
    if (!d || x1 <= x0)
        return;
    const uint32_t *s = plane + y * W;
    memcpy(d + x0, s + x0, (size_t)(x1 - x0) * 4);
    if (text_row[y]) {
        const uint32_t *u = under + y * W;
        for (int x = x0; x < x1; x++)
            if (u[x])
                d[x] = u[x];
    }
}
void fr0g_ar_lock(void) {
    if (on)
        pthread_mutex_lock(&mx);
}
void fr0g_ar_row(int y, const uint32_t *hud, uint32_t *fb, int width) {
    if (!on || width != W || y < 0 || y >= H)
        return;
    uint32_t any = 0;
    for (int x = PX; x < PX + PW; x++)
        any |= hud[x];
    fb_row[y] = fb, text_row[y] = any != 0;
    if (any)
        memcpy(under + y * W + PX, hud + PX, PW * 4);
    if (y >= shown.y0 && y < shown.y1)
        put_row(y, shown.x0, shown.x1);
}
void fr0g_ar_unlock(void) {
    if (on)
        pthread_mutex_unlock(&mx);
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
    const ad_plane p = {plane, W, {PX, 0, PX + PW, H}};
    ad_box last = {0, 0, 0, 0};
    uint32_t seen = 0, n = 0, late = 0, wmax = 0, slot = 0;
    uint64_t wsum = 0, t_log = ar_now_us(), t_draw = 0;
    while (on) {
        const uint32_t q = sh->seq;
        const uint64_t now = ar_now_us();
        if ((q & 1) || (q == seen && now - t_draw < 10500)) {   // a new position, or time for the next refresh anyway
            usleep(700);
            continue;
        }
        ar_motion m = sh->motion;
        const bool v = sh->valid;
        __sync_synchronize();
        if (sh->seq != q)
            continue;
        seen = q, t_draw = now;
        ar_se3 pose;
        const bool ok = v && now - m.t < 90000;   // stale: hide everything
        if (ok)
            ar_motion_at(&m, now + (uint64_t)room.lead_us, &pose);
        const bool trig = fr0g_radio_ch[room.trigger_ch - 1] > 0.3f;
        pthread_mutex_lock(&mx);
        ad_wipe(&p, last);
        ad_box b = ag_frame(&game, (uint32_t)(now / 1000), ok ? &pose : NULL, trig, W / 2, H / 2, &p);
        const ad_box mon = b;
        if (game.shots)
            b = ad_join(b, digits(game.score, PX + 24, 96, 4, 0xff9bee42));
        const ad_box dirty = ad_join(last, b);
        shown = b, last = b;
        for (int y = dirty.y0; y < dirty.y1; y++)
            put_row(y, dirty.x0, dirty.x1);
        sync_rows(dirty.y0, dirty.y1);
        pthread_mutex_unlock(&mx);
        int16_t *o = (int16_t *)sh->box[slot++ % 6];   // tell the tracker what isn't scenery
        o[0] = (int16_t)mon.x0, o[1] = (int16_t)mon.y0, o[2] = (int16_t)mon.x1, o[3] = (int16_t)mon.y1;
        const uint32_t w = (uint32_t)(ar_now_us() - now);
        n++, wsum += w, wmax = w > wmax ? w : wmax, late += w > 8000;
        if (now - t_log > 10000000u) {
            FILE *f = fopen(AR_DIR "/show.txt", "a");
            if (f) {
                fprintf(f, "drawn %.1f times/s, %u us each (worst %u), over 8 ms %u | position valid %d, tracker %u us, waited %u us, frame period %u us | score %u\n", (double)n * 1e6 / (double)(now - t_log),
                        n ? (uint32_t)(wsum / n) : 0, wmax, late, v, sh->track_us, sh->wait_us, sh->period_us, game.score);
                fclose(f);
            }
            n = 0, wsum = 0, wmax = 0, late = 0, t_log = ar_now_us();
        }
    }
    return NULL;
}
void fr0g_ar_start(void) {
    if (!ar_room_load(&room, AR_ROOM_PATH))
        return;
    plane = calloc(W * H, 4), under = calloc(W * H, 4);
    if (!plane || !under)
        return;
    ar_lens l = room.lens;   // tracking picture -> full 720p pixels
    l.fx *= 2, l.fy *= 2, l.cx = l.cx * 2 + .5f, l.cy = l.cy * 2 + .5f;
    ag_init(&game, &l, PX, 0, room.up, room.unit);
    game.nsee = room.nsee, game.see = (const float (*)[3])room.see, game.see_mask = room.see_mask;
    for (int i = 0; i < room.nmon; i++)
        ag_add(&game, (ag_kind)room.mon_kind[i], room.mon[i], room.mon[i] + 3, room.mon[i][6]);
    on = true;
    pthread_t t;
    pthread_create(&t, NULL, show_proc, NULL);
    LOGI("fr0g AR: %d markers, %d monsters", room.ntag, room.nmon);
}
