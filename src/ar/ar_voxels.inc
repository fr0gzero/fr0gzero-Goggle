/* Optional FRV1/FRV2 model pack. Loaded once, before the game thread starts.
 * Per frame, 48 x 48 x 14 cells in rear-to-front order, then a half-size
 * copy made here. Colour zero means air, 224 and up belong to game effects. */
enum { VX_N=48, VX_D=14, VX_P=48*48, VX_C=48*48*14, VX_FILE=19, VX_DIE=20, VX_GIB=30, VX_FRAMES=40 };   /* VX_FILE: the poses in a pack. The rest is Doom's own dying (ar_doom.inc) */
typedef struct {
    uint32_t pal[256];
    uint8_t *volume, *skin;   /* one or the other: cubes, or a sprite four times as fine */
    uint8_t px[VX_P+VX_P/4], dep[VX_P+VX_P/4], lit[VX_P+VX_P/4];
    ad_art pic[2];
} vx_frame;
static vx_frame *models[A_COUNT][VX_FRAMES];
static bool vx_roster;
#include "ar_doom.inc"
static uint32_t rgba[13][24*24];
static void vx_prepare(vx_frame *v) {
    for(int z=0;z<7;z++) for(int y=0;y<24;y++) for(int x=0;x<24;x++) {
        const int a=2*(z*VX_P+y*48+x);
        uint8_t c=0;
        for(int i=0;i<8;i++) {
            const uint8_t q=v->volume[a+(i&1)+((i>>1)&1)*48+(i>>2)*VX_P];
            if(q) c=q;
        }
        v->volume[VX_C+z*576+y*24+x]=c;
    }
    for(int t=0;t<2;t++) {
        const int n=t?48:24, d=t?14:7, off=t?0:VX_P;
        uint8_t *px=v->px+off,*dep=v->dep+off,*lit=v->lit+off;
        const uint8_t *cells=v->volume+(t?0:VX_C);
        v->pic[t]=(ad_art){(uint8_t)n,px};
        for(int i=0;i<n*n;i++) for(int z=d-1;z>=0;z--) {
            if(!cells[z*n*n+i]) continue;
            px[i]=cells[z*n*n+i];
            dep[i]=(uint8_t)((z+1)*255/d);
            break;
        }
        for(int i=0;i<n*n;i++) {
            const int left=i%n?dep[i-1]:0, right=i%n==n-1?0:dep[i+1];
            const int up=i>=n?dep[i-n]:0, down=i<n*(n-1)?dep[i+n]:0;
            const int l=10+((right-left)+2*(down-up))/35+((i+i/n)&1);
            lit[i]=(uint8_t)(l<3?3:l>15?15:l);
        }
    }
}
static bool vx_read(FILE *f,void *out,size_t n,uint32_t *sum) {
    if(fread(out,1,n,f)!=n) return false;
    const uint8_t *p=out;
    for(size_t j=0;j<n;j++) *sum=(*sum^p[j])*16777619u;
    return true;
}
bool ag_voxels_load(const char *path) {
    FILE *f=fopen(path,"rb");
    if(!f) return false;
    vx_frame *tmp[A_COUNT][VX_FRAMES]={{0}};
    uint32_t h[3],sum=2166136261u;
    bool ok=fread(h,4,3,f)==3;
    const bool roster=ok && !memcmp(h,"FRV2",4);
    const int kinds=roster?(int)A_COUNT:(int)AG_KINDS, poses=roster?VX_FILE:8;
    ok=ok && (roster || !memcmp(h,"FRV1",4)) && h[1] && h[1]<=(unsigned)((kinds-1)*poses);
    for(uint32_t j=0;ok && j<h[1];j++) {
        uint8_t id[2];
        if(!vx_read(f,id,2,&sum) || id[0]<1 || id[0]>=kinds || id[1]>=poses || tmp[id[0]][id[1]]) {ok=false;break;}
        vx_frame *v=tmp[id[0]][id[1]]=calloc(1,sizeof *v);
        if(v) v->volume=calloc(1,VX_C+VX_C/8);
        if(!v || !v->volume || !vx_read(f,v->pal,1024,&sum) || !vx_read(f,v->volume,VX_C,&sum)) {ok=false;break;}
        bool nonempty=false;
        for(int i=0;i<VX_C;i++) {
            const int c=v->volume[i];
            if(c>=AD_GLOWS || (c && (v->pal[c]>>24)!=255)) {ok=false;break;}
            nonempty|=c!=0;
        }
        ok=ok && nonempty && !v->pal[0];
    }
    ok=ok && h[2]==sum && fgetc(f)==EOF && !ferror(f);
    fclose(f);
    for(int k=1;k<A_COUNT;k++) for(int a=1;a<VX_FRAMES;a++) if(tmp[k][a] && !tmp[k][0]) ok=false;
    for(int k=1;k<A_COUNT;k++) for(int a=0;a<VX_FRAMES;a++) {
        if(!ok) { if(tmp[k][a]) free(tmp[k][a]->volume); free(tmp[k][a]); continue; }
        if(models[k][a]) free(models[k][a]->volume),free(models[k][a]->skin);
        free(models[k][a]);
        models[k][a]=tmp[k][a];
        if(models[k][a]) vx_prepare(models[k][a]);
    }
    if(ok) {
        vx_roster=roster;
        for(int a=0;a<13;a++) {
            const vx_frame *v=models[A_ITEMS][a];
            if(v) for(int i=0;i<576;i++) rgba[a][i]=v->pal[v->px[VX_P+i]];
        }
    }
    return ok;
}
static const vx_frame *vx_select(const ag_monster *m,uint32_t ms) {
    int id=vx_roster && m->actor ? m->actor : (int)m->kind;
    vx_frame **seq=models[id];
    if(vx_roster && seq[0]) {
        int slot=(ms/145u)%(seq[9]?6:seq[3]?4:seq[1]?2:1);
        if(slot>=4) slot+=4;
        if(!m->alive && dm_on) return dm_dead(m,ms);
        if(!m->alive) slot=ms-m->dead_at<250?10:ms-m->dead_at<500?11:12;
        else if(m->hurt_at && ms-m->hurt_at<HURT_MS) slot=4;
        else if(m->wind_at || m->burst) {
            unsigned t=m->wind_at ? ms-m->wind_at : 800;
            slot=t<125?5:t<280?6:7;
            if(id==A_REVENANT && !m->melee) slot=t<215?13:14;
            if(id==A_VILE && t>=260 && t<1280) slot=13+(t-260)/170;
        }
        return seq[slot]?seq[slot]:seq[0];
    }
    if(!seq[0]) return NULL;
    int slot=picture(m,ms);
    if(slot>4) slot=5+(slot-5-KIND[m->kind].die_n-KIND[m->kind].mess_n)%3;
    else if(slot<4) slot=(int)(ms/150u%4);
    return seq[slot]?seq[slot]:seq[0];
}

/* The cowl and world HUD share the pickup cache prepared at load time. */
const uint32_t *ag_item_icon(int slot) {
    if((unsigned)slot>=13 || !models[A_ITEMS][slot]) return NULL;

    return rgba[slot];
}
