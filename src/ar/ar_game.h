/* fr0gOS live AR: the game. Monsters live at fixed places in the room; a virtual trigger shoots whatever solid pixel is
 * under the crosshair. Purely visual: takes a button and a pose, returns pictures and sounds to play. Never touches the quad. */
#ifndef AR_GAME_H
#define AR_GAME_H
#include "fr0g_ar_draw.h"
#define AG_MAX 24
#define AG_EVENTS 8
typedef enum { AG_BOGBOT, AG_GULPER, AG_KINDS } ag_kind;
typedef enum { AGE_SHOT = 1, AGE_HIT, AGE_KILL, AGE_WAKE, AGE_CLEAR } ag_event;
typedef struct {
    ag_kind kind;
    float home[3], side[3], wander, tall;    /* feet, walking direction, how far, height; room units */
    int hp;
    uint32_t born, hurt_at, dead_at;         /* ms, 0 = no */
    bool alive, awake;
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
    ad_box box[AG_MAX];                      /* what each monster covered in the last frame */
    int nbox;
} ar_game;
void ag_init(ar_game *g, const ar_lens *lens, float ox, float oy, const float up[3], float unit);
bool ag_add(ar_game *g, ag_kind k, const float feet[3], const float side[3], float wander_m);
/* One frame. pose = NULL when tracking isn't trusted: nothing is drawn and the trigger does nothing.
 * Draws into p (already wiped where the last frame drew); returns the pixels used. */
ad_box ag_frame(ar_game *g, uint32_t ms, const ar_se3 *pose, bool trigger, float aim_x, float aim_y, const ad_plane *p);
#endif
