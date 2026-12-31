# The armed signal

Race mode has to know when the quad is armed: a race only runs while it is, disarming cancels a run, and the race report comes after you disarm. The monsters don't need it, except for the level-complete screen after a flight.

The goggles can't see your arm switch by themselves. The kit (`agent-kit/files/src/core/fr0g_kit.c`, `armed_now()`) accepts any of these, and you choose with one line in `AR/room.txt`:

| `room.txt` | Listens to | What it takes | Tested |
|---|---|---|---|
| `armed auto` (default) | the first of the three below that it has heard from, in the order fr0g, switch, OSD. **Nothing heard = armed** | | host test of the logic only |
| `armed switch` | the backpack's record switch | ELRS radio, ELRS backpack in the goggles. No flash of the quad | host test only; not tried with a radio |
| `armed osd` | the word `DISARMED` in the Betaflight OSD | HDZero digital video, two settings in Betaflight. No flash | host test only; not tried with a quad |
| `armed fr0g` | a hidden data row from fr0g's Betaflight build | that build flashed on the quad ([fr0gOS repository](https://github.com/fr0gzero/fr0gOS)). Not part of this kit | fr0g flies race mode this way in full fr0gOS |
| `armed always` | nothing: always armed | | for the bench. No race report, since you never "disarm" |

## The record switch (`switch`)

This is [HDZero's own way of starting the DVR from the radio](https://docs.hd-zero.com/goggles-operation); the kit only listens to it too.

1. Goggles: Record Option, set Record Mode to **Manual**.
2. Radio: ExpressLRS script, **Backpack**, set **DVR Rec** to the channel and direction of your arm switch (`AUX1` with an arrow up or down, if you arm on AUX1).
3. The goggles' backpack must be an ELRS backpack, bound to the radio. Updating it is a flash, done by the owner from the goggle menu. That is HDZero's and ELRS's procedure, not part of this kit.
4. **Check, props off:** flip the arm switch. Recording starts. Flip it back, recording stops. If it is the other way round, change the arrow.

Recording only while armed suits race mode: the tracker runs exactly when you fly.

There is an open ELRS report that DVR Rec on a high AUX channel does nothing in 12-channel mixed mode ([ExpressLRS issue 3758](https://github.com/ExpressLRS/ExpressLRS/issues/3758)). If your switch doesn't trigger recording, use a low AUX channel.

## The OSD text (`osd`)

For HDZero digital, where the flight controller's OSD reaches the goggles as text. On analog the OSD is part of the picture and can't be read.

1. In Betaflight's OSD tab, switch on the **Disarmed** element (the word `DISARMED` shown while disarmed). The post-flight statistics screen counts as disarmed too.
2. **Check:** `armed osd` in `room.txt`. Disarmed, the race screen shows no red line or start message, even with the start sheet in view. Armed, it does.

The kit looks for the word on any OSD line. A line that had it and isn't drawn again while other lines keep arriving for two seconds stops counting. This rule was written for the kit and has not been tried against a real flight controller. INAV and other firmware write different words: untested.

## Your own source

If the goggles can learn it some other way, make `armed_now()` in `src/core/fr0g_kit.c` return `1` (armed) or `0` (disarmed). That function is the only place that decides.
