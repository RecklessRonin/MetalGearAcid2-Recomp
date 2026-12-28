#ifndef MGA2_MENU_POINTER_H
#define MGA2_MENU_POINTER_H

#include "mouse_input.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Play with the mouse: point at menu rows, cards and map squares. Call once per poll, before
 * reading the buttons. Returns the PSP buttons to press this poll. While the left button is
 * bound to Circle this handles all left clicks, and acts when the button is released. */
uint32_t mga2_menu_pointer(SrMouseInput *mouse);
/* The buttons newly pressed, just before the game reads them. */
void mga2_menu_pointer_pressed(uint32_t pressed);
/* The card under the cursor while one is being picked, and what the mouse buttons do with it. */
typedef struct {
    uint32_t layout;                /* the picture of the hand */
    float left, right, top;
    const char *use;                /* the word for the left button, or NULL if it only moves */
    int move;                       /* it can be moved with */
    int mouse;                      /* the mouse buttons are what the port expects them to be */
} HandCard;
/* Whether a hand of cards is shown. It may be shown with nothing to pick: then no use or move. */
int mga2_menu_hand(HandCard *card);
/* The main menu, for the title screen's own changes. 0 when it is not loaded. */
typedef struct {
    uint32_t display;               /* what draws it */
    uint32_t layout;                /* its picture */
    uint32_t task;                  /* 0 before it takes input */
    int choosing;                   /* waiting for a choice in the main list */
} MainMenu;
int mga2_menu_main(MainMenu *menu);
uint32_t mga2_menu_node(uint32_t layout, uint32_t id);      /* shown or not, or 0 */
uint32_t mga2_menu_read(uint32_t address);
void mga2_menu_write(uint32_t address, uint32_t value);
/* The player's turn, or 0. */
uint32_t mga2_menu_turn(void);
uint32_t mga2_menu_turn_layout(void);   /* the picture of its menu while that is open, or 0 */
/* Whether the title menu's cursor is on MGS3 SUBSISTENCE LINK. */
int mga2_menu_on_link(void);
/* What is going on, for skipping scenes. */
typedef enum {
    SCENE_WAITING,                  /* a menu, a question, a turn: the player has to act */
    SCENE_TALK,                     /* someone is talking */
    SCENE_TURN,                     /* a character's turn, but nothing for the player to do yet */
    SCENE_OTHER,                    /* a film, the camera moving, loading */
} SceneKind;
SceneKind mga2_menu_scene(void);
/* Whether this is the menu between missions, and it is waiting for the player. */
int mga2_menu_between_missions(void);

#ifdef __cplusplus
}
#endif

#endif
