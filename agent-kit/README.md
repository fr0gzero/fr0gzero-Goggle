# fr0gOS agent kit

Single fr0gOS features for HDZero's goggle firmware, or your fork of it. **Start at [AGENT_INSTALL.md](../AGENT_INSTALL.md).** This page is what is in the folder.

| Here | What it is |
|---|---|
| `features.json` | every feature: files, hooks, defines, card files, what the goggle and quad must provide, licences |
| `apply.py` | puts features into a checkout (and takes them out again). Changes nothing else |
| `build.sh` | builds that checkout and packs the SD card folder. Never makes a flash file |
| `hooks.patch` | the hook points in stock firmware, each inside `#if KIT...` |
| `files/` | the glue between stock firmware and the features (`fr0g_kit.c`) |
| `fixes/` | one patch per stock fix |
| `card/` | the SD card start script and settings files |
| `gate_sheets.py` | prints race gate sheets of any number |
| `licences/`, `tests/` | licence texts not elsewhere in the repository; a test of the armed logic |

Feature files are **not copied into this folder**: `apply.py` takes them from `src/` of the same checkout, so the kit and fr0gOS can't drift apart. Take the kit and `src/` from the same commit.

## How it works

`apply.py` copies the feature's files into the target, applies `hooks.patch`, and writes `kit.cmake` with the defines and source list. Without `kit.cmake` the patched `CMakeLists.txt` builds stock firmware. Added features accumulate: run it again with another name. `agent-kit-applied.json` in the target records what was put there, for `--remove`.

## Adding a feature to the kit

1. Make it build with only its own files plus stand-ins in `fr0g_kit.c`, on a clean `2005740`.
2. Add it to `features.json` and write `docs/features/<name>.md`, with what was and was not tested.
3. Run `tests/run.sh`, then apply, build and `--remove` on a clean clone.

## Licences

Code: MIT ([LICENSE](../LICENSE)), on top of HDZero's MIT firmware. Art, sound, font and marker-table licences are listed in each guide and go on the card with the files.
