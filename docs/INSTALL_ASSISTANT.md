# The install assistant

One program for players. It asks for their disc image and a folder, builds the
game's code from that disc on their PC and leaves a game that starts with a
double-click. It needs no developer tools, and holds none of the game's files or
code.

## How it is split

| Part | Made by us | Made on the player's PC |
|---|---|---|
| `mga2.exe` | The whole runtime: graphics, sound, input, menus | |
| `mga2_game.dll` | | The game's code, translated and compiled from the disc |
| `mga2_image.bin` | | The game's program, from the disc |

`mga2_game.dll` uses only the names in
`tools/mga2/player/runtime_exports.def`, which `mga2.exe` exports, so it is
compiled and linked without the Windows SDK or a C library. Both carry a version
made from the generator, its settings and the shared header
(`game_version.py`); `mga2.exe` refuses a library with another one.

The assistant holds that runtime, `clang.exe` and `lld-link.exe` with a few of
their headers, an embeddable Python, the generator, the licences and the source
of the programs. `setup.c` is the window. It unpacks the kit into `_mga2_build` in the
chosen folder and runs `build_game.py`, which does the work and reports to the
window with lines that start with `@`. Compiled parts stay in `_mga2_build` until the
game is installed, so a build that was stopped carries on.

Installing over an older version keeps the settings, saves and mods. Started from the game's
folder, or with its Start menu shortcut in place, the assistant offers that folder and the disc
image it was built from. If the version of the game's code is the same, it keeps
`mga2_game.dll` and only replaces the runtime, which takes seconds.

The kit is compressed with LZMA and unpacked by `unlzma.c`, because Wine and Proton lack
Windows' own compression functions.

## The MSI

`package.py --msi` wraps the runtime and the assistant in an MSI (`make_msi.py`). It installs for
the current user, without administrator rights, in `%LOCALAPPDATA%\Programs\Metal Gear Acid 2`,
and then opens the assistant to build the game there. Updating keeps the game's code that was
built; removing it in Windows' settings leaves the saves, settings and mods. It also removes the
shortcut "Metal Gear Acid 2" on the desktop, which the assistant makes if the player wants it.

A pack replaces an installed one with the same or a lower version. Raise the version in
`CMakeLists.txt` for each release all the same, so that players can tell which one they have.

## Game launchers

`package.py --launcher-zip` makes a second download for launchers that read
`recomplauncher.json`, such as Quiver. It holds the runtime and the assistant. The launcher asks
for the disc image and runs `"Install Metal Gear Acid 2.exe" --prepare DISC FOLDER`, which shows
no window and prints `progress FRACTION TEXT`. It does so again after an update.
Its settings come from the project's own `recomplauncher.json`.

## Make a release

1. Raise the version in `CMakeLists.txt` and commit everything: the kit includes the source of
   the commit.
2. Unpack an LLVM release for x64 Windows and the embeddable Python 3.11 for
   x64 Windows, both from their own sites. Check their checksums, then list their files in
   `tools/mga2/player/pinned_tools.txt`; `package.py` prints the lines that are missing and
   refuses to pack a tool that is not listed.
3. Build the programs. No disc and no generated code are needed:

   ```powershell
   cmake --preset clang-cl -DMGA2_PLAYER_RUNTIME=ON
   cmake --build --preset clang-cl --target mga2_driver mga2_setup
   ```

4. Pack them:

   ```powershell
   python tools\mga2\player\package.py --llvm LLVM --llvm-license LLVM-LICENSE.TXT `
     --python PYTHON --sdl-license SDL-LICENSE.txt --out MetalGearAcid2-Setup.exe `
     --msi MetalGearAcid2.msi
   ```

5. Push a tag that is `v` and the version, such as `v0.2.0-beta`. GitHub then drafts a release
   with the source and the text of `docs/RELEASE_NOTES_` and the tag. Nothing is public yet.
6. Add `MetalGearAcid2-Setup.exe`, `MetalGearAcid2.msi` and `SHA256SUMS.txt` to the draft by
   hand, and publish it.

Use a build folder of its own: `MGA2_PLAYER_RUNTIME` changes what `mga2.exe` is.

`Install Metal Gear Acid 2.exe`, inside the MSI and the launcher ZIP, is the same file as
`MetalGearAcid2-Setup.exe`. `mga2.exe` starts it by that name when the game is not built yet.

## Test it

`MetalGearAcid2-Setup.exe DISC FOLDER start` starts at once and makes no
shortcuts. `install-log.txt` in the game's folder holds the details.
