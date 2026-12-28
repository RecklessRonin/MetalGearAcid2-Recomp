# Changelog

All notable user-visible changes are documented here.

## [0.2.0-beta]

### Added

- QUIT GAME at the end of the title menu. It asks first.
- SAVE in the SYSTEM menu works during the training. Before, the first save came
  only after it.
- "Did you play the first Metal Gear Acid?" at a new game, with a card and points
  for a yes. It replaces looking for that game's save data.
- The game waits while another window is in use. An option switches it off.
- Dark edges for the game's letters in place of grey ones, slower flashing, and
  the title's own films, as options.
- Clear messages when something cannot be saved or the game has to stop, and a
  log, `mga2-log.txt`, beside the program.
- Skipping scenes with F4 or from the options menu.
- Smoother letters for the game's own text, as an option for sharper pictures.
  They include the words and costs on the small cards in your hand.
- Passwords are typed on a keyboard drawn in the game, with keys, a controller or
  the pointer. It replaces a Windows text box.
- The lesson about the deck editor, the first time in the menu between missions, can
  be skipped. The game asks first.
- The wheel shows the card under the pointer large in the deck editor and the shop, and
  puts it back. In a turn it always zooms the view, also while cards are up.
- An icon while the autosave is written.
- Two small lines on the title screen, under the game's own copyright line, for
  this project and its address.
- An install assistant that builds the game from the player's own disc without any
  developer tools (`docs/INSTALL_ASSISTANT.md`).
- An autosave between missions, in a slot of its own, with an option to switch it off.
- Pointing goes straight to any place on the mission map, and to a place's extra missions.
- Pointing with the mouse at menus, cards, squares, targets, on-screen buttons
  and text choices, with a pointer that hides when idle.
- One click plays a card: left uses or equips it, right moves with it. Both are
  shown above the card while the mouse is in use.
- On the map with a mouse: walking without a stop between squares, a mark on the
  square a click goes to, right click to crawl there, a click on a wall to lean and
  again to knock, a click on an enemy beside Snake to hit them, and right click on
  Snake to turn on the spot. Dragging with
  the right button turns and tilts the view and the wheel zooms.
- WASD moves and turns Snake on the map, and C crawls.
- A click on a cover crawls under it.
- A line at the top that says what the mouse and keys do, in place of the yellow
  buttons at the sides, which are for controllers now.
- A mouse pointer in the game's own colours, that grows with the window.
- Turning the view in play to any angle by dragging or with the right stick.
- On-screen button pictures that follow the device in use and its bindings.
- Text on screen, tutorial speech and the title's "PRESS START BUTTON" change
  with the device too.
- Rebinding for the keyboard, mouse and controller with clash warnings and
  defaults, hot-plugging, and a confirm and back swap.
- An options menu over the game (F1 or the right stick pressed in).
- Settings that hide the labels beside characters, the alert meter, the status
  panel, the camera dial and the buttons at the sides.
- Moving and resizing the status panel, alert meter, camera dial, side buttons,
  labels, cards and turn menu, over the running game.
- Controller rumble for hits, falls and the start of an alert, with three
  strengths and off.
- Smoother surfaces and smoother films, as options. The original look is the
  default.
- Pointing in the equipment view, when discarding or choosing an area, in the
  map view and in a card's details.
- More of the scene on screens wider than 16:9, up to 32:9, with the game's menus,
  panels and films in their own shape. An option switches it off.
- Texture packs: PNG files in `mods\textures` replace scenery, characters, cards
  and menu pictures. The originals can be saved from the player's own disc with
  readable names, packs can have their own folders, and changes are picked up
  without a restart.
- Films can be replaced by better versions in `mods\films`, in step with the
  game's sound. The originals can be saved as MP4 files.
- Native code for 62 of the game's 71 different stage programs, instead of 8.
- Finding cards in the deck editor (F3): by name, first letter, type, cost, set
  and copies, with five orders. The game still decides what a deck may hold.
- Hold F2, or press the left stick in, to speed the game up.
- "Quit the game" in the options menu, for playing without a keyboard.
- Starting `mga2.exe` on its own: it finds the disc image and the saves beside
  it, so Steam and Proton can start it.
- Steam Deck defaults: straight into the game, full screen, at three times the
  PSP's resolution. Not yet tried on a Deck.
- Saving the music from the player's own disc image as WAV files.
- A list of ten save slots that asks before replacing or deleting.
- Crash reports, kept on the player's PC.

- The game starts on more PCs. Automatic goes from Direct3D 12 to Vulkan and then to
  Software, and the title screen says when it had to. A renderer you chose that cannot
  start is explained, with a way to go on.
- A message when the graphics driver stops or is updated during play.

### Changed

- Automatic is the renderer for a first start. Saved settings stay as they are.
- Esc goes back or cancels and no longer closes the game. At the title screen it
  offers to quit.
- The options menu has pages, and the mouse wheel scrolls it.
- The title's films no longer start by themselves; an option brings them back.
  The company logos are shown once, and a click passes them.
- What needs the PSP's Solid Eye viewer is left out of the menus, and the red page
  "SOLID OFF!" no longer comes before the logos. The theatre is left out as well: it
  held only films for that viewer.
- Smoother letters are on by default.
- Mouse defaults: left click confirms, right click goes back, middle click is
  Triangle, the side buttons are L and R, and the wheel is off. Saved bindings
  that still match the old defaults are updated once; customized ones are kept.
- Enter, Circle or a click also starts from "Press Start".
- QUIT GAME takes the place of MGS3 SUBSISTENCE LINK, which needs a PlayStation 2
  and only exchanged photos.
- Pointing in menus and at cards goes straight there, without lighting up all
  that lies between.
- A quick second right click no longer closes the turn menu it has just opened.
- The highlight on the main menu goes round from the last row to the first and
  back.
- The game's English messages no longer speak of a Memory Stick, but of save data
  and the save folder.

### Fixed

- A PC without Vulkan can start the game. Before, Windows refused to, whichever
  renderer was chosen.
- The software renderer starts with Sharper outlines set, and draws the original ones.
- With Vulkan or Software, a graphics driver that stopped left a frozen picture.
- A mistake in `graphics.ini` or `input.ini` stopped the game without a word. Now only that
  line is passed over, and the title screen says so.
- F11 also works in the plain window that Software uses on a PC without Vulkan.
- The opening of the Research Block no longer stops the game. One picture of it needs
  more than the renderer allowed.
- Wide views with many curved surfaces, as in the opening of the Research Block, are
  drawn about twice as fast.
- Leaving a film could stop the game for good on a black screen.
- A click, Circle and START leave the title's film as Cross does.
- The picture no longer flickers black behind a menu drawn over the game.
- A comment, such as the one at END in the turn menu, no longer blinks when the player
  changes between the mouse and the keys, and no piece of the choice above a card
  stays behind the turn menu.
- Thin lines across the menus, and a faint dashed one along the bottom of text boxes,
  at higher resolutions.
- The game fills the window at sizes that are not a whole multiple of the PSP's.
- Settings, saves and reports are always beside the program, however it is started.
- Films keep their speed at high internal resolutions, also those of cards used in a
  mission.
- The map no longer stutters as it comes back after a card's film, at high internal
  resolutions.
- START no longer presses itself every four seconds when no controller is
  connected. The game now waits at "Press Start" and plays its opening film.
- "x4", "3x3" and attack areas in card texts are no longer shown as buttons.
- The equipment boxes at the top right are blue, not black.
- Delete Data works.
- Stopping a film in the theatre no longer closes the game.
- Looped music no longer stops when it reaches the end of the track.
- Startup logos no longer show a line of stray pixels along the bottom and
  right edges.
- The title demo no longer freezes for many seconds before it starts.
- After an audio dropout, more music is queued so later delays are shorter or
  silent.

## [0.1.1] - 2026-11-27

### Changed

- Startup remembers a verified ISO, so later starts no longer read the whole
  disc image; replacing or modifying it, or `SR_ISO_VERIFY=full`, checks it
  again.

## [0.1.0] - 2026-11-27

### Added

- Source-only build and installation flow for the verified USA v1.00 disc.
- D3D12, Vulkan, and software rendering in one launcher-driven executable.
- 1x-8x internal rendering and optional xBRZ texture scaling.
- Optional D3D12 SMAA 1x High post-process anti-aliasing.
- Optional startup shortcut that completes memory-stick/title initialization
  and transitions directly to the main menu.
- Drag-and-drop installer input for supported ISO files and single-ISO ZIP
  archives.
- Controller configuration, secure savedata loading/import, audio, media HLE,
  fullscreen presentation, and deterministic benchmark tooling.
- Public source checks that require no copyrighted game data.
- RecompLauncher support: `recomplauncher.json`, windowless `play.bat
  --prepare` and `--play` modes, `mga2.exe --play` to start without the setup
  windows, and a tag-triggered workflow that drafts the source release zip.
- CSO and CHD disc images, converted once to an ISO during installation.
- Full screen at startup in RecompLauncher's Big Picture mode, with a Window
  setting to choose, and controller-window button names for Xbox or
  PlayStation controllers; either spelling is accepted.

### Changed

- Installation now runs a consolidated prerequisite preflight and reports all
  detected blockers before ISO extraction or build work begins.
- Benchmark cases isolate memory sticks, record effective settings and input
  identities, and distinguish diagnostic runs from fixed-profile results.
- Visual comparisons require a locally attested reference for scene-validation
  claims and surface Vulkan validation-layer errors.
- Generation verifies input hashes and toolkit identity, stages split sources,
  and publishes an explicit source manifest. Unsupported toolkits require a
  development override; the unsupported single-file mode was removed.
- Source checks run on Windows and Linux and inspect reachable Git history for
  common protected or generated files.

### Known limitations

- This is not a full-game compatibility release.
- Secure save creation/reload, complete media coverage, full playthroughs, and
  long soak runs remain unvalidated.
- Some later scenes remain below the fixed-quality 60 FPS performance target.
- Builds require a user-supplied, SHA-1-verified ULUS-10077 v1.00 ISO and the
  clean `psp-recomp` revision pinned in `config/mga2.toml`.
- The installer requires an ASCII-only absolute ISO or ZIP source path; Unicode
  path support is not yet validated end-to-end.
- Historical gameplay, benchmark, and visual results have not been rerun with
  the stricter release-preparation checks.

Versions 0.1.0 and 0.1.1 are releases of the original project, by Tzeentchnet.

[0.1.1]: https://github.com/Tzeentchnet/MetalGearAcid2-Recomp/releases/tag/v0.1.1
[0.1.0]: https://github.com/Tzeentchnet/MetalGearAcid2-Recomp/releases/tag/v0.1.0
