#ifndef MGA2_SMOOTH_TEXT_H
#define MGA2_SMOOTH_TEXT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { TEXT_NONE, TEXT_LARGE, TEXT_SMALL } TextFont;

/* How many times to enlarge text for a picture this many times the PSP's size: 0 when that shows
 * nothing new, because the game already draws text at twice the PSP's size. */
uint32_t mga2_text_scale_for(uint32_t resolution);
/* What is in use now: 0 for the game's own pictures. */
void mga2_text_set_scale(uint32_t scale);
uint32_t mga2_text_scale(void);

typedef enum {
    EDGE_GAME,                  /* the grey edge that the game's shades make */
    EDGE_DARK                   /* full color up to the edge, and a thin dark line round light letters */
} TextEdge;
void mga2_text_set_edge(TextEdge edge);
TextEdge mga2_text_edge(void);

/* The part of a picture that has text. The rest is whatever was in memory before. */
typedef struct { uint32_t across, down; } TextPart;

/* Whether the game keeps a picture of its own text at this address, and in which letters. */
TextFont mga2_text_picture(uint32_t address, uint32_t width, uint32_t height, TextPart *part);

/* Enlarges such a picture with round, clean edges. Nothing moves: every letter stays exactly
 * where the game put it. Outside the part with text it is clear. 0 if it cannot, and then `to` is
 * unchanged. */
int mga2_text_enlarge(TextFont font, TextEdge edge, const uint32_t *from, uint32_t width,
                      uint32_t height, TextPart part, uint32_t scale, uint32_t *to);

#ifdef __cplusplus
}
#endif

#endif
