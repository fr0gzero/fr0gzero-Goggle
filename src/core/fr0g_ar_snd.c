/*
 * fr0gOS live AR: sounds. A small mixer and a thread that feeds the sound card (48 kHz stereo).
 *
 * The recordings go to the headphone jack only: the goggles' own beeper has one note and sounded bad, so the game leaves it
 * alone. The sound library is looked up while running, so the HUD still starts if it isn't there, and nothing in here is ever
 * waited for by the drawing or the HUD.
 * What happened is written to /mnt/extsd/AR/sound.txt.
 */
#include "fr0g_ar_snd.h"

#include <dlfcn.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

#include "ar/ar_cast.h"
#include "ar/ar_mus.h"
#include "ar/ar_ring.h"
#include "ar/ar_share.h"
#include "ar/ar_tally.h"
#include "ar/ar_wad.h"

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
} SND[ARS_KINDS + 64];   // from AR/sounds.bin on the card (the app has no room for them); n = 0 until loaded. Then the voices of Doom's monsters
static int8_t say_at[A_COUNT][ARM_KINDS];   // which of those is whose; 0 = none
static int saw_at;
static volatile bool doom;
static voice V[VOICES];
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static volatile bool live;
static volatile uint32_t wanted;   // ms: the game was last ready to be played
static bool started, music_rec;
static int music, the_boss;        // music: of 256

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
void fr0g_ar_snd_play(ar_sound s, int delay_ms, float volume) {
    if (!live || s < 0 || s >= (int)(sizeof SND / sizeof *SND))
        return;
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
static void ceiling(const int32_t *sum, int16_t *out, int n) {   // a soft one, so a blast on top of a scream doesn't crackle
    for (int f = 0; f < n; f++) {
        int32_t x = sum[f];
        const int32_t a = x < 0 ? -x : x;
        if (a > 22000)
            x = (x < 0 ? -1 : 1) * (22000 + (int32_t)((int64_t)(a - 22000) * 10000 / (a - 22000 + 10000)));
        out[2 * f] = out[2 * f + 1] = (int16_t)x;
    }
}
void fr0g_ar_snd_mix(int16_t *out, int16_t *rec, int frames) {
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
        if (rec && !music_rec)
            ceiling(sum, rec, n);
        am_mix(sum, n, music);
        ceiling(sum, out, n);
        if (rec) {
            if (music_rec)
                memcpy(rec, out, (size_t)n * 4);
            rec += 2 * n;
        }
        out += 2 * n, frames -= n;
    }
}

bool fr0g_ar_snd_load(const char *path) {
    static int8_t all[480000];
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

// Doom's own sounds, where there is a Doom file on the card. Lists: the first one it has counts, since the shareware hasn't got them all
static void take_doom(void) {
    static const char *const DIRS[] = {AR_DIR, "/mnt/extsd"};
    static const struct { ar_sound s; const char *name[3]; } OWN[] = {
        {ARS_SHOT, {"DSSHOTGN"}}, {ARS_RACK, {"DSSGCOCK"}}, {ARS_THUD, {"DSPUNCH"}}, {ARS_HURT, {"DSPOPAIN"}}, {ARS_DIE, {"DSPODTH1"}}, {ARS_BURST, {"DSSLOP"}}, {ARS_SPOT, {"DSBGSIT1"}},
        {ARS_GOT, {"DSITEMUP"}}, {ARS_EMPTY, {"DSNOWAY"}}, {ARS_GAT, {"DSPISTOL"}}, {ARS_TELE, {"DSTELEPT"}}, {ARS_FIRE, {"DSFIRSHT"}}, {ARS_BOOM, {"DSFIRXPL"}}, {ARS_PAIN, {"DSPLPAIN"}},
        {ARS_GUN, {"DSWPNUP"}}, {ARS_LAUNCH, {"DSRLAUNC"}}, {ARS_BLAST, {"DSBAREXP", "DSRXPLOD"}}, {ARS_BURN, {"DSFLAME"}}, {ARS_SUPER, {"DSDSHTGN", "DSSHOTGN"}}, {ARS_OPEN, {"DSDBOPN"}}, {ARS_LOAD, {"DSDBLOAD"}},
        {ARS_SHUT, {"DSDBCLS"}}, {ARS_PLASMA, {"DSPLASMA"}}, {ARS_BFG, {"DSBFG"}}, {ARS_BIG, {"DSRXPLOD"}}, {ARS_GATE, {"DSTINK"}}, {ARS_LAP, {"DSGETPOW"}}};
    static const struct { uint8_t who; const char *name[ARM_KINDS]; } VOICE[] = {   // sees you, is hurt, dies, attacks, bites
        {A_ZOMBIE, {"DSPOSIT1", "DSPOPAIN", "DSPODTH1", "DSPISTOL"}},         {A_SHOT, {"DSPOSIT2", "DSPOPAIN", "DSPODTH2", "DSSHOTGN"}},
        {A_HEAVY, {"DSPOSIT3", "DSPOPAIN", "DSPODTH3", "DSSHOTGN"}},          {A_SS, {"DSSSSIT", "DSPOPAIN", "DSSSDTH", "DSSHOTGN"}},
        {A_IMP, {"DSBGSIT1", "DSPOPAIN", "DSBGDTH1", "DSFIRSHT", "DSCLAW"}},  {A_DEMON, {"DSSGTSIT", "DSDMPAIN", "DSSGTDTH", "DSSGTATK", "DSSGTATK"}},
        {A_SOUL, {"DSSKLATK", "DSDMPAIN", "DSFIRXPL", "DSSKLATK", "DSSKLATK"}}, {A_CACO, {"DSCACSIT", "DSDMPAIN", "DSCACDTH", "DSFIRSHT", "DSCLAW"}}, {A_KNIGHT, {"DSKNTSIT", "DSDMPAIN", "DSKNTDTH", "DSFIRSHT", "DSCLAW"}},
        {A_BARON, {"DSBRSSIT", "DSDMPAIN", "DSBRSDTH", "DSFIRSHT", "DSCLAW"}}, {A_ARACH, {"DSBSPSIT", "DSDMPAIN", "DSBSPDTH", "DSPLASMA"}},
        {A_REVENANT, {"DSSKESIT", "DSPOPAIN", "DSSKEDTH", "DSSKEATK", "DSSKEPCH"}}, {A_MANCUBUS, {"DSMANSIT", "DSMNPAIN", "DSMANDTH", "DSFIRSHT"}},
        {A_VILE, {"DSVILSIT", "DSVIPAIN", "DSVILDTH", "DSVILATK"}},           {A_CYBER, {"DSCYBSIT", "DSDMPAIN", "DSCYBDTH", "DSRLAUNC"}},
        {A_SPIDER, {"DSSPISIT", "DSDMPAIN", "DSSPIDTH", "DSSHOTGN"}}};
    aw_wads *w = aw_open(DIRS, 2);
    if (!w)
        return;
    int8_t *v;
    int n, rate, got = 0, next = ARS_KINDS;
    for (unsigned i = 0; i < sizeof OWN / sizeof *OWN; i++)
        for (int k = 0; k < 3 && OWN[i].name[k]; k++)
            if (aw_sound(w, OWN[i].name[k], &v, &n, &rate)) {
                SND[OWN[i].s].v = v, SND[OWN[i].s].rate = rate, SND[OWN[i].s].n = n, got++;
                break;
            }
    static char had[64][9];
    for (unsigned i = 0; i < sizeof VOICE / sizeof *VOICE; i++)
        for (int k = 0; k < ARM_KINDS; k++) {
            const char *name = VOICE[i].name[k];
            int at = ARS_KINDS;
            if (!name)
                continue;
            while (at < next && strcmp(had[at - ARS_KINDS], name))
                at++;
            if (at == next) {
                if (next - ARS_KINDS >= 63 || !aw_sound(w, name, &v, &n, &rate))
                    continue;
                SND[at].v = v, SND[at].rate = rate, SND[at].n = n, strcpy(had[at - ARS_KINDS], name), next++, got++;
            }
            say_at[VOICE[i].who][k] = (int8_t)at;
        }
    if (aw_sound(w, "DSSAWHIT", &v, &n, &rate))
        SND[next].v = v, SND[next].rate = rate, SND[next].n = n, saw_at = next, got++;
    const int songs = am_open(w);
    const bool tally = at_load(w, AR_DIR "/scores.txt", the_boss);
    note("%d of Doom's sounds and %d of its songs from %s%s", got, songs, aw_names(w), tally ? "" : ", but not the pictures for the end of a level: is DOOM1.WAD there?");
    aw_close(w);
    doom = true;
}
bool fr0g_ar_snd_doom(void) { return doom; }
bool fr0g_ar_snd_voice(int actor, ar_voice v, int delay_ms, float volume) {
    if (actor <= 0 || actor >= A_COUNT || !say_at[actor][v])
        return false;
    fr0g_ar_snd_play((ar_sound)say_at[actor][v], delay_ms, volume);
    return true;
}
void fr0g_ar_snd_saw(void) { fr0g_ar_snd_play(saw_at ? (ar_sound)saw_at : ARS_GAT, 0, 150); }

typedef struct {
    int (*open)(void **, const char *, int, int);
    int (*set_params)(void *, int, int, unsigned, unsigned, int, unsigned);
    long (*writei)(void *, const void *, unsigned long);
    int (*recover)(void *, int, int);
    int (*close)(void *);
    const char *(*strerror)(int);
} alsa;
static bool held(void) { return wanted && (int32_t)((uint32_t)(ar_now_us() / 1000) - wanted) < 5000; }
static void route(bool on) {   // the HUD leaves the game's path to the jack muted while flying; the line input stays as it was
    if (system(on ? "(/mnt/app/script/audio_sel.sh out_on; /mnt/app/script/audio_sel.sh out_dac_on; amixer cset name='DACL Mixer AIF1DA0L Switch' 1; amixer cset name='DACR Mixer AIF1DA0R Switch' 1) > /dev/null 2>&1"
                  : "/mnt/app/script/audio_sel.sh out_dac_off > /dev/null 2>&1") != 0)
        note("the sound switches answered with an error (%s)", on ? "on" : "off");
}
static void *player(void *arg) {
    (void)arg;
    if (!fr0g_ar_snd_load(AR_DIR "/sounds.bin")) {
        note("no recordings on the card, no sound");
        return NULL;
    }
    take_doom();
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
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), -7);   // hardly any work, but it has to be done in time
    static const char *const DEV[] = {"hw:audiocodec", "plughw:audiocodec", "default"};
    static int16_t buf[2 * CHUNK], rec[2 * CHUNK];
    int told = 0;
    ar_ring *ring = ar_ring_open(AR_RING_PATH);   // the recorder takes it from here
    for (;;) {
        while (!live && !held())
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
        if (ring)
            for (int i = 0; i < 20; i++)   // what was in there before is over
                ar_ring_put(ring, NULL, CHUNK, (uint32_t)ar_now_us());
        while ((live || held()) && bad < 20) {   // it stays open between two monsters: opening it takes four commands, half a second of a core, and the first shot was over by then
            fr0g_ar_snd_mix(buf, rec, CHUNK);
            if (ring)
                ar_ring_put(ring, rec, CHUNK, (uint32_t)ar_now_us());
            const long w = a.writei(pcm, buf, CHUNK);
            if (w >= 0)
                bad = 0;
            else
                a.recover(pcm, (int)w, 1), bad++, usleep(10000);
        }
        if (bad >= 20)
            note("the sound card stopped taking sound"), sleep(3);
        if (ring)
            ar_ring_mark(ring, ring->w, (uint32_t)ar_now_us(), false);
        a.close(pcm);
        route(false);
    }
    return NULL;
}
void fr0g_ar_snd_ready(void) { wanted = (uint32_t)(ar_now_us() / 1000) | 1; }
void fr0g_ar_snd_live(bool playing) {
    if (playing && !live) {
        pthread_mutex_lock(&mx);
        for (int i = 0; i < VOICES; i++)
            V[i].s = -1;
        pthread_mutex_unlock(&mx);
    }
    live = playing;
}
void fr0g_ar_snd_music(int song) { am_play(song); }
void fr0g_ar_snd_volume(int loud) { music = loud * 225 / 100; }
void fr0g_ar_snd_start(int loud, bool dvr_music, int boss) {
    if (started)
        return;
    started = true, music = loud * 225 / 100, music_rec = dvr_music, the_boss = boss;
    for (int i = 0; i < VOICES; i++)
        V[i].s = -1;
    pthread_t t;
    if (pthread_create(&t, NULL, player, NULL) == 0)
        pthread_detach(t);
}
