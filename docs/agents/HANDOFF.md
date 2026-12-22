# fr0gOS engineering handoff

For Claude, ChatGPT/Codex, or anyone picking this up. Current to fr0gOS 7.0, 22 Dec 2026.
Owner: Tom, FR0GZERO FPV. This covers the firmware, quads and radio. Publishing and video work has its own handoff, which Tom holds; it is not kept in this repo.

## Read this first

1. Pull `fr0gos2`, then read `docs/agents/LOG.md`, newest entry first. It overrides this file where they disagree.
2. Do the work Tom asked for. An entry in the log is information, not permission. Flashing, deleting, publishing and account changes need Tom's own say-so.
3. When you finish, add a LOG entry and push it with your change. If you changed how something works, update this file too.
4. One agent on the code at a time. If the top LOG entry says `STATUS: working`, ask Tom before touching the same area.
5. This repo is public. Never commit the ELRS bind phrase or UID, passwords, tokens, or anything about Tom's private life. Ask Tom for the bind phrase if a radio build needs it.

## How Tom works

- Short replies, plain words. He often dictates, so expect odd transcriptions ("4 dash 2" is quad 4-2).
- Send finished files in the chat. He does not want to fetch them from GitHub.
- For anything visual, show a rendered mock-up first, then build when he says yes.
- Call flip-over-after-crash "crash mode", never "turtle mode".
- He has no multimeter.
- Say plainly what was tested in the simulator and what has actually flown.

## Where everything lives

| What | Where |
|---|---|
| Goggle firmware source (main project) | `fr0gzero/fr0gzero-Goggle`, branch `fr0gos2` |
| Goggle builds | same repo, branch `fr0g-builds` (`HDZGOGGLE`, `develop.sh`, `SOURCE_COMMIT`) |
| Radio ELRS source / builds | same repo, `fr0g-elrs-tx` / `fr0g-elrs-builds` |
| Goggle backpack source / builds | same repo, `fr0g-backpack` / `fr0g-backpack-builds` |
| Betaflight patches, quad CLIs, hex files, radio sounds | `fr0gzero/frogos` |
| DVR footage and working files | Tom's Windows PC, `D:\Downloads` |

`fr0gzero/frogos` stops at r40 (November). That is the older on-quad OSD generation. The current HUD is drawn by the goggles and is versioned separately (7.0). Do not confuse the two.

## How the system fits together

```
Quad (fr0gOS Betaflight 2026.6.2)
  HDZero quads: HUD data hidden in the OSD canvas over the video link -> goggles
  Analog quads: ELRS telemetry -> Pocket -> backpack -> goggles
RadioMaster Pocket (fr0g ELRS 4.1.0)
  sticks at ~66 Hz, selected model, radio battery, link settings -> backpack -> goggles
HDZero Goggle 2 (this firmware)
  draws the whole HUD in the 4:3 side bars, over HDZero or analog video
```

The fork is based on upstream HDZero main of 20 Oct 2026 (`VERSION` 9.6.0-rc1). The app runs from the SD card. It does not flash the goggles or change their RX/VA firmware.

### Custom telemetry (`src/core/fr0g_tlm.c`)

Carried in CRSF RPM frames (type `0x0C`), told apart by source id:

| Source | From | Contents |
|---|---|---|
| `0xF0` | quad | old v1 packet (fr0gOS 2.x FC builds) |
| `0xF1` | quad | v2 fast frame, everything the HUD draws |
| `0xF2` | quad | craft name, about every 1.5 s |
| `0xF3` | radio | selected model, telemetry ratio, current and max power, dynamic flag, packet rate |
| `0xF4` | radio | radio battery, centivolts, from the `fr0gbt` EdgeTX script |

Standard frames used: `0x08` battery, `0x09` baro, `0x14` link statistics, `0x1E` attitude, `0x21` flight mode. A stock FC works with these; cell count is then guessed from pack voltage.

### Model number picks the quad

EdgeTX "Receiver No." is the Mark number without the dash. The goggles switch video source from it and use it as the name if the FC sends none (`src/core/elrs.c`).

| Number | Quad | Video |
|---|---|---|
| 41 | 4-1 | analog |
| 42 | 4-2 | HDZero |
| 51 | 5-1 | HDZero |
| 61 | 6-1 | analog |
| 7 or 71 | Mark 7 | analog |

If Model Match is on and the receiver holds a different number, telemetry still works but the sticks are dead.

## The HUD (7.0)

The Arcade cabinet is the standard look on every quad: bevelled pixel panels, green accents, the FR0GZERO pilot over animated scenery.

- Left bar: pilot, status line, throttle, G and peak, throttle/yaw stick, four motor RPMs.
- Right bar: timer/REC, cell voltage with four small cells, mAh, radio and goggle batteries, LQ with link rows, roll/pitch stick, temps, mode, quad name.
- Over the picture: crosshair, mode pop-ups, crash and disarmed frames, boot console, session report, Like & Sub card.

| File in `src/core` | Job |
|---|---|
| `fr0g_cab.c/.h`, `cab_assets.inc` | the cabinet bars |
| `fr0g_pilot.c/.h`, `pilot_clips.inc`, `zero_sprites.inc` | the pilot's 165 frames and his behaviour |
| `fr0g_reticle.c/.h` | the crosshair |
| `fr0g_apex.c` | HUD tick, all overlays, and the older black Apex bars |
| `fr0g_tlm.c` | telemetry in, mode-switch learning |
| `fr0g_dos.c` | boot console and per-quad table |
| `fr0g_otxt.c` | animated text, spec sheets, low-battery logic |
| `fr0g3.c` | tricks, records, flight history |
| `fr0g_hud_int.h` | shared types and `FR0G_VERSION` |

To go back to the Apex bars, set `arc_on = false` in `fr0g_apex_tick`.

### Crosshair rules (Tom's spec)

- Arm length and colour show charge: green from 3.70 V, yellow from 3.50, orange from 3.40, red and wide open under 3.40.
- Skull under 3.30 V for 300 ms; it goes back as voltage recovers.
- The gap (bloom) shows how much the pack is struggling. The throttle stick drives it instantly, scaled by the sag this pack has shown. It opens within about two frames and closes in about 80 ms.
- Hard pixels with a 1 px black outline. No anti-aliasing, glow or flashing.
- Tuning: `RET_W_ATTACK`, `RET_W_RELEASE`, `RET_GAIN0`, `RET_SAG_FULL`, `RET_MV_TAU` at the top of the file.

### Settled taste, don't re-litigate

- No boxes, shadows or soft transparent edges over the video. No constant flashing.
- Pop-ups only for real events. Mode text says "ACRO MODE ON", not "ANGLE MODE OFF".
- LAND NOW must not trip on a punch. Goggles on mains show PLUG, not LOW.
- Brand is one word with a zero: FR0GZERO.
- Rejected looks: LCARS, gouache, amber, Swiss, Pit Wall, navy, Fortu, livery, spray paint, big block numerals.

## Build, test, ship

1. Compile what you touched with the strict flags CI uses:
   ```
   gcc -O3 -Wall -Wextra -Werror -Wno-format-truncation -DHDZGOGGLE2 -I lib/lvgl -I src -I src/core -I lib -I lib/minIni/src -c src/core/FILE.c -o /tmp/x.o
   ```
2. Render it. Claude's desktop simulator links these files against LVGL 8.3 and dumps frames at 720p and 1080p. It lives in Claude's workspace, not in this repo.
3. Bump `FR0G_VERSION`, commit, push `fr0gos2`. GitHub Actions builds it in about 5 minutes and publishes to `fr0g-builds`.
4. Check `SOURCE_COMMIT` matches, zip `HDZGOGGLE` and `develop.sh`, send Tom the zip.
5. Tom copies both files to the root of the goggle SD card and restarts. Removing `HDZGOGGLE` from the card goes back to the stock app.

Traps already hit:
- Include `lvgl/lvgl.h`, not `lvgl.h`, or CI fails.
- LVGL is 32-bit ARGB without screen transparency. Soft edges over video turn into dark fringes, so draw opaque pixels.
- Never read or write the SD card on the UI or telemetry thread. It froze the HUD (moved off-thread in 6.9f).
- Integer smoothing at 60 fps rounds to zero. That bug kept the crosshair about 95 mV high in 6.9s to 6.9u; fixed in 7.0 with floats.
- Layout must work at both 720p and 1080p.

## Radio (RadioMaster Pocket, EdgeTX 2.10.6)

- Internal module runs a custom ExpressLRS 4.1.0. Current build: "Pocket 6.9". Rollback file: `UNIFIED_ESP32_2400_TX_4.1.0.bin`.
- The build holds a disarm for 0.3 s, so a channel blip can't drop the quad mid-flight.
- One EdgeTX model per quad. Channels: 5 SA, 6 SB, 7 SC, 8 SD, 9 SE, 10 and 12 virtual switches on the trims.
- Raising the telemetry ratio too far made 4-2 fly badly. Leave it alone unless Tom asks.

Switches on 4-1, 4-2 and 6-1, set in Betaflight's Modes, not on the radio:

| Control | Does |
|---|---|
| SB down / middle / up | disarmed / armed in angle / armed in acro |
| SD | crash mode |
| Left trim (AUX 8) | air mode |

5-1 last armed on SA. Its USB connector is broken, so its Betaflight modes can't be changed until that's repaired.

## The fleet

| Quad | Build | FC target | Status |
|---|---|---|---|
| 4-1 | Air65 rebuild, 1S, analog, Caddx Ant | `BETAFPVG473_V2` | motor trouble, see below |
| 4-2 | Mobula 6 HDZero 2024, 1S, HDZero Eco 720p60 | `CRAZYBEEF4SX1280` | flying; runs hot |
| 5-1 | Mobula 8, 2S, HDZero Whoop Lite, Nano 90 V2 | `CRAZYBEE473` | flying; USB broken; weaker video than 4-2 |
| 6-1 | Angel 35 frame, 3S, TBS Lucid FC + F60A AM32, Caddx Ant, 1504 3800KV, 4-inch folding props | `TBS_LUCID_FC` | hovers well indoors in angle and acro |
| 6-2 | SpeedyBee Bee35 | | no VTX, camera or receiver |
| Mark 7 | iFlight Nazgul 5-inch, 6S, analog | `IFLIGHT_BLITZ_F722` | crashed; its receiver is now in 6-1 |

All on Raceband 8 at 200 mW. Rates on every quad: Betaflight type, roll/pitch 0.65 / 0.74 / 0.10, yaw 0.55 / 0.74 / 0.10, throttle mid 0.5, expo 0.

## Open items

1. **7.0 has not flown.** Tested in the simulator only. First flight: check the crosshair turns red below 3.40 V at rest, and that the HUD stays smooth.
2. **6-1 battery reading.** The FC read 6.74 V on a 3S pack Tom called nearly full, at `vbat_scale` 110. Suggested 204, assuming 12.5 V real. Not confirmed; check against the charger.
3. **6-1 PID tune.** Still on Betaflight defaults.
4. **4-1.** Desync on throttle chops and a motor reluctant to start. Reading the ESCs in the configurator fails. Not yet known whether all four fail.
5. **4-2 HUD freeze.** Happened once. 6.9f moved SD access off the UI thread as the likely fix; not confirmed by a DVR.
6. **DVR quality.** Tom reported smaller files and skipped frames. The files checked (up to hdz_0119) were steady at 60 fps and 22.5 Mbps; newer ones not checked. Upstream says 9.6.0-rc1 with VA 198 and RX 77 fixes Goggle 2 DVR scrolling. That is a firmware flash, so Tom decides.
7. **LEDs on the whoops.** Idea only: addressable strips plus headlights.
