#pragma once
// Adds a line to a log on the SD card without making the caller wait: a card busy with the DVR can take tens of milliseconds, which is a
// visible hitch in anything that draws. If lines come faster than the card takes them, the newest are dropped.
void fr0g_note(const char *path, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
