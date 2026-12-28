#ifndef MGA2_BUTTON_ICONS_H
#define MGA2_BUTTON_ICONS_H

#include <stddef.h>
#include <stdint.h>

/* Shows the player's own buttons where the game shows the PSP's.
 *
 * The game draws them in three ways, and each is changed where it is shared:
 *  - small pictures (the move pad, the prompts in the corner): known by their contents, and
 *    replaced as a texture, which every renderer already does for cards;
 *  - four letters of its two text fonts: redrawn in the font;
 *    ("times" and the squares of an attack area are the same letters: they keep their shapes);
 *  - words such as "SELECT button": rewritten in the text, never longer than before.
 * All the pictures are drawn here, from shapes and the PC's own letters. Nothing here changes
 * what a button does. */

#define ICON_SIZE 96
#define ICON_SPOTS 2

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int x, y, width, height;
    const uint8_t *mask;            /* ICON_SIZE x ICON_SIZE, 255 = drawn */
} IconSpot;

typedef struct {
    int spots, solid;               /* solid: 0 white on clear, 1 white on black, 2 black on clear,
                                     * 3 grey on black, 4 red on black */
    IconSpot spot[ICON_SPOTS];
} IconPicture;

/* A 256-colour one of 32 by 32 is asked for as 64 by 32, for as many bytes.
 * What to draw over this 16-colour picture of the game's, or 0 to leave it alone. The answer
 * is the same pointer for as long as the player's buttons stay the same. */
const IconPicture *mga2_icon_picture(const uint8_t *indices, int width, int height);

/* Once per picture shown: keeps the game's letters and words up to date. */
void mga2_button_icons_step(void);

/* For tests: the words of one line with the player's buttons in them. 0 if nothing changes. */
int mga2_button_words(const char *line, size_t length, char *out);
/* For tests: gives symbols that are not buttons their own letters. How many there were. */
int mga2_button_plain_symbols(uint8_t *text, size_t size);
/* What a button's picture shows, as text: "Enter", "A", "Left click", or "" for the PSP's. */
const char *mga2_button_icon_name(int action);
const uint8_t *mga2_button_icon_mask(int device, int value, int style);

#ifdef __cplusplus
}
#endif

#endif
