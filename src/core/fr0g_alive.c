#include "core/fr0g_alive.h"
#include "core/fr0g_packet.h"

volatile uint32_t fr0g_beat[ALIVE_N];

#ifdef EMULATOR_BUILD
void fr0g_alive_crash(void) {}
void fr0g_alive_start(void) {}
#else
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

#include "core/app_state.h"
#include "core/common.hh"
#include "core/dvr.h"
#include "core/fr0g_hud_int.h"
#include "core/fr0g_hud.h"
#include "driver/dm5680.h"

#define OUT "/mnt/extsd/AR/alive.txt"
#define CRASH "/mnt/extsd/AR/crash.txt"

extern volatile float fr0g_radio_ch[16];
extern char __executable_start, etext;

// only what is allowed inside a signal handler: no printf, no files of the C library
static char *put(char *p, const char *s) {
    while (*s)
        *p++ = *s++;
    return p;
}
static char *hex(char *p, uint32_t v) {
    *p++ = ' ';
    for (int i = 28; i >= 0; i -= 4)
        *p++ = "0123456789abcdef"[v >> i & 15];
    return p;
}
static void died(int sig, siginfo_t *si, void *ctx) {   // the handler is one-shot: going back runs into the same thing again, and then the program ends as it always did
    static char b[1400];
    char name[17] = {0}, *p = b;
    const ucontext_t *u = ctx;
    const uint32_t sp = (uint32_t)u->uc_mcontext.arm_sp, *s = (const uint32_t *)(sp & ~3u);
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    prctl(PR_GET_NAME, name);
    p = put(p, "DIED fr0gOS " FR0G_VERSION " signal, second, address, pc, lr, sp:");
    p = hex(p, (uint32_t)sig), p = hex(p, (uint32_t)t.tv_sec), p = hex(p, (uint32_t)(uintptr_t)si->si_addr);
    p = hex(p, (uint32_t)u->uc_mcontext.arm_pc), p = hex(p, (uint32_t)u->uc_mcontext.arm_lr), p = hex(p, sp);
    p = put(p, " beats:");
    for (int i = 0; i < ALIVE_N; i++)
        p = hex(p, fr0g_beat[i]);
    p = put(p, "\n");
    int f = open(CRASH, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (f < 0)
        return;
    (void)!write(f, b, (size_t)(p - b));
    fsync(f);   // the stack comes after: reading it could fail too
    p = put(b, "from:");
    for (int i = 0, n = 0; i < 400 && n < 40; i++)
        if (s[i] >= (uint32_t)(uintptr_t)&__executable_start && s[i] < (uint32_t)(uintptr_t)&etext)
            p = hex(p, s[i]), n++;
    p = put(p, "\n");
    (void)!write(f, b, (size_t)(p - b));
    fsync(f), close(f);
}
void fr0g_alive_crash(void) {
    struct sigaction a;
    memset(&a, 0, sizeof(a));
    a.sa_sigaction = died, a.sa_flags = SA_SIGINFO | (int)SA_RESETHAND;
    static const int S[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT};
    for (unsigned i = 0; i < sizeof(S) / sizeof(*S); i++)
        sigaction(S[i], &a, NULL);
}

// PC video copies only. The existing background logger publishes a short-lived
// snapshot in RAM. Never wait for it in the picture, radio or recorder threads.
// A stalled logger or main loop stops granting permission for further chunks.
#define COPY_STATE "/tmp/fr0g_copy.state"
static void copy_status(void) {
    static uint32_t last_main;
    static time_t last_progress, last_busy;
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0)
        return;
    const uint32_t main_count = fr0g_beat[ALIVE_MAIN];
    if (main_count != last_main) {
        last_main = main_count;
        last_progress = now.tv_sec;
    }
    // Receivers with no fresh arm bit can still have live pictures. Block
    // copies even in that state and hold across a short signal dropout.
    if (dvr_is_recording || record_pending || (D.flags & 1) ||
        fr0g_hud_in_view() || rx_status[0].rx_valid || rx_status[1].rx_valid)
        last_busy=now.tv_sec;
    const bool busy = now.tv_sec-last_busy<4;
    const bool healthy = g_sdcard_enable && last_progress && now.tv_sec - last_progress < 2;
    char path[] = COPY_STATE ".XXXXXX", buf[64];
    const int len = snprintf(buf, sizeof buf, "%ld %s\n", (long)now.tv_sec, busy ? "busy" : healthy ? "idle" : "unknown");
    const int fd = mkstemp(path);
    if (fd < 0)
        return;
    const bool written = write(fd, buf, (size_t)len) == len;
    if (close(fd) != 0 || !written || rename(path, COPY_STATE) != 0)
        unlink(path);
}

static void *alive(void *arg) {
    uint32_t was[ALIVE_N] = {0};
    for (int n = 0;; n++) {
        FILE *f = fopen(OUT, "a");
        if (f) {
            struct timespec t;
            clock_gettime(CLOCK_MONOTONIC, &t);
            if (!n)
                fprintf(f, "---- fr0gOS " FR0G_VERSION " started\n");
            const uint32_t age = fr0g_rs_age();
            const unsigned packets = fr0g_beat[ALIVE_PACKET]-was[ALIVE_PACKET];
            const bool signal=rx_status[0].rx_valid || rx_status[1].rx_valid;
            const char *feed=fr0g_feed_name(signal,fr0g_beat[ALIVE_OSD]-was[ALIVE_OSD],packets);
            fprintf(f, "%ld s | main %u, watch %u, HUD %u, game %u, OSD rows %u | screen %d, source %d, signal %d %d, recording %d, card %d | radio %d ms ago, trigger %.2f, %s | HD feed %s, packets %u\n", (long)t.tv_sec,
                    fr0g_beat[0] - was[0], fr0g_beat[1] - was[1], fr0g_beat[2] - was[2], fr0g_beat[3] - was[3], fr0g_beat[4] - was[4], (int)g_app_state, (int)g_source_info.source,
                    rx_status[0].rx_valid, rx_status[1].rx_valid, (int)dvr_is_recording, (int)g_sdcard_enable, age > 999999 ? -1 : (int)age, (double)fr0g_radio_ch[8], !signal || !packets ? "HD arm state unknown" : D.flags & 1 ? "armed" : "not armed", feed, packets);
            fclose(f);
        }
        for (int i = 0; i < ALIVE_N; i++)
            was[i] = fr0g_beat[i];
        for (int j = 0; j < (n < 6 ? 8 : 20); ++j) {
            copy_status();
            usleep(250000);
        }
    }
    return arg;
}
void fr0g_alive_start(void) {
    pthread_t t;
    if (pthread_create(&t, NULL, alive, NULL) == 0)
        pthread_detach(t);
}
#endif
