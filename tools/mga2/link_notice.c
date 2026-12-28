/* The last row of the title menu, before the game sees the press. It is QUIT GAME, which the game does
 * not know. The game's own row there, "MGS3 SUBSISTENCE LINK", talks to a PlayStation 2 through
 * the PSP's USB port. Without one the game waits on a black screen for good, so say so instead. */
#include "link_notice.h"

#include "deck_lesson.h"
#include "menu_pointer.h"
#include "quit_game.h"
#include "skip_scene.h"
#include "solid_eye.h"
#include "title_screen.h"
#include "training_save.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

#define BUTTON_START 0x0008u
#define BUTTON_CIRCLE 0x2000u

static UiMenu s_notice;
static int s_open;
static uint32_t s_previous;

static void notice_row(void *context, int index, UiRow *row) {
    (void)context;
    (void)index;
    snprintf(row->text, sizeof(row->text), "This cannot work on a PC. Go back.");
    snprintf(row->detail, sizeof(row->detail),
             "It joins a PSP to Metal Gear Solid 3 on a PlayStation 2 with a USB cable.");
}

uint32_t mga2_game_buttons(uint32_t buttons) {
    if (s_open && s_notice.state != UI_OPEN) {
        s_open = 0;
        ui_close();
    }
    mga2_quit_step();
    uint32_t pressed = buttons & ~s_previous;
    s_previous = buttons;
    mga2_title_step();
    mga2_solid_eye_step();
    mga2_training_save_step();
    mga2_deck_lesson_step();
    if (!ui_active()) {
        mga2_menu_pointer_pressed(pressed);
        mga2_title_buttons(pressed);
    }
    int last_row = !ui_active() && mga2_menu_on_link();
    if (last_row && !TITLE_SHOW_MGS3_LINK) {
        if (pressed & (BUTTON_CIRCLE | BUTTON_START)) mga2_quit_ask(0);
    } else if (last_row && (pressed & BUTTON_CIRCLE)) {
        memset(&s_notice, 0, sizeof(s_notice));
        snprintf(s_notice.title, sizeof(s_notice.title), "MGS3 Subsistence Link");
        s_notice.tall = 1;
        s_notice.count = 1;
        s_notice.row = notice_row;
        s_open = 1;
        ui_open(&s_notice);
    }
    buttons = mga2_title_film_buttons(mga2_ui_game_buttons(buttons));
    buttons = mga2_skip_buttons(buttons);
    return buttons;
}
