#include <assert.h>
#include <stdio.h>
#include "led_binding.h"
int main(void) {
    frog_dial d={0};
    const int want[]={1,2,3,4,5,6,6,7,7};
    int positions=0;
    for(int dir=-1;dir<=1;dir+=2){
        int last=-1;d.slot=0;
        for(int i=-1024;i<=1024;i++){
            int ch=dir*i;
            float value=(float)ch/1024, pos=(value+1)*.5f*9, margin=.003f*9;
            if(last<0 || pos<last-margin || pos>=last+1+margin)last=pos>=9?8:(int)pos;
            assert((int)frog_light_select(&d,ch,true)==want[last]);
            assert(d.slot==last+1);
            positions++;
        }
    }
    assert(frog_light_select(&d,-1,false)==LIGHT_NONE && !d.slot);
    assert(frog_light_select(&d,1200,true)==LIGHT_NONE && !d.slot);
    printf("PASS %d dial steps, two directions, paired plasma and BFG positions, loss, invalid range\n",positions);
}
