/* See quit_game.h. */
#include "quit_game.h"

#include "ui.h"

#include "input_config.h"

#include <stdio.h>
#include <string.h>

static UiMenu s_menu;
static int s_open, s_playing;

static void quit_row(void *context, int index, UiRow *row) {
    (void)context;
    snprintf(row->text, sizeof(row->text), "%s", index ? "Yes" : "No");
    if (index && s_playing) snprintf(row->value, sizeof(row->value), "What is not saved is lost");
}

void mga2_quit_ask(int playing) {
    if (ui_active()) return;
    memset(&s_menu, 0, sizeof(s_menu));
    snprintf(s_menu.title, sizeof(s_menu.title), "Quit the game?");
    s_menu.count = 2;
    s_menu.row = quit_row;
    s_playing = playing;
    s_open = 1;
    ui_open(&s_menu);
}

void mga2_quit_step(void) {
    if (!s_open || s_menu.state == UI_OPEN) return;
    s_open = 0;
    ui_close();
    if (s_menu.state == UI_CHOSEN && s_menu.cursor == 1) sr_window_ask_quit();
}
