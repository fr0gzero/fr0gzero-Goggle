#pragma once
// fr0gOS 11.5: the chip's 2D engine cuts the camera's brightness out of its slow memory into ordinary, fast memory. 0.05 ms of the processor's time instead of nearly 5
#include <stdbool.h>
#include <stdint.h>
typedef struct { uint8_t *v; uint32_t p; int fd, handle, n; } g2d_buf;
bool g2d_open(g2d_buf *b, int count, int bytes);   // so many pieces of memory both can reach. False: there is none, do it by hand
void g2d_close(g2d_buf *b, int count);
bool g2d_cut(uint32_t from, int w, int h, int x, int y, const g2d_buf *to, int cw, int ch);   // from: where the plane really is. False: it didn't work
