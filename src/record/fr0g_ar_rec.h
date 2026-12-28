#pragma once
// fr0gOS live AR: the game's own sound in the recording. Straight from the game, no microphone. Does nothing unless /mnt/extsd/AR exists.
// Whatever goes wrong in here, the video is recorded as ever, only without sound.
#include <stdbool.h>
#include <stdint.h>
#include "ffpack.h"
typedef void (*ar_rec_sink)(void *context, uint8_t *data, int len, uint32_t gen, uint64_t pts10us);   // one packet of AAC
typedef uint32_t (*ar_rec_clock)(void *context, uint32_t *base);   // which file this is (0 = none, or no picture in it yet), and when its first picture came
bool ar_rec_prepare(void);              // before the file is made: is it wanted, and does the encoder work?
int ar_rec_stream(FFPack_t *ff);        // adds the sound track to a new file; -1 = none
void ar_rec_start(void *context, ar_rec_clock clock, ar_rec_sink sink);
void ar_rec_stop(void);
