# fr0gOS hardware and timing model

**Scope**  •  Pocket 41, 51 and 61, the corresponding aircraft, one private HDZero Goggle 2, and the PC. This is a software model with measured inputs, a simulator for specific interfaces and a procedure for filling gaps. It cannot predict RF propagation through a house, OLED transitions, thermal limits, real driver scheduling or control response from first principles.

Open [Flight lab](digital/index.html) locally. The model takes no control of hardware. It can run from an extracted folder without a server.

## What is in the model

The local records are in `D:\Downloads\fr0g_SYSTEM\HARDWARE.md`, `START_HERE.md`, `quad_audit\MK*-1_after.txt` and `AR_results`. Preserve them separately. A recorded observation belongs to that hardware and software revision. Physical part markings below use the project inventory and [Goggle 2 board photographs](https://fpvwiki.co.uk/hdzero-goggles-2). Some parts still need confirmation on this unit.

| Device | Parts and work | Evidence and limit |
|---|---|---|
| Goggle processor | Allwinner V536-H, two Cortex-A7 cores, 1 GB DDR3L reported, about 512 MB reserved for video. Linux 4.9.118. | Boot inventory and teardown. The model executes the program as ARM code and substitutes peripherals. Host wall time cannot predict the processor's frame times. |
| Graphics | Display engine, G2D and ION on the V536. Channel 2 carries the HUD. The optional transparent surface uses channel 3 with three buffers. | Local display tests, source and simulator. A refused surface returns the program to the existing HUD compositor. Colour, scaling and tear behaviour need the real panels. |
| Digital link | Two DM6302 RF front ends and two DM5680T decoders reported. Two signal bytes, one link quality byte and one status byte per side. | Board inventory and `DM5680_get_rssi`. Raw values have no validated dBm conversion or labelled mapping to the four physical sockets. There is no new RF tuning or transmitter control. |
| Analog link | Internal RTC6715 to TP2825 on bus 2 at 0x44. One demodulated picture. | [HDZero describes the shared antenna](https://www.hd-zero.com/product-page/hdzero-goggle-2). The [receiver review](https://www.fpvknowitall.com/hdzero-goggles-v2-review/) identifies a single internal analog path. Four live analog feeds would need extra receiving hardware. An [external analog module](https://docs.hd-zero.com/goggles-setup) is the established expansion route. |
| Video and optics | Gowin GW5AT-LV75 FPGA and reported 1 Gb DDR3. Mixing, HDMI output and OLED drive. Two 1920 × 1080 microdisplays with adaptive refresh up to 90 Hz. | [Product specification](https://www.hd-zero.com/product-page/hdzero-goggle-2) and bus 2 address 0x64. Display commands 0x28 and 0x29 control blanking and 0x51 handles brightness. The panel part, subpixel rise and fall curves, persistence and scan direction are unverified. |
| HDMI | IT66021FN HDMI input on bus 3 at 0x49. Output enable is FPGA register 0x8A on the tested revision. | Earlier tone checks gave picture without sound. There was no response to the expected separate IT66121 transmitter on this unit. The private profile bypasses those unproductive transactions while preserving the output gate. Retest HDMI video after installing. No working HDMI audio route was established. |
| Head, board and power | BMI270 at 0x68 on bus 1, temperature sensors reported at 0x48. AXP2101, Winbond flash devices reported as 32 MB and 16 MB. | Bus logs support the sensor paths. Flash contents and PMIC behaviour remain outside this model. Neither flash nor voltage tables are changed. |
| Goggle connectivity | ESP32-PICO-D4 backpack on ttyS3 and 2.4 GHz XRadio XR819 on SDIO. | Source, local boot logs and PCB inventory. The model supplies synthetic serial and recorder traffic. It does not emulate real RF, Linux SDIO or antenna coupling. |
| Pocket | STM32F407, 128 × 64 monochrome screen, ESP32 and SX1280 for the ELRS module, separate backpack. EdgeTX 2.10.6 and custom ELRS 4.1.0 reported. | Local handover, hardware map and [EdgeTX one-time tool API](https://luadoc.edgetx.org/dev/api-overview/script-types/one-time-scripts/). The Lua tool only displays the current model's local output and available telemetry. |

### Aircraft profiles

| Aircraft | Flight controller and measured gyro rate | Video | Pocket configuration in the notes |
|---|---|---|---|
| 4-1 | BETAFPVG473_V2, STM32G474, BMI270, 3,172 Hz | Analog R8 | Model 41, 500 Hz, telemetry every 16 slots |
| 5-1 | CRAZYBEE473, STM32G474, ICM42688P, 7,987 Hz | HDZero R8 | Model 51, rate and ratio left unknown |
| 6-1 | TBS_LUCID_FC, AT32F435M, ICM42688P, 8,052 Hz | Analog R8 | Model 61, 250 Hz, telemetry every 64 slots |

These are past bench readings from Betaflight 2026.6.2. The 5-1 audit resolves a missing gyro identification in the earlier map. It predates the later 4.9 LED build. Camera models, individual sensor readout, ESC timings, motor response, actual radiated power and measured antenna patterns remain open. Do not infer those quantities from a board name. The Pocket model number selects the goggles' source. It does not identify a physical aircraft with certainty.

At the reported settings the potential reply interval is 32 ms for 4-1 and 256 ms for 6-1. Payload scheduling, contention and retries affect delivery. Consult [ExpressLRS telemetry bandwidth](https://www.expresslrs.org/info/telem-bandwidth/). A slow goggle AIR indicator is insufficient evidence of a stuck switch on the flight controller. No gain, transmitter power, packet rate, mixer, arming, failsafe or Air Mode settings were changed.

## Timing and sequencing

1. Older boot logs place the application at about 13.6 seconds, picture and card at 25–27 seconds, and Wi-Fi near 29.4 seconds. The startup scripts mount the application, configure USB and select display modes before the card launcher runs. These numbers are historical. Cold boot time for 12.1 is unmeasured.
2. A Pocket model change travels through the backpack. When the source changes the goggles have to close the recording, quiesce the overlay and select the corresponding receive path. Video modes can require a full display change. The test harness exercises a slow simulated recorder, 41 to 51 and back, plus 61. See [the four ARM cases](model/tests121c.txt).
3. The live input reaches the FPGA and displays through the existing hardware path. The Linux recording process takes a separate camera view. With tracking enabled it borrows the latest available frame, validates format and stride, takes the center 960 × 720 region, releases the driver frame, checks eligible luma copies for widespread noise and passes the newest usable copy to the tracker. A newer pending image can replace an older pending image. Race timing relies on detected markers.
4. A shared-memory observation goes to the display process. Its scan counter estimator reads the current row and predicts the next boundary. The software model simulates arrival, tracking completion, overlay sampling, latch and scan position. It reports the age of the observation at that row. It excludes sensor exposure, RF transport and downstream FPGA delay. Its normalized scan is a hypothesis. A counter reading of 750 total rows in 16,669 µs gives 22.23 µs per timing line at the measured output, with blanking included. That is not a pixel transition time.
5. The new radio report samples cached data at most ten times a second during recognized flight. On landing a low-priority writer saves the latest 7,200 samples. If the previous report is still being saved, a new one can be dropped. The recorder writes up to the last 1,024 suspect observations when the tap stops. The files have different lifetimes. A short boot label, overlapping timestamps, correct input type and sample age are required to compare them. There can be real interference between samples. The tool uses a preceding report row at most 120 ms old with raw readings at most 200 ms old at the event. A coincidence does not establish the cause.
6. Stop the recorder and wait for card activity to finish before removing power. Do not cut power during an update. The rollback code handles detected file errors. An interruption between the two renames can still leave a mixed pair.

### Optical calibration

No measured OLED response is supplied. Use a shaded photodiode at one eyepiece, fixed gain and a synchronized electrical trigger. Record both eyes separately. Capture individual rising and falling grey steps at top, center and bottom with fixed brightness and refresh. Keep one edge per trace and stable plateaus before and after. Use an acquisition rate high enough to put many samples inside the transition. Repeat each condition, retaining the raw samples.

Save a CSV with columns `trace,row,time_us,light,reference_us`. The last column is optional and should be constant within a trace. Use a distinct trace ID per transition. Run `python digital/photodiode.py measurements.csv`. The tool reports interpolated 10–90% or 90–10% intervals, reference-to-half times if supplied, separate medians and p90 values. It rejects flat, noisy, nonmonotonic, multi-edge or undersampled traces. It cannot remove photodiode or amplifier bandwidth limits. Use the dashboard field only for a transition measured under the same conditions. Do not add trigger-to-half delay a second time.

## Boundaries of the video work

The supplied [reverse-engineering directory](https://maxdeg0.xyz/reverse-engineered/) and [its catalog](https://github.com/alexgaoth/awesome-reverse-engineered) pointed to [Bootlin's Cedrus work](https://github.com/bootlin/linux-cedrus). It is useful background for Allwinner video processing. No matching open implementation for these onboard digital transmission chips was found there. The [HDZero source](https://github.com/hd-zero/hdzero-goggle) and the local branch allow application and recorder changes. Changing the DVR compression settings would not by itself improve the incoming radio picture. No over-the-air codec, FPGA firmware, bootloader or RF power changes are part of this package.

The interference investigation and controlled comparison are in [RECEPTION.md](reception/RECEPTION.md). The exact 54-frame count uses a specified screen-wide threshold. A different note used a different window and reported 141. Those counts do not measure the same thing. No transmitter has been identified as the cause.

