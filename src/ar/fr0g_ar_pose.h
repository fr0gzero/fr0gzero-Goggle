/* fr0gOS live AR: where is the camera in the room?  Portable C11. No vendor calls, no heap, no threads, no I/O.
 *
 * Feed it one small grey picture per video frame and, when a marker is seen, that marker's corners. It locks onto the
 * marker, then follows ordinary corners in the room and works out their 3D positions as the quad moves, so it keeps
 * its place while no marker is in view. ar_pose_predict() gives the pose for the moment the picture will be shown.
 *
 * Purely visual output. Nothing here talks to the quad or the radio.
 */
#ifndef FR0G_AR_POSE_H
#define FR0G_AR_POSE_H
#include <stdbool.h>
#include <stdint.h>

#define AR_W 480          /* picture only, side bars cropped off */
#define AR_H 300
#define AR_VH 360         /* all of it: sheets are looked for down here too, corners are not */
#define AR_LV 3
#ifndef AR_MAXP
#define AR_MAXP 96        /* corners followed at once */
#endif
#ifndef AR_HIST
#define AR_HIST 6
#endif
#ifndef AR_KF
#define AR_KF 6             /* recent key pictures refined together */
#endif
#define AR_KREF 8

typedef struct { float R[9], t[3]; } ar_se3;                    /* x_cam = R * X_world + t */
typedef struct { float fx, fy, cx, cy, k[4]; } ar_lens;         /* OpenCV fisheye, for the AR_W x AR_H picture */
typedef struct { float u, v, X[3]; } ar_ref;                    /* a known point: where it is seen, where it really is */
typedef struct { ar_se3 p; float c[3], w[3], v[3], aw[3], av[3]; uint64_t t; } ar_motion;   /* newest pose; turn and move rates, and how fast those change */
typedef enum { AR_LOST = 0, AR_TRACKING = 1 } ar_state;

typedef struct {
    float u, v;           /* current position */
    float X[3];
    float A[6], b[3];     /* what older key pictures said about X (A symmetric: 00 01 02 11 12 22; b = A * X) */
    float w;              /* trust in X, 0..1; 0 = no position yet */
    float ku, kv;         /* where it was at the last key picture */
    uint8_t live, bad, nk;
    uint32_t id;
} ar_pt;

typedef struct {
    ar_se3 p;
    uint32_t vis[(AR_MAXP + 31) / 32];
    float b[AR_MAXP][3];
    int nref;
    float rb[AR_KREF][3], rX[AR_KREF][3];
} ar_kf;

typedef struct {
    ar_lens lens;
    ar_state state;
    ar_se3 pose;
    uint64_t t_us;
    struct { ar_se3 p; uint64_t t; } hist[AR_HIST];
    int nhist;
    ar_pt pt[AR_MAXP];
    int n3d, ntracked;    /* corners used for the pose, corners followed */
    float rms;            /* fit error, px in this picture */
    int weak, tagoff, doubt;
    ar_se3 pend;          /* the place the markers have been voting for before a lock */
    uint64_t pend_us;
    float pend_sum;
    int pend_n;
    uint64_t tag_us;      /* when a marker last agreed with the pose */
    int proven;           /* marker frames in a row that agreed since the last lock; monsters stay hidden until 5 */
    float tag_err;        /* px here, newest marker frame */
    uint64_t max_blind_us; /* longest time to trust the pose without one; 0 = forever */
    ar_kf kf[AR_KF];
    int nkf, since;
    uint32_t next_id;
    float depth;          /* typical distance, the first guess for a new corner */
    float twin[2][8];     /* one marker can be read as tilted two ways. How far off its corners are, on average lately: for the way we have it, and the other */
    int twin_n, flips;
    bool tilt_known;      /* somebody else sees to that */
    int far;
    bool sure, was_sure, was_soft;  /* `given` is where the camera is: worked out from every edge of a sheet, a lot better than corners on the wall can tell */
    ar_se3 given;
    float twin_x[2];      /* the marker that is about */
    int16_t mask[8][4];   /* x0 y0 x1 y1: parts of the picture we drew ourselves; never follow a corner there */
    int nmask;
    int cur, key;         /* picture buffers: newest, last key picture */
    uint8_t pyr[3][AR_W * AR_VH + AR_W * AR_VH / 4 + AR_W * AR_VH / 16] __attribute__((aligned(16)));
    uint8_t small[3];     /* how many of the smaller pictures of each are made */
    uint8_t cell[15 * 10];
} ar_pose;

void ar_pose_init(ar_pose *a, const ar_lens *lens);
void ar_pose_reset(ar_pose *a);
/* Where the next picture wants to be: put it there (480 x 360) and nothing has to be copied. Its quarter size is made when asked for */
uint8_t *ar_pose_next(ar_pose *a);
const uint8_t *ar_pose_quarter(ar_pose *a);
/* one frame. refs: marker corners in groups of 4, in order round the marker; nref may be 0. */
ar_state ar_pose_step(ar_pose *a, const uint8_t *luma, int stride, uint64_t t_us, const ar_ref *refs, int nref);
/* pose at a (slightly later) time. False = no trustworthy pose: hide every monster and ignore hits. */
bool ar_pose_predict(const ar_pose *a, uint64_t t_us, ar_se3 *out);
/* the same, for finding markers: no trust check, never use it to draw */
bool ar_pose_guess(const ar_pose *a, uint64_t t_us, ar_se3 *out);
/* the same split in two, so another process can do the second half */
bool ar_pose_motion(const ar_pose *a, ar_motion *m);
void ar_motion_at(const ar_motion *m, uint64_t t_us, ar_se3 *out);
/* a flat wall with several markers */
#define AR_WM 4
typedef struct {
    int m, seen;                  /* markers on it; pictures that have taught us where they hang */
    float half;                   /* half a marker's side */
    float l[AR_WM][3], l0[AR_WM][3];   /* x, y, turn of each: as known now, and as the room file says */
    float info[3 * AR_WM][3 * AR_WM];
} ar_wall;
void ar_wall_start(ar_wall *w);
float ar_wall_fit(const ar_lens *l, ar_wall *w, const int *who, const ar_ref *r, int n, const ar_se3 *guess, bool keep, ar_se3 *out);
void ar_wall_corners(const ar_wall *w, int i, float X[4][3]);
float ar_refs_fit(const ar_lens *lens, const ar_ref *r, int n, ar_se3 *p);   /* p: about where the camera is; made exact. Returns px off, less than 0: no */
int ar_marker_tilts(const ar_lens *lens, const ar_ref r[4], ar_se3 out[2]);
void ar_pose_move(ar_pose *a, const ar_se3 *p);   /* the camera is really here, in other coordinates or tilted the other way: everything it knows moves along, speeds too */
void ar_pose_set(ar_pose *a, const ar_se3 *p, uint64_t t_us, float err);
void ar_half(const uint8_t *s, int stride, int w, int h, uint8_t *d);
void ar_ray(const ar_lens *l, float u, float v, float r[3]);   /* the direction a pixel looks in */
bool ar_project(const ar_lens *l, const ar_se3 *p, const float X[3], float *u, float *v);
#endif
