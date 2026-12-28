/* Moving and resizing parts of the HUD by hand. See hud_edit.h. */
#include "hud_edit.h"

#include "button_icons.h"
#include "hud_place.h"
#include "input_config.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

#define UP 0x0010u
#define RIGHT 0x0020u
#define DOWN 0x0040u
#define LEFT 0x0080u
#define SMALLER 0x0100u         /* L */
#define BIGGER 0x0200u          /* R */
#define NEXT 0x1000u            /* triangle */
#define CIRCLE 0x2000u
#define CROSS 0x4000u
#define RESET 0x8000u           /* square */
#define ARROWS (UP | RIGHT | DOWN | LEFT)
#define SIZE_STEP 5

enum { TOOL_SMALLER, TOOL_BIGGER, TOOL_NEXT, TOOL_RESET, TOOL_RESET_ALL, TOOL_DONE, TOOLS };

static const char *const s_names[PLACE_COUNT] = {
    "Status panel", "Alert meter", "Camera dial", "Buttons at the sides",
    "Labels beside characters", "Cards", "Turn menu"};
static const char *const s_tools[TOOLS] = {"Smaller", "Bigger", "Next", "Reset", "Reset all", "Done"};

#define PANEL_LEFT 112.0f
#define PANEL_TOP 98.0f
#define PANEL_RIGHT 368.0f
#define PANEL_BOTTOM 172.0f

static SrGraphicsPlace s_places[PLACE_COUNT];
static int s_part, s_state;             /* 0 closed, 1 open, 2 just closed */
static int s_dragging, s_side, s_tool;  /* side: the mirrored half of the buttons is held */
static float s_grab_x, s_grab_y;        /* the pointer, less where the part had been moved to */
static int s_held;                      /* pictures the arrows have been down */

static int inside(HudBox box, float x, float y) {
    return x >= box.left && x < box.right && y >= box.top && y < box.bottom;
}

static HudBox tool_box(int tool) {
    static const float edges[TOOLS + 1] = {116, 160, 200, 236, 274, 322, 364};
    HudBox box = {edges[tool], 134, edges[tool + 1] - 2, 150};
    return box;
}

/* The smallest part under the pointer, so that none is out of reach below another. */
static int part_at(float x, float y, int *side) {
    int best = -1;
    float smallest = 0;
    for (int part = 0; part < PLACE_COUNT; part++)
        for (int half = 0; half < (part == PLACE_BUTTONS ? 2 : 1); half++) {
            HudBox box = mga2_hud_place_box(part, half, &s_places[part]);
            float area = (box.right - box.left) * (box.bottom - box.top);
            if (!inside(box, x, y) || (best >= 0 && area >= smallest)) continue;
            best = part;
            smallest = area;
            *side = half;
        }
    return best;
}

static void resize(int by) {
    SrGraphicsPlace *place = &s_places[s_part];
    place->size = (place->size + (by > 0 ? 0 : SIZE_STEP - 1)) / SIZE_STEP * SIZE_STEP + by * SIZE_STEP;
    mga2_hud_place_limit(s_part, place);
}

static void reset(int part) {
    s_places[part].x = s_places[part].y = 0;
    s_places[part].size = 100;
}

static void close(void) {
    s_state = 2;
    ui_close();
}

static void use_tool(int tool) {
    switch (tool) {
    case TOOL_SMALLER: resize(-1); break;
    case TOOL_BIGGER: resize(1); break;
    case TOOL_NEXT: s_part = (s_part + 1) % PLACE_COUNT; break;
    case TOOL_RESET: reset(s_part); break;
    case TOOL_RESET_ALL: for (int i = 0; i < PLACE_COUNT; i++) reset(i); break;
    default: close(); break;
    }
}

static void drag(float x, float y) {
    SrGraphicsPlace *place = &s_places[s_part];
    float across = x - s_grab_x;
    place->x = (int)(s_side ? -across : across);
    place->y = (int)(y - s_grab_y);
    mga2_hud_place_limit(s_part, place);
}

static void step(void *context, const UiInput *input) {
    static const HudBox panel = {PANEL_LEFT, PANEL_TOP, PANEL_RIGHT, PANEL_BOTTOM};
    uint32_t pressed = input->buttons_pressed;
    (void)context;
    if (!input->held) s_dragging = 0;
    if (input->moved) {
        s_tool = -1;
        for (int i = 0; i < TOOLS; i++)
            if (inside(tool_box(i), input->x, input->y)) s_tool = i;
    }
    if (s_dragging) {
        if (input->moved) drag(input->x, input->y);
    } else if (input->pressed) {
        if (s_tool >= 0) {
            use_tool(s_tool);
            if (s_state != 1) return;
        } else if (!inside(panel, input->x, input->y)) {
            int side = 0, part = part_at(input->x, input->y, &side);
            if (part >= 0) {
                s_part = part;
                s_side = side;
                s_dragging = 1;
                s_grab_x = input->x + (float)(side ? s_places[part].x : -s_places[part].x);
                s_grab_y = input->y - (float)s_places[part].y;
            }
        }
    }
    for (int i = input->wheel; i; i += i > 0 ? -1 : 1) resize(i > 0 ? 1 : -1);
    s_held = input->buttons & ARROWS ? s_held + 1 : 0;
    if (s_held == 1 || s_held > 20) {
        SrGraphicsPlace *place = &s_places[s_part];
        int far = s_held > 60 ? 3 : 1;
        place->x += (!!(input->buttons & RIGHT) - !!(input->buttons & LEFT)) * far;
        place->y += (!!(input->buttons & DOWN) - !!(input->buttons & UP)) * far;
        mga2_hud_place_limit(s_part, place);
    }
    if (pressed & SMALLER) resize(-1);
    if (pressed & BIGGER) resize(1);
    if (pressed & NEXT) use_tool(TOOL_NEXT);
    if (pressed & RESET) use_tool(TOOL_RESET);
    if (pressed & (CIRCLE | CROSS)) close();
}

static void outline(HudBox box, uint32_t colour) {
    ui_box(box.left, box.top, box.right, box.top + 1, colour);
    ui_box(box.left, box.bottom - 1, box.right, box.bottom, colour);
    ui_box(box.left, box.top, box.left + 1, box.bottom, colour);
    ui_box(box.right - 1, box.top, box.right, box.bottom, colour);
}

static const char *key(int action, const char *psp) {
    const char *name = mga2_button_icon_name(action);
    return *name ? name : psp;
}

static void draw(void *context) {
    char line[160], less[40], more[40], next[40];
    (void)context;
    for (int part = 0; part < PLACE_COUNT; part++)
        for (int side = 0; side < (part == PLACE_BUTTONS ? 2 : 1); side++) {
            HudBox box = mga2_hud_place_box(part, side, &s_places[part]);
            if (part == s_part) ui_box(box.left, box.top, box.right, box.bottom, 0x3000f7ffu);
            outline(box, part == s_part ? UI_YELLOW : 0xa0ffffffu);
        }
    if (s_dragging) return;             /* nothing in the way of what is being moved */
    ui_box(PANEL_LEFT - 1, PANEL_TOP - 1, PANEL_RIGHT + 1, PANEL_BOTTOM + 1, UI_YELLOW);
    ui_box(PANEL_LEFT, PANEL_TOP, PANEL_RIGHT, PANEL_BOTTOM, UI_PANEL);
    snprintf(line, sizeof(line), "%s", s_names[s_part]);
    ui_text(PANEL_LEFT + 6, PANEL_TOP + 1, PANEL_RIGHT - 46, 17, UI_YELLOW, line);
    snprintf(line, sizeof(line), "%d%%", s_places[s_part].size);
    ui_text(PANEL_RIGHT - 42, PANEL_TOP + 1, PANEL_RIGHT, 17, UI_YELLOW, line);
    ui_text(PANEL_LEFT + 6, PANEL_TOP + 19, PANEL_RIGHT, 12, UI_WHITE,
            s_part == PLACE_LABELS ? "These follow the characters, so only their size changes."
                                   : "Drag a part to move it. The wheel changes its size.");
    for (int i = 0; i < TOOLS; i++) {
        HudBox box = tool_box(i);
        int over = i == s_tool;
        ui_box(box.left, box.top, box.right, box.bottom, over ? UI_YELLOW : UI_GREY);
        ui_box(box.left + 1, box.top + 1, box.right - 1, box.bottom - 1,
               over ? UI_YELLOW : UI_PANEL);
        ui_text(box.left + (box.right - box.left - ui_text_width(s_tools[i], 12)) / 2, box.top + 2,
                box.right, 12, over ? UI_BLACK : UI_WHITE, s_tools[i]);
    }
    if (sr_input_active_device(NULL) == SR_DEVICE_MOUSE) {
        ui_text(PANEL_LEFT + 6, PANEL_BOTTOM - 18, PANEL_RIGHT, 12, 0xffc0c0c0u,
                "The arrow keys move it a little at a time.");
        return;
    }
    snprintf(less, sizeof(less), "%s", key(SR_INPUT_L, "L"));
    snprintf(more, sizeof(more), "%s", key(SR_INPUT_R, "R"));
    snprintf(next, sizeof(next), "%s", key(SR_INPUT_TRIANGLE, "Triangle"));
    snprintf(line, sizeof(line), "Or: arrows move, %s and %s size, %s next, %s done", less, more, next,
             key(SR_INPUT_CROSS, "X"));
    ui_text(PANEL_LEFT + 6, PANEL_BOTTOM - 18, PANEL_RIGHT, 12, 0xffc0c0c0u, line);
}

void mga2_hud_edit_open(const SrGraphicsPlace places[PLACE_COUNT]) {
    static const UiCanvas canvas = {step, draw, NULL};
    memcpy(s_places, places, sizeof(s_places));
    for (int i = 0; i < PLACE_COUNT; i++) mga2_hud_place_limit(i, &s_places[i]);
    s_state = 1;
    s_dragging = s_held = 0;
    s_tool = -1;
    ui_open_canvas(&canvas);
}

const SrGraphicsPlace *mga2_hud_edit_places(int *done) {
    *done = s_state == 2;
    if (!s_state) return NULL;
    if (*done) s_state = 0;
    return s_places;
}
