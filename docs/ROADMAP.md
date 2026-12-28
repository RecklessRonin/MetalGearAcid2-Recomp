# What is left, by size

Small is up to a few hours, medium up to a few days, large more than that. The
sizes come from reading the code, before starting the work.

| Item | Size | Why | Main risk |
|---|---|---|---|
| 3D picture on a 3D screen | Medium | The game already draws two views in SOLID MODE | Depth of the HUD |
| First person view | Medium | An optional look around from the character's eyes, built on the free camera; turns are still played from above | Seeing inside walls and the character's own head |
| Steam Deck through Proton | Medium | Begun: see [`STEAM_DECK.md`](STEAM_DECK.md) | Not yet tried on a real Deck |
| Linux port for Steam Deck | Large | Planned in [`LINUX_PORT.md`](LINUX_PORT.md); starts with a newer `psp-recomp` | Redoing the runtime patches |
| Updates | Medium | The program is built from the player's disc, so an update is a rebuild | See below |
| Saving at any instant | Large | Threads, sound and graphics would all need saving | Broken saves |
| Above 30 new pictures a second | Large | The game moves 30 times a second, so pictures between must be made up | Visible faults |
| Online battles | Large | The PSP's wireless library is missing | Two copies staying in step |
| VR | Large | Head movement needs a free camera and constant speed | Sickness |
| Achievements | Medium | Mission results can be read; there is no service to report to | Little value alone |
| Quiver Launcher | Small | Its listing needs a public release to install | Waits for the first public release |
| Other regions | Large | Every address and check is for the USA disc | A second version to maintain |

## Windows still used for windows

These are drawn by Windows and not in the game, and do not exist on other systems.

| What a player can meet | Where | What could replace it |
|---|---|---|
| A message or a yes and no question of the PSP's own kind, if the game asks for one | `gui_message` in `gui.c`, a message box | A small menu of the port, as the card search has |
| "The game has stopped because of a fault" | `crash_report.c`, a message box | SDL's message box, which works everywhere |
| The disc image or the game's own file is missing or wrong, after the settings windows | `driver.c`, message boxes | The same |
| Graphics settings before the game, and what is wrong with a choice in them | `graphics_settings.c`, a dialog | The options menu in the game, with a page for the renderer |
| Keys and buttons before the game, with a warning when one is used twice | `input_settings.c`, a dialog | A page of the options menu that waits for a button |
| The game's window with the software renderer | `gui.c` | An SDL window, as the other two renderers have |

The port's menus also draw their letters with a Windows font, and F1 to F4 are read from
Windows. Both need a small replacement for a Linux version.

`mga2.exe` contains code translated from the game, and `mga2_image.bin` is the
game's program. A public release that is free of the game's files must stay a
source release that each player builds from their own disc, as it is now.

The install assistant (`INSTALL_ASSISTANT.md`) is made around that. The runtime is this
project's own code and ships ready-built. A small compiler comes with the assistant and builds
only the game's code, on the player's PC, from the player's own ISO.
