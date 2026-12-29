/* fr0gOS live AR: the game. Monsters live at fixed places in the room; a virtual trigger shoots whatever solid pixel is
 * under the crosshair. Everything is drawn in the game's own pixels, two of the screen's each way. Purely visual: takes a button and a pose, returns pictures and sounds to play. Never touches the quad. */
#ifndef AR_GAME_H
#define AR_GAME_H
#include "fr0g_ar_draw.h"
#include "ar_card.h"
#include "ar_cast.h"
#define AG_MAX 32
#define AG_EVENTS 20
#define AG_CARDS 10
#define AG_PROPS 8
#define AG_BOXES (2 * AG_MAX + 32)
#define AG_SHELLS 16                         /* full loads: you start with them, and a pick-up fills that gun up again */
#define AG_BULLETS 200
#define AG_ROCKETS 10
#define AG_CELLS 200                         /* for the last four guns */
typedef enum { AG_CENTIPEDE, AG_EYE, AG_MAW, AG_SKULL, AG_GUARD, AG_ZOMBIE, AG_IMP, AG_BOSS, AG_KINDS } ag_kind;   /* from the eye on they are made of cubes; the guard stands, the others float */
typedef enum { AGE_SHOT = 1, AGE_HIT, AGE_KILL, AGE_WAKE, AGE_CLEAR, AGE_RAISE, AGE_BURST, AGE_GOT, AGE_EMPTY, AGE_OVER, AGE_AGAIN, AGE_GAT, AGE_BOX, AGE_SWAP, AGE_BEAM, AGE_FIRE, AGE_BOOM, AGE_OUCH, AGE_LAUNCH, AGE_BLAST, AGE_RIP, AGE_BURN, AGE_STAGGER, AGE_RAM, AGE_SUPER, AGE_PLASMA, AGE_CHARGE, AGE_BFG, AGE_SIZZLE, AGE_BFGHIT, AGE_ROAR, AGE_FALL, AGE_BEST, AGE_SAW, AGE_REV } ag_event;   /* RIP: a piece comes off. BURN: a dead one goes up in embers */
typedef enum { AG_SHOTGUN, AG_MINIGUN, AG_ROCKET, AG_SUPER, AG_PLASMA, AG_BFG, AG_SAW, AG_WEAPONS } ag_weapon;   /* Doom's own, and no others */
typedef enum { AG_SHELL, AG_BULLET, AG_RKT, AG_CELL, AG_POOLS, AG_HEALTH = AG_POOLS } ag_pool;   /* what the guns eat, and what is dropped: one of these, or a health pack */
extern const uint8_t AG_ORDER[AG_WEAPONS];   /* the guns as they stand on the bar */
#define AG_DIAL 9                            /* the radio's wheel has nine places: MK5-1's lights go by them. Two of the guns have two places each */
extern const uint8_t AG_PLACE[AG_DIAL];
extern const char *const AG_NAME[AG_WEAPONS];
#define AG_BOLTS 10
typedef struct { bool on; ag_weapon w; int wall; float b[3]; uint32_t at; } ag_bolt;   /* on its way from the gun to b; wall -99: nowhere, it is only seen. Also what is left of one: a splash */
typedef struct {                             /* a fireball on its way */
    bool on, missed, shot, big;              /* shot: a zombie's bullet, small and quick; big: the boss threw it */
    bool homing, missile;
    uint8_t damage;
    uint8_t colour;                          /* fire, plasma, acid */
    float p[3], v[3];                        /* on the wall's own map; room units, and per second */
    uint32_t burst_at;                       /* it has hit something; 0 = still flying */
    uint32_t at;                             /* ms: thrown */
    float from;                              /* and how big it was then: small monsters throw small ones that grow */
} ag_ball;
#define AG_BALLS 12
typedef struct {
    uint8_t actor, burst, item;
    bool summoned, melee;
    uint32_t seen_ms;
    ag_kind kind;
    int wall;                                /* which marker's wall it lives on; -1 = the one room they all share */
    float home[3], side[3], wander, tall;    /* feet, walking direction, how far, height; room units */
    bool any;                                /* a different kind every time, and now and then a pick-up instead */
    uint8_t spot;                            /* who may be here: 0 = anybody, 1 = what stands, 2 = what flies, 3 = a big Cacodemon, 4 = nobody: things to pick up, 5 = one of the big ones, under the box */
    float free;                              /* between two sheets with this much room, metres; 0 = not */
    float fit[4];                            /* measured, for this place alone: how tall, where its feet are against the middle of its sheets, how far to the right, and how far out, metres. 0 = the usual */
    uint8_t pack;                            /* one of a pack of small ones round a post: which, from 1. All distances are smaller there: AG_SMALL */
    float life, floor[3];                    /* as big as life: metres from its markers down to the floor, and that spot on the floor. 0: hangs under its marker */
    bool through;                            /* there is no wall behind it: at half health it staggers, and you can fly right through it */
    bool turns;                              /* you can get all the way round it: it turns to look at you */
    int hp;
    uint32_t born, hurt_at, dead_at;         /* ms, 0 = no */
    bool alive, awake, arrives;              /* arrives: he wasn't here before */
    float hit[24][2];                        /* where shots struck: up the body and across it, in body heights */
    uint32_t hit_ms[24];
    int nhit;                                /* counts on; the last 24 are kept */
    bool messy;                              /* killed from close by: the other way to go */
    float drop[3];                           /* shells it left behind when it died, and since when they lie there; 0 = none */
    uint32_t drop_at;
    ag_pool drops;                           /* what it is */
    uint8_t arg;                             /* which gun it is */
    ag_weapon staggered_by;
    bool treat, plain;                       /* it is here in the monster's place; the next one to come is a monster, whatever you need */
    uint32_t drop_seen;                      /* when it was last on the screen; 0 = not yet */
    uint8_t dressed;                         /* whose size it has now (ar_doom.inc); 0 = its kind's */
    bool rammed;                             /* flown into */
    bool gibbed;                             /* blown to bits: there is no body */
    uint32_t wind_at, fire_at;               /* rearing up to throw something since; the next one due. 0 = no */
    float beam, vis;                         /* 0..1: how far it has beamed in; how surely it is in view (thins out when the camera loses its place) */
    uint32_t shown_at;                       /* when it was last in view; 0 = never */
    float lean, lean_v, squash, squash_v;    /* it is thrown about by what hits it, and springs back: radians, and how much shorter and wider */
    float last_hit[2];                       /* across and down the body, 0..1: where it starts to burn when it dies */
    float burnt;                             /* and how far that is, 0..1 */
    uint32_t drip_at;
    float mu;                                /* a metre in its own little world: less for a monster made small, with all that comes off it */
    uint32_t stag_at;                        /* staggering since: fly into it. 0 = no */
    uint32_t ram_ms;                         /* while it does: when it was last seen, where from the camera, and how fast that changes a second */
    float ram_r[3], ram_v[3];
    uint8_t rot;                             /* which side of him you see: 0 = the front, then 45 degrees at a time to his left */
    bool turning;
    uint32_t turn_ms;
    uint8_t sight;                           /* 0..6: counts up while in sight, down while a wall is in the way; drawn from 3 */
} ag_monster;
/* what lies about: ammo of one kind, or one of these */
enum sky_gift { GIFT_NONE, GIFT_GUN, GIFT_AMMO, GIFT_HEALTH, GIFT_RAGE };
typedef enum { SKY_GUNS, SKY_BOSS } sky_phase;
typedef struct {
    bool on, wheel_set;
    int roof, unlocked, wheel;
    int shop;                                /* the place where the guns are, counted from 1; 0 = none */
    int guard;                               /* the big one under the box, before the boss; -1 = none */
    int base_n;
    sky_phase phase;
    uint32_t phase_at, rage_at, saw_at, won_at;   /* won_at: the boss fell */
    int wins;
    float under[3];                          /* the middle of the box's lower side */
    int kills, need;                         /* so many until the boss comes */
    int cuts;                                /* the boss: how many times you have been at him with the saw. The second one finishes him */
    int chip_hp;
    uint32_t chip_at;
    int start;                               /* guns at the start of a run */
    uint32_t met_at;                         /* the boss was last in view */
    struct { uint8_t what, arg; uint32_t taken, since, seen; } place[AG_MAX];   /* a place with things: what it has now (enum sky_gift; arg: which ammo, or which gun), when the last was taken, since when this one lies there, and when it was last in view */
} sky_state;
typedef struct {                             /* the start menu (fr0g_menu.c) */
    bool god, guns, ammo, trigger;           /* IDDQD: nothing hurts you. IDKFA: every gun from the start. ammo: it never runs out. trigger: the gun fires by itself at whatever is under the crosshair */
    int need;                                /* kills until the boss comes; 0 = he is there from the start */
    int skill;                               /* 0 easy, 1 as it should be, 2 hard, 3 nightmare */
} ag_options_t;
typedef struct {
    sky_state sky;
    ag_options_t opt;
    cd_card card[AG_CARDS];                  /* the monsters, ready to be drawn a row at a time on the screen itself (ar_card.h), the furthest first. They lie under everything on the plane */
    int ncard;
    const int16_t (*prop)[AG_PROPS];         /* the prop guards in the camera's picture, by the plane's rows: from where to where, left to right. They are in front of whoever is there. NULL = none */
    ar_lens lens;                            /* for the plane's pixels, picture starting at (ox, oy) */
    float ox, oy, up[3], unit;               /* unit: room units per metre */
    ag_monster m[AG_MAX];
    int n, alive;
    int nsee;                                /* look-out points and what can be seen from each; 0 = no walls */
    const float (*see)[3];
    const uint32_t *see_mask;
    uint32_t score, kills, shots, last_shot, landed, landed_at;   /* landed: shots that hit somebody */
    struct { uint32_t at, seen, kills; bool dead; } tick;   /* the hit marker: since when, how far it has looked, and whether the last hit killed */
    bool held;                               /* trigger was down last time */
    bool on_him;                             /* somebody is under the crosshair */
    bool let_go;                             /* this pull started a new run: it has to be let go before it fires */
    ag_event ev[AG_EVENTS];
    uint8_t ev_who[AG_EVENTS];               /* which monster it was (enum ag_actor), 0 = the player or nobody */
    int nev;
    bool flat;                               /* monsters lie against the wall behind them (side = to the right along it) instead of always facing you */
    bool gun;                                /* there is a shotgun: it comes up when a monster shows and goes away after */
    bool want;                               /* a pull that came just before the gun was ready */
    uint32_t want_at, respawn_ms;            /* respawn_ms: a dead monster comes back after this long; 0 = never */
    uint32_t seen_from, seen_at;             /* ms: when a monster came into view, and when one was last there; 0 = no */
    uint32_t last_ms;
    struct {
        float anchor;
        int source,slot,count;
        uint32_t at,moves;
    } dial;
    float lift;                              /* 0 = gun put away, 1 = up and ready */
    int wall;                                /* whose wall the pose is for; -1 = one room */
    float eye[3];                            /* where he was last, and at which wall */
    int eye_wall;
    bool eye_on;
    bool ghost;                              /* the wall seen a moment ago (by the caller): its monsters thin out there instead of blinking off */
    int gwall;
    ar_se3 gpose;
    ag_weapon weapon, next;                  /* in hand, and the one asked for */
    int ammo[AG_POOLS];                      /* left to fire: shells, bullets, rockets, cells. Kills drop more */
    ag_weapon asked;                         /* what `next` was, and when he last changed it: the gun is up for a while then, monster or not */
    uint32_t flip_at;
    ag_bolt bolt[AG_BOLTS], splash[AG_BOLTS];
    uint32_t charge_at;                      /* the BFG is winding up since */
    uint32_t spin_at, spun_at;               /* minigun: when the barrels started turning, and when they were last driven; 0 = still */
    unsigned dropped, collected, expired;
    char got[40];                            /* what it says about the last pick-up */
    uint8_t took, took_arg;                  /* and the thing itself, on its way to you */
    uint32_t took_at;
    float took_from[3], took_xy[2], took_metre;
    float eye_was[3];                        /* where you were a picture ago */
    uint32_t rng;
    struct { bool on; int wall; float a[3], b[3]; uint32_t at; } rocket;       /* on its way from a to b, always for AG_FLY_MS */
    struct { bool on; int wall; float p[3]; uint32_t at; } boom[2];
    bool shade;                              /* a shadow on the wall */
    bool hostile;                            /* they throw fireballs */
    ag_ball ball[AG_BALLS];
    int ball_wall;
    int hp;                                  /* yours, 0..100 */
    uint32_t hurt_at;
    int hurt;                                /* and how much it was, of 100 */
    bool down;                               /* killed: over_at says when */
    uint32_t ram_at, rams;                   /* the last one you were at with the saw, and how many in a row */
    float ram_xy[2];                         /* where on the screen */
    bool ram_boss;
    float eye_v[3];                          /* how fast you fly, along this wall's own axes, a second */
    uint32_t eye_ms;
    ar_se3 last_pose;
    bool seen_pose, sawed;                   /* sawed: the saw was out for a cut a moment ago */
    bool side_on;                            /* a second wall in view: whose, and where you are at it. Its monsters are drawn, and leave you alone */
    int swall;
    ar_se3 spose;
    bool hold, hold_side;                    /* this wall, or that one, has only just come into view: nobody new is let in yet, until it is sure how it hangs */
    uint32_t got_at, over_at, dry_at;        /* ms: last pick-up; when the run ended (no shells left, none to find); last click on empty; 0 = no */
    ad_box hud_box[5];                       /* ammo counter, message, health, the warning, lap times: they sit still on the screen, so the tracker has to know */
    uint32_t cubes;                          /* loose cubes in the air, for the logs */
    ad_box gun_box;                          /* where the gun was drawn last frame, for the tracker; empty when it's away */
    ad_box box[AG_BOXES];             /* what each monster, and the gun, covered in the last frame */
    int nbox, shown;                         /* the first `shown` boxes are monsters */
    /* 8.3: ammo and health are on panels of their own (fr0g_ar_cowl.c), in front of the monsters and behind the gun. Where those are on the screen: the first
     * row, how many, and for each from where to where, left and right. NULL = the two little panels are drawn here, as before */
    const int16_t (*cowl)[2][2];
    int cowl_y, cowl_h;
} ar_game;
#define AG_BALL_HURTS 20
#define AG_STAGGER 50                        /* percent of its health left: it staggers */
#define AG_BOSS_STAGGER 25                   /* the boss: a lot less, and only flying into it finishes it */
#define AG_STAGGER_MS 8000                   /* and pulls itself together again after this long */
#define AG_RAM_M .55f                        /* metres from the lens to the nearest bit of him: near enough for the saw. The same for all of them */
#define AG_SAW_MS 620                        /* the saw is out this long, and then the gun is back */
#define AG_RAM_MS 950                        /* the cut across the screen, and what splashes on the glass */
#define AG_RAM_ROW_MS 20000                  /* the next one within this long counts as in a row */
#define AG_RAM_HP 25
#define AG_HURT_HP 50                        /* below this they drop health packs */
#define AG_LOW_HP 30                         /* below this the warning stays on the screen */
#define AG_MED_HP 50                         /* what a health pack gives */
#define AG_TREAT_MS 30000                    /* one that hangs there instead of a monster waits this long to be found */
#define AG_PICKUP_MS 12000u                  /* what a monster leaves lies there this long, and as long as you are there it doesn't go at all */
#define AG_GUN_MS_LEFT 25000u                /* a gun lies there longer */
#define AG_TAKE_M .46f                       /* metres from the lens: there you have it. The same for everything, everywhere */
#define AG_LEFT_MS 1000                      /* what they leave is gone once it has been off the screen this long */
#define AG_DOWN_MS 7000                      /* killed: a new run starts by itself after this long, so the message never stays in the way */
#define AG_GAT_MS 100                        /* minigun: one bullet every so often; MK5-1's LEDs run at the same pace */
#define AG_SPIN_MS 200                       /* and this long to spin up first */
#define AG_FLIP_MS 5000                      /* another gun picked: it stays up this long, monster or not */
#define AG_CHARGE_MS 850                     /* BFG: from the pull to the shot */
#define AG_ROCKET_MS 1000                    /* one rocket to the next */
#define AG_FLY_MS 420                        /* a rocket always takes this long, near or far: MK5-1's LEDs count the same time and light up with the explosion */
#define AG_BLAST_M 1.0f                      /* metres: what is this near gets hurt */
#define AG_GOT_MS 1700                       /* what it was stays up this long */
#define AG_FLASH_MS 700                      /* the bar is lit this long after a pick-up, */
#define AG_HURT_MS 480                       /* and red when you are hit */
#define AG_BEAM_MS 760                       /* a monster takes this long to beam in */
#define AG_FADE_MS 200                       /* and to thin out when the camera loses its place */
#define AG_BURN_MS 1500                      /* killed: it burns away to embers in this time */
#define AG_CHUNK_MS 1750                     /* killed by a rocket: the big pieces it is blown into last this long */
#define AG_AWAY_MS 1200                      /* out of view for longer than this: it beams in again */
#define AG_GUN_MS 980                        /* bang to ready */
#define AG_GUN_HOLD 1500                     /* the gun stays up this long after the last monster has gone from view */
#define AG_SMALL .35f
void ag_cast(ar_game *g,int i,int tag);
void ag_pack(ar_game *g, int i, int which);   /* one of the small ones round a post. After ag_cast */
void ag_looks(ar_game *g);                   /* once, after the model pack: monsters to stand in for the ones it doesn't have */
/* A predicted pose alone must never keep the game on screen outdoors. */
static inline bool ag_visible(uint64_t *seen,uint64_t now,bool fresh_tag) {
    if(fresh_tag) *seen=now;
    return *seen && now-*seen<3000000u;
}
void ag_hide(ar_game *g);
ad_box ag_notice(const ad_plane *p, const char *top, const char *under);   /* two lines of text, high in the middle */
bool ag_scroll(ar_game *g, uint32_t ms, int source, float value);
bool ag_sky_start(ar_game *g, int roof);
int ag_boss_in(const ar_game *g);   /* seconds until the boss is back, once he has fallen for the first time. 0 = he comes after so many kills */
void ag_options(ar_game *g, const ag_options_t *o);   /* from the start menu. Before the first arming a change starts the run again */
void ag_select(ar_game *g, int weapon);
bool ag_can(const ar_game *g, ag_weapon w);   /* enough left for one shot */
int ag_hurt(const ar_game *g, uint32_t ms);   /* how red the whole picture is, 0 to 255 */
int ag_lit(const ar_game *g, uint32_t ms, bool health);   /* how the ammo or the health on the bar is lit: gold 1 to 4, red -1 to -4 */
int ag_light(const ar_game *g, uint32_t ms);   /* the muzzle flash: 0 = dark, 1 to 3 = how bright */
const uint32_t *ag_icon(ag_pool w, int *wide, int *tall);   /* the picture of what it is loaded with; NULL without art.bin */
const char *ag_doom_load(const char *const *dirs, int n);   /* after ag_art_load: monsters, guns, pick-ups and letters from the Doom files on the card. Their names, or NULL */
void ag_vox_load(const ar_game *g, const char *path);   /* after ag_looks: vox.bin, the monsters with depth. Read by a thread of its own; until then, and without it, they are Doom's sprites */
const char *ag_vox_said(void);               /* once, when it is there: what it was. NULL otherwise */
int ag_doom_boss(void);                      /* whose pictures and voice the boss has */
bool ag_doom(void);                          /* the monsters are Doom's own */
bool ag_art_load(const char *path);           /* the monsters' pictures, art.bin; without them there is nothing to see */
void ag_init(ar_game *g, const ar_lens *lens, float ox, float oy, const float up[3], float unit);
void ag_room(ar_game *g, int wall, float free);   /* the two sheets of this wall leave so much room between them, now that they have been seen to hang there */
void ag_spot(ar_game *g, int i, int spot, float free);   /* after ag_add, before ag_life */
void ag_life(ar_game *g, int i, float under);   /* as big as life, standing on the floor that is this many metres under its markers */
void ag_size(ar_game *g, int i, float scale);   /* after ag_add: 1 = full size */
bool ag_add(ar_game *g, ag_kind k, const float feet[3], const float side[3], float wander_m);
/* One frame. pose = NULL when tracking isn't trusted: nothing is drawn and the trigger does nothing.
 * Draws into p (already wiped where the last frame drew); returns the pixels used. */
ad_box ag_frame(ar_game *g, uint32_t ms, const ar_se3 *pose, bool trigger, float aim_x, float aim_y, const ad_plane *p);
#endif
