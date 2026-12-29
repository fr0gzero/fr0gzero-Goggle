/* Twice Doom II's spawn health, but for the bosses. Windup, burst spacing and
 * recovery in ms. Long-range attacks have visible travel time in AR. */
typedef struct {
    int hp;
    unsigned wind, count, gap, rest, damage;
} ag_profile;
static const ag_profile enemy[A_ITEMS] = {
    [A_CACO]     = {800,430,1,0,2040,16},
    [A_SOUL]     = {600,300,1,0,1300,9},   /* six times Doom's: he keeps the hole in the door */
    [A_SHOT]     = {60,460,1,0,2500,5},
    [A_ZOMBIE]   = {40,430,1,0,2400,7},
    [A_IMP]      = {120,400,1,0,2000,12},
    [A_SPIDER]   = {4000,560,3,430,1700,16},   /* the boss, whoever plays him: three at a time */
    [A_HEAVY]    = {140,420,5,130,1850,4},
    [A_KNIGHT]   = {1000,440,1,0,1950,18},
    [A_BARON]    = {2000,390,1,0,1700,22},
    [A_DEMON]    = {300,280,1,0,780,17},
    [A_ARACH]    = {1000,420,5,165,1430,9},
    [A_REVENANT] = {600,410,1,0,1890,18},
    [A_MANCUBUS] = {1200,540,3,330,2100,10},
    [A_VILE]     = {1400,1480,1,0,2800,28},
    [A_CYBER]    = {4000,530,3,410,2450,24},
    [A_SS]       = {100,390,2,160,1700,6}
};
static int full_hp(const ag_monster *m) {
    return m->actor ? enemy[m->actor].hp : KIND[m->kind].hp;
}
static bool flies(int actor) { return actor==A_CACO || actor==A_SOUL; }
static bool big_one(int a) { return a==A_MANCUBUS || a==A_BARON || a==A_KNIGHT || a==A_ARACH; }
static bool suits(const ag_monster *m,int actor) {   /* nothing that stands hangs in the air, and what flies doesn't stand in a doorway */
    if(m->spot==5) return big_one(actor);
    if(m->spot==1 && m->through && (actor==A_MANCUBUS || actor==A_ARACH)) return false;   /* a doorway is eighty centimetres wide: these would be no bigger than dogs in it */
    return m->spot==3 ? actor==A_CACO : !m->spot || (m->spot==2)==flies(actor);
}
/* Who lives where. It is always the same one: when he is dead he comes back, and nobody else does */
void ag_pack(ar_game *g, int i, int which) {
    static const uint8_t WHO[4] = {A_IMP, A_SHOT, A_DEMON, A_ZOMBIE};
    ag_monster *m = &g->m[i];
    m->pack = (uint8_t)which, m->actor = WHO[(which - 1) & 3], m->any = false, m->hp = full_hp(m);
}
void ag_cast(ar_game *g,int i,int tag) {
    static const unsigned char by_tag[70] = {
        [4]=A_SOUL,[5]=A_CACO,[6]=A_CACO,[7]=A_SHOT,[8]=A_DEMON,[9]=A_IMP,
        [12]=A_CACO,[14]=A_SOUL,[16]=A_IMP,[20]=A_CACO,[24]=A_REVENANT,
        [28]=A_BARON,[58]=A_SHOT,[60]=A_HEAVY,[62]=A_KNIGHT,[64]=A_IMP,
        [66]=A_DEMON,[67]=A_ZOMBIE,[68]=A_REVENANT,[69]=A_SS
    };
    if(i<0 || i>=g->n) return;
    if(g->m[i].spot==4) { g->m[i].any=false; if(tag==8) g->sky.shop=i+1; return; }   /* things to pick up, and nobody. 08 is where the guns are */
    if ((unsigned)tag>=sizeof by_tag || !by_tag[tag]) return;
    ag_monster *m=&g->m[i];
    m->actor=by_tag[tag];
    if(!suits(m,m->actor)) m->actor=m->spot>=2?A_CACO:A_KNIGHT;
    m->any=false;
    m->hp=full_hp(m);
}
