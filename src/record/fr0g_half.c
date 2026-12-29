/* A test, only when AR/try_half is on the card: can the camera hardware itself hand us the picture halved (480 x 360 of the middle 960 x 720)? The tracker works that out by hand now.
 * The chip has a second camera channel on the same input, with a scaler of its own. Twelve seconds, then it is closed again and AR/half.txt says how it went. */
#include "vi2venc.h"
#include "../ar/ar_share.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define SAY(...) do { fprintf(f, __VA_ARGS__), fprintf(f, "\n"), fflush(f); } while (0)
static pthread_t th;
static volatile bool run, on;
static int main_dev;
static void *half_proc(void *arg) {
    (void)arg;
    FILE *f = fopen(AR_DIR "/half.txt", "w");
    if (!f) return NULL;
    for (int i = 0; i < 30 && run; i++) usleep(100000);   // the recording has started by then
    const int dev = main_dev ? 0 : 1;
    VI_ATTR_S a;
    int r = AW_MPI_VI_CreateVipp(dev);
    SAY("camera channel %d beside %d: create %x", dev, main_dev, r);
    if (r == SUCCESS) {
        memset(&a, 0, sizeof a);
        a.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE, a.memtype = V4L2_MEMORY_MMAP;
        a.format.pixelformat = V4L2_PIX_FMT_NV21M, a.format.field = V4L2_FIELD_NONE, a.format.width = 480, a.format.height = 360;
        a.nbufs = 4, a.nplanes = 2, a.fps = 60, a.use_current_win = 1;
        const int r1 = AW_MPI_VI_SetVippAttr(dev, &a), r2 = r1 == SUCCESS ? AW_MPI_VI_EnableVipp(dev) : -1;
        SAY("set %x, enable %x", r1, r2);
        if (r2 == SUCCESS) {
            const int c1 = AW_MPI_VI_CreateVirChn(dev, 0, NULL), c2 = c1 == SUCCESS ? AW_MPI_VI_SetVirChnAttr(dev, 0, NULL) : -1, c3 = c2 == SUCCESS ? AW_MPI_VI_EnableVirChn(dev, 0) : -1;
            SAY("channel %x %x %x", c1, c2, c3);
            int got = 0, none = 0;
            uint64_t last = 0, gap = 0, start = ar_now_us();
            while (run && c3 == SUCCESS && ar_now_us() - start < 12000000u) {
                VIDEO_FRAME_INFO_S fr;
                memset(&fr, 0, sizeof fr);
                if (AW_MPI_VI_GetFrame(dev, 0, &fr, 200) != SUCCESS) { none++; continue; }
                const uint64_t t = ar_now_us();
                gap = last && t - last > gap ? t - last : gap, last = t;
                const uint8_t *y = (const uint8_t *)fr.VFrame.mpVirAddr[0];
                if (got == 0) SAY("first picture %d x %d, row %d, format %d, stamp %llu", (int)fr.VFrame.mWidth, (int)fr.VFrame.mHeight, (int)fr.VFrame.mStride[0], (int)fr.VFrame.mPixelFormat, (unsigned long long)fr.VFrame.mpts);
                if (got == 200 && y) {   // only numbers: how bright and how busy it is, so an empty or a repeated picture shows
                    long s = 0, e = 0;
                    for (int v = 1; v < 360; v++) for (int u = 1; u < 480; u++) s += y[v * 480 + u], e += abs(y[v * 480 + u] - y[v * 480 + u - 1]);
                    SAY("picture 200: mean %.1f, edges %.2f", s / 172000., e / 172000.);
                }
                if (got % 120 == 0 && got) {
                    ar_share *sh = ar_share_open();
                    SAY("%d pictures, stamp %llu, the tracker has had %u", got, (unsigned long long)fr.VFrame.mpts, sh ? (unsigned)sh->frames : 0);
                }
                got++;
                AW_MPI_VI_ReleaseFrame(dev, 0, &fr);
            }
            SAY("RESULT %d pictures in %.1f s, %d times none, longest gap %llu us", got, (double)(ar_now_us() - start) / 1e6, none, (unsigned long long)gap);
            if (c3 == SUCCESS) AW_MPI_VI_DisableVirChn(dev, 0);
            if (c1 == SUCCESS) AW_MPI_VI_DestoryVirChn(dev, 0);
            AW_MPI_VI_DisableVipp(dev);
        }
        AW_MPI_VI_DestoryVipp(dev);
    }
    SAY("closed again");
    fclose(f);
    return NULL;
}
void fr0g_half_start(int dev) {
    if (on || access(AR_DIR "/try_half", F_OK)) return;
    unlink(AR_DIR "/try_half"), sync();   // first of all: if this brings the recorder down, it happens once
    main_dev = dev, run = true;
    on = !pthread_create(&th, NULL, half_proc, NULL);
}
void fr0g_half_stop(void) {
    if (!on) return;
    run = false, pthread_join(th, NULL), on = false;
}
