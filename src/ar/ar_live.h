/* One camera frame in, one trustworthy pose out: marker reader + tracker together. */
#ifndef AR_LIVE_H
#define AR_LIVE_H
#include "ar_tags.h"
#include "fr0g_ar_pose.h"
#define AR_WALL 64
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
    int suspect, missed;                      /* frames in a row where markers should have been readable and none was */
    uint8_t half[AR_W * AR_H];
} ar_live;
void ar_live_init(ar_live *a, const ar_lens *lens480, int n, const int *id, const float X[][4][3]);
/* after filling in group[]: which markers share a wall */
void ar_live_walls(ar_live *a, const int *group);
void ar_live_hung(ar_live *a, const char *path, bool save);   /* where the sheets were found to hang, kept on the card */
/* The marker (index) the pose belongs to when every marker is its own wall. */
/* pic: 960 x 600 grey. half: the same at 480 x 300, or NULL to have it made here. */
ar_state ar_live_frame(ar_live *a, const ar_img *pic, const uint8_t *half, uint64_t t_us);
/* pose to draw with, for the moment the picture is shown. False = hide every monster, ignore hits. */
bool ar_live_motion(const ar_live *a, ar_motion *m);
bool ar_live_predict(const ar_live *a, uint64_t t_us, ar_se3 *out);
/* Two rows of the picture, brightness turned into (roughly) the green in it: marker sheets printed in pink or blue are pale in black and white but
 * nearly black in green, and black ones look the same in both. y1: the row below. c: the colours of both, two bytes for every two pixels, V first or U first. n: a multiple of 16 */
void ar_green(uint8_t *y, uint8_t *y1, const uint8_t *c, int n, bool v_first);
#endif
