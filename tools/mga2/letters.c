/* Letters in the manner of the game's. See letters.h. */
#include "letters.h"

#include "ui.h"

#include <stddef.h>

#define LETTER_HEIGHT 7
#define SPACE 4

/* Made for this: a bit for each dot. */
typedef struct {
    char letter;
    uint8_t width, rows[LETTER_HEIGHT];
} Letter;
static const Letter s_letters[] = {
    {'A', 6, {077, 063, 063, 077, 063, 063, 063}}, {'B', 6, {076, 063, 063, 076, 063, 063, 076}},
    {'C', 6, {077, 063, 060, 060, 060, 063, 077}}, {'D', 6, {076, 063, 063, 063, 063, 063, 076}},
    {'E', 6, {077, 060, 060, 077, 060, 060, 077}}, {'F', 6, {077, 060, 060, 077, 060, 060, 060}},
    {'G', 6, {077, 060, 060, 067, 063, 063, 077}}, {'H', 6, {063, 063, 063, 077, 063, 063, 063}},
    {'I', 4, {017, 006, 006, 006, 006, 006, 017}}, {'J', 6, {003, 003, 003, 003, 063, 063, 077}},
    {'K', 6, {063, 063, 066, 074, 066, 063, 063}}, {'L', 6, {060, 060, 060, 060, 060, 060, 077}},
    {'M', 7, {0x63, 0x77, 0x7f, 0x6b, 0x63, 0x63, 0x63}},
    {'N', 6, {063, 073, 077, 067, 063, 063, 063}}, {'O', 6, {077, 063, 063, 063, 063, 063, 077}},
    {'P', 6, {077, 063, 063, 077, 060, 060, 060}}, {'Q', 6, {077, 063, 063, 063, 067, 066, 075}},
    {'R', 6, {077, 063, 063, 076, 066, 063, 063}}, {'S', 6, {077, 060, 060, 077, 003, 003, 077}},
    {'T', 6, {077, 014, 014, 014, 014, 014, 014}}, {'U', 6, {063, 063, 063, 063, 063, 063, 077}},
    {'V', 6, {063, 063, 063, 063, 063, 036, 014}},
    {'W', 7, {0x63, 0x63, 0x63, 0x6b, 0x7f, 0x77, 0x63}},
    {'X', 6, {063, 063, 036, 014, 036, 063, 063}}, {'Y', 6, {063, 063, 063, 077, 014, 014, 014}},
    {'Z', 6, {077, 003, 006, 014, 030, 060, 077}}, {'0', 6, {077, 063, 063, 063, 063, 063, 077}},
    {'1', 4, {006, 016, 006, 006, 006, 006, 017}}, {'2', 6, {077, 003, 003, 077, 060, 060, 077}},
    {'3', 6, {077, 003, 003, 037, 003, 003, 077}}, {'4', 6, {063, 063, 063, 077, 003, 003, 003}},
    {'5', 6, {077, 060, 060, 077, 003, 003, 077}}, {'6', 6, {077, 060, 060, 077, 063, 063, 077}},
    {'7', 6, {077, 003, 003, 006, 014, 014, 014}}, {'8', 6, {077, 063, 063, 077, 063, 063, 077}},
    {'9', 6, {077, 063, 063, 077, 003, 003, 077}}, {'.', 2, {0, 0, 0, 0, 0, 003, 003}},
    {'-', 4, {0, 0, 0, 017, 0, 0, 0}},             {'_', 6, {0, 0, 0, 0, 0, 0, 077}},
    {':', 2, {0, 003, 003, 0, 003, 003, 0}},       {'/', 5, {003, 003, 006, 004, 014, 030, 030}},
};

static const Letter *letter_of(char c) {
    for (size_t i = 0; i < sizeof(s_letters) / sizeof(s_letters[0]); i++)
        if (s_letters[i].letter == c) return &s_letters[i];
    return NULL;
}

int mga2_letters_known(const char *text) {
    for (; *text; text++)
        if (*text != ' ' && !letter_of(*text)) return 0;
    return 1;
}

float mga2_letters_width(float scale, const char *text) {
    int width = 0;
    for (; *text; text++) {
        const Letter *letter = letter_of(*text);
        width += letter ? letter->width + 1 : SPACE;
    }
    return width ? (float)(width - 1) * scale : 0;
}

void mga2_letters_draw_edge(float x, float y, float scale, float edge, uint32_t colour,
                            const char *text) {
    for (; *text; text++) {
        const Letter *letter = letter_of(*text);
        if (!letter) {
            x += SPACE * scale;
            continue;
        }
        for (int row = 0; row < LETTER_HEIGHT; row++) {
            for (int from = 0, to; from < letter->width; from = to + 1) {
                for (to = from; to < letter->width &&
                                letter->rows[row] >> (letter->width - 1 - to) & 1; to++) {}
                if (to > from)
                    ui_box(x + (float)from * scale - edge, y + (float)row * scale - edge,
                           x + (float)to * scale + edge, y + (float)(row + 1) * scale + edge,
                           colour);
            }
        }
        x += (float)(letter->width + 1) * scale;
    }
}

void mga2_letters_draw(float x, float y, float scale, uint32_t colour, const char *text) {
    mga2_letters_draw_edge(x, y, scale, 0, colour, text);
}
