#ifndef MGA2_CARD_LABELS_H
#define MGA2_CARD_LABELS_H

#ifdef __cplusplus
extern "C" {
#endif

/* What the two mouse buttons do with the card under the cursor, shown above it in place of the
 * game's arrows and its list of choices, for as long as the mouse is in use.
 *
 * The first runs once per picture and returns whether there is anything to draw. */
int mga2_card_labels_step(void);
void mga2_card_labels_draw(void);

#ifdef __cplusplus
}
#endif

#endif
