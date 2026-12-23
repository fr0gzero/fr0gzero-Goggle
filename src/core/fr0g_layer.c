#include "fr0g_layer.h"

#ifndef EMULATOR_BUILD
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

typedef uint32_t u32;
typedef int32_t s32;
#include "driver/fbtools.h"
#include "video/sunxi_display2.h"

extern FBDEV fbdev;
#define AT (1920u * 1080 * 4)   // behind the largest picture the app ever draws; the frame buffer is twice that size
#define PAGE (LAY_W * LAY_H * 2u)
typedef struct {
    struct disp_layer_config c;
    uint8_t guard[1024];
} cfg_t;
static cfg_t own;
static int dp = -1;
static bool on;

static bool get(unsigned ch, cfg_t *o) {
    memset(o, 0, sizeof(*o));
    memset(o->guard, 0xA5, sizeof(o->guard));
    o->c.channel = ch;
    unsigned long a[4] = {0, (unsigned long)&o->c, 1, 0};
    if (ioctl(dp, DISP_LAYER_GET_CONFIG, a) < 0)
        return false;
    for (size_t i = 0; i < sizeof(o->guard); i++)
        if (o->guard[i] != 0xA5)
            return false;   // this kernel's idea of a layer is bigger than ours: leave it alone
    return o->c.channel == ch;
}
static bool set(void) {
    unsigned long a[4] = {0, (unsigned long)&own.c, 1, 0};
    return ioctl(dp, DISP_LAYER_SET_CONFIG, a) >= 0;
}
bool layer_open(void) {
    if (dp >= 0)
        return true;
    if (!fbdev.fb_mem || fbdev.fb_fix.smem_len < AT + PAGE * LAY_PAGES)
        return false;
    dp = open("/dev/disp", O_RDWR);
    if (dp < 0)
        return false;
    // the overlay is on channel 2; channel 0 is free (screen test, 23 Dec 2026)
    static cfg_t base;
    bool ok = get(2, &base) && base.c.enable && base.c.info.fb.addr[0] == fbdev.fb_fix.smem_start && get(0, &own) && !own.c.enable;
    if (!ok) {
        close(dp), dp = -1;
        return false;
    }
    own.c.info = base.c.info;
    own.c.info.zorder = (unsigned char)(base.c.info.zorder + 1);
    own.c.info.alpha_mode = 0, own.c.info.alpha_value = 255;
    struct disp_fb_info *f = &own.c.info.fb;
    f->format = DISP_FORMAT_ARGB_1555;
    for (int i = 0; i < 3; i++)
        f->size[i].width = LAY_W, f->size[i].height = LAY_H;
    f->crop.x = f->crop.y = 0, f->crop.width = (long long)LAY_W << 32, f->crop.height = (long long)LAY_H << 32;
    f->addr[1] = f->addr[2] = 0;
    own.c.info.screen_win.x = own.c.info.screen_win.y = 0, own.c.info.screen_win.width = 1280, own.c.info.screen_win.height = 720;
    for (int i = 0; i < LAY_PAGES; i++)
        memset(layer_page(i), 0, PAGE);
    return true;
}
uint16_t *layer_page(int page) { return (uint16_t *)((uint8_t *)fbdev.fb_mem + fbdev.fb_mem_offset + AT + PAGE * (unsigned)page); }
bool layer_show(int page) {
    if (dp < 0)
        return false;
    __sync_synchronize();
    own.c.enable = 1;
    own.c.info.fb.addr[0] = fbdev.fb_fix.smem_start + AT + PAGE * (unsigned)page;
    on = set();
    return on;
}
void layer_hide(void) {
    if (dp < 0 || !on)
        return;
    own.c.enable = 0;
    on = !set();
}
#else
bool layer_open(void) { return false; }
uint16_t *layer_page(int page) { return (void)page, (uint16_t *)0; }
bool layer_show(int page) { return (void)page, false; }
void layer_hide(void) {}
#endif
