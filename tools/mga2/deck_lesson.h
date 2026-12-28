#ifndef MGA2_DECK_LESSON_H
#define MGA2_DECK_LESSON_H

/* The first time in the menu between missions the game shows by itself how the deck editor works,
 * for a minute or more. The player is asked first. To skip it the
 * scene's script is changed in memory: the scene starts and ends as made, with all it sets,
 * and only the pages and the button presses in between are left out. Once per poll. */
void mga2_deck_lesson_step(void);

#endif
