/* Every frame of a monster is a model: Doom's own sprite on a body that bulges out a little. Made from the Doom file on the card, once, before the game starts */
enum { VX_P=48*48, VX_DIE=20, VX_GIB=30, VX_FRAMES=40 };
typedef struct {
    uint32_t pal[256];
    uint8_t *skin;            /* the sprite, four times as fine as the body */
    uint8_t px[VX_P], dep[VX_P], lit[VX_P], close[VX_P];   /* close: is there anything of it within two rows and columns? */
    ad_art pic;
} vx_frame;
static vx_frame *models[A_COUNT][VX_FRAMES];
enum { VX_TURNED = 10 };
static vx_frame *turned[A_COUNT][7][VX_TURNED];   /* and from the other sides, for those you can fly round: 45 degrees to his left, 90, .. */
#include "ar_doom.inc"
static const vx_frame *vx_select(const ag_monster *m,uint32_t ms) {
    vx_frame **seq=models[m->actor];
    if(!dm_on || !m->actor || !seq[0]) return NULL;
    if(!m->alive) return dm_dead(m,ms);
    int slot=0;   /* they stand still. Only the boss keeps his legs going, or one that is turning round, and a Lost Soul burns */
    if(m->actor==A_SPIDER || m->actor==A_SOUL || (m->turns && m->turning)) {
        slot=(ms/145u)%(seq[9]?6:seq[3]?4:seq[1]?2:1);
        if(slot>=4) slot+=4;
    }
    if(m->hurt_at && ms-m->hurt_at<HURT_MS) slot=4;
    else if(m->wind_at || m->burst) {
        const unsigned t=m->wind_at ? ms-m->wind_at : 800;
        slot=t<125?5:t<280?6:7;
        if(m->actor==A_REVENANT && !m->melee) slot=t<215?13:14;
        if(m->actor==A_VILE && t>=260 && t<1280) slot=13+(t-260)/170;
    }
    const int r=m->rot&7;
    if(r && slot<VX_TURNED && turned[m->actor][r-1][slot]) return turned[m->actor][r-1][slot];
    if(r && turned[m->actor][r-1][0]) return turned[m->actor][r-1][0];
    return seq[slot]?seq[slot]:seq[0];
}
