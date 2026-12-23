/********************************
  File name : fbtools.h
  */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <linux/fb.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

// a framebuffer device structure;
typedef struct fbdev {
    int fb;
    unsigned long fb_mem_offset;
    void *fb_mem;
    struct fb_fix_screeninfo fb_fix;
    struct fb_var_screeninfo fb_var;
    char dev[20];
} FBDEV, *PFBDEV;

int fb_clean();
int fb_open(PFBDEV pFbdev);
int fb_close(PFBDEV pFbdev);
int get_display_depth(PFBDEV pFbdev);
void fb_memset(void *addr, int c, size_t len);
void fb_sync(PFBDEV pFbdev);
// do writes to the screen's memory wait in the processor's cache? Measured once: read back, a cache gives hundreds of MB/s, the bare
// memory a few dozen (36 to 123 on the Goggle 2). fb_read_speed: what it was, 0 = not measured yet
bool fb_cached(PFBDEV pFbdev);
uint32_t fb_read_speed(void);

#ifdef __cplusplus
}
#endif
