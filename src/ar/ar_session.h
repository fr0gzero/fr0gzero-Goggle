#pragma once
#include <stdio.h>
#include <string.h>
/* Both processes time frames from CLOCK_MONOTONIC. Log a short boot label
 * on the background/stop path, so reports from two boots cannot silently
 * look like a single flight. An unknown label forbids automatic pairing. */
static inline void ar_boot_label(char out[9]) {
    FILE *f=fopen("/proc/sys/kernel/random/boot_id","r");
    int ok=f && fgets(out,9,f) && strspn(out,"0123456789abcdef")==8;
    if (f) fclose(f);
    if (!ok) strcpy(out,"unknown");
}
