#include "ar_mus.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { RATE = 48000, CHIP = 49716, VOICES = 16, STEP = 16, TICK = RATE * 16 / 140, DRUMS = 15 };   /* TICK: a 140th of a second, in 16ths of a sample */
enum { OFF, ATTACK, DECAY, HOLD, RELEASE };
typedef struct { uint8_t trem, attack, sustain, wave, scale, level; } patch_op;   /* the chip's registers 20, 60, 80, e0, and the two halves of 40 */
typedef struct {
    uint32_t phase, inc;
    int32_t env;              /* how quiet, 3/16 dB steps, 16 bits after the point: 0 = loud, 511 = nothing */
    float up;                 /* attack: what is left of it after 16 samples */
    int32_t down, off, sus;   /* how much quieter 16 samples later: decaying, let go; and where it stays */
    int level;                /* the volume, in the same steps */
    uint8_t state, wave;
    bool trem, vib, stays;
} oper;
typedef struct {
    oper m, c;
    int fb, back[2];
    bool am, on;
    uint8_t ch, key, vel, drum;
    int note, tune;           /* tune: the second voice of an instrument is a little off */
    const uint8_t *def;       /* 16 bytes: modulator, feedback, carrier, how far the note is moved */
    uint32_t born;
} voice;
static uint16_t WAVE[4][1024];   /* minus the logarithm of the wave, 1/256 octaves; the top bit is its sign */
static uint16_t POW[256];
static uint8_t *song_b[AM_SONGS], *song_k[AM_SONGS];
static uint32_t song_n[AM_SONGS];
static bool brief;               /* the shareware's title is a jingle of nine seconds: once is enough */
static uint8_t VOL[128];         /* the driver's volume curve */
static voice V[VOICES];
static struct { uint8_t prog, vol, vel, bend; } CH[16];
static volatile int wanted = -1;
static int now = -1;
static uint32_t at, wait16, born, lfo;   /* where in the song, how long until the next note, a clock for the tremolo */

bool am_has(int s) { return s >= 0 && s < AM_SONGS && song_b[s]; }
int am_now(void) { return wanted; }
void am_play(int s) { wanted = am_has(s) ? s : -1; }
int am_open(aw_wads *w) {   /* each song with the instruments of the file it is from */
    static const struct { uint8_t song; const char *file, *name; } FROM[] = {
        {0, NULL, "D_E1M1"}, {1, NULL, "D_E1M2"}, {2, NULL, "D_E1M3"}, {3, NULL, "D_E1M4"}, {4, NULL, "D_E1M5"}, {5, NULL, "D_E1M6"}, {6, NULL, "D_E1M7"}, {7, NULL, "D_E1M8"}, {8, NULL, "D_E1M9"},
        {AM_TALLY, NULL, "D_INTER"}, {AM_TITLE, NULL, "D_DM2TTL"}, {AM_TITLE, NULL, "D_INTRO"}};   /* the eerie one: Doom II and The Plutonia Experiment have the very same. The shareware only has a jingle */
    int got = 0;
    for (unsigned i = 0; i < sizeof FROM / sizeof *FROM; i++) {
        const int s = FROM[i].song;
        uint8_t *b, *k = NULL;
        uint32_t n, kn;
        if (song_b[s] || !aw_raw(w, FROM[i].file, s == AM_TALLY ? "D_E1M1" : FROM[i].name, FROM[i].name, &b, &n)) continue;
        const uint32_t len = n < 16 ? 0 : (uint32_t)(b[4] | b[5] << 8), first = n < 16 ? 0 : (uint32_t)(b[6] | b[7] << 8);
        if (n < 16 || memcmp(b, "MUS\x1a", 4) || first < 16 || first >= n || !len || !aw_raw(w, FROM[i].file, FROM[i].name, "GENMIDI", &k, &kn)) { free(b); continue; }
        if (kn < 8 + 175 * 36 || memcmp(k, "#OPL_II#", 8)) { free(b), free(k); continue; }
        song_k[s] = k;
        for (int q = 0; q < AM_SONGS; q++)
            if (q != s && song_k[q] && song_k[q] != k && !memcmp(song_k[q], k, 8 + 175 * 36)) { free(k), song_k[s] = song_k[q]; break; }
        song_n[s] = first + len < n ? first + len : n, song_b[s] = b, got++;
        if (s == AM_TITLE) brief = !strcmp(FROM[i].name, "D_INTRO");
    }
    for (int i = 0; i < 1024; i++) {
        const float s = sinf(((float)(i & 511) + .5f) * (float)M_PI / 512);
        const int l = (int)(-log2f(s) * 256 + .5f), none = 0x1fff;
        WAVE[0][i] = (uint16_t)(l | (i & 512 ? 0x8000 : 0)), WAVE[1][i] = (uint16_t)(i & 512 ? none : l), WAVE[2][i] = (uint16_t)l, WAVE[3][i] = (uint16_t)(i & 256 ? none : l);
    }
    for (int i = 0; i < 256; i++) POW[i] = (uint16_t)(4084 * powf(2, -(float)i / 256) + .5f);
    for (int i = 0; i < 128; i++) VOL[i] = (uint8_t)(127 * log2f(1 + (float)i / 26) / log2f(1 + 127.0f / 26) + .5f);
    return got;
}

static int rate_of(int r, int ks) { return !r ? 0 : 4 * r + ks > 63 ? 63 : 4 * r + ks; }
static float speed(int rof) { return rof < 4 ? 0 : ldexpf(1 + (float)(rof & 3) / 4, (rof >> 2) - 13) * CHIP / RATE * STEP; }   /* steps quieter in 16 samples */
static void tune(voice *v) {   /* the note, the bend, and all that hangs on how high it is */
    static const uint8_t KSL[16] = {0, 32, 40, 45, 48, 51, 53, 55, 56, 58, 59, 60, 61, 62, 63, 64}, SHIFT[4] = {8, 1, 2, 0};
    static const float MULT[16] = {.5f, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 10, 12, 12, 15, 15};
    int ix = 64 + 32 * v->note + ((int)CH[v->ch].bend / 2 - 64) + v->tune;
    ix = ix < 0 ? 0 : ix;
    const int oct = ix / 384 > 7 ? 7 : ix / 384;
    const float f = 14.5569f * powf(2, (float)ix / 384);
    int num = (int)(f * 1048576 / CHIP / (float)(1 << oct));
    num = num > 1023 ? 1023 : num;
    int ksl = 4 * KSL[num >> 6] - 32 * (8 - oct);
    ksl = ksl < 0 ? 0 : ksl;
    const int ksv = oct << 1 | num >> 9;
    for (int k = 0; k < 2; k++) {
        const uint8_t *d = v->def + 7 * k;
        oper *o = k ? &v->c : &v->m;
        const int ks = d[0] & 0x10 ? ksv : ksv >> 2, a = rate_of(d[1] >> 4, ks);
        o->inc = (uint32_t)(f * MULT[d[0] & 15] * (4294967296.0f / RATE));
        o->up = a >= 60 ? 0 : powf(fmaxf(0, 1 - speed(a) / STEP / 8), STEP);
        o->down = (int32_t)(speed(rate_of(d[1] & 15, ks)) * 65536), o->off = (int32_t)(speed(rate_of(d[2] & 15, ks)) * 65536);
        o->sus = (d[2] >> 4 == 15 ? 31 : d[2] >> 4) * 16 << 16;
        o->wave = d[3] & 3, o->trem = d[0] & 0x80, o->vib = d[0] & 0x40, o->stays = d[0] & 0x20;
        const int full = VOL[v->vel] * 2 * (VOL[CH[v->ch].vol] + 1) >> 9, quiet = 63 - (full > 63 ? 63 : full);
        int tl = d[5] & 63;
        if (k) tl = quiet;                                           /* the driver sets the carrier by volume alone, */
        else if (v->am && tl != 63) tl = tl < quiet ? quiet : tl;    /* and the other one too where both are heard */
        o->level = 4 * tl + (ksl >> SHIFT[d[4] >> 6]);
    }
}
static void let_go(voice *v) {
    v->on = false;
    if (v->m.state) v->m.state = RELEASE;
    if (v->c.state) v->c.state = RELEASE;
}
static void press(int ch, int key, int vel) {
    const int ins = ch == DRUMS ? 128 + key - 35 : CH[ch].prog;
    if (ins < 0 || ins >= 175 || (ch == DRUMS && (key < 35 || key > 81))) return;
    const uint8_t *d = song_k[now] + 8 + 36 * ins;
    for (int k = 0; k < (d[0] & 4 ? 2 : 1); k++) {
        voice *v = &V[0];
        for (int i = 1; i < VOICES; i++) {   /* one that is silent, or fading, or else the oldest */
            voice *q = &V[i];
            const int a = !v->c.state ? 0 : !v->on ? 1 : 2, b = !q->c.state ? 0 : !q->on ? 1 : 2;
            if (b < a || (b == a && (a == 1 ? q->c.env > v->c.env : q->born < v->born))) v = q;
        }
        if (k && v->on) break;               /* not worth cutting another note off for the second half of an instrument */
        memset(v, 0, sizeof *v);
        v->def = d + 4 + 16 * k, v->ch = (uint8_t)ch, v->key = (uint8_t)key, v->vel = (uint8_t)vel, v->on = true, v->born = ++born;
        int note = d[0] & 1 ? d[3] : (ch == DRUMS ? 60 : key) + (int16_t)(v->def[14] | v->def[15] << 8);
        while (note < 0) note += 12;
        while (note > 95) note -= 12;
        v->note = note, v->tune = k ? d[2] / 2 - 64 : 0;
        v->fb = v->def[6] >> 1 & 7, v->am = v->def[6] & 1;
        v->m.env = v->c.env = 511 << 16, v->m.state = v->c.state = ATTACK;
        tune(v);
    }
}
static void again(int ch) { for (int i = 0; i < VOICES; i++) if (V[i].c.state && V[i].ch == ch) tune(&V[i]); }
static void start(void) {
    at = (uint32_t)(song_b[now][6] | song_b[now][7] << 8), wait16 = 0;
    for (int i = 0; i < 16; i++) CH[i].prog = 0, CH[i].vol = 100, CH[i].vel = 127, CH[i].bend = 128;
}
static void notes(void) {   /* everything up to the next pause */
    const uint8_t *b = song_b[now];
    const uint32_t n = song_n[now];
    for (int guard = 0; guard < 4096; guard++) {
        if (at + 3 > n && (at >= n || (b[at] >> 4 & 7) != 6)) { start(), wait16 = TICK * 70; return; }
        const uint8_t e = b[at++];
        const int ch = e & 15;
        switch (e >> 4 & 7) {
        case 0:
            for (int i = 0; i < VOICES; i++) if (V[i].on && V[i].ch == ch && V[i].key == (b[at] & 127)) let_go(&V[i]);
            at++;
            break;
        case 1:
            if (b[at] & 128) CH[ch].vel = b[at + 1] & 127;
            press(ch, b[at] & 127, CH[ch].vel), at += b[at] & 128 ? 2 : 1;
            break;
        case 2: CH[ch].bend = b[at++], again(ch); break;
        case 3:
            if (b[at] == 10 || b[at] == 11)
                for (int i = 0; i < VOICES; i++) if (V[i].ch == ch) let_go(&V[i]);
            at++;
            break;
        case 4:
            if (b[at] == 0) CH[ch].prog = b[at + 1] & 127;
            else if (b[at] == 3) CH[ch].vol = b[at + 1] > 127 ? 127 : b[at + 1], again(ch);
            at += 2;
            break;
        case 6:
            for (int i = 0; i < VOICES; i++) if (V[i].on) let_go(&V[i]);
            start();
            if (now == AM_TITLE && brief && wanted == now) wanted = -1, wait16 = TICK * 40;
            else wait16 = TICK;             /* and from the top. Never without a pause: a broken file must not hang the sound */
            return;
        default: break;
        }
        if (e & 128) {
            uint32_t t = 0;
            while (at < n) {
                t = t << 7 | (b[at] & 127);
                if (!(b[at++] & 128)) break;
            }
            if (t) { wait16 += (t > 14000 ? 14000 : t) * TICK; return; }
        }
    }
    wait16 = TICK;
}
static inline int32_t next_env(oper *o) {   /* 16 samples on */
    switch (o->state) {
    case ATTACK:
        o->env = (int32_t)((float)o->env * o->up);
        if (o->env < 1 << 16) o->env = 0, o->state = DECAY;
        break;
    case DECAY:
        o->env += o->down;
        if (o->env >= o->sus) o->env = o->sus, o->state = o->stays ? HOLD : RELEASE;
        break;
    case RELEASE: o->env += o->off; break;
    default: break;
    }
    if (o->env >= 511 << 16) o->env = 511 << 16, o->state = OFF;
    return o->env;
}
static inline int wave(const uint16_t *w, uint32_t ph, int32_t quiet) {   /* quiet: 1/256 octaves, 13 bits after the point */
    const uint32_t s = w[ph & 1023], l = (s & 0x7fff) + (uint32_t)(quiet >> 13);
    const int a = l >= 0x1000 ? 0 : POW[l & 255] >> (l >> 8);
    return s & 0x8000 ? -a : a;
}
static void sound(int32_t *out, int n) {   /* n <= 16 samples of all voices */
    static const int8_t VIB[8] = {0, 1, 2, 1, 0, -1, -2, -1};
    const uint32_t t = lfo;
    lfo += (uint32_t)n;
    const int tr = (int)(t / 62 % 210), trem = (tr < 105 ? tr : 209 - tr) >> 4, vib = VIB[t / 989 & 7];
    for (int i = 0; i < VOICES; i++) {
        voice *v = &V[i];
        if (!v->c.state && !(v->am && v->m.state)) continue;
        int32_t e[2], d[2];
        uint32_t inc[2];
        for (int k = 0; k < 2; k++) {
            oper *o = k ? &v->c : &v->m;
            const int32_t was = o->env, is = next_env(o);
            e[k] = was + ((o->level + (o->trem ? trem : 0)) << 16), d[k] = (is - was) / STEP;
            inc[k] = o->inc + (o->vib ? (uint32_t)((int32_t)(o->inc >> 9) * vib) : 0);
        }
        uint32_t pm = v->m.phase, pc = v->c.phase;
        const uint16_t *wm = WAVE[v->m.wave], *wc = WAVE[v->c.wave];
        int b0 = v->back[0], b1 = v->back[1];
        const int fb = v->fb ? 9 - v->fb : 31;
        for (int j = 0; j < n; j++, pm += inc[0], pc += inc[1], e[0] += d[0], e[1] += d[1]) {
            const int m = wave(wm, (pm >> 22) + (uint32_t)((b0 + b1) >> fb), e[0]);
            b1 = b0, b0 = m;
            out[j] += v->am ? m + wave(wc, pc >> 22, e[1]) : wave(wc, (pc >> 22) + (uint32_t)m, e[1]);
        }
        v->m.phase = pm, v->c.phase = pc, v->back[0] = b0, v->back[1] = b1;
    }
}
void am_mix(int32_t *sum, int n, int gain) {
    static int32_t low;
    while (n > 0) {
        int32_t o[STEP] = {0};
        const int c = n < STEP ? n : STEP, want = wanted;
        if (now >= 0) {
            while (wait16 < STEP * 16) {   /* to a third of a millisecond */
                notes();
                if (!wait16) wait16 = TICK;
            }
            wait16 -= (uint32_t)c * 16;
            sound(o, c);
        }
        if (want != now) {   /* the last of the old one fades in these few samples, then the new one starts afresh */
            for (int j = 0; j < c; j++) o[j] = o[j] * (c - 1 - j) / c;
            memset(V, 0, sizeof V), now = want;
            if (now >= 0) start();
        }
        for (int j = 0; j < c; j++) {
            low += (o[j] * 16 - low) * 11 >> 4;   /* the card's own output was no brighter than this */
            sum[j] += (low >> 4) * gain >> 8;
        }
        sum += c, n -= c;
    }
}
