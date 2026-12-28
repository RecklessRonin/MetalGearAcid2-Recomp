# Mods

Mods go in the `mods` folder beside `mga2.exe`. All of this works on your own disc's
files, and the game's files are never changed.

## Card illustration mods

You can replace card illustrations with PNG files without modifying the ISO.
Generate templates from your own supported USA disc, specifying a **new**
`mods\cards` directory beside the installed `mga2.exe`:

```powershell
python tools\mga2\export_cards.py "C:\Games\Metal Gear Acid 2 (USA).iso" --out "C:\Games\MGA2\mods\cards"
```

The exporter verifies the ISO and creates `catalog.txt` and a `templates`
folder. It refuses to overwrite an existing card folder. To replace an
illustration:

1. Browse the PNGs in `mods\cards\templates` to find the image.
2. Copy it into `mods\cards`, keeping its filename, and edit that copy.
3. Restart the game. Remove the copy to restore the original illustration.

The PNG must have the template's dimensions or the same whole-number
multiple on both axes, up to 8x. For example, a 112x72 template accepts a
448x288 replacement. Transparent PNGs are supported, subject to the game's
normal transparency and color effects. The game keeps the original card
geometry and on-screen size. D3D12 and Vulkan retain the additional image
detail; use a higher internal resolution to see it. The software renderer
uses a native-resolution version. Decoded replacements are limited to
512 MiB in total; images that exceed the limit are reported and not loaded.

The exported entries include masks and other resources, not just unique
cards. Filenames identify resource entries rather than friendly card names.
This first version is limited to the card-illustration packs and tested scenes;
other UI artwork, portraits, and vector images are not replaced. Invalid PNGs,
unexpected filenames, and catalog errors are reported in the launch console.

## Texture packs

Scenery, characters, menus, cards and most other pictures can be replaced:

1. In the game press F1 and choose **Save the pictures as PNG files**. All 4,090
   go from your own disc to `mods\textures\originals` beside `mga2.exe`, in a
   folder for each model, stage or screen (about 40 MB, some seconds).
   `mga2.exe --extract-textures "D:\Folder"` does the same with `PSP_ISO` set to
   the disc image.
2. Make a folder for your pack in `mods\textures`, copy the pictures you want to
   change into it and edit the copies. They may be 2x, 3x or up to 8x the size,
   with no side over 2048. Folders inside folders are fine.
3. Rename them if you like, but keep the end of the name: an underscore and 16
   letters and digits, as in `Snake face_0123456789abcdef.png`.
4. Choose **Reload texture packs** in the same menu. There is no need to restart.

The game does not read `originals`. An underscore in front of a folder's name
switches that pack off. When two packs change the same picture, the first in
alphabetical order is used and the launch console names both.

The 16 characters stand for the picture's pixels and colors. A picture that the
game shows in changing colors, such as a fading glow, is only replaced where
its colors are those on the disc. Text is not included, nor are films and
pictures without a palette. To catch such cases, create the folder
`mods\textures\templates` and reload: pictures are then also written there the
first time they are drawn. A pack may take up to 2 GB of memory. The originals
are the game's own artwork: share only pictures you made.

## Replacing films

Put a better version of a film in `mods\films` beside `mga2.exe`, with the film's
own name: `mods\films\opening.mp4`. It is shown the next time that film plays.

- **Save the films as MP4 files** in the options menu writes all 149 from your own
  disc to `mods\films\originals`, without sound (about 600 MB, some seconds).
  Their names tell you what to call yours. `mga2.exe --extract-films "D:\Folder"`
  does the same with `PSP_ISO` set to the disc image. The files keep the exact
  pictures of the disc, ready for a program that enlarges video.
- The sound stays the game's, so a new film must run for the same time. It may
  have 24, 30 or 60 pictures a second; the game shows 30.
- H.264 in an `.mp4` of 1920x1088 or 1920x1080 is a good choice. Other kinds that
  Windows itself can play also work (`.m4v`, `.mov`, `.mkv`, `.avi`, `.wmv`).
- Films can also be in a folder of their own, such as `mods\films\My films`. An
  underscore in front of the folder's name switches it off.

The game's film shows whenever the new one has no picture: when Windows cannot
play it, when it ends early, or if the PC cannot keep up. This works with the
D3D12 renderer; Vulkan and software always show the game's own films.

## Saving the music

**Save the music as WAV files** in the options menu writes the music on your
own disc image to a `Music` folder beside `mga2.exe`, with loop points. It
needs about 1 GB. `mga2.exe --extract-music "D:\Folder"` does the same with
`PSP_ISO` set to the disc image. The music belongs to its owners: do not share
the files.
