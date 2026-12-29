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
/* A picture of something with depth. It is cut into cells of 8 x 8 of its pixels, and where every corner of a cell is on the screen has been worked out one by one: through the real lens,
 * and by how far in front that bit of him is. So a hand that sticks out moves against his chest when you move, though it is only a picture. To draw it is hardly more work than a flat one */
#define CM_W 512                     /* the widest and the tallest */
#define CM_H 512
#define CM_G 8
#define CM_N (CM_W / CM_G)
typedef struct {
    int nx, ny;                      /* cells across and down */
    float x[CM_N + 1][CM_N + 1], y[CM_N + 1][CM_N + 1];   /* [down][across]: their corners, screen pixels */
    uint64_t full[CM_N];             /* [across]: bit = down: there is something in that cell */
} cd_mesh;
typedef struct { int32_t y0, y1, xa, xs, va, vs; int j; } cd_line;   /* a line between two columns of cells: on the rows y0 to y1 it is at xa + xs * row (20.12), and at row va + vs * row (16.16) of the picture */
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
    /* or this, when it is a bent one (cd_bend): then n and m count cells */
    const cd_mesh *mesh;             /* NULL = the flat kind. It has to stay where it is until the picture is drawn */
    int g2, step0, stepi, stepj;     /* a cell is 1 << g2 of its pixels; its corners as they lie on the screen: the first one, and to the next across and down */
    cd_line ln[CM_N + 1];
    uint64_t full[CM_N];
    int16_t from[1200 / 8], to[1200 / 8];   /* by eight rows of the screen: from where to where there can be anything at all */
} cd_card;
/* front, back: from the picture's own pixels to the screen's (3 x 3, the third row divides). back: NULL = it is flat. clip: x0, y0, x1, y1 */
bool cd_place(cd_card *c, const cd_pic *p, const float front[9], const float back[9], const int clip[4], const uint32_t tone[3][256], int thin);
bool cd_span(const cd_card *c, int Y, int *x0, int *x1);         /* from where to where it can be on this row */
void cd_row(cd_card *c, int Y, uint32_t *line);                  /* line[x]: screen column x */
/* half: ix has half the pixels each way that the cells were counted in. tone: one set of colours, it has no layers */
bool cd_bend(cd_card *c, const cd_mesh *q, const uint8_t *ix, bool half, const int clip[4], const uint32_t tone[256], int thin);
void cd_mesh_flat(cd_mesh *q, int w, int h, const float M[9]);   /* the same for a flat picture of w x h, by its map to the screen */
void cd_mesh_full(cd_mesh *q, int w, int h, const uint8_t *ix);  /* which cells have something in them */
bool cd_mesh_at(const cd_mesh *q, float x, float y, float *u, float *v);   /* which of its pixels is there on the screen? Beside it the outermost cells are drawn on */
void cd_mesh_to(const cd_mesh *q, float u, float v, float *x, float *y);   /* and back */
void cd_rim(const uint8_t *ix, int w, int h, int deep, uint8_t *rim);
#endif
