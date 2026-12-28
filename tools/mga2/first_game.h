#ifndef MGA2_FIRST_GAME_H
#define MGA2_FIRST_GAME_H

#include <stdint.h>

/* A new game offers a card and some points to those who have a save of the first Metal Gear Acid.
 * Here the player is simply asked (save_words.c), and the game is handed what it reads from such a
 * save: how many there are of each card, and the points. Its own code does the rest. */

/* Fills in the save of the first game and returns its size. 0 for another game's. `data` may be
 * NULL, to ask only. */
uint32_t mga2_first_game_save(const char *game, uint8_t *data, uint32_t size);

#endif
