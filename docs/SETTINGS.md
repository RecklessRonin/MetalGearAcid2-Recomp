# Settings

Most settings are in the options menu inside the game: press F1, or the right stick,
at any time. The rest are in the two windows that open before the game.

## In the game

Press F1, or the right stick, at any time. The first page has the volume, skipping a
cutscene and quitting; the rest is on pages of their own. The mouse wheel moves up and
down a page. Changes are saved at once; picture and texture sharpness apply from the
next start.

| Page | What is there |
|---|---|
| Graphics | Full screen, ultrawide, picture and texture sharpness, smooth edges, surfaces, outlines, cutscenes |
| On the screen during play | Status panel, alert meter, labels, camera dial, side buttons, moving and resizing the HUD |
| Controls | Which buttons are shown, the confirm and back swap, rumble |
| Easier to read | Smoother letters, clearer edges of letters and slower flashing |
| Saving, pausing and starting | Autosave, pausing in the background, skipping the logos, reels |
| Mods and files | Reloading texture packs; saving pictures, cutscenes and music from your disc |

**Reels** are the films that the title screen plays by itself after a minute. They are off,
so the menu and its music just carry on. The cutscenes of the story are not affected.

The game **pauses while another window is in use**, and goes on when you click it. Turn that
off to leave it running in the background.

**Move and resize the HUD** in the same menu shows an outline around each part
of the HUD, over the running game. Drag a part to move it and turn the wheel to
change its size, from half to double. With keys or a controller, the direction
buttons move, L and R change the size, Triangle goes to the next part and
Square puts it back. **Reset all** puts everything back. No part can leave the
screen, and the mouse still points at parts that were moved. The equipment
boxes at the top right and the text in speech boxes stay as they are.

Hold F2, or press the left stick in and hold it, to run the game faster, without sound. **F4 skips a scene**, or choose
**Skip this cutscene** in the options menu. The game still plays all of it, only as
fast as the PC can and without sound, so nothing in the story is missed. It
stops by itself as soon as there is something for you to do, such as a question,
a menu or your turn, and any button stops it sooner. F11 switches full screen. **Esc goes
back**, like the back button, and never closes the game by itself: at the title screen it
opens the options at **Quit the game**, which asks once more before it does.

**Letters: Smoother** draws the edges of the game's own text for the resolution you
play at. No letter moves or changes its size, so text still fits its box. It needs a
picture sharpness of 3 or more, because the game already draws text at twice the
PSP's size. The words and costs on the small cards in your hand are drawn from the large
card's, so they are as clear as those. The pixel letters of the menus are left as they were
designed.

## Graphics

The combined launcher offers **Automatic**, **D3D12 hardware**,
**Software reference**, and **Vulkan**. It starts on Automatic, which uses
Direct3D 12, or Vulkan where that cannot start, or Software where neither can.
If it was not the first, the game says so once on the title screen, and
`mga2-log.txt` says why. Your setting stays on Automatic, so a new driver puts
it right by itself.

If you choose one of the others and it cannot start, the game tells you why. You
can then start with Automatic this once, or open these settings. Software uses the
original outlines when **Sharper** is set, and SMAA is left out except with
Direct3D 12; neither setting is changed.

If the graphics driver stops or is updated while you play, the game says so and
closes. Saves are not touched.

Start at a moderate internal resolution such as 3x or 4x and lower it if
gameplay or audio slows down. For a higher-quality 4K path, if your GPU has
enough headroom:

1. Select **D3D12 hardware** or **Vulkan**.
2. Select **8x (3840x2176)** internal resolution.
3. Select **2x xBRZ** or **3x xBRZ** texture upscaling.
4. When using D3D12, select **Full resolution (best quality)** shading.
5. Optionally select **SMAA 1x High** for additional edge smoothing on D3D12.
6. Choose a **Character outlines** mode as described below.
7. Press **F11** in the game window for borderless desktop fullscreen.

The PSP display is 480:272, so 8x is 3840x2176 rather than exactly 3840x2160.
Presentation preserves that aspect ratio and adds a few black pixels on a UHD
display instead of stretching the image.

| Renderer | Internal GE resolution | Texture scaling | Post-process AA | Role |
|---|---|---|---|---|
| D3D12 | 1x-8x | 1x-5x xBRZ | Off / SMAA 1x High | Recommended high-resolution renderer |
| Vulkan | 1x-8x | 1x-5x xBRZ | None | Validated high-resolution hardware renderer |
| Software | Native PSP resolution | None | None | Pixel-exact reference baseline |

> [!NOTE]
> For smoother gameplay, use a lower internal resolution and texture-scaling
> factor than the 4K settings above, then increase them only when your system
> has enough performance headroom. Higher internal resolution sharpens geometry
> and can show more detail from your high-resolution card replacements. It
> cannot restore detail missing from the original low-resolution textures.

xBRZ scales decoded game textures before hardware upload. It does not scale
framebuffer/render-target textures; the separate internal-resolution setting
scales those resources in both hardware renderers. Higher factors can use
substantially more GPU memory. The D3D12 **Balanced** shading option uses
variable-rate shading on supported GPUs; **Full resolution** shades every
internal-resolution fragment and is the appropriate D3D12 setting for 4K
screenshots.

SMAA smooths the final image, but some character outlines can still look
blocky at high resolutions because the game generates them from framebuffer
feedback. xBRZ does not affect those framebuffer textures. The launcher
offers three **Character outlines** modes:

- **Original** (default) retains the existing rendering.
- **Sharper** keeps detected outlines and samples their feedback at the
  internal resolution. It requires D3D12 or Vulkan and has no visual effect
  at native 1x resolution or with Software.
- **Off** hides detected character outlines and also works with the software
  renderer.

These are targeted enhancements, not a guarantee that every outline in every
scene is detected. They have been tested in selected tutorial and Arena
scenes; see the
[outline investigation](FINDINGS.md#mga2-f-020---character-outline-pixelation).

## Skipping the start-up

Enable **Skip startup sequence (go directly to main menu)** in the launcher
to run the normal startup sequence at turbo speed and automatically press
START to reach the main menu. Opening logos may appear briefly. The option is
disabled by default and does not leave out any of the game's own preparation.

## The settings files

Settings are persisted in `graphics.ini` beside the executable. If you edit it or `input.ini`
by hand and a line can't be read, the game uses the usual setting for that line only, says so at
the title and names the line in `mga2-log.txt`. Your file stays as it is until you save settings
in the game. The equivalent
keys are `renderer`, `internal_resolution`, `texture_scale`, and
`d3d12_full_rate`; `anti_aliasing` accepts `off` or `smaa`, and
`skip_startup` accepts `off` or `on`. `outlines` accepts `original`, `sharper`,
or `off`. `volume` is 0 to 100 and `fullscreen`,
`hide_labels`, `hide_alert`, `hide_status`, `hide_dial`, `hide_buttons`,
`smooth_surfaces`, `smooth_video`, `smooth_text`, `ultrawide`, `autosave`,
`pause_unfocused`, `title_films`, `calm_flashing`, `dark_letters` and `remember_action` are `off` or `on`. `rumble` in `input.ini`
is 0 (off) to 3 (strong). Versions from before a setting was added cannot read a
file that has it.

`smooth_surfaces` (Direct3D 12) draws floors, walls and characters with every
pixel of the chosen resolution and textures. Without it, surfaces keep the PSP's
own detail and only their edges are sharp. `smooth_video` enlarges films without
square blocks (Direct3D 12) and smooths their colour (every renderer). Both start
off, which is the original look.
