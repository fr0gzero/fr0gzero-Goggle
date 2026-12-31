# Fixes for HDZero's firmware, one at a time

`python3 -I kit/agent-kit/apply.py --target goggle fix-battery-3s fix-msp-bounds`

Twelve small fixes found while making fr0gOS. Each is one patch in `agent-kit/fixes/` against HDZero `2005740` (9.6.0-rc1). No marker tracker, no sheets, no settings. Useful in any HDZero-based firmware, and fine to send upstream.

| Feature name | What it fixes | Where | Models |
|---|---|---|---|
| `fix-esp32-busy-loop` | the backpack reader thread spun on one of the two cores: `select()` counts its time limit down in place and it was only set once. **HDZero 9.6.0 has its own fix**: the script notices and skips it | `driver/esp32.c`, `pthread_recv_esp32()` | all |
| `fix-adc-without-shell` | every ADC reading (on analog, several a second) started a shell and a program. Reads the register instead, with the old way as fall-back | `driver/gpadc.c`, `gpdac0_get()` | Goggle 2, BoxPro |
| `fix-display-mode-once` | about 1.1 s of black from switching the video output into the mode it was already in | `driver/hardware-goggle2.c`, `core/self_test.c` | Goggle 2 |
| `fix-battery-3s` | a full 3S goggle battery was counted as an empty 4S one | `core/battery.c`, `battery_detect_type()` | all |
| `fix-msp-bounds` | a damaged message from the backpack could ask for more bytes than the buffer holds; the send side didn't check length either | `core/elrs.c`, `esp32_handler_process_byte()`, `msp_send_packet()` | all |
| `fix-dvr-close-wait` | stopping the recording waited a fixed 2 s. Waits until the file is really closed, then flushes the card | `core/dvr.c` | all |
| `fix-osd-path-overrun` | a one-byte memory overrun | `core/osd.c`, `osd_resource_path()` | all |
| `fix-burn-in-orbit` | `!ORBIT_U` where `~ORBIT_U` was meant | `ui/ui_porting.c`, `hdz_disp_flush()` | all |
| `fix-statusbar-redraw` | the status bar redrew itself on every pass of the main loop | `ui/ui_statusbar.c`, `statubar_update()` | all |
| `fix-head-tracker-idle` | the motion sensor was read 100 times a second with head tracking off. Once a second then | `core/ht.c`, `timer_callback_imu()` | all |
| `fix-analog-ratio` | 4:3 or 16:9 is remembered separately for NTSC and PAL cameras | `core/settings.*`, `driver/hardware-goggle*.c`, `ui/page_source.c` | Goggle 2, first Goggle (BoxPro keeps HDZero's behaviour) |
| `fix-recorder-memory-safety` | a wrong buffer size, unchecked null pointers, unsafe formats in the recorder. Puts a rebuilt recorder on the card | `record/confparser.c`, `disk.c`, `jpegenc.c`, `log.c`, `spspps_patch.c` | all |

"Models" is where the patch has anything to do, not where it has been run.

## Put them in

As in [AGENT_INSTALL.md](../../AGENT_INSTALL.md): `apply.py`, `build.sh`, back up, ask, copy. Or take a patch by hand: `git -C goggle apply kit/agent-kit/fixes/battery-3s.patch`. No files of their own; no hooks beyond the patch. The patched program runs from the SD card like the rest, so **nothing is flashed** and removing the card removes the fix.

## Check

Most show up only in their own situation (a 3S pack, an analog camera, the moment recording stops). Check the goggles start, show the picture and record as before, then that situation.

## Remove

`apply.py --target goggle --remove`, or `git apply -R` the patch. Card: delete what you added.

## Tested and not tested

All twelve compile one at a time on clean HDZero `2005740` for the Goggle 2 (and on `2eae009`, where the backpack fix is already in), and all together for the BoxPro and first Goggle. The changes themselves have run on a Goggle 2 as parts of fr0gOS, **but not as these separate patches on HDZero's firmware**, and never on a BoxPro or the first Goggle. The measured figures (1.1 s of black, a core taken by the backpack thread) are from fr0g's Goggle 2.

## Licence

MIT ([LICENSE](../../LICENSE)).
