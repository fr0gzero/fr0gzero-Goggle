/* Where does the processor time go? A file called fr0g_prof in /tmp starts it: for ten seconds the kernel taps whichever thread is working on the shoulder, 100 times for
 * every second of processor time used, and its place in the program is written down. Threads that sleep are left alone and nobody is ever stopped from outside. Then
 * the list goes to /tmp/prof_<name>.txt. Without the file it is one look at /tmp every few seconds */
#ifndef AR_PROF_H
#define AR_PROF_H
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <ucontext.h>
#include <unistd.h>
#define AR_PROF_N 4096
static struct { uint32_t pc, lr; int tid; } ar_prof_at[AR_PROF_N];
static volatile int ar_prof_n, ar_prof_on;
static void ar_prof_tick(int sig, siginfo_t *si, void *u) {
    (void)sig, (void)si;
    const int e = errno, i = __sync_fetch_and_add(&ar_prof_n, 1);
    if (i < AR_PROF_N) {
#ifdef __arm__
        const ucontext_t *c = (const ucontext_t *)u;
        ar_prof_at[i].pc = (uint32_t)c->uc_mcontext.arm_pc, ar_prof_at[i].lr = (uint32_t)c->uc_mcontext.arm_lr;
#else
        (void)u;
#endif
        ar_prof_at[i].tid = (int)syscall(SYS_gettid);
    }
    errno = e;
}
/* now: seconds. Call it every second or so, always from the same thread */
static void ar_prof_step(const char *name, uint32_t now) {
    static uint32_t since;
    if (!ar_prof_on) {
        char go[64];
        snprintf(go, sizeof go, "/tmp/fr0g_prof_%s", name);
        if (access(go, F_OK)) return;
        unlink(go);
        struct sigaction a;
        memset(&a, 0, sizeof a), a.sa_sigaction = ar_prof_tick, a.sa_flags = SA_SIGINFO | SA_RESTART, sigemptyset(&a.sa_mask);
        ar_prof_n = 0;
        const struct itimerval t = {{0, 10000}, {0, 10000}};
        if (sigaction(SIGPROF, &a, NULL) || setitimer(ITIMER_PROF, &t, NULL)) return;
        ar_prof_on = 1, since = now;
    } else if (now - since >= 10) {
        const struct itimerval t = {{0, 0}, {0, 0}};
        setitimer(ITIMER_PROF, &t, NULL), ar_prof_on = 0;   /* the handler stays: one more may be on its way */
        char to[64], line[256];
        snprintf(to, sizeof to, "/tmp/prof_%s.txt", name);
        FILE *f = fopen(to, "w"), *m = fopen("/proc/self/maps", "r");
        if (f) {
            fprintf(f, "PROF %s %d looks in %u s\n", name, ar_prof_n, now - since);
            while (m && fgets(line, sizeof line, m)) if (strstr(line, "r-xp")) fputs(line, f);
            for (int i = 0; i < ar_prof_n && i < AR_PROF_N; i++) fprintf(f, "%d %x %x\n", ar_prof_at[i].tid, ar_prof_at[i].pc, ar_prof_at[i].lr);
            fprintf(f, "PROF END\n"), fclose(f);
        }
        if (m) fclose(m);
    }
}
#endif
