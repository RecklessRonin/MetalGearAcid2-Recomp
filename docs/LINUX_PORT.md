# Plan for the Linux version

Players will be able to download the game for Linux and the Steam Deck, beside
the Windows installer and MSI. The Windows program through Proton
([`STEAM_DECK.md`](STEAM_DECK.md)) comes first, because it is nearly there.

## Where things stand

The game's own code is plain C and does not depend on Windows. Three things do:

- **The runtime.** The pinned `psp-recomp` revision (`b56ff30`) is made for
  Windows. The newest one looked at (`2ead3e3`) also runs on the Mac, and its
  files, clock, threads, window and sound have Linux branches.
- **Our patches to it.** 31 files, about 8,300 lines. When 30 of them were
  tried on `2ead3e3`, each on its own, about 22 did not apply.
- **Our own tools**, in `tools/mga2`.

## Steps, in order

| Step | Size | Notes |
|---|---|---|
| Move to a newer `psp-recomp` | Large | Helps Windows too, but touches everything. Every patch is redone or dropped, and every screen checked again |
| Let CMake build without Windows | Small | It stops on purpose today. Needs Vulkan only, without D3D12 |
| Pictures for buttons and the menu's text (`ui.c`, `button_icons.c`) | Small | Windows draws the letters. A font that may be shipped, and a small library, would replace it |
| Card and texture pictures (`card_mods.cpp`) | Small | Windows reads the PNG files. A small PNG library would replace it |
| Paths, folders and locks in the other tools | Small | Short calls with direct equivalents |
| The game's films | Small, begun | See below |
| Replacement films (`film_mod.c`) | Medium | Uses Windows' video reader; FFmpeg can do the same |
| Graphics and controller windows, and the password box | Medium | Windows dialogs. The options menu in the game covers most of the first |
| The install assistant on Linux | Medium | See "How players get it" |

The first step decides the rest. Doing it while other features are being built
on the old revision would mean doing much of it twice, so it should start when
those are merged, on a branch of its own.

## Tried so far

On Ubuntu 24.04, with a copy of `psp-recomp` at `2ead3e3`:

- Nine of its own tests pass, among them threads, sound start and stop,
  settings and the runtime.
- Films: that revision shows none on Linux. A decoder using FFmpeg was
  written. Of the 151 films found on the disc, five were decoded, from 87 to
  6,655 frames. Every frame came out, and every pixel sampled matched FFmpeg's own.

The game itself has not been built for Linux.

## How players get it

The rule is the same as on Windows: the download holds none of the game's files
or translated code. The player gives it their own USA disc image, and the
game's code is built on their own computer.

**For the player**

1. Download one file and open it. On a Deck, do this in Desktop Mode.
2. Pick the disc image and a folder.
3. Wait while it builds. Nothing else has to be installed, and no password is
   asked for.
4. Start the game from the menu, or tick **Add to Steam** to have it in Gaming
   Mode.

An update is a newer download that is pointed at the same folder. It keeps
saves and settings.

**How it works**

It is the Windows install assistant's design with Linux parts:

| Part | Windows | Linux |
|---|---|---|
| Runtime, made by us | `mga2.exe` | `mga2` |
| Game's code, made on the player's computer | `mga2_game.dll` | `libmga2_game.so` |
| Compiler in the download | `clang.exe`, `lld-link.exe` | `clang`, `ld.lld` |
| Generator | The same Python scripts | The same Python scripts |
| Window | Win32 | SDL, so that a controller works too |

**Which kind of download**

| Kind | For | Against |
|---|---|---|
| AppImage | One file for the Deck and most other systems, like the Windows assistant | The player must mark it as a program first. No updates by itself |
| Flatpak | Valve recommends Flatpak for other programs on the Deck; installs and updates from the software shop | Sealed off from other folders, so picking the disc image and adding the game to Steam take extra work. A shop may not accept it |
| `.deb`, `.rpm` or Arch package | Familiar on a PC | One for each system, and SteamOS may remove such packages when it updates |

The plan is an AppImage first and a Flatpak second, both made from the same
files. System packages are left out.

SteamOS has a read-only system, so everything goes in the player's home folder,
or on the memory card. To run on older systems too, the runtime should be built
against old system libraries, such as those of Valve's "sniper" runtime.

**Before the Linux version is ready**

The Windows assistant may itself run through Proton on the Deck. Then a Deck
owner would need no Windows PC. This has to be tested.

**Still to find out:** how long the build takes on a Deck and whether its
memory is enough, how large the download is, and whether the assistant may add
the game to Steam by itself.
