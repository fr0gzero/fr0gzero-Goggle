/* fr0gOS live AR: monsters that come apart. Every shot takes cubes out of them where it hits: skin first, then meat, then the skull. Hit one place often
 * enough and that piece comes off: a horn, a claw, half a face. When it dies it burns away from the wound outwards, to embers and nothing. Works on the cubes the monster is drawn with; the same monster in finer cubes has the same wounds. */
#ifndef AR_GORE_H
#define AR_GORE_H
#include "fr0g_ar_draw.h"
#define GO_N 48                 /* wounds are kept on the grid of the small cubes */
#define GO_KINDS 7
#define GO_ZONES 12             /* pieces 1..11 */
#define GO_LIMBS 7              /* pieces up to here come off altogether; the others lose their skin */
typedef struct {
    uint8_t cut[GO_N * GO_N];   /* how much has been taken off, of the 255 it is thick at most */
    uint8_t hurt[GO_ZONES];
    uint16_t off;               /* pieces that are gone, a bit each */
    bool any, pierced;
} go_wounds;
bool go_load(const uint8_t *file, uint32_t n);      /* what is under the skin, from the end of art.bin */
bool go_ready(void);
const uint32_t *go_pal(int kind, const uint32_t *pal);   /* a monster's own colours and those of meat and bone. kind: 0 eye, 1 maw, 2 skull, 3 guard, 4 zombie, 5 serpent, 6 boss */
void go_clear(go_wounds *w);
/* a shot at u, v (0..1 across and down) that goes `deep` (0..255) and `wide` (0..1 of the body) in. Returns the piece that breaks off now, or 0 */
int go_hit(go_wounds *w, int kind, float u, float v, float wide, int deep, uint32_t seed);
void go_break(go_wounds *w, int kind, int piece);
/* dying: it burns from u, v outwards in patches, 0 = not yet .. 1 = gone. go_burn works on a body fresh from go_dress, in the small cubes; go_burnt
 * calls back for every cube that went between two such moments */
void go_burn(ad_body *b, float u, float v, float t, uint32_t ms);
void go_burnt(const go_wounds *w, int kind, const uint8_t *px, float u, float v, float from, float to, void (*off)(void *, int x, int y), void *me);
int go_piece(int kind, int x, int y);               /* which piece is this cube of the fine grid? */
uint8_t go_under(int kind, int x, int y);           /* and its colour under the skin, 247..255, 0 = none of its own */
/* the body with its wounds, n cubes across: fills in `out` (its art, colours, depth, light). whole: as it is without wounds */
void go_dress(const go_wounds *w, int kind, const ad_body *whole, const uint8_t *filled, ad_body *out);
#endif
