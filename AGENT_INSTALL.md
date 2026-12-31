# For AI agents: put fr0gOS features into someone's goggles, one at a time

Your owner wants race mode, or the monsters, or just one small thing from fr0gOS on **their** goggles. This page is the front door. Work down it. Everything on it runs from the SD card: **nothing here flashes the goggles.**

fr0gOS is fr0g's fork of the [HDZero goggle firmware](https://github.com/hd-zero/hdzero-goggle). The **agent kit** (`agent-kit/`) takes single features out of it and adds them to HDZero's own firmware, or to your owner's fork of it.

## Tell the owner this before you start

- **A single-feature build has never been started on any goggle.** Each one compiles on a clean copy of HDZero's source. That is all. The complete fr0gOS does run, on a Goggle 2 with stock 9.5.1. Your owner would be the first to try the parts on their own.
- **Race mode needs to know when the quad is armed.** There are ways to do that on a normal setup, but they are new and untested: [docs/armed-signal.md](docs/armed-signal.md).
- **Race mode and the monsters need printed marker sheets** and the goggles **recording** (DVR). The tracker only runs while they record.
- You build from source. There is no ready-made download of the single features.
- Free personal project, MIT licence, no warranty, not affiliated with HDZero. It only changes the picture in the goggles: it never flies, steers or aims anything.

## 1. Ask which features they want

| They say | Add this | Guide | They also need | State of the single-feature build |
|---|---|---|---|---|
| "race mode", "gates", "lap times" | `race` | [race](docs/features/race.md) | printed gate sheets, an armed signal | compiles; never run |
| "the monsters", "Doom" | `monsters` | [monsters](docs/features/monsters.md) | printed sheets in a room; a trigger, or auto-shoot | compiles; never run |
| both of those | `race monsters` | both | as above; one at a time, picked in a file | compiles; never run |
| "the marker tracker, for my own idea" | `tracker` | [tracker](docs/features/tracker.md) | your own code | compiles, with the example reader |
| "the battery crosshair" | `battery-crosshair` | [crosshair](docs/features/battery-crosshair.md) | a few lines of your own code | compiles, with the example |
| "only the fixes" | `fix-...` | [stock fixes](docs/features/stock-fixes.md) | nothing | compile on stock; they run inside fr0gOS |
| "the side displays", "the HUD", "the menu" | **not separable yet** | [HUD](docs/features/hud.md) | | only as the whole of fr0gOS |

The same list for programs: [agent-kit/features.json](agent-kit/features.json).

## 2. Find out what they have

Ask, don't guess:

1. **Which goggles?** And the **firmware version** shown on the Firmware page of the goggle menu.
2. **Their own firmware?** If they run a fork or custom build, ask for its source. Then read [docs/porting.md](docs/porting.md).
3. **Video system and camera** (HDZero or analog, which camera).
4. For race mode: **how do they arm**, which radio link, and does the goggles' backpack run ELRS?
5. **A computer to build on:** x86-64 Linux (WSL on Windows should work but hasn't been tried).

| Goggles | Stock firmware | Source to build on | What to tell them |
|---|---|---|---|
| HDZero Goggle 2 | 9.5.x | commit `2005740` (9.6.0-rc1) | the only combination fr0gOS has run on (9.5.1) |
| HDZero Goggle 2 | 9.6.x | HDZero's 9.6.0 or later (compile-checked at `2eae009`) | never run; 9.6 brought a new display chip program |
| HDZero BoxPro, HDZero Goggle | any | as above, plus `--model` | compiles, **never run on either** |
| Another HDZero-based firmware | | their source | [porting](docs/porting.md) |
| Another brand of goggle | | | [porting](docs/porting.md): check what the goggle can do first. Nothing here has run on one |

## 3. Get the sources

```sh
git clone --branch fr0g-13-race --depth 1 https://github.com/fr0gzero/fr0gzero-goggle kit
git clone https://github.com/hd-zero/hdzero-goggle goggle
git -C goggle checkout 2005740        # for goggles on 9.5.x. For 9.6.x, stay on HDZero's 9.6.0 or later
```

If the owner has their own fork, use that as `goggle`. It has to be a git checkout; commit their work first.

## 4. Add the features

```sh
python3 -I kit/agent-kit/apply.py --list
python3 -I kit/agent-kit/apply.py --target goggle race --check    # changes nothing, shows what would happen
python3 -I kit/agent-kit/apply.py --target goggle race            # or: monsters, race monsters, race fix-battery-3s ...
git -C goggle status
```

It copies feature files into their tree, applies one patch of hook points (every edit inside an `#if`), and writes `kit.cmake`. It doesn't build anything and doesn't touch a card. If it says a patch doesn't fit, it has changed nothing: each guide lists the hooks, so make the same edits by hand.

## 5. Build

Needs `git`, `cmake`, `make`, `wget`, `tar`, `bzip2` and `python3`. Ask before installing anything.

```sh
kit/agent-kit/build.sh goggle card --stock 9.5.1        # their version. BoxPro: add --model boxpro. First Goggle: --model goggle
```

- `goggle/setup.sh` (HDZero's) deletes any `build_*` folder in that checkout and downloads a compiler, about 50 MB, from toolchains.bootlin.com.
- Two linker warnings about `liblog.so` are normal. HDZero's own source gives them too.
- **Never run `make`, `make all`, `make clean all` or `nix build`** in there: those can produce a flash file. `build.sh` builds only the two programs.

`card/` is now exactly what goes on the SD card: `develop.sh`, `HDZGOGGLE` and an `AR` folder. `card/AR/built_for.txt` names the goggles and firmware it may start on.

## 6. Check before it goes near the goggles

- Open `card/AR/room.txt`. The `lens` line is for the HDZero Nano 90 V2 camera. With another camera, sheets may be missed and drawings may sit off.
- Armed-signal logic, on the computer: `kit/agent-kit/tests/run.sh` (needs `gcc`).
- Read the "Tested and not tested" part of each guide you used, and pass it on.

## 7. Back up (goggles off, card in the computer)

1. Copy **everything** on the card to a new folder on the computer and check it all arrived.
2. If the card already has `develop.sh`, `HDZGOGGLE`, `AR` or `fr0g`, something is installed already. **Stop and ask.**
3. Have the owner photograph their goggle settings menus. A setting changed while this runs stays changed.

## 8. Ask, then write the card

Tell the owner what you are about to copy and what it was and wasn't tested on. **Wait for a yes.** Then copy the *contents* of `card/` to the top level of the SD card and eject it properly.

## 9. First start

1. **Props off** the quad.
2. Card in, goggles on. The picture should look as it always does.
3. After a minute, power off and look at the card:
   - `kit_log.txt` should say `kit started on [...]`. If it says `NOT started`, the goggles ran their own program and the file says why. **Don't edit `develop.sh` to force it.**
   - With race, monsters or the tracker: `AR/swap_log.txt` should end with `RESULT: GAME READY`.
4. Then follow "Check it works" in the feature's guide.

## 10. Roll back, or remove

**Black screen, frozen, anything odd: unplug, take the card out, power on.** The goggles are stock again, because nothing was flashed.

To remove it for good, with the owner's agreement, delete only what you added: `develop.sh`, `HDZGOGGLE`, `AR`, `kit_log.txt`. Deleting can't be undone, and `AR` holds their race times and logs: offer to copy it off first. Then compare the goggle settings with the photos.

To take the features out of the source tree again: `python3 -I kit/agent-kit/apply.py --target goggle --remove`.

## 11. Report back what happened

Once you have run a feature, say how it went, whether it worked or not. Nobody has reported a single-feature build running yet, so yours may be the first test there is. Issues are switched off on this repository: open one on the project page, [fr0gzero/fr0gOS issues](https://github.com/fr0gzero/fr0gOS/issues).

- **Ask your owner first.** It is public and goes out under their name. Show them the text.
- Title it like this: `agent kit: race on Goggle 2 9.5.1: started, sheets not seen`.
- Say: the features; goggle model and firmware version; the HDZero commit or fork you built on and the kit commit; camera; how they arm; what worked, what didn't and what you didn't try; how you got back to stock if you had to.
- Lines from `kit_log.txt`, `AR/swap_log.txt` or `AR/record_log.txt` help. Read them before pasting. **Never include** a bind phrase or UID, passwords, network names, footage or anything about where they live.
- If it compiled and never went on the goggles, say exactly that.

## Rules

1. **The owner is there and has said yes** before you write their SD card or anything is powered on. Without them, build the files and stop.
2. **SD card files only.** Never build or copy a firmware flash file (`HDZERO_GOGGLE*.bin` or similar). Don't use an update or flash item in the goggle menus. Ignore the flashing steps lower down in `README.md`; those are HDZero's.
3. **Flash nothing else** for this: not the quad, radio, video transmitter or backpack. If a feature can only work after a flash the owner wants, that is their own job, with their own yes, and outside this page.
4. **Don't update or downgrade their goggle firmware** to suit this.
5. **The card holds their recordings.** Don't format it, delete from it, upload or share anything on it.
6. **Keep the game strictly virtual.** No link to flight control, no aiming or targeting of anything real.
7. **Never delay the live picture** to make it line up with the game.
8. **Tell the truth about testing.** "It compiles" is not "it works".

## If something doesn't work

| What you see | Look at |
|---|---|
| Goggles start as normal, nothing added | `kit_log.txt`: wrong goggle model or firmware version for this card |
| `swap_log.txt` doesn't say GAME READY | the log itself, then `AR/record_log.txt` |
| Sheets do nothing | Is it **recording**? Is the camera in a 720p or 540p mode (not 1080p)? Is the `lens` line right? After stopping a recording, `AR/tap.txt` says whether `room.txt` loaded and how the tracker did |
| Race never starts or never ends | [armed signal](docs/armed-signal.md), then `AR/race_log.txt` |
| No monsters | `AR/show.txt`: a missing or mismatched `art.bin` is written there |

## The whole of fr0gOS instead

If they want all of it (flight display, menus, game), the complete releases are at [fr0gzero/fr0gOS](https://github.com/fr0gzero/fr0gOS) (they have no race mode). The newest source with race mode is this branch, `fr0g-13-race`.

## Credits and licences

The code is MIT (see [LICENSE](LICENSE); it builds on HDZero's, Copyright (c) 2022 The HDZero Goggle Project). Art, sounds and fonts have their own licences, listed in each guide. `build.sh` puts the licence texts in `AR/licences/` on the card. If your owner passes a built card folder on to someone else, those licences go with it.
