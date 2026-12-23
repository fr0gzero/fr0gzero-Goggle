/*
 * fr0gOS live AR: sounds. A small mixer and a thread that feeds the sound card (48 kHz stereo).
 *
 * The recordings go to the headphone jack. The goggles' beeper gets its own version: it has one note and can only be
 * switched on and off, so each sound is a pattern of short pulses. The sound library is looked up while running, so the HUD
 * still starts if it isn't there, and nothing in here is ever waited for by the drawing or the HUD.
 * What happened is written to /mnt/extsd/AR/sound.txt.
 */
#include "fr0g_ar_snd.h"

#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "ar/ar_share.h"
#include "core/defines.h"

#define RATE   48000
#define VOICES 12
#define CHUNK  480   // 10 ms
#define LOUD   35    // percent: the jack's own volume is all the way up, and this goes into ears

typedef struct {
    int s, wait;
    uint32_t pos, step;   // 16.16 in the sound's own samples
    int vol;              // 256 = the loudest sample fills the whole range
} voice;
static struct {
    const int8_t *v;
    int n, rate;
} SND[ARS_KINDS];   // from AR/sounds.bin on the card (the app has no room for them); n = 0 until loaded
static voice V[VOICES];
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static volatile bool live;
static bool started;

static void note(const char *fmt, ...) {
    FILE *f = fopen(AR_DIR "/sound.txt", "a");
    if (!f)
        return;
    va_list a;
    va_start(a, fmt);
    vfprintf(f, fmt, a);
    va_end(a);
    fputc('\n', f);
    fclose(f);
}
/* ---- the beeper ---- */
typedef struct {
    int ms;                       // how long this part lasts; 0 ends the pattern
    int on0, off0, on1, off1;     // pulse and gap in microseconds, sliding from the first pair to the second
    int rough;                    // percent of chance in the lengths: 0 buzzes, 90 is a crackle
} beep_part;
static const beep_part BEEPS[ARS_KINDS][5] = {
    [ARS_SHOT] = {{42, 6000, 100, 4000, 150, 20}, {36, 1500, 300, 800, 700, 80}, {90, 500, 1200, 200, 5000, 90}},    // a hard slam, then a crackle dying away
    [ARS_RACK] = {{9, 9000, 0, 9000, 0, 0}, {95, 0, 5000, 0, 5000, 0}, {14, 14000, 0, 14000, 0, 0}},                 // click, clack
    [ARS_HURT] = {{70, 700, 700, 1300, 1300, 10}, {50, 1300, 1300, 2300, 2300, 10}},                                // a yelp
    [ARS_DIE] = {{90, 500, 500, 1000, 1000, 10}, {130, 1000, 1000, 3000, 3000, 25}, {80, 3000, 5000, 1500, 14000, 40}},      // falls apart
    [ARS_BURST] = {{70, 1400, 250, 900, 600, 90}, {150, 800, 800, 500, 4000, 95}, {70, 500, 5000, 300, 16000, 95}},  // wet
    [ARS_SPOT] = {{110, 2200, 2200, 1100, 1100, 25}},                                                              // a growl coming up
    [ARS_GOT] = {{45, 700, 700, 700, 700, 0}, {25, 0, 5000, 0, 5000, 0}, {90, 350, 350, 350, 350, 0}},             // two notes, up
    [ARS_EMPTY] = {{6, 6000, 0, 6000, 0, 0}},                                                                      // a dry click
    [ARS_GAT] = {{14, 3000, 150, 2000, 300, 20}, {34, 700, 500, 250, 1500, 85}},                                   // one of many: short enough to hear the next
    [ARS_TELE] = {{60, 300, 1500, 300, 500, 30}, {120, 300, 500, 200, 160, 20}, {110, 200, 160, 120, 900, 60}},       // something arriving
    [ARS_FIRE] = {{50, 200, 900, 500, 500, 60}, {120, 700, 500, 200, 1400, 80}},                                   // a whoosh
    [ARS_BOOM] = {{40, 3000, 200, 1500, 500, 80}, {160, 700, 500, 200, 4000, 95}},
    [ARS_PAIN] = {{70, 500, 500, 900, 900, 5}, {110, 900, 900, 2000, 2000, 15}},                                   // ow
    [ARS_LAUNCH] = {{30, 2500, 300, 1200, 900, 70}, {180, 500, 900, 900, 2500, 85}},                                 // whoosh, away
    [ARS_BLAST] = {{60, 3500, 100, 2000, 200, 70}, {260, 900, 300, 120, 5000, 97}, {200, 200, 5000, 90, 16000, 97}},   // the big one
    [ARS_GUN] = {{40, 0, 5000, 0, 5000, 0}, {12, 12000, 0, 12000, 0, 0}, {60, 0, 5000, 0, 5000, 0}, {30, 5000, 200, 2500, 300, 20}, {90, 400, 400, 300, 300, 0}},
};                                                                                                                  // ARS_THUD: the shot says it already
typedef struct {
    int s;
    uint64_t from;
} beep_job;
static beep_job BQ[8];
static unsigned rnd = 0x2545f491u;
static int chance(int us, int rough) {   // us, give or take
    rnd ^= rnd << 13, rnd ^= rnd >> 17, rnd ^= rnd << 5;
    return us + (int)((int64_t)us * rough * ((int)(rnd % 201) - 100) / 10000);
}
/* the pulse to give at this moment; false = nothing to play. Of several sounds the newest is heard: there is one note only */
bool fr0g_ar_beep_at(uint64_t now, int *on, int *off) {
    bool any = false;
    uint64_t best = 0;
    pthread_mutex_lock(&mx);
    for (int i = 0; i < 8; i++) {
        beep_job *j = &BQ[i];
        if (j->s < 0 || now < j->from)
            continue;
        int64_t in = (int64_t)(now - j->from);
        const beep_part *p = BEEPS[j->s];
        while (p->ms && in >= p->ms * 1000)
            in -= p->ms * 1000, p++;
        if (!p->ms) {
            j->s = -1;
            continue;
        }
        if (any && j->from < best)
            continue;
        const int left = p->ms * 1000 - (int)in;
        *on = chance(p->on0 + (int)((p->on1 - p->on0) * in / (p->ms * 1000)), p->rough);
        *off = chance(p->off0 + (int)((p->off1 - p->off0) * in / (p->ms * 1000)), p->rough);
        if (*on > left)
            *on = left;
        any = true, best = j->from;
    }
    pthread_mutex_unlock(&mx);
    return any;
}
static void *beeper(void *arg) {
    (void)arg;
    char path[48];
    snprintf(path, sizeof(path), "/sys/class/gpio/gpio%d/value", GPIO_BEEP);
    const int fd = open(path, O_WRONLY);   // kept open: this is switched hundreds of times a second
    if (fd < 0) {
        note("no beeper");
        return NULL;
    }
    for (;;) {
        int on = 0, off = 0;
        if (!live || !fr0g_ar_beep_at(ar_now_us(), &on, &off)) {
            usleep(live ? 4000 : 50000);
            continue;
        }
        if (on > 0) {
            const bool up = pwrite(fd, "1", 1, 0) == 1;
            usleep((useconds_t)on);
            if (pwrite(fd, "0", 1, 0) != 1 || !up) {
                note("the beeper stopped answering");
                break;
            }
        }
        usleep(off > 100 ? (useconds_t)off : 100);   // always a gap, so this can't take the processor for itself
    }
    close(fd);
    return NULL;
}

void fr0g_ar_snd_play(ar_sound s, int delay_ms, float volume) {
    if (!live || s < 0 || s >= ARS_KINDS)
        return;
    if (BEEPS[s][0].ms) {
        const uint64_t from = ar_now_us() + (uint64_t)(delay_ms + (s == ARS_HURT || s == ARS_DIE || s == ARS_BURST ? 70 : 0)) * 1000;   // let the bang out first
        pthread_mutex_lock(&mx);
        int o = 0;
        for (int i = 0; i < 8; i++) {
            if (BQ[i].s < 0) {
                o = i;
                break;
            }
            if (BQ[i].from < BQ[o].from)
                o = i;
        }
        BQ[o] = (beep_job){(int)s, from};
        pthread_mutex_unlock(&mx);
    }
    if (!SND[s].n)
        return;
    pthread_mutex_lock(&mx);
    int k = 0;
    for (int i = 0; i < VOICES; i++) {   // a free one, or else the one that has played longest
        if (V[i].s < 0) {
            k = i;
            break;
        }
        if (V[i].pos > V[k].pos)
            k = i;
    }
    V[k] = (voice){(int)s, delay_ms * (RATE / 1000), 0, ((uint32_t)SND[s].rate << 16) / RATE, (int)volume};
    pthread_mutex_unlock(&mx);
}
void fr0g_ar_snd_mix(int16_t *out, int frames) {
    static int32_t sum[CHUNK];
    while (frames > 0) {
        const int n = frames < CHUNK ? frames : CHUNK;
        memset(sum, 0, sizeof(sum));
        pthread_mutex_lock(&mx);
        for (int i = 0; i < VOICES; i++) {
            voice *v = &V[i];
            if (v->s < 0)
                continue;
            int f = 0;
            if (v->wait) {
                f = v->wait < n ? v->wait : n;
                v->wait -= f;
            }
            const int8_t *d = SND[v->s].v;
            const uint32_t last = (uint32_t)SND[v->s].n - 1;
            for (; f < n; f++, v->pos += v->step) {
                const uint32_t p = v->pos >> 16;
                if (p >= last) {
                    v->s = -1;
                    break;
                }
                const int a = d[p], b = d[p + 1], w = (int)(v->pos >> 8 & 255);
                sum[f] += (a * (256 - w) + b * w) / 256 * v->vol * LOUD / 100;
            }
        }
        pthread_mutex_unlock(&mx);
        for (int f = 0; f < n; f++) {   // a soft ceiling, so a blast on top of a scream doesn't crackle
            int32_t x = sum[f];
            const int32_t a = x < 0 ? -x : x;
            if (a > 22000)
                x = (x < 0 ? -1 : 1) * (22000 + (int32_t)((int64_t)(a - 22000) * 10000 / (a - 22000 + 10000)));
            out[2 * f] = out[2 * f + 1] = (int16_t)x;
        }
        out += 2 * n, frames -= n;
    }
}

bool fr0g_ar_snd_load(const char *path) {
    static int8_t all[260000];
    FILE *f = fopen(path, "rb");
    if (!f)
        return false;
    char id[4];
    bool good = fread(id, 1, 4, f) == 4 && !memcmp(id, "FRS1", 4);
    int at = 0;
    for (int i = 0; i < ARS_KINDS && good; i++) {
        int32_t h[2];
        good = fread(h, 4, 2, f) == 2 && h[0] > 1 && h[0] < 65536 && h[0] <= (int)sizeof(all) - at && h[1] >= 4000 && h[1] <= RATE && fread(all + at, 1, (size_t)h[0], f) == (size_t)h[0];
        if (good)
            SND[i].v = all + at, SND[i].rate = h[1], at += h[0], SND[i].n = h[0];
    }
    fclose(f);
    return good;
}

typedef struct {
    int (*open)(void **, const char *, int, int);
    int (*set_params)(void *, int, int, unsigned, unsigned, int, unsigned);
    long (*writei)(void *, const void *, unsigned long);
    int (*recover)(void *, int, int);
    int (*close)(void *);
    const char *(*strerror)(int);
} alsa;
static void route(bool on) {   // the HUD leaves the game's path to the jack muted while flying; the line input stays as it was
    if (system(on ? "(/mnt/app/script/audio_sel.sh out_on; /mnt/app/script/audio_sel.sh out_dac_on; amixer cset name='DACL Mixer AIF1DA0L Switch' 1; amixer cset name='DACR Mixer AIF1DA0R Switch' 1) > /dev/null 2>&1"
                  : "/mnt/app/script/audio_sel.sh out_dac_off > /dev/null 2>&1") != 0)
        note("the sound switches answered with an error (%s)", on ? "on" : "off");
}
static void *player(void *arg) {
    (void)arg;
    if (!fr0g_ar_snd_load(AR_DIR "/sounds.bin")) {
        note("no recordings on the card, beeper only");
        return NULL;
    }
    void *lib = dlopen("libasound.so.2", RTLD_NOW);
    alsa a = {0};
    if (lib) {
        *(void **)&a.open = dlsym(lib, "snd_pcm_open");
        *(void **)&a.set_params = dlsym(lib, "snd_pcm_set_params");
        *(void **)&a.writei = dlsym(lib, "snd_pcm_writei");
        *(void **)&a.recover = dlsym(lib, "snd_pcm_recover");
        *(void **)&a.close = dlsym(lib, "snd_pcm_close");
        *(void **)&a.strerror = dlsym(lib, "snd_strerror");
    }
    if (!a.open || !a.set_params || !a.writei || !a.recover || !a.close || !a.strerror) {
        note("no sound library: %s", lib ? "parts missing" : dlerror());
        return NULL;
    }
    static const char *const DEV[] = {"hw:audiocodec", "plughw:audiocodec", "default"};
    static int16_t buf[2 * CHUNK];
    int told = 0;
    for (;;) {
        while (!live)
            usleep(50000);
        void *pcm = NULL;
        int e = -1;
        unsigned d = 0;
        for (; d < 3; d++) {
            if ((e = a.open(&pcm, DEV[d], 0 /* playback */, 0)) < 0) {
                pcm = NULL;
                continue;
            }
            if ((e = a.set_params(pcm, 2 /* S16_LE */, 3 /* interleaved */, 2, RATE, 1, 40000)) >= 0)
                break;
            a.close(pcm), pcm = NULL;
        }
        if (!pcm) {
            if (told++ < 3)
                note("sound card not available: %s", a.strerror(e));
            sleep(3);
            continue;
        }
        route(true);
        note("playing on %s", DEV[d]);
        int bad = 0;
        while (live && bad < 20) {
            fr0g_ar_snd_mix(buf, CHUNK);
            const long w = a.writei(pcm, buf, CHUNK);
            if (w >= 0)
                bad = 0;
            else
                a.recover(pcm, (int)w, 1), bad++, usleep(10000);
        }
        if (bad >= 20)
            note("the sound card stopped taking sound"), sleep(3);
        a.close(pcm);
        route(false);
    }
    return NULL;
}
void fr0g_ar_snd_live(bool playing) {
    if (playing && !live) {
        pthread_mutex_lock(&mx);
        for (int i = 0; i < VOICES; i++)
            V[i].s = -1;
        for (int i = 0; i < 8; i++)
            BQ[i].s = -1;
        pthread_mutex_unlock(&mx);
    }
    live = playing;
}
void fr0g_ar_snd_start(void) {
    if (started)
        return;
    started = true;
    for (int i = 0; i < VOICES; i++)
        V[i].s = -1;
    for (int i = 0; i < 8; i++)
        BQ[i].s = -1;
    pthread_t t;
    if (pthread_create(&t, NULL, player, NULL) == 0)
        pthread_detach(t);
    if (pthread_create(&t, NULL, beeper, NULL) == 0)
        pthread_detach(t);
}
