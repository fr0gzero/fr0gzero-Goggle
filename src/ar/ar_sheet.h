/* fr0gOS live AR: a marker followed by its whole pattern. The reader in ar_tags.c needs all four corners in the picture and gives four points. But once it is
 * known which sheet it is, every black-to-white edge printed on it is known to the millimetre: some eighty of them. Each one that is in the picture says
 * where the camera is, so half a sheet will do, a faint or a blurred one too, and the many edges together know far better which way it is tilted. */
#ifndef AR_SHEET_H
#define AR_SHEET_H
#include "ar_tags.h"
#include "fr0g_ar_pose.h"
#define AR_SHEETS 5
typedef struct {
    int id;                      /* which marker */
    const float (*X)[3];         /* its four corners in the room, clockwise from its own top left */
    float like, seen, du, dv;    /* out: how much the picture there looks like it (1 = just so), how much of it is in the picture, and how far off it was, px */
    float contrast, side;        /* paper minus ink; length of a side, px */
    int hit;                     /* edges found */
} ar_sheet;
typedef struct { int n, hit; float rms; } ar_sheet_fit;   /* edges expected and found, and px off on average */
/* Is this sheet about where p says? Looks up to `slack` px round about. Fills in like, seen, du, dv */
bool ar_sheet_find(const ar_img *im, const ar_lens *l, const ar_se3 *p, ar_sheet *s, float slack);
/* The place of the camera from every edge of these sheets (all in one room). p: about where, made exact */
bool ar_sheet_solve(const ar_img *im, const ar_lens *l, ar_sheet *s, int n, int rounds, ar_se3 *p, ar_sheet_fit *f);
/* the place a small flat sheet would look nearly the same from: tilted the other way */
bool ar_sheet_other(const ar_sheet *s, const ar_se3 *p, ar_se3 *o);
#endif
