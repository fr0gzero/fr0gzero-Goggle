/* fr0gOS live AR: the game. Monsters live at fixed places in the room; a virtual trigger shoots whatever solid pixel is
 * under the crosshair. Purely visual: takes a button and a pose, returns pictures and sounds to play. Never touches the quad. */
#ifndef AR_GAME_H
#define AR_GAME_H
#include "fr0g_ar_draw.h"
#define AG_MAX 24
#define AG_EVENTS 8
typedef enum { AG_BOGBOT, AG_GULPER, AG_WICKLING, AG_CENTIPEDE, AG_KINDS } ag_kind;
typedef enum { AGE_SHOT = 1, AGE_HIT, AGE_KILL, AGE_WAKE, AGE_CLEAR, AGE_RAISE, AGE_BURST } ag_event;
typedef struct {
    ag_kind kind;
    float home[3], side[3], wander, tall;    /* feet, walking direction, how far, height; room units */
    int hp;
    uint32_t born, hurt_at, dead_at;         /* ms, 0 = no */
    bool alive, awake;
    float hit[10][2];                        /* where pellets struck: up the body and across it, in body heights */
    int nhit;
    uint32_t hit_at;
    bool messy;                              /* killed from close by: the other way to go */
    uint8_t sight;                           /* 0..6: counts up while in sight, down while a wall is in the way; drawn from 3 */
} ag_monster;
typedef struct {
    ar_lens lens;                            /* for the plane's pixels, picture starting at (ox, oy) */
    float ox, oy, up[3], unit;               /* unit: room units per metre */
    ag_monster m[AG_MAX];
    int n, alive;
    int nsee;                                /* look-out points and what can be seen from each; 0 = no walls */
    const float (*see)[3];
    const uint32_t *see_mask;
    uint32_t score, kills, shots, last_shot;
    bool held;                               /* trigger was down last time */
    ag_event ev[AG_EVENTS];
    int nev;
    bool flat;                               /* monsters lie against the wall behind them (side = to the right along it) instead of always facing you */
    bool gun;                                /* there is a shotgun: it comes up when a monster shows and goes away after */
    bool want;                               /* a pull that came just before the gun was ready */
    uint32_t want_at, respawn_ms;            /* respawn_ms: a dead monster comes back after this long; 0 = never */
    uint32_t seen_from, seen_at;             /* ms: when a monster came into view, and when one was last there; 0 = no */
    uint32_t last_ms;
    float lift;                              /* 0 = gun put away, 1 = up and ready */
    ad_box gun_box;                          /* where the gun was drawn last frame, for the tracker; empty when it's away */
    ad_box box[AG_MAX + 4];                  /* what each monster, and the gun, covered in the last frame */
    int nbox;
} ar_game;
#define AG_GUN_MS 980                        /* bang to ready */
#define AG_GUN_HOLD 1500                     /* the gun stays up this long after the last monster has gone from view */
void ag_init(ar_game *g, const ar_lens *lens, float ox, float oy, const float up[3], float unit);
bool ag_add(ar_game *g, ag_kind k, const float feet[3], const float side[3], float wander_m);
/* One frame. pose = NULL when tracking isn't trusted: nothing is drawn and the trigger does nothing.
 * Draws into p (already wiped where the last frame drew); returns the pixels used. */
ad_box ag_frame(ar_game *g, uint32_t ms, const ar_se3 *pose, bool trigger, float aim_x, float aim_y, const ad_plane *p);
#endif
