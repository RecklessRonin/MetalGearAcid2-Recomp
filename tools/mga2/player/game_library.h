#ifndef MGA2_GAME_LIBRARY_H
#define MGA2_GAME_LIBRARY_H

/* In the build for players, the game's own code is not in mga2.exe. The install assistant
 * builds it on the player's PC, from their disc, as mga2_game.dll. */
#define MGA2_GAME_LIBRARY "mga2_game.dll"

/* Load the library from the program's folder. Returns 0 and fills in the reason if it is
 * missing or was built for another version. */
int mga2_game_library_load(char *error, unsigned size);

#endif
