#include "gpadc.h"

#if defined(HDZBOXPRO) || defined(HDZGOGGLE2)

#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>

#include <log/log.h>

#include "../core/common.hh"
#include "util/system.h"

void gpadc_init() {
    char buf[128];

    // open gpadc clock
    sprintf(buf, "aww 0x030019ec 0x00010001");
    system_exec(buf);

    // open adc channel 0
    sprintf(buf, "aww 0x05070008 0x00000001");
    system_exec(buf);
}

void gpadc_on(uint8_t is_on) {
    char buf[128];

    if (is_on) {
        sprintf(buf, "aww 0x05070004 0xffbd0000");
    } else {
        sprintf(buf, "aww 0x05070004 0xffbc0000");
    }

    system_exec(buf);
}

int gpdac0_get() {
    char buf[128];

#ifdef EMULATOR_BUILD
    return -1;
#endif

    // fr0gOS 11.5: straight from the chip. This used to start a shell and a program for every reading, eight times a second on analog, and each start copies the page tables of all of this one:
    // that alone kept a third of both cores busy (measured on 29 Dec 2026)
    {
        static volatile const uint32_t *reg;
        static int tried;
        if (!reg && !tried) {
            tried = 1;
            const int fd = open("/dev/mem", O_RDONLY | O_SYNC);
            if (fd >= 0) {
                void *p = mmap(NULL, 4096, PROT_READ, MAP_SHARED, fd, 0x05070000);
                close(fd);
                if (p != MAP_FAILED)
                    reg = (volatile const uint32_t *)p;
            }
        }
        if (reg)
            return (int)reg[0x80 / 4];
    }
    sprintf(buf, "awr 0x05070080 > %s", ADC0_FILE);
    system(buf);
    usleep(10 * 1000); // 10ms

    FILE *file;
    file = fopen(ADC0_FILE, "r");
    if (file == NULL) {
        LOGI("%s open failed", ADC0_FILE);
        return 1;
    }

    uint32_t addr, reg;

    if (fscanf(file, "read 0x%x:0x%x", &addr, &reg) == 2) {
        fclose(file);
        if (addr == 0x05070080)
            return reg;
        else
            return -1;
    }

    fclose(file);
    return -1;
}
#else
void gpadc_init() {}
void gpadc_on(uint8_t is_on) {}
int gpdac0_get() {}
#endif
