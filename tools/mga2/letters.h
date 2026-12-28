#ifndef MGA2_LETTERS_H
#define MGA2_LETTERS_H

#include <stdint.h>

/* Capital letters, digits and a few signs in the manner of the game's small ones, 7 high at a
 * scale of 1. Drawn with ui_box, so they stay sharp at any size. */
int mga2_letters_known(const char *text);       /* whether every character can be drawn */
float mga2_letters_width(float scale, const char *text);
void mga2_letters_draw(float x, float y, float scale, uint32_t colour, const char *text);
void mga2_letters_draw_edge(float x, float y, float scale, float edge, uint32_t colour,
                            const char *text);

#endif
