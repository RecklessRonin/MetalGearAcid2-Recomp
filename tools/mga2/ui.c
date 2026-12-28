/* Menus drawn over the game. See ui.h. */
#include "ui.h"

#include "button_icons.h"
#include "card_labels.h"
#include "autosave.h"
#include "deck_find.h"
#include "map_marks.h"
#include "options_menu.h"
#include "renderer_start.h"
#include "settings_path.h"
#include "save_words.h"
#include "skip_scene.h"
#include "title_screen.h"
#include "wheel.h"

#include "ge_shared.h"
#include "input_config.h"
#include "recomp.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BUTTON_UP 0x0010u
#define BUTTON_RIGHT 0x0020u
#define BUTTON_DOWN 0x0040u
#define BUTTON_LEFT 0x0080u
#define BUTTON_CIRCLE 0x2000u
#define BUTTON_CROSS 0x4000u
#define BUTTONS_REPEAT (BUTTON_UP | BUTTON_DOWN | BUTTON_LEFT | BUTTON_RIGHT)
#define REPEAT_FIRST 24
#define REPEAT_NEXT 6
#define SCROLL_STEPS 8

/* The top of the PSP's kernel memory, which no game code can use. */
#define ATLAS 0x08300000u
#define ATLAS_WIDTH 512
#define ATLAS_HEIGHT 256
#define VERTICES 0x08380000u
#define MAX_VERTICES 8192u           /* of each kind */
#define FONT_HEIGHT 32
#define FIRST_CHARACTER 32
#define CHARACTERS 95
#define ICON_TOP 200                /* in the atlas, below the letters */
#define ICON_HALF (ICON_SIZE / 2)

#define YELLOW UI_YELLOW
#define BLACK UI_BLACK
#define WHITE UI_WHITE
#define GREY UI_GREY
#define PANEL UI_PANEL
#define SHADE 0xa0000000u

typedef struct {
    float left, top, right, bottom;
} Box;

static const Box WINDOW = {24, 20, 456, 252};
#define TITLE_HEIGHT 20.0f
#define FOOTER_HEIGHT 30.0f
#define ARROW_HEIGHT 10.0f

static UiMenu *s_menu;
static const UiCanvas *s_canvas;
static UiInput s_input;             /* for the canvas, gathered between pictures */
static int s_canvas_press;          /* its press must not click in what opens next */
static int s_wait_release;          /* buttons that closed a menu do not reach the game */
static float s_x = -1, s_y = -1;
static int s_scroll;
static struct { int x, y, width; } s_glyphs[CHARACTERS];
/* Boxes, then letters: letters blend with the picture as it was before their own draw. Shapes
 * that lie on the map come first, under both. */
#define SHAPES 2
#define MAX_SHAPE_VERTICES 1024u
static uint32_t s_vertices[3];

int ui_active(void) {
    return s_menu || s_canvas;
}

void ui_open_canvas(const UiCanvas *canvas) {
    s_menu = NULL;
    s_canvas = canvas;
    memset(&s_input, 0, sizeof(s_input));
    s_input.x = s_input.y = -1;
    s_wait_release = 1;
}

static void show_cursor(UiMenu *menu);

void ui_open(UiMenu *menu) {
    menu->state = UI_OPEN;
    if (menu->cursor >= menu->count) menu->cursor = menu->count - 1;
    if (menu->cursor < 0) menu->cursor = 0;
    menu->top = 0;
    show_cursor(menu);
    s_menu = menu;
    s_canvas = NULL;
    s_wait_release = 1;
}

void ui_close(void) {
    s_menu = NULL;
    s_canvas = NULL;
    s_wait_release = 1;
}

/* ---- layout and input ---- */

static int inside(const Box *box, float x, float y) {
    return x >= box->left && x < box->right && y >= box->top && y < box->bottom;
}

static char s_badge[96];
static int s_badge_clicked, s_badge_press;

void ui_badge(const char *text) {
    snprintf(s_badge, sizeof(s_badge), "%s", text ? text : "");
}

int ui_badge_clicked(void) {
    int clicked = s_badge_clicked;
    s_badge_clicked = 0;
    return clicked;
}

static Box badge_box(void) {
    Box box = {6, 257, 6, 271};
    box.right += ui_text_width(s_badge, 13) + 12;
    return box;
}

static float row_height(const UiMenu *menu) {
    return menu->tall ? 30.0f : 18.0f;
}

static float rows_top(void) {
    return WINDOW.top + TITLE_HEIGHT + ARROW_HEIGHT;
}

static int rows_shown(const UiMenu *menu) {
    return (int)((WINDOW.bottom - FOOTER_HEIGHT - ARROW_HEIGHT - rows_top()) / row_height(menu));
}

static void show_cursor(UiMenu *menu) {
    int shown = rows_shown(menu);
    if (menu->cursor < menu->top) menu->top = menu->cursor;
    if (menu->cursor >= menu->top + shown) menu->top = menu->cursor - shown + 1;
}

static int row_at(const UiMenu *menu, float x, float y) {
    if (x < WINDOW.left || x >= WINDOW.right || y < rows_top()) return -1;
    int row = (int)((y - rows_top()) / row_height(menu));
    if (row >= rows_shown(menu) || menu->top + row >= menu->count) return -1;
    return menu->top + row;
}

static Box footer_button(int which) {   /* 0 select, 1 back */
    Box box = {WINDOW.right - (which ? 120.0f : 64.0f), WINDOW.bottom - 20, 0, 0};
    box.right = box.left + 52;
    box.bottom = box.top + 15;
    return box;
}

static void choose(UiMenu *menu) {
    UiRow row;
    if (menu->count < 1) return;
    memset(&row, 0, sizeof(row));
    menu->row(menu->context, menu->cursor, &row);
    if (!row.greyed) menu->state = UI_CHOSEN;
}

void ui_step(uint32_t pressed) {
    UiMenu *menu = s_menu;
    if (!menu || menu->state != UI_OPEN) return;
    int step = !!(pressed & BUTTON_DOWN) - !!(pressed & BUTTON_UP);
    if (step && menu->count) {
        menu->cursor = (menu->cursor + step + menu->count) % menu->count;
        show_cursor(menu);
    }
    int change = !!(pressed & BUTTON_RIGHT) - !!(pressed & BUTTON_LEFT);
    if (change && menu->change) menu->change(menu->context, menu->cursor, change);
    if (pressed & BUTTON_CROSS) menu->state = UI_BACK;
    else if (pressed & BUTTON_CIRCLE) choose(menu);
}

void ui_scroll(int notches) {
    UiMenu *menu = s_menu;
    if (!menu || menu->state != UI_OPEN || !notches) return;
    int last = menu->count - rows_shown(menu);
    menu->top -= notches;
    if (menu->top > last) menu->top = last;
    if (menu->top < 0) menu->top = 0;
    int row = row_at(menu, s_x, s_y);           /* what is under the pointer now */
    if (row >= 0) menu->cursor = row;
    else if (menu->cursor < menu->top) menu->cursor = menu->top;
    else if (menu->cursor >= menu->top + rows_shown(menu))
        menu->cursor = menu->top + rows_shown(menu) - 1;
}

void ui_point(float x, float y, int moved, int clicked) {
    UiMenu *menu = s_menu;
    s_x = x;
    s_y = y;
    if (!menu || menu->state != UI_OPEN) return;
    int row = row_at(menu, x, y);
    int within = x >= WINDOW.left && x < WINDOW.right;
    int up = within && y >= rows_top() - ARROW_HEIGHT && y < rows_top();
    float end = rows_top() + row_height(menu) * (float)rows_shown(menu);
    int down = within && y >= end && y < end + ARROW_HEIGHT;
    if (moved && row >= 0) menu->cursor = row;
    if ((up || down) && --s_scroll <= 0) {      /* resting on an arrow scrolls */
        s_scroll = SCROLL_STEPS;
        if (up && menu->top > 0) menu->cursor = menu->top - 1;
        if (down && menu->top + rows_shown(menu) < menu->count)
            menu->cursor = menu->top + rows_shown(menu);
        show_cursor(menu);
    }
    if (!clicked) return;
    Box select = footer_button(0), back = footer_button(1);
    if (inside(&back, x, y)) menu->state = UI_BACK;
    else if (inside(&select, x, y)) choose(menu);
    else if (row >= 0) {
        menu->cursor = row;
        choose(menu);
    }
}

/* A click on the label is taken from the game, from press to release. */
static void point_at_badge(SrMouseInput *mouse) {
    Box box = badge_box();
    int over = s_badge[0] && inside(&box, mouse->pointer_x, mouse->pointer_y);
    s_x = mouse->pointer_x;
    s_y = mouse->pointer_y;
    if (mouse->left_pressed) s_badge_press = over;
    if (!s_badge_press) return;
    if (mouse->held[SR_MOUSE_LEFT] || mouse->left_pressed || mouse->left_clicked)
        mouse->left_captured = 1;
    if (mouse->left_clicked) {
        s_badge_clicked |= over;
        s_badge_press = 0;
    }
    mouse->left_pressed = mouse->left_clicked = 0;
}

int mga2_ui_pointer(SrMouseInput *mouse) {
    if (!ui_active()) {
        point_at_badge(mouse);
        return 0;
    }
    if (mouse->held[SR_MOUSE_LEFT] || mouse->left_pressed || mouse->left_clicked)
        mouse->left_captured = 1;
    if (s_canvas) {
        s_input.x = mouse->pointer_x;
        s_input.y = mouse->pointer_y;
        s_input.moved |= mouse->pointer_moved;
        s_input.pressed |= mouse->left_pressed;
        if (mouse->left_pressed) s_canvas_press = 1;
        s_input.held = mouse->held[SR_MOUSE_LEFT];
        s_input.wheel += mga2_wheel_take(mouse);
    } else {
        if (mouse->left_pressed) s_canvas_press = 0;
        ui_scroll(mga2_wheel_take(mouse));
        ui_point(mouse->pointer_x, mouse->pointer_y, mouse->pointer_moved,
                 mouse->left_clicked && !s_canvas_press);
    }
    mouse->pointer_moved = mouse->left_pressed = mouse->left_clicked = mouse->other_input = 0;
    return 1;
}

uint32_t mga2_ui_game_buttons(uint32_t buttons) {
    if (ui_active()) return 0;
    if (!s_wait_release) return buttons;
    if (!buttons) s_wait_release = 0;
    return 0;
}

/* ---- drawing ---- */

static void put_word(uint32_t address, uint32_t value) {
    memcpy(g_mem + (address - 0x08000000u), &value, 4);
}

/* Draw the letters with a Windows font once, larger than they appear, into one texture. */
static int make_atlas(void) {
    static int done;
    if (done) return done > 0;
    done = -1;
    BITMAPINFO info;
    memset(&info, 0, sizeof(info));
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = ATLAS_WIDTH;
    info.bmiHeader.biHeight = -ATLAS_HEIGHT;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    uint32_t *pixels = NULL;
    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, (void **)&pixels, NULL, 0);
    HFONT font = CreateFontA(-FONT_HEIGHT * 3 / 4, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
                             OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                             DEFAULT_PITCH, "Segoe UI");
    if (!bitmap || !font) return 0;
    HGDIOBJ old_bitmap = SelectObject(dc, bitmap), old_font = SelectObject(dc, font);
    SetTextColor(dc, RGB(255, 255, 255));
    SetBkMode(dc, TRANSPARENT);
    memset(pixels, 0, ATLAS_WIDTH * ATLAS_HEIGHT * 4);
    int x = 12, y = 0;              /* the corner is solid white, for plain boxes */
    for (int i = 0; i < CHARACTERS; i++) {
        char c = (char)(FIRST_CHARACTER + i);
        SIZE size;
        GetTextExtentPoint32A(dc, &c, 1, &size);
        if (x + size.cx + 4 > ATLAS_WIDTH) {
            x = 0;
            y += FONT_HEIGHT + 4;
        }
        s_glyphs[i].x = x + 1;
        s_glyphs[i].y = y;
        s_glyphs[i].width = size.cx;
        TextOutA(dc, x + 1, y, &c, 1);
        x += size.cx + 4;
    }
    if (y + FONT_HEIGHT > ICON_TOP) return 0;
    GdiFlush();
    for (int row = 0; row < 8; row++)
        for (int column = 0; column < 8; column++) pixels[row * ATLAS_WIDTH + column] = 0xffffff;
    for (int icon = 0; icon < UI_ICONS; icon++) {
        const uint8_t *mask = mga2_button_icon_mask(
            SR_DEVICE_MOUSE, icon == UI_ICON_LEFT ? SR_MOUSE_LEFT : SR_MOUSE_RIGHT, 0);
        for (int i = 0; mask && i < ICON_HALF * ICON_HALF; i++) {
            const uint8_t *from = mask + i / ICON_HALF * 2 * ICON_SIZE + i % ICON_HALF * 2;
            pixels[(ICON_TOP + i / ICON_HALF) * ATLAS_WIDTH + icon * (ICON_HALF + 4) +
                   i % ICON_HALF] =
                (uint32_t)(from[0] + from[1] + from[ICON_SIZE] + from[ICON_SIZE + 1]) / 4u;
        }
    }
    for (uint32_t i = 0; i < ATLAS_WIDTH * ATLAS_HEIGHT; i++)
        put_word(ATLAS + i * 4u, (pixels[i] & 0xffu) << 24 | 0xffffffu);
    SelectObject(dc, old_bitmap);
    SelectObject(dc, old_font);
    DeleteObject(bitmap);
    DeleteObject(font);
    DeleteDC(dc);
    done = 1;
    return 1;
}

static void put_float(uint32_t address, float value) {
    uint32_t bits;
    memcpy(&bits, &value, 4);
    put_word(address, bits);
}

static void vertex(int kind, float u, float v, uint32_t colour, float x, float y) {
    uint32_t at = VERTICES + ((uint32_t)kind * MAX_VERTICES + s_vertices[kind]++) * 24u;
    put_float(at, u);
    put_float(at + 4, v);
    put_word(at + 8, colour);
    put_float(at + 12, x);
    put_float(at + 16, y);
    put_float(at + 20, 0);
}

static void quad(int kind, Box from, uint32_t colour, Box to) {
    if (s_vertices[kind] + 2 > MAX_VERTICES) return;
    vertex(kind, from.left, from.top, colour, to.left, to.top);
    vertex(kind, from.right, from.bottom, colour, to.right, to.bottom);
}

void ui_box(float left, float top, float right, float bottom, uint32_t colour) {
    static const Box solid = {2, 2, 6, 6};
    Box to = {left, top, right, bottom};
    quad(0, solid, colour, to);
}

void ui_shape(const float x[4], const float y[4], uint32_t colour) {
    static const int order[6] = {0, 1, 2, 0, 2, 3};
    if (s_vertices[SHAPES] + 6 > MAX_SHAPE_VERTICES) return;
    for (int i = 0; i < 6; i++) vertex(SHAPES, 4, 4, colour, x[order[i]], y[order[i]]);
}

static int s_again;                 /* the picture has these menus on it already */

void ui_shade(uint32_t colour) {
    if (s_again) return;            /* or it gets darker with each showing, and flickers */
    ui_box(-250, 0, 730, 272, colour);      /* the sides that 32:9 adds too (ultrawide.h) */
}

static int glyph_of(char c) {
    int index = (unsigned char)c - FIRST_CHARACTER;
    return index >= 0 && index < CHARACTERS ? index : '?' - FIRST_CHARACTER;
}

float ui_text_width(const char *string, float height) {
    float width = 0;
    for (; *string; string++) width += (float)s_glyphs[glyph_of(*string)].width;
    return width * height / FONT_HEIGHT;
}

void ui_text(float x, float y, float right, float height, uint32_t colour,
             const char *string) {
    float scale = height / FONT_HEIGHT;
    for (; *string; string++) {
        int i = glyph_of(*string);
        float width = (float)s_glyphs[i].width * scale;
        if (x + width > right) return;
        Box from = {(float)s_glyphs[i].x, (float)s_glyphs[i].y,
                    (float)(s_glyphs[i].x + s_glyphs[i].width),
                    (float)(s_glyphs[i].y + FONT_HEIGHT)};
        Box to = {x, y, x + width, y + height};
        if (*string != ' ') quad(1, from, colour, to);
        x += width;
    }
}

void ui_icon(int icon, float x, float y, float size, uint32_t colour) {
    float left = (float)(icon * (ICON_HALF + 4));
    Box from = {left, ICON_TOP, left + ICON_HALF, ICON_TOP + ICON_HALF};
    Box to = {x, y, x + size, y + size};
    quad(1, from, colour, to);
}

static void arrow(float x, float y, int up, uint32_t colour) {
    for (int i = 0; i < 5; i++) {
        float half = (float)(up ? i + 1 : 5 - i);
        ui_box(x - half, y + (float)i, x + half, y + (float)i + 1, colour);
    }
}

static void button(int which, const char *label) {
    Box area = footer_button(which);
    int over = inside(&area, s_x, s_y);
    ui_box(area.left, area.top, area.right, area.bottom, over ? YELLOW : GREY);
    ui_box(area.left + 1, area.top + 1, area.right - 1, area.bottom - 1, over ? YELLOW : PANEL);
    ui_text(area.left + (52 - ui_text_width(label, 14)) / 2, area.top, area.right, 14,
         over ? BLACK : WHITE, label);
}

static void draw_menu(const UiMenu *menu) {
    float height = row_height(menu), y = rows_top();
    int shown = rows_shown(menu);
    ui_shade(SHADE);
    ui_box(WINDOW.left - 1, WINDOW.top - 1, WINDOW.right + 1, WINDOW.bottom + 1, YELLOW);
    ui_box(WINDOW.left, WINDOW.top, WINDOW.right, WINDOW.bottom, PANEL);
    ui_box(WINDOW.left, WINDOW.top, WINDOW.right, WINDOW.top + TITLE_HEIGHT, YELLOW);
    ui_text(WINDOW.left + 8, WINDOW.top + 1, WINDOW.right - 8, 18, BLACK, menu->title);
    if (menu->top > 0) arrow(240, y - 7, 1, YELLOW);
    if (menu->top + shown < menu->count) arrow(240, y + height * (float)shown + 3, 0, YELLOW);
    for (int i = menu->top; i < menu->count && i < menu->top + shown; i++, y += height) {
        UiRow row;
        memset(&row, 0, sizeof(row));
        menu->row(menu->context, i, &row);
        int here = i == menu->cursor;
        uint32_t colour = row.greyed ? GREY : here ? BLACK : WHITE;
        if (here) ui_box(WINDOW.left + 4, y, WINDOW.right - 4, y + height - 1, row.greyed ? 0xff303030u : YELLOW);
        float value = ui_text_width(row.value, 15);
        float right = WINDOW.right - 12 - (value > 0 ? value + 8 : 0);
        ui_text(WINDOW.left + 12, y + 1, right, 15, colour, row.text);
        if (value > 0) ui_text(right + 8, y + 1, WINDOW.right, 15, colour, row.value);
        if (menu->tall)
            ui_text(WINDOW.left + 12, y + 15, WINDOW.right - 12, 12,
                 here || row.greyed ? colour : 0xffc0c0c0u, row.detail);
    }
    ui_text(WINDOW.left + 8, WINDOW.bottom - 20, WINDOW.right - 124, 13, 0xffc0c0c0u, menu->help);
    button(0, "Select");
    button(1, "Back");
}

static void draw_badge(void) {
    Box box = badge_box();
    int over = inside(&box, s_x, s_y);
    ui_box(box.left, box.top, box.right, box.bottom, YELLOW);
    ui_box(box.left + 1, box.top + 1, box.right - 1, box.bottom - 1, over ? YELLOW : PANEL);
    ui_text(box.left + 6, box.top + 0.5f, box.right, 13, over ? BLACK : WHITE, s_badge);
}

/* Beside the top edge, where the title and the menus leave room. */
static void draw_notice(const char *text) {
    float width = ui_text_width(text, 13) + 12, left = 474 - width;
    ui_box(left, 2, 474, 17, YELLOW);
    ui_box(left + 1, 3, 473, 16, PANEL);
    ui_text(left + 6, 3, 474, 13, WHITE, text);
}

static void op(uint32_t command, uint32_t data) {
    ge_execute_op(command << 24 | (data & 0xffffffu), 0);
}

static void submit(uint32_t framebuffer, uint32_t format, uint32_t stride) {
    static const uint8_t off[] = {0x17, 0x1c, 0x1d, 0x1f, 0x20, 0x22, 0x23, 0x24, 0x25, 0x27,
                                  0x28, 0xd3, 0xe8, 0xe9};
    static GeState saved;
    ge_list_begin(0);
    saved = *ge_state_ptr();
    for (size_t i = 0; i < sizeof(off); i++) op(off[i], 0);
    op(0x9c, framebuffer);
    op(0x9d, (framebuffer >> 8 & 0xff0000u) | stride);
    op(0xd2, format);
    op(0xd4, 0);
    op(0xd5, 479u | 271u << 10);
    op(0xe7, 1);                                    /* leave depth alone */
    op(0x21, 1);
    op(0xdf, 2u | 3u << 4);                         /* source alpha, one minus source alpha */
    op(0x50, 1);
    op(0x1e, 1);
    op(0xc2, 0);
    op(0xc3, 3);                                    /* 8888 */
    op(0xa0, ATLAS);
    op(0xa8, (ATLAS >> 8 & 0xff0000u) | ATLAS_WIDTH);
    op(0xb8, 9u | 8u << 8);
    op(0xc6, 1u | 1u << 8);
    op(0xc7, 1u | 1u << 8);
    op(0xc9, 1u << 8);                              /* modulate, with alpha */
    op(0xcb, 0);
    op(0x13, 0);
    op(0x12, 3u | 7u << 2 | 3u << 7 | 1u << 23);    /* float uv, 8888, float xyz, 2D */
    for (uint32_t i = 0; i < 3; i++) {
        uint32_t kind = (i + SHAPES) % 3u, at = VERTICES + kind * MAX_VERTICES * 24u;
        op(0x10, at >> 8 & 0xff0000u);
        op(0x01, at);
        /* triangles, or sprites */
        if (s_vertices[kind]) op(0x04, (kind == SHAPES ? 3u : 6u) << 16 | s_vertices[kind]);
    }
    ge_list_end();
    *ge_state_ptr() = saved;
}

void mga2_ui_present(uint32_t framebuffer, uint32_t format, uint32_t stride) {
    static uint32_t previous, last, last_count;
    static int repeat;
    s_again = framebuffer == last && sr_present_count() == last_count;
    last = framebuffer;
    last_count = sr_present_count();
    mga2_button_icons_step();
    mga2_options_step();
    mga2_deck_find_step();
    mga2_autosave_step();
    mga2_skip_step();
    mga2_title_step();
    int labels = mga2_card_labels_step();
    if (!ui_active()) {
        s_vertices[0] = s_vertices[1] = s_vertices[SHAPES] = 0;
        int credit = !s_again && mga2_title_credit();
        static int titled;
        titled |= credit != 0;
        const char *notice = s_again ? NULL : mga2_renderer_notice(titled);
        if (!notice && !s_again) notice = sr_settings_notice(titled);
        int scene = 0;
        int saving = mga2_save_icon_step();
        labels = labels && !s_again;
        int marks = !s_again && make_atlas() && mga2_map_marks();
        if ((!s_badge[0] && !credit && !saving && !labels && !marks && !scene && !notice) || !make_atlas()) return;
        if (labels) mga2_card_labels_draw();
        if (s_badge[0]) draw_badge();
        if (notice) draw_notice(notice);
        submit(framebuffer, format, stride ? stride : 512);
        return;
    }
    uint32_t now = gui_on() ? gui_buttons() : 0, pressed = now & ~previous;
    if (s_wait_release) {
        if (!now) s_wait_release = 0;
        pressed = 0;
    }
    if (pressed) repeat = REPEAT_FIRST;
    else if ((now & BUTTONS_REPEAT) && --repeat <= 0) {
        pressed = now & BUTTONS_REPEAT;
        repeat = REPEAT_NEXT;
    }
    previous = now;
    if (s_canvas) {
        s_input.buttons = s_wait_release ? 0 : now;
        s_input.buttons_pressed = pressed;
        s_canvas->step(s_canvas->context, &s_input);
        s_input.moved = s_input.pressed = s_input.wheel = 0;
    } else ui_step(pressed);
    if (!ui_active() || !make_atlas()) return;
    s_vertices[0] = s_vertices[1] = s_vertices[SHAPES] = 0;
    if (!s_again) mga2_title_credit();
    if (s_canvas) s_canvas->draw(s_canvas->context);
    else draw_menu(s_menu);
    submit(framebuffer, format, stride ? stride : 512);
}
