/* Doom II spawn health. Windup, burst spacing and
 * recovery in ms. Long-range attacks have visible travel time in AR. */
typedef struct {
    int hp;
    unsigned wind, count, gap, rest, damage;
} ag_profile;
static const ag_profile enemy[A_ITEMS] = {
    [A_CACO]     = {400,430,1,0,2040,16},
    [A_SOUL]     = {300,300,1,0,1300,9},   /* three times Doom's: he keeps the hole in the door */
    [A_SHOT]     = {30,460,1,0,2500,5},
    [A_ZOMBIE]   = {20,430,1,0,2400,7},
    [A_IMP]      = {60,400,1,0,2000,12},
    [A_SPIDER]   = {4000,560,3,430,1700,16},   /* the boss, whoever plays him: three at a time */
    [A_HEAVY]    = {70,420,5,130,1850,4},
    [A_KNIGHT]   = {500,440,1,0,1950,18},
    [A_BARON]    = {1000,390,1,0,1700,22},
    [A_DEMON]    = {150,280,1,0,780,17},
    [A_ARACH]    = {500,420,5,165,1430,9},
    [A_REVENANT] = {300,410,1,0,1890,18},
    [A_MANCUBUS] = {600,540,3,330,2100,13},
    [A_VILE]     = {700,1480,1,0,2800,28},
    [A_CYBER]    = {4000,530,3,410,2450,24},
    [A_SS]       = {50,390,2,160,1700,6}
};
static int full_hp(const ag_monster *m) {
    return m->actor ? enemy[m->actor].hp : KIND[m->kind].hp;
}
static const uint8_t rotation[]={
    A_SHOT,A_IMP,A_ZOMBIE,A_DEMON,A_HEAVY,A_CACO,A_REVENANT,
    A_SS,A_KNIGHT,A_ARACH,A_MANCUBUS,A_VILE,A_BARON,A_CYBER
};
static bool ag_here(int actor);
static bool flies(int actor) { return actor==A_CACO || actor==A_SOUL; }
static bool big_one(int a) { return a==A_MANCUBUS || a==A_BARON || a==A_KNIGHT || a==A_ARACH; }
static const uint8_t bigs[]={A_MANCUBUS,A_KNIGHT,A_ARACH,A_BARON};
/* a doorway is eighty centimetres wide: these would be no bigger than dogs in it */
static bool too_wide(int a) { return a==A_MANCUBUS || a==A_ARACH; }
static bool suits(const ag_monster *m,int actor) { if(m->spot==5) return big_one(actor); if(m->spot<2 && m->through && too_wide(actor)) return false; return m->spot==3 ? actor==A_CACO : !m->spot || (m->spot==2)==flies(actor); }   /* nothing that stands hangs in the air, and a doorway is for what stands */
static void next_actor(ag_monster *m) {
    static const uint8_t fly[]={A_CACO,A_SOUL};
    const uint8_t *all=m->spot==5?bigs:m->spot>=2?fly:rotation;
    const unsigned n=m->spot==5?sizeof bigs:m->spot>=2?sizeof fly:sizeof rotation;
    unsigned i=0;
    if(m->actor==A_SOUL && m->spot<2) return;   /* he keeps his hole in the door */
    while(i<n && all[i]!=m->actor) i++;
    for(unsigned k=1;k<=n;k++) {   /* only the ones there are pictures of */
        const int a=all[(i+k)%n];
        if(suits(m,a) && ag_here(a)) { m->actor=a; return; }
    }
}
__attribute__((unused)) static ag_pool ammo_for(int actor) {
    switch(actor) {
    case A_ZOMBIE: case A_SPIDER: case A_HEAVY: case A_SS: return AG_BULLET;
    case A_CYBER: case A_REVENANT: case A_MANCUBUS: return AG_RKT;
    case A_CACO: case A_KNIGHT: case A_BARON: case A_ARACH: case A_VILE: return AG_CELL;
    default: return AG_SHELL;
    }
}
void ag_cast(ar_game *g,int i,int tag) {
    static const unsigned char by_tag[70] = {
        [4]=A_SOUL,[5]=A_IMP,[6]=A_CACO,[7]=A_SHOT,[8]=A_DEMON,[9]=A_IMP,
        [12]=A_CACO,[14]=A_ARACH,[16]=A_IMP,[20]=A_MANCUBUS,[24]=A_VILE,
        [28]=A_CYBER,[58]=A_ZOMBIE,[60]=A_HEAVY,[62]=A_KNIGHT,[64]=A_BARON,
        [66]=A_DEMON,[67]=A_HEAVY,[68]=A_REVENANT,[69]=A_SS
    };
    if(i<0 || i>=g->n) return;
    if(g->m[i].spot==4) { g->m[i].any=false; if(tag==8) g->sky.shop=i+1; return; }   /* things to pick up, and nobody. 08 is where the guns are */
    if ((unsigned)tag>=sizeof by_tag || !by_tag[tag] || i<0 || i>=g->n) return;
    ag_monster *m=&g->m[i];
    m->actor=by_tag[tag];
    if(!suits(m,m->actor)) m->actor=m->spot>=2?A_CACO:A_KNIGHT;
    m->any=false;
    m->hp=full_hp(m);
}
