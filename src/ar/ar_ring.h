/* The game's sound on its way from the HUD process to the recorder: the last 1.4 s of it, in RAM. One writer, one reader, and neither ever waits.
 * A place in it belongs to a moment on the clock, so the reader can ask for what was playing then. Nothing playing = silence */
#ifndef AR_RING_H
#define AR_RING_H
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#define AR_RING_PATH  "/tmp/fr0g_snd.shm"
#define AR_RING_MAGIC 0x46524e31u
#define AR_RING_N     65536u   /* samples, one channel, 48 kHz */
typedef struct {
    uint32_t magic;
    volatile uint32_t seq;   /* odd while being written */
    volatile uint32_t w;     /* samples written so far */
    volatile uint32_t t;     /* when the last of them went in: microseconds, the lower half */
    volatile uint32_t live;
    int16_t s[AR_RING_N];
} ar_ring;
static inline ar_ring *ar_ring_open(const char *path) {
    const int fd = open(path, O_RDWR | O_CREAT, 0666);
    if (fd < 0)
        return NULL;
    void *p = ftruncate(fd, sizeof(ar_ring)) ? MAP_FAILED : mmap(NULL, sizeof(ar_ring), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (p == MAP_FAILED)
        return NULL;
    ar_ring *r = (ar_ring *)p;
    if (r->magic != AR_RING_MAGIC)
        memset(r, 0, sizeof *r), r->magic = AR_RING_MAGIC;
    return r;
}
static inline void ar_ring_mark(ar_ring *r, uint32_t w, uint32_t now, bool live) {
    r->seq++;
    __sync_synchronize();
    r->w = w, r->t = now, r->live = live;
    __sync_synchronize();
    r->seq++;
}
/* stereo in, both sides the same; NULL = silence */
static inline void ar_ring_put(ar_ring *r, const int16_t *stereo, int n, uint32_t now) {
    uint32_t w = r->w;
    for (int i = 0; i < n; i++, w++)
        r->s[w % AR_RING_N] = stereo ? stereo[2 * i] : 0;
    __sync_synchronize();
    ar_ring_mark(r, w, now, true);
}
/* n samples of what went in from the moment `when` on. at: the reader's own place, kept between calls so that it runs on smoothly */
static inline void ar_ring_get(const ar_ring *r, uint32_t *at, bool *has, uint32_t when, int16_t *out, int n) {
    uint32_t q, w = 0, t = 0;
    bool live = false, good = false;
    for (int k = 0; r && k < 50 && !good; k++) {
        q = r->seq;
        __sync_synchronize();
        w = r->w, t = r->t, live = r->live != 0;
        __sync_synchronize();
        good = !(q & 1) && q == r->seq;
    }
    memset(out, 0, (size_t)n * sizeof *out);
    if (!good || !live) {
        *has = false;
        return;
    }
    const uint32_t want = w + (uint32_t)(int32_t)((int64_t)(int32_t)(when - t) * 48 / 1000);
    const int32_t off = (int32_t)(want - *at);
    if (!*has || off > 2400 || off < -2400)
        *at = want, *has = true;
    int loud = 0;
    for (int i = 0; i < n; i++) {
        const int32_t behind = (int32_t)(w - (*at + (uint32_t)i));   /* 1 = the newest */
        if (behind > 0 && behind <= (int32_t)AR_RING_N - 4800)
            out[i] = r->s[(*at + (uint32_t)i) % AR_RING_N], loud |= out[i];
    }
    *at += (uint32_t)n;
    if (!loud)
        *at = want + (uint32_t)n;         /* nobody hears a step in silence */
    else if (off > 480 || off < -480)
        *at += off > 0 ? 1 : (uint32_t)-1;   /* the sound card's clock isn't quite ours */
}
#endif
