/* One camera frame in, one trustworthy pose out: marker reader + tracker together. */
#ifndef AR_LIVE_H
#define AR_LIVE_H
#include "ar_tags.h"
#include "fr0g_ar_pose.h"
#define AR_WALL 64
/* sheets are looked for in the whole picture, half size; the corners in between only in the upper AR_H rows: further down are the quad's own guards */
#define AR_AIM_AT 468               /* the crosshair, in rows of the 960 wide picture */
/* A sheet somewhere about a box that hangs from the roof: seen in the same picture as the box often enough, and from enough sides, it is known where it hangs from
 * there. From then on it counts as one more side of the box, and whoever hangs under the box stays put when the box itself has left the picture */
#define AR_NEAR 16
typedef struct { int src, n; double A[4][6], b[4][3]; bool known; float off; } ar_near;
typedef struct {
    ar_pose pose;
    ar_lens full;                    /* lens for the 960 x 600 picture */
    int n, id[AR_WALL];
    float X[AR_WALL][4][3];          /* each marker's corners in the room */
    int last, searches, guided, tried; /* markers read last frame, and counters */
    int wait;
    uint64_t held_us;                /* the last picture it knew where it was */
    bool walls;                      /* every marker is a wall of its own, with its own coordinates: only one counts at a time */
    int group[AR_WALL];              /* which wall a marker is on: a wall can have several, round one monster */
    int at, look;                    /* the wall we are at, -1 = none yet; frames since the others were looked for */
    ar_wall wall[AR_WALL];           /* the walls with several markers: where the sheets hang */
    int slot[AR_WALL], fits, jumps, pairs;  /* a marker's place in its wall; counters */
    bool known[AR_WALL];             /* how the sheets of this wall hang came from the card */
    bool crossed[AR_WALL];           /* its two sheets hang the other way round than the room file says */
    int8_t cross[AR_WALL];           /* pictures in a row that said so */
    float aim[AR_WALL][3];           /* the middle of who stands at this wall: the wall that has him nearest the middle of the picture is the one that counts */
    float wide[AR_WALL];             /* how far he reaches from there */
    struct { bool on, sure, pace; int wall, miss, seen, own; ar_se3 p, last; uint64_t t; float err; } side;   /* a second wall in view, followed by its sheets alone */
    ar_se3 was;                      /* where it was a picture ago, in the wall's own coordinates, and */
    int was_at;                      /* which wall that was */
    int nearer, swaps, halves, frame, at_once, part;   /* pictures in a row the other wall was nearer the middle; counters */
    float tilt[2];                   /* one sheet can be read as tilted two ways: how badly its edges fit the way we have it, and the other */
    int tilt_n, tilts;
    int suspect, missed;                      /* frames in a row where markers should have been readable and none was */
    int rows, box, extra, by_near, near_lost, stood, vouch;   /* the wall that is a box, -1 = none; how many places in id[] and X[] after n are sheets round it; counters */
    float real;                      /* the sides of the box itself in this picture, px together */
    ar_near near[AR_NEAR];           /* near[k] goes with id[n + k] */
    int todo;                        /* slices of the picture still to look through */
} ar_live;
void ar_live_init(ar_live *a, const ar_lens *lens480, int n, const int *id, const float X[][4][3]);
/* after filling in group[]: which markers share a wall */
void ar_live_walls(ar_live *a, const int *group);
void ar_live_aim(ar_live *a, int wall, const float X[3], float wide);   /* who stands at this wall has his middle here, and reaches so far from it */
void ar_live_hung(ar_live *a, const char *path, bool save);   /* where the sheets were found to hang, kept on the card */
void ar_live_near(ar_live *a, const char *path, bool save);   /* the same for the sheets round the box */
/* The marker (index) the pose belongs to when every marker is its own wall. */
/* pic: 960 x 720 grey (600 will do). half: the same at half size, or NULL to have it made here. */
ar_state ar_live_frame(ar_live *a, const ar_img *pic, const uint8_t *half, uint64_t t_us);
/* pose to draw with, for the moment the picture is shown. False = hide every monster, ignore hits. */
bool ar_live_motion(const ar_live *a, ar_motion *m);
bool ar_live_side(const ar_live *a, ar_motion *m, int *wall);   /* and the second wall, if there is one */
bool ar_live_predict(const ar_live *a, uint64_t t_us, ar_se3 *out);
/* Two rows of the picture, brightness turned into (roughly) the green in it: marker sheets printed in pink or blue are pale in black and white but
 * nearly black in green, and black ones look the same in both. y1: the row below. c: the colours of both, two bytes for every two pixels, V first or U first. n: a multiple of 16 */
void ar_green(uint8_t *y, uint8_t *y1, const uint8_t *c, int n, bool v_first);
#endif
