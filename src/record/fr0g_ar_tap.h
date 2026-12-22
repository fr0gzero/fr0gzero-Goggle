#pragma once
// fr0gOS live AR: a second reader on the recorder's own video channel. Does nothing unless /mnt/extsd/AR exists.
void ar_tap_start(int viDev, int viChn);   // after recording has started
void ar_tap_stop(void);                    // before recording stops
