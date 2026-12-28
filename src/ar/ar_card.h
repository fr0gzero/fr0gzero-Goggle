/* fr0gOS live AR: the scaler for Doom's own pictures, straight onto a row of the screen.
 *
 * Wolfenstein 3D wrote a separate piece of code for every height a sprite could have, so that nothing was worked out while it was being drawn. This is the same
 * idea for a picture that hangs on a wall in a real room: before a picture of the camera is drawn it is worked out, once, where every column of the sprite
 * runs over the screen (a straight line, whatever the wall's angle) and where every one of its pixels begins on it. A row of the screen then only steps those lines on and
 * fills: no looking up per pixel, no dividing, nothing for what is empty, and no second copy of it in memory. Doom's pixels stay what they are, square and sharp, at any distance */
#ifndef AR_CARD_H
#define AR_CARD_H
#include <stdbool.h>
#include <stdint.h>
#define CD_W 208                     /* the widest and the tallest of Doom's monsters fit (the Spider Mastermind is 206 across) */
#define CD_H 144
#define CD_BACK 3                    /* so many times behind itself, for its thickness */
typedef struct { int w, h; const uint8_t *ix, *rim; } cd_pic;   /* colours by number, 0 = nothing. rim: only the pixels near its edge, all that can be seen of what lies behind it */
typedef struct {
    int n, m, layers;                /* columns and rows as they lie on the screen now; pictures behind the front one */
    bool on, pairs;                  /* pairs: its pixels are so big that every other row will do */
    int thin;                        /* 16 = solid; less: it thins out */
    int y0, y1, x0, x1;              /* where on the screen, and never outside of a0..a1 */
    int a0, a1;
    const uint8_t *front, *rim;      /* the first pixel, and the steps to the next column and row */
    int sn, sm;
    uint32_t tone[3][256];           /* in front, behind it, and right at the back */
    int32_t xa[CD_BACK + 1][CD_W + 1], xs[CD_BACK + 1][CD_W + 1];   /* a column's left edge at row 0 of the screen and how it moves with every row; 20.12 */
    int16_t top[2][CD_W][CD_H + 1];  /* the screen row where each pixel of a column begins: in front, and at the back */
    /* what every column was showing on the last row that was drawn, and from which row to which that stays so: most of the time there is nothing to look up at all */
    int16_t lo[CD_BACK + 1][CD_W], hi[CD_BACK + 1][CD_W];
    uint32_t col[CD_BACK + 1][CD_W]; /* 0 = nothing */
    uint8_t now[CD_BACK + 1][CD_W];
} cd_card;
/* front, back: from the picture's own pixels to the screen's (3 x 3, the third row divides). back: NULL = it is flat. clip: x0, y0, x1, y1 */
bool cd_place(cd_card *c, const cd_pic *p, const float front[9], const float back[9], const int clip[4], const uint32_t tone[3][256], int thin);
bool cd_span(const cd_card *c, int Y, int *x0, int *x1);         /* from where to where it can be on this row */
void cd_row(cd_card *c, int Y, uint32_t *line);                  /* line[x]: screen column x */
void cd_rim(const uint8_t *ix, int w, int h, int deep, uint8_t *rim);
#endif
