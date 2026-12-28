# Controls: what is supported and tested

"Real game" means seen working in the built game with pointer coordinates sent
to its window or input path. "Automatic tests" means only a unit test. No
physical controller has been tried: controllers are simulated.

## Mouse, by screen

| Screen | Pointing | Tested |
|---|---|---|
| Press Start | A click anywhere starts | Automatic tests; Circle in the real game |
| Opening film, after a wait at Press Start | A click leaves it | Automatic tests; right click in the real game |
| Title menu, difficulty, options | Yes | Real game |
| Yes and no questions | Yes | Real game |
| Cards from the first game, at a new game | Yes: a click goes on, then pick from the list, and right click for no | Real game |
| Conversations and tutorial text | A click goes on | Real game |
| Hand of cards | Yes: left click uses, right click moves | Real game |
| Equipment slots | Yes | Real game |
| Moving | Left click runs to a square, right click asks: run or crawl | Real game |
| Turning on the spot | Right click on Snake starts it, then a click that way or WASD; a click on Snake is done | Real game |
| Walls | A click leans on one, another knocks | Real game |
| Whoever stands beside Snake | A click turns to them and hits | Real game, with a guard put there by hand |
| The view | Right drag turns and tilts, the wheel zooms, whatever is up during a turn: the cards, a large card, a target, the turn menu | Real game |
| Targets and "OK?" | Yes | Real game, with three targets set up by hand |
| Turn menu, its submenu, guide | Yes | Real game |
| Menu between missions, deck editor, upgrades, options | Yes | Real game |
| Card shop: tabs, packs, single cards, selling | Yes | Real game; singles and more than one pack set up by hand |
| Saving, loading, deleting | Yes | Real game; "Yes, replace it": automatic tests |
| Map selection and a place's extra missions | Yes | Real game, with all 16 places opened and the extra missions put there by hand |
| Equipment view from the turn menu | Yes | Real game |
| Discarding cards | Yes | Real game |
| Choosing an area | Yes | Real game, with extra blocks set up by hand |
| Map view (Triangle or middle click) | A click looks there | Real game |
| A card's details | Yes, page arrows and back. Right click closes. In the deck editor and the shop, wheel up on a card opens them and wheel down closes | Real game; the wheel in the shop: automatic tests |
| Picking another card | Yes | Automatic tests; no card in the game asks for it |
| Password | Yes, the keys on screen | Real game |
| Moving and resizing the HUD | Drag, wheel and on-screen buttons | Real game |
| Cards, turn menu and side buttons after moving them | Yes | Real game |
| Online play | No | Not reached |

Pointing was tried in a window and in full screen at 2560x1440.

No screen here is scaled above 100%. Instead a running copy was sent the
messages Windows sends for a 150% and a 200% screen. The game handles scaling
itself (per-monitor v2) and works in real pixels, so pointing stayed right. Its
window keeps its size in pixels and so looks small on a scaled screen: enlarge
it or use full screen.

## Choices made

- The mouse drives the game's own cursor and buttons and never changes the
  state of play. What is written is the camera (angle, height and distance) and a
  menu's cursor.
- Pointing goes straight to a row or a card. The port puts the game's cursor next
  to it just before the game reads the press, so the game makes the last step
  itself, with its own sound, help text and scrolling, and lights up nothing on
  the way. This holds for every list, menu, card, slot, target, square and place on
  the map selection.
- Keys and controllers step as they always did.
- Pointing at a target or a square turns the view to it, so another may come to lie
  under a pointer that has not moved. That one is not chosen: the pointer has to move
  first. A second click goes ahead with what the first one chose, also when the view
  has moved it away.
- In the menu between missions the icon pointed at rolls into the middle in one go. A
  click on any icon opens it.
- Pointing never buys, sells or changes a number. A pack or a card in the shop is
  bought at once by the game, without a question, so only a click right on it buys, and
  a click made while something there still moves is dropped.
- In the hand, left click uses or equips a card and right click moves with it,
  on any card and in one click. What each does is shown above the card, in place
  of the game's arrows and list, while the mouse is in use. If the card cannot be
  moved with, a right click on it does nothing. Right click beside the cards
  opens the turn menu, as the back button does.
- The wheel does what the player bound it to, if anything, except on the map while
  moving. In a turn it always zooms the view, a step for each notch. Between missions
  it shows a card large and puts it back, once for each turn of it.
- A second right click within a third of a second does not open or close the turn
  menu again, a menu that opens under the pointer waits for the pointer to move,
  and a click has to begin and end on the same row.
- The pointer is the game's yellow and black, and grows with the window. Windows
  draws it, so it does not lag behind the hand as one in the picture would.
- On the map the port holds the direction of the next square while Snake still walks
  to this one, as a player would, so there is no stop between squares. What a walk
  costs and what the enemies see are the game's.
- Pointing never moves Snake: it only marks the square, wall or person that a click
  would act on.
- "Remember last action" in the right click's box: on, Snake goes on crawling or
  standing until told otherwise. Off, a left click always stands up and runs, and
  Snake gets up after crawling somewhere. Getting down or up costs no move.
- Tilting and zooming move the game's own height and distance for the map, within
  limits (20 to 84 degrees, 0.4 to 1.7 times as far). The game still goes higher
  where walls are in the way, so beside a tall wall a low view stays high. Both go
  back to the game's own outside a turn.
- On the map WASD is the D-pad, so holding a direction towards a wall leans on it. There it does
  not move the view as the analog stick does. Elsewhere it stays the analog stick. C crawls, as
  F did and still does.
- A click on a cover crawls under it, if that is not too far.
- Rumble goes only to the controller in use, while the game's window has the
  focus: strong when the player is hit, light when others are, longer for a fall
  and for the start of an alert. Off, Light, Medium (the default) or Strong.
- The yellow buttons at the sides and the camera dial are only for controllers. With
  a mouse or keyboard one line at the top says what the buttons do there.
- The confirm and back swap applies to the keyboard and controllers. The mouse
  always confirms with left and goes back with right.
- A right stick bound to a button no longer opens the options menu.
- The options menu does not pause the game underneath.
- Only English wording is handled when button names are replaced.
- When the device changes, text already on screen is drawn again with the new
  button. What people say keeps its place, also half way through the typing.
- The title says which key or button starts the game. With the mouse it says
  "CLICK TO START", as a click does.
- "The left button" and the like become keys with a keyboard or mouse, and stay
  buttons with a controller.
- In the map view a click moves the view there and does nothing else, as Circle
  does nothing there in the game.
- Parts of the HUD go from 50% to 200% and stay whole on the screen. The labels
  beside characters follow them, so only their size changes. The two halves of
  the side buttons mirror each other. A part's place is kept in `graphics.ini`
  as `place_status = 60 4 150`: across, down and size.
- F1, F2 and Esc are fixed keys. Esc is the back button. At the title screen it offers to
  quit; nowhere does it close the game by itself.
