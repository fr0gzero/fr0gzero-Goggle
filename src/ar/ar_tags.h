/* fr0gOS live AR: wall marker reader (AprilTag 36h11). Portable C11, no heap, no vendor calls.
 *
 * Two paths, picked by what is already known:
 *   ar_tag_guided   the pose is roughly known: look only along the four edges where the marker must be. Every frame.
 *   ar_tags_search  nothing is known: scan the picture for square dark shapes. First lock and after a loss.
 * Coordinates: pixel centres are whole numbers. Corners go clockwise from the marker's own top left. */
#ifndef AR_TAGS_H
#define AR_TAGS_H
#include <stdbool.h>
#include <stdint.h>
typedef struct { int id; float u[4], v[4]; float quality; } ar_tag;
typedef struct { const uint8_t *px; int w, h, stride; } ar_img;
/* u,v: predicted corners in, measured corners out. slack: how far off the prediction may be, px. */
bool ar_tag_guided(const ar_img *im, int id, float u[4], float v[4], float slack, float *quality);
uint64_t ar_tag_code(int id);   /* its 36 cells, row by row, the first in the highest bit; 1 = paper */
/* searches a picture up to 480 x 300 for the ids in `want` (n of them); full: optional picture two or four times the size, for sharp corners */
int ar_tags_search(const ar_img *im, const ar_img *full, const int *want, int n, ar_tag *out, int max);
#endif
