#ifndef MGA2_TITLE_SCREEN_H
#define MGA2_TITLE_SCREEN_H

#include <stdint.h>

/* The address shown on the title screen: capitals, digits and signs that letters.c has, on one line. */
#define TITLE_PROJECT_LINK "GITHUB.COM/RECKLESSRONIN/METALGEARACID2-RECOMP"
#define TITLE_CREDIT "RECOMPILED 2026"

/* 1 puts "MGS3 SUBSISTENCE LINK" back on the main menu, in place of QUIT GAME. It needs a
 * PlayStation 2. */
#define TITLE_QUIT "QUIT GAME"
#define TITLE_SHOW_MGS3_LINK 0

/* Before the game reads its buttons, and again before each picture is shown. */
void mga2_title_step(void);
/* Lets the highlight go round from one end of the main menu to the other. */
void mga2_title_buttons(uint32_t pressed);
/* Draws the two lines under the game's copyright line. 0 when they are not on. */
int mga2_title_credit(void);
/* How far the start has come: 1 once the title screen waits, 2 once its menu has been there. */
int mga2_startup_over(void);
/* 1 between the end of a film that the title screen played by itself and the title screen: the
 * game shows its logos again there. Call once per picture. */
int mga2_title_hurry(void);
/* The buttons for the game: any that confirms, such as a click, leaves the title's film. */
uint32_t mga2_title_film_buttons(uint32_t buttons);

#endif
