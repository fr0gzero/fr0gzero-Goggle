/* What the recorder process (camera tracking) and the HUD process (drawing) tell each other, through a small file in RAM. */
#ifndef AR_SHARE_H
#define AR_SHARE_H
#include "fr0g_ar_pose.h"
#define AR_SHARE_PATH "/tmp/fr0g_ar.shm"
#define AR_DIR        "/mnt/extsd/AR"
#define AR_ROOM_PATH  AR_DIR "/room.txt"
#define AR_MAGIC      0x46524735u
typedef struct {
    uint32_t magic;
    /* tracker -> HUD. seq is odd while being written */
    volatile uint32_t seq;
    ar_motion motion;
    int32_t wall;              /* which marker the position is for, when each is a wall of its own; -1 = one room */
    uint32_t valid, frames, tags, track_us, wait_us, period_us;
    /* HUD -> tracker: where we drew lately, in 1280 x 720 pixels, so it isn't followed as scenery */
    volatile uint32_t box_seq;
    int16_t box[6][4];
    /* tracker -> HUD: the camera's clock, so that every picture is drawn once and in time (microseconds, the lower half) */
    volatile uint32_t tick;    /* when the newest picture came in, set at once */
    volatile uint32_t pic;     /* and the one the last reading is from */
} ar_share;
ar_share *ar_share_open(void);
void ar_stay_in_memory(void);   /* our program runs from the SD card, and the system only loads what it touches: get it all in now */
uint64_t ar_now_us(void);
/* room file */
#define AR_TAGS 64             /* markers in a room, and monsters */
#define AR_MONS 32
typedef struct {
    ar_lens lens;
    float up[3], unit;
    int ntag, tag_id[AR_TAGS];
    float tag[AR_TAGS][4][3];
    int tag_wall[AR_TAGS], nwall;   /* which wall each marker is on */
    bool walls;                /* "wall" and "ring" lines: every monster by itself, with its own marker or markers */
    int nmon, mon_kind[AR_MONS], mon_wall[AR_MONS];
    float mon[AR_MONS][7];          /* feet xyz, walking direction xyz, metres to wander */
    float mon_scale[AR_MONS];       /* 1 = full size */
    int wait_us;                    /* draw this long after the camera's picture came in, whether the tracker is done with it or not */
    int nsee;                  /* what can be seen from where, baked by bake_sight.py; 0 = everything from everywhere */
    float see[256][3];
    uint32_t see_mask[256];
    int cubes;                 /* how many cubes tall a monster's picture is: 24 big ones or 48 small ones */
    bool shade, skin;          /* the monsters throw a shadow on the wall; the sprite's own fine picture on the cubes */
    int lead_us, trigger_ch, weapon_ch, respawn_ms;
    bool hostile;              /* fireballs */
    float reach;               /* metres: how close to fly to pick shells up */
    bool osd_trigger;          /* shoot by the OSD profile's name, for stock ELRS; off unless asked for */
    bool gun, flat;
    bool ok;
} ar_room;
bool ar_room_load(ar_room *r, const char *path);
#endif
