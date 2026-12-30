#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../current/src/ar/ar_quality.h"
#define RF_DIR "."
#define RF_COUNT 5u
#include "../current/src/core/fr0g_link.c"
int main(void) {
    static uint8_t frame[960*720];
    assert(!ar_jump_count(frame));
    for (int x=0;x<960*720;x++) frame[x]=(x&1)?255:0;
    assert(ar_jump_count(frame)==43200);
    memset(frame,0,960*160);
    assert(!ar_jump_count(frame));
    memset(frame,0,sizeof frame);
    for(int n=0;n<16;n++) {
        unsigned pair=n|((~n&15)<<4);
        for(int i=0;i<8;i++) frame[i*3]=pair&(1<<i)?45:0;
        assert(ar_read_stamp(frame,22,0)==(unsigned)n);
        assert(ar_read_stamp(frame,21,0)==99);
        assert(ar_read_stamp(frame,22,-1)==99);
        frame[0]=frame[0]?0:255;
        assert(ar_read_stamp(frame,22,0)==99);
    }
    uint8_t q[4]={2,202,94,5};
    frog_link_rx(0,q,true); frog_link_rx(1,q,false); frog_link_rx(9,q,true);
    const uint32_t t=rx[0].stamp;
    assert(latest(0,t,false).value==0x055eca02);
    assert(latest(0,t+1,false).age==1 && latest(0,t+1100,false).age==UINT32_MAX);
    assert(latest(0,t,true).age==UINT32_MAX);
    assert(latest(1,t,false).crc==1 && latest(1,t,false).age==UINT32_MAX);
    INC(rx[0].seq); assert(latest(0,t,false).age==UINT32_MAX); INC(rx[0].seq);
    for(int x=0;x<7;x++) frog_link_step((uint64_t)(t+x*100)*1000,true,false,"MK5-1",12,14300,0);
    frog_link_step((uint64_t)t*1000+600100,true,false,"MK5-1",12,14300,0);
    assert(pages[front].count==7);
    frog_link_step(0,false,false,"MK5-1",0,0,0);
    for (int j=0; j<1000 && RD(writing); j++) usleep(1000);
    assert(!RD(writing));
    FILE *f=fopen("radio.txt","r"); assert(f);
    char line[512];assert(fgets(line,512,f) && strstr(line,"RF12 MK5-1 5 "));
    for(int x=2;x<7;x++) {
        assert(fgets(line,512,f));assert(strtoull(line,NULL,10)==(uint64_t)(t+x*100)*1000);
    }
    assert(fgets(line,512,f) && !strcmp(line,"RF END\n")); fclose(f);
    puts("PASS noise, full timing codes, invalid windows, receiver validity, age and wrap, CRC, torn updates, sample cap and landing flush");
}
