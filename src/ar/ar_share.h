/* What the recorder process (camera tracking) and the HUD process (drawing) tell each other, through a small file in RAM. */
#ifndef AR_SHARE_H
#define AR_SHARE_H
#include "fr0g_ar_pose.h"
#define AR_SHARE_PATH "/tmp/fr0g_ar.shm"
#define AR_DIR        "/mnt/extsd/AR"
#define AR_ROOM_PATH  AR_DIR "/room.txt"
/* the crosshair, and where the shots go: this much of the picture's height below its middle, in hundredths. h: how many rows the picture has. This is the only place: the HUD, the game and
 * the tracker all go by it. 15 in 8.9, 5 from 11.3, 12 from 13.0 (fr0g, 31 Dec: lower, for running about on the floor under his bed) */
#define AR_AIM_DROP 12
#define AR_AIM_Y(h) ((h) / 2 + (h) * AR_AIM_DROP / 100)
#define AR_MAGIC      0x46524737u
typedef struct {
    uint32_t magic;
    /* tracker -> HUD. seq is odd while being written */
    volatile uint32_t seq;
    ar_motion motion;
    int32_t wall;              /* which marker the position is for, when each is a wall of its own; -1 = one room */
    uint32_t valid, frames, tags, track_us, wait_us, period_us;
    ar_motion side;            /* a second wall in view, and where the camera is by that one */
    int32_t swall;
    uint32_t sok;
    float hang[64][3];         /* where each sheet hangs on its wall: x, y, turn. Learned from pictures with two of them in it */
    uint32_t hung;             /* goes up when they change */
    /* HUD -> tracker: where we drew lately, in 1280 x 720 pixels, so it isn't followed as scenery */
    volatile uint32_t box_seq;
    int16_t box[6][4];
    /* tracker -> HUD: the camera's clock, so that every picture is drawn once and in time (microseconds, the lower half) */
    volatile uint32_t tick;    /* when the newest picture came in, set at once */
    volatile uint32_t pic;     /* and the one the last reading is from */
    /* HUD -> tracker */
    volatile uint32_t quad_seq;   /* goes up when the three below change */
    char quad[8];              /* which quad is flying, by the name it gives itself: it may have a lens of its own in the room file */
    uint32_t analog;           /* analog video: its colours are too coarse to help */
    uint32_t off;              /* no game wanted: don't look for sheets at all */
    uint32_t race;             /* race mode (11.4): look for the spare sheets, the ones that are not part of the room */
    volatile uint32_t code;    /* the drawing that was on that newest picture, by the code in its corner: 0..15, or more if there was none */
    /* tracker -> goggles: the camera input has lost its place, for this many pictures running (ar_slide.h). Only starting the recording again cures it */
    volatile uint32_t slid;
    int32_t rid, rsid;         /* race: the numbers printed on the sheet the position is by, and on the second one */
} ar_share;
ar_share *ar_share_open(void);
/* The camera's picture as the recorder gets it has our drawing on it. So every drawing carries a number, eight tiny squares in the left bar, dark or
 * not: four bits, and the same four turned round to check. That tells how many pictures it takes until a drawing is seen, and whether one was missed */
#define AR_CODE_X 3
#define AR_CODE_Y 420
#define AR_CODE_N 3            /* pixels a square */
void ar_stay_in_memory(void);   /* our program runs from the SD card, and the system only loads what it touches: get it all in now */
uint64_t ar_now_us(void);
/* room file */
#define AR_TAGS 64             /* markers in a room, and monsters */
#define AR_MONS 32
#define AR_FRONTS 4
#define AR_QUADS 8
#define AR_NAMES 24
typedef struct {               /* what differs from quad to quad: the camera's lens, and its prop guards in the picture */
    char name[8];
    bool has_lens;
    ar_lens lens;
    int nfront, front_n[AR_FRONTS];   /* corners, in 960 x 720 */
    float front[AR_FRONTS][32][2];
} ar_quad;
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
    bool mon_turns[AR_MONS];        /* there is nothing behind it: it turns to look at you */
    bool mon_through[AR_MONS];      /* it hangs in an opening or in the air: you can fly right through it */
    float mon_life[AR_MONS];        /* more than 0: as big as life, feet on the floor, this many metres under the middle of its markers */
    uint8_t mon_spot[AR_MONS];      /* who may be there: 0 = anybody, 1 = only what stands (a doorway), 2 = only what flies (a gap with nothing under it), 3 = a big Cacodemon and nobody else, 4 = nobody, things to pick up (full game) */
    float mon_free[AR_MONS];        /* more than 0: between two sheets, with so many metres from paper to paper */
    bool mon_any[AR_MONS];          /* "any": another monster every time, or something for a gun */
    bool cycle;                     /* every move of the gun switch is one gun on; else each place of it is a gun */
    bool green;                     /* markers are looked for in the picture's green, not its brightness: coloured ink */
    int wait_us;                    /* the drawing goes to the screen this long after the camera's picture came in, always */
    int nsee;                  /* what can be seen from where, baked by bake_sight.py; 0 = everything from everywhere */
    float see[256][3];
    uint32_t see_mask[256];
    bool shade;                /* the monsters throw a shadow on the wall */
    int lead_us, trigger_ch, weapon_ch, respawn_ms;
    bool hostile;              /* fireballs */
    bool sky, wheel;
    int start_guns;                          // how many of the seven guns you have at the start, 2 to 7. Marker 08 gives you the next one
    int boss_kills;                          // so many, and he comes
    int roof_id;
    float mon_fit[AR_MONS][4];               /* "fit": how tall, where its feet are against the middle of its sheets, how far to the right, how far out; metres. 0 = the usual size */
    uint8_t mon_pack[AR_MONS];               /* 1, 2, ...: one of a pack of small ones on the floor round a post */
    ar_quad quad[AR_QUADS];                  /* "for <name>" lines. The first one has no name: any other quad */
    int nquad;
    bool glass;                /* the game on a layer of the display chip of its own (driver/glass.h). 0 = into the HUD's picture, as up to 11.1 */
    bool beam;                 /* drawing in step with the screen instead of the camera (11.4) */
    int panels;                /* Doom's bar as two round panels over the prop guards: 1 = while there is a fight, 2 = always, 0 = the two small ones */
    int osd_trigger;           /* shoot by the switches' numbers in the OSD, for stock ELRS: 0 = no, 1 = when the radio itself isn't heard, 2 = only so (to try it) */
    bool gun, flat;
    int dvr_sound;             /* the game's sound in the recording, percent; 0 = none */
    int music;                 /* the level music from DOOM1.WAD, percent; 0 = none */
    bool dvr_music;            /* and whether that is in the recording too */
    int tally;                 /* so many kills in a flight, and Doom's level-complete screen comes up when you disarm; 0 = never */
    struct { int id; char s[14]; } name[AR_NAMES];   /* "name <sheet> <words>": what a gate is called in a race */
    int nname;
    bool ok;
} ar_room;
bool ar_room_load(ar_room *r, const char *path);
const ar_quad *ar_room_quad(ar_room *r, const char *name);   /* this one is flying now: sets the lens, and gives what there is in front of the camera */
#endif
