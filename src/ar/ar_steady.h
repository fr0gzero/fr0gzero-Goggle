/* Where the monster will be when the picture is shown, without shaking.
 * Guessing the camera's own place and turn ahead of time makes every small reading error several times bigger, because the two errors hang
 * together: a little more turn and a little more to the side look nearly the same. What the markers do measure well is the spot between
 * them. So follow that spot: which way it is, how far, and how the wall is turned, each with its own patience. */
#ifndef AR_STEADY_H
#define AR_STEADY_H
#include "fr0g_ar_pose.h"
typedef struct {
    bool on;
    uint64_t t;
    float X[3];                  /* the spot, in the room */
    float x[3], v[3];            /* across, down, log distance; their speeds per 60th of a second */
    float R[9], w[3];            /* how the camera is turned to the wall, and turning */
    float C[6][3];               /* how unsure: of the value, of both, of the speed */
    float h[8][2];               /* across and down as they were read, the newest first, a 60th of a second apart */
    int nh;
    struct { float R[9], t[3]; uint64_t at; } was[3];   /* the last readings just as they came, the newest first */
    int nw;
} ar_steady;
void ar_steady_step(ar_steady *s, const ar_se3 *p, uint64_t t_us, const float X[3]);   /* every newly tracked picture */
bool ar_steady_at(const ar_steady *s, uint64_t t_us, ar_se3 *out);
bool ar_steady_next(const ar_steady *s, int ahead, ar_se3 *out);   /* so many pictures after the newest reading, 1 or more */
#endif
