#pragma once
// fr0gOS 7.4: a layer of its own for live AR, mixed in by the display chip. The game is drawn at 640 x 360 in 16 bits and the chip stretches it over
// the picture: an eighth of the memory traffic, nothing to mix with the HUD, and a finished picture is swapped in between two refreshes, so it never tears
#include <stdbool.h>
#include <stdint.h>
#define LAY_W 640
#define LAY_H 360
#define LAY_PAGES 4
bool layer_open(void);                 // false: this goggle can't, or something isn't as expected
uint16_t *layer_page(int page);        // where to draw: 1 bit solid, 5 red, 5 green, 5 blue. 0 = see-through
bool layer_show(int page);             // from the next refresh on
void layer_hide(void);
