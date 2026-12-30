# fr0gOS 12.1  /  Test record

The application and recorder are ARM binaries for the private Goggle 2 SD setup. The base is [build 91](release/BASE), commit dd356e5ec1f06e1324e8d456ab4bc1d012a5bda6 from [fr0g-ar](https://github.com/fr0gzero/fr0gzero-goggle/tree/fr0g-ar). Applying the [source patch](release/fr0gOS-12.patch) to a fresh export and rebuilding produced [byte-identical programs](checks/rebuild.txt). No physical installation or flight test took place here.

## Timing and view

| Exercise | Observed result | Limits |
| --- | --- | --- |
| [Two existing 4-1 clips](checks/replay0527.txt) and [second trace](checks/replay0528.txt) | The native tracker reduced 15,301 frames to 2,053 timestamped positions. Both runs retained 80 → JEDDA → 81. The calculated intervals were 38.569 s and 65.569 s. A further 80 event at 67.821 s in 0527 had no finish. | Single-sheet regression only. No independent line sensor or 88 in this footage. The extra start is unverified. Raw footage and positions stay outside this package. |
| [Paired starts](checks/starts.txt) and [Cortex-A7 emulation](checks/arm-test.txt) | 210/210 starts, 0/1,470 starts on negative paths, largest absolute timestamp error 18.871 ms. | Synthetic poses with ±9 mm depth jitter and random frame omissions at 30, 60 and 90 Hz. Speeds 0.4 to 5 m/s. A finite sweep cannot establish a field failure rate. |
| [Luma images through the tracker](checks/optics.log) | All eight paired passes started once. Stopping short and either marker alone produced no starts. Largest absolute error in the eight passes was 4.18 ms. | Ideal 960 × 720 grey frames, equidistant lens, 60 Hz, markers 28 cm either side and 1 m apart along the path. No real analogue noise, rolling shutter, blur or lens error. |
| [Printed target decoder](checks/decode.log) | All four rendered page sizes decoded as 88 across 100 possible IDs on white. Two larger images needed the second search scale. | The decoder samples outside the black border. Mount on white and check physical size. No printed copy was tested. |
| [Complete application under QEMU](checks/full.log) | With only Race mode selected and the gate preference absent, an unconfirmed pass did nothing. The next pass started at 80 with 88 present. The app recorded 83 at 3.000 s and 81 at 6.000 s and saved the course. | The test supplies simulated radio, shared-memory camera poses and devices. A first run that stopped the synthetic camera to write a frame did not start. Snapshots now stay in memory until after the passes. |
| [Actual 720p framebuffer](checks/view.log) and [six frames](preview/index.html) | Zero additional camera pixels while waiting, approaching, running or after expiry. Split 1,062 pixels, finish 1,248 pixels. | Existing 144-pixel reticle and 10-pixel-wide analog edge counted separately. The neutral field represents video underneath the UI. |
| [LVGL race layer](checks/ui.log) | 90 checks across 720p and 1080p with all three popup durations. Digits on rows 691–705 and 1036–1058 for the tested split and finish. | Native LVGL with the project fonts and an opaque test backdrop, including menu, hidden, disarm, cancel, expiry and rearm. Only the 720p case also used the complete emulated application. |
| [Course regression](checks/regression.txt) | Speed changes, hovers, reversals, side passes, route order, reattempts, duplicates, cancel, saving and the 16-course limit passed. | Simulated sequences. |

### Why two sheets are the default

The table compares the [11.6 decision logic](checks/single116.txt) and [12.1 one-sheet fallback](checks/single121.txt) on identical simulated inputs. Each row contains 400 cases. In forced-loss cases the camera abruptly stops reading 80 before the line. A real pass and a last-second abort can then be indistinguishable.

| Scenario | 11.6 starts | 12.1 one-sheet starts |
| --- | ---: | ---: |
| Continued straight through | 400 | 400 |
| Lost at 70 cm | 181 | 0 |
| Lost at 46 cm | 360 | 119 |
| Lost at 26 cm | 400 | 360 |
| Visible stop, reverse or hover | 0 in each set | 0 in each set |

In paired mode 80 must be approached from the front with sustained positive closure. Sheet 88 must then give two readings beyond the configured distance plus 4 cm and two closer than the distance minus 4 cm. A contiguous pair of samples around the line sets the interpolated timestamp. The crossing must agree with the 80 approach within 330 ms. A lost stream clears pending candidates. Duplicate times, extrapolated secondary views and handoff frames cannot provide confirming reads. A time shown to the millisecond indicates storage resolution. Actual line accuracy also depends on camera timestamps, calibration, placement, visibility, speed and the distance between the camera and the point on the quad being timed.

## System and performance

- The [four additional QEMU scenarios](model/tests121c.txt) cover settings and source changes, delayed recording close, unavailable graphics allocation and a rejected overlay layer. During the same settings interval the [11.6 binary](model/compare91.txt) submitted 268 overlay buffers and this build submitted zero. Simulated unanswered requests to bus 1 address 0x4c went from 104 to zero in that scenario. Bus 2 still had four simulated negative replies. HDMI video and audio need physical validation.
- [ARM marker tests](motion/arm-116.log) matched 360 differential searches against 11.6 including 120 exact tag matches. [QEMU instruction counts](motion/slots116.txt) were 33.23–35.19% lower in the search function on four synthetic patterns. These are instruction slots. They cannot establish elapsed time, dropped frames, end-to-end latency or an improvement over stock RF firmware.
- The recording path checks copied digital luma for widespread disruption. It can withhold an AR observation. The transmitted picture is unchanged. [Reception evidence](reception/RECEPTION.md) remains observational. There is no proven interference source or four-path analog input.
- [SD simulation](checks/card.log) includes a forced failure after the first replacement and a restore. [Windows staging](checks/stage.log), [resume tests](checks/pwsh.log) and [transfer and receiver checks](checks/link.log) used local substitutes. No hardware writes. [Dial tests](quad/result.txt) exercised 4,098 channel steps. The flight controller still needs a matching source build and physical LED verification.
- The [hardware model](HARDWARE.md) distinguishes measured values, older bench reports, simulation and missing measurements. The link you supplied is recorded there. No OLED pixel transition time or flight performance is inferred from emulator timings.

## Rebuild and check

Use a fresh extraction and the existing Ubuntu WSL toolchain at `~/FrogZero/dive-lab`. Set `LAB_TOOLS` for an alternate build toolchain root. Pass the path of a local Git repository containing the base commit to the rebuild script. It exports into a new directory and does not edit the repository. The model scripts also need the local official Goggle 2 images, the existing build 80 test fixtures and QEMU. They run in an isolated filesystem. The native tests need GCC and the LVGL sources from the exported tree. Set `REPO` to the absolute local checkout path first.

```sh
python3 verify_release.py
chmod +x release/HDZGOGGLE.new release/record.new
bash rebuild.sh "$REPO"
bash model/build_bench.sh ../current/src
bash suite.sh rerun
bash bench/full.sh
python3 bench/check_view.py "$(cat bench/full-path.txt)"
bash bench/test.sh
bash bench/compare.sh "$REPO"
bash bench/lvgl.sh
bash bench/ui.sh
bash bench/optics.sh
bash motion/arm116.sh
(cd motion && python3 arm_count.py)
bash checks/card.sh
(cd checks && gcc -O1 -Wall -Werror -pthread test_link.c -o test_link && ./test_link && python3 verify.py)
(cd quad && gcc -Wall -Werror -O1 test_dial.c -o test_dial && ./test_dial)
node digital/test.js
node digital/page_test.js
python3 digital/photodiode.py --test
```

The optical check uses Poppler's pdftoppm. The marker source also uses ReportLab and pypdf. The optional real-recording replay uses the C capture helper, a private room file and the original clips. No personal footage, room geometry, keys or content packs are included.

