#ifndef MGA2_QUIT_GAME_H
#define MGA2_QUIT_GAME_H

/* "Quit the game?", with No chosen first. The one way out of the game besides closing its window:
 * QUIT GAME on the title menu, back at the title screen and the options menu all ask here.
 * `playing` adds that unsaved play is lost. Nothing happens over another menu. */
void mga2_quit_ask(int playing);
/* Once per poll. Yes closes the game the way closing its window does, between two pictures, when
 * no save or setting is being written. */
void mga2_quit_step(void);

#endif
