# Playing on a Steam Deck

The Windows program runs on the Deck through Proton, Steam's way of running
Windows games. A Linux version is planned; see
[`LINUX_PORT.md`](LINUX_PORT.md).

**Nothing here has been tried on a real Deck yet.** "What was tested" below
says what was.

## Setting it up

1. Install the game on a Windows PC first. Installing on the Deck itself is planned.
2. Copy the whole folder that holds `mga2.exe` to the Deck, for example to
   `/home/deck/Games/MGA2`. Your saves are in `memstick` and come along.
   Leave out `graphics.ini` and `input.ini`, so that the Deck gets settings of
   its own.
3. Put your own USA disc image, as an `.iso` file, in the same folder.
4. In Desktop Mode, open Steam and choose **Games**, **Add a Non-Steam Game to
   My Library**, **Browse**, and pick `mga2.exe`. Choose the program itself, not
   `play.bat`.
5. Open the game's **Properties**, **Compatibility**, tick **Force the use of a
   specific Steam Play compatibility tool** and pick the newest Proton.
6. Go back to Gaming Mode and start it.

The first start on a Deck uses the full screen and draws at three times the
PSP's size. The picture is 1280 by 725, with thin bars above and below.

Do not share the folder: `mga2.exe` contains code translated from your disc.

## Controls

| On the Deck | In the game |
|---|---|
| Buttons, direction buttons, left stick | As on the PSP |
| Right stick, moved | Turns the view |
| Right stick, pressed in | Options menu |
| Left stick, held in | Runs the game faster, without sound |
| Options menu, **Quit the game**, chosen twice | Closes the game |

The back buttons do nothing until you give them a key in Steam's controller
settings. F1 is the options menu, F2 the faster speed and F3 finding cards.

Where the game asks for typing, it shows a keyboard of its own that works with
the controls. The Deck's keyboard (**Steam** and **X** together) should work there too.

To see the graphics and controller windows, put `--configure` in the game's
launch options in Steam. They are made for a mouse, so use the trackpad.

## If something goes wrong

The game writes `mga2-log.txt` beside `mga2.exe` each time it starts on a Deck.
If films are black, the log says that a film cannot be decoded. Try another
Proton version in that case.

## What was tested

With GE-Proton 11-19 on Ubuntu 24.04, on a virtual 1280 by 800 screen with the
Deck's marker set, a pretend Xbox 360 controller and a processor drawing the
picture:

- Starting `mga2.exe` by itself, with only an `.iso` beside it: full screen,
  no setup windows, first settings written.
- The Direct3D 12 renderer: logos, title, title menu, the options menu and the
  start of a new game.
- The controller: found, moves through the menus, and is named in the texts.
- Quitting from the options menu.
- The opening film. One film was decoded in full and matched Windows in every
  byte. Ubuntu's own `libva` was too old for this Proton, which made films
  black until that was worked around. Steam brings its own libraries, so a
  Deck should not need this.

Not tested:

- Sound through Proton: the tests ran without it.
- Playing a mission through Proton, saving there, and the faster speed.
- The Vulkan renderer through Proton.
- A real Deck: speed, battery, heat, its own buttons, trackpads, rumble and sleep.
- Steam itself: Gaming Mode, its overlay and its keyboard.
- Saving films as MP4 files. It uses a Windows video encoder that Proton may
  not have.
