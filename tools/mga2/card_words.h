#ifndef MGA2_CARD_WORDS_H
#define MGA2_CARD_WORDS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The words Use, Move, Equip and so on in the corner of a small card, and the numbers of its
 * cost, are pictures with letters five dots high. The same words for the large card are in the
 * same pack, at nearly twice the size, and the small ones are drawn anew from those. */
typedef struct {
    uint64_t small, large;          /* the hashes of both, as texture packs name them */
    int32_t apart;                  /* the large one's place in the pack, from the small one's */
    uint32_t width, height;         /* of the small one */
    uint32_t large_width, large_height;
    float size;                     /* of the small letters, as a part of the large ones */
    float x, y, large_x, large_y;   /* the same corner of the first letter in both */
    float line;                     /* how wide the black line around the letters is */
} CardWord;

const CardWord *mga2_card_word(uint64_t hash);
/* Whether any of them is this large, to look no further at other pictures. */
int mga2_card_word_size(uint32_t width, uint32_t height);
/* Draws one at `scale` times its size into width*scale by height*scale. 0 without memory. */
int mga2_card_word_draw(const CardWord *word, const uint32_t *large, uint32_t scale, uint32_t *to);

#ifdef __cplusplus
}
#endif

#endif
