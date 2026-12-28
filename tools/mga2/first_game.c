/* Goodies for players of the first game. See first_game.h. */
#include "first_game.h"

#include <string.h>

#define FIRST_GAME "ULUS10006"
#define SAVE_SIZE 0x7884u
#define CARDS_AT 0x457cu            /* one byte for each card: how many the player has */
#define CARDS 0x100u
#define POINTS_AT 0x49dcu
#define POINTS 5400u                /* a hundredth of it is given: what a finished game gave */

uint32_t mga2_first_game_save(const char *game, uint8_t *data, uint32_t size) {
    if (strcmp(game, FIRST_GAME)) return 0;
    if (!data) return SAVE_SIZE;
    if (size < SAVE_SIZE) return 0;
    const uint32_t points = POINTS;
    memset(data, 0, SAVE_SIZE);
    memset(data + CARDS_AT, 1, CARDS);
    memcpy(data + POINTS_AT, &points, sizeof(points));
    return SAVE_SIZE;
}
