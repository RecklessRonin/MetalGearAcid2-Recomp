#ifndef MGA2_OPTIONS_MENU_H
#define MGA2_OPTIONS_MENU_H

#ifdef __cplusplus
extern "C" {
#endif

/* The port's own options, over the game at any time: F1, or the right stick pressed in. */

/* Once for every picture shown. */
void mga2_options_step(void);
/* Open it at the first row that starts with this text. For tests. */
int mga2_options_find(const char *text);
/* The same with the opening button given, for tests. */
void mga2_options_input(int open_pressed);

#ifdef __cplusplus
}
#endif

#endif
