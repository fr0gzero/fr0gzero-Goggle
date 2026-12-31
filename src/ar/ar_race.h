/* fr0gOS race mode. Sheet 80 is the start and sheet 81 the finish, each beside something you fly through, facing you like a road sign. Every other spare sheet is a checkpoint, and you may take
 * them in any order: every order is a track of its own, with its own times (11.6). No setting up.
 * The moment you pass one is not when it is last seen: a sheet leaves the picture before you are there. It is the moment you go through the plane it hangs in, worked out from how you came
 * flying in, between two pictures of the camera. Flying along in front of it is not passing it. And it only counts once he is past: he was moving, it went out of sight close by, and it stays out of sight. Hovering in front of it, or turning
 * away, is nothing. The time is still the moment itself, not the moment it was made sure of */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#define RC_CPS 12          /* checkpoints, at most */
#define RC_START 80
#define RC_FINISH 81
#define RC_TOP 5
#define RC_LOOKS 32        /* half a second of them */
#define RC_NEAR 1.4f       /* metres: going through further off to the side than this doesn't count */
typedef struct { uint32_t ms; char quad[8]; } rc_time;
#define RC_TRACKS 16
typedef struct {           /* one track, kept on the card */
    int n, id[RC_CPS + 1];           /* id[0]: the start; n: checkpoints after it, in this order */
    int end;                         /* the finish. 0 = no track here */
    uint32_t used;                   /* goes up: the one flown last has the highest */
    uint32_t best_split[RC_CPS + 1]; /* of the best run: from the start to checkpoint k + 1, and at the end all of it */
    uint32_t best_sector[RC_CPS + 1];/* the best anybody ever did each part in */
    rc_time top[RC_TOP];
} rc_course;
typedef enum { RC_IDLE, RC_RUN, RC_WAIT } rc_state;   /* wait: over the finish. The next run begins at the start again */
typedef enum { RE_NONE, RE_START, RE_SPLIT, RE_LAP, RE_CANCEL, RE_UNDO } rc_what;
typedef struct {           /* the newest thing that happened. seq goes up */
    uint32_t seq, at;      /* at: ms, the picture's own clock */
    rc_what what;
    int k, id;             /* which checkpoint, from 1, and its sheet; RE_LAP: which run */
    uint32_t split, sector;/* ms since the start, and for this part alone */
    int32_t delta, dlast;  /* against the best run of this track, and against the run before this one, ms; only if known */
    bool known, klast, purple, best, fresh;   /* purple: nobody was ever faster through this part. best: a new best. fresh: nobody ever flew this order */
    int place, track;      /* RE_LAP: 1 to RC_TOP, or 0; and which track */
} rc_event;
typedef struct { uint64_t t; float c[3]; } rc_look;
typedef struct {
    int id, n, odd;        /* a sheet in view, or that was a moment ago */
    rc_look l[RC_LOOKS];
    uint64_t due;          /* when you pass it, as it looks; 0 = you don't */
    uint64_t sure, sure_at;   /* the last good answer to that, and when: the very last looks, from the side and half out of the picture, are the worst */
    bool still;
    float left, dt;        /* how far and how long that still was at the last look, metres and seconds */
    float miss;
    float close;           /* the nearest he has been to it since it came in view */
    uint64_t at;           /* last seen */
    bool away;             /* it has been far off, or out of sight, since it last counted */
} rc_track;
typedef struct {           /* everything that a pass changes */
    rc_state state;
    int n, id[RC_CPS + 1], like;     /* this run so far; and the track it is up to now, the one flown last of those that fit. -1 = none */
    int lap;
    uint64_t lap_at, part_at, idle_at;   /* us */
    uint32_t split[RC_CPS + 1], last_lap;
    uint32_t leg[RC_CPS + 1];        /* the best anybody ever flew from the gate before to this one, on any track, before this run. 0 = nobody has */
    int ln, lid[RC_CPS + 1];         /* the run before this one */
    uint32_t lsplit[RC_CPS + 1];
    bool dirty;                      /* there is something to save */
    rc_course c[RC_TRACKS];
} rc_now;
typedef enum { RM_NONE, RM_FAR, RM_WIDE, RM_TURNED } rc_miss;
typedef struct {           /* a sheet that would have counted, was close, and wasn't flown through: the log says why. seq goes up */
    uint32_t seq;
    int id;
    rc_miss why;           /* lost from too far off to know; went by too far to the side; never went through the plane it hangs in */
    float close, last, side;   /* metres: the nearest he was, how far in front of it when it was last seen, and how far to the side he went by (RM_WIDE) */
} rc_near;
typedef struct {
    rc_now now, was;                 /* was: before the last one counted. If that sheet is still in front of him, it didn't */
    int was_id;
    uint64_t was_t;
    rc_track t[4];
    int last_id;           /* passed last, and when */
    uint64_t last_t;
    rc_event ev;
    rc_near miss;
    char quad[8];
} rc_race;
void rc_reset(rc_race *r);                 /* a new flight: the tracks stay */
void rc_cancel(rc_race *r, uint64_t now_us);   /* put down in the middle of a run: that one is over */
void rc_forget(rc_race *r);                /* all tracks and times go */
void rc_see(rc_race *r, int id, const float c[3], uint64_t t_us);   /* a sheet was read: where the camera is by it, metres */
void rc_step(rc_race *r, uint64_t now_us); /* every picture */
int rc_ahead(const rc_race *r, uint64_t now_us, float *m);   /* the sheet he is coming up to and that would count now, and how far off; -1 = none */
bool rc_wanted(const rc_race *r, int id, uint64_t now_us);   /* is this the start, before a run, or in a run a gate that would count now? */
uint32_t rc_leg(const rc_now *o, int from, int to);           /* the fastest from one gate to the next on any of the tracks kept, ms. 0 = never flown */
int rc_next(const rc_race *r);             /* if he goes on as on the track it looks like: the next sheet. 0 = no telling */
int rc_shown(const rc_race *r);            /* the track to show times of: this one, or the one flown last. -1 = none */
uint32_t rc_lap_ms(const rc_race *r, uint64_t now_us);
bool rc_load(rc_race *r, const char *path);     /* the older file with one course in it too */
bool rc_save(const rc_course *c, const char *path);   /* c: all RC_TRACKS of them */
