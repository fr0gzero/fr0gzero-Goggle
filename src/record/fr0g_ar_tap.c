/*
 * fr0gOS live AR: the video tap and the tracking thread, inside the recorder.
 *
 * The recorder already owns the video input. This opens another virtual channel on it, the way the still-photo code
 * does (jpegenc.c), borrows each frame just long enough to copy the picture's brightness out, and hands it straight
 * back. A slow tracker only ever skips frames: it never holds one and never makes the recorder wait.
 *
 * Everything is measured and written to /mnt/extsd/AR/tap.txt when recording stops.
 */
#include "fr0g_ar_tap.h"
#include "../ar/ar_quality.h"
#include "../ar/ar_session.h"
#include <sys/mman.h>
#include <stdatomic.h>
#include "fr0g_g2d.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <log/log.h>

#include "vi2venc.h"

#include "../ar/ar_live.h"
#include "../ar/ar_prof.h"
#include "../ar/ar_share.h"
#include "../ar/ar_slide.h"

#define PW 960
#define PH 720   // 11.1: all of it. It was 600: right on top of somebody his sheets are in the rows below that
#define PX 160
#define NS 20000   // samples kept for the report

typedef struct {
    int dev, chn;
    atomic_bool run;
    bool on;
    pthread_t grab, track;
    pthread_mutex_t mx;
    pthread_cond_t cv;
    uint8_t *buf[3];
    g2d_buf fast[3];               // the same three, where the 2D engine can write them
    bool engine;                   // it does
    uint32_t engine_us;            // the slowest one
    int proved, n_engine;          // pictures compared with the slow way
    bool race;                     // the spare sheets instead of the room's
    int fresh, busy, nap;          // buffer index: newest picture, the one being tracked (-1 none)
    uint64_t t_fresh, pts_fresh;
    uint32_t n_got, n_fail, n_rel_fail, n_skip, n_track, n_lost_cnt, n_nap;
    uint32_t first_cnt, last_cnt;
    int w, h, stride, fmt, comp;
    bool green;
    uint32_t quad;                 // the last word from the HUD about who is flying
    atomic_bool grey;            // analog: go by brightness alone. Its colours are four times as coarse as the picture, and leaving them saves a third of the copying
    uint32_t *gap, *copy, *wait, *work;
    int ng, nw;
    ar_live *live;
    ar_room room;
    ar_share *sh;
    ar_slide slide;                // has the camera input lost its place?
    struct { const uint8_t *at; uint32_t sum; } was[16];   // what was in each of the driver's buffers last time
    uint32_t n_old, slid;
    struct { uint64_t us, pts; uint32_t frame, jumps; } noise[1024];
    uint32_t checks, noisy;
    uint64_t check_start, check_end;
} tap_t;
static tap_t T = {.fresh = -1, .busy = -1};

static int cmp(const void *a, const void *b) {
    const uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return (x > y) - (x < y);
}
static void spread(FILE *f, const char *name, uint32_t *v, int n) {
    if (n < 1) {
        fprintf(f, "%s: no samples\n", name);
        return;
    }
    qsort(v, (size_t)n, sizeof(*v), cmp);
    fprintf(f, "%s us: p50 %u p90 %u p95 %u p99 %u max %u (n %d)\n", name, v[n / 2], v[(long)n * 90 / 100], v[(long)n * 95 / 100], v[(long)n * 99 / 100], v[n - 1], n);
}
// the same as copying straight across, for a picture that is off by this many pixels. What isn't there is left dark
static void row_from(uint8_t *to, const uint8_t *plane, long size, long at) {
    if (at >= 0 && at + PW <= size)
        memcpy(to, plane + at, PW);
    else
        memset(to, 16, PW);
}
// While the input has lost its place, two out of three buffers come back without a new picture in them: it is the one of seven pictures ago, or fourteen.
// The very same bytes, so a few hundred of them tell
static bool been_here(const uint8_t *y, int off) {
    uint32_t sum = 2166136261u;
    for (int r = 45; r < 660; r += 12)
        for (int x = 190 + r % 37; x < 1100; x += 101) {
            const long o = (long)r * 1280 + x + off;
            sum = (sum ^ (o >= 0 && o < 921600 ? y[o] : 0)) * 16777619u;
        }
    int k = 0;
    while (k < 15 && T.was[k].at && T.was[k].at != y)
        k++;
    const bool same = T.was[k].at == y && T.was[k].sum == sum;
    T.was[k].at = y, T.was[k].sum = sum;
    return same;
}
// one failure or one slow picture is enough: from then on by hand, as before
static bool engine_cut(uint32_t from, int w, int h, int slot) {
    const uint64_t a = ar_now_us();
    const bool ok = g2d_cut(from, w, h, PX, 0, &T.fast[slot], PW, PH);
    const uint32_t us = (uint32_t)(ar_now_us() - a);
    T.engine_us = us > T.engine_us ? us : T.engine_us;
    if (!ok || us > 30000)
        T.engine = false, T.proved = -2;
    return ok;
}
static void *grab_proc(void *arg) {
    (void)arg;
    uint64_t last = 0;
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), -8);
    while (T.run) {
        VIDEO_FRAME_INFO_S fr;
        memset(&fr, 0, sizeof(fr));
        const uint64_t t0 = ar_now_us();
        if (AW_MPI_VI_GetFrame(T.dev, T.chn, &fr, 100) != SUCCESS) {   // nothing was lent: nothing to give back
            T.n_fail++;
            usleep(2000);
            continue;
        }
        const uint64_t t1 = ar_now_us();
        if (T.sh)
            T.sh->tick = (uint32_t)t1;
        // lost, and the search is not going to look at this one: don't copy it either (4 ms), only tell the game that time goes on
        pthread_mutex_lock(&T.mx);
        const bool none = T.sh && T.sh->off, nap = (none || T.nap > 0) && T.busy < 0 && T.fresh < 0;   // off: he only wants to fly
        if (nap && T.nap > 0)
            T.nap--;
        int slot = -1;
        for (int i = 0; i < 3 && slot < 0; i++)
            if (i != T.busy && i != T.fresh)
                slot = i;
        pthread_mutex_unlock(&T.mx);
        const uint8_t *y = (const uint8_t *)fr.VFrame.mpVirAddr[0];
        const int w = (int)fr.VFrame.mWidth, h = (int)fr.VFrame.mHeight;
        int stride = (int)fr.VFrame.mStride[0];
        if (stride < w || stride >= 2 * w)   // Goggle 2's driver puts the plane's size in bytes here (921600), not the row length
            stride = w;
        bool good = !nap && !none && slot >= 0 && y && w >= PX + PW && h >= PH;
        if (!T.n_got)
            T.w = w, T.h = h, T.stride = (int)fr.VFrame.mStride[0], T.fmt = (int)fr.VFrame.mPixelFormat, T.comp = (int)fr.VFrame.mCompressMode, T.first_cnt = fr.VFrame.mFramecnt;
        T.last_cnt = fr.VFrame.mFramecnt;
        const bool whole = y && w == 1280 && h == 720;
        const int off = whole && !(T.sh && T.sh->off) ? ar_slide_look(&T.slide, y, stride) : 0;
        const bool old = off && been_here(y, off);
        good = good && !old;
        T.n_old += old, T.slid = off ? T.slid + 1 : 0;
        if (T.sh)
            T.sh->slid = T.slid;
        if (T.sh && y && w >= PX + PW && h >= PH) {
            const long pos=(long)off+(AR_CODE_Y+1L)*stride+AR_CODE_X+1;
            T.sh->code=old?99:ar_read_stamp(y,(size_t)stride*h,pos);
        }
        const int fmt = (int)fr.VFrame.mPixelFormat;
        const bool vu = fmt == MM_PIXEL_FORMAT_YVU_SEMIPLANAR_420, uv = fmt == MM_PIXEL_FORMAT_YUV_SEMIPLANAR_420;
        const uint8_t *c = (vu || uv) && T.room.green && !T.grey ? (const uint8_t *)fr.VFrame.mpVirAddr[1] : NULL;   // the colours, half as many rows
        T.green = c != NULL;
        if (good && off) {
            const long cz = (long)w * h, hz = cz / 2, co = ar_slide_colour(off);
            for (int r = 0; r < PH; r += 2) {
                uint8_t *to = T.buf[slot] + r * PW, row[PW];
                const long a = (long)r * stride + PX + off, b = (long)r / 2 * stride + PX + co;
                row_from(to, y, cz, a), row_from(to + PW, y, cz, a + stride);
                if (c && a >= 0 && b >= 0 && b + PW <= hz)
                    memcpy(row, c + b, PW), ar_green(to, to + PW, row, PW, vu);
            }
        } else if (good && !c && T.engine && (vu || uv) && stride == w && w == 1280 && h == 720 && engine_cut(fr.VFrame.mPhyAddr[0], w, h, slot)) {
            T.n_engine++;
            if (T.proved < 8) {   // not on trust: at the start a few rows are compared with what the camera really has there
                bool same = true;
                for (int r = 5 + T.proved; r < PH && same; r += 90) {
                    uint8_t row[PW];
                    memcpy(row, y + r * stride + PX, PW);
                    for (int x = 0; x < PW && same; x++) {   // the engine keeps to video's own range, 16 to 235; the tracker doesn't mind
                        const int was = row[x] < 16 ? 16 : row[x] > 235 ? 235 : row[x], is = T.buf[slot][r * PW + x], d = was - is;
                        same = d >= -1 && d <= 1;
                    }
                }
                T.proved++;
                if (!same)
                {
                    // Recover this frame as well, while the driver still owns the source.
                    T.engine = false; T.proved = -1;
                    for (int r=0; r<PH; ++r)
                        memcpy(T.buf[slot]+r*PW, y+r*stride+PX, PW);
                }
            }
        } else if (good)
            for (int r = 0; r < PH; r += 2) {
                uint8_t *to = T.buf[slot] + r * PW, row[PW];
                memcpy(to, y + r * stride + PX, PW), memcpy(to + PW, y + (r + 1) * stride + PX, PW);
                if (c)
                    memcpy(row, c + r / 2 * stride + PX, PW), ar_green(to, to + PW, row, PW, vu);
            }
        const uint64_t pts = fr.VFrame.mpts;
        if (AW_MPI_VI_ReleaseFrame(T.dev, T.chn, &fr) != SUCCESS)
            T.n_rel_fail++;
        const uint64_t t2 = ar_now_us();
        T.n_got++;
        // Frame already returned. The recorder is never asked to wait for this
        // scan. No rejections on analogue or when the tracker is asleep.
        if (good && whole && !T.grey && !off && !c) {
            if (!T.checks++) T.check_start=t1;
            T.check_end=t1;
            unsigned jumps=ar_jump_count(T.buf[slot]);
            if (jumps) {
                unsigned i=T.noisy++%1024u;
                T.noise[i].us=t1; T.noise[i].pts=pts;
                T.noise[i].frame=T.last_cnt; T.noise[i].jumps=jumps;
                // Suppress just this suspect AR observation. Keep the original DVR.
                good=false;
            }
        }
        if (T.ng < NS)
            T.gap[T.ng] = last ? (uint32_t)(t1 - last) : 0, T.copy[T.ng] = (uint32_t)(t2 - t1), T.wait[T.ng] = (uint32_t)(t1 - t0), T.ng++;
        const uint32_t per = last ? (uint32_t)(t1 - last) : 16667;
        last = t1;
        if (T.sh)
            T.sh->period_us = per;
        if (nap && T.sh) {   // the tracker is asleep until this thread wakes it, so there is only one writer
            T.n_nap++;
            T.sh->seq++;
            __sync_synchronize();
            T.sh->valid = 0, T.sh->pic = (uint32_t)t1, T.sh->frames++, T.sh->track_us = 0, T.sh->wait_us = 0;
            __sync_synchronize();
            T.sh->seq++;
        }
        if (good) {
            pthread_mutex_lock(&T.mx);
            if (T.fresh >= 0)
                T.n_skip++;
            T.fresh = slot, T.t_fresh = t1, T.pts_fresh = pts;
            pthread_cond_signal(&T.cv);
            pthread_mutex_unlock(&T.mx);
        }
    }
    return NULL;
}
// Race mode: every sheet that is not part of the room is a gate by itself, wherever it hangs. The room holds 64 of them
static void live_race(void) {
    static int id[AR_WALL], wall[AR_WALL];
    static float X[AR_WALL][4][3];
    int n = 0;
    const float h = .095f * T.room.unit;
    for (int slot = 0; slot < 100 && n < AR_WALL; slot++) {
        /* Always offer the race sheets before filling the 64 slots with other spares. */
        const int i = slot < 10 ? slot + 80 : slot < 90 ? slot - 10 : slot;
        bool used = false;
        for (int k = 0; k < T.room.ntag; k++)
            used |= T.room.tag_id[k] == i;
        if (used)
            continue;
        for (int a = 0; a < 4; a++)
            X[n][a][0] = a == 0 || a == 3 ? -h : h, X[n][a][1] = a < 2 ? h : -h, X[n][a][2] = 0;
        id[n] = i, wall[n] = n, n++;
    }
    ar_live_init(T.live, &T.room.lens, n, id, (const float(*)[4][3])X);
    ar_live_walls(T.live, wall);
}
static void live_make(void) {   // the tracker as it starts: for this lens, with nothing seen yet
    if (T.race) {
        live_race();
        return;
    }
    ar_live_init(T.live, &T.room.lens, T.room.ntag, T.room.tag_id, (const float(*)[4][3])T.room.tag);
    if (T.room.walls)
        ar_live_walls(T.live, T.room.tag_wall), ar_live_hung(T.live, AR_DIR "/hung.txt", false), ar_live_near(T.live, AR_DIR "/around.txt", false);
    for (int i = 0; i < T.room.nmon && T.room.walls; i++) {   // whoever is nearest the crosshair counts: this is about where they are
        const float up = T.room.unit;
        float X[3] = {T.room.mon[i][0], T.room.mon[i][1], T.room.mon[i][2]};
        if (T.room.mon_spot[i] == 4) X[0] = 0, X[1] = -.36f * up;
        else if (T.room.mon_life[i] > 0) X[1] = (.9f - T.room.mon_life[i]) * up;
        else if (T.room.mon_spot[i] >= 2) X[0] = X[1] = 0;
        else if (T.room.mon_pack[i]) X[0] = X[2] = 0, X[1] += T.room.mon_fit[i][0] * .5f * up;
        else if (T.room.mon_turns[i]) X[1] -= (T.room.mon_fit[i][0] > 0 ? T.room.mon_fit[i][0] * .5f : .2f) * up;
        const float tall = T.room.mon_fit[i][0] > 0 ? T.room.mon_fit[i][0] : T.room.mon_turns[i] ? 1.2f : T.room.mon_spot[i] == 4 ? .4f : T.room.mon_life[i] > 0 ? 1.3f : .8f;
        ar_live_aim(T.live, T.room.mon_wall[i], X, (T.room.mon_pack[i] ? hypotf(T.room.mon_fit[i][2], T.room.mon_fit[i][3]) : .4f * tall) * up);
    }
}
static void quad_step(void) {   // another quad: its own lens. Between two pictures, on the tracker's own thread
    if (!T.sh || T.sh->quad_seq == T.quad)
        return;
    T.quad = T.sh->quad_seq;
    __sync_synchronize();
    char name[sizeof T.sh->quad];
    memcpy(name, T.sh->quad, sizeof name), name[sizeof name - 1] = 0;
    T.grey = T.sh->analog != 0;
    const ar_lens was = T.room.lens;
    ar_room_quad(&T.room, name);
    const bool race = T.sh->race != 0, turned = race != T.race;
    if (turned && race && T.room.walls)   // what it has learned about the room is kept for later
        ar_live_hung(T.live, AR_DIR "/hung.txt", true), ar_live_near(T.live, AR_DIR "/around.txt", true);
    T.race = race;
    if (turned || memcmp(&was, &T.room.lens, sizeof was))
        live_make();
}
static void *track_proc(void *arg) {
    (void)arg;
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), -4);
    while (T.run) {
        pthread_mutex_lock(&T.mx);
        while (T.run && T.fresh < 0)
            pthread_cond_wait(&T.cv, &T.mx);
        const int b = T.fresh;
        const uint64_t t = T.t_fresh;
        T.busy = b, T.fresh = -1;
        pthread_mutex_unlock(&T.mx);
        if (b < 0 || !T.run)
            break;
        quad_step();
        const uint64_t t0 = ar_now_us();
        const ar_img pic = {T.buf[b], PW, PH, PW};
        if (T.sh) {   // our own drawings, from 1280 x 720 to the 480 x 300 tracking picture; plus the crosshair
            ar_pose *p = &T.live->pose;
            int n = 0;
            // Only the gun and the words are masked, because they sit still on the screen. Monsters stand still in the room, so corners on them do no
            // harm; one box around all of them covered most of the picture and kept the tracker starting again.
            for (int i = 0; i < 6; i++) {   // the gun, the ammo counter, the message, the health, the warning and the lap time
                const int16_t *q = (const int16_t *)T.sh->box[i];
                if (q[2] <= q[0])
                    continue;
                p->mask[n][0] = (int16_t)((q[0] - PX) / 2 - 4), p->mask[n][1] = (int16_t)(q[1] / 2 - 4);
                p->mask[n][2] = (int16_t)((q[2] - PX) / 2 + 4), p->mask[n][3] = (int16_t)(q[3] / 2 + 4), n++;
            }
            p->mask[n][0] = 240 - 26, p->mask[n][1] = AR_AIM_Y(720) / 2 - 26, p->mask[n][2] = 240 + 26, p->mask[n][3] = AR_AIM_Y(720) / 2 + 26, n++;
            p->mask[n][0] = 0, p->mask[n][1] = AR_H - 14, p->mask[n][2] = AR_W, p->mask[n][3] = AR_H, n++;   // with the camera level, the quad's own prop guards peek in here
            p->nmask = n;
        }
        const int swaps = T.live->swaps;
        ar_live_frame(T.live, &pic, NULL, t);
        const uint64_t t1 = ar_now_us();
        if (T.sh) {
            ar_motion m;
            const bool v = ar_live_motion(T.live, &m);
            T.sh->seq++;
            __sync_synchronize();
            if (v)
                T.sh->motion = m;
            T.sh->wall = T.room.walls || T.race ? T.live->at : -1;
            T.sh->rid = T.race && T.live->at >= 0 ? T.live->id[T.live->at] : -1;
            int sw = -1;
            ar_motion two;
            T.sh->sok = ar_live_side(T.live, &two, &sw);
            /* The game smooths missing reads and handoffs. Timing needs actual reads. */
            if (T.race && (T.live->side.miss || swaps != T.live->swaps)) T.sh->sok = 0;
            if (T.race && swaps != T.live->swaps) T.sh->rid = -1;
            if (T.sh->sok)
                T.sh->side = two, T.sh->swall = sw, T.sh->rsid = T.race && sw >= 0 ? T.live->id[sw] : -1;
            T.sh->valid = v, T.sh->pic = (uint32_t)t, T.sh->frames++, T.sh->tags = (uint32_t)T.live->last, T.sh->track_us = (uint32_t)(t1 - t0), T.sh->wait_us = (uint32_t)(t0 - t);
            __sync_synchronize();
            T.sh->seq++;
        }
        if (T.sh && T.room.walls && !T.race && T.n_track % 30 == 0) {   // twice a second: have the sheets turned out to hang somewhere else?
            bool moved = false;
            for (int i = 0; i < T.live->n && i < 64; i++) {
                const ar_wall *w = &T.live->wall[T.live->group[i]];
                const float *l = w->l[T.live->slot[i]];
                if (w->m < 2 || w->m > AR_WM || (w->seen < 20 && !T.live->known[T.live->group[i]]))
                    continue;
                if (fabsf(T.sh->hang[i][0] - l[0]) + fabsf(T.sh->hang[i][1] - l[1]) + fabsf(T.sh->hang[i][2] - l[2]) > .012f)
                    memcpy(T.sh->hang[i], l, 12), moved = true;
            }
            if (moved) {
                __sync_synchronize();
                T.sh->hung++;
            }
        }
        if (T.n_track++ % 60 == 0)
            ar_prof_step("record", (uint32_t)(t1 / 1000000u));
        if (T.live->pose.state != AR_TRACKING)
            T.n_lost_cnt++;
        if (T.nw < NS)
            T.work[T.nw++] = (uint32_t)(t1 - t0);
        pthread_mutex_lock(&T.mx);
        T.nap = 0;
        if (T.live->pose.state == AR_LOST && T.live->wait > 0)
            T.nap = T.live->wait, T.live->wait = 0;
        // A look takes longer than a picture lasts, so there is always a new one waiting by now, and it was looked at straight away: no rest at all.
        // Outdoors that was more than half of all pictures (hdz_0442) and the HUD paid for it. Lost for long: that one goes too
        if (T.nap > 2 && T.fresh >= 0)
            T.fresh = -1, T.n_skip++;
        T.busy = -1;
        pthread_mutex_unlock(&T.mx);
    }
    return NULL;
}
static void report_noise(void) {
    FILE *f=fopen(AR_DIR "/noise.new","w");
    if (!f) return;
    char boot[9];
    ar_boot_label(boot);
    fprintf(f,"NOISE12 checked %u events %u boot %s from %llu to %llu | mono_us pts frame jumps_of_43200\n",
            T.checks,T.noisy,boot,(unsigned long long)T.check_start,(unsigned long long)T.check_end);
    for (uint32_t j=T.noisy>1024?T.noisy-1024:0;j<T.noisy;++j) {
        unsigned i=j%1024;
        fprintf(f,"%llu %llu %u %u\n",(unsigned long long)T.noise[i].us,(unsigned long long)T.noise[i].pts,T.noise[i].frame,T.noise[i].jumps);
    }
    fputs("NOISE END\n",f);
    bool ok=!ferror(f);
    if (!fclose(f) && ok) rename(AR_DIR "/noise.new",AR_DIR "/noise.txt");
}
static void report(void) {
    report_noise();
    if (!T.race)
        ar_live_hung(T.live, AR_DIR "/hung.txt", true), ar_live_near(T.live, AR_DIR "/around.txt", true);
    FILE *f = fopen(AR_DIR "/tap.txt", "a");
    if (!f)
        return;
    fprintf(f, "---- fr0g AR tap\nframe %d x %d stride %d format %d compressed %d | virtual channel %d | markers read in %s\n", T.w, T.h, T.stride, T.fmt, T.comp, T.chn, T.green ? "green" : "black and white");
    fprintf(f, "frames borrowed %u, failed gets %u, failed returns %u, skipped by the tracker %u, tracked %u, not locked %u, let go while lost %u\n", T.n_got, T.n_fail, T.n_rel_fail, T.n_skip, T.n_track, T.n_lost_cnt, T.n_nap);
    fprintf(f, "driver frame counter moved %u for %u frames\n", T.last_cnt - T.first_cnt, T.n_got ? T.n_got - 1 : 0);
    fprintf(f, "slid pictures put back %u, found %u times, not sure of %u, old ones thrown out %u\n", T.slide.n_slid, T.slide.n_found, T.slide.n_unsure, T.n_old);
    if (T.ng > 1)
        spread(f, "time between frames", T.gap + 1, T.ng - 1);
    spread(f, "waiting for a frame", T.wait, T.ng);
    spread(f, "copy the picture and give the frame back", T.copy, T.ng);
    spread(f, "marker reader + tracker", T.work, T.nw);
    fprintf(f, "2D engine: %s, %d of %u pictures, slowest %u us\n", T.proved == -2 ? "FAILED, not used" : T.proved < 0 ? "WRONG PIXELS, not used" : T.engine ? "on" : "not there", T.n_engine, T.n_got, T.engine_us);
    fprintf(f, "room file %s: %d markers | quick marker reads %d of %d, full searches %d, put right by several markers %d times, half sheets %d, other wall taken %d, tilts put right %d\n", T.room.ok ? "loaded" : "missing", T.room.ntag, T.live->guided, T.live->tried, T.live->searches, T.live->jumps, T.live->halves, T.live->swaps, T.live->tilts);
    for (int g = 0; g < AR_WALL; g++) {   // where the sheets of a wall turned out to hang
        const ar_wall *w = &T.live->wall[g];
        if (w->m < 2 || !w->seen)
            continue;
        fprintf(f, "wall %d, learned from %d pictures:", g, w->seen);
        for (int i = 0; i < T.live->n; i++)
            if (T.live->group[i] == g)
                fprintf(f, "  marker %d at %.2f %.2f m turned %.0f", T.live->id[i], w->l[T.live->slot[i]][0], w->l[T.live->slot[i]][1], w->l[T.live->slot[i]][2] * 57.3f);
        fprintf(f, "\n");
    }
    if (T.live->box >= 0) {   // and those round the box
        fprintf(f, "round the box: pictures held by them alone %d, hung elsewhere %d times;", T.live->by_near, T.live->near_lost);
        for (int k = 0; k < T.live->extra; k++) {
            const float (*X)[3] = (const float(*)[3])T.live->X[T.live->n + k];
            const ar_near *q = &T.live->near[k];
            if (q->known) fprintf(f, "  sheet %d at %.2f %.2f %.2f m, %.1f px", T.live->id[T.live->n + k], (X[0][0] + X[2][0]) * .5f, (X[0][1] + X[2][1]) * .5f, (X[0][2] + X[2][2]) * .5f, q->off);
            else fprintf(f, "  sheet %d after %d pictures not yet", T.live->id[T.live->n + k], q->n);
        }
        fprintf(f, "\n");
    }
    if (!fflush(f)) fdatasync(fileno(f));
    fclose(f);
}
static void tap_free(void) {
    if (T.sh) munmap(T.sh,4096);
    if (T.fast[0].v) g2d_close(T.fast,3);
    else for (int i=0;i<3;i++) free(T.buf[i]);
    free(T.gap); free(T.copy); free(T.wait); free(T.work); free(T.live);
    T.on=false;
}
void ar_tap_start(int viDev, int viChn) {
    struct stat st;
    if (T.on || viDev < 0 || stat(AR_DIR, &st) != 0)
        return;
    int c = viChn + 2, ret = -1;   // +1 is the still-photo channel
    for (; c < 4 && ret != SUCCESS; c++)
        ret = AW_MPI_VI_CreateVirChn(viDev, c, NULL);
    if (ret != SUCCESS) {
        LOGE("AR tap: no spare channel");
        return;
    }
    c--;
    if (AW_MPI_VI_SetVirChnAttr(viDev, c, NULL) != SUCCESS || AW_MPI_VI_EnableVirChn(viDev, c) != SUCCESS) {
        AW_MPI_VI_DestoryVirChn(viDev, c);
        LOGE("AR tap: channel %d refused", c);
        return;
    }
    memset(&T, 0, sizeof(T));
    atomic_init(&T.run,false);
    atomic_init(&T.grey,false);
    T.dev = viDev, T.chn = c, T.fresh = T.busy = -1;
    T.engine = g2d_open(T.fast, 3, PW * PH * 3 / 2);
    for (int i = 0; i < 3; i++)
        T.buf[i] = T.engine ? T.fast[i].v : calloc(1, PW * PH);
    T.gap = calloc(NS, 4), T.copy = calloc(NS, 4), T.wait = calloc(NS, 4), T.work = calloc(NS, 4);
    T.live = calloc(1, sizeof(ar_live));
    if (!T.live || !T.buf[0] || !T.buf[1] || !T.buf[2] || !T.gap || !T.copy || !T.wait || !T.work)
        goto failed;
    ar_room_load(&T.room, AR_ROOM_PATH);
    if (!T.room.ok)   // no room file yet: 5-1's lens, no markers. Still measures the video tap
        T.room.lens = (ar_lens){206.898827f, 206.379665f, 239.5f, 179.5f, {.143718302f, -.0686195374f, .00809450565f, .00247017504f}};
    T.sh = ar_share_open();
    if (T.sh)
        memset(T.sh->hang, 0, sizeof T.sh->hang), T.sh->sok = 0;
    live_make();
    quad_step();
    if (pthread_mutex_init(&T.mx, NULL)) goto failed;
    if (pthread_cond_init(&T.cv, NULL)) goto destroy_mutex;
    T.run = true;
    if (pthread_create(&T.track,NULL,track_proc,NULL)) goto destroy_cond;
    if (pthread_create(&T.grab,NULL,grab_proc,NULL)) {
        pthread_mutex_lock(&T.mx);
        T.run=false;
        pthread_cond_broadcast(&T.cv);
        pthread_mutex_unlock(&T.mx);
        pthread_join(T.track,NULL);
        goto destroy_cond;
    }
    T.on = true;
    LOGD("AR tap: dev %d chn %d", viDev, c);
    return;
destroy_cond:
    T.run=false;
    pthread_cond_destroy(&T.cv);
destroy_mutex:
    pthread_mutex_destroy(&T.mx);
failed:
    AW_MPI_VI_DisableVirChn(viDev,c);
    AW_MPI_VI_DestoryVirChn(viDev,c);
    tap_free();
    LOGE("AR tap unavailable, recorder continues");
}
void ar_tap_stop(void) {
    if (!T.on)
        return;
    T.run = false;
    pthread_join(T.grab, NULL);
    pthread_mutex_lock(&T.mx);
    pthread_cond_broadcast(&T.cv);
    pthread_mutex_unlock(&T.mx);
    pthread_join(T.track, NULL);
    AW_MPI_VI_DisableVirChn(T.dev, T.chn);
    AW_MPI_VI_DestoryVirChn(T.dev, T.chn);
    if (T.sh)
        T.sh->valid = 0, T.sh->sok = 0, T.sh->slid = 0;
    report();
    pthread_cond_destroy(&T.cv);
    pthread_mutex_destroy(&T.mx);
    tap_free();
}
