/* A pane of glass over the HUD: a layer of the display chip that is the game's alone (HDZero Goggle 2).
 *
 * Until 11.1 the game was mixed into the HUD's own picture, straight into the memory the screen reads: a monster could be half drawn when the screen came by, every
 * row had to be put together with the HUD's, and the two threads waited for each other. The chip can lay one picture over another by itself, see-through where
 * nothing is drawn, at no cost to the processor. There are three pictures: one on the screen, one waiting for the next refresh, one being drawn. The chip changes
 * over between two refreshes, so nobody ever sees half of anything.
 *
 * Which layers do what (measured on the goggles, 29 December 2026, with a phone's camera on the lens): channels 2 and 3 honour see-through, the video channels don't. */
#ifndef GLASS_H
#define GLASS_H
#include <stdbool.h>
#include <stdint.h>
#define GLASS_X 160
#define GLASS_W 960
#define GLASS_H_ 720
bool glass_open(void);                              /* false: not on these goggles, or no memory left. Then everything stays as it was */
int glass_back(void);                               /* which of the three is being drawn, 0 to 2 */
uint32_t *glass_row(int y);                         /* a row of that one: from[0] is screen column GLASS_X. 0 = see-through */
bool glass_show(int y0, int y1, int shift, int code_x, int code_y, const uint32_t *code);   /* rows y0..y1 - 1 have changed: hand it over. shift: pixels to the right. code: 24 x 3 pixels of its own at that place, or NULL */
void glass_hide(void);
bool glass_shown(void);
void glass_hold(bool);                              /* the display is about to be restarted: keep away from it. false = go on */
#endif
