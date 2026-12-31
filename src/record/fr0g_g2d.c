/* Tried on his goggles on 29 Dec 2026 (job_020, job_021): not one pixel different, 1.4 ms from start to end, and the processor is free in the meantime */
#include "fr0g_g2d.h"
#include <fcntl.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <stddef.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;
#include "g2d_driver.h"
struct ion_a { size_t len, align; unsigned heap, flags; int handle; };
struct ion_f { int handle, fd; };
struct ion_h { int handle; };
struct ion_c { unsigned cmd; unsigned long arg; };
struct where { int handle; unsigned addr, size; };
struct range { long start, end; };
static int ion = -1, eng = -1;
void g2d_close(g2d_buf *b, int count) {
    for (int i = 0; i < count; i++) {
        if (b[i].v) munmap(b[i].v, (size_t)b[i].n);
        if (b[i].fd >= 0) close(b[i].fd);
        if (b[i].handle) { struct ion_h h = {b[i].handle}; ioctl(ion, _IOWR('I', 1, struct ion_h), &h); }
    }
    memset(b, 0, sizeof *b * (size_t)count);
    for (int i=0;i<count;++i) b[i].fd=-1;
    if (ion >= 0) close(ion);
    if (eng >= 0) close(eng);
    ion = eng = -1;
}
bool g2d_open(g2d_buf *b, int count, int bytes) {
    memset(b, 0, sizeof *b * (size_t)count);
    for (int i=0;i<count;++i) b[i].fd=-1;
    ion = open("/dev/ion", O_RDWR | O_CLOEXEC), eng = open("/dev/g2d", O_RDWR | O_CLOEXEC);
    bool ok = ion >= 0 && eng >= 0;
    for (int i = 0; i < count && ok; i++) {
        b[i].n = (bytes + 4095) & ~4095;
        struct ion_a a = {(size_t)b[i].n, 4096, 1u << 2, 3, 0};
        ok = !ioctl(ion, _IOWR('I', 0, struct ion_a), &a);
        if (!ok) break;
        b[i].handle = a.handle;
        struct ion_f f = {a.handle, -1};
        struct where p = {a.handle, 0, 0};
        struct ion_c c = {7, (unsigned long)&p};
        ok = !ioctl(ion, _IOWR('I', 4, struct ion_f), &f) && f.fd >= 0;
        if (!ok) break;
        b[i].fd = f.fd; // own it even if the physical address query fails
        ok = !ioctl(ion, _IOWR('I', 6, struct ion_c), &c) && p.addr;
        if (!ok) break;
        void *v = mmap(NULL, (size_t)b[i].n, PROT_READ | PROT_WRITE, MAP_SHARED, f.fd, 0);
        b[i].fd = f.fd, b[i].p = p.addr, ok = v != MAP_FAILED;
        if (ok) {
            b[i].v = v, memset(v, 0, (size_t)b[i].n);
            struct range r = {(long)v, (long)v + b[i].n};
            ok = !ioctl(ion, 5, &r);   // nothing of ours may still be on its way there when the engine writes
        }
    }
    if (!ok) g2d_close(b, count);
    return ok;
}
// 30 Dec 2026, on his goggles: as a source, a plane of one byte a pixel (Y8) makes the engine hang for 100 ms and give up. And writing to Y8 changes the brightness on the way.
// From what the camera makes to the same kind again, colours and all: not one pixel different, and no slower
static g2d_image_enh image(uint32_t at, int w, int h, int x, int y, int cw, int ch) {
    g2d_image_enh i;
    memset(&i, 0, sizeof i);
    i.format = G2D_FORMAT_YUV420UVC_V1U1V0U0, i.width = (u32)w, i.height = (u32)h;
    i.clip_rect.x = x, i.clip_rect.y = y, i.clip_rect.w = (u32)cw, i.clip_rect.h = (u32)ch;
    i.gamut = G2D_BT601, i.alpha = 255, i.mode = G2D_PIXEL_ALPHA, i.fd = -1, i.use_phy_addr = 1, i.laddr[0] = at, i.laddr[1] = at + (u32)(w * h);
    return i;
}
bool g2d_cut(uint32_t from, int w, int h, int x, int y, const g2d_buf *to, int cw, int ch) {
    g2d_blt_h b;
    memset(&b, 0, sizeof b);
    b.flag_h = G2D_BLT_NONE_H, b.src_image_h = image(from, w, h, x, y, cw, ch), b.dst_image_h = image(to->p, cw, ch, 0, 0, cw, ch);
    struct range r = {(long)to->v, (long)to->v + cw * ch * 3 / 2};
    if (!from || ioctl(ion, 5, &r)) return false;   // now and then a picture is copied by hand: nothing of that may land on top of this one later
    if (ioctl(eng, G2D_CMD_BITBLT_H, &b) < 0) return false;
    return !ioctl(ion, 5, &r);
}
