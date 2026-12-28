#ifndef MGA2_TEXT_ENTRY_H
#define MGA2_TEXT_ENTRY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The screen for typing, where a PSP shows its own keyboard: the game's Password entry. It is
 * drawn in the game's picture and worked with a keyboard, a controller or the pointer. */

/* What may be typed, as the game asks for it (0 is anything). */
#define TEXT_DIGITS 0x1u
#define TEXT_SYMBOLS 0x2u
#define TEXT_LOWER 0x4u
#define TEXT_UPPER 0x8u

enum { TEXT_TYPING, TEXT_DONE, TEXT_CANCELLED };

/* Ask for up to `limit` characters. Call it again until it is no longer TEXT_TYPING; `out`
 * is then filled if it is TEXT_DONE. Characters are ASCII. */
int mga2_text_entry(const char *prompt, const char *initial, uint32_t kinds, int limit,
                    char *out);

#ifdef __cplusplus
}
#endif

#endif
