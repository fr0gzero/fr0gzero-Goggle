#pragma once
#include <stdint.h>
#include <stdbool.h>

/* Recognise the fr0g page-one payload on arrival. A stock character in a
 * reserved position is still ordinary OSD unless the numeric fields match. */
static inline bool fr0g_payload(const uint16_t *p, int n) {
    for(int i=1;i<=n;i++)
        if(p[i]<0x130 || p[i]>0x1f7) return false;
    return true;
}
static inline bool fr0g_packet(int row, const uint16_t *p, int width) {
    if (row==16) return width>=11 && p[0]==0x1fb && fr0g_payload(p,9);
    return row==17 && width>=43 && p[23]==0x1fd && fr0g_payload(p+23,13)
        && p[30]<=0x194 && p[31]<=0x194;
}
static inline const char *fr0g_feed_name(bool signal,unsigned rows,unsigned packets) {
    return !signal ? "no video" : packets ? "fr0g telemetry" : rows ? "DisplayPort only" : "no OSD rows";
}
