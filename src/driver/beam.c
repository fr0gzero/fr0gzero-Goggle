/* The timing controller keeps the row it is at in its register 0xFC: TCON_LCD in bits 16 to 27, TCON_TV in bits 0 to 11. The kernel's own display driver reads this very register at every
 * picture (tcon_get_cur_line), so reading it changes nothing. Which of the two drives the picture shows by which one moves. Addresses: device tree, disp@01000000 */
#include "beam.h"
#include <fcntl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
static volatile const uint32_t *reg;
static int shift, total;
static uint64_t us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
}
static int rows(int top) { return top > 700 && top < 760 ? 750 : top > 1050 && top < 1130 ? 1125 : top + 1; }
bool beam_open(void) {
    static const uint32_t at[2] = {0x06511000u, 0x06515000u};
    if (reg)
        return true;
    const int fd = open("/dev/mem", O_RDONLY | O_SYNC);
    if (fd < 0)
        return false;
    for (int k = 0; k < 2 && !reg; k++) {
        void *p = mmap(NULL, 4096, PROT_READ, MAP_SHARED, fd, (off_t)at[k]);
        if (p == MAP_FAILED)
            continue;
        volatile const uint32_t *r = (volatile const uint32_t *)((const char *)p + 0xFC);
        int top = 0, moves = 0, was = -1;
        const int sh = k ? 0 : 16;
        for (int i = 0; i < 200; i++) {   // 40 ms, once: the highest row seen tells how many there are
            const int now = (int)(*r >> sh & 0xfff);
            moves += now != was, was = now, top = now > top ? now : top;
            usleep(200);
        }
        if (moves > 50 && top > 400)
            reg = r, shift = sh, total = rows(top);
        else
            munmap(p, 4096);
    }
    close(fd);
    return reg != NULL;
}
bool beam_next(uint64_t *next, uint32_t *period) {
    static double base, T;   // a start, and the time between two
    static int last_r = -1, top, looks, good;
    if (!reg)
        return false;
    const int r = (int)(*reg >> shift & 0xfff);
    const double t = (double)us();
    top = r > top ? r : top;
    if (++looks >= 400) {   // PAL, NTSC and the menu have different pictures
        if (top > 400 && rows(top) != total && (top > total || top < total * 3 / 4))
            total = rows(top), good = 0;
        looks = top = 0;
    }
    if (r >= total)
        return false;
    static int first_r = -1;   // the first look at this picture
    static double first_t;
    if (first_r < 0 || r < last_r || t - first_t > 45000)
        first_r = r, first_t = t;
    else if (r > first_r + 300) {   // far enough down the same one: how long is all of it
        const double one = (t - first_t) * total / (r - first_r);
        if (one > 9000 && one < 45000 && (T == 0 || one > T * 1.02 || one < T * .98))
            T = one, good = 0;
        first_r = r, first_t = t;
    }
    last_r = r;
    if (T == 0)
        return false;
    const double started = t - r * T / total;
    if (!good || t - base > 1e6)
        base = started, good = 1;
    else {
        const double k = (double)(long long)((started - base) / T + .5), want = base + k * T, off = started - want;
        if (off > 600 || off < -600)
            base = started, good = 1;
        else {
            base = want + .1 * off;
            if (k > 0)
                T += .02 * off / k;
            good += good < 1000;
        }
    }
    *next = (uint64_t)(base + T * (1 + (double)(long long)((t - base) / T))), *period = (uint32_t)(T + .5);
    return good > 60;
}
