/* The words on small cards: each has its place in the pack, stays in its picture and its size,
 * and letters beside each other stay apart. */
#include "card_words.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

static void check(const char *what, long got, long expected) {
    if (got == expected) return;
    fprintf(stderr, "FAIL: %s: got %ld, expected %ld\n", what, got, expected);
    failures++;
}

static uint32_t large[352 * 96], to[64 * 176 * 64 + 1];

/* A white bar with the black line that the large words have. */
static void bar(uint32_t width, uint32_t left, uint32_t top, uint32_t right, uint32_t bottom) {
    for (uint32_t y = top - 1; y <= bottom; y++)
        for (uint32_t x = left - 1; x <= right; x++) {
            int inner = x >= left && x < right && y >= top && y < bottom;
            if (inner || !large[y * width + x])
                large[y * width + x] = inner ? 0xffffffffu : 0xff000000u;
        }
}

static void test_table(void) {
    static const uint64_t words[] = {
        UINT64_C(0x45aab7dcfa931047), UINT64_C(0x014d59733dc886af), UINT64_C(0xc07e136076e72f8d),
        UINT64_C(0xb0925e64f3f84f78), UINT64_C(0x2f2b8b1b47f20cb4), UINT64_C(0x4ecce9efbbdaf3e9),
        UINT64_C(0x0199867960450af9)};
    check("another picture", mga2_card_word(1) != NULL, 0);
    for (int i = 0; i < 7; i++) {
        const CardWord *word = mga2_card_word(words[i]);
        check("known", word != NULL, 1);
        if (!word) continue;
        check("elsewhere in the pack", word->apart != 0 && word->large != word->small, 1);
        check("looked for", mga2_card_word_size(word->width, word->height == 176 ? 256 : 16), 1);
    }
    check("other sizes are not", mga2_card_word_size(64, 64) || mga2_card_word_size(128, 16) ||
                                 mga2_card_word_size(16, 16), 0);
}

static void test_draw(void) {
    const CardWord *word = mga2_card_word(UINT64_C(0x45aab7dcfa931047));
    /* two bars of 3 dots, 2 apart: under 10 dots high as the letters are */
    memset(large, 0, sizeof(large));
    bar(96, 7, 6, 10, 15);
    bar(96, 12, 6, 15, 15);
    for (uint32_t scale = 4; scale <= 8; scale += 2) {
        uint32_t across = 64 * scale, middle = 6 * scale + scale / 2;
        long spilt = 0, colored = 0;
        memset(to, 0xa5, sizeof(to));
        check("drawn", mga2_card_word_draw(word, large, scale, to), 1);
        for (uint32_t y = 0; y < 16 * scale; y++)
            for (uint32_t x = 0; x < across; x++) {
                uint32_t dot = to[y * across + x];
                if ((dot & 255u) != (dot >> 8 & 255u) || (dot & 255u) != (dot >> 16 & 255u)) colored++;
                /* the bars are 8 by 9 dots, so 4.8 by 5.4 here, and the line 1.1 */
                if (dot >> 24 && (x < 3 * scale || x > 12 * scale || y < 2 * scale || y > 12 * scale))
                    spilt++;
            }
        check("only white and black", colored, 0);
        check("no larger than it was", spilt, 0);
        check("nothing past the end", to[across * 16 * scale], (int32_t)0xa5a5a5a5);
        /* across the middle: white, black, white, each solid somewhere */
        int turns = 0, last = 0;
        for (uint32_t x = 0; x < across; x++) {
            uint32_t dot = to[middle * across + x];
            int now = dot >> 24 < 255 ? last : (dot & 255u) > 230 ? 1 : (dot & 255u) < 25 ? 2 : last;
            if (now != last) turns++;
            last = now;
        }
        check("letters stay apart, with a line around them", turns, 5);
    }
    check("too large", mga2_card_word_draw(word, large, 9, to), 0);

    /* the numbers are exactly half as large, each in its own part */
    word = mga2_card_word(UINT64_C(0x0199867960450af9));
    memset(large, 0, sizeof(large));
    bar(32, 8, 36, 24, 60);
    bar(32, 8, 324, 24, 348);
    check("drawn", mga2_card_word_draw(word, large, 8, to), 1);
    check("the first", (to[24 * 8 * 128 + 64] & 255u) == 255 && !to[33 * 8 * 128 + 64], 1);
    check("the last", (to[168 * 8 * 128 + 64] & 255u) == 255 && !to[159 * 8 * 128 + 64], 1);
    check("to the dot", (to[24 * 8 * 128 + 4 * 8 + 1] & 255u) > 200 &&
                        (to[24 * 8 * 128 + 4 * 8 - 2] & 255u) < 55, 1);
}

int main(void) {
    test_table();
    test_draw();
    if (failures) return 1;
    puts("card words: ok");
    return 0;
}
