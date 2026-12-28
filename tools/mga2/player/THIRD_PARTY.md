# What the install assistant brings along

The game itself is not included. It is built on your PC from your own disc.

`mga2.exe` and `mga2_game.dll` contain parts under several licences. As whole programs they are
shared under the **GNU General Public License, version 3 or later** (`GPL-3.0.txt`), because one
part, libkirk, asks for it. This project's own source stays GPL-2.0-or-later.

| Part | Licence | Where from |
|---|---|---|
| Metal Gear Acid 2 Recomp | GPL-2.0-or-later (`LICENSE.txt`) | Source in `source`; based on <https://github.com/Tzeentchnet/MetalGearAcid2-Recomp> |
| psp-recomp, by Tzeentchnet | GPL-2.0-or-later (`LICENSE.txt`, `CREDITS.md`) | Source in `source`; <https://github.com/Tzeentchnet/psp-recomp> |
| Parts of PPSSPP, by Henrik Rydgård and others | GPL-2.0-or-later (`LICENSE.txt`) | Source in `source`, inside psp-recomp; <https://www.ppsspp.org> |
| libkirk, from PPSSPP; reads and writes saves | GPL-3.0-or-later (`GPL-3.0.txt`) | Source in `source`, inside psp-recomp |
| ATRAC3 decoder, from FFmpeg by way of PPSSPP; plays the music | LGPL-2.1-or-later (`LGPL-2.1.txt`) | Source in `source`, inside psp-recomp |
| xBRZ, by Zenju; one of the picture filters | GPL (`GPL-3.0.txt`) | Source in `source`, inside psp-recomp |
| SMAA; smooths edges | MIT (`SMAA.txt`) | Source in `source`, inside psp-recomp; <https://github.com/iryoku/smaa> |
| SDL 3 | zlib (`SDL3.txt`) | <https://libsdl.org> |
| Clang and LLD, from LLVM; used while installing | Apache-2.0 with LLVM exceptions (`LLVM.txt`), with code of others (`LLVM-PARTS.txt`) | <https://llvm.org> |
| Python; used while installing | PSF licence, with those of its libraries (`PYTHON.txt`) | <https://python.org> |

Button pictures, the pointer and the letters of the port's own menus are drawn by this project,
some of them with the fonts that are installed on your PC. No font and no picture of the game or
of the PSP comes with the program. `CREDITS.md` speaks of two fonts that belong to the psp-recomp
toolkit: they are not used by this game and are left out here.
