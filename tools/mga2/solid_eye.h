#ifndef MGA2_SOLID_EYE_H
#define MGA2_SOLID_EYE_H

#include <stdint.h>

/* The PSP game came with a folding viewer, the Solid Eye, for pictures in 3D. It cannot work with
 * a monitor. 1 brings back its two entries, "SWITCH SOLID MODE ON/OFF" in a turn's SYSTEM menu
 * and the SOLID EYE THEATER between missions, and the page "SOLID OFF!" at the start. */
#define SOLID_EYE_SHOW 0

#define SOLID_EYE_ROW 1u            /* of the SYSTEM menu */

/* The rows of the SYSTEM menu while it is the player's turn, 16 bytes each, or 0. */
uint32_t mga2_system_rows(void);
/* Once per poll. */
void mga2_solid_eye_step(void);
/* The entries the menu between missions leaves out, a bit for each, and the theatre with them. */
uint32_t mga2_solid_eye_places(uint32_t places);

/* 1 while the game shows a page about the viewer. It goes by unseen, as fast as it can, unless it
 * waits for a button. Call once per picture. */
int mga2_solid_eye_page(void);

#endif
