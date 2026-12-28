/* Doom's music. DOOM1.WAD has the notes (MUS) and the instruments for an AdLib card (GENMIDI); this plays them the way that card did: a small OPL2, two operators
 * a voice. Made as it goes, a few percent of one core at the very most. One thread calls am_mix, any may call am_play */
#ifndef AR_MUS_H
#define AR_MUS_H
#include "ar_wad.h"
enum { AM_LEVELS = 9, AM_TALLY = 9, AM_TITLE, AM_SONGS };    /* 0..8: E1M1 to E1M9. Then what plays while the kills are counted up, and before the first flight */
int am_open(aw_wads *w);                                      /* how many of them there are */
bool am_has(int song);
void am_play(int song);                                       /* round and round, until another; -1 = silence */
int am_now(void);
void am_mix(int32_t *sum, int n, int gain);                   /* added to n samples, 48 kHz, one channel. gain: 256 = as the chip puts it out */
#endif
