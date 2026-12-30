/* fr0g bench: the Goggle 2's chips, for running its real program under qemu-arm. Freestanding: put in front of the C library with LD_PRELOAD.
 * What answers on each I2C bus is what a scan of his goggles found on 29 Dec 2026. Every command goes to /tmp/bench/chips.log with the time in ms. */
typedef unsigned char u8; typedef unsigned int u32; typedef unsigned short u16; typedef __builtin_va_list va_list;
typedef unsigned long long u64; typedef int s32; typedef long long s64;
#ifndef bool
#define bool _Bool
#endif
#include "sunxi_display2.h"
static long sc(long n,long a,long b,long c,long d,long e,long f){ register long r7 __asm__("r7")=n,r0 __asm__("r0")=a,r1 __asm__("r1")=b,r2 __asm__("r2")=c,r3 __asm__("r3")=d,r4 __asm__("r4")=e,r5 __asm__("r5")=f; __asm__ volatile("svc 0":"+r"(r0):"r"(r7),"r"(r1),"r"(r2),"r"(r3),"r"(r4),"r"(r5):"memory"); return r0; }
#define OPEN(p,f,m) sc(5,(long)(p),f,m,0,0,0)
#define WRITE(f,b,n) sc(4,f,(long)(b),n,0,0,0)
extern int *__errno_location(void);
static int lg=-1,kind[64],pair[64]; static u32 t0s,t0n; static u8 R[4][128][256]; static int ready;
static int eq(const char*a,const char*b){ while(*a&&*a==*b)a++,b++; return *a==*b; }
static int st(const char*a,const char*b){ while(*b)if(*a++!=*b++)return 0; return 1; }
static void now(u32*ms,u32*us){ long t[2]; sc(263,1,(long)t,0,0,0,0); long s=t[0]-t0s,n=t[1]-t0n; if(n<0)s--,n+=1000000000; *ms=(u32)(s*1000+n/1000000); *us=(u32)(n/1000%1000); }
static char *num(char*p,u32 v,int base,int w){ char b[12]; int n=0; do b[n++]="0123456789abcdef"[v%base],v/=base; while(v); while(n<w)b[n++]=base==10?' ':'0'; while(n)*p++=b[--n]; return p; }
static void out(const char*what,const u8*d,int n){ char b[700],*p=b; u32 m,u; if(lg<0)return; now(&m,&u); p=num(p,m,10,6); *p++='.'; u/=100; *p++='0'+u; *p++=' '; while(*what&&p<b+500)*p++=*what++; for(int i=0;i<n&&i<40;i++)*p++=' ',p=num(p,d[i],16,2); *p++='\n'; WRITE(lg,b,p-b); }
static const u8 HERE[4][8]={{0},{0x48,0x68},{0x44,0x48,0x64},{0x48,0x49,0x54,0x64,0x70}};
static int failure(const char *path) { long fd=OPEN(path,0,0); if(fd<0) return 0; sc(6,fd,0,0,0,0,0); return 1; }
static int reject_layer, no_ion;
static void init(void){ if(ready)return; ready=1; long t[2]; sc(263,1,(long)t,0,0,0,0); t0s=t[0],t0n=t[1]; long f=OPEN("/tmp/bench/chips.log",0x441|02000,0666); lg=sc(55,f,0,200,0,0,0); if(lg<0)lg=f;
 out("START",(const u8*)t,8); reject_layer=failure("/tmp/bench/reject"); no_ion=failure("/tmp/bench/noion");
 R[2][0x64][0xff]=0xb0; R[3][0x49][0]=0x54,R[3][0x49][1]=0x49,R[3][0x49][2]=0x21; R[1][0x68][0]=0x24; R[2][0x44][0xfe]=0x28,R[2][0x44][0xff]=0x25; for(int b=1;b<4;b++)R[b][0x48][0]=0x28; }
static int here(int b,int a){ for(int i=0;i<8;i++)if(HERE[b][i]&&HERE[b][i]==a)return 1; return 0; }
struct msg{u16 a,f,n;u8*b;}; struct rd{struct msg*m;u32 n;};
static u32 debt; static void spend(u32 us){ debt+=us; if(debt>=2000){ long t[2]={debt/1000000,(long)(debt%1000000)*1000}; debt=0; sc(162,(long)t,0,0,0,0,0); } }   /* the time things really cost on the goggles */
static int i2c(int bus,struct rd*q){ int reg=0; { u32 by=0; for(u32 k=0;k<q->n;k++)by+=q->m[k].n+1; spend(by*45+20); } for(u32 k=0;k<q->n;k++){ struct msg*m=q->m+k; if(m->a>127||!here(bus,m->a)){ u8 d[3]={(u8)m->a,m->n?m->b[0]:0,m->n>1&&!(m->f&1)?m->b[1]:0}; char w[]="NACK i2c0"; w[8]='0'+bus; out(w,d,3); *__errno_location()=5; return -1; }
  if(m->f&1){ for(int i=0;i<m->n;i++)m->b[i]=R[bus][m->a][(reg+i)&255]; } else if(m->n){ reg=m->b[0]; if(m->n>1){ u8 d[40]; int c=0; d[c++]=m->a; for(int i=0;i<m->n&&c<40;i++)d[c++]=m->b[i]; char w[]="i2c0"; w[3]='0'+bus; out(w,d,c); for(int i=1;i<m->n;i++)if(!(bus==2&&m->a==0x64&&reg==0xff))R[bus][m->a][(reg+i-1)&255]=m->b[i]; if(bus==2&&m->a==0x64&&reg==0x90&&m->b[1]==0x10){ u8*f=R[2][0x64]; int id=f[0x91]==0xF0&&f[0x92]==0x6F; for(int i=0;i<8;i++)f[0x98+i]=0; if(id)f[0x98]=f[0x9c]=0x18; } } } } return (int)q->n; }
static void ans(int fd,const u8*p,int n){ u8 b[40]; int c=0; b[c++]=0xAA,b[c++]=0x55,b[c++]=(u8)n; u8 s=0; for(int i=0;i<n;i++)b[c++]=p[i]; (void)s; WRITE(pair[fd],b,c); }
int ioctl(int fd,int rq,...){ va_list a; __builtin_va_start(a,rq); void*p=__builtin_va_arg(a,void*); __builtin_va_end(a); int k=fd>=0&&fd<64?kind[fd]:0;
 if(k>=10&&k<14){ if(rq==0x707)return i2c(k-10,p); return 0; }
 if(k==60){ u32*v=p; static u32 len[64]; static int h; const int c=rq&255; if(c==0&&h<63){ len[++h]=v[0]; v[4]=h; out("ION ALLOC",0,0); return 0; } if(c==4){ long f=sc(385,(long)"ion",0,0,0,0,0); if(f<0)return -1; sc(93,f,len[v[0]],0,0,0,0); v[1]=f; return 0; } if(c==6){ u32*q=(u32*)v[1]; q[1]=0x60000000u+(q[0]<<22); return 0; } return 0; }   /* picture memory: real memory, invented addresses */
 if(k==61){ unsigned long*q=p; struct disp_layer_config*c=(void*)q[1]; if(rq==0x47){
    static int on=-1; static u32 n, enabled;
    if(q[2]!=2||c[0].channel!=3||c[1].channel!=3||c[0].layer_id!=0||c[1].layer_id!=1)out("BAD CONFIG",0,0);
    if(c[0].enable){
        if(reject_layer && ++enabled==120){ out("REJECT LAYER",0,0); *__errno_location()=22; return -1; }
        if(c[0].info.fb.size[0].width!=960||c[0].info.fb.size[0].height!=720||c[0].info.alpha_mode||c[0].info.fb.format!=DISP_FORMAT_ARGB_8888)out("BAD LAYOUT",0,0);
        if(c[1].enable && (c[1].info.fb.addr[0]!=c[0].info.fb.addr[0]+960*720*4||c[1].info.fb.size[0].width!=24||c[1].info.fb.size[0].height!=4))out("BAD CODE",0,0);
        u32 fb=(u32)c[0].info.fb.addr[0];
        u8 data[2]={(fb-0x60000000u)>>22,c[1].enable};
        if(fb!=0x60000000u+((u32)data[0]<<22))out("BAD ADDRESS",0,0);
        out("PRESENT",data,2);
    } else if(c[1].enable) out("BAD CODE LEFT ON",0,0);
    n++; if(c->enable!=on){ on=c->enable; char w[40]="GLASS ",*z=w+6; *z++=on?'1':'0'; *z++=' '; z=num(z,n,10,0); *z=0; out(w,0,0); }
    spend(50); } return 0; }
 if(k==50){ int*v=p; if(rq==(int)0x80247009){ v[0]=0,v[1]=30,v[2]=15,v[3]=29,v[4]=11,v[5]=126,v[6]=v[7]=v[8]=0; } return 0; }
 if(k==30){ u32*v=p; if(rq==0x4600){ for(int i=0;i<40;i++)v[i]=0; extern u32 fb_w,fb_h; v[0]=fb_w,v[1]=fb_h,v[2]=fb_w,v[3]=fb_h*2,v[6]=32; v[8]=16,v[9]=8,v[11]=8,v[12]=8,v[15]=8,v[17]=24,v[18]=8; return 0; } if(rq==0x4602){ for(int i=0;i<17;i++)v[i]=0; v[4]=0,v[5]=1920*1080*4*2; ((u32*)((char*)p+44))[0]=1920*4; return 0; } if(rq==0x4601)out("fb mode",0,0); return 0; }
 long r=sc(54,fd,rq,(long)p,0,0,0); if(r<0&&r>-4096){ *__errno_location()=-r; return -1; } return r; }
u32 fb_w=1920,fb_h=1080;
int open(const char*path,int fl,...){ init(); va_list a; __builtin_va_start(a,fl); int md=__builtin_va_arg(a,int); __builtin_va_end(a); long r; int k=0;
 if(st(path,"/dev/i2c-")||st(path,"/dev/i2c/"))k=10+(path[9]-'0'); else if(st(path,"/dev/ttyS"))k=20+(path[9]-'0'); else if(eq(path,"/dev/fb0"))k=30; else if(eq(path,"/dev/ion"))k=60; else if(eq(path,"/dev/disp"))k=61; else if(st(path,"/sys/class/gpio"))k=40; else if(st(path,"/dev/rtc"))k=50;
 if(k>=20&&k<24){ struct{u16 f;char p[40];}a={1,"/tmp/bench/uart0.sock"}; a.p[15]='0'+k-20; r=sc(281,1,1,0,0,0,0); if(r>=0){ if(sc(283,r,(long)&a,2+22,0,0,0)==0){ if(r<64)kind[r]=k,pair[r]=-1; return r; } sc(6,r,0,0,0,0,0); }
  int sv[2]; r=sc(288,1,1|04000,0,(long)sv,0,0); if(r<0)return -1; kind[sv[0]]=k; pair[sv[0]]=sv[1]; return sv[0]; }
 if(k==60 && no_ion){ out("DENY ION",0,0); *__errno_location()=19; return -1; }
 if(k==30)r=OPEN("/tmp/bench/fb.raw",2|0100,0666); else if(k)r=OPEN("/dev/null",2,0); else r=OPEN(path,fl,md);
 if(r<0){ *__errno_location()=-r; return -1; } if(r<64)kind[r]=k; return r; }
int open64(const char*path,int fl,...){ va_list a; __builtin_va_start(a,fl); int md=__builtin_va_arg(a,int); __builtin_va_end(a); return open(path,fl,md); }
int close(int fd){ if(fd>=0&&fd<64){ if(kind[fd]>=20&&kind[fd]<24)sc(6,pair[fd],0,0,0,0,0); kind[fd]=0; } return sc(6,fd,0,0,0,0,0)<0?-1:0; }
long write(int fd,const void*b,unsigned long n){ int k=fd>=0&&fd<64?kind[fd]:0; if(k>=20&&k<24){ static u8 ln[4][64]; static int lc[4]; int u=k-20; const u8*q=b; for(unsigned long i=0;i<n;i++){ if((q[i]==0xAA||q[i]=='$')&&lc[u]&&(u!=3)){ if(lc[u]>3){ char w[]="uart0"; w[4]='0'+u; out(w,ln[u],lc[u]); lc[u]=0; } } if(lc[u]<64)ln[u][lc[u]++]=q[i]; if(u!=3&&lc[u]>3&&lc[u]==ln[u][2]+3){ char w[]="uart0"; w[4]='0'+u; out(w,ln[u],lc[u]); lc[u]=0; } } if(pair[fd]<0){ sc(4,fd,(long)b,n,0,0,0); return n; } if((k==21||k==22)&&n>=4&&q[0]==0xAA&&q[1]==0x55){ if(q[3]==0x01||q[3]==0x10){ u8 v[2]={0x01,76}; ans(fd,v,2); } } return n; }
 if(k==40)return n; long r=sc(4,fd,(long)b,n,0,0,0); if(r<0){ *__errno_location()=-r; return -1; } return r; }
static const char*find(const char*c,const char*w){ for(;*c;c++)if(st(c,w))return c; return 0; }
static void put(const char*f,const char*t){ int n=0; while(t[n])n++; long d=OPEN(f,1|0100|01000,0666); if(d>=0){ sc(4,d,(long)t,n,0,0,0); sc(6,d,0,0,0,0,0); } }
/* measured 29 Dec 2026: a shell 6.5 ms, a program 5.5 ms, "dispw -s" 1100 ms with the display output off */
int system(const char*c){ if(!c)return 1; char b[420]; int i=0; for(const char*s="sh: ";*s;)b[i++]=*s++; while(*c&&i<415)b[i++]=*c++; b[i]=0; out(b,0,0); spend(12000); if(find(b,"audio_sel.sh"))spend(20000);
 if(find(b,"dispw -s vdpo")){ const char*m=find(b,"1080p50")?"9":find(b,"1080p60")?"10":find(b,"720p60")?"5":find(b,"720p50")?"4":"99"; char t[60]="screen 0:\n\tvdpo output mode(",*p=t; while(*p)p++; while(*m)*p++=*m++; *p++=')',*p++='\n',*p=0; out("PICTURE OFF",0,0); spend(1100000); put("/tmp/bench/disp_sys",t); out("PICTURE ON",0,0); }
 return 0; }
extern void*fopen64(const char*,const char*); void*fopen(const char*p,const char*m){ return fopen64(eq(p,"/sys/class/disp/disp/attr/sys")?"/tmp/bench/disp_sys":p,m); }
int tcgetattr(int fd,void*p){ for(int i=0;i<60;i++)((char*)p)[i]=0; return 0; } int tcsetattr(int fd,int a,const void*p){ return 0; } int tcflush(int f,int q){return 0;}
