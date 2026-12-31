# The side displays, menus and the rest: not separable yet

People ask for these, so here is the plain answer: **the kit can't add them on their own.** They are one large program inside fr0gOS that shares data, settings and screen space.

| Part | Where (`src/`) | Why it doesn't come out |
|---|---|---|
| Flight display beside the 4:3 picture (two themes), graphs, event log, boot screen, session report | `core/fr0g_apex.c` (about 3500 lines), `fr0g_cab.c`, `fr0g_dos.c`, `fr0g3.c`, `fr0g_events.c`, `fr0g_card*.c`, `fr0g_pilot.c`, `fr0g_gimbal.c`, hooks in `osd.c` and `msp_displayport.c` | it is fed by data rows from fr0g's Betaflight build (or, on analog, telemetry from a modified backpack), and the parts call each other |
| The fr0gOS menu | `core/fr0g_menu.c` | its choices are the HUD's, game's and race's together. The kit uses lines in `AR/room.txt` instead |
| Telemetry on analog | `core/fr0g_tlm.c` | needs the modified backpack firmware on branch `fr0g-backpack`: a flash |
| Video source switching by the radio's model | `core/elrs.c` | needs the modified ELRS radio build on branch `fr0g-elrs-tx`: a flash, and the model numbers are written into the code |

The one piece of the display that does come out is the [battery crosshair](battery-crosshair.md).

## If they want it anyway

Run the whole of fr0gOS, on a Goggle 2 with stock 9.5.1: releases at [fr0gzero/fr0gOS](https://github.com/fr0gzero/fr0gOS), source on the `fr0g-ar` and `fr0g-13-race` branches here. It expects fr0g's quad data to show anything useful; without it large parts stay empty.

## If you want to separate a part

Everything is MIT. A good first cut is one panel: give it a small struct of the values it draws, fill that from your own source, and call it from a timer, the way `fr0g_reticle.c` is built. If you manage it, send it back.
