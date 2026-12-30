# Tools

- `pc/` mirrors `D:\Downloads` on fr0g's PC: the `.bat` files sit at the top, their scripts in `goggles/`. Change them here, then copy to the same place there. Keep the green Matrix look (`matrix.ps1`).
  - `GOGGLES.bat`: install a build, fetch logs and recordings, go back a build. The Matrix intro is off here on purpose
  - `fr0g_HOME.bat`: small window for the goggles' power plug and three lights. `home.ps1` compiles `home_app.cs` (C# 5) each time it opens
  - `QUAD_SETUP.bat`, `QUAD_CHECK.bat`, `FLASH_5-1.bat`: quads over USB. He presses the button
- `model/` runs the real goggles program on a PC. See `docs/agents/HARDWARE.md`, part 5
- `race-tests/` tests of the 11.6 race clock: `sim.c` made-up tracks, `rrep.c` replay of a recording, `ui.c` the screens

**Only on his PC, never here:** `plug.json` (plug key), `goggles_ip.txt`, `home_lights.txt` (`NAME|ID|ADDRESS`, three lines), `install.sh` and `walls.txt` (sizes of his house and quads), sounds, recordings.
