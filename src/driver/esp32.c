#include "esp32.h"

#include <assert.h>
#include <errno.h>
#include <errno.h> /* ERROR Number Definitions           */
#include <fcntl.h>
#include <fcntl.h> /* File Control Definitions           */
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <termios.h>
#include <termios.h> /* POSIX Terminal Control Definitions */
#include <unistd.h>
#include <unistd.h> /* UNIX Standard Definitions 	   */

#include <log/log.h>

#include "core/common.hh"
#include "driver/gpio.h"
#include "uart.h"
#include "ui/page_common.h"

/////////////////////////////////////////////////////////////////////////////////
static int fd_esp32 = -1;
static uint8_t uart3_buffer[256];
static uint8_t uart3_rptr, uart3_wptr;
static pthread_t tid;
static volatile int stopping = false;

// fr0gOS 11.3. On 29 Dec the sticks stopped 6 minutes into 5-1's last flights and never came back: no trigger, no weapons, and nothing in here looked after that. Now it does. If they were coming
// and have stopped, with the video on, the backpack chip is started afresh: after 4 s, then less and less often (the radio may simply be off). Never while it is being set up or updated
#include "../core/app_state.h"
#include <time.h>
extern uint32_t fr0g_rs_age(void), fr0g_rs_stamp(void);
extern void fr0g_note(const char *path, const char *fmt, ...);
static volatile uint32_t leave_until;   // s
static uint32_t secs(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)t.tv_sec;
}
void esp32_leave_alone(void) { leave_until = secs() + 900; }
static void look_after(int got) {
    static uint32_t bytes, wait = 4000, tries, at, second;
    bytes += got > 0 ? (uint32_t)got : 0;
    const uint32_t s = secs();
    if (s == at)
        return;
    at = s, second = bytes, bytes = 0;
    const uint32_t age = fr0g_rs_stamp() ? fr0g_rs_age() : 0;
    if (age < 1500) {
        if (tries && age)
            fr0g_note("/mnt/extsd/AR/link.txt", "%u s: the sticks are back after %u restarts\n", s, tries), tries = 0;
        wait = 4000;
        return;
    }
    if (age < wait || g_app_state != APP_STATE_VIDEO || s < leave_until)
        return;
    tries++;
    fr0g_note("/mnt/extsd/AR/link.txt", "%u s: no sticks for %u ms, %u bytes from the backpack in the last second: restarting it (%u)\n", s, age, second, tries);
    wait = age + (tries < 3 ? 6000 : tries < 6 ? 20000 : 60000);
    gpio_set(GPIO_ESP32_BOOT0, 1);
    gpio_set(GPIO_ESP32_EN, 0);
    usleep(50000);
    gpio_set(GPIO_ESP32_EN, 1);
}

static void *pthread_recv_esp32(void *arg) {
    int i, len = 0;
    uint8_t buffer[128];
    fd_set rd;
    // Init UART buffers
    uart3_rptr = 0;
    uart3_wptr = 0;

    stopping = false;
    LOGI("UART3:starting reader thread");

    for (;;) {
        FD_ZERO(&rd);
        FD_SET(fd_esp32, &rd);
        if (stopping) {
            LOGI("UART3:stopping, exiting thread.");
            return NULL;
        }
        // fr0gOS 11.0: a new time limit for every wait. Linux counts it down in place, so with the one from before the loop the waiting was over for good after the first tenth of a
        // second, and this thread asked again and again, as fast as it could: one of the two processor cores, all the time the backpack was on (measured: 104 % of a core, 29 Dec 2026)
        struct timeval tv = {0, 100000};
        const int got = select(fd_esp32 + 1, &rd, NULL, NULL, &tv);
        if (got < 0 && errno == EINTR)
            continue;
        if (got < 0) {   // 11.3: up to now that was the end of the sticks until the goggles were turned off and on
            LOGE("UART3:select error!");
            usleep(100000);
            continue;
        }
        if (FD_ISSET(fd_esp32, &rd)) {
            len = uart_read(fd_esp32, buffer, 128);
            if (len < 0) {
                LOGE("UART3:read error");
                usleep(10000);
                len = 0;
            }
            look_after(len);
            for (i = 0; i < len; i++) {
                uart3_buffer[uart3_wptr] = buffer[i];
                uart3_wptr++;

                if (uart3_wptr == uart3_rptr)
                    LOGW("UART3:fifo full!");
            }
            if (len)
                esp32_rx();
        } else {
            look_after(0);
            esp32_handler_timeout();
        }
    }
    return NULL;
}

void esp32_init() {
}

void enable_esp32() {
    fd_esp32 = uart_open(3);
    if (fd_esp32 != -1) {
        LOGI("[ESP32] Powering on");
        gpio_set(GPIO_ESP32_EN, 0);
        gpio_set(GPIO_ESP32_BOOT0, 1);
        pthread_create(&tid, NULL, pthread_recv_esp32, NULL);
        usleep(50000);
        gpio_set(GPIO_ESP32_EN, 1);
        esp32_handler_set_uart(fd_esp32);
    }
}

void disable_esp32() {
    if (fd_esp32 != -1) {
        LOGI("[ESP32] Powering off");
        gpio_set(GPIO_ESP32_EN, 0);
        stopping = true;
        pthread_join(tid, NULL);
        uart_close(fd_esp32);
        fd_esp32 = -1;
    }
}

void esp32_tx(uint8_t *cmd, uint8_t cmd_len) {
    uint8_t i;
    if (fd_esp32 == -1)
        return;

    for (i = 0; i < cmd_len; i++) {
        uart_write_byte(fd_esp32, cmd[i]);
    }
}

void esp32_rx() {
    static uint8_t i = 0;
    static char buffer[80];

    while (uart3_rptr != uart3_wptr) {
        uint8_t ch = uart3_buffer[uart3_rptr++];
        bool processed = esp32_handler_process_byte(ch);
        if (!processed)
            buffer[i++] = ch;
        if ((processed && i > 0) || buffer[i - 1] == '\n' || i == 80) {
            buffer[i - 1] = 0;
            LOGD("[ESP] %s", buffer);
            i = 0;
        }
    }
}
