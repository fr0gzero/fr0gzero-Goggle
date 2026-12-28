/*
 * fr0gOS live AR: the game's sound in the recording.
 *
 * The HUD process puts everything it plays into a ring in RAM as well (ar/ar_ring.h). A thread here takes it out by the clock, a block of 1024
 * at a time, packs it with the goggles' own AAC encoder and hands it to the file. There is always a packet, silence too, because the file
 * writer holds the picture back until it has the sound that goes with it.
 */
#include "fr0g_ar_rec.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <log/log.h>

#include "../ar/ar_ring.h"
#include "../ar/ar_share.h"
#include "../../lib/softwinner/include/middleware/media/LIBRARY/AudioLib/midware/encoding/include/aencoder.h"

#define RATE   48000
#define BLOCK  1024
#define LATE   60000   // microseconds. A shot is on the recorded picture this much after it went into the mixer (drawing, screen, video encoder)
#define BEHIND 40000   // and this long after that it is fetched, so that it is there for certain

static AudioEncoder *enc;
static ar_ring *ring;
static int loud;            // percent
static pthread_t thread;
static volatile bool run;
static bool on;
static void *ctx;
static ar_rec_clock clock_of;
static ar_rec_sink sink_to;
static uint32_t n_in, n_out, n_bad;

static bool encoder(void) {
    AudioEncConfig c;
    memset(&c, 0, sizeof c);
    c.nType = AUDIO_ENCODER_AAC_TYPE, c.nInSamplerate = c.nOutSamplerate = RATE, c.nInChan = c.nOutChan = 1, c.nBitrate = 96000, c.nSamplerBits = 16, c.nFrameStyle = 0;
    enc = CreateAudioEncoder();
    if (enc && InitializeAudioEncoder(enc, &c) != 0)
        DestroyAudioEncoder(enc), enc = NULL;
    return enc != NULL;
}
bool ar_rec_prepare(void) {
    struct stat st;
    if (on || enc)
        return enc != NULL;
    if (stat(AR_DIR, &st) != 0)
        return false;
    ar_room *room = calloc(1, sizeof *room);
    if (!room)
        return false;
    ar_room_load(room, AR_ROOM_PATH);
    loud = room->dvr_sound;
    free(room);
    if (loud <= 0)
        return false;
    if (!ring)
        ring = ar_ring_open(AR_RING_PATH);
    return ring && encoder();
}
int ar_rec_stream(FFPack_t *ff) {
    if (!enc)
        return -1;
    FFStreamParameters_t p;
    memset(&p, 0, sizeof p);
    p.mediaType = AVMEDIA_TYPE_AUDIO, p.codecId = AV_CODEC_ID_AAC, p.audio.sample_rate = RATE, p.audio.channels = 1, p.audio.bits_per_sample = 16;
    ff->ofmtContext->max_interleave_delta = 1000000;   // should the sound ever stop, the picture waits for it a second at most, not ten
    return ffpack_newAudioStream(ff, -1, &p);
}
static void *work(void *arg) {
    (void)arg;
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 5);
    int16_t pcm[BLOCK];
    uint32_t gen = 0, base = 0, at = 0;
    uint64_t in = 0, out = 0;
    uint32_t old = 0;   // packets still in the encoder that belong to the file before
    bool has = false;
    while (run) {
        uint32_t b = 0;
        const uint32_t g = clock_of(ctx, &b);
        if (!g) {
            usleep(5000);
            continue;
        }
        if (g != gen)   // a new file: it starts at nought
            gen = g, base = b, in = out = 0, has = false, old = n_in - n_out;
        const uint32_t due = base + (uint32_t)(in * BLOCK * 1000000 / RATE), now = (uint32_t)ar_now_us();
        const int32_t left = (int32_t)(due + BEHIND + BLOCK * 1000 / 48 - now);
        if (left > 0) {
            usleep((useconds_t)(left < 20000 ? left : 20000));
            continue;
        }
        ar_ring_get(ring, &at, &has, due - LATE, pcm, BLOCK);
        for (int i = 0; i < BLOCK; i++) {   // the jack plays it at a third, for the sake of his ears. In the file it may be twice that, with a soft ceiling
            int32_t x = pcm[i] * 2 * loud / 100;
            const int32_t a = x < 0 ? -x : x;
            if (a > 21000)   // below full, because packing it makes the peaks a little higher
                x = (x < 0 ? -1 : 1) * (21000 + (int32_t)((int64_t)(a - 21000) * 7000 / (a - 21000 + 7000)));
            pcm[i] = (int16_t)x;
        }
        in++, n_in++;
        if (WriteAudioStreamBuffer(enc, (char *)pcm, sizeof pcm) != 0)
            n_bad++;
        for (int k = 0; k < 4 && EncodeAudioStream(enc) == ERR_AUDIO_ENC_NONE; k++)
            ;
        char *p;
        unsigned size;
        long long pts;
        int id;
        while (RequestAudioFrameBuffer(enc, &p, &size, &pts, &id) == 0) {
            if (old)
                old--;
            else
                sink_to(ctx, (uint8_t *)p, (int)size, gen, out * BLOCK * 100000 / RATE), out++;
            n_out++;
            ReturnAudioFrameBuffer(enc, p, size, pts, id);
        }
    }
    return NULL;
}
void ar_rec_start(void *context, ar_rec_clock clock, ar_rec_sink sink) {
    if (on || !enc)
        return;
    ctx = context, clock_of = clock, sink_to = sink, n_in = n_out = n_bad = 0;
    run = true;
    on = pthread_create(&thread, NULL, work, NULL) == 0;
    if (!on)
        run = false;
}
void ar_rec_stop(void) {
    if (on) {
        run = false;
        pthread_join(thread, NULL);
        on = false;
        FILE *f = fopen(AR_DIR "/tap.txt", "a");
        if (f)
            fprintf(f, "game sound in the recording: %u blocks in, %u packets out, %u refused\n", n_in, n_out, n_bad), fclose(f);
    }
    if (enc)
        DestroyAudioEncoder(enc), enc = NULL;
}
