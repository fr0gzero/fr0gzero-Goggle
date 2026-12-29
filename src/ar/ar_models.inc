/* Doom's own monsters: every frame as it is in the Doom file on the card, pixel for pixel, and for the few you can fly round all eight sides of them, as Doom has them. Made once, before the game starts */
enum { VX_P=48*48, VX_FRAMES=20, VX_TURNED=8 };
struct vox_slot;
typedef struct {
    int w, h;
    uint8_t *ix, *rim;        /* colours by number; rim: what can be seen of the same picture a little further back */
    float k, bx, by;          /* where its pixels are in his square: across = bx + k * column, down = by + k * row, 0..1 */
    uint8_t px[VX_P];         /* the same square, 48 x 48: what a shot goes by */
    const uint32_t *pal;
    struct vox_slot *vox;     /* he has depth (ar_vox.inc): this is one of many pictures of him, */
    uint8_t cell;             /* and this many of its pixels are one step on the map of it. 0 = Doom's own picture */
} vx_frame;
static const vx_frame *vox_frame(const ag_monster *m, int slot, uint32_t ms);
enum { ASH_0=245, ASH_N=4, EMB_0=ASH_0+ASH_N, EMB_N=3, MEAT=253 };   /* the last colours are nobody's: ash, embers and meat */
static vx_frame *models[A_COUNT][VX_FRAMES];
static vx_frame *turned[A_COUNT][7][VX_TURNED];   /* 45 degrees to his left, 90, .. */
static uint32_t dm_pal[A_COUNT][256];
#include "ar_doom.inc"
static const vx_frame *vx_select(const ag_monster *m,uint32_t ms) {
    vx_frame **seq=models[m->actor];
    if(!dm_on || !m->actor || !seq[0]) return NULL;
    const vx_frame *solid_=NULL;
    const int r=m->turns?m->rot&7:0;
    if(r && turned[m->actor][r-1][0]) seq=turned[m->actor][r-1];   /* as he looks from where you are */
    if(!m->alive) return (solid_=vox_frame(m,seq[4]?4:0,ms))?solid_:seq[4]?seq[4]:seq[0];   /* caught as he was hit */
    int slot=0;   /* they stand still. Only a Lost Soul burns, and he who has to turn round moves his feet */
    if(m->actor==A_SOUL) slot=(ms/145u)&1;
    else if(m->turns && m->turning) slot=(ms/190u)&3;   /* he steps round on the spot */
    if(m->hurt_at && ms-m->hurt_at<HURT_MS) slot=4;
    else if(m->wind_at || m->burst) {
        const unsigned t=m->wind_at ? ms-m->wind_at : 800;
        slot=t<125?5:t<280?6:7;
        if(m->actor==A_REVENANT && !m->melee) slot=t<215?13:14;
        if(m->actor==A_VILE && t>=260 && t<1280) slot=13+(t-260)/170;
    }
    if((solid_=vox_frame(m,models[m->actor][slot]?slot:0,ms))) return solid_;
    return (!r || slot<VX_TURNED) && seq[slot]?seq[slot]:seq[0];
}
