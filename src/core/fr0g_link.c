/* Two independent single-writer mailboxes. A late or torn sample is invalid,
 * never substituted with the other side or with the HUD's filtered minimum. */
#include "fr0g_link.h"
#include "../ar/ar_session.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <time.h>

#ifndef RF_DIR
#define RF_DIR "/mnt/extsd/AR"
#endif
#define RD(p) __atomic_load_n(&(p), __ATOMIC_SEQ_CST)
#define SET(p,v) __atomic_store_n(&(p),(v),__ATOMIC_SEQ_CST)
#define INC(p) __atomic_add_fetch(&(p),1u,__ATOMIC_SEQ_CST)
typedef struct { uint32_t seq, data, stamp, crc_errors; } receiver;
static receiver rx[2];

void frog_link_rx(unsigned side, const uint8_t payload[4], bool crc_ok) {
    if (side > 1) return;
    receiver *r = &rx[side];
    if (!crc_ok) { INC(r->crc_errors); return; }
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC,&ts)) return;
    uint32_t v = (uint32_t)payload[0] | ((uint32_t)payload[1]<<8) |
                  ((uint32_t)payload[2]<<16) | ((uint32_t)payload[3]<<24);
    INC(r->seq);
    SET(r->data,v);
    SET(r->stamp,(uint32_t)ts.tv_sec*1000u + (uint32_t)(ts.tv_nsec/1000000));
    INC(r->seq);
}

typedef struct { uint32_t value, age, crc; } reading;
static reading latest(unsigned side, uint32_t now, bool analog) {
    receiver *r = &rx[side];
    uint32_t a = RD(r->seq), data = RD(r->data), age = now-RD(r->stamp);
    if (analog || !a || (a & 1u) || a != RD(r->seq) || age > 1000)
        return (reading){0,UINT32_MAX,RD(r->crc_errors)};
    return (reading){data,age,RD(r->crc_errors)};
}
typedef struct {
    uint64_t t;
    uint32_t sticks, track, frame_age;
    reading path[2];
    bool analog;
} sample;
#ifndef RF_COUNT
#define RF_COUNT 7200u
#endif
typedef struct { char name[8]; unsigned count; sample rows[RF_COUNT]; } flight;
static flight pages[2];
static unsigned front;
static bool writing;
static uint64_t last;
static void *flush_rf(void *arg) {
    const flight *f = arg;
    setpriority(PRIO_PROCESS,(id_t)syscall(SYS_gettid),10);
    FILE *out = fopen(RF_DIR "/radio.new","w");
    if (out) {
        const unsigned n=f->count>RF_COUNT?RF_COUNT:f->count;
        char boot[9];
        ar_boot_label(boot);
        fprintf(out,"RF12 %.7s %u boot %s | mono_us analog sticks_ms tracker_us frame_age_us A0 A1 A_DLQ A_stat A_age_ms A_bad B0 B1 B_DLQ B_stat B_age_ms B_bad\n", f->name[0]?f->name:"?",n,boot);
        for (unsigned i=f->count-n;i<f->count;i++) {
            const sample *p=&f->rows[i%RF_COUNT];
            fprintf(out,"%llu %u %u %u %u",(unsigned long long)p->t,(unsigned)p->analog,p->sticks,p->track,p->frame_age);
            for (unsigned j=0;j<2;j++) {
                const reading *r=&p->path[j];
                if (r->age==UINT32_MAX) fprintf(out," -1 -1 -1 -1 -1 %u",r->crc);
                else fprintf(out," %u %u %u %u %u %u",r->value&255,r->value>>8&255,r->value>>16&255,r->value>>24,r->age,r->crc);
            }
            fputc('\n',out);
        }
        fputs("RF END\n",out);
        bool ok=!ferror(out);
        if (!fclose(out) && ok) rename(RF_DIR "/radio.new",RF_DIR "/radio.txt");
    }
    SET(writing,false);
    return NULL;
}
/* Single producer in the display thread. Swapping on landing costs no frame
 * copy. If the previous writer is still busy, drop this report only. */
void frog_link_step(uint64_t now_us,bool airborne,bool analog,const char *quad,
                    uint32_t stick_age_ms,uint32_t tracker_us,uint32_t tick) {
    flight *f=&pages[front];
    if (!airborne) {
        if (!f->count) return;
        last=0;
        if (RD(writing)) { f->count=0; return; }
        pthread_t th;
        SET(writing,true);
        if (pthread_create(&th,NULL,flush_rf,f)) { SET(writing,false); f->count=0; return; }
        pthread_detach(th);
        front^=1;
        pages[front].count=0;
        return;
    }
    if (last && now_us-last<100000u) return;
    last=now_us;
    if (!f->count) snprintf(f->name,sizeof f->name,"%.7s",quad);
    sample *s=&f->rows[f->count++%RF_COUNT];
    s->t=now_us; s->sticks=stick_age_ms; s->analog=analog;
    s->track=tracker_us; s->frame_age=tick?(uint32_t)now_us-tick:UINT32_MAX;
    for (unsigned i=0;i<2;i++) s->path[i]=latest(i,(uint32_t)(now_us/1000),analog);
}
