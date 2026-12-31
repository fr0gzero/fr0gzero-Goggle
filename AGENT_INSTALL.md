# For AI agents: putting fr0gOS race mode on someone's goggles

If you were asked to "add it to my goggle firmware": **don't flash anything.** fr0gOS runs from the SD card. This page is the whole job, on the `fr0g-13-race` branch.

## Tell the owner this before you start

- **Card files alone don't give race mode on a standard setup.** A race only runs once the goggles know the quad is armed. They learn that from fr0gOS Betaflight on an HDZero quad (the patches in [fr0gzero/fr0gOS](https://github.com/fr0gzero/fr0gOS), written for fr0g's own boards), or from a modified ExpressLRS backpack in the goggles (this repository's `fr0g-backpack` branch; the matching radio build is on `fr0g-elrs-tx`). All of those mean flashing, and **this page doesn't cover any of it.** If they have none of them, say so now. They'd be installing something whose race will never start.
- **Only the HDZero Goggle 2 has ever run it**, on stock firmware 9.5.1. It compiles for the BoxPro and the first HDZero Goggle but has never run on either. Don't put it on them.
- **13.2 is new.** It has passed screen and tracker tests on a computer and started up on one Goggle 2. No race has been flown on 13.2 yet.
- There is no ready-made download. You build it from this source.
- It is a free personal project (MIT licence), with no warranty, and not affiliated with HDZero.

## Rules

1. **The owner is there and has said yes** before you write to their SD card or anything is powered on. Without them, build the files and stop.
2. **SD card files only.**
   - Never build a firmware flash file. Don't run `make`, `make all`, `make clean all` or `nix build`: they can produce one. Use only the exact `make` line below.
   - Ignore the "Building Firmware" and "Loading the Firmware" text lower down in `README.md`. That is HDZero's, and includes flashing.
   - Don't copy any `HDZERO_GOGGLE*.bin` or other firmware file to the card.
   - Don't use any update or flash item in the goggle menus.
3. **Flash nothing else** either: not the quad, radio, video transmitter or backpack.
4. **Don't update or downgrade their goggle firmware** to suit this. If it isn't 9.5.1, tell them it is untested and let them decide.
5. **You don't need a network connection to the goggles.** Don't open one.
6. The card holds their recordings. **Don't format it, delete from it, upload or share anything on it.**

## 1. Build (on a computer; nothing touches the goggles)

You need x86-64 Linux (WSL on Windows should work but hasn't been tried) with `git`, `cmake`, `make`, `wget`, `tar` and `bzip2`. Ask before installing any of them.

```sh
git clone --branch fr0g-13-race --depth 1 https://github.com/fr0gzero/fr0gzero-goggle
cd fr0gzero-goggle
bash setup.sh automated_build
make -C build_goggle2 -j4 HDZGOGGLE record
mkdir -p card/AR
cp build_goggle2/HDZGOGGLE card/HDZGOGGLE
cp build_goggle2/record card/AR/record
toolchain/bin/arm-linux-strip card/HDZGOGGLE card/AR/record
cp misc/fr0g/ar/{art.bin,sounds.bin,faces.bin,libawmd.so,swap.sh,room.txt} card/AR/
cp misc/fr0g/ar_develop.sh card/develop.sh
```

Run these in bash, in a fresh clone: `setup.sh` deletes any folder called `build_*` where it runs, and downloads the compiler (about 50 MB) from toolchains.bootlin.com. Stop if any line fails.

`card` should now hold `HDZGOGGLE`, `develop.sh` and an `AR` folder with `art.bin`, `faces.bin`, `libawmd.so`, `record`, `room.txt`, `sounds.bin` and `swap.sh`.

## 2. Back up (goggles off, card in the computer)

1. Copy **everything** on the card to a new folder on the computer and check it all arrived.
2. If the card already has `develop.sh`, `HDZGOGGLE`, `AR` or `fr0g`, something is installed already. Stop and ask.
3. Ask the owner to photograph their goggle settings menus. Like the stock program, fr0gOS keeps settings on the goggles themselves, so a setting changed while it runs stays changed.

## 3. Copy and start

1. Copy the contents of `card` to the top level of the SD card. Eject it properly.
2. **Props off** the quad. Card in the goggles, power on.
3. Check the quad's picture shows as usual, and leave the goggles on for a minute. Then power off and look at `AR/swap_log.txt` on the card: it should end with `RESULT: GAME READY`.

`develop.sh` checks the goggles first. If they just start as normal, it has refused a model or version it doesn't know. Don't edit the script to force it.

## Roll back

Black screen, frozen or anything odd: **unplug the goggles, take the card out, power on.** They are stock again, because nothing was flashed.

To remove it for good, with the owner's agreement, delete only what you added (`develop.sh`, `HDZGOGGLE`, `AR`, and the `fr0g` folder it makes) and check their settings against the photos.

## Racing

Only for owners who already have one of the armed-signal setups above.

**Sheets.** Two are enough: 80 is the start, 81 the finish.

```sh
python3 -m venv /tmp/sheets && /tmp/sheets/bin/pip install reportlab
/tmp/sheets/bin/python misc/fr0g/ar/race_sheets.py race_sheets.pdf
```

Print at 100% and measure: each black square must be 190 mm. Hang them flat, facing the pilot, **beside** the gap flown through, never on glass or anywhere a miss would hurt someone. The script makes only 80 and 81, not the checkpoint sheets 82 to 87.

**Turn it on.** Disarmed, throttle down, hold the right stick right for a second to open the menu, and set `MODE` to `RACE`. If the menu won't open, set it on the card instead: the file `fr0g/theme.ini` needs the line `mode=2` under `[game]` (make the folder and file if they aren't there, and change nothing else in an existing one).

**Camera.** The `lens` line in `AR/room.txt` is for the HDZero Nano 90 V2 (540p90, 4:3). With another camera, gates may be missed and the red outline may sit off the sheet.

Race notes are written to `AR/race_log.txt`. Fly only where it is safe and allowed.
