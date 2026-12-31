/* The marker wrap is wider than its supporting stem. Only the cards use
 * cuts[], so the HUD, front plane and controls stay untouched. */
static void post_mask(const ar_se3 *pose, int wall) {
    const ag_monster *actor = NULL;
    for (int i = 0; i < game.n; ++i) {
        const ag_monster *m = game.m + i;
        if (!m->pack || m->wall != wall) continue;
        if (actor) return;  /* a whole group can straddle the post */
        actor = m;
    }
    if (!actor || actor->fit[1] >= 0 || !game.ncard) return;
    const float x = actor->home[0], z = actor->home[2];
    if (pose->R[6]*x + pose->R[8]*z <= .015f*room.unit) return;
    const float floor_y = actor->fit[1]*room.unit;
    float top_y = 0;
    for (int j = 0; j < room.ntag; ++j)
        if (room.tag_wall[j] == wall) {
            top_y = room.tag[j][2][1];
            break;
        }
    if (floor_y >= top_y) return;
    // Approximate the narrow post by a camera-facing 32 mm strip.
    const float r = pose->R[6], s = pose->R[8], length = hypotf(r,s);
    if (length < .15f) return;
    const float half = .016f*room.unit/length;
    float u[4], v[4], lo=GH, hi=0;
    for (int k=0;k<4;k++) {
        const float side=(k==1 || k==2)?half:-half;
        const float P[3]={-s*side,k<2?top_y:floor_y,r*side};
        if (!ar_project(&room.lens,pose,P,&u[k],&v[k]) ||
            !(fabsf(u[k])<4096 && fabsf(v[k])<4096)) return;
        u[k]+=GX0;
        lo=fminf(lo,v[k]); hi=fmaxf(hi,v[k]);
    }
    for (int y=(int)fmaxf(0,lo); y<GH && y<hi; y++) {
        float left=GX1,right=GX0;
        for (int i=0;i<4;i++) {
            int j=(i+1)&3;
            float h=(float)y+.5f;
            if ((v[i]<=h)==(v[j]<=h)) continue;
            float a=u[i]+(u[j]-u[i])*((h-v[i])/(v[j]-v[i]));
            left=fminf(left,a);right=fmaxf(right,a);
        }
        if (right<=left || cuts[y].n>=8) continue;
        int index=cuts[y].n++;
        cuts[y].s[index][0]=(int16_t)fmaxf(GX0,floorf(left)-1);
        cuts[y].s[index][1]=(int16_t)fminf(GX1,ceilf(right)+1);
        if (y<win_y0) win_y0=y;
        if (y>=win_y1) win_y1=y+1;
    }
}
