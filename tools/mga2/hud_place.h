#ifndef MGA2_HUD_PLACE_H
#define MGA2_HUD_PLACE_H

#include "graphics_config.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Moving and resizing parts of the HUD. Only where the picture is drawn changes; the game's
 * own places for everything stay as they are. In the order of the settings. */
enum {
    PLACE_STATUS, PLACE_ALERT, PLACE_DIAL, PLACE_BUTTONS, PLACE_LABELS, PLACE_CARDS, PLACE_MENU,
    PLACE_COUNT = SR_GRAPHICS_PLACES
};

typedef struct {
    float left, top, right, bottom;
} HudBox;

/* Uses these places from now on. Call once per picture. */
void mga2_hud_place_step(const SrGraphicsPlace places[PLACE_COUNT]);
/* Brings a place back to where all of the part is on the screen. Says whether it changed. */
int mga2_hud_place_limit(int part, SrGraphicsPlace *place);
/* Where a part is with this place. `side` 1 is the right half of the buttons. Labels follow
 * their characters, so they have an example. */
HudBox mga2_hud_place_box(int part, int side, const SrGraphicsPlace *place);
/* Where something this layout has at `box` is seen. */
void mga2_hud_place_seen(uint32_t layout, float *left, float *top, float *right, float *bottom);

/* Calls `draw` when the graphics commands of this layout begin, to draw underneath all of it. That
 * is some pictures after the game made them; `note` was called then, and what it said is passed on
 * (16 bits). NULL stops that. */
void mga2_hud_place_under(uint32_t layout, uint32_t (*note)(void), void (*draw)(uint32_t note));

/* Hooks for the graphics commands: see SR_GE_MARKER. */
int mga2_hud_marker(uint32_t data, int moving);
void mga2_hud_point(float *x, float *y);

#ifdef __cplusplus
}
#endif

#endif
