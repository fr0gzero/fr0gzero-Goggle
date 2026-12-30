# 5-1 reception check · fr0gOS 11.2 · 29 December

**The flashes are in the DVR.** Keep bulk transfers off during flight. The recording gives us a reason to test Wi-Fi and receiver quality before replacing the Darwin RHCP antenna again.

## What the recording shows

| Local evidence | Result |
|---|---|
| `AR_results/goggles_tool.txt` and `AR_results/logs.txt` | 11.2 started at 17:55. The PC copied 0456 from 18:15:22 to 18:22:26. The goggles recorded 0460 at about 18:17:41–18:19:00, entirely inside that transfer. The two clocks differ by roughly ten seconds after timezone adjustment. |
| `hdz_0460.ts`, between 10 and 65 seconds | 54 of 3,299 frames showed widespread noise, in 52 bursts. Fifty lasted one frame and two lasted two frames. Try stepping through **23.083, 35.700 or 44.383 seconds**. |
| Earlier `hdz_0459.ts`, omitting ten seconds from either end | Zero of 17,453 frames crossed the same threshold. This was a different flight with uncontrolled differences in position, signal and antenna setup. |
| DVR and tracker | All 4,742 video frames decoded. Presentation timestamps stayed 16.55–16.77 ms apart. The tracker logged zero scrolling corrections. Its median processing time rose from 14.7 ms on 0459 to 19.3 ms on 0460. |

The noise test used the central 960 × 720 pixels. It sampled every fourth row and column, compared each brightness value with its right neighbour and counted differences above 24 on the 8-bit scale. A flagged frame needed over 20% large differences overall and over 5% in at least 90% of 108 tiles. At 23.083 seconds the share jumped from 0.9% to 22.9% and fell to 1.1% one frame later. This detects widespread image disruption. It cannot identify the transmitter responsible or measure RF power.

## Why Wi-Fi is a lead

The kernel recorded six SDIO read errors with recovery during 0460. The boot log in `AR_results/jobs/job_010.txt` maps that controller, `sdc1`, to XRadio Wi-Fi. The errors alone cannot explain 52 bursts. The [Goggle 2 Wi-Fi radio](https://docs.hd-zero.com/goggles-introduction) uses 2.4 GHz, while 5-1 uses the 5.8 GHz video band.

The timing also clusters around a 102.4 ms cycle, a [common Wi-Fi beacon interval](https://www.cisco.com/c/en/us/td/docs/wireless/controller/8-5/config-guide/b_cg85/radio_bands.html). Using the first 17 flagged frames to estimate the timing offset, 29 of the remaining 37 fell within one frame of that repeating schedule. That window covers about 33% of the possible times. This was an exploratory check after seeing the pattern. There is no synchronized radio capture, so the source could still be elsewhere. The transfer, home network and antenna each remain unproven causes.

## Four antennas

**5-1 uses HDZero digital.** HDZero [describes four antennas on the goggle receiver](https://docs.hd-zero.com/event-introduction). There is no evidence here that all four paths on this unit are healthy or that adding a software switch would improve the receiver's own combining. A useful firmware diagnostic would timestamp the four available signal levels and video link quality alongside the DVR, with no changes to video timing.

**4-1 and 6-1 use analog.** The [built-in receiver shares an antenna](https://www.hd-zero.com/product-page/hdzero-goggle-2) and [has a single analog reception path](https://www.fpvknowitall.com/hdzero-goggles-v2-review/). Four-way analog diversity would require more RF hardware. The [expansion bay](https://docs.hd-zero.com/goggles-setup) accepts external analog receivers.

## Bench check

1. Remove the props, keep the quad disarmed, provide cooling and [secure the antenna before powering the VTX](https://docs.hd-zero.com/vtx-installation). Keep the existing channel, power, antenna orientation and positions fixed.
2. Record short repeat samples with no transfer, first with goggles Wi-Fi off and then connected but idle. Compare the live view and DVR. Repeat in reverse order. Keep the same scene and note any weak antenna indicator or video quality dip.
3. If the tool pauses an existing transfer when recording starts, check that it stops moving data and preserves the partial file. Keep transfers stopped until the quad is powered down. Avoid repeating the original overlap in flight.
4. If flashes persist without the transfer, compare the previous antenna with the Darwin in the same positions. Power down before each swap. A clean bench test cannot rule out orientation-dependent fades during flight.
