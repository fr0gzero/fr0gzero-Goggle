/* fr0gOS live AR: the game. Monsters live at fixed places in the room; a virtual trigger shoots whatever solid pixel is
 * under the crosshair. Purely visual: takes a button and a pose, returns pictures and sounds to play. Never touches the quad. */
#ifndef AR_GAME_H
#define AR_GAME_H
#include "fr0g_ar_draw.h"
#define AG_MAX 24
#define AG_EVENTS 8
typedef enum { AG_CENTIPEDE, AG_EYE, AG_MAW, AG_KINDS } ag_kind;
typedef enum { AGE_SHOT = 1, AGE_HIT, AGE_KILL, AGE_WAKE, AGE_CLEAR, AGE_RAISE, AGE_BURST, AGE_GOT, AGE_EMPTY, AGE_OVER, AGE_AGAIN, AGE_GAT, AGE_BOX, AGE_SWAP } ag_event;
typedef enum { AG_SHOTGUN, AG_MINIGUN, AG_WEAPONS } ag_weapon;
typedef struct {
    ag_kind kind;
    int wall;                                /* which marker's wall it lives on; -1 = the one room they all share */
    float home[3], side[3], wander, tall;    /* feet, walking direction, how far, height; room units */
    int hp;
    uint32_t born, hurt_at, dead_at;         /* ms, 0 = no */
    bool alive, awake;
    float hit[24][2];                        /* where shots struck: up the body and across it, in body heights */
    uint32_t hit_ms[24];
    int nhit;                                /* counts on; the last 24 are kept */
    bool messy;                              /* killed from close by: the other way to go */
    float drop[3];                           /* shells it left behind when it died, and since when they lie there; 0 = none */
    uint32_t drop_at;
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
    bool let_go;                             /* this pull started a new run: it has to be let go before it fires */
    ag_event ev[AG_EVENTS];
    int nev;
    bool flat;                               /* monsters lie against the wall behind them (side = to the right along it) instead of always facing you */
    bool gun;                                /* there is a shotgun: it comes up when a monster shows and goes away after */
    bool want;                               /* a pull that came just before the gun was ready */
    uint32_t want_at, respawn_ms;            /* respawn_ms: a dead monster comes back after this long; 0 = never */
    uint32_t seen_from, seen_at;             /* ms: when a monster came into view, and when one was last there; 0 = no */
    uint32_t last_ms;
    float lift;                              /* 0 = gun put away, 1 = up and ready */
    int wall;                                /* whose wall the pose is for; -1 = one room */
    ag_weapon weapon, next;                  /* in hand, and the one asked for */
    int ammo[AG_WEAPONS];                    /* left to fire: shells, bullets. Kills drop more */
    uint32_t spin_at, spun_at;               /* minigun: when the barrels started turning, and when they were last driven; 0 = still */
    int got;                                 /* what the last pick-up was */
    float reach;                             /* metres: come this close to the shells to pick them up */
    uint32_t got_at, over_at, dry_at;        /* ms: last pick-up; when the run ended (no shells left, none to find); last click on empty; 0 = no */
    ad_box hud_box[2];                       /* ammo counter, message: they sit still on the screen, so the tracker has to know */
    ad_box gun_box;                          /* where the gun was drawn last frame, for the tracker; empty when it's away */
    ad_box box[2 * AG_MAX + 10];                  /* what each monster, and the gun, covered in the last frame */
    int nbox, shown;                         /* the first `shown` boxes are monsters */
} ar_game;
#define AG_SHELLS 4                          /* a full load; a pick-up fills it up again */
#define AG_BULLETS 50                        /* in a box */
#define AG_BULLETS_MAX 200
#define AG_GAT_MS 100                        /* minigun: one bullet every so often; MK5-1's LEDs run at the same pace */
#define AG_SPIN_MS 200                       /* and this long to spin up first */
#define AG_FLASH_MS 260                      /* the screen glows this long after a pick-up */
#define AG_GUN_MS 980                        /* bang to ready */
#define AG_GUN_HOLD 1500                     /* the gun stays up this long after the last monster has gone from view */
int ag_flash(const ar_game *g, uint32_t ms);   /* 0 = none, else the glow: every how many rows to paint one yellow */
bool ag_art_load(const char *path);           /* the monsters' pictures, art.bin; without them there is nothing to see */
void ag_init(ar_game *g, const ar_lens *lens, float ox, float oy, const float up[3], float unit);
bool ag_add(ar_game *g, ag_kind k, const float feet[3], const float side[3], float wander_m);
/* One frame. pose = NULL when tracking isn't trusted: nothing is drawn and the trigger does nothing.
 * Draws into p (already wiped where the last frame drew); returns the pixels used. */
ad_box ag_frame(ar_game *g, uint32_t ms, const ar_se3 *pose, bool trigger, float aim_x, float aim_y, const ad_plane *p);
#endif
