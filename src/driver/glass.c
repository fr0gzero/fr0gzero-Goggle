#include "glass.h"
#if HDZGOGGLE2 && !defined(EMULATOR_BUILD)
#include <fcntl.h>
#include <pthread.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <log/log.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t s32;
typedef int64_t s64;
#include "sunxi_display2.h"

#define BYTES (GLASS_W * GLASS_H_ * 4)
#define CODE_W 24
#define CODE_H 4      /* the last row stays clear: the chip wants four */
#define CODE_ROWS 3
struct ion_alloc { size_t len, align; unsigned heap, flags; int handle; };
struct ion_handle_fd { int handle, fd; };
struct ion_handle_only { int handle; };
struct ion_custom { unsigned cmd; unsigned long arg; };
struct ion_phys { int handle; unsigned addr, size; };
struct ion_range { long start, end; };
#define ION(n, t) _IOWR('I', n, t)

static struct { uint8_t *v; uint32_t p; } pane[3];
static int ion = -1, disp = -1, back;
static bool open_, shown, held;
static struct disp_layer_config cfg[2];
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;

static bool make(int k) {
    struct ion_alloc a = {(BYTES + 4096 + 4095) & ~4095u, 4096, 1u << 2, 3 /* cached, and flushed by hand */, 0};
    if (ioctl(ion, ION(0, struct ion_alloc), &a))
        return false;
    struct ion_handle_fd f = {a.handle, -1};
    struct ion_phys p = {a.handle, 0, 0};
    struct ion_custom c = {7, (unsigned long)&p};
    bool ok = !ioctl(ion, ION(4, struct ion_handle_fd), &f) && !ioctl(ion, ION(6, struct ion_custom), &c) && p.addr;
    if (ok) {
        void *v = mmap(NULL, a.len, PROT_READ | PROT_WRITE, MAP_SHARED, f.fd, 0);
        ok = v != MAP_FAILED;
        if (ok)
            pane[k].v = v, pane[k].p = p.addr, memset(v, 0, a.len);
    }
    if (!ok) {
        struct ion_handle_only h = {a.handle};
        ioctl(ion, ION(1, struct ion_handle_only), &h);
    }
    return ok;
}
static bool flush(uint8_t *from, uint8_t *to) {
    struct ion_range r = {(long)from, (long)to};
    return !ioctl(ion, 5, &r);
}
static bool send(void) {
    unsigned long a[4] = {0, (unsigned long)cfg, 2, 0};
    return !ioctl(disp, DISP_LAYER_SET_CONFIG, a);
}
bool glass_open(void) {
    if (open_)
        return true;
    ion = open("/dev/ion", O_RDWR), disp = open("/dev/disp", O_RDWR);
    bool ok = ion >= 0 && disp >= 0;
    for (int k = 0; k < 3 && ok; k++)
        ok = make(k) && flush(pane[k].v, pane[k].v + BYTES + 4096);
    struct disp_layer_config q;
    memset(&q, 0, sizeof q), q.channel = 2;
    unsigned long a[4] = {0, (unsigned long)&q, 1, 0};
    ok = ok && !ioctl(disp, DISP_LAYER_GET_CONFIG, a);   // the HUD's own layer: ours is like it, but above it and see-through pixel by pixel
    if (!ok) {
        LOGE("glass: not to be had (ion %d, disp %d)", ion, disp);
        for (int k = 0; k < 3; k++)
            if (pane[k].v)
                munmap(pane[k].v, (BYTES + 4096 + 4095) & ~4095u), pane[k].v = NULL;
        if (ion >= 0)
            close(ion);   // and with it whatever was handed out
        if (disp >= 0)
            close(disp);
        ion = disp = -1;
        return false;
    }
    for (int i = 0; i < 2; i++) {
        struct disp_layer_config *c = &cfg[i];
        *c = q;
        const int w = i ? CODE_W : GLASS_W, h = i ? CODE_H : GLASS_H_;
        c->channel = 3, c->layer_id = (unsigned)i, c->enable = 0;
        c->info.zorder = (unsigned char)(20 + i), c->info.alpha_mode = 0;
        c->info.fb.format = DISP_FORMAT_ARGB_8888;
        c->info.fb.size[0].width = (unsigned)w, c->info.fb.size[0].height = (unsigned)h;
        c->info.fb.crop.x = c->info.fb.crop.y = 0;
        c->info.fb.crop.width = (unsigned long long)w << 32, c->info.fb.crop.height = (unsigned long long)h << 32;
        c->info.screen_win.x = GLASS_X, c->info.screen_win.y = 0, c->info.screen_win.width = (unsigned)w, c->info.screen_win.height = (unsigned)h;
    }
    LOGI("glass: three pictures at %x %x %x", pane[0].p, pane[1].p, pane[2].p);
    return open_ = true;
}
int glass_back(void) { return back; }
uint32_t *glass_row(int y) { return (uint32_t *)pane[back].v + y * GLASS_W; }
bool glass_show(int y0, int y1, int shift, int code_x, int code_y, const uint32_t *code) {
    if (!open_)
        return false;
    bool ok = true;
    if (y1 > y0)
        ok = flush(pane[back].v + y0 * GLASS_W * 4, pane[back].v + y1 * GLASS_W * 4);
    if (code)
        memcpy(pane[back].v + BYTES, code, CODE_W * CODE_ROWS * 4), ok &= flush(pane[back].v + BYTES, pane[back].v + BYTES + CODE_W * CODE_H * 4);
    pthread_mutex_lock(&mx);
    if (!held) {
        cfg[0].enable = 1, cfg[0].info.fb.addr[0] = pane[back].p, cfg[0].info.screen_win.x = GLASS_X + shift;
        cfg[1].enable = code != NULL, cfg[1].info.fb.addr[0] = pane[back].p + BYTES, cfg[1].info.screen_win.x = code_x, cfg[1].info.screen_win.y = code_y;
        ok &= send();
        shown = true;
        back = (back + 1) % 3;
    }
    pthread_mutex_unlock(&mx);
    return ok;
}
static void hide(void) {
    if (!shown)
        return;
    cfg[0].enable = cfg[1].enable = 0;
    send();
    shown = false;
}
void glass_hide(void) {
    if (!open_ || !shown)
        return;
    pthread_mutex_lock(&mx);
    hide();
    pthread_mutex_unlock(&mx);
}
bool glass_shown(void) { return shown; }
void glass_hold(bool on) {
    if (!open_)
        return;
    pthread_mutex_lock(&mx);
    if (on)
        hide();
    held = on;
    pthread_mutex_unlock(&mx);
}
#else
bool glass_open(void) { return false; }
int glass_back(void) { return 0; }
uint32_t *glass_row(int y) { (void)y; return 0; }
bool glass_show(int y0, int y1, int shift, int code_x, int code_y, const uint32_t *code) { (void)y0, (void)y1, (void)shift, (void)code_x, (void)code_y, (void)code; return false; }
void glass_hide(void) {}
bool glass_shown(void) { return false; }
void glass_hold(bool on) { (void)on; }
#endif
