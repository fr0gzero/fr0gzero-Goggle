# fr0g system: the hardware, as it really is

Started 29 Dec 2026 by Claude. **Read this before changing code or testing anything on the goggles, the Pocket or a quad.** Add to it whenever something new is measured.
Where each fact comes from: **[M]** measured on his gear, **[S]** read in source code or firmware, **[W]** found online (links at the end), **[?]** not known yet. Never treat [S] as true for his unit until it is [M]: that mistake cost an afternoon (HDMI, 29 Dec).

## 1. HDZero Goggle 2

### Chips
| Chip | Job | From |
|---|---|---|
| Allwinner V536-H, 2 x Cortex-A7 | runs Linux 4.9.118, menus, HUD, game, recorder | W, S |
| 2 x SK hynix 4 Gb DDR3L = 1 GB | half for Linux (512 MB), half set aside for video buffers | W, S |
| Gowin GW5AT-LV75 FPGA + ESMT 1 Gb DDR3 | **all live video**: mixing HUD and camera, scaling, panel timing, HDMI out | W |
| Winbond 32 MB + 16 MB flash | system / FPGA program | W |
| X-Powers AXP2101 | power supply control | W |
| XRadio XR819 | Wi-Fi (the system loads a sunxi-wlan driver) | W, S |
| 2 x Divimath DM5680T + 2 x DM6302 | HDZero decoder and 5.8 GHz receiver, left and right | W |
| ITE IT66021FN | HDMI **in** | W, M (answers at 0x49 on wire 3) |
| ESP32-PICO-D4 | ELRS backpack (runs our build), on the serial port ttyS3 | W, S |
| TP2825 | analog video decoder, 0x44 on wire 2 | S, M |
| BMI270 | head tracking, 0x68 on wire 1 | S, M |
| RTC6715 | built-in analog receiver; one antenna only, not diversity | S, W |
| **No HDMI transmitter chip** | The code talks to an IT66121; it does not exist here. 98 calls at every start go unanswered | M, W |

### What answers on each internal wire [M]
wire 1 (200 kHz): 0x48 temperature, 0x68 BMI270. wire 2 (200 kHz): 0x44 TP2825, 0x48, **0x64 FPGA**. wire 3 (200 kHz): 0x48, 0x49 IT66021 (0x54, 0x64, 0x70 are most likely its other addresses).

### HDMI out
Made inside the FPGA; register 0x8A switches it on. Sound would have to be put in by the FPGA's program, which only HDZero can build. The processor's second sound output does work (`snddaudio0`, after freeing pin PH1 from the unused serial port `uart4`), but nothing listens to it: 18 s of beeps at 48 kHz, two formats, silence [M]. **Do not try again without word from HDZero about FPGA audio.** Game sound comes out of the headphone jack.

### Compute
- A shell command costs 6.5 ms, a program 5.5 ms [M]. A quad change runs about 20.
- CPU steps 600, 816, 912, 1008, 1104 MHz [S]. Already at the top one while flying [M]. The same chip is sold at 1.2 GHz on another board [W]; the goggles' table stops at 1104.
- **2D engine (G2D): works, driver loaded, nobody uses it [M, job_020].** Processor time for each is about 0.05 ms:

| job | time |
|---|---|
| cut 960 x 600 out of a camera picture | 1.4 ms |
| the same, at half size | 1.4 ms |
| copy 960 x 720 of screen | 1.7 ms |
| 480 x 360 of game to 960 x 720 (it smooths, no sharp pixels) | 1.7 ms |
| lay 480 x 360 over something, see-through | 0.5 ms |

- **Memory [M]:** ordinary copy 3.7 MB in 3.6 ms. Writing to uncached memory is as fast. **Reading uncached memory is 25 times slower (90 ms): never do it.** Flush: `ioctl(ion_fd, 5, {start, end})`, straight, not through ION_IOC_CUSTOM. ION memory: heap mask 1<<2, flags 3 for cached.
- **The biggest waste ever found here [M, 29 Dec]:** the backpack's thread (`esp32.c`) set its `select` time limit once, before the loop. Linux counts it down in place, so it became 0 and the thread spun: 104% of a core, always, with ELRS on. In HDZero's 9.6.0-rc1 too. Fixed in 11.0. **All timings from before 11.0 were made with one core missing.**
- The tracker by itself, on the goggles: middle 5 ms a picture, slowest tenth 14 ms [M]. In flight on 10.8: 13 and 28.
- **Memory is not short, it is empty [M, S]:** the boot settings say `ion_carveout_list=512M@1024M`: half of the 1 GB is set aside for pictures and we use some tens of MB of it. Linux' own half had 413 MB free with everything running.
- **After 11.0, on his goggles [M, 29 Dec]:** game on, no sheet in view: programs 27 to 32%, system 7 to 8%, **idle 58 to 65% of both cores**.
- **Measuring where time goes:** since 11.1 the programs do it themselves. `touch /tmp/fr0g_prof_goggles /tmp/fr0g_prof_record`, wait 16 s, read `/tmp/prof_goggles.txt` and `/tmp/prof_record.txt` (thread, place in the program). Names: SYMBOLS_*.gz on the builds branch, same commit only. Don't use `psamp` (ptrace): the goggles stopped answering during it once, cause never settled.
- **EISE is not an AI unit** (that was wrong here before). It is an image stabiliser and lens corrector [W]. The goggles' kernel has no driver for it [S: looked through the unpacked kernel], and its registers aren't published. Not worth the fight: warping pictures isn't what costs time.
- There is no AI unit in the V536 [W: its datasheet and Allwinner's list; the later V831 and V833 have one].
- H.264/H.265 encoder and decoder up to 4K30 [W].
- No GPU for 3D [S: none in the hardware list].
- Loads seen on 10.6 [M]: HUD 36 to 57 pictures/s while playing; tracker 12 ms typical, 27 ms for the slowest tenth.

### Display
**Layers of the display chip [M, 29 Dec, filmed with a phone on the lens]:** the HUD is channel 2, layer 0, z 16. Channels 2 and 3 honour see-through pixel by pixel; the video channels don't (that is why the try of 23 Dec came out black). A layer of 640 x 360 is blown up to the whole screen by the chip, smooth, for a quarter of the work. Handing over: 0.05 ms. `FBIO_WAITFORVSYNC` comes back at once here, it does NOT wait: use three pictures and never touch the one on the screen or the one waiting. 11.2 puts the game on channel 3 (`driver/glass.c`).
**A video mode change (`dispw`) with a layer on:** take the layer away first (`glass_hold`).
Two 1920 x 1080 OLEDs, 90 Hz, 46 degrees wide, HDMI in up to 100 Hz [W]. 2000 nits was HDZero's figure when announcing the first goggles, not a Goggle 2 spec [W]. Colour gamut: not published [?]. Driven through the FPGA with standard panel commands (0x28 off, 0x29 on, 0x51 brightness) [S]. Video from the processor: 720p60, 720p90 or 1080p50, 8 bits a colour.

### Video chip version: 176, which has the DVR scrolling fault [M]
- Fault: after a bad breakup the recorder's input loses its place: every picture is about 35 rows late, by 5 different amounts 256 pixels apart, and two out of three are old ones (7 buffers going round). Seen in hdz_0431 and hdz_0446 [M]. HDZero only, not on analog.
- HDZero's fix: FPGA **198**, commit "fix dvr scrolling", 29 Jul 2026, in the official 9.6.0-rc1 [S]. fr0gOS is built on that code, so it already sets timings meant for 198 while his chip runs 176.
- 10.7 puts the pictures back and starts a new recording. That is a workaround; 198 is the cure.
- **WARNING, 30 Dec 2026: 198 damages ANALOG recordings on other people's Goggle 2 [W].** Two separate reports: every analog recording squashed or shaking with a green band, live picture fine; gone again with 184 (first report) or 191 (second). https://github.com/LVTY-AI/hdzero-goggle/issues/4 and the graphn v26.12.30 release notes. The tracker reads the same input as the recorder, so Doom on 4-1 and 6-1 would most likely break too. Not tried on his. 191 still has the HDZero scrolling fault [W]. No version is known to do both right.
- The updater also changes the HDZero receiver program (76 to 77) and replaces the app; the FPGA program is written twice in the same flash, so there is no old copy left inside. The way back is the 9.5.1 file, whose FPGA 176 is the same as in its Recovery folder [M, md5].
- How often the fault hits [M]: 6 of the 66 recording sessions in tap.txt that count it, all handled by the workaround.
- Files: `GOGGLE_FIRMWARE_official` (new, and his exact old version with recovery files).

### Where the start-up time goes [S: the start scripts, 29 Dec; the sum fits, not yet timed line by line]
`/etc/init.d/rcS` runs `rc.preboot` (mounts the app memory), `S00`..`S50`, then `/mnt/app/script/rc.sh`, which starts `develop.sh` on the card.
- `S50usb` sets up Android USB with about 60 commands and a plain **`sleep 2`**, and everything waits for it: about 2.4 s for a USB port nobody uses while flying. Its `start` can go in the background.
- `rc.sh`: `dispw -x`, `dispw -s vdpo 1080p50` (1.1 s each [M]) and another **`sleep 1`**.
- `/` is an overlay: the system is read-only, but a changed file is kept in `/overlay` (its own piece of flash). So a start script can be changed without flashing an image, and undone by removing the copy. **It is still a change inside the goggles: his OK first.**

### Start-up [M]
Read from the kernel's own log, 10.7, 29 Dec:
| Seconds after power | What |
|---|---|
| about 13.6 | our program starts |
| 13.7 to 14.8 | it switches the display output off and on, into the mode it was already in |
| 16.2 to 17.35 | the same again |
| 21.95 to 23.0 | and once more, into video mode (720p60), this one is needed |
| 25 to 27 | picture, card ready. The card is checked (fsck) at every power-on |
| 29.4 | Wi-Fi connected |

10.8 drops the first two: 2.2 s less in the model. Still to find out: the 13 s before our program, and 17.35 to 21.95. HDZero's start script also has two waits of 1 s [S].

### Changing quad (Pocket model change)
**The flash: `dispw -s` switches the processor's video output off for 1.1 s [M]**, even into the mode it is already in. HDZero 60 and NTSC analog are the same mode, so on 10.7 every quad change paid it for nothing.
Bench, in the middle of a recording, picture off counts the black panel too:
| | 10.7 | 10.8 |
|---|---|---|
| HDZero to analog, done after | 3.3 s | 0.5 s |
| ... of that no picture | 1.2 s | 0.09 s |
| analog to HDZero, done after | about 4.5 s, frozen | 1.4 s, old picture carries on |
| ... of that no picture | 1.2 s | 0.07 s |

- Starting the HDZero receivers is about 6,000 commands, 1.3 s with the bus at its real speed. 10.8 does it before touching the screen.
- They are not kept running during analog on purpose: their own oscillators sit on the same channel (R8) and could deafen the analog receiver. Not measured [?].
- Menu to video is a real mode change (1080p50 to 720p60) and still costs the 1.1 s. A menu in 720p60 would remove it.
- 90 fps HDZero (5-1 in 540p90) is another mode too: going between it and analog still costs 1.1 s.

### Power-off
There is no shutdown: pulling the battery is the off switch. The card has `FOUND.000` and `FOUND.001` folders, left by a repair after files were cut off [M]. Recordings are .ts, which survive a cut; settings and logs are what can be lost.

## 2. RadioMaster Pocket
| | |
|---|---|
| Main chip | STM32F407, 1 MB flash [W] |
| Screen | 128 x 64, black and white [W] |
| Radio module | ESP32 + SX1280, 2.4 GHz, up to 250 mW [S, W], own backpack chip |
| EdgeTX on his | **2.10.6** [M]. 2.12.6 is the newest found [W] |
| ELRS on his | 4.1.0 with our changes |
| Models | receiver number = quad without the dash (41, 51, 61); the goggles switch by it [S] |

Quad data speed is packet rate divided by the ratio: 250 Hz at 1:64 = 4 replies a second, 500 Hz at 1:16 = 31. That is why 6-1's numbers were 4 s old [M].

## 3. Quads
| | 4-1 | 5-1 | 6-1 |
|---|---|---|---|
| Board | BETAFPVG473_V2 | CRAZYBEE473 | TBS_LUCID_FC |
| Chip | STM32G4, 168 MHz | STM32G4 | AT32F435, 288 MHz |
| Gyro | BMI270, 3.2 kHz | read it next time it's plugged in [?] | ICM42688P, 8 kHz |
| Processor load on the bench | 33% | [?] | 35% |
| Betaflight | 2026.6.2 | 2026.6.2, our 4.9 build | 2026.6.2 |
| Flash for logs | 16 MB | [?] | 8 MB |
| Video | analog, up to 400 mW | HDZero, 25 / 200 mW | analog, 100 to 1000 mW |
| Channel | R8, 5917 MHz | R8 | R8 |
All from their own settings dumps [M]. R8 is the very top of the band. Many antennas are tuned nearer 5800 MHz, so R4 (5769) may reach further with the same parts. Not tested [?].

### Cameras and prop guards [M, from hdz_0454 (5-1) and hdz_0455 (4-1), 29 Dec afternoon]
- **Both lenses in room.txt are right.** Checked by solving every sheet's place together with the lens: a new fit doesn't predict the other half of the flight any better. A simpler test (do square sheets come out square) says 5-1 is 13% off, but that test leans that way by itself: don't use it.
- 4-1's lens curve turned back beyond 77 degrees, so things that left at the side stopped 40 px past the edge. Fixed in 10.9 in the code, not in the numbers.
- 4-1's camera has moved since the morning: its guards sit about 27 px higher in the picture. **After any knock or camera change the cutouts must be traced again**: `gd.py`, `tr.py`, `ov.py`.
- A sheet that has just come into view reads as tilted the wrong way 1 time in 6, for up to half a second. Letting nobody in for 0.5 s takes crooked arrivals from 7 to 1 in 34 sightings.
- Without a sheet in the picture the place was guessed at for up to 1.5 s. That was the hanging on.
- The roof box is where the game thinks it is, to about a pixel.
- Tried and worse, don't repeat: following the sheets' middle and adding the monster's place by the smoothed turn.
- Tools: `flight_tools` folder.

## 4. What is open and what isn't
Open: goggles program and recorder, ELRS, the backpack, EdgeTX, Betaflight. **Closed, only as finished files:** the FPGA program, DM5680 and DM6302 firmware, Allwinner's video libraries. Those can be updated or worked around, not rewritten.

## 5. The working model (`model` folder)
Runs the **real, unchanged goggles program** (the ARM file that goes on the card) inside HDZero's own system image, with the chips above modelled and the costs measured on his goggles built in: wire speed, 6.5 ms a shell command, 1.1 s a display restart. A stand-in recorder and Pocket play along. Every command to every chip is logged with its time.
**To start it in any chat:** copy the `model` folder, the two firmware files from `GOGGLE_FIRMWARE_official` and an `HDZGOGGLE.new` from `AR_card_fix\buildNN` to the workspace, run `setup.sh` with those three files, then e.g. `try.sh 6:41 14:51 21:rec1 24:41` (second:model on the radio, rec1 starts a recording). It says how long the picture was off.
- Checked against his goggles: 98 unanswered calls to the missing HDMI chip, and three display restarts at start-up with the same spacing (2.6 s real, 2.2 s modelled).
- It can show: start-up order, races, what each mode or quad change costs, menus and HUD, what a missing chip does.
- It can't show: what the FPGA does to the picture, camera pictures, radio range, how fast the processor draws. Those come from his logs.
- Not in it yet: the real recorder, the Pocket itself (EdgeTX has a simulator), the backpack, the quads (Betaflight has SITL). **It is a model of the goggles so far, not of everything.**

## 6. Work list from this map
1. Goggles to FPGA 198 (needs his OK; full battery).
2. 10.8: quad change without the freeze and the flash. Built, passes on the bench, **not yet seen on his goggles**.
3. Faster start: the 13 s before our program, and 17.35 to 21.95 s.
4. EdgeTX 2.10.6 to 2.12.x on the Pocket (needs his OK, back up first).
5. ELRS: go through the fixes after 4.1.0 and take the ones that matter to his gear.
6. Stop calling the HDMI chip that isn't there.
7. A menu in 720p60, so leaving it doesn't flash.
8. Model: add the recorder, then the Pocket, then a quad.
9. Find out if G2D or EISE can take work off the CPU.

## Links
Goggle 2 parts: https://fpvwiki.co.uk/hdzero-goggles-2 | review and teardown: https://blog.unmanned.tech/hdzero-fpv-goggles-2-review-enhanced-optics-analog-wifi/ | scrolling fault: https://secretfader.com/blog/hdzero-goggle2-dvr-scrolling-fix/ | V536: https://linux-sunxi.org/images/9/95/V5x6_Datasheet_V1.2_cleaned.pdf | FPGA: https://www.gowinsemi.com/en/product/detail/60/ | Pocket: https://luadoc.edgetx.org/dev/radios/radiomaster/radiomaster-pocket/ | code: github.com/hd-zero/hdzero-goggle, ExpressLRS/ExpressLRS, ExpressLRS/Backpack, EdgeTX/edgetx, betaflight/config

## 7. The tracker, and where the sheets go [model + his lenses, 29 Dec evening]
- **Until 11.1 it only looked at the top 600 of 720 rows.** Now all of them (the free-corner part still uses the top 600: the quad's guards are below that).
- **Which wall counts** is decided by who is under the crosshair and nearest, not by which sheet is nearest the middle. Before, any sheet behind the boss took him away.
- **Sheets round the box are learned** (`near_learn` in `ar_live.c`): seen together with the box from enough sides (one lap, 15 s), each sheet's place is known to a few millimetres, kept in `AR/around.txt`, and it holds the boss when the box is out of the picture.
- **Best layout:** the box, plus one sheet in the middle of each of the four walls, about 1.1 m up. Usual error at the boss's chest, circling with 5-1: box 2 px, box + 4 walls 1.5 px, 8 on the walls without a box 22 px, 12 without a box 14 px. Flying at him, no sheet in view: box only 20% (5-1) and 31% (4-1); box + 4 walls almost never.
- Tools: `model/virtual_room.tgz`: `vroom.c` (a virtual room through the real lens for the real tracker), `replay.c` (a recorded flight through the tracker: old against new), `place.py` and `wob.py` (layouts). `model/faketrack.c` makes the real program draw the boss in the model.

## 8. Added 29 Dec, evening
- **5-1's flashes of interference (hdz_0460, new crown antenna, flown while the goggles were sending videos over Wi-Fi) [M].** 141 single bad pictures in 39 s. Their strongest rhythm by far is 102.4 ms, which is how often a Wi-Fi router sends its beacon (strength 0.59; the best by chance is 0.31). The flight before (hdz_0459) had 8 in 5 minutes.
- The goggles' own Wi-Fi (XR819) is 2.4 GHz only [S], so it isn't on the video channel. The router (5 or 6 GHz part) is the suspect, not proven. Test: the same flight with the router off, nothing copying.
- All three quads are on R8, 5917 MHz: above the 5 GHz Wi-Fi channels, right under the 6 GHz ones (from 5925).
- The four antennas already work together in HDZero: two DM6302 with two antennas each, two DM5680 decoders [S, W]. RSSI per antenna, link quality and the gain of each receiver can be read (`rx_status`, `DM6302_get_gain`) and aren't logged yet.
- Open HDZero receiver in software, with the signal explained: github.com/Auburn/fpvDROID, `native/dsp/hdz/README.md` [W].
- **Dead trigger on 5-1 [M]:** the sticks stopped 390 s after the goggles were switched on and never came back in 12 minutes. The quad's own data kept coming. Cause not proven. Neither the goggles nor the backpacks checked the size a message claims: on the model, one damaged message crashes 11.2, 11.3 ignores it. 11.3 also restarts the backpack chip when the sticks stop, and writes `AR/link.txt`.
- **Prediction [M]:** the old weights led a turn by 1.8 pictures instead of 2. New ones in `ar_steady.c`, tested on hdz_0454, 0455 and 0459: median error at 16 to 40 px a picture 15.9 -> 8.0. `flight_tools/prediction_test.tgz`.
- Gyro and accelerometer (simulated only): sticks help most and need no flashing; the gyro over today's HDZero feed is 21 a second and 45 ms late, so it adds almost nothing; the accelerometer is a few pixels at best.
- **Don't update 5-1's HDZero VTX:** from 1.5.0 it drops the font-page bit for Betaflight, and our HUD feed would stop [from its source].
