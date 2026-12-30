#pragma once
#include <stdint.h>
#include <stdbool.h>
/* Raw DM5680 response bytes. No new commands go on either receiver bus. */
void frog_link_rx(unsigned side, const uint8_t payload[4], bool crc_ok);
void frog_link_step(uint64_t now_us, bool airborne, bool analog, const char *quad,
                    uint32_t stick_age_ms, uint32_t tracker_us, uint32_t tick);
