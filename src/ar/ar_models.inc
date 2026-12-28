/* Doom's own monsters: every frame as it is in the Doom file on the card, pixel for pixel, and the few you can fly round as little blocks (ar_vox.c). Made once, before the game starts */
enum { VX_P=48*48, VX_FRAMES=20, VX_POSES=2 };
typedef struct {
    int w, h;
    uint8_t *ix, *rim;        /* colours by number; rim: what can be seen of the same picture a little further back */
    float k, bx, by;          /* where its pixels are in his square: across = bx + k * column, down = by + k * row, 0..1 */
    uint8_t px[VX_P];         /* the same square, 48 x 48: what a shot goes by */
    const uint32_t *pal;
} vx_frame;
enum { ASH_0=245, ASH_N=4, EMB_0=ASH_0+ASH_N, EMB_N=3, MEAT=253 };   /* the last colours are nobody's: ash, embers and meat */
static vx_frame *models[A_COUNT][VX_FRAMES];
static vox_model vox[A_COUNT][VX_POSES];   /* he stands there, he aims */
static uint32_t dm_pal[A_COUNT][256];
#include "ar_doom.inc"
static bool is_vox(const ag_monster *m) { return dm_on && m->turns && vox[m->actor][0].n; }
static const vx_frame *vx_select(const ag_monster *m,uint32_t ms) {
    vx_frame **seq=models[m->actor];
    if(!dm_on || !m->actor || !seq[0]) return NULL;
    if(!m->alive) return seq[4]?seq[4]:seq[0];   /* caught as he was hit */
    int slot=0;   /* they stand still. Only a Lost Soul burns */
    if(m->actor==A_SOUL) slot=(ms/145u)&1;
    if(m->hurt_at && ms-m->hurt_at<HURT_MS) slot=4;
    else if(m->wind_at || m->burst) {
        const unsigned t=m->wind_at ? ms-m->wind_at : 800;
        slot=t<125?5:t<280?6:7;
        if(m->actor==A_REVENANT && !m->melee) slot=t<215?13:14;
        if(m->actor==A_VILE && t>=260 && t<1280) slot=13+(t-260)/170;
    }
    return seq[slot]?seq[slot]:seq[0];
}
