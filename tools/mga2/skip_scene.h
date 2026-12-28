#ifndef MGA2_SKIP_SCENE_H
#define MGA2_SKIP_SCENE_H

#include <stdint.h>

/* Skipping a scene. Nothing is jumped over: the game plays the scene as fast as the PC can, with
 * hardly any pictures and no sound, and Circle is pressed for each page of speech. So whatever
 * the scene sets, gives or starts happens as usual. It ends when the player has something to do. */

/* Start, or stop if one is being skipped. */
void mga2_skip_ask(void);
int mga2_skip_on(void);
/* Once per poll, with what the player presses. Returns what the game gets. */
uint32_t mga2_skip_buttons(uint32_t buttons);
/* Once per picture: the message in the corner. */
void mga2_skip_step(void);

#endif
