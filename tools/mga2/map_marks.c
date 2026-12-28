/* Drawing on the map for the mouse and keyboard. See map_marks.h. */
#include "map_marks.h"

#include "button_icons.h"
#include "graphics_config.h"
#include "input_config.h"
#include "map_pointer.h"
#include "map_view.h"
#include "ui.h"

#include <stdio.h>

/* alpha, blue, green, red: the game's squares are yellow and white, so these are blue */
#define EDGE 0xffffd030u
#define FILL 0x60ffb020u
#define FILL_GOING 0x38ffb020u
#define ENEMY_EDGE 0xff4040ffu
#define ENEMY_FILL 0x702020ffu
#define EDGE_WIDTH 0.07f            /* of a square */
#define SHADOW 0xb0000000u

int mga2_map_remember(void) {
    const SrGraphicsConfig *config = sr_graphics_config_get();
    return !config || config->remember_action;
}

void mga2_map_set_remember(int on) {
    const SrGraphicsConfig *config = sr_graphics_config_get();
    char error[256] = "";
    if (!config) return;
    SrGraphicsConfig changed = *config;
    changed.remember_action = on != 0;
    if (!sr_graphics_config_save(&changed, error, sizeof(error)))
        fprintf(stderr, "map: %s\n", error);
}

static void between(const float at[4][3], float u, float v, float out[3]) {
    for (int i = 0; i < 3; i++)
        out[i] = (at[0][i] * (1 - u) + at[1][i] * u) * (1 - v) +
                 (at[3][i] * (1 - u) + at[2][i] * u) * v;
}

static int draw_mark(const MapMarks *marks) {
    static const float round_u[4] = {0, 1, 1, 0}, round_v[4] = {0, 0, 1, 1};
    int enemy = marks->mark == MARK_ENEMY;
    float x[2][4], y[2][4];
    Camera camera;
    read_camera(&camera);
    for (int ring = 0; ring < 2; ring++) {
        for (int c = 0; c < 4; c++) {
            float in = ring ? EDGE_WIDTH : 0.01f, at[3];
            Point point;
            between(marks->at, round_u[c] ? 1 - in : in, round_v[c] ? 1 - in : in, at);
            if (!project(&camera, at[0], at[1], at[2], &point)) return 0;
            x[ring][c] = point.x;
            y[ring][c] = point.y;
        }
    }
    ui_shape(x[1], y[1], enemy ? ENEMY_FILL : marks->going ? FILL_GOING : FILL);
    for (int c = 0; c < 4; c++) {
        int d = (c + 1) & 3;
        const float side_x[4] = {x[0][c], x[0][d], x[1][d], x[1][c]};
        const float side_y[4] = {y[0][c], y[0][d], y[1][d], y[1][c]};
        ui_shape(side_x, side_y, enemy ? ENEMY_EDGE : EDGE);
    }
    return 1;
}

static void draw_box(const MapMarks *marks) {
    static const char *const words[BOX_ROWS] = {"Crawl here", "Run here", "Remember last action"};
    float left = marks->box_x, top = marks->box_y, right = left + BOX_WIDTH;
    ui_box(left - 1, top - 1, right + 1, top + BOX_ROW * BOX_ROWS + 1, UI_YELLOW);
    ui_box(left, top, right, top + BOX_ROW * BOX_ROWS, UI_PANEL);
    for (int row = 0; row < BOX_ROWS; row++, top += BOX_ROW) {
        int far = row == BOX_CRAWL && marks->far, low = row == BOX_RUN && marks->low;
        int off = far || low, here = marks->over == row && !off;
        uint32_t colour = off ? UI_GREY : here ? UI_BLACK : UI_WHITE;
        float x = left + 6;
        if (here) ui_box(left, top, right, top + BOX_ROW, UI_YELLOW);
        if (row == BOX_REMEMBER) {
            ui_box(x, top + 3, x + 9, top + 12, colour);
            ui_box(x + 1, top + 4, x + 8, top + 11, here ? UI_YELLOW : UI_PANEL);
            if (mga2_map_remember()) ui_box(x + 2.5f, top + 5.5f, x + 6.5f, top + 9.5f, colour);
            x += 13;
        }
        ui_text(x, top + 1, right, 13, colour, far ? "Too far to crawl" : low ? "Too low to run" : words[row]);
    }
}

#define HINT 11.0f
#define HINT_LEFT 64.0f             /* right of the life and cost */
#define HINT_ICON 11.0f

/* One line along the top: what the buttons do here. icon < 0 has its key in words. */
typedef struct {
    int icon;
    char key[24];
    const char *what;
} Hint;

static void draw_hints(const Hint *hints, int count) {
    float width = 0;
    for (int i = 0; i < count; i++)
        width += (hints[i].icon >= 0 ? HINT_ICON + 2 : ui_text_width(hints[i].key, HINT) + 4) +
                 ui_text_width(hints[i].what, HINT) + 10;
    float x = HINT_LEFT + (480 - HINT_LEFT - width + 10) / 2, y = 3;
    ui_box(x - 5, y - 1, x + width - 5, y + HINT + 2, SHADOW);
    for (int i = 0; i < count; i++) {
        if (hints[i].icon >= 0) {
            ui_icon(hints[i].icon, x, y + 0.5f, HINT_ICON, UI_YELLOW);
            x += HINT_ICON + 2;
        } else {
            ui_text(x, y, 480, HINT, UI_YELLOW, hints[i].key);
            x += ui_text_width(hints[i].key, HINT) + 4;
        }
        ui_text(x, y, 480, HINT, UI_WHITE, hints[i].what);
        x += ui_text_width(hints[i].what, HINT) + 10;
    }
}

static void add(Hint *hints, int *count, int icon, const char *key, const char *what) {
    Hint *hint = &hints[(*count)++];
    hint->icon = icon;
    hint->what = what;
    snprintf(hint->key, sizeof(hint->key), "%s", key ? key : "");
}

static void draw_help(const MapMarks *marks) {
    Hint hints[8];
    int count = 0;
    char key[24], turn[24];
    snprintf(key, sizeof(key), "%s", mga2_button_icon_name(SR_INPUT_SQUARE));
    snprintf(turn, sizeof(turn), "%s", mga2_button_icon_name(SR_INPUT_TRIANGLE));
    if (marks->mode == MAP_FACE) {
        add(hints, &count, UI_ICON_LEFT, NULL, "or");
        add(hints, &count, -1, "WASD", "Face that way");
        add(hints, &count, -1, "Click Snake", "Done");
    } else if (marks->mode == MAP_MOVE) {
        if (marks->knock) {
            add(hints, &count, UI_ICON_LEFT, NULL, "Knock on the wall");
        } else {
            add(hints, &count, UI_ICON_LEFT, NULL, marks->crawling ? "Crawl" : "Run");
            add(hints, &count, UI_ICON_RIGHT, NULL, "Crawl");
            if (marks->posture && key[0])
                add(hints, &count, -1, key, marks->crawling ? "Stand up" : "Crawl");
        }
        if (marks->turn && turn[0]) add(hints, &count, -1, turn, "Face");
        add(hints, &count, -1, "Click Snake", "Finish");
    }
    add(hints, &count, UI_ICON_RIGHT, "", "Drag: view");
    draw_hints(hints, count);
}

int mga2_map_marks(void) {
    const MapMarks *marks = mga2_map_marks_now();
    if (!marks->mode || sr_input_active_device(NULL) == SR_DEVICE_GAMEPAD) return 0;
    if (marks->mark) draw_mark(marks);
    draw_help(marks);
    if (marks->box) draw_box(marks);
    return 1;
}
