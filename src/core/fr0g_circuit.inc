/* Apex route report. All coordinates are relative to the 720p card.
 * Letter and line drawing clips against the LVGL region being repainted.
 * No canvas, image decoding, storage access or per-frame allocations. */
enum { RC_SHELL=0x10141C, RC_TOPBAR=0x191E29, RC_MAP=0x0C1017, RC_ROW=0x171C26,
       RC_RULE=0x303947, RC_SOFT=0x9EAEC2, RC_MINT=0x41E9A6, RC_VIOLET=0xC995FF,
       RC_WHITE=0xF5F7FD, RC_HOT=0xFF394C };
static uint32_t leg_colour(int i) {
    static const uint32_t colour[]={0x42EBAD,0x5CCBFF,0xCB9BFF,0xFFBD55,0xFF7588,0x94E4FF};
    return colour[(unsigned)(i>0?i-1:0)%6];
}
#define XP(v) (o->box.x1+S(v))
#define YP(v) (o->box.y1+S(v))
static void block_px(const brush *b,int x,int y,int w,int h,uint32_t colour){
    const int x0=LV_MAX(x,b->x0), x1=LV_MIN(x+w-1,b->x1);
    const int y0=LV_MAX(y,b->y0), y1=LV_MIN(y+h-1,b->y1);
    if(x0>x1 || y0>y1)return;
    const lv_color_t pixel=rgb(colour);
    for(int j=y0;j<=y1;j++){
        lv_color_t *p=b->p+(ptrdiff_t)(j-b->y0)*b->w+(x0-b->x0);
        for(int k=0;k<=x1-x0;k++)p[k]=pixel;
    }
}
#define RECT(x,y,w,h,col) block_px(b,XP(x),YP(y),S((x)+(w))-S(x),S((y)+(h))-S(y),col)
static void roundel(const brush *b,int cx,int cy,int r,uint32_t colour){
    if(cx+r<b->x0 || cx-r>b->x1 || cy+r<b->y0 || cy-r>b->y1)return;
    for(int i=-r;i<=r;i++){
        const int dx=(int)sqrtf((float)(r*r-i*i));
        block_px(b,cx-dx,cy+i,dx*2+1,1,colour);
    }
}
static void card_text(const race_t *o,const brush *b,const lv_font_t *font,
                      int x,int y,int align,int limit,const char *str,uint32_t ink_,uint32_t paper){
    if(YP(y)+S(6)<b->y0 || YP(y)-font->line_height>b->y1)return;
    int width=long_(font,str);
    const lv_font_t *fallback[]={o->headline,o->digit,o->bold,o->text,o->small};
    for(int i=0;i<5 && width>S(limit);i++){
        const int alt=long_(fallback[i],str);
        if(alt<width){font=fallback[i];width=alt;}
    }
    int start=XP(x)-(align==0?width/2:align>0?width:0);
    letters(b,font,start,YP(y),str,ink_,paper);
}
#define CT(f,x,y,a,w,t,c,p) card_text(o,b,o->f,x,y,a,w,t,c,p)
static void finish_flag(const race_t *o,const brush *b,int x,int y,int cell,int n,uint32_t colour){
    for(int row=0;row<n;row++)
        for(int col=0;col<n+2;col++)
            if(!((row+col)&1))RECT(x+col*cell+(n-row),y+row*cell,cell,cell,colour);
}
/* One path through numbered visits. The same sheet can have more than
 * one number. Positions encode sequence, never unsurveyed distances. */
typedef struct { int16_t x,y,hx,hy,kx,ky; } bend;
static const bend circuit[]={
    {102,279, 72,279, 57,281},
    { 39,261, 26,246, 43,227},
    { 53,207, 68,177, 22,169},
    { 40,139, 56,113, 86,122},
    { 94,101,103, 79, 67, 47},
    { 97, 34,123, 21,142, 70},
    {172, 84,202,100,220, 70},
    {258, 58,300, 45,339, 15},
    {365, 42,391, 71,333, 89},
    {292,126,259,157,192,133},
    {179,178,159,209,193,218},
    {233,200,269,184,299,152},
    {344,172,404,197,346,279},
    {277,279,0,0,0,0}
};
/* A shorter course uses a single turnaround. The number and order of
 * the stops carry the information, independent of real-world bearings. */
static const bend turnaround[]={
    {102,279, 78,279, 51,273},
    { 43,251, 32,218, 82,212},
    {104,203,131,192,137,178},
    {117,157,101,141, 52,154},
    { 44,123, 35, 91, 64, 80},
    { 98, 69,135, 57,146, 50},
    {177, 45,186, 43,199, 42},
    {211, 42,254, 42,301, 48},
    {343, 72,379, 93,360,130},
    {318,139,267,150,194,130},
    {194,171,194,216,288,170},
    {338,202,359,216,363,239},
    {345,260,332,275,296,279},
    {277,279,0,0,0,0}
};
static void map_names(const race_t *o,const brush *b,int ox,int oy){
    const rr_result *r=&o->result;
    if(r->n<1 || r->n>4)return;
    /* Each label has a clear area on the inside or outside of its bend.
     * Longer courses use numbered visits keyed to the full timing list. */
    typedef struct {int x,y,align,limit;} label_pos;
    static const label_pos anchor[4][4]={
        {{211,83,0,166}},
        {{117,101,-1,116},{268,124,1,115}},
        {{63,144,-1,116},{245,34,1,122},{158,183,1,88}},
        {{63,144,-1,116},{152,32,-1,106},{363,19,1,112},{158,183,1,88}}
    };
    for(int i=0;i<r->n;i++){
        char scratch[14];
        const char *name=name_of(r->id[i+1],scratch);
        label_pos p=anchor[r->n-1][i];
        if(long_(o->small,name)>S(p.limit))continue;
        card_text(o,b,r->n==1?o->digit:o->text,ox+p.x,oy+p.y,p.align,p.limit,
                  name,leg_colour(i+1),RC_MAP);
    }
}
static int stop_index(int k,int n){
    return (13*k+(n+1)/2)/(n+1);
}
/* Antialiased capsule. Squared distance tests skip most edge pixels. */
static void stroke(const brush *b,int x,int y,int x2,int y2,int radius,uint32_t colour){
    const int r=radius+1;
    int top=LV_MAX(b->y0,LV_MIN(y,y2)-r),bottom=LV_MIN(b->y1,LV_MAX(y,y2)+r);
    int left=LV_MAX(b->x0,LV_MIN(x,x2)-r),right=LV_MIN(b->x1,LV_MAX(x,x2)+r);
    if(top>bottom||left>right)return;
    int dx=x2-x,dy=y2-y;
    float inv=1.f/(float)LV_MAX(1,dx*dx+dy*dy);
    const lv_color_t col=rgb(colour);
    for(int j=top;j<=bottom;j++){
        lv_color_t *p=b->p+(ptrdiff_t)(j-b->y0)*b->w+(left-b->x0);
        for(int i=left;i<=right;i++,p++){
            float t=((i-x)*dx+(j-y)*dy)*inv;
            t=t<0?0:t>1?1:t;
            const float u=i-x-t*dx,v=j-y-t*dy,d2=u*u+v*v;
            if(d2<=radius*radius)*p=col;
            else if(d2<r*r)*p=lv_color_mix(col,*p,(lv_opa_t)((r-sqrtf(d2))*255));
        }
    }
}
static void ribbon(const race_t *o,const brush *b,int ox,int oy,int n) {
    if(b->x0>XP(ox+408)||b->x1<XP(ox)||b->y0>YP(oy+329)||b->y1<YP(oy))return;
    const bend *track=n<2?turnaround:circuit;
    for(int row=12;row<325;row+=16)
        for(int col=12;col<405;col+=16) RECT(ox+col,oy+row,1,1,0x323C4A);
    for(int pass=0;pass<2;pass++){
        int leg=1;
        for(int i=0;i<13;i++){
            const bend a=track[i],z=track[i+1];
            if(i>=stop_index(leg,n))leg++;
            const uint32_t c=pass?leg_colour(leg):0x26303E;
            int x=XP(ox+a.x),y=YP(oy+a.y);
            for(int s=1;s<=14;s++){
                const float t=s*(1.f/14),v=1-t;
                const float aa=v*v*v,bb=3*t*v*v,cc=3*t*t*v,dd=t*t*t;
                int X=XP(ox+aa*a.x+bb*a.hx+cc*a.kx+dd*z.x);
                int Y=YP(oy+aa*a.y+bb*a.hy+cc*a.ky+dd*z.y);
                stroke(b,x,y,X,Y,pass?S(3):S(7),c);
                x=X;y=Y;
            }
        }
    }
    /* Small white chevrons tangent to the course. */
    for(int i=1;i<13;i+=3){
        const bend a=track[i],z=track[i+1];
        float cx=(a.x+3*a.hx+3*a.kx+z.x)/8.f,cy=(a.y+3*a.hy+3*a.ky+z.y)/8.f;
        float dx=z.x+a.kx-a.x-a.hx,dy=z.y+a.ky-a.y-a.hy;
        const float len=hypotf(dx,dy);
        if(len<1)continue;
        dx/=len;dy/=len;
        for(int side=-1;side<=1;side+=2)
            stroke(b,XP(ox+cx-4*dx-5*side*dy),YP(oy+cy-4*dy+5*side*dx),
                   XP(ox+cx+3*dx),YP(oy+cy+3*dy),S(1),RC_WHITE);
    }
    for(int i=1;i<=n;i++){
        const bend pt=track[stop_index(i,n)];
        const int x=ox+pt.x,y=oy+pt.y;
        const uint32_t c=leg_colour(i);
        roundel(b,XP(x),YP(y),S(16),RC_MAP);
        roundel(b,XP(x),YP(y),S(13),c);
        char no[8];snprintf(no,sizeof no,"%d",i);
        CT(label,x,y+5,0,22,no,RC_MAP,c);
    }
    map_names(o,b,ox,oy);
    int a=ox+track[0].x,z=ox+track[13].x;
    RECT(a-2,oy+266,5,27,RC_WHITE);
    RECT(z-12,oy+268,28,22,RC_MAP);
    finish_flag(o,b,z-12,oy+271,4,4,RC_WHITE);
    CT(text,a,oy+311,0,92,"START",RC_MINT,RC_MAP);
    CT(text,z,oy+311,0,94,"FINISH",RC_WHITE,RC_MAP);
    /* Direction on the pit straight. */
    for(int i=0;i<3;i++){
        const int x=ox+177+i*14;
        for(int sign=-1;sign<=1;sign+=2)
            stroke(b,XP(x),YP(oy+279),XP(x+6),YP(oy+279+sign*5),S(1),0x627083);
    }
}
static void draw_circuit(const race_t *o,const brush *b) {
    const rr_result *r=&o->result;
    if(!r->valid || r->n<0 || r->n>RC_CPS)return;
    char v[40],w[32],name[14];
    const int n=r->n;
    RECT(0,0,CARD_W,CARD_H,RC_SHELL);
    RECT(0,0,CARD_W,58,RC_TOPBAR);
    RECT(0,0,CARD_W,3,RC_RULE);
    RECT(0,0,144,3,RC_HOT);
    for(int i=0;i<3;i++){
        for(int j=0;j<24;j++)RECT(23+9*i+(23-j)/4,19+j,6,1,RC_HOT);
    }
    CT(headline,66,40,-1,245,"RACE REPORT",RC_WHITE,RC_TOPBAR);
    snprintf(v,sizeof v,"RUN %02d",r->lap);
    CT(label,315,36,-1,140,v,RC_SOFT,RC_TOPBAR);
    snprintf(v,sizeof v,"%d CHECKPOINT%s",n,n==1?"":"S");
    CT(text,755,35,1,205,v,RC_SOFT,RC_TOPBAR);
    RECT(775,19,1,23,0x404859);
    CT(label,883,36,1,95,r->quad,RC_WHITE,RC_TOPBAR);

    CT(text,26,83,-1,191,"TOTAL TIME",RC_SOFT,RC_SHELL);
    time_text(v,sizeof v,r->total,3);
    CT(hero,24,130,-1,385,v,RC_WHITE,RC_SHELL);
    RECT(447,74,1,64,RC_RULE);
    CT(text,472,83,-1,194,"COURSE RECORD",RC_SOFT,RC_SHELL);
    time_text(v,sizeof v,r->record,3);
    CT(hero,470,130,-1,253,v,RC_VIOLET,RC_SHELL);
    const int64_t delta=(int64_t)r->total-r->previous;
    const uint32_t status=r->fresh?RC_SOFT:r->best?RC_MINT:delta?0xFFB75D:RC_VIOLET;
    CT(text,885,88,1,154,r->fresh?"FIRST RUN":r->best?"NEW RECORD":delta?"TO RECORD":"RECORD TIED",status,RC_SHELL);
    if(r->fresh) finish_flag(o,b,838,100,7,4,RC_WHITE);
    else {
        const uint32_t d=(uint32_t)(delta<0?-delta:delta);
        snprintf(w,sizeof w,"%c%u.%03u",delta<0?'-':'+',(unsigned)(d/1000),(unsigned)(d%1000));
        CT(digit,884,119,1,151,w,status,RC_SHELL);
    }
    RECT(24,153,864,1,RC_RULE);
    CT(text,25,180,-1,190,"ROUTE MAP",RC_WHITE,RC_SHELL);
    CT(small,427,180,1,169,"SCHEMATIC",RC_SOFT,RC_SHELL);
    CT(text,463,180,-1,184,"CHECKPOINT",RC_SOFT,RC_SHELL);
    CT(text,751,180,1,114,"SECTOR",RC_SOFT,RC_SHELL);
    CT(text,884,180,1,125,"ELAPSED",RC_SOFT,RC_SHELL);
    RECT(22,193,408,334,RC_MAP);
    ribbon(o,b,22,193,n);
    const int rows=n+2;
    uint32_t longest=1;
    for(int i=0;i<=n;i++) if(r->sector[i]>longest)longest=r->sector[i];
    for(int i=0;i<rows;i++){
        const int top=193+i*334/rows, h=193+(i+1)*334/rows-top;
        const int cy=top+h/2-(h>49?4:0);
        const int y=cy+(h>=49?6:5);
        const uint32_t band=(i&1)?RC_SHELL:RC_ROW;
        const uint32_t c=i?leg_colour(i):RC_SOFT;
        RECT(451,top,437,h,band);
        RECT(452,top+h-1,436,1,RC_RULE);
        if(i==0){
            RECT(468,cy-7,4,15,RC_MINT);
        } else if(i==n+1) {
            finish_flag(o,b,457,cy-6,3,4,RC_WHITE);
        } else {
            roundel(b,XP(470),YP(cy),S(h>=36?12:10),c);
            snprintf(v,sizeof v,"%d",i);
            CT(text,470,cy+4,0,19,v,RC_MAP,c);
        }
        const lv_font_t *f=h>=48?o->digit:h>=30?o->bold:o->text;
        const char *nm=i==0?"START":i==rows-1?"FINISH":name_of(r->id[i],name);
        card_text(o,b,f,493,y,-1,139,nm,RC_WHITE,band);
        if(i)time_text(v,sizeof v,r->sector[i-1],3);else strcpy(v,"-");
        time_text(w,sizeof w,i?r->split[i-1]:0,3);
        card_text(o,b,f,751,y,1,110,v,c,band);
        card_text(o,b,f,882,y,1,120,w,i==n+1?RC_WHITE:RC_SOFT,band);
        if(i && h>49){
            int bar=(int)((uint64_t)r->sector[i-1]*385/longest);
            RECT(493,cy+18,385,3,RC_RULE);
            RECT(493,cy+18,LV_MAX(1,bar),3,c);
        }
    }
    /* Each segment of this strip occupies its share of the lap time. */
    int from=24;
    for(int i=0;i<=n;i++){
        const int to=24+(int)((uint64_t)r->split[i]*864/LV_MAX(1u,r->total));
        if(to>from+2)RECT(from,545,to-from-2,6,leg_colour(i+1));
        from=to;
    }
}
#undef CT
#undef RECT
#undef XP
#undef YP
