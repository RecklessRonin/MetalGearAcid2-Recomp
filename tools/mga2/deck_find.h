#ifndef MGA2_DECK_FIND_H
#define MGA2_DECK_FIND_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Finding cards in the deck editor: a search by name, filters and sorting for the lists of its
 * first four tabs. Only what the list shows is changed. Cards are still added and removed by
 * the game, with its own limits, so no deck can be made that the game would not allow. */

/* While the editor is open its update routine is called through this address. */
#define DECK_FIND_UPDATE 0x08800030u

/* Once a picture, before the menus are drawn. */
void mga2_deck_find_step(void);

/* A key pressed while the search is open, as sr_input_typed gives it. */
void mga2_deck_find_key(int key);

/* For tests: whether a card passes the filters, and the list they leave. */
typedef struct {
    char name[24];
    int letter, type, cost, set, copies, sort;     /* 0 is any */
} DeckFilter;
enum { COPIES_ANY, COPIES_IN_DECK, COPIES_NOT_IN_DECK, COPIES_CAN_ADD, COPIES_CHOICES };
enum { SORT_GAME, SORT_NAME, SORT_CHEAP, SORT_DEAR, SORT_OWNED, SORT_CHOICES };
int mga2_deck_find_list(uint32_t deck, int view, const DeckFilter *filter,
                        const int16_t *from, int count, int16_t *to);

#ifdef __cplusplus
}
#endif

#endif
