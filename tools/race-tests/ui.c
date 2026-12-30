#include "lvgl/lvgl.h"
#include "core/fr0g_hud_int.h"
#include "core/fr0g_race_ui.h"
#include "core/fr0g_menu.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static int W,H; static lv_color_t *fb; static uint64_t T=1000000; static uint32_t px,mx_; static bool armed;
uint64_t __wrap_ar_now_us(void){return T;} int fr0g_menu_mode(void){return MODE_RACE;} int fr0g_menu_v(int i){return 1;} uint32_t fr0g_menu_wipe(void){return 0;}
void beep_dur(int m){} void fr0g_log_c(uint32_t ms,const char*n,const char*v,lv_color_t c){printf("  log: %s %s\n",n,v);} void fr0g_note(const char*p,const char*f,...){va_list a;va_start(a,f);printf("  note: ");vprintf(f,a);va_end(a);}
static void flush(lv_disp_drv_t*d,const lv_area_t*a,lv_color_t*c){ for(int y=a->y1;y<=a->y2;y++)for(int x=a->x1;x<=a->x2;x++)fb[y*W+x]=*c++; px+=lv_area_get_size(a); lv_disp_flush_ready(d);} 
static void shot(const char*n){ char p[80]; snprintf(p,80,"%s_%d.ppm",n,W); FILE*f=fopen(p,"wb"); fprintf(f,"P6 %d %d 255\n",W,H); for(int i=0;i<W*H;i++){unsigned char q[3]={fb[i].ch.red,fb[i].ch.green,fb[i].ch.blue}; fwrite(q,1,3,f);} fclose(f); fr0g_race_bar_t b; fr0g_race_bar(T/1000,armed,&b); printf("%s: %s %u |",n,b.head,b.clock); for(int i=0;i<4;i++)printf(" %s=%s",b.l[i],b.v[i]); puts(""); }
static lv_obj_t*ro; static void frame(void){ T+=16667; fr0g_race_step(T,armed,"5-1"); race_draw(ro,T/1000,armed,false); px=0; lv_refr_now(NULL); if(px>mx_)mx_=px; }
static void gate(int id,float v,const char*s,float at){ const int n=(int)(6/v*60); for(int f=0;f<n;f++){ float z=3.2f-v*f/60; if(z>.12f&&f%8){float c[3]={.1f,-.3f,z};fr0g_race_look(id,c,T);} frame(); if(s&&f==(int)(at*60))shot(s);} }
uint32_t time_ms(void){return T/1000;}
static void rest(float s){for(int f=0;f<s*60;f++)frame();}
int main(int c,char**v){ W=atoi(v[1]),H=W*9/16; fb=calloc(W*H,sizeof*fb); lv_init(); lv_color_t*buf=malloc(W*H*sizeof*buf); static lv_disp_draw_buf_t db; lv_disp_draw_buf_init(&db,buf,NULL,W*H); static lv_disp_drv_t dd; lv_disp_drv_init(&dd); dd.draw_buf=&db;dd.flush_cb=flush;dd.hor_res=W;dd.ver_res=H; lv_disp_drv_register(&dd);
 lv_obj_t*s=lv_scr_act(); lv_obj_set_style_bg_opa(s,255,0); lv_obj_set_style_bg_color(s,lv_color_hex(0xff00ff),0); ro=race_create(s,W,H,W/1280.f); fr0g_race_name(83,"Jetty");
 fr0g_race_step(T,false,"5-1"); usleep(200000); armed=true; rest(.5); shot("0_nothing");
 gate(80,2,"1_ready",.8); mx_=0; rest(.0); shot("2_running"); rest(3); gate(83,2,"3_approach",.8); gate(85,2,NULL,0); gate(81,2,"4_finish_near",.9); shot("5_finish"); rest(9); shot("6_after");
 gate(80,2.2,"a",1.62); rest(2); gate(83,2.5,"7_passed",1.75); gate(85,3,NULL,0); gate(81,3,"8_record",1.6);rest(1);shot("8_record"); rest(8);
 gate(80,2,NULL,0); rest(1.5); gate(84,2,NULL,0); armed=false; rest(.5); shot("9_cancel"); rest(5); armed=true; rest(1); shot("b_again"); for(int i=0;i<8;i++){char t[80];bool k=fr0g_race_line(i,t,80);printf("menu %d: %s %d\n",i,t,k);} printf("most pixels in a picture %u of %d\n",mx_,W*H); return 0; }
