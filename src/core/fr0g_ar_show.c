/*
 * fr0gOS live AR: the drawing half (HDZero Goggle 2, 720p sources).
 *
 * The tracker (in the recorder process, src/record/fr0g_ar_tap.c) leaves the camera's newest position and speed in
 * shared memory. This thread works out where the camera will be when the picture is shown and draws the monsters.
 *
 * 7.4 put the game on a layer of its own in the display chip (fr0g_layer.c). Flown on 23 Dec 2026: that channel ignores see-through, so
 * everything around the monsters came out black, the live picture included. 7.5: never used; the game is mixed into the HUD's picture.
 * The game is drawn at half size, 640 x 360, doubled here and mixed into the HUD's framebuffer: only the rows that changed, and
 * the HUD calls in here for each row it draws, so that the monsters go straight back on and nothing blinks.
 *
 * Visual only. It reads two radio channels, the trigger and the weapon; nothing goes back to the quad or the radio.
 */
#include "fr0g_ar_show.h"
#include "fr0g_layer.h"
#include "fr0g_ar_snd.h"
#include "ar/ar_cast.h"
#include "fr0g_ar_cowl.h"
#include "fr0g_hud_int.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#include <log/log.h>

#include "driver/fbtools.h"

#include "ar/ar_fx.h"
#include "ar/ar_game.h"
#include "ar/ar_import.h"
#include "ar/ar_share.h"
#include "ar/ar_steady.h"
#include "core/fr0g_alive.h"
#include "core/fr0g_note.h"
#include "core/fr0g_trigger.h"
#include "util/time.h"
#include "core/fr0g_hud.h"

#define W  1280
#define H  720
#define PX FR0G_AR_X0
#define PW (FR0G_AR_X1 - FR0G_AR_X0)
#define GW (W / 2)                    // the game's own pixels: two of the screen's each way
#define GH (H / 2)
#define GX0 (PX / 2)
#define GX1 ((PX + PW) / 2)

extern FBDEV fbdev;
extern volatile float fr0g_radio_ch[16];
uint32_t fr0g_rs_age(void);   // fr0g_tlm.c

static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static volatile bool on, want;       // want: the monsters are waiting for the screen
#define KEY 0xff7f7f7fu               // the HUD's empty colour (style_osd): the screen hardware swaps it for the video
#define EMPTY(p) (((p) & 0xffffffu) == 0x7f7f7fu)
#define MAXB (AG_BOXES + 5)           // monsters and their shells, the gun with its flash, smoke and shell, ammo, a message, plus the score

static uint32_t *plane, *under;      // monsters, at half size (0 = nothing here); the HUD's own pixels in the picture area
static const bool layer = false;     // NEVER true as it is: it blacks out the pilot's view (see the top)
static uint8_t cover[H][GX1 - GX0];  // where the HUD has something, in the game's columns: the game leaves these out of its layer
static int16_t text_x[H][2];         // from where to where each row of the picture has HUD on it
static uint32_t *fb_row[H];          // where each row went last time (follows the screen-shift that protects the OLEDs)
static bool video;                   // the HUD is in its 720p layout
static ad_box now_b[MAXB], old_b[MAXB];   // what is on the screen now, and what was before
static int n_now, n_old;
static volatile uint32_t glow_c = 0xffffd23fu;   // red when he's hit
#define GLOW glow_c
static int glow_now, glow_old;       // picked shells up: every how many rows the picture gets a yellow one; 0 = none. Rows, so you can still see where you fly
static volatile uint32_t ev_shot, ev_kill, ev_got, ev_hurt;   // ms, 0 = never
static volatile bool ev_gun;
static volatile int ev_weapon, ev_light;
static ar_room room;
static ar_game game;
static bool lights_off;   // the quad's front lights are on police: no monster game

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
// The tracker reads the camera's picture with our drawing already on it. A monster in front of its own marker hid it: tracking lost, monster gone, marker seen again, monster
// back somewhere else, twice a second (Tom, 28 Dec 2026, one marker). So a window stays open in everything we draw, just where the marker is
static int16_t win[GH][2];           // on each row of the game's, from where to where; the same twice = no window
static int win_y0, win_y1;
static void window(const ar_se3 *pose, int wall) {
    for (int y = win_y0; y < win_y1; y++)
        win[y][0] = win[y][1] = 0;
    win_y0 = GH, win_y1 = 0;
    if (!pose)
        return;
    for (int m = 0; m < room.ntag; m++) {
        if (room.tag_wall[m] != wall)
            continue;
        const float(*X)[3] = (const float(*)[3])room.tag[m];
        float u[4], v[4], c[3] = {0}, mu = 0, mv = 0, top = 1e9f, end = -1e9f;
        bool ok = true;
        for (int k = 0; k < 12; k++)
            c[k % 3] += X[k / 3][k % 3] * .25f;
        for (int k = 0; k < 4 && ok; k++) {   // the black square and the white all round it
            float P[3];
            for (int a = 0; a < 3; a++)
                P[a] = c[a] + (X[k][a] - c[a]) * 1.28f;
            ok = ar_project(&room.lens, pose, P, &u[k], &v[k]);
            u[k] += GX0, mu += u[k] * .25f, mv += v[k] * .25f;
        }
        if (!ok || !(fabsf(mu) < 2000 && fabsf(mv) < 2000))
            continue;
        for (int k = 0; k < 4; k++) {   // and a little to spare: this is where it will be in two pictures' time
            const float d = hypotf(u[k] - mu, v[k] - mv), e = d > 1 ? 1 + 4 / d : 1;
            u[k] = mu + (u[k] - mu) * e, v[k] = mv + (v[k] - mv) * e;
            top = v[k] < top ? v[k] : top, end = v[k] > end ? v[k] : end;
        }
        const int y0 = top < 0 ? 0 : (int)top, y1 = end + 1 > GH ? GH : (int)(end + 1);
        for (int y = y0; y < y1; y++) {
            float a = 1e9f, b = -1e9f;
            for (int k = 0; k < 4; k++) {
                const int q = (k + 1) & 3;
                const float w = (float)y + .5f;
                if ((v[k] <= w) == (v[q] <= w))
                    continue;
                const float x = u[k] + (u[q] - u[k]) * (w - v[k]) / (v[q] - v[k]);
                a = x < a ? x : a, b = x > b ? x : b;
            }
            const int x0 = a < GX0 ? GX0 : (int)a, x1 = b > GX1 ? GX1 : (int)ceilf(b);
            if (x1 <= x0)
                continue;
            memset(plane + y * GW + x0, 0, (size_t)(x1 - x0) * 4);
            if (win[y][1] <= win[y][0])   // two markers on one row: both cut out, the flash spares what lies between them too
                win[y][0] = (int16_t)x0, win[y][1] = (int16_t)x1;
            else
                win[y][0] = (int16_t)(x0 < win[y][0] ? x0 : win[y][0]), win[y][1] = (int16_t)(x1 > win[y][1] ? x1 : win[y][1]);
            win_y0 = y < win_y0 ? y : win_y0, win_y1 = y + 1 > win_y1 ? y + 1 : win_y1;
        }
    }
}
static bool glows(int y, int step) {   // y: a row of the game's
    return step && y % step == 0;
}
#define DUSK 0xff14110fu   // the monsters' shadow: every second pixel, like a chessboard, so half the wall still shows
// Doom's bar (fr0g_ar_cowl.c), in two halves. It lies low, behind the HUD and the gun, in front of everything else.
// The game leaves its plane empty there, so whoever writes a row only has to fill the gaps with them
static bool cowl_on;
static int cowl_drop = COWL_H;       // so far below their place: 0 = up, COWL_H = out of sight
static bool cowl_at(int Y, int side, int a, int b, int *x0, int *x1, const uint32_t **px) {   // what they have on screen row Y between a and b
    const int j = Y - COWL_Y0 - cowl_drop;
    if (!cowl_on || j < 0 || j >= COWL_H)
        return false;
    const int16_t *e = cowl_x[j][side];
    *x0 = e[0] > a ? e[0] : a, *x1 = e[1] < b ? e[1] : b, *px = cowl_px[j];
    return *x1 > *x0;
}
static bool put_row(int y) {   // one of the game's rows + HUD -> two of the screen's, each pixel written once with its final colour
    int16_t s[2 * MAXB][2];
    static uint32_t two[W], line[W];
    const uint32_t *restrict p = plane + y * GW;
    int n = spans(y, now_b, n_now, old_b, n_old, s);
    const uint32_t back = glows(y, glow_now) ? GLOW : KEY;
    if (glows(y, glow_now) || glows(y, glow_old))
        s[0][0] = GX0, s[0][1] = GX1, n = 1;
    bool did = false;
    for (int i = 0; i < n; i++) {
        const int x0 = s[i][0], x1 = s[i][1];
        bool dusk = false;
        for (int x = x0; x < x1; x++) {
            const uint32_t v = p[x];
            two[2 * x] = two[2 * x + 1] = v ? v : x >= win[y][0] && x < win[y][1] ? KEY : back;
            if (v == AD_SHADE)
                two[2 * x] = DUSK, two[2 * x + 1] = back, dusk = true;
        }
        for (int k = 0; k < 2; k++) {
            if (k && dusk)
                for (int x = x0; x < x1; x++)
                    if (p[x] == AD_SHADE)
                        two[2 * x] = back, two[2 * x + 1] = DUSK;
            const int Y = 2 * y + k, a = 2 * x0, b = 2 * x1;
            if (!fb_row[Y])   // pushed off the edge by the screen shift
                continue;
            const uint32_t *restrict u = under + Y * W;
            const int t0 = text_x[Y][0] > a ? text_x[Y][0] : a, t1 = text_x[Y][1] < b ? text_x[Y][1] : b;
            const uint32_t *from = two, *c;
            int c0, c1;
            for (int side = 0; side < 2; side++)
                if (cowl_at(Y, side, a, b, &c0, &c1, &c)) {
                    if (from == two)
                        memcpy(line + a, two + a, (size_t)(b - a) * 4), from = line;
                    for (int x = c0; x < c1; x++)
                        line[x] = p[x / 2] || !c[x] ? line[x] : c[x];
                }
            if (t1 > t0) {
                if (from == two)
                    memcpy(line + a, two + a, (size_t)(b - a) * 4), from = line;
                for (int x = t0; x < t1; x++)
                    line[x] = EMPTY(u[x]) ? line[x] : u[x];
            }
            memcpy(fb_row[Y] + a, from + a, (size_t)(b - a) * 4);
            did = true;
        }
    }
    return did;
}
static uint32_t put_cowl(cowl_box r) {   // a piece of the screen again, whole: HUD, game, panels, video
    static uint32_t row[W];
    uint32_t px = 0;
    r.x0 = r.x0 < PX ? PX : r.x0, r.x1 = r.x1 > PX + PW ? PX + PW : r.x1, r.y0 = r.y0 < 0 ? 0 : r.y0, r.y1 = r.y1 > H ? H : r.y1;
    if (r.x1 <= r.x0)
        return 0;
    for (int Y = r.y0; Y < r.y1; Y++) {
        if (!fb_row[Y])
            continue;
        const uint32_t *restrict p = plane + Y / 2 * GW, *restrict u = under + Y * W, *c;
        int c0, c1;
        for (int x = r.x0; x < r.x1; x++)
            row[x] = p[x / 2] && p[x / 2] != AD_SHADE ? p[x / 2] : KEY;
        for (int side = 0; side < 2; side++)
            if (cowl_at(Y, side, r.x0, r.x1, &c0, &c1, &c))
                for (int x = c0; x < c1; x++)
                    row[x] = p[x / 2] || !c[x] ? row[x] : c[x];
        for (int x = text_x[Y][0] > r.x0 ? text_x[Y][0] : r.x0; x < text_x[Y][1] && x < r.x1; x++)
            row[x] = EMPTY(u[x]) ? row[x] : u[x];
        memcpy(fb_row[Y] + r.x0, row + r.x0, (size_t)(r.x1 - r.x0) * 4);
        px += (uint32_t)(r.x1 - r.x0);
    }
    return px;
}
// the same for the layer: only what changed since this page was last drawn on
typedef struct {
    ad_box b[MAXB];
    int n, glow;
} page_t;
static page_t pages[LAY_PAGES];
static uint32_t put_page(int k) {
    page_t *o = &pages[k];
    uint16_t *to = layer_page(k);
    uint32_t px = 0;
    ad_box d = {0, 0, 0, 0};
    for (int i = 0; i < n_now; i++)
        d = ad_join(d, now_b[i]);
    for (int i = 0; i < o->n; i++)
        d = ad_join(d, o->b[i]);
    if (glow_now || o->glow)
        d = (ad_box){GX0, 0, GX1, GH};
    for (int y = d.y0; y < d.y1; y++) {
        int16_t s[2 * MAXB][2];
        static uint16_t line[GW];
        int n = spans(y, now_b, n_now, o->b, o->n, s);
        const uint32_t back = glows(y, glow_now) ? GLOW : 0;
        if (back || glows(y, o->glow))
            s[0][0] = GX0, s[0][1] = GX1, n = 1;
        const uint32_t *restrict p = plane + y * GW;
        const uint8_t *restrict c0 = cover[2 * y] - GX0, *restrict c1 = cover[2 * y + 1] - GX0;
        for (int i = 0; i < n; i++) {
            const int x0 = s[i][0], x1 = s[i][1];
            for (int x = x0; x < x1; x++) {
                const uint32_t v = p[x] ? p[x] : back;
                line[x] = (uint16_t)(((v >> 16 & 0x8000) | (v >> 9 & 0x7c00) | (v >> 6 & 0x3e0) | (v >> 3 & 31)) & ((c0[x] | c1[x]) ? 0 : 0xffff));
            }
            memcpy(to + y * LAY_W + x0, line + x0, (size_t)(x1 - x0) * 2);
            px += (uint32_t)(x1 - x0);
        }
    }
    o->n = n_now, o->glow = glow_now, memcpy(o->b, now_b, sizeof(ad_box) * (size_t)n_now);
    return px;
}
static uint32_t ago(uint32_t at) {
    const int32_t d = (int32_t)((uint32_t)(ar_now_us() / 1000) - at);   // `at` is made odd, so that it is never 0: it can be a millisecond ahead
    return on && at ? (uint32_t)(d < 0 ? 0 : d) : 1u << 30;
}
fr0g_mood_t fr0g_ar_mood(void) { return (fr0g_mood_t){ago(ev_shot), ago(ev_kill), ago(ev_got), ago(ev_hurt), ev_gun, ev_weapon, on ? ev_light : 0}; }
volatile bool fr0g_ar_osd_trigger;
bool fr0g_ar_on(void) { return on; }
static volatile uint32_t fight_at;   // ms: when the gun was last up; 0 = never
bool fr0g_ar_fighting(void) { return ago(fight_at) < 3500; }
void fr0g_ar_lock(void) {   // on a layer of its own the game and the HUD never wait for each other
    if (on && !layer)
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
    if (layer) {
        uint8_t *c = cover[y] - GX0;
        int x = p0;   // a bit for each of the two screen pixels: a stretch can begin or end between them
        if (x & 1)
            c[x / 2] = (uint8_t)((c[x / 2] & 1) | (EMPTY(hud[x]) ? 0 : 2)), x++;
        for (; x + 1 < p1; x += 2)
            c[x / 2] = (uint8_t)((EMPTY(hud[x]) ? 0 : 1) | (EMPTY(hud[x + 1]) ? 0 : 2));
        if (x < p1)
            c[x / 2] = (uint8_t)((c[x / 2] & 2) | (EMPTY(hud[x]) ? 0 : 1));
        return false;
    }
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
    int n = spans(y / 2, now_b, n_now, NULL, 0, s);
    const bool glow = glows(y / 2, glow_now);
    if (glow)
        s[0][0] = GX0, s[0][1] = GX1, n = 1;
    for (int i = 0; i < n; i++)
        s[i][0] = (int16_t)(2 * s[i][0]), s[i][1] = (int16_t)(2 * s[i][1]);
    bool ours = false;
    for (int i = 0; i < n; i++)
        ours |= s[i][0] < p1 && s[i][1] > p0;
    const uint32_t *cw[2];
    int c0[2], c1[2];
    bool cowl[2];
    for (int side = 0; side < 2; side++)
        ours |= cowl[side] = cowl_at(y, side, p0, p1, &c0[side], &c1[side], &cw[side]);
    if (!ours)
        return false;
    static uint32_t line[W];
    const uint32_t *restrict p = plane + y / 2 * GW;
    memcpy(line + x0, hud + x0, (size_t)(x1 - x0) * 4);
    for (int side = 0; side < 2; side++)
        if (cowl[side])
            for (int x = c0[side]; x < c1[side]; x++)
                line[x] = !EMPTY(line[x]) || p[x / 2] || !cw[side][x] ? line[x] : cw[side][x];
    for (int i = 0; i < n; i++)
        for (int x = s[i][0] > p0 ? s[i][0] : p0; x < s[i][1] && x < p1; x++)
            line[x] = !EMPTY(line[x]) ? line[x] : p[x / 2] && (p[x / 2] != AD_SHADE || !((x ^ y) & 1)) ? (p[x / 2] == AD_SHADE ? DUSK : p[x / 2]) : glow && !(x / 2 >= win[y / 2][0] && x / 2 < win[y / 2][1]) ? GLOW : line[x];
    memcpy(fb + x0, line + x0, (size_t)(x1 - x0) * 4);
    return true;
}
void fr0g_ar_unlock(void) {
    if (on && !layer)
        pthread_mutex_unlock(&mx);
}

// The HUD copies the whole screen in one go, which can take longer than a picture lasts. Called between its rows: if the monsters are waiting, they go first
void fr0g_ar_breathe(void) {
    if (!on || !want || layer)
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
                    plane[(y + j) * GW + x + i] = c, plane[(y + j + 1) * GW + x + i + 1] = plane[(y + j + 1) * GW + x + i + 1] ? plane[(y + j + 1) * GW + x + i + 1] : 0xff101810;
    return (ad_box){x0, y, x + 1, y + 7 * k + 1};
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
static uint64_t cpu_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return (uint64_t)t.tv_sec * 1000000 + (uint64_t)t.tv_nsec / 1000;
}
/* The bar comes up with the gun and goes down with it. Picking another gun with nothing to shoot at shows it for two seconds */
static int cowl_prep(void) {   // before the game draws: where they are this time
    const int was = cowl_drop;
    const uint32_t ms = (uint32_t)(ar_now_us() / 1000);
    const bool up = room.panels && game.gun && (room.panels == 2 || game.lift > 0);
    cowl_on = room.panels && game.gun;
    cowl_drop += up ? -(cowl_drop + 3) / 4 : (COWL_H - cowl_drop + 3) / 4;
    cowl_drop = cowl_on ? cowl_drop : COWL_H;
    game.cowl = room.panels ? cowl_x : NULL, game.cowl_y = COWL_Y0 + cowl_drop, game.cowl_h = cowl_on ? COWL_H - cowl_drop : 0;
    return was;
}
static int cowl_done(uint32_t ms, int was, cowl_box *cb) {   // after it has: what of them has to go to the screen again
    const int left = cowl_x[COWL_H - 1][0][1], right = cowl_x[COWL_H - 1][1][0];
    int n = cowl_drop >= COWL_H ? 0 : cowl_step(&game, ms, cb);
    if (cowl_drop != was) {   // on their way up or down: all of both
        const int top = COWL_Y0 + (cowl_drop < was ? cowl_drop : was);
        cb[0] = (cowl_box){PX, top, left, H}, cb[1] = (cowl_box){right, top, PX + PW, H}, n = 2;
    }
    if (cowl_drop < COWL_H) {   // the tracker must not look at them
        game.hud_box[0] = (ad_box){right / 2, (COWL_Y0 + cowl_drop) / 2, GX1, GH};
        game.hud_box[2] = (ad_box){GX0, (COWL_Y0 + cowl_drop) / 2, left / 2, GH};
    }
    return n;
}
// The switch for the quad's lights (SC) on police: no monster game while it is there. It has to stay there for a moment first, and a short loss of the
// radio changes nothing
static void lights_step(uint32_t ms) {
    static uint32_t other;
    const bool want_it = fr0g_lights() == 2;
    if (want_it == lights_off)
        other = 0;
    else if (!other)
        other = ms | 1;
    else if (ms - other > (want_it ? 150u : fr0g_rs_age() > 1000 ? 5000u : 150u))
        lights_off = want_it, other = 0;
}
static void lap_note(void) {   // every lap goes on the card, in AR/laps.txt. fr0g_note writes on a thread of its own
    char when[24] = "";
    const time_t t = time(NULL);
    struct tm tm;
    if (localtime_r(&t, &tm))
        strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", &tm);
    const uint32_t l = game.race.lap, b = game.race.best;
    fr0g_note(AR_DIR "/laps.txt", "%s  lap %d  %u:%02u.%02u  best %u:%02u.%02u\n", when, game.race.laps, (unsigned)(l / 60000), (unsigned)(l / 1000 % 60), (unsigned)(l / 10 % 100), (unsigned)(b / 60000), (unsigned)(b / 1000 % 60), (unsigned)(b / 10 % 100));
}
enum { PACK_OK, PACK_BUSY, PACK_MADE, PACK_NONE, PACK_BAD };
static volatile int pack, pack_done;   // the monster pack; and how far making it has got, in percent
static const char *volatile pack_bad;
static char pack_path[300];
/* With a Doom file on the card every monster has its own voice, and things sound when they do in Doom: the shotgun's pump is part of its bang */
static bool doom_sound(ag_event e, int who) {
    if (!fr0g_ar_snd_doom() || !ag_doom()) return false;
    if (who == A_SPIDER) who = ag_doom_boss();
    const bool boss = who == A_CYBER || who == A_SPIDER;
    switch (e) {
    case AGE_SHOT:
        if (!who) return fr0g_ar_snd_play(ARS_SHOT, 0, 210), true;
        return fr0g_ar_snd_voice(who, ARM_ATTACK, 0, 120);
    case AGE_GAT:
    case AGE_FIRE:
        return who && fr0g_ar_snd_voice(who, ARM_ATTACK, 0, 140);
    case AGE_CHARGE: return who && fr0g_ar_snd_voice(who, ARM_ATTACK, 0, 180);
    case AGE_RIP: return who && fr0g_ar_snd_voice(who, ARM_BITE, 0, 190);
    case AGE_HIT:
    case AGE_STAGGER: return fr0g_ar_snd_voice(who, ARM_PAIN, 30, 150);
    case AGE_KILL: return fr0g_ar_snd_voice(who, ARM_DIE, 60, boss ? 240 : 190);
    case AGE_FALL: return true;   // it has just died, and that was heard
    case AGE_BURST: return fr0g_ar_snd_play(ARS_BURST, 30, 210), true;
    case AGE_BEAM:
        fr0g_ar_snd_play(ARS_TELE, 0, 90);
        fr0g_ar_snd_voice(who, ARM_SEE, 260, 170);
        return true;
    case AGE_ROAR: return fr0g_ar_snd_voice(who ? who : ag_doom_boss(), ARM_SEE, 200, 230);
    case AGE_RAISE:   // the gun comes up
    case AGE_SWAP: return !who && (fr0g_ar_snd_play(ARS_RACK, 60, 100), true);
    case AGE_OUCH: return fr0g_ar_snd_play(ARS_PAIN, 0, 190), true;
    default: return false;
    }
}
static ad_box pack_note(const ad_plane *p, uint64_t now) {   // what he has to know about it. Nothing once it is there, and never for long: he may be flying
    static uint64_t from;
    static int was = PACK_OK;
    char a[48], b[64] = "";
    if (pack != was) was = pack, from = now;
    if (was == PACK_BUSY)
        snprintf(a, sizeof a, "LOADING VOXEL DOOM %d%%", pack_done), snprintf(b, sizeof b, "ONLY THE FIRST TIME");
    else if (was == PACK_OK || now - from > 12000000)
        return (ad_box){0, 0, 0, 0};
    else if (was == PACK_NONE)
        snprintf(a, sizeof a, "NO MONSTERS YET"), snprintf(b, sizeof b, "COPY VOXEL DOOM INTO AR ON THE CARD");
    else
        snprintf(a, sizeof a, "VOXEL DOOM FAILED TO LOAD"), snprintf(b, sizeof b, "%s", pack_bad ? pack_bad : "");
    for (char *c = b; *c; c++)
        if (*c >= 'a' && *c <= 'z') *c -= 32;
    return ag_notice(p, a, b);
}
static void *show_proc(void *arg) {
    (void)arg;
    ar_share *sh = ar_share_open();
    if (!sh)
        return NULL;
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), -6);   // ahead of the menus and the HUD, behind the camera
    const ad_plane p = {plane, GW, {GX0, 0, GX1, GH}};
    fx_splash_make(&p);
    int page = 0;
    uint32_t part_px = 0;
    uint64_t quiet = 0;   // since when there has been nothing on the layer
    uint32_t seen = 0, n = 0, late = 0, wmax = 0, shown_n = 0, box_n = 0;
    ad_box guns[14] = {{0, 0, 0, 0}};
    uint32_t gi = 0, ticked = 0, behind = 0, took = 3000, on_time = 0;
    uint32_t serial = 0, tick_of[16] = {0}, code_was = 99, codes = 0, held = 0, all_codes = 0, all_held = 0, moved = 0;   // the drawings' numbers
    int wait_us = room.wait_us, early = 0, tried[2] = {0};
    float score[2] = {0};   // 0 = not tried
    uint32_t sum_d = 0;
    float delay = 2.4f;   // pictures from the camera to the screen and back, as measured
    int steady_wall = -1, pull_from = 0;
    uint32_t live_n = sh->frames;
    uint64_t last_tag=0;
    float wheel_min=2,wheel_max=-2;
    uint64_t cpu0 = cpu_us();
    uint64_t part[4] = {0}, wsum = 0, t_log = ar_now_us(), t_draw = 0, t_live = 0;
    while (on) {
        const uint32_t q = sh->seq;
        const uint64_t now = ar_now_us();
        // One drawing for every picture of the camera, and it goes to the screen the same time after that picture, to a fraction of a millisecond. The
        // screen's refresh runs by a clock of its own: a copy that comes now early, now late falls now before it and now behind, and then the monster
        // stands still for a picture and jumps (one picture in ten, hdz_0342 and 0343). So: start just early enough to be done in time, with the
        // newest reading there is by then, whether the tracker has got to this picture or not
        const uint32_t tick = sh->tick, since = (uint32_t)now - tick, start = (uint32_t)wait_us > took + 4300 ? (uint32_t)wait_us - took - 300 : 4000;
        const bool clock = since < 100000;
        const bool due = clock ? tick != ticked && since >= start : now - t_draw >= 20000;   // no camera: carry on alone
        // A stopped recorder can leave the sequence odd. Still run the HUD timeout.
        const bool stalled = room.sky && (q & 1) && now - t_live >= 700000;
        if (((q & 1) && !stalled) || ((stalled || q == seen) && !due)) {
            usleep(500);
            continue;
        }
        ar_motion m = {0};
        if (!stalled) m=sh->motion;
        const bool v = !stalled && sh->valid, detected=!stalled && sh->tags>0;
        const int wall = stalled ? -1 : sh->wall;
        __sync_synchronize();
        if (sh->seq != q)
            continue;
        const bool news = q != seen;
        seen = q;
        ar_se3 pose;
        lights_step((uint32_t)(now / 1000));
        const bool fresh=v && now-m.t<90000 && !lights_off;
        const bool active=!room.sky || ag_visible(&last_tag,now,news && detected && fresh);
        const bool ok = fresh && active;   // stale: hide everything. Police lights: no monsters at all
        static ar_steady steady;   // follows the spot where this wall's monster hangs
        const uint64_t lead = (uint64_t)room.lead_us + (layer ? 8000 : 0);   // a finished picture waits for the next refresh, half of one on average
        if (ok) {
            float X[3] = {0, 0, 0};
            for (int i = 0; i < room.nmon; i++)
                if (room.mon_wall[i] == wall) {
                    const float up = ag_middle((ag_kind)room.mon_kind[i]) * room.unit * room.mon_scale[i];
                    for (int k = 0; k < 3; k++)
                        X[k] = room.mon[i][k] + room.up[k] * up;
                    break;
                }
            if (steady_wall != wall)
                steady.on = false, steady_wall = wall;
            if (news)
                ar_steady_step(&steady, &m.p, m.t, X);
        } else
            steady.on = false;
        if (!due)
            continue;   // the tracker was late, that picture has been drawn already: it only counts for the next one
        ticked = tick, t_draw = now;
        if (clock && sh->code < 16 && tick_of[sh->code]) {   // which drawing was on the camera's newest picture?
            const uint32_t code = sh->code, d = (tick - tick_of[code] + 8333) / 16667;
            if (d > 0 && d < 8) {
                delay += ((float)d - delay) * .12f;
                codes++, all_codes++, sum_d += d;
                if (code == code_was)
                    held++, all_held++;
            }
            code_was = code;
            if (codes >= 120) {   // two moments to choose from, 2.8 ms apart. When drawings get lost, the copy falls right on the screen's refresh; and one of the two may be seen a picture sooner
                const int other = !early;
                score[early] = (float)sum_d / (float)codes + 10 * (float)held / (float)codes, tried[other]++;
                const bool poor = held >= 5 || score[early] > 2.5f, stale = !score[other] || tried[other] > 12;
                if (poor && (stale || score[other] + .3f < score[early]))
                    early = other, tried[early] = 0, moved++, wait_us = room.wait_us - (early ? 2800 : 0);
                codes = held = sum_d = 0;
            }
        }
        if (ok) {
            const int old = clock ? (int)((tick - (uint32_t)m.t + 8333) / 16667) : 0;   // pictures since the one this was read from
            behind += old > 0;
            if (!ar_steady_next(&steady, old + (delay < 2 ? 2 : (int)(delay + .5f)), &pose))
                ar_motion_at(&m, now + lead, &pose);
        }
        if (!stalled && sh->frames != live_n)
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
            const uint64_t t = now + 23000, end = gone_at + 23000 + 50000;   // carried on a little, then left standing
            if (!ar_steady_at(&gone, t < end ? t : end, &game.gpose))
                game.ghost = false;
        }
        game.flat = room.flat;
        const bool was_playing=game.gun;
        if (pack == PACK_MADE) {   // here, between two pictures, where nobody is drawing them
            const bool in = ag_voxels_load(AR_DIR "/voxels.bin");
            if (in && room.sky) ag_looks(&game);
            pack_bad = in ? NULL : "the pack is damaged";
            pack = in ? PACK_OK : PACK_BAD;
        }
        const bool ready=pack == PACK_OK && room.gun && !lights_off && t_live && now-t_live<700000;
        const uint32_t game_ms=(uint32_t)(now/1000);
        if (ok)
            game.wall = wall;
        fr0g_beat[ALIVE_GAME]++;
        // MK5-1's right trim is the gun in his hands, always: left 2000 = minigun, right 1508 = rocket launcher, anything else = shotgun. The quad's
        // LEDs go by the very same rule (fr0gOS 4.6 on MK5-1), so the light always fits the gun
        const float w3 = fr0g_radio_ch[room.weapon_ch - 1];
        bool trig = fr0g_radio_ch[room.trigger_ch - 1] > 0.3f;
        {
            bool can[AG_WEAPONS];
            for (int i = 0; i < AG_WEAPONS; i++)
                can[i] = ag_can(&game, (ag_weapon)i);
            const fr0g_trig_t pull = fr0g_trig(time_ms(), room.osd_trigger != 2 && (fr0g_rs_age() < 1000 || !room.osd_trigger), fr0g_radio_ch[room.trigger_ch - 1], w3, can, room.wheel ? -2 : room.cycle ? (int)game.weapon : -1);
            if(room.sky && room.wheel) {
                const int source=ready && pull.has_dial ? pull.from : 0;
                if(source) {
                    if(pull.dial_value<wheel_min) wheel_min=pull.dial_value;
                    if(pull.dial_value>wheel_max) wheel_max=pull.dial_value;
                }
                ag_scroll(&game,game_ms,source,pull.dial_value);
                if(!ready || !ag_wheel_open(&game,game_ms)) game.dial.at=0;
                // Single-switch OSD users can still step with a double tap.
                if(ready && pull.from && !pull.has_dial) {
                    ag_weapon old=game.next;
                    ag_select(&game,pull.weapon);
                    if(old!=game.next) game.dial.at=game_ms;
                }
            } else if (pull.from) ag_select(&game, pull.weapon);
            trig = pull.fire;
            pull_from = pull.from ? pull.from : pull_from;
        }
        game.gun=ready && (active || (room.wheel && ag_wheel_open(&game,game_ms)));
        trig &= active && !lights_off;
        if(!active) game.want=false, game.charge_at=0;
        const uint64_t c0 = ar_now_us();
        if (!layer) {
            want = true;
            pthread_mutex_lock(&mx);
            want = false;
        }
        const uint64_t cl = ar_now_us();
        for (int i = 0; i < n_now; i++)
            ad_wipe(&p, old_b[i] = now_b[i]);
        n_old = n_now, n_now = 0, glow_old = glow_now;
        const int drop_was = cowl_prep();
        if(pack != PACK_OK || (room.sky && !game.gun)) {
            ag_hide(&game);
            fight_at=ev_shot=ev_kill=ev_got=ev_hurt=ev_light=0;
            ev_gun=false;
        } else ag_frame(&game, (uint32_t)(now / 1000), ok ? &pose : NULL, trig, GW / 2, AR_AIM_Y(GH), &p);
        window(ok ? &pose : game.ghost ? &game.gpose : NULL, ok ? wall : game.gwall);
        cowl_box cb[COWL_PARTS + 2];
        const int ncb = cowl_done((uint32_t)(now / 1000), drop_was, cb);
        if (clock) {
            uint64_t t = ar_now_us();
            const uint32_t d = (uint32_t)(t - now);
            took = d > took ? (took + d) / 2 : took - (took - d) / 16;
            took = took > 8000 ? 8000 : took;
            const uint64_t at = now - since + (uint64_t)wait_us;
            on_time += t <= at + 300;
            for (; t < at; t = ar_now_us())
                if (at - t > 250)
                    usleep((useconds_t)(at - t - 200));
        }
        const uint64_t c1 = ar_now_us();
        uint64_t c2 = c1, c3 = c1;
        bool red;
        glow_now = game.gun && ok ? ag_flash(&game, (uint32_t)(now / 1000), &red) : 0;
        if (glow_now)
            glow_c = red ? 0xffff2a1cu : 0xffffd23fu;
        for (int i = 0; i < game.nbox; i++)
            now_b[n_now++] = game.box[i];
        if (ready)
            fr0g_ar_snd_ready();
        fr0g_ar_snd_live(game.gun);
        if (game.gun && game.lift > 0)
            fight_at = (uint32_t)(now / 1000) | 1;
        for (int i = 0; i < game.nev; i++) {   // the frog plays along
            const uint32_t t = (uint32_t)(now / 1000) | 1;
            const ag_event e = game.ev[i];
            if (game.ev_who[i] && (e == AGE_SHOT || e == AGE_GAT)) continue;   // a monster's gun, not his
            if (e == AGE_SHOT || e == AGE_GAT || e == AGE_LAUNCH || (e >= AGE_SUPER && e <= AGE_BFG && e != AGE_CHARGE))
                ev_shot = t, ev_weapon = e == AGE_GAT || e == AGE_PLASMA || e == AGE_ZAP ? 1 : e == AGE_LAUNCH || e == AGE_BFG ? 2 : 0;
            else if (e == AGE_KILL || e == AGE_BURST || e == AGE_RAM)
                ev_kill = t;
            else if (e == AGE_GOT || e == AGE_BOX)
                ev_got = t, ev_gun = false;
            else if (e == AGE_OUCH)
                ev_hurt = t;
        }
        {   // the gun's fire on his face: up at once, down a step at a time, each long enough for the HUD to draw it
            static uint64_t step_at;
            const int l = game.gun ? ag_light(&game, (uint32_t)(now / 1000)) : 0;
            if (l >= ev_light)
                ev_light = l, step_at = now;
            else if (now - step_at >= 34000)
                ev_light = ev_light - 1, step_at = now;
        }
        for (int i = 0; i < game.nev; i++) {
            if (doom_sound(game.ev[i], game.ev_who[i])) continue;
            switch (game.ev[i]) {
            case AGE_FIRE: fr0g_ar_snd_play(ARS_FIRE, 0, 150); break;
            case AGE_BOOM: fr0g_ar_snd_play(ARS_BOOM, 0, 170); break;
            case AGE_OUCH: fr0g_ar_snd_play(ARS_BOOM, 0, 150), fr0g_ar_snd_play(ARS_PAIN, 40, 190); break;
            case AGE_LAUNCH: fr0g_ar_snd_play(ARS_LAUNCH, 0, 200); break;
            case AGE_BLAST: fr0g_ar_snd_play(ARS_BLAST, 0, 230); break;
            case AGE_BEAM: fr0g_ar_snd_play(ARS_TELE, 0, 110); break;
            case AGE_SHOT: fr0g_ar_snd_play(ARS_SHOT, 0, 210), fr0g_ar_snd_play(ARS_RACK, 400, 170); break;   // the rack lands with the picture
            case AGE_HIT: fr0g_ar_snd_play(ARS_THUD, 25, 120), fr0g_ar_snd_play(ARS_HURT, 60, 130); break;
            case AGE_KILL: fr0g_ar_snd_play(ARS_THUD, 25, 120), fr0g_ar_snd_play(ARS_DIE, 90, 160); break;
            case AGE_BURST: fr0g_ar_snd_play(ARS_THUD, 25, 120), fr0g_ar_snd_play(ARS_DIE, 60, 110), fr0g_ar_snd_play(ARS_BURST, 190, 190); break;
            case AGE_RAISE: fr0g_ar_snd_play(ARS_SPOT, 0, 90), fr0g_ar_snd_play(ARS_RACK, 120, 110); break;
            case AGE_RIP: fr0g_ar_snd_play(ARS_BURST, 20, 120); break;
            case AGE_BURN: fr0g_ar_snd_play(ARS_BURN, 160, 190); break;   // it goes up in flames
            case AGE_SUPER: fr0g_ar_snd_play(ARS_SUPER, 0, 235), fr0g_ar_snd_play(ARS_OPEN, 330, 170), fr0g_ar_snd_play(ARS_LOAD, 830, 200), fr0g_ar_snd_play(ARS_SHUT, 1150, 180); break;
            case AGE_PLASMA: fr0g_ar_snd_play(ARS_PLASMA, 0, 150); break;
            case AGE_ZAP: fr0g_ar_snd_play(ARS_ZAP, 0, 170); break;
            case AGE_RAIL: fr0g_ar_snd_play(ARS_RAIL, 0, 230); break;
            case AGE_CHARGE: fr0g_ar_snd_play(ARS_BFG, 0, 220); break;
            case AGE_SIZZLE: fr0g_ar_snd_play(ARS_BOOM, 0, 80); break;
            case AGE_BFGHIT: fr0g_ar_snd_play(ARS_BIG, 0, 250); break;
            case AGE_STAGGER: fr0g_ar_snd_play(ARS_HURT, 0, 210), fr0g_ar_snd_play(ARS_GUN, 140, 170); break;
            case AGE_RAM: fr0g_ar_snd_play(ARS_THUD, 0, 255), fr0g_ar_snd_play(ARS_BLAST, 20, 190), fr0g_ar_snd_play(ARS_BURST, 70, 240); break;
            case AGE_ROAR: fr0g_ar_snd_play(ARS_ROAR, 200, 230); break;
            case AGE_FALL: fr0g_ar_snd_play(ARS_FALL, 150, 230); break;
            case AGE_GATE: fr0g_ar_snd_play(ARS_GATE, 0, 200); break;
            case AGE_LAP:
            case AGE_BEST:
                fr0g_ar_snd_play(ARS_LAP, 0, 220);
                if (game.ev[i] == AGE_BEST)
                    fr0g_ar_snd_play(ARS_BEST, 350, 190);
                if (!game.sky.on) lap_note();
                break;
            case AGE_GAT: fr0g_ar_snd_play(ARS_GAT, 0, 170); break;
            case AGE_SWAP: fr0g_ar_snd_play(ARS_RACK, 60, 110); break;
            case AGE_BOX:
            case AGE_GOT: fr0g_ar_snd_play(ARS_GOT, 0, 200); break;
            case AGE_EMPTY: fr0g_ar_snd_play(ARS_EMPTY, 0, 150); break;
            case AGE_OVER: fr0g_ar_snd_play(ARS_DIE, 0, 150); break;
            case AGE_AGAIN: fr0g_ar_snd_play(ARS_RACK, 0, 170); break;
            case AGE_SAW: fr0g_ar_snd_saw(); break;
            default: break;
            }
        }
        if (active && (!room.sky || game.gun) && !lights_off && !(room.panels && game.gun) && (game.gun ? game.lift > 0 && game.shots : game.shots && ok))   // the score is on the panel
            now_b[n_now++] = digits(game.score, GX0 + 12, 48, 2, 0xff9bee42);
        if (pack != PACK_OK && video) {
            const ad_box b = pack_note(&p, now);
            if (b.x1 > b.x0) now_b[n_now++] = b;
        }
        if (layer) {
            const bool see = video && fr0g_hud_in_view();
            quiet = n_now || glow_now ? 0 : quiet ? quiet : now;
            if (see && (!quiet || now - quiet < 200000)) {
                page = (page + 1) % LAY_PAGES;
                part_px += put_page(page);
                c2 = ar_now_us();
                layer_show(page);
                c3 = ar_now_us();
            } else
                layer_hide();   // menus, another picture size, or nothing to show
        } else {
            ad_box dirty = {0, 0, 0, 0};
            for (int i = 0; i < n_now; i++)
                dirty = ad_join(dirty, now_b[i]);
            for (int i = 0; i < n_old; i++)
                dirty = ad_join(dirty, old_b[i]);
            if (glow_now || glow_old)
                dirty = (ad_box){GX0, 0, GX1, GH};
            if (video)
                for (int i = 0; i < ncb; i++)
                    part_px += put_cowl(cb[i]);
            if (video && dirty.y1 > dirty.y0) {
                int from = -1, to = -1;   // one hand-over from the first changed row to the last: it takes the goggles 2 ms whatever the size, so never do it in pieces
                for (int y = dirty.y0; y < dirty.y1; y++)
                    if (put_row(y))
                        from = from < 0 ? y : from, to = y;
                c2 = c3 = ar_now_us();
                if (from >= 0)
                    sync_rows(2 * from, 2 * to + 2), c3 = ar_now_us();
            }
            static uint32_t saved_code[AR_CODE_N][8*AR_CODE_N];
            static bool code_drawn;
            if(video && was_playing && !game.gun && code_drawn) {
                code_drawn=false;
                for(int y=AR_CODE_Y;y<AR_CODE_Y+AR_CODE_N;y++)
                    if(fb_row[y]) memcpy((uint32_t *)fbdev.fb_mem+y*W+AR_CODE_X,
                        saved_code[y-AR_CODE_Y],sizeof saved_code[0]);
                sync_rows(AR_CODE_Y,AR_CODE_Y+AR_CODE_N);
            }
            if (video && game.gun && clock && fb_row[AR_CODE_Y] && fb_row[AR_CODE_Y + AR_CODE_N - 1]) {   // its number, always at the same place on the glass, wherever the screen shift has put the HUD
                if(!code_drawn) {
                    for(int y=0;y<AR_CODE_N;y++)
                        memcpy(saved_code[y],(uint32_t *)fbdev.fb_mem+(y+AR_CODE_Y)*W+AR_CODE_X,sizeof saved_code[0]);
                    code_drawn=true;
                }
                serial = (serial + 1) & 15, tick_of[serial] = tick;
                const uint32_t bits = serial | (~serial & 15) << 4;
                for (int y = AR_CODE_Y; y < AR_CODE_Y + AR_CODE_N; y++)
                    for (int x = 0; x < 8 * AR_CODE_N; x++)
                        ((uint32_t *)fbdev.fb_mem)[y * W + AR_CODE_X + x] = bits >> x / AR_CODE_N & 1 ? 0xff404040u : 0xff000000u;
                sync_rows(AR_CODE_Y, AR_CODE_Y + AR_CODE_N);
            }
        }
        // The gun moves with the screen, not the room: tell the tracker where it has been lately (the camera's picture runs a few behind)
        guns[gi++ % 14] = game.gun_box;
        ad_box all = {0, 0, 0, 0};
        for (int i = 0; i < 14; i++)
            all = ad_join(all, guns[i]);
        int16_t *o = (int16_t *)sh->box[0];
        o[0] = (int16_t)(2 * all.x0), o[1] = (int16_t)(2 * all.y0), o[2] = (int16_t)(2 * all.x1), o[3] = (int16_t)(2 * all.y1);
        for (int k = 0; k < 5; k++) {   // the ammo counter, the message, the health, the warning and the lap time don't move about: a box each, held a little longer than they show
            static ad_box last[5];
            static uint64_t at[5];
            if (game.hud_box[k].x1 > game.hud_box[k].x0)
                last[k] = game.hud_box[k], at[k] = now;
            const ad_box b = now - at[k] < 250000 ? last[k] : (ad_box){0, 0, 0, 0};
            int16_t *e = (int16_t *)sh->box[k + 1];
            e[0] = (int16_t)(2 * b.x0), e[1] = (int16_t)(2 * b.y0), e[2] = (int16_t)(2 * b.x1), e[3] = (int16_t)(2 * b.y1);
        }
        n_old = 0;
        shown_n += ok, box_n += (uint32_t)n_now;
        if (!layer)
            pthread_mutex_unlock(&mx);
        const uint32_t w = (uint32_t)(ar_now_us() - now);
        n++, wsum += w, part[0] += c1 - cl, part[3] += cl - c0, part[1] += c2 - c1, part[2] += c3 - c2, wmax = w > wmax ? w : wmax, late += w > 8000;
        if (now - t_log > 10000000u) {
            fr0g_note(AR_DIR "/show.txt", "drawn %.1f times/s, %u us each (worst %u), over 8 ms %u | position valid %u of %u, monsters per picture %.1f, tracker %u us, waited %u us, frame period %u us | score %u | draw %u, copy %u, hand over %u, waited for the HUD %u us, screen reads at %u MB/s | %s, %u px a picture, real work %u us, cubes %u, ahead of the tracker %u, on time %u, seen after %.2f pictures, %u of %u missed, copied at %d us, moved %u\n", (double)n * 1e6 / (double)(now - t_log),
                      n ? (uint32_t)(wsum / n) : 0, wmax, late, shown_n, n, n ? (double)box_n / n : 0.0, sh->track_us, sh->wait_us, sh->period_us, game.score, n ? (uint32_t)(part[0] / n) : 0, n ? (uint32_t)(part[1] / n) : 0, n ? (uint32_t)(part[2] / n) : 0, n ? (uint32_t)(part[3] / n) : 0, fb_read_speed(), layer ? "own layer" : room.cubes < 36 ? "big cubes" : "small cubes", n ? part_px / n : 0, n ? (uint32_t)((cpu_us() - cpu0) / n) : 0, game.cubes, behind, on_time, (double)delay, all_held, all_codes, wait_us, moved);
            if(room.sky && room.wheel) {
                if(wheel_min<=wheel_max)
                    fr0g_note(AR_DIR "/show.txt","wheel CH%d %s %.3f..%.3f moves %u unlocked %d selected %s\n",
                              room.weapon_ch,game.dial.source==1?"radio":game.dial.source==2?"OSD":"lost",
                              wheel_min,wheel_max,game.dial.moves,game.sky.unlocked,AG_NAME[game.next]);
                else fr0g_note(AR_DIR "/show.txt","wheel CH%d no live dial input\n",room.weapon_ch);
                wheel_min=2; wheel_max=-2;
            }
            if(room.sky && game.dropped)
                fr0g_note(AR_DIR "/show.txt","ammo totals: drops %u, taken %u, expired %u, reach %.2f m\n",
                          game.dropped,game.collected,game.expired,game.reach);
            int lm, lw, ln;
            if (fr0g_trig_lag(&lm, &lw, &ln))
                fr0g_note(AR_DIR "/show.txt", "trigger: from the radio; the OSD is %d ms behind it, worst %d, %d pulls and releases\n", lm, lw, ln);
            else if (pull_from)
                fr0g_note(AR_DIR "/show.txt", "trigger: from the %s\n", pull_from == 1 ? "radio" : "OSD");
            cpu0 = cpu_us(), part_px = 0, behind = on_time = all_held = all_codes = 0;
            n = 0, wsum = part[0] = part[1] = part[2] = part[3] = 0, wmax = 0, late = 0, shown_n = 0, box_n = 0, t_log = ar_now_us();
        }
    }
    return NULL;
}
void pilot_faces(const uint8_t *art, const uint32_t *pal);   // fr0g_pilot.c
// The monsters are Cheello's Voxel Doom. It isn't in the build: he copies the download into AR on the card, and the first start makes voxels.bin of it
static void *pack_proc(void *arg) {
    (void)arg;
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);   // behind everything: he may be flying
    const char *bad = ai_import(pack_path, AR_DIR "/voxels.bin", &pack_done);
    fr0g_note(AR_DIR "/show.txt", "voxel doom: %s, from %s\n", bad ? bad : "ready", pack_path);
    pack_bad = bad;
    __sync_synchronize();
    pack = bad ? PACK_BAD : PACK_MADE;
    return NULL;
}
static void load_faces(void) {   // the frog in the light of the muzzle flash, from the card: the app has no room for him
    FILE *f = fopen(AR_DIR "/faces.bin", "rb");
    if (!f)
        return;
    enum { PAL = 3 * 256 * 4, ART = 9 * 144 * 150 };   // "FRF2", the sum of what follows, three times 256 colours, nine pictures
    static uint32_t pal[3 * 256];
    char id[4];
    uint32_t want_sum, sum = 0;
    uint8_t *b = malloc(ART);
    if (b && fread(id, 1, 4, f) == 4 && !memcmp(id, "FRF2", 4) && fread(&want_sum, 4, 1, f) == 1 && fread(pal, 1, PAL, f) == PAL && fread(b, 1, ART, f) == ART) {
        for (size_t i = 0; i < PAL; i++)
            sum += ((uint8_t *)pal)[i];
        for (size_t i = 0; i < ART; i++)
            sum += b[i];
        if (sum == want_sum)
            pilot_faces(b, pal), b = NULL;
    }
    free(b);
    fclose(f);
}
void fr0g_ar_start(void) {
    if (!ar_room_load(&room, AR_ROOM_PATH))
        return;
    load_faces();
    plane = calloc(GW * GH, 4), under = calloc(W * H, 4);
    if (!plane || !under)
        return;
    ag_init(&game, &room.lens, GX0, 0, room.up, room.unit);   // the tracker's picture and the game's have the same pixels
    game.nsee = room.nsee, game.see = (const float (*)[3])room.see, game.see_mask = room.see_mask;
    game.respawn_ms = (uint32_t)room.respawn_ms, game.reach = room.reach;
    game.hostile = room.hostile, game.race.off = room.no_race;
    cowl_init();
    game.grid = room.cubes, game.shade = room.shade, game.skin = room.skin;
    for (int i = 0; i < room.nmon; i++)
        if (ag_add(&game, (ag_kind)room.mon_kind[i], room.mon[i], room.mon[i] + 3, room.mon[i][6])) {
            game.m[game.n - 1].wall = room.mon_wall[i], game.m[game.n - 1].turns = room.mon_turns[i], game.m[game.n - 1].any = room.mon_any[i], game.m[game.n - 1].through = room.mon_through[i], ag_size(&game, game.n - 1, room.mon_scale[i]);
            if (room.mon_life[i] > 0) ag_life(&game, game.n - 1, room.mon_life[i]);
        }
    if (room.sky) {
        game.sky.start = room.start_guns;
        int roof = -1, door = -1;
        for (int i = 0; i < game.n; i++)
            for (int j = 0; j < room.ntag; j++) {
                if (room.tag_wall[j] != game.m[i].wall) continue;
                ag_cast(&game,i,room.tag_id[j]);
                if (room.tag_id[j] == room.roof_id) roof = i;
                if (room.tag_id[j] == room.exit_id) door = i;
            }
        if (!ag_sky_start(&game, roof, door)) LOGE("Sky: check the cube and exit IDs in room.txt");
    }
    if (!ag_art_load(AR_DIR "/art.bin")) {
        FILE *f = fopen(AR_DIR "/show.txt", "a");
        if (f)
            fprintf(f, "art.bin is missing or doesn't match this build: no monsters\n"), fclose(f);
        return;
    }
    static const char *const CARD[] = {AR_DIR, "/mnt/extsd"};
    const char *doom = ag_doom_load(CARD, 2, !room.voxels);   // DOOM1.WAD, the shareware, or the player's own DOOM2.WAD: everything of Doom's comes from there
    pack = !room.voxels || ag_voxels_load(AR_DIR "/voxels.bin") ? PACK_OK : ai_find(AR_DIR, pack_path, sizeof pack_path) || ai_find("/mnt/extsd", pack_path, sizeof pack_path) ? PACK_BUSY : PACK_NONE;
    if (room.sky) ag_looks(&game);
    fr0g_note(AR_DIR "/show.txt", "Doom files: %s. Monsters: %s\n", doom ? doom : "none on the card", room.voxels ? "voxels" : ag_doom() ? "Doom's own" : "the free ones");
    fr0g_ar_snd_start();
    fr0g_ar_osd_trigger = room.osd_trigger != 0;
    on = true;
    fr0g_alive_start();
    pthread_t t;
    pthread_create(&t, NULL, show_proc, NULL);
    if (pack == PACK_BUSY && !pthread_create(&t, NULL, pack_proc, NULL))
        pthread_detach(t);
    LOGI("fr0g AR: %d markers, %d monsters", room.ntag, room.nmon);
}
