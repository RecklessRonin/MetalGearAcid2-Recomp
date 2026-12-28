#ifndef MGA2_SAVE_WORDS_H
#define MGA2_SAVE_WORDS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The game's English messages about a Memory Stick, in words that fit a PC, and the icon that
 * says it is saving. The game's own text is looked at as it is drawn and is not changed on disc. */

/* What to draw instead of `text`, or NULL to leave it. `autosave`: whether that is on. */
const char *mga2_save_words(const char *text, int autosave, char *out, int size);

/* Show the icon for a moment. */
void mga2_save_icon_show(void);
/* Draws it when it is due, before a picture is shown. 0 when there is nothing to draw. */
int mga2_save_icon_step(void);

#ifdef __cplusplus
}
#endif

#endif
