#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
/* A cheap screen-wide noise diagnostic for a 960x720 tracker copy.
 * Identical sample grid to the DVR experiment. More than 5% of pixels in at
 * least 98 of 108 tiles AND over 20% of all sampled neighbouring pairs.
 * Exit immediately if too many quiet tiles. Never alter the DVR or display. */
static inline unsigned ar_jump_count(const uint8_t *buf) {
    unsigned hot=0, sum=0;
    for (int ty=0;ty<9;ty++) for (int tx=0;tx<12;tx++) {
        unsigned jumps=0;
        const uint8_t *p=buf+ty*80*960+tx*80;
        for(int j=0;j<80;j+=4) {
            const uint8_t *row=p+j*960;
            for(int i=0;i<80;i+=4) {
                int d=(int)row[i]-row[i+1];
                jumps+=(unsigned)(d+24)>48u;
            }
        }
        sum+=jumps;
        hot+=jumps>20;
        if ((unsigned)(ty*12+tx+1)-hot>10u) return 0;
    }
    return sum>8640 ? sum : 0;
}
/* Reject the timing code when a shifted or padded input would point outside
 * the borrowed plane. The mark is eight 3px squares in the left margin. */
static inline unsigned ar_read_stamp(const uint8_t *y, size_t size, long base) {
    if (!y || base<0 || size<22 || (size_t)base>size-22) return 99;
    uint32_t data=0;
    for(unsigned i=0;i<8;i++) data |= (unsigned)(y[base+3*i]>44)<<i;
    return (data&15)==(~data>>4&15) ? data&15 : 99;
}
