#include "core/fr0g_note.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define SLOTS 6
static struct {
    char path[64], text[600];
} q[SLOTS];
static unsigned head, tail;   // written, saved
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t more = PTHREAD_COND_INITIALIZER;

static void *writer(void *arg) {
    pthread_mutex_lock(&mx);
    for (;;) {
        while (head == tail)
            pthread_cond_wait(&more, &mx);
        pthread_mutex_unlock(&mx);
        FILE *f = fopen(q[tail % SLOTS].path, "a");   // the slot stays ours until tail moves on
        if (f)
            fputs(q[tail % SLOTS].text, f), fclose(f);
        pthread_mutex_lock(&mx);
        tail++;
    }
    return arg;
}

void fr0g_note(const char *path, const char *fmt, ...) {
    static bool running;
    pthread_mutex_lock(&mx);
    if (!running) {
        pthread_t t;
        running = pthread_create(&t, NULL, writer, NULL) == 0;
        if (running)
            pthread_detach(t);
    }
    if (running && head - tail < SLOTS) {
        va_list a;
        va_start(a, fmt);
        snprintf(q[head % SLOTS].path, sizeof(q[0].path), "%s", path);
        vsnprintf(q[head % SLOTS].text, sizeof(q[0].text), fmt, a);
        va_end(a);
        head++;
        pthread_cond_signal(&more);
    }
    pthread_mutex_unlock(&mx);
}
