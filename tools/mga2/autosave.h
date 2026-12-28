#ifndef MGA2_AUTOSAVE_H
#define MGA2_AUTOSAVE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Keeps the game in a slot of its own, "Autosave", whenever the player reaches the menu between
 * missions with something new to keep. Nothing else is ever written: the game's ten slots are
 * the player's. Call once per frame. */
void mga2_autosave_step(void);
/* A save of any kind could not be written: say so for a while. */
void mga2_save_failed(void);
/* What was just loaded from, or saved to, a slot: there is no need to keep that again. */
void mga2_autosave_known(const void *data, uint32_t size);

#ifdef __cplusplus
}
#endif

#endif
