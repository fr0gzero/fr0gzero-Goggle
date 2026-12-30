/* fr0gOS race mode. Sheet 80 is the start and sheet 81 the finish, each beside something you fly through, facing you like a road sign. On the first lap every other spare sheet you pass
 * becomes the next checkpoint, so the course is whatever you flew. No setting up. Without a finish, passing the start again ends the lap.
 * The moment you pass one is not when it is last seen: a sheet leaves the picture before you are there. It is the moment you are nearest to it, worked out from how you came flying in, between
 * two pictures of the camera. And it only counts once he is past: he was moving, it went out of sight close by, and it stays out of sight. Hovering in front of it, or turning
 * away, is nothing. The time is still the moment itself, not the moment it was made sure of */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#define RC_CPS 12          /* checkpoints, at most */
#define RC_START 80
#define RC_FINISH 81
#define RC_TOP 5
#define RC_LOOKS 32        /* half a second of them */
#define RC_NEAR 1.4f       /* metres: passing it further off than this doesn't count */
typedef struct { uint32_t ms; char quad[8]; } rc_time;
typedef struct {           /* kept on the card */
    int n, id[RC_CPS + 1];           /* id[0]: the start; n: checkpoints after it */
    int end;                         /* the sheet that ends a lap: the finish, or the start again. 0 = no course yet */
    uint32_t best_split[RC_CPS + 1]; /* of the best lap: from the start to checkpoint k, and at the end the lap */
    uint32_t best_sector[RC_CPS + 1];/* the best anybody ever did each part in */
    rc_time top[RC_TOP];
} rc_course;
typedef enum { RC_IDLE, RC_RUN, RC_WAIT, RC_END } rc_state;   /* wait: over the finish, on the way back to the start. end: that was the last lap */
typedef enum { RE_NONE, RE_START, RE_SPLIT, RE_LAP, RE_MISSED, RE_COURSE, RE_END, RE_UNDO } rc_what;
typedef struct {           /* the newest thing that happened. seq goes up */
    uint32_t seq, at;      /* at: ms, the picture's own clock */
    rc_what what;
    int k;                 /* which checkpoint, from 1; RE_LAP: which lap */
    uint32_t split, sector;/* ms since the start of the lap, and for this part alone */
    int32_t delta;         /* against the best lap, ms; only if known */
    bool known, purple, best;   /* purple: nobody was ever faster through this part. best: a new best lap */
    int place;             /* RE_LAP: 1 to RC_TOP, or 0 */
} rc_event;
typedef struct { uint64_t t; float c[3]; } rc_look;
typedef struct {
    int id, n, odd;        /* a sheet in view, or that was a moment ago */
    rc_look l[RC_LOOKS];
    uint64_t due;          /* when you pass it, as it looks; 0 = you don't */
    uint64_t sure, sure_at;   /* the last good answer to that, and when: the very last looks, from the side and half out of the picture, are the worst */
    bool still;
    float left, side;      /* how far that still was at the last look, metres; and how much of the way goes along the sheet and not at it, 0 to 1 */
    float miss;
    uint64_t at;           /* last seen */
    bool away;             /* it has been far off, or out of sight, since it last counted */
} rc_track;
typedef struct {
    rc_state state;
    rc_course c;
    bool learning, fair;   /* fair: none missed on this lap */
    int next, lap, laps;   /* laps: so many, then it is over; 0 = go on */
    float near_m;          /* the start is coming up, this far off */
    uint64_t near_at;      /* and when it was last seen */
    uint64_t lap_at, part_at, idle_at;   /* us */
    uint32_t split[RC_CPS + 1];
    uint32_t last_lap;
    rc_track t[4];
    int last_id;           /* passed last, and when */
    uint64_t last_t;
    rc_event ev;
    struct { rc_state state; rc_course c; bool learning, fair, dirty; int next, lap; uint64_t lap_at, part_at, idle_at; uint32_t split[RC_CPS + 1], last_lap; int id, again; uint64_t t; } was;   /* before the last one counted: if that sheet is still in front of him, it didn't */
    char quad[8];
    bool dirty;            /* there is something to save */
} rc_race;
void rc_reset(rc_race *r);                 /* a new flight: the course stays */
void rc_forget(rc_race *r);                /* and that goes too: the next lap makes a new one */
void rc_see(rc_race *r, int id, const float c[3], uint64_t t_us);   /* a sheet was read: where the camera is by it, metres */
void rc_step(rc_race *r, uint64_t now_us); /* every picture */
uint32_t rc_lap_ms(const rc_race *r, uint64_t now_us);
bool rc_load(rc_race *r, const char *path);
bool rc_save(const rc_course *c, const char *path);
