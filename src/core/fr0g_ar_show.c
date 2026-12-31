/*
 * fr0gOS live AR: the drawing half (HDZero Goggle 2, 720p sources).
 *
 * The tracker (in the recorder process, src/record/fr0g_ar_tap.c) leaves the camera's newest position and speed in
 * shared memory. This thread works out where the camera will be when the picture is shown and draws the monsters.
 *
 * It goes to the screen on a layer of the display chip of its own (driver/glass.h). The one tried on 23 Dec 2026 was a video channel: that ignores see-through, and everything
 * around the monsters came out black. Where there is no such layer, the game is mixed into the HUD's picture, as it was up to 11.1.
 * The guns, the words and what flies about are drawn at half size, 640 x 360, and doubled here. The monsters are never drawn anywhere: ar_card.c knows where each of
 * their pixels goes, and every row of the screen is put together once, in a line small enough for the processor's own fast memory, and written once, with its final
 * colours. Only the stretches with something in them now, or with something in them a moment ago. The HUD calls in here for each row it draws, so that the game goes
 * straight back on and nothing blinks.
 *
 * Visual only. It reads two radio channels, the trigger and the weapon; nothing goes back to the quad or the radio.
 */
#include "fr0g_ar_show.h"
#include "core/fr0g_events.h"
#include "fr0g_ar_snd.h"
#include "ar/ar_cast.h"
#include "fr0g_ar_cowl.h"
#include "fr0g_hud_int.h"
#include "fr0g_race_ui.h"

#ifdef __ARM_NEON
#include <arm_neon.h>
#endif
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
#include "driver/glass.h"

#include "ar/ar_fx.h"
#include "ar/ar_game.h"
#include "ar/ar_mus.h"
#include "ar/ar_prof.h"
#include "ar/ar_share.h"
#include "ar/ar_steady.h"
#include "ar/ar_tally.h"
#include "core/fr0g_alive.h"
#include "core/fr0g_menu.h"
#include "core/fr0g_note.h"
#include "core/fr0g_trigger.h"
#include "driver/beam.h"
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
#define MAXB (AG_BOXES + 6)           // monsters and their shells, the gun with its flash, smoke and shell, ammo, a message, plus the score

static uint32_t *plane, *under;      // monsters, at half size (0 = nothing here); the HUD's own pixels in the picture area
static int16_t text_x[H][2];         // from where to where each row of the picture has HUD on it
static uint32_t text_m[H][W / 32];   // and exactly where: a bit for every pixel. 11.3: laying the game under the HUD read every one of its pixels for that, half a megabyte a picture; this is a thirtieth
static uint32_t *fb_row[H];          // where each row went last time (follows the screen-shift that protects the OLEDs)
static bool video;                   // the HUD is in its 720p layout
static ad_box now_b[MAXB], old_b[MAXB];   // what is on the screen now, and what was before
static int n_now, n_old;
typedef struct { int n; int16_t s[12][2]; } span_t;
static span_t was[H];                // the stretches of each row of the screen that are ours at this moment
static int was_y0 = H, was_y1;
static int16_t props[GH][AG_PROPS];  // the prop guards
static volatile uint32_t ev_shot, ev_kill, ev_got, ev_hurt;   // ms, 0 = never
static volatile bool ev_gun;
static volatile int ev_weapon, ev_light;
static ar_room room;
static ar_game game;
static bool lights_off, doom_off;   // the quad's front lights are on police, or it is off in the start menu: no monster game
static const ar_quad *quad;         // the one that is flying: its prop guards, its lens
#define no_game (lights_off || doom_off)
// ---- a flight is a level: it has its music, and when it is over the kills are counted up
#define TX (GX0 + (GX1 - GX0 - AT_W) / 2)
enum { TY = 14 };                    // high up: what is going on round the quad stays in view below it and to both sides
enum { FL_BEFORE, FL_UP, FL_DOWN };  // before the first arming of the day, flying, and landed
static volatile int fl_state = FL_BEFORE, fl_kills;
static volatile uint32_t fl_secs, fl_id;   // fl_id: counts the takeoffs and landings, so that none is missed
static volatile bool fl_show;
static bool tally_up;                // the pages have the screen, or are waiting for the game to get off it
static at_stats st;
static int level, next_level;
void fr0g_ar_takeoff(void) {
    if (on)
        fl_state = FL_UP, fl_kills = 0, __sync_fetch_and_add(&fl_id, 1);
}
bool fr0g_ar_landed(uint32_t secs) {
    if (!on || fl_state != FL_UP)
        return false;
    fl_show = !doom_off && room.tally && fl_kills >= room.tally && at_ready();
    fl_secs = secs, fl_state = FL_DOWN, __sync_fetch_and_add(&fl_id, 1);
    return fl_show;
}
bool fr0g_ar_tally(void) { return on && (tally_up || at_up()); }
static int other_level(uint32_t r) {   // another one than now
    return (level + 1 + (int)(r % (AM_LEVELS - 1))) % AM_LEVELS;
}
static void tally_event(ag_event e, int who) {
    if ((e == AGE_KILL || e == AGE_BURST) && who > 0 && who < AT_ACTORS) {
        st.kills++, st.by_actor[who]++, st.by_gun[game.weapon]++, st.boss += who == A_SPIDER, st.soul += who == A_SOUL;
        st.streak = ++st.run > st.streak ? st.run : st.streak, fl_kills = st.kills;
    } else if (e == AGE_RAM)
        st.rams++;
    else if (e == AGE_OUCH)
        st.hurt++, st.run = 0;
    else if (e == AGE_OVER)
        st.deaths++;
}
static void tally_count(bool fresh) {   // the game's own counters start again when he dies: only what they go up by
    static uint32_t score, shots, landed, dropped, taken;
    if (fresh)
        memset(&st, 0, sizeof st);
    else {
        st.score += game.score > score ? game.score - score : 0;
        st.shots += (int)(game.shots > shots ? game.shots - shots : 0), st.landed += (int)(game.landed > landed ? game.landed - landed : 0);
        st.dropped += (int)(game.dropped > dropped ? game.dropped - dropped : 0), st.taken += (int)(game.collected > taken ? game.collected - taken : 0);
    }
    score = game.score, shots = game.shots, landed = game.landed, dropped = game.dropped, taken = game.collected;
}
/* The last few minutes of flight, a line for every reading of the tracker: how the camera moved, and where the sticks were. The picture in front of his eyes is two or three
 * pictures old, so the monsters have to be drawn where the camera is going to be; the sticks say that before the camera does. This is to find out how much sooner, and how well.
 * Kept in memory, and written to the card when he disarms: AR/motion.txt, the newest flight only */
#define TRACE_N 18000   /* five minutes */
typedef struct { uint32_t t, now, heard; int8_t wall, tags; int16_t ch[4], R[9]; float X[3]; } trace_t;
static trace_t *trace;
static uint32_t trace_n;
static volatile bool trace_out;
static void trace_put(const ar_motion *m, uint32_t now, int wall, int tags, uint32_t heard) {
    if (trace_out || (!trace && !(trace = calloc(TRACE_N, sizeof *trace))))
        return;
    trace_t *r = &trace[trace_n++ % TRACE_N];
    r->t = (uint32_t)m->t, r->now = now, r->heard = heard, r->wall = (int8_t)wall, r->tags = (int8_t)tags;
    for (int k = 0; k < 4; k++)
        r->ch[k] = (int16_t)(fr0g_radio_ch[k] * 1000);
    for (int k = 0; k < 9; k++)
        r->R[k] = (int16_t)(m->p.R[k] * 32000);
    memcpy(r->X, m->p.t, sizeof r->X);
}
static void *trace_write(void *arg) {
    (void)arg;
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
    FILE *f = fopen(AR_DIR "/motion.new", "w");
    if (f) {
        const uint32_t n = trace_n < TRACE_N ? trace_n : TRACE_N;
        fprintf(f, "MOTION %u quad %.7s | t now heard wall tags ch1-4 R*32000 t(mm)\n", n, D.name);
        for (uint32_t i = 0; i < n; i++) {
            const trace_t *r = &trace[(trace_n - n + i) % TRACE_N];
            fprintf(f, "%u %u %u %d %d %d %d %d %d", r->t, r->now - r->t, r->heard, r->wall, r->tags, r->ch[0], r->ch[1], r->ch[2], r->ch[3]);
            for (int k = 0; k < 9; k++)
                fprintf(f, " %d", r->R[k]);
            fprintf(f, " %d %d %d\n", (int)(r->X[0] * 1000), (int)(r->X[1] * 1000), (int)(r->X[2] * 1000));
        }
        fprintf(f, "MOTION END\n");
        if (!fclose(f))
            rename(AR_DIR "/motion.new", AR_DIR "/motion.txt");
    }
    trace_n = 0;
    trace_out = false;
    return NULL;
}
static void trace_save(void) {
    pthread_t t;
    if (!trace || trace_n < 600 || trace_out)
        return;
    trace_out = true;
    if (pthread_create(&t, NULL, trace_write, NULL))
        trace_out = false;
    else
        pthread_detach(t);
}
static void flight_step(uint32_t ms) {
    static uint32_t id;
    static int song = -2;
    static bool bench, dealt;
    int want_song = song;
    if (fl_id != id) {
        id = fl_id;
        if (fl_state == FL_UP) {
            level = dealt ? next_level : (int)(ar_now_us() / 13 % AM_LEVELS), dealt = true;   // nobody arms at the same microsecond twice
             tally_count(true), at_leave(ms, true), tally_up = false;
            want_song = level, bench = false;
        } else {
            trace_save();
            st.secs = fl_secs, next_level = other_level(ms / 7);
            want_song = AM_TALLY, tally_up = fl_show;
            if (fl_show) {
                char when[24] = "";
                const time_t t = time(NULL);
                struct tm tm;
                if (localtime_r(&t, &tm) && tm.tm_year > 125)
                    strftime(when, sizeof when, "%Y-%m-%d %H:%M", &tm);
                fr0g_note(AR_DIR "/scores.txt", "%u %d %d %u %s %s\n", st.score, st.kills, st.shots > 0 ? st.landed >= st.shots ? 100 : st.landed * 100 / st.shots : 0, st.secs, when, D.name);
            }
        }
    } else if (fl_state == FL_BEFORE) {   // on the bench, or a quad that doesn't tell whether it is armed: the first kill starts the music
        if (!bench && st.kills)
            bench = true, want_song = level = (int)(ar_now_us() / 13 % AM_LEVELS);
        else if (!bench)
            want_song = AM_TITLE;
    }
    if (want_song != song && at_ready())
        fr0g_ar_snd_music(song = want_song);
}

static void span_near(span_t *t, int a, int b, const int NEAR) {   // kept in order, and joined up where they nearly touch
    enum { MOST = sizeof t->s / sizeof *t->s };
    if (b <= a)
        return;
    int i = 0;
    while (i < t->n && t->s[i][1] + NEAR < a)
        i++;
    int j = i;
    for (; j < t->n && t->s[j][0] <= b + NEAR; j++)
        a = t->s[j][0] < a ? t->s[j][0] : a, b = t->s[j][1] > b ? t->s[j][1] : b;
    if (j == i && t->n == MOST) {   // no room for another one: it becomes part of its neighbour
        i = i ? i - 1 : 0, j = i + 1;
        a = t->s[i][0] < a ? t->s[i][0] : a, b = t->s[i][1] > b ? t->s[i][1] : b;
        for (; j < t->n && t->s[j][0] <= b + NEAR; j++)
            b = t->s[j][1] > b ? t->s[j][1] : b;
    }
    const int more = 1 - (j - i);
    if (more > 0)
        for (int k = t->n; k > i; k--)
            t->s[k][0] = t->s[k - 1][0], t->s[k][1] = t->s[k - 1][1];
    else if (more < 0)
        for (int k = i + 1; k < t->n + more; k++)
            t->s[k][0] = t->s[k - more][0], t->s[k][1] = t->s[k - more][1];
    t->n += more;
    t->s[i][0] = (int16_t)a, t->s[i][1] = (int16_t)b;
}
static void span_add(span_t *t, int a, int b) { span_near(t, a, b, 16); }
// The tracker reads the camera's picture with our drawing already on it. A monster in front of its own marker hid it: tracking lost, monster gone, marker seen again, monster
// back somewhere else, twice a second (Tom, 28 Dec 2026, one marker). So a window stays open in everything we draw, just where the marker is
static int16_t win[GH][2];           // on each row of the game's, from where to where; the same twice = no window
static int win_y0, win_y1;
static struct { int n; int16_t s[8][2]; } cuts[GH];   // keep clear gaps between different sheets
#include "fr0g_post.inc"
static void window(const ar_se3 *pose, int wall, bool more) {   // more: another wall's as well
    if (!more) {
        for (int y = win_y0; y < win_y1; y++)
            win[y][0] = win[y][1] = 0, cuts[y].n = 0;
        win_y0 = GH, win_y1 = 0;
    }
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
            if (!ok || !(fabsf(u[k]) < 8192 && fabsf(v[k]) < 8192)) { ok = false; break; }
            u[k] += GX0, mu += u[k] * .25f, mv += v[k] * .25f;
        }
        if (!ok || !(fabsf(mu) < 2000 && fabsf(mv) < 2000) || (u[1] - u[0]) * (v[2] - v[0]) - (v[1] - v[0]) * (u[2] - u[0]) <= 0)   // the far side of a box
            continue;
        for (int k = 0; k < 4; k++) {   // and a little to spare: this is where it will be in two pictures' time
            const float d = hypotf(u[k] - mu, v[k] - mv), e = d > 1 ? 1 + 5 / d : 1;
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
            const ad_box *life = &game.hud_box[4];   // but the boss's health is never cut in two: it is so near the edge that hardly a whole sheet is ever there
            if (!(life->x1 > life->x0 && y >= life->y0 && y < life->y1)) {
                // nor are the words (10.9). What he has just picked up is written high up, and the sheet he took it from is right there: it cut them away, and gave them back, and cut them away
                int from = x0;
                for (int left = 3; from < x1 && left; left--) {
                    int to = x1, next = x1;
                    for (int k = 1; k <= 3; k += 2) {
                        const ad_box *b = &game.hud_box[k];
                        if (b->x1 > b->x0 && y >= b->y0 && y < b->y1 && b->x1 > from && b->x0 < to)
                            to = b->x0, next = b->x1;
                    }
                    if (to > from)
                        memset(plane + y * GW + from, 0, (size_t)(to - from) * 4);
                    from = next;
                }
            }
            if (cuts[y].n < 8)
                cuts[y].s[cuts[y].n][0] = (int16_t)x0, cuts[y].s[cuts[y].n++][1] = (int16_t)x1;
            if (win[y][1] <= win[y][0])   // two markers on one row: both cut out, the flash spares what lies between them too
                win[y][0] = (int16_t)x0, win[y][1] = (int16_t)x1;
            else
                win[y][0] = (int16_t)(x0 < win[y][0] ? x0 : win[y][0]), win[y][1] = (int16_t)(x1 > win[y][1] ? x1 : win[y][1]);
            win_y0 = y < win_y0 ? y : win_y0, win_y1 = y + 1 > win_y1 ? y + 1 : win_y1;
        }
    }
    post_mask(pose, wall);
}
#define DUSK 0xff14110fu   // the monsters' shadow: every second pixel, like a chessboard, so half the wall still shows
// Doom's bar (fr0g_ar_cowl.c), in two halves. It lies low, behind the HUD and the gun, in front of everything else.
// The game leaves its plane empty there, so whoever writes a row only has to fill the gaps with them
static void spot_of(int wall, float X[3]) {   // the middle of whoever is at this wall now
    X[0] = X[1] = X[2] = 0;
    for (int i = 0; i < game.n; i++) {
        const ag_monster *m = &game.m[i];
        if (m->wall != wall || m->summoned || (room.sky && m->spot == 4) || (room.sky && i == game.sky.guard && game.sky.phase != SKY_GUNS) || (room.sky && i == game.sky.roof && game.sky.phase == SKY_GUNS))
            continue;
        for (int k = 0; k < 3; k++)
            X[k] = m->home[k] + room.up[k] * m->tall * .5f;
        // Follow the actual actor on a single-actor post. Only a group needs
        // the shared pivot. A single actor can be 220 mm off the post axis.
        if (m->pack)
            for (int j = 0; j < game.n; j++)
                if (j != i && game.m[j].pack && game.m[j].wall == wall) {
                    X[0] = X[2] = 0;
                    break;
                }
        return;
    }
    for (int k = 0; k < 3; k++)
        X[k] = -.36f * room.up[k] * room.unit;
}
/* the sheets hang where the tracker has found them, not where the room file says: the holes for them go there, and whoever stands between two has that much room */
static void sheets_moved(const ar_share *sh) {
    float at[64][2] = {{0}};
    for (int m = 0; m < room.ntag && m < 64; m++) {
        const float *h = sh->hang[m], c = cosf(h[2]), s = sinf(h[2]);
        float(*X)[3] = room.tag[m];
        if (h[0] == 0 && h[1] == 0)
            continue;
        const float half = hypotf(X[1][0] - X[0][0], X[1][1] - X[0][1]) * .5f;
        static const float S[4][2] = {{-1, 1}, {1, 1}, {1, -1}, {-1, -1}};
        for (int k = 0; k < 4; k++)
            X[k][0] = h[0] + half * (c * S[k][0] - s * S[k][1]), X[k][1] = h[1] + half * (s * S[k][0] + c * S[k][1]);
        at[m][0] = h[0], at[m][1] = 1;
    }
    for (int a = 0; a < room.ntag && a < 64; a++)
        for (int b = a + 1; b < room.ntag && b < 64; b++)
            if (room.tag_wall[a] == room.tag_wall[b] && at[a][1] > 0 && at[b][1] > 0)
                ag_room(&game, room.tag_wall[a], fmaxf(.3f, fabsf(at[a][0] - at[b][0]) * .98f / room.unit - .25f));
}
// Are all the sheets of this wall out of the picture, by where we think we are? 0 = no, 1 = at the side, 2 = over the top or the bottom
static int sheets_out(const ar_se3 *pose, int wall) {
    bool side = false, any = false;
    for (int m = 0; m < room.ntag; m++) {
        if (room.tag_wall[m] != wall)
            continue;
        float c[3] = {0}, u, v;
        for (int k = 0; k < 12; k++)
            c[k % 3] += room.tag[m][k / 3][k % 3] * .25f;
        any = true;
        if (!ar_project(&room.lens, pose, c, &u, &v)) {
            side = true;
            continue;
        }
        if (u >= 0 && u < GX1 - GX0 && v >= 0 && v < GH)
            return 0;
        side |= u < 0 || u >= GX1 - GX0;
    }
    return !any ? 0 : side ? 1 : 2;
}
// A sheet that has just come into view can be read as tilted two ways, and one time in six the first answer was the wrong one: he stood there crooked and then swung round (both quads, 29 Dec).
// Half a second later it is settled. So nobody new is let in before it has held still for that long; after two seconds he comes anyway
enum { SETTLE_US = 500000, SETTLE_MOST = 2000000, SETTLE_AWAY = 400000 };
static bool settling(int wall, uint64_t now, const ar_se3 *p, bool read) {   // read: p is a new one, with the sheet in it
    static struct { uint64_t seen, since, first, at; float R[9]; bool in; } s[AR_TAGS];
    if (wall < 0 || wall >= AR_TAGS)
        return false;
    if (!s[wall].seen || now - s[wall].seen > SETTLE_AWAY)
        s[wall].since = s[wall].first = s[wall].at = now, s[wall].in = false, memcpy(s[wall].R, p->R, sizeof p->R);
    if (!s[wall].in) {
        if (read) {
            float d = 0;
            for (int k = 0; k < 9; k++)
                d += p->R[k] * s[wall].R[k];
            const float turned = acosf(fmaxf(-1, fminf(1, (d - 1) * .5f))), pictures = fmaxf(1, (float)(now - s[wall].at) / 16667);
            if (turned > .0524f * pictures)   // 3 degrees a picture: nobody turns that fast, it has changed its mind
                s[wall].since = now;
            memcpy(s[wall].R, p->R, sizeof p->R), s[wall].at = now;
        }
        s[wall].in = now - s[wall].since >= SETTLE_US || now - s[wall].first >= SETTLE_MOST;
    }
    s[wall].seen = now;
    return !s[wall].in;
}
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
static inline void clear(uint32_t *restrict l, int a, int b) {
    for (int x = a; x < b; x++)
        l[x] = KEY;
}
// What the game has on screen row Y between a and b (even), and KEY where it has nothing: at the back the monsters, but not where a sheet hangs or the quad's own prop guards are; then
// Doom's bar, and what is drawn with big pixels
static void game_row(uint32_t *restrict l, int Y, int a, int b) {
    clear(l, a, b);
    bool any = false;
    for (int i = 0; i < game.ncard; i++)
        if (Y >= game.card[i].y0 && Y < game.card[i].y1)
            cd_row(&game.card[i], Y, l), any = true;
    if (any) {
        for (int k = 0; k < cuts[Y / 2].n; k++)
            clear(l, 2 * cuts[Y / 2].s[k][0], 2 * cuts[Y / 2].s[k][1]);
        for (int k = 0; k < AG_PROPS; k += 2)
            clear(l, 2 * props[Y / 2][k], 2 * props[Y / 2][k + 1]);
    }
    int c0, c1;
    const uint32_t *c;
    for (int side = 0; side < 2; side++)
        if (cowl_at(Y, side, a, b, &c0, &c1, &c))
            for (int x = c0; x < c1; x++)
                l[x] = c[x] ? c[x] : l[x];
    const uint32_t *restrict p = plane + Y / 2 * GW;
    span_t q = {0};
    for (int i = 0; i < n_now; i++)
        if (Y / 2 >= now_b[i].y0 && Y / 2 < now_b[i].y1)
            span_add(&q, now_b[i].x0, now_b[i].x1);
    for (int i = 0; i < q.n; i++) {
        const int e = q.s[i][1] < b / 2 ? q.s[i][1] : b / 2;
        for (int x = q.s[i][0] > a / 2 ? q.s[i][0] : a / 2; x < e; x++) {
            const uint32_t v = p[x];
            l[2 * x] = v ? v : l[2 * x], l[2 * x + 1] = v ? v : l[2 * x + 1];
        }
    }
    if (room.shade)
        for (int x = a; x < b; x++)
            if (l[x] == AD_SHADE) l[x] = (x ^ Y) & 1 ? KEY : DUSK;
}
// The rows of the screen with anything of ours in them, now or a moment ago: each pixel written once, with its final colour
static uint32_t put_rows(int *from, int *to) {
    static uint32_t line[W], mine[W];
    int y0 = was_y0, y1 = was_y1;
    uint32_t px = 0;
    *from = *to = -1;
    for (int i = 0; i < n_now; i++)
        y0 = 2 * now_b[i].y0 < y0 ? 2 * now_b[i].y0 : y0, y1 = 2 * now_b[i].y1 > y1 ? 2 * now_b[i].y1 : y1;
    for (int i = 0; i < game.ncard; i++)
        y0 = game.card[i].y0 < y0 ? game.card[i].y0 : y0, y1 = game.card[i].y1 > y1 ? game.card[i].y1 : y1;
    y0 = y0 < 0 ? 0 : y0, y1 = y1 > H ? H : y1;
    was_y0 = H, was_y1 = 0;
    int same = -1, sa = 0, sb = 0;   // the row that `mine` was made for, if the next one is just like it
    for (int Y = y0; Y < y1; Y++) {
        span_t now = {0};
        bool big = !(cowl_on && Y >= COWL_Y0 + cowl_drop);
        for (int i = 0; i < n_now; i++)
            if (Y / 2 >= now_b[i].y0 && Y / 2 < now_b[i].y1)
                span_add(&now, 2 * now_b[i].x0, 2 * now_b[i].x1);
        for (int i = 0, a, b; i < game.ncard; i++) {
            const cd_card *c = &game.card[i];
            if (cd_span(c, Y, &a, &b))
                span_add(&now, a & ~1, (b + 1) & ~1);
            if (Y + 1 >= c->y0 && Y < c->y1)
                big &= c->pairs && Y >= c->y0 && Y + 1 < c->y1;
        }
        span_t all = now;
        for (int i = 0; i < was[Y].n; i++)
            span_add(&all, was[Y].s[i][0], was[Y].s[i][1]);
        was[Y] = now;
        if (now.n)
            was_y0 = Y < was_y0 ? Y : was_y0, was_y1 = Y + 1;
        if (!all.n || !fb_row[Y])   // pushed off the edge by the screen shift
            continue;
        const int a = all.s[0][0] & ~1, b = (all.s[all.n - 1][1] + 1) & ~1;
        if (!(Y & 1 && same == Y - 1 && a >= sa && b <= sb))
            game_row(mine, Y, a, b), sa = a, sb = b;
        same = big ? Y : -1;
        const uint32_t *l = mine;
        const int t0 = text_x[Y][0] > a ? text_x[Y][0] : a, t1 = text_x[Y][1] < b ? text_x[Y][1] : b;
        if (t1 > t0) {
            const uint32_t *restrict u = under + Y * W;
            memcpy(line + a, mine + a, (size_t)(b - a) * 4);
            for (int x = t0; x < t1; x++)
                line[x] = EMPTY(u[x]) ? line[x] : u[x];
            l = line;
        }
        for (int i = 0; i < all.n; i++)
            memcpy(fb_row[Y] + all.s[i][0], l + all.s[i][0], (size_t)(all.s[i][1] - all.s[i][0]) * 4), px += (uint32_t)(all.s[i][1] - all.s[i][0]);
        *from = *from < 0 ? Y : *from, *to = Y;
    }
    return px;
}
// The same on a layer of its own. Each of its three pictures knows what was drawn in it the last time round; only that and what is there now is touched. Where the HUD has writing
// the glass stays clear: the HUD goes over the game, and it is on the layer below
/* He is hit: red over everything, thin in the middle, thick at the edges. The chip can't lay a see-through red over live video (the FPGA only knows video or not, pixel by pixel), so it is
 * done the way printers do it: single red pixels, more of them the redder. They lie as evenly as they can (blue noise), and somewhere else in every picture, sixty times a second, so
 * the eye sees a haze and no dots. Only a layer of its own makes that possible. The sheets stay clear: the tracker reads them right through it (tried in the virtual room) */
static const uint8_t BLUE[64 * 64] = {
#include "ar/blue64.inc"
};
#define RED 0xffb01008u
static uint8_t haze_x[PW + 16], haze_y[H];
static void haze_row(uint8_t *m, int Y, int gain, uint32_t roll) {   // m: 255 where this row is red
    if (!haze_x[0]) {
        for (int x = 0; x < PW; x++)
            haze_x[x] = (uint8_t)(1 + 76 * (x - PW / 2 + .5f) * (x - PW / 2 + .5f) / (PW / 2 * PW / 2));
        for (int y = 0; y < H; y++)
            haze_y[y] = (uint8_t)(76 * (y - H / 2 + .5f) * (y - H / 2 + .5f) / (H / 2 * H / 2));
    }
    const uint8_t *n = BLUE + ((Y + (roll >> 8 & 63)) & 63) * 64;
    const int ox = (int)(roll & 63);
#ifdef __ARM_NEON
    uint8_t t[64 + 64 + 16];
    memcpy(t, n, 64), memcpy(t + 64, n, 64), memcpy(t + 128, n, 16);
    const uint8x16_t y = vdupq_n_u8(haze_y[Y]), rim = vdupq_n_u8(19), all = vdupq_n_u8(15);
    const uint8x8_t g = vdup_n_u8((uint8_t)gain);
    for (int x = 0; x < PW; x += 16) {
        const uint8x16_t s = vaddq_u8(vqsubq_u8(vaddq_u8(vld1q_u8(haze_x + x), y), rim), all);
        const uint8x16_t k = vcombine_u8(vqshrn_n_u16(vmull_u8(vget_low_u8(s), g), 7), vqshrn_n_u16(vmull_u8(vget_high_u8(s), g), 7));
        vst1q_u8(m + x, vcltq_u8(vld1q_u8(t + ((x + ox) & 63)), k));
    }
#else
    for (int x = 0; x < PW; x++) {
        const int s = haze_x[x] + haze_y[Y], k = ((s > 19 ? s - 19 : 0) + 15) * gain >> 7;
        m[x] = n[(x + ox) & 63] < (k > 255 ? 255 : k) ? 255 : 0;
    }
#endif
}
static bool glass_on;
static uint64_t glass_at;   // when it was last drawn
static struct { bool any, hide; int y0, y1, shift; const uint32_t *code; } flip;   // put together, and waiting for its moment
static void big_row(uint32_t *restrict out, int Y, const span_t *all) {   // all: what to write, in screen pixels, even ones
    const uint32_t *restrict p = plane + Y / 2 * GW;
    span_t q = {0};
    for (int i = 0; i < n_now; i++)
        if (Y / 2 >= now_b[i].y0 && Y / 2 < now_b[i].y1)
            span_add(&q, now_b[i].x0, now_b[i].x1);
    for (int i = 0; i < all->n; i++) {
        int x = all->s[i][0] / 2;
        const int end = (all->s[i][1] + 1) / 2;
        for (int k = 0; k < q.n && x < end; k++) {
            int f = q.s[k][0] > x ? q.s[k][0] : x, e = q.s[k][1] < end ? q.s[k][1] : end;
            if (e <= f)
                continue;
            if (f > x)
                memset(out + 2 * x, 0, (size_t)(f - x) * 8);
            x = f;
#ifdef __ARM_NEON
            const uint32x4_t solid = vdupq_n_u32(0xff000000u), none = vdupq_n_u32(0);
            for (; x + 8 <= e; x += 8) {
                const uint32x4_t v = vld1q_u32(p + x), w = vld1q_u32(p + x + 4);
                const uint32x4_t a = vorrq_u32(v, vbicq_u32(solid, vceqq_u32(v, none))), b = vorrq_u32(w, vbicq_u32(solid, vceqq_u32(w, none)));
                const uint32x4x2_t c = vzipq_u32(a, a), d = vzipq_u32(b, b);
                vst1q_u32(out + 2 * x, c.val[0]), vst1q_u32(out + 2 * x + 4, c.val[1]), vst1q_u32(out + 2 * x + 8, d.val[0]), vst1q_u32(out + 2 * x + 12, d.val[1]);
            }
#endif
            for (; x < e; x++)
                out[2 * x] = out[2 * x + 1] = p[x] ? p[x] | 0xff000000u : 0;
        }
        if (end > x)
            memset(out + 2 * x, 0, (size_t)(end - x) * 8);
    }
}
static uint32_t put_glass(const uint32_t *code) {
    static uint32_t line[W];
    static span_t been[3][H];
    static int been_y[3][2] = {{H, 0}, {H, 0}, {H, 0}};
    glass_at = ar_now_us();
    const int k = glass_back();
    int y0 = been_y[k][0], y1 = been_y[k][1], from = -1, to = -1, n0 = H, n1 = 0, shift = 0;
    uint32_t px = 0;
    const bool there = fr0g_hud_in_view();
    const int bar = cowl_on ? COWL_Y0 + cowl_drop : H, red = there && game.gun ? ag_hurt(&game, (uint32_t)(ar_now_us() / 1000)) : 0;
    static uint32_t roll;
    if (red)
        roll = roll * 1103515245u + 12345u;
    if (there) {
        for (int i = 0; i < n_now; i++)
            y0 = 2 * now_b[i].y0 < y0 ? 2 * now_b[i].y0 : y0, y1 = 2 * now_b[i].y1 > y1 ? 2 * now_b[i].y1 : y1;
        for (int i = 0; i < game.ncard; i++)
            y0 = game.card[i].y0 < y0 ? game.card[i].y0 : y0, y1 = game.card[i].y1 > y1 ? game.card[i].y1 : y1;
        if (bar < H)
            y0 = bar < y0 ? bar : y0, y1 = H;
        if (red)
            y0 = 0, y1 = H;
    }
    y0 = y0 < 0 ? 0 : y0, y1 = y1 > H ? H : y1;
    int same = -1, sa = 0, sb = 0;
    for (int Y = y0; Y < y1; Y++) {
        span_t now = {0};
        bool big = Y < bar, sharp = false;
        for (int i = 0; i < n_now && there; i++)
            if (Y / 2 >= now_b[i].y0 && Y / 2 < now_b[i].y1)
                span_add(&now, 2 * now_b[i].x0, 2 * now_b[i].x1);
        for (int i = 0, a, b; i < game.ncard && there; i++) {
            const cd_card *c = &game.card[i];
            if (cd_span(c, Y, &a, &b))
                span_add(&now, a & ~1, (b + 1) & ~1), sharp = true;
            if (Y + 1 >= c->y0 && Y < c->y1)
                big &= c->pairs && Y >= c->y0 && Y + 1 < c->y1;
        }
        if (Y >= bar && there && Y - bar < COWL_H)
            for (int side = 0; side < 2; side++) {
                const int a = cowl_x[Y - bar][side][0], b = cowl_x[Y - bar][side][1];
                if (b > a)
                    span_add(&now, a & ~1, (b + 1) & ~1);
            }
        if (red)
            now.n = 1, now.s[0][0] = PX, now.s[0][1] = PX + PW;
        for (int i = 0; i < now.n; i++) {   // nothing of ours is ever beside the picture
            now.s[i][0] = now.s[i][0] < PX ? PX : now.s[i][0], now.s[i][1] = now.s[i][1] > PX + PW ? PX + PW : now.s[i][1];
            if (now.s[i][1] <= now.s[i][0])
                now.s[i][0] = now.s[i][1] = PX;
        }
        span_t all = now;
        for (int i = 0; i < been[k][Y].n; i++)
            span_add(&all, been[k][Y].s[i][0], been[k][Y].s[i][1]);
        been[k][Y] = now;
        if (now.n)
            n0 = Y < n0 ? Y : n0, n1 = Y + 1;
        if (!all.n)
            continue;
        uint32_t *out = glass_row(Y) - PX;
        const int a = all.s[0][0] & ~1, b = (all.s[all.n - 1][1] + 1) & ~1;
        from = from < 0 ? Y : from, to = Y;
        if (!now.n) {
            memset(out + a, 0, (size_t)(b - a) * 4);
            continue;
        }
        if (!sharp && Y < bar && !room.shade) {   // nothing here but big pixels: straight from where they were drawn
            big_row(out, Y, &all), same = -1;
        } else {
            if (!(Y & 1 && same == Y - 1 && a >= sa && b <= sb))
                game_row(line, Y, a, b), sa = a, sb = b;
            same = big ? Y : -1;
            for (int i = 0; i < all.n; i++)
                for (int x = all.s[i][0]; x < all.s[i][1]; x++)
                    out[x] = line[x] == KEY ? 0 : line[x] | 0xff000000u;
        }
        if (red) {
            uint8_t m[PW + 16];
            haze_row(m, Y, red, roll >> 8);
            for (int i = 0; i < cuts[Y / 2].n; i++) {
                const int c0 = 2 * cuts[Y / 2].s[i][0] - PX, c1 = 2 * cuts[Y / 2].s[i][1] - PX, e0 = c0 < 0 ? 0 : c0, e1 = c1 > PW ? PW : c1;
                if (e1 > e0)
                    memset(m + e0, 0, (size_t)(e1 - e0));
            }
#ifdef __ARM_NEON
            const uint32x4_t ink = vdupq_n_u32(RED);
            uint32_t *o = out + PX;
            for (int x = 0; x < PW; x += 8) {
                const int16x8_t w = vmovl_s8(vreinterpret_s8_u8(vld1_u8(m + x)));
                vst1q_u32(o + x, vbslq_u32(vreinterpretq_u32_s32(vmovl_s16(vget_low_s16(w))), ink, vld1q_u32(o + x)));
                vst1q_u32(o + x + 4, vbslq_u32(vreinterpretq_u32_s32(vmovl_s16(vget_high_s16(w))), ink, vld1q_u32(o + x + 4)));
            }
#else
            for (int x = 0; x < PW; x++)
                out[PX + x] = m[x] ? RED : out[PX + x];
#endif
        }
        const int t0 = text_x[Y][0] > a ? text_x[Y][0] : a, t1 = text_x[Y][1] < b ? text_x[Y][1] : b;
        for (int w = t0 >> 5; w << 5 < t1; w++)
            for (uint32_t m = text_m[Y][w]; m;) {
                const int s = __builtin_ctz(m), r = ~(m >> s) ? __builtin_ctz(~(m >> s)) : 32;
                memset(out + (w << 5) + s, 0, (size_t)r * 4);
                m = s + r >= 32 ? 0 : m & ~0u << (s + r);
            }
        for (int i = 0; i < all.n; i++)
            px += (uint32_t)(all.s[i][1] - all.s[i][0]);
    }
    been_y[k][0] = n0, been_y[k][1] = n1;
    flip.any = true, flip.y0 = from < 0 ? 0 : from, flip.y1 = to + 1, flip.code = code, flip.shift = 0;
    flip.hide = n1 <= n0 && !code;   // nothing to show: the layer goes, and with it the work of laying it over
    if (fb_row[H / 2])
        shift = (int)((fb_row[H / 2] - (uint32_t *)fbdev.fb_mem) % W);   // the HUD's picture is moved about a little against burning in, and the game with it
    flip.shift = shift > W / 2 ? shift - W : shift;
    return px;
}
// The picture is ready: at that moment (0 = now) it goes to the chip, which shows it from its next refresh on. Up to 11.2 the waiting came first and then the putting together, 4 to 5 ms of it in
// a fight, now and then 20: one picture in thirty came too late, and the monster stood still for one
static void glass_flip(uint64_t at) {
    if (!flip.any)
        return;
    flip.any = false;
    for (uint64_t t = ar_now_us(); t < at && at - t < 20000; t = ar_now_us())
        if (at - t > 250)
            usleep((useconds_t)(at - t - 200));
    if ((!flip.hide || flip.y1 > flip.y0) && !glass_show(flip.y0, flip.y1, flip.shift, AR_CODE_X, AR_CODE_Y, flip.code))
        glass_on = false, glass_hide(), fr0g_note(AR_DIR "/show.txt", "the display layer was refused: back to the HUD's picture\n");
    else if (flip.hide)
        glass_hide();
}
static uint32_t put_cowl(cowl_box r) {   // a piece of the screen again, whole: HUD, game, panels, video
    static uint32_t row[W];
    uint32_t px = 0;
    r.x0 = (r.x0 < PX ? PX : r.x0) & ~1, r.x1 = ((r.x1 > PX + PW ? PX + PW : r.x1) + 1) & ~1, r.y0 = r.y0 < 0 ? 0 : r.y0, r.y1 = r.y1 > H ? H : r.y1;
    if (r.x1 <= r.x0)
        return 0;
    for (int Y = r.y0; Y < r.y1; Y++) {
        if (!fb_row[Y])
            continue;
        const uint32_t *restrict u = under + Y * W;
        game_row(row, Y, r.x0, r.x1);
        for (int x = text_x[Y][0] > r.x0 ? text_x[Y][0] : r.x0; x < text_x[Y][1] && x < r.x1; x++)
            row[x] = EMPTY(u[x]) ? row[x] : u[x];
        memcpy(fb_row[Y] + r.x0, row + r.x0, (size_t)(r.x1 - r.x0) * 4);
        px += (uint32_t)(r.x1 - r.x0);
    }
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
bool fr0g_ar_off(void) { return on && doom_off; }
bool fr0g_ar_fighting(void) { return ago(fight_at) < 3500; }
bool fr0g_ar_aiming(void) {
    static uint32_t last;   // only the HUD's thread asks
    const uint32_t t = (uint32_t)(ar_now_us() / 1000);
    if (on && game.gun && !no_game && !game.down && (game.lift > 0 || game.shown > 0))
        last = t ? t : 1;
    return last && t - last < 400;
}
void fr0g_ar_lock(void) {
    if (on)
        pthread_mutex_lock(&mx);
}
// The HUD hands over x0..x1 of one row. Only that stretch is looked at: a thin frame down the side of the picture used to drag the whole row
// through memory, 1 500 rows for every HUD picture. False = nothing of ours there, copy it as it is
static void text_bits(int y, const uint32_t *hud, int p0, int p1, int a, int b) {   // p0..p1: what there is to know afresh; a..b: all the HUD in it
    uint16_t *m = (uint16_t *)text_m[y];
    for (int x = p0; x < p1;) {
        if (!(x & 15) && x + 16 <= p1) {
            uint32_t v = 0;
            if (x < b && x + 16 > a) {
#ifdef __ARM_NEON
                const uint32x4_t no = vdupq_n_u32(KEY & 0xffffffu), rgb = vdupq_n_u32(0xffffffu);
#define IS(q) vmovn_u32(vceqq_u32(vandq_u32(vld1q_u32(q), rgb), no))
                static const uint8_t bit[8] = {1, 2, 4, 8, 16, 32, 64, 128};
                const uint8x8_t w = vld1_u8(bit), l = vbic_u8(w, vmovn_u16(vcombine_u16(IS(hud + x), IS(hud + x + 4)))), h = vbic_u8(w, vmovn_u16(vcombine_u16(IS(hud + x + 8), IS(hud + x + 12))));
                uint8x8_t t = vpadd_u8(l, h);
                t = vpadd_u8(t, t), t = vpadd_u8(t, t);
                v = vget_lane_u16(vreinterpret_u16_u8(t), 0);
#else
                for (int k = 0; k < 16; k++)
                    v |= (uint32_t)!EMPTY(hud[x + k]) << k;
#endif
            }
            m[x >> 4] = (uint16_t)v, x += 16;
        } else {
            m[x >> 4] = (uint16_t)((m[x >> 4] & ~(1u << (x & 15))) | (uint32_t)!EMPTY(hud[x]) << (x & 15)), x++;
        }
    }
}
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
    // most rows are empty from end to end, and this was a sixth of all the main program did: sixteen at a time
#ifdef __ARM_NEON
    const uint32x4_t no = vdupq_n_u32(KEY & 0xffffffu), rgb = vdupq_n_u32(0xffffffu);
#define BLANK16(q) (~vget_lane_u64(vreinterpret_u64_u16(vand_u16(vand_u16(vmovn_u32(vceqq_u32(vandq_u32(vld1q_u32(q), rgb), no)), vmovn_u32(vceqq_u32(vandq_u32(vld1q_u32((q) + 4), rgb), no))), \
                                                              vand_u16(vmovn_u32(vceqq_u32(vandq_u32(vld1q_u32((q) + 8), rgb), no)), vmovn_u32(vceqq_u32(vandq_u32(vld1q_u32((q) + 12), rgb), no))))), 0) == 0)
    while (a + 16 <= b && BLANK16(hud + a))
        a += 16;
    while (b - 16 >= a && BLANK16(hud + b - 16))
        b -= 16;
#endif
    while (a < b && EMPTY(hud[a]))
        a++;
    while (b > a && EMPTY(hud[b - 1]))
        b--;
    text_bits(y, hud, p0, p1, a, b);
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
    if (glass_on)
        return false;
    bool ours = false;
    for (int i = 0; i < was[y].n; i++)
        ours |= was[y].s[i][0] < p1 && was[y].s[i][1] > p0;
    int c0, c1;
    const uint32_t *c;
    for (int side = 0; side < 2 && !ours; side++)
        ours = cowl_at(y, side, p0, p1, &c0, &c1, &c);
    if (!ours)
        return false;
    static uint32_t line[W], mine[W];
    memcpy(line + x0, hud + x0, (size_t)(x1 - x0) * 4);
    game_row(mine, y, p0 & ~1, (p1 + 1) & ~1);
    for (int x = p0; x < p1; x++)
        line[x] = EMPTY(line[x]) ? mine[x] : line[x];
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
                    plane[(y + j) * GW + x + i] = c, plane[(y + j + 1) * GW + x + i + 1] = plane[(y + j + 1) * GW + x + i + 1] ? plane[(y + j + 1) * GW + x + i + 1] : 0xff101810;
    return (ad_box){x0, y, x + 1, y + 7 * k + 1};
}
static void sync_rows(int y0, int y1);
static void tally_frame(uint32_t ms, bool pull) {   // instead of the game. It has got off the screen already
    at_sound s;
    want = true;
    pthread_mutex_lock(&mx);
    want = false;
    if (tally_up)
        at_show(&st, level, next_level, ms), tally_up = false;
    const ad_box all = {TX, TY, TX + AT_W, TY + AT_H};
    if (!fr0g_hud_in_view())
        at_leave(ms, true);
    if (at_step(ms, pull, plane + TY * GW + TX, GW, &s) && video) {
        now_b[0] = all, n_now = at_up(), game.ncard = 0;
        int from, to;
        if (glass_on)
            put_glass(NULL);
        else {
            put_rows(&from, &to);
            if (from >= 0)
                sync_rows(from, to + 1);
        }
    }
    n_old = 0;
    pthread_mutex_unlock(&mx);
    glass_flip(0);
    if (s == ATS_TICK)
        fr0g_ar_snd_play(ARS_GAT, 0, 130);
    else if (s == ATS_BANG)
        fr0g_ar_snd_play(ARS_BLAST, 0, 200);
    else if (s == ATS_NEXT)
        fr0g_ar_snd_play(ARS_RACK, 0, 190);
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
// what was chosen in the start menu
static void menu_choices(void) {
    static uint32_t seen;
    static const int KILLS[4] = {0, 5, 10, 20};
    uint8_t v[MN_ROWS];
    const uint32_t n = fr0g_menu_get(v);
    if (n == seen || fl_state == FL_UP)
        return;
    seen = n, doom_off = v[MN_MODE] != MODE_DOOM;
    const ag_options_t o = {.god = v[MN_GOD], .guns = v[MN_GUNS], .ammo = v[MN_AMMO], .trigger = v[MN_AUTO], .need = v[MN_BOSS] == BOSS_10 ? room.boss_kills : KILLS[v[MN_BOSS] & 3], .skill = v[MN_SKILL]};
    if (room.sky)
        ag_options(&game, &o);
    fr0g_ar_snd_volume(v[MN_MUSIC] && !doom_off ? room.music : 0);
    fr0g_note(AR_DIR "/show.txt", "menu: mode %d, Doom %s, skill %d, boss after %d kills%s%s%s%s, music %s\n", v[MN_MODE], doom_off ? "off" : "on", o.skill, o.need, o.god ? ", IDDQD" : "", o.guns ? ", IDKFA" : "", o.ammo ? ", endless ammo" : "", o.trigger ? ", auto shoot" : "", v[MN_MUSIC] ? "on" : "off");
}
static void props_make(void);
// Every quad has a lens and prop guards of its own. The goggles know who is flying by the name that comes with the telemetry; the recorder, which reads the sheets, does not: tell it
static void who_flies(ar_share *sh, bool first) {
    static uint32_t analog, off, race;
    const uint32_t racing = fr0g_racing(), idle = no_game && !racing;
    if (!first && quad && !strncmp(sh->quad, D.name, sizeof sh->quad - 1) && analog == D.analog && off == idle && race == racing)
        return;
    analog = D.analog, off = idle, race = racing;
    if (first || !quad || strncmp(sh->quad, D.name, sizeof sh->quad - 1)) {
        snprintf(sh->quad, sizeof sh->quad, "%s", D.name);
        quad = ar_room_quad(&room, sh->quad);
        game.lens = room.lens;
        props_make();
        game.prop = quad->nfront ? (const int16_t(*)[AG_PROPS])props : NULL;
        fr0g_note(AR_DIR "/show.txt", "quad %s: %s lens, %d prop guards\n", sh->quad[0] ? sh->quad : "?", quad->name[0] && quad->has_lens ? "its own" : "the usual", quad->nfront);
    }
    sh->analog = analog, sh->off = off, sh->race = race;
    __sync_synchronize();
    sh->quad_seq++;
}
// Before the first flight: he likes to start on the chainsaw, and that is the wheel's first place (asked for on 29 Dec). It stays up until the wheel is there, or he takes off
static ad_box wheel_first(const ad_plane *p, uint32_t ms) {
    static bool asked, done;
    static uint32_t since;   // it is there: say so, for a moment
    if (done || !room.wheel || no_game || fl_state != FL_BEFORE || !fr0g_hud_in_view() || fr0g_rs_age() > 1000)
        return (ad_box){0, 0, 0, 0};
    const bool left = fr0g_radio_ch[room.weapon_ch - 1] < -.85f;
    if (left && !since)
        since = ms ? ms : 1;
    if (since) {
        if (!asked || ms - since > 1800) {
            done = true;
            return (ad_box){0, 0, 0, 0};
        }
        return ag_notice(p, "CHAINSAW READY", "");
    }
    asked = true;
    return ag_notice(p, "SCROLL WHEEL ALL THE WAY LEFT", "FOR THE CHAINSAW");
}
// How busy both cores are, all programs together, and which of our own threads take the most: that is how 11.0 found one that did nothing at all, on a whole core
static void fr0g_busy(void) {
    static unsigned long long was[8];
    unsigned long long now[8] = {0}, all = 0;
    const char *vox = ag_vox_said();
    if (vox)
        fr0g_note(AR_DIR "/show.txt", "%s\n", vox);
    FILE *f = fopen("/proc/stat", "r");
    if (!f)
        return;
    const int n = fscanf(f, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", now, now + 1, now + 2, now + 3, now + 4, now + 5, now + 6, now + 7);
    fclose(f);
    if (n < 7)
        return;
    for (int i = 0; i < 8; i++)
        all += now[i] - was[i];
    if (was[0] && all)
        fr0g_cpu_pct = 100 - (int)((now[3] - was[3] + now[4] - was[4]) * 100 / all);
    if (was[0] && all)
        fr0g_note(AR_DIR "/show.txt", "processor: programs %d%%, system %d%%, idle %d%% of both cores\n", (int)((now[0] - was[0] + now[1] - was[1]) * 100 / all),
                  (int)((now[2] - was[2] + now[5] - was[5] + now[6] - was[6]) * 100 / all), (int)((now[3] - was[3] + now[4] - was[4]) * 100 / all));
    memcpy(was, now, sizeof was);
}
static void *show_proc(void *arg) {
    (void)arg;
    ar_share *sh = ar_share_open();
    if (!sh)
        return NULL;
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), -6);   // ahead of the menus and the HUD, behind the camera
    const ad_plane p = {plane, GW, {GX0, 0, GX1, GH}};
    uint32_t part_px = 0;
    uint32_t seen = 0, n = 0, late = 0, wmax = 0, shown_n = 0, box_n = 0;
    ad_box guns[14] = {{0, 0, 0, 0}};
    uint32_t gi = 0, ticked = 0, behind = 0, took = 3000, on_time = 0;
    uint32_t serial = 0, tick_of[16] = {0}, code_was = 99, codes = 0, held = 0, all_codes = 0, all_held = 0, moved = 0;   // the drawings' numbers
    int wait_us = room.wait_us, early = 0, tried[2] = {0};
    float score[2] = {0};   // 0 = not tried
    uint32_t sum_d = 0;
    uint64_t t_prof = 0;
    glass_on = room.glass && glass_open();
    fr0g_note(AR_DIR "/show.txt", "the game is on %s\n", glass_on ? "a display layer of its own" : "the HUD's picture");
    const bool beam = glass_on && room.beam && beam_open();   // 11.4: the display chip says which row it is at
    fr0g_note(AR_DIR "/show.txt", "drawing in step with the %s\n", beam ? "screen" : "camera");
    uint64_t aim = 0, aim_of[16] = {0};   // the start of the screen's picture that is being drawn for
    uint32_t period = 16667, late_n = 0, seen_n = 0;
    int32_t behind_us = 0, least = INT32_MAX;   // from that start to the first camera picture with it in
    float delay = 2.4f;   // pictures from the camera to the screen and back, as measured
    int steady_wall = -1, pull_from = 0;
    uint32_t live_n = sh->frames;
    uint64_t last_tag=0;
    float wheel_min=2,wheel_max=-2;
    uint64_t cpu0 = cpu_us();
    uint64_t part[4] = {0}, wsum = 0, t_log = ar_now_us(), t_draw = 0, t_live = 0;
    who_flies(sh, true);
    while (on) {
        who_flies(sh, false);
        const uint32_t q = sh->seq;
        const uint64_t now = ar_now_us();
        if (glass_shown() && now > glass_at + 150000)   // the menu, another source, or he has switched the game off
            glass_hide();
        // One drawing for every picture of the camera, and it goes to the screen the same time after that picture, to a fraction of a millisecond. The
        // screen's refresh runs by a clock of its own: a copy that comes now early, now late falls now before it and now behind, and then the monster
        // stands still for a picture and jumps (one picture in ten, hdz_0342 and 0343). So: start just early enough to be done in time, with the
        // newest reading there is by then, whether the tracker has got to this picture or not
        const uint32_t tick = sh->tick, since = (uint32_t)now - tick, start = (uint32_t)wait_us > took + 4300 ? (uint32_t)wait_us - took - 300 : 4000;
        const bool clock = since < 100000;
        bool due = clock ? tick != ticked && since >= start : now - t_draw >= 20000;   // no camera: carry on alone
        // 11.4: better still, one drawing for every picture of the SCREEN, begun just early enough to be ready when that starts. The newest reading, the least waiting, and nothing falls on the refresh
        static uint64_t drawn_for;
        uint64_t next;
        const bool step = beam && beam_next(&next, &period) && clock;
        if (step) {
            aim = next;
            if (aim < drawn_for + period / 2)
                aim += period;   // that one has been drawn
            due = now + took + 1500 >= aim;
        }
        // A stopped recorder can leave the sequence odd. Still run the HUD timeout.
        const bool stalled = room.sky && (q & 1) && now - t_live >= 700000;
        if (((q & 1) && !stalled) || ((stalled || q == seen) && !due)) {
            usleep(500);
            continue;
        }
        __sync_synchronize();
        ar_motion m = {0}, m2 = {0};
        if (!stalled) m=sh->motion;
        const int wall2 = !stalled && sh->sok ? (int)sh->swall : -1;
        if (wall2 >= 0) m2 = sh->side;
        const unsigned tag_count = stalled ? 0 : sh->tags, track_time = stalled ? 0 : sh->track_us;
        const bool v = !stalled && sh->valid, detected = tag_count > 0;
        const int primary_id = stalled ? -1 : (int)sh->rid, second_id = wall2 >= 0 ? sh->rsid : -1;
        const int wall = stalled ? -1 : sh->wall;
        const bool fresh_pic = !stalled && (uint32_t)now - sh->pic < 150000;   // a reading that has been lying there is no place to time from
        __sync_synchronize();
        if (sh->seq != q)
            continue;
        const bool news = q != seen;
        seen = q;
        if (fr0g_racing()) {   // 11.4: the clock. Only from pictures the sheets were really read in
            const float per = room.unit > 0 ? 1 / room.unit : 1;
            const ar_motion *g[2] = {&m, &m2};
            const int id[2] = {v ? primary_id : -1, second_id};
            for (int i = 0; i < 2 && news && fresh_pic; i++) {
                const ar_se3 *e = &g[i]->p;
                if (id[i] < 0 || now < g[i]->t || now - g[i]->t > 150000)
                    continue;
                const bool read = i || detected;
                fr0g_race_aim(id[i], e, g[i]->t, read, &room.lens, room.unit > 0 ? room.unit : 1);
                if (!read)
                    continue;
                float c[3];
                for (int k = 0; k < 3; k++)
                    c[k] = -(e->R[k] * e->t[0] + e->R[3 + k] * e->t[1] + e->R[6 + k] * e->t[2]) * per;
                fr0g_race_look(id[i], c, g[i]->t);
            }
            fr0g_race_step(now, D.flags & 1, D.name);
        }
        static uint64_t read_at;   // when a sheet of this wall was last really read, and not only guessed at
        static int read_wall = -1;
        static bool new_read, new_side;
        if (news && detected && (wall != read_wall || now - read_at > 3000000)) {   // for the log: found one
            int id = primary_id;
            for (int i = 0; i < room.ntag && !fr0g_racing(); i++)
                if (room.tag_wall[i] == wall) {
                    id = room.tag_id[i];
                    break;
                }
            fr0g_sheet_id = id, fr0g_sheet_us = (int)track_time;
            __sync_synchronize();
            fr0g_sheet_n++;
        }
        if (news && detected)
            read_wall = wall, read_at = now, new_read = true;
        new_side |= news && wall2 >= 0;
        if (news && v)
            trace_put(&m, (uint32_t)now, wall, (int)tag_count, fr0g_rs_age());
        ar_se3 pose;
        lights_step((uint32_t)(now / 1000));
        const bool fresh=v && now-m.t<90000 && !no_game;
        const bool active=!room.sky || ag_visible(&last_tag,now,news && detected && fresh);
        bool ok = fresh && active;   // stale: hide everything. Police lights: no monsters at all
        static ar_steady follow[2];   // follow the spot where a wall's monster stands: the wall that counts, and the other one in view
        static int follow_wall[2] = {-1, -1};
        static uint32_t hung;
        if (news && sh->hung != hung)
            hung = sh->hung, sheets_moved(sh);
        if (follow_wall[0] != wall && follow_wall[1] == wall) {   // they have changed places: each goes on where it was
            const ar_steady t = follow[0];
            follow[0] = follow[1], follow[1] = t, follow_wall[1] = follow_wall[0], follow_wall[0] = wall, steady_wall = wall;
        }
#define steady follow[0]
        const uint64_t lead = (uint64_t)room.lead_us;
        if (ok) {
            float X[3];
            spot_of(wall, X);
            if (steady_wall != wall)
                steady.on = false, steady_wall = follow_wall[0] = wall;
            if (news)
                ar_steady_step(&steady, &m.p, m.t, X);
        } else
            steady.on = false;
        if (wall2 >= 0 && wall2 != wall && !no_game) {
            float X[3];
            spot_of(wall2, X);
            if (follow_wall[1] != wall2)
                follow[1].on = false, follow_wall[1] = wall2;
            if (news)
                ar_steady_step(&follow[1], &m2.p, m2.t, X);
        } else if (wall2 != wall)
            follow[1].on = false;
        if (!due)
            continue;   // the tracker was late, that picture has been drawn already: it only counts for the next one
        ticked = tick, t_draw = now;
        if (step)
            drawn_for = aim;
        // The recorder may switch to the sentinel 99 at any instant.
        const uint32_t code = sh->code;
        if (clock && code < 16 && tick_of[code]) {
            const uint32_t d = (tick - tick_of[code] + 8333) / 16667;
            if (d > 0 && d < 8) {
                delay += ((float)d - delay) * .12f;
                codes++, all_codes++, sum_d += d;
                if (step && code != code_was && aim_of[code]) {
                    const int32_t e = (int32_t)(tick - (uint32_t)aim_of[code]);
                    if (e > -20000 && e < 80000)
                        least = e < least ? e : least, seen_n++;
                    // the camera's clock and the screen's slip past each other now and then: from one picture to the next it is seen a whole one sooner or later
                    static int other_n;
                    other_n = behind_us && (e < behind_us - 5000 || e > behind_us + 12000) ? other_n + 1 : 0;
                    if (other_n >= 3)
                        behind_us = e, least = INT32_MAX, seen_n = other_n = 0;
                    if (seen_n >= 240 || (!behind_us && seen_n >= 60))
                        behind_us = least ? least : 1, least = INT32_MAX, seen_n = 0;
                }
                if (code == code_was)
                    held++, all_held++;
            }
            code_was = code;
            if (codes >= 120) {   // two moments to choose from, 2.8 ms apart. When drawings get lost, the copy falls right on the screen's refresh; and one of the two may be seen a picture sooner
                const int other = !early;
                score[early] = (float)sum_d / (float)codes + 10 * (float)held / (float)codes, tried[other]++;
                const bool poor = held >= 5 || score[early] > 2.5f, stale = !score[other] || tried[other] > 12;
                if (!step && poor && (stale || score[other] + .3f < score[early]))
                    early = other, tried[early] = 0, moved++, wait_us = room.wait_us - (early ? 2800 : 0);
                codes = held = sum_d = 0;
            }
        }
        int pics = delay < 2 ? 2 : (int)(delay + .5f);   // so many pictures from now
        if (step && behind_us) {   // known for this very drawing: the first camera picture that can have it in
            const int32_t to = (int32_t)((uint32_t)aim - tick) + behind_us - 700;   // a little early or late is the same picture
            pics = to <= 0 ? 0 : (to + 16666) / 16667;
            pics = pics < 1 ? 1 : pics > 4 ? 4 : pics;
        }
        if (ok) {
            const int old = clock ? (int)((tick - (uint32_t)m.t + 8333) / 16667) : 0;   // pictures since the one this was read from
            behind += old > 0;
            if (!ar_steady_next(&steady, old + pics, &pose))
                ar_motion_at(&m, now + lead, &pose);
        }
        // 10.9: once its sheet has left the picture a place is only guessed from the scenery, for up to a second and a half, and what stood there hung on at the edge. Out at the side: gone at
        // once. Out over the top or the bottom he may be flying right at it to pick something up: a little longer
        bool left = false;
        if (ok) {
            if (read_wall != wall)
                read_wall = wall, read_at = now;
            const int out = now - read_at > 100000 ? sheets_out(&pose, wall) : 0;
            left = out == 1 || (out == 2 && now - read_at > 600000);
            if (left)
                ok = false;
        }
        {
            const int old = clock ? (int)((tick - (uint32_t)m2.t + 8333) / 16667) : 0;
            game.side_on = room.sky && ok && wall2 >= 0 && wall2 != wall && follow[1].on && now - m2.t < 90000 && ar_steady_next(&follow[1], old + pics, &game.spose);
            game.swall = wall2;
            if (game.side_on && now - m2.t < 90000 && sheets_out(&game.spose, wall2) == 1)
                game.side_on = false;
        }
        game.hold = ok && settling(wall, now, &m.p, new_read), game.hold_side = game.side_on && settling(wall2, now, &m2.p, new_side);
        new_read = new_side = false;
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
        if (left)
            gone_at = 0;   // nothing thins out there: it isn't there any more
        game.ghost = gone_at && now - gone_at < 200000;
        if (game.ghost) {
            const uint64_t t = now + 23000, end = gone_at + 23000 + 50000;   // carried on a little, then left standing
            if (!ar_steady_at(&gone, t < end ? t : end, &game.gpose))
                game.ghost = false;
        }
        game.flat = room.flat;
        const bool was_playing=game.gun;
        const bool ready=room.gun && !no_game && t_live && now-t_live<700000;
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
                // Single-switch OSD users can still step with a double tap.
                if(ready && pull.from && !pull.has_dial) {
                    ag_select(&game,pull.weapon);
                }
            } else if (pull.from) ag_select(&game, pull.weapon);
            trig = pull.fire;
            pull_from = pull.from ? pull.from : pull_from;
        }
        static bool pulled;
        const bool pull_now = trig && !pulled;
        pulled = trig;
        flight_step(game_ms);
        menu_choices();
        game.gun=ready && !tally_up && !at_up() && active;
        trig &= active && !no_game;
        if(!active) game.want=false, game.charge_at=0;
        if (at_up() || (tally_up && !n_now && !game.ncard && was_y1 <= was_y0 && cowl_drop >= COWL_H)) {
            if (ready)
                fr0g_ar_snd_ready();
            fr0g_ar_snd_live(true);
            tally_frame(game_ms, pull_now);
            memset(sh->box, 0, sizeof sh->box);
            continue;
        }
        const uint64_t c0 = ar_now_us();
        want = true;
        pthread_mutex_lock(&mx);
        want = false;
        const uint64_t cl = ar_now_us();
        for (int i = 0; i < n_now; i++)
            ad_wipe(&p, old_b[i] = now_b[i]);
        n_old = n_now, n_now = 0;
        const int drop_was = cowl_prep();
        if(room.sky && !game.gun) {
            ag_hide(&game);
            fight_at=ev_shot=ev_kill=ev_got=ev_hurt=ev_light=0;
            ev_gun=false;
        } else ag_frame(&game, (uint32_t)(now / 1000), ok ? &pose : NULL, trig, GW / 2, AR_AIM_Y(GH), &p);
        window(ok ? &pose : game.ghost ? &game.gpose : NULL, ok ? wall : game.gwall, false);
        if (game.side_on)
            window(&game.spose, game.swall, true);
        cowl_box cb[COWL_PARTS + 2];
        const int ncb = cowl_done((uint32_t)(now / 1000), drop_was, cb);
        const uint64_t at = now - since + (uint64_t)wait_us;
        if (clock && !glass_on) {
            uint64_t t = ar_now_us();
            const uint32_t d = (uint32_t)(t - now);
            took = d > took ? (took + d) / 2 : took - (took - d) / 16;
            took = took > 8000 ? 8000 : took;
            on_time += t <= at + 300;
            for (; t < at; t = ar_now_us())
                if (at - t > 250)
                    usleep((useconds_t)(at - t - 200));
        }
        const uint64_t c1 = ar_now_us();
        uint64_t c2 = c1, c3 = c1;
        for (int i = 0; i < game.nbox; i++)
            now_b[n_now++] = game.box[i];
        if (ready)
            fr0g_ar_snd_ready();
        fr0g_ar_snd_live(game.gun);
        if (game.gun && game.lift > 0)
            fight_at = (uint32_t)(now / 1000) | 1;
        for (int i = 0; i < game.nev; i++)
            tally_event(game.ev[i], game.ev_who[i]);
        tally_count(false);
        for (int i = 0; i < game.nev; i++) {   // the frog plays along
            const uint32_t t = (uint32_t)(now / 1000) | 1;
            const ag_event e = game.ev[i];
            if (game.ev_who[i] && (e == AGE_SHOT || e == AGE_GAT)) continue;   // a monster's gun, not his
            if (e == AGE_SHOT || e == AGE_GAT || e == AGE_LAUNCH || (e >= AGE_SUPER && e <= AGE_BFG && e != AGE_CHARGE))
                ev_shot = t, ev_weapon = e == AGE_GAT || e == AGE_PLASMA ? 1 : e == AGE_LAUNCH || e == AGE_BFG ? 2 : 0;
            else if (e == AGE_KILL || e == AGE_BURST || e == AGE_RAM)
                ev_kill = t;
            else if (e == AGE_GOT || e == AGE_BOX || e == AGE_BEST)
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
            case AGE_CHARGE: fr0g_ar_snd_play(ARS_BFG, 0, 220); break;
            case AGE_SIZZLE: fr0g_ar_snd_play(ARS_BOOM, 0, 80); break;
            case AGE_BFGHIT: fr0g_ar_snd_play(ARS_BIG, 0, 250); break;
            case AGE_STAGGER: fr0g_ar_snd_play(ARS_HURT, 0, 210), fr0g_ar_snd_play(ARS_GUN, 140, 170); break;
            case AGE_RAM: fr0g_ar_snd_play(ARS_THUD, 0, 255), fr0g_ar_snd_play(ARS_BLAST, 20, 190), fr0g_ar_snd_play(ARS_BURST, 70, 240); break;
            case AGE_ROAR: fr0g_ar_snd_play(ARS_ROAR, 200, 230); break;
            case AGE_FALL: fr0g_ar_snd_play(ARS_FALL, 150, 230); break;
            case AGE_BEST: fr0g_ar_snd_play(ARS_LAP, 0, 240); break;
            case AGE_GAT: fr0g_ar_snd_play(ARS_GAT, 0, 170); break;
            case AGE_SWAP: fr0g_ar_snd_play(ARS_RACK, 60, 110); break;
            case AGE_BOX: fr0g_ar_snd_play(ARS_GUN, 0, 255); break;
            case AGE_GOT: fr0g_ar_snd_play(ARS_GOT, 0, 255); break;
            case AGE_EMPTY: fr0g_ar_snd_play(ARS_EMPTY, 0, 150); break;
            case AGE_OVER: fr0g_ar_snd_play(ARS_DIE, 0, 150); break;
            case AGE_AGAIN: fr0g_ar_snd_play(ARS_RACK, 0, 170); break;
            case AGE_SAW:
            case AGE_REV: fr0g_ar_snd_saw(); break;
            default: break;
            }
        }
        if (active && (!room.sky || game.gun) && !no_game && !(room.panels && game.gun) && (game.gun ? game.lift > 0 && game.shots : game.shots && ok))   // the score is on the panel
            now_b[n_now++] = digits(game.score, GX0 + 12, 48, 2, 0xff9bee42);
        {
            const ad_box say = wheel_first(&p, (uint32_t)(now / 1000));
            if (say.x1 > say.x0)
                now_b[n_now++] = say;
        }
        if (glass_on) {
            static uint32_t sq[AR_CODE_N][8 * AR_CODE_N];
            const bool number = video && game.gun && clock;
            if (number) {
                serial = (serial + 1) & 15, tick_of[serial] = tick, aim_of[serial] = step ? aim : 0;
                const uint32_t bits = serial | (~serial & 15) << 4;
                for (int y = 0; y < AR_CODE_N; y++)
                    for (int x = 0; x < 8 * AR_CODE_N; x++)
                        sq[y][x] = bits >> x / AR_CODE_N & 1 ? 0xff404040u : 0xff000000u;
            }
            if (video)
                part_px += put_glass(number ? sq[0] : NULL), c2 = c3 = ar_now_us();
        } else {
            if (video) {
                int from, to;   // one hand-over from the first changed row to the last: it takes the goggles 2 ms whatever the size, so never do it in pieces
                for (int i = 0; i < ncb; i++)
                    part_px += put_cowl(cb[i]);
                part_px += put_rows(&from, &to);
                c2 = c3 = ar_now_us();
                if (from >= 0)
                    sync_rows(from, to + 1), c3 = ar_now_us();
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
                serial = (serial + 1) & 15, tick_of[serial] = tick, aim_of[serial] = step ? aim : 0;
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
        if (fr0g_racing()) {   // the race's own plates don't move about either
            int16_t c[RACE_COVERS][4];
            fr0g_race_covers(c);
            memcpy((void *)sh->box[1], c, sizeof c);   // 1 to 4: Doom has nothing there in a race
        }
        n_old = 0;
        shown_n += ok, box_n += (uint32_t)n_now;
        pthread_mutex_unlock(&mx);
        const uint32_t w = (uint32_t)(ar_now_us() - now);
        if (glass_on) {
            if (clock) {
                took = w > took ? (took + w) / 2 : took - (took - w) / 16;
                took = took > 9000 ? 9000 : took;
                on_time += step ? now + w + 100 <= aim : now + w <= at + 300;
                late_n += step && now + w + 100 > aim;
            }
            glass_flip(clock && !step ? at : 0);   // in step with the screen there is nothing to wait for: the chip takes it when its picture starts
        }
        n++, wsum += w, part[0] += c1 - cl, part[3] += cl - c0, part[1] += c2 - c1, part[2] += c3 - c2, wmax = w > wmax ? w : wmax, late += w > 8000;
        if ((uint32_t)(now - t_prof) > 1000000u)
            t_prof = now, ar_prof_step("goggles", (uint32_t)(now / 1000000u));
        if (now - t_log > 10000000u) {
            fr0g_note(AR_DIR "/show.txt", "drawn %.1f times/s, %u us each (worst %u), over 8 ms %u | position valid %u of %u, monsters per picture %.1f, tracker %u us, waited %u us, frame period %u us | score %u | draw %u, copy %u, hand over %u, waited for the HUD %u us, screen reads at %u MB/s | %s, %u px a picture, real work %u us, cubes %u, ahead of the tracker %u, on time %u, seen after %.2f pictures, %u of %u missed, copied at %d us, moved %u\n", (double)n * 1e6 / (double)(now - t_log),
                      n ? (uint32_t)(wsum / n) : 0, wmax, late, shown_n, n, n ? (double)box_n / n : 0.0, sh->track_us, sh->wait_us, sh->period_us, game.score, n ? (uint32_t)(part[0] / n) : 0, n ? (uint32_t)(part[1] / n) : 0, n ? (uint32_t)(part[2] / n) : 0, n ? (uint32_t)(part[3] / n) : 0, fb_read_speed(), "sprites", n ? part_px / n : 0, n ? (uint32_t)((cpu_us() - cpu0) / n) : 0, game.cubes, behind, on_time, (double)delay, all_held, all_codes, wait_us, moved);
            if (beam)
                fr0g_note(AR_DIR "/show.txt", "in step with the screen: a picture every %u us, %u too late, seen %d us after its start\n", period, late_n, behind_us), late_n = 0;
            fr0g_busy();
            if(room.sky && room.wheel) {
                if(wheel_min<=wheel_max)
                    fr0g_note(AR_DIR "/show.txt","wheel CH%d %s %.3f..%.3f moves %u unlocked %d selected %s\n",
                              room.weapon_ch,game.dial.source==1?"radio":game.dial.source==2?"OSD":"lost",
                              wheel_min,wheel_max,game.dial.moves,game.sky.unlocked,AG_NAME[game.next]);
                else fr0g_note(AR_DIR "/show.txt","wheel CH%d no live dial input\n",room.weapon_ch);
                wheel_min=2; wheel_max=-2;
            }
            if(room.sky && game.dropped)
                fr0g_note(AR_DIR "/show.txt","things: %u left by monsters, %u picked up, %u gone\n",
                          game.dropped,game.collected,game.expired);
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
static void props_make(void) {   // the corners in the room file -> from where to where on each of the game's rows
    for (int y = 0; y < GH; y++) {
        span_t t = {0};
        for (int f = 0; f < quad->nfront; f++) {
            float x[32], w = 2 * (float)y + 1;
            int n = 0;
            for (int k = 0; k < quad->front_n[f]; k++) {
                const float *a = quad->front[f][k], *b = quad->front[f][(k + 1) % quad->front_n[f]];
                if ((a[1] <= w) == (b[1] <= w) || n >= 32)
                    continue;
                const float at = a[0] + (b[0] - a[0]) * (w - a[1]) / (b[1] - a[1]);
                int j = n++;
                for (; j && x[j - 1] > at; j--)
                    x[j] = x[j - 1];
                x[j] = at;
            }
            for (int k = 0; k + 1 < n; k += 2)
                span_near(&t, GX0 + (int)fmaxf(0, x[k] * .5f), GX0 + (int)fminf(PW / 2, x[k + 1] * .5f + .5f), 0);
        }
        for (int k = 0; k < t.n && k < AG_PROPS / 2; k++)
            props[y][2 * k] = t.s[k][0], props[y][2 * k + 1] = t.s[k][1];
    }
}
void fr0g_ar_start(void) {
    if (!ar_room_load(&room, AR_ROOM_PATH))
        return;
    load_faces();
    plane = calloc(GW * GH, 4), under = calloc(W * H, 4);
    if (!plane || !under)
        return;
    for (int i = 0; i < room.nname; i++)
        fr0g_race_name(room.name[i].id, room.name[i].s);
    ag_init(&game, &room.lens, GX0, 0, room.up, room.unit);   // the tracker's picture and the game's have the same pixels
    game.nsee = room.nsee, game.see = (const float (*)[3])room.see, game.see_mask = room.see_mask;
    game.respawn_ms = (uint32_t)room.respawn_ms;
    game.hostile = room.hostile;
    cowl_init();
    game.shade = room.shade;
    for (int i = 0; i < room.nmon; i++)
        if (ag_add(&game, (ag_kind)room.mon_kind[i], room.mon[i], room.mon[i] + 3, room.mon[i][6])) {
            game.m[game.n - 1].wall = room.mon_wall[i], game.m[game.n - 1].turns = room.mon_turns[i], game.m[game.n - 1].any = room.mon_any[i], game.m[game.n - 1].through = room.mon_through[i], ag_size(&game, game.n - 1, room.mon_scale[i]);
            memcpy(game.m[game.n - 1].fit, room.mon_fit[i], sizeof game.m[0].fit);
            ag_spot(&game, game.n - 1, room.mon_spot[i], room.mon_free[i]);
            if (room.mon_life[i] > 0) ag_life(&game, game.n - 1, room.mon_life[i]);
        }
    if (room.sky) {
        game.sky.start = room.start_guns, game.sky.need = room.boss_kills;
        int roof = -1;
        for (int i = 0; i < game.n; i++)
            for (int j = 0; j < room.ntag; j++) {
                if (room.tag_wall[j] != game.m[i].wall) continue;
                ag_cast(&game,i,room.tag_id[j]);
                if (room.tag_id[j] == room.roof_id) roof = i;
            }
        for (int i = 0; i < game.n && i < room.nmon; i++)
            if (room.mon_pack[i]) ag_pack(&game, i, room.mon_pack[i]);
        if (!ag_sky_start(&game, roof)) LOGE("Sky: check the cube's ID in room.txt");
    }
    if (!ag_art_load(AR_DIR "/art.bin")) {
        FILE *f = fopen(AR_DIR "/show.txt", "a");
        if (f)
            fprintf(f, "art.bin is missing or doesn't match this build: no monsters\n"), fclose(f);
        return;
    }
    static const char *const CARD[] = {AR_DIR, "/mnt/extsd"};
    const char *doom = ag_doom_load(CARD, 2);   // DOOM1.WAD, the shareware, or the player's own DOOM2.WAD: everything of Doom's comes from there
    if (room.sky) ag_looks(&game);
    ag_vox_load(&game, AR_DIR "/vox.bin");
    fr0g_note(AR_DIR "/show.txt", "Doom files: %s. Monsters: %s\n", doom ? doom : "none on the card", ag_doom() ? "Doom's own" : "the free ones");
    fr0g_ar_snd_start(0 /* until the start menu says so */, room.dvr_music, ag_doom_boss());
    fr0g_ar_osd_trigger = room.osd_trigger != 0;
    on = true;
    fr0g_alive_start();
    pthread_t t;
    pthread_create(&t, NULL, show_proc, NULL);
    LOGI("fr0g AR: %d markers, %d monsters", room.ntag, room.nmon);
}
