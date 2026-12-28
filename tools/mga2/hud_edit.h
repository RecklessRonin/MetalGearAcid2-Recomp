#ifndef MGA2_HUD_EDIT_H
#define MGA2_HUD_EDIT_H

#include "graphics_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The screen where parts of the HUD are moved and resized, over the running game. */
void mga2_hud_edit_open(const SrGraphicsPlace places[SR_GRAPHICS_PLACES]);
/* While it is open, the places to use, and once more with `done` set when it has closed. NULL
 * when there is nothing to do. */
const SrGraphicsPlace *mga2_hud_edit_places(int *done);

#ifdef __cplusplus
}
#endif

#endif
