/*
 * fr0gOS live AR: puts a slid picture back.
 *
 * After HDZero video has broken up badly, the goggles' camera input can lose its place: every picture starts being written some 35 rows late, by an amount
 * that changes from one picture to the next in steps of 256 pixels, until recording stops (hdz_0431, hdz_0446). Nothing is missing but the top; it is all
 * just further forward in memory. The two side bars say by how much: their edges are where the camera's picture ought to begin and end, and the writing in
 * the right one says which row is which.
 */
#ifndef AR_SLIDE_H
#define AR_SLIDE_H
#include <stdbool.h>
#include <stdint.h>
typedef struct {
    bool known;             /* the bars have been seen where they belong: their colour and their writing are learned */
    int bg, seen;           /* the bars' colour, and how many good pictures it comes from */
    float text[720];        /* how much writing there is in each row of the right bar */
    int off;                /* how far this picture is from where it belongs, in pixels. 0: it is right */
    int from;               /* the first of the five places it can be in */
    int cand, agree;        /* something else seen, but not believed yet */
    int tick, lost, age;
    uint32_t n_slid, n_found, n_unsure;   /* for the report */
} ar_slide;
int ar_slide_look(ar_slide *s, const uint8_t *y, int stride);   /* 1280 x 720 brightness, rows stride apart (it only works when stride is 1280). Returns off */
int ar_slide_colour(int off);                                   /* the same distance in the plane with the colours */
#endif
