/* fr0gOS 11.4: which row is the display chip sending out right now, and when does its next picture start? Read only, about 1 us, no interrupt, no change to the kernel. Measured on his
 * goggles, 29 Dec 2026: steady to a few microseconds, 750 rows, 16669 us. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
bool beam_open(void);                                     /* false: the counter can't be read or doesn't move */
bool beam_next(uint64_t *next_us, uint32_t *period_us);   /* when the next picture starts, on CLOCK_MONOTONIC. Ask often: that is how it keeps in step */
