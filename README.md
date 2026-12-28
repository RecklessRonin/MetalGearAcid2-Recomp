# Metal Gear Acid 2 Recomp

Play the PSP game **Metal Gear Acid 2** as a Windows program: with a mouse, a
keyboard or a controller, in high resolution, with options, mods and an autosave.

The game's own code is translated into a native program on your PC, from your own
copy of the disc. This is not an emulator with the game inside, and no game files
come with it.

**Credit.** This is [RecklessRonin](https://github.com/RecklessRonin)'s fork of
[Metal Gear Acid 2 Recomp](https://github.com/Tzeentchnet/MetalGearAcid2-Recomp) by
[Tzeentchnet](https://github.com/Tzeentchnet), which did the work of bringing the
game to life as a native program. It is built on Tzeentchnet's
[psp-recomp](https://github.com/Tzeentchnet/psp-recomp) toolkit, which uses parts
of [PPSSPP](https://www.ppsspp.org). Without them there would be nothing here.

> [!IMPORTANT]
> **This is a beta, and nobody has played it through from start to end yet.** The first five
> missions have been played. The opening of every later story stage has been loaded, but
> those missions have not been played, so they may have faults. Save in more than one slot.

## What it adds

- **Mouse for everything.** Point at a card, a square, a target or a menu row and
  click. Drag to turn the view to any angle.
- **Controllers.** Xbox, PlayStation and Switch Pro controllers, with rebinding,
  rumble and the right button pictures on screen. They change as you switch device.
- **Sharp pictures.** Up to eight times the PSP's resolution, with Direct3D 12 or
  Vulkan, smoother edges, textures, films and letters. The original look is always
  there to go back to.
- **Ultrawide screens.** More of the scene at the sides, up to 32:9. Menus and films keep
  their shape.
- **A HUD you can arrange.** Move and resize its parts, or hide them.
- **An options menu inside the game**, opened with F1 or the right stick.
- **Less waiting.** Skip scenes without missing what they set up, speed the game up,
  skip the opening logos.
- **Autosave** between missions, in a slot of its own.
- **Deck search**, with filters and sorting.
- **Passwords typed in the game**, with keys, a controller or the mouse.
- **Mods.** Texture packs, card pictures and better versions of the films.
- **Your music.** Save the soundtrack from your own disc as WAV files.

Online battles do not work. [What is left to do](docs/ROADMAP.md) lists what is
planned.

## What you need

- Your own copy of the **USA** version (ULUS-10077, v1.00) as an ISO, ZIP, CSO or CHD
  file. Other versions do not work.
- Windows 10 or 11, 64-bit. The N editions of Windows also need Microsoft's free Media Feature Pack,
  an optional feature in Windows Settings.
- A graphics card that can do Direct3D 12 or Vulkan. Without one the game still runs, at
  the PSP's own resolution.
- 4 GB of free space while installing. Afterwards the game takes about 250 MB, and the disc
  image, which it reads while you play, 0.9 GB.

<details><summary>Check that your disc image is the right one</summary>

An ISO of the supported version is 917,307,392 bytes and has the SHA-1
`87cebe80a93c4231bdbab26ad630c6d8e2fddab5`. In PowerShell:

```powershell
Get-FileHash -Algorithm SHA1 "C:\Games\Metal Gear Acid 2 (USA).iso"
```

</details>

## Setting it up

| Download | For | State |
|---|---|---|
| `MetalGearAcid2-Setup.exe` | Windows | Ready |
| `MetalGearAcid2.msi` | Windows, if you prefer an MSI package | Ready |
| Linux version | Linux and Steam Deck | **Planned** |

1. Download one of them from [Releases](https://github.com/RecklessRonin/MetalGearAcid2-Recomp/releases).
2. Start it, and drop your disc image onto the window.
3. Choose a folder and press **Install**. The game is built from your disc on your own PC,
   which takes 5 to 30 minutes, depending on your processor. Nothing else has to be installed,
   and no game files are included.
4. Start **Metal Gear Acid 2** from the shortcut, or `mga2.exe` in the folder you chose.

To update, install the newer version over the old one. Your saves, settings and mods stay.

To remove the game, delete its folder and the shortcuts, or uninstall it in Windows' settings if
you used the MSI. Your saves are in the folder `memstick` inside it: keep that if you want them.

**Windows may say that the publisher is unknown.** Signing a program costs money and this
project is free. Choose **More info**, then **Run anyway**, if you trust the file. Each release
lists the SHA-256 of its files. If this shows the same one, yours is the file published here:

```powershell
Get-FileHash "$HOME\Downloads\MetalGearAcid2-Setup.exe"
```

You can also build it yourself: [docs/BUILDING.md](docs/BUILDING.md) goes through it step by
step.

## Controls

| | Mouse | Keyboard | Xbox controller |
|---|---|---|---|
| Choose, go on | Left click | Enter or Space | B |
| Back | Right click | Backspace or Esc | A |
| Use a card, move with a card | Left click, right click | Choose with up and down | Choose with up and down |
| Move a cursor | Point | Arrow keys | D-pad or left stick |
| Move and turn Snake on the map | Click a square | W A S D | D-pad |
| Crawl, stand up | Right click a square | C | X |
| Turn the view | Drag with the right button | Q and E | Right stick |
| Tilt, zoom | Drag with the right button, wheel | | |
| Options | | F1 | Press the right stick |
| Find cards, in the deck editor | Click the label | F3 | Y, while choosing a tab |
| Skip a scene | | F4 | From the options |
| Faster, while held | | F2 | Press the left stick in and hold |
| Full screen | | F11 | From the options |
| Close the game | | Esc at the title screen asks first | **Quit the game** in the options |

Everything except the F keys and Esc can be changed in the controller window that
opens before the game. The options menu can swap confirm and back, for those who
are used to A or Cross. [docs/CONTROLS.md](docs/CONTROLS.md) says what works on each
screen and how it was tested. Controllers have been tested by simulating them, not
yet with real ones in the hand.

## Options

Press F1 at any time. Changes are saved at once; the sharpness of the picture and of
textures changes at the next start. [docs/SETTINGS.md](docs/SETTINGS.md) explains
each one, with advice for slow and fast PCs.

**Saving.** The game saves by itself whenever you reach the menu between missions
with something new to keep. That autosave is at the top of the load list and never
takes one of your ten slots. It holds the latest game only, and progress inside a
mission is not saved. Your saves are in the `memstick` folder beside `mga2.exe`, in
the same form as on a PSP.

**Skipping.** A skipped scene is still played, only as fast as the PC can and without
sound, so the story misses nothing. It stops when there is something for you to do.

## Mods

Put mods in the `mods` folder beside `mga2.exe`:

- `mods\textures`: scenery, characters, cards and menus, as PNG files
- `mods\films`: better versions of the films
- `mods\cards`: single card pictures

The options menu can save the originals from your own disc for you to work on.
[docs/MODS.md](docs/MODS.md) says how. The originals belong to their owners: share
only pictures and films that you made.

## Steam Deck

The Windows program is meant to run on the Deck through Proton, Steam's way of running
Windows games. **It has not been tried on a real Deck yet.**
[docs/STEAM_DECK.md](docs/STEAM_DECK.md) has the steps and says what was tested.

## Quiver Launcher

Support for [Quiver Launcher](https://github.com/tgeorgiadis/quiver-launcher), a
launcher for games like this one, is **planned**. It has not been tried yet.

## If something goes wrong

- **It says the ISO is wrong.** It must be the USA version, see above. Keep it where
  it was when you set the game up. If you moved it, install again and choose it there:
  your saves stay.
- **It says that it cannot save here.** Windows protects some folders, such as Program Files.
  Install the game in another one, such as `C:\Games\MGA2`.
- **It is slow, or the sound breaks up.** Lower the picture sharpness first, then
  texture sharpness.
- **The picture is wrong.** Try the other renderer in the window that opens before
  the game.
- **It stopped.** Look in `Crash reports` beside `mga2.exe`. Nothing is sent
  anywhere. The dump holds pieces of the game's memory, so give it only to someone
  you trust.
- **A scene or a mission does not go on.** Please report it, with the mission, what
  you did last and the text of the crash report if there is one.

## For developers

- [Building and testing](docs/BUILDING.md)
- [How the game works, and how the features were made](docs/FINDINGS.md)
- [What has been validated](docs/STATUS.md)
- [Benchmarks](docs/BENCHMARKS.md)
- [What is left, by size](docs/ROADMAP.md)
- [Changes](CHANGELOG.md)

Nothing of the game may be committed: no disc data, translated game code, built
programs, saves or pictures of the game's art.

## License

The source is [GPL-2.0-or-later](LICENSE), as the PPSSPP parts of the runtime require. The
finished program as a whole is GPL-3.0-or-later, because one of those parts, libkirk, asks for
it. The licences of everything that comes with a download are in its `licenses` folder and in
[THIRD_PARTY.md](tools/mga2/player/THIRD_PARTY.md). Metal Gear Acid 2 and everything in it belong to their owners. This is a fan project and has no
connection with Konami.
