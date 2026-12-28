/* The player's own buttons in place of the PSP's. See button_icons.h. */
#include "button_icons.h"

#include "input_config.h"
#include "recomp.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void sr_mga2_card_mod_set_icons(
    const IconPicture *(*find)(const uint8_t *indices, int width, int height));

/* ---- which button ---- */

typedef struct {
    int device, value, style;
} Shown;

static int same(Shown a, Shown b) {
    return a.device == b.device && a.value == b.value && a.style == b.style;
}

/* The button the player would press for one of the PSP's. Device -1: show the PSP's own. */
static int s_asked_device = -1, s_asked_style;     /* set while words for another are wanted */

static int device_in_hand(int *style) {
    if (s_asked_device < 0) return sr_input_active_device(style);
    *style = s_asked_style;
    return s_asked_device;
}

static Shown shown_for(int action) {
    const SrInputConfig *config = sr_input_config_get();
    Shown shown = {-1, 0, 0};
    int style = 0;
    int device = device_in_hand(&style);
    if (!config || config->psp_button_icons) return shown;
    if (device == SR_DEVICE_MOUSE) {
        /* not every mouse has side buttons, so show the key instead of one if there is a key */
        const SrInputBinding *mouse = &config->mouse[action];
        if (mouse->count &&
            (mouse->values[0] <= SR_MOUSE_MIDDLE || !config->keyboard[action].count))
            return (Shown){SR_DEVICE_MOUSE, mouse->values[0], 0};
        device = SR_DEVICE_KEYBOARD;
    }
    if (config->swap_confirm) {
        if (action == SR_INPUT_CIRCLE) action = SR_INPUT_CROSS;
        else if (action == SR_INPUT_CROSS) action = SR_INPUT_CIRCLE;
    }
    const SrInputBinding *binding =
        device == SR_DEVICE_GAMEPAD ? &config->gamepad[action] : &config->keyboard[action];
    if (!binding->count) return shown;
    shown.device = device;
    shown.value = binding->values[0];
    shown.style = device == SR_DEVICE_GAMEPAD ? style : 0;
    return shown;
}

/* The game's own arrow says the same as an arrow key or a direction pad. */
static int is_arrow(Shown shown, int action) {
    static const int keys[] = {SR_KEY_UP, SR_KEY_RIGHT, SR_KEY_DOWN, SR_KEY_LEFT};
    static const int pads[] = {
        SR_PAD_DPAD_UP, SR_PAD_DPAD_RIGHT, SR_PAD_DPAD_DOWN, SR_PAD_DPAD_LEFT};
    if (action < SR_INPUT_UP || action > SR_INPUT_LEFT) return 0;
    return (shown.device == SR_DEVICE_KEYBOARD && shown.value == keys[action - SR_INPUT_UP]) ||
           (shown.device == SR_DEVICE_GAMEPAD && shown.value == pads[action - SR_INPUT_UP]);
}

/* A name short enough for a picture or for the place of a PSP button's name. */
static const char *short_label(Shown shown) {
    static const struct { int key; const char *label; } keys[] = {
        {SR_KEY_LEFT_SHIFT, "Shift"}, {SR_KEY_RIGHT_SHIFT, "Shift"},
        {SR_KEY_LEFT_CTRL, "Ctrl"}, {SR_KEY_RIGHT_CTRL, "Ctrl"},
        {SR_KEY_LEFT_ALT, "Alt"}, {SR_KEY_RIGHT_ALT, "Alt"},
        {SR_KEY_CAPS_LOCK, "Caps"}, {SR_KEY_INSERT, "Ins"}, {SR_KEY_DELETE, "Del"},
        {SR_KEY_PAGE_UP, "PgUp"}, {SR_KEY_PAGE_DOWN, "PgDn"}, {SR_KEY_BACKSPACE, "Bksp"}};
    static const char *const pad[] = {
        "", "", "", "", "", "Start", "Back", "L", "R", "LT", "RT",
        "Up", "Right", "Down", "Left", "LS", "RS"};
    if (shown.device == SR_DEVICE_KEYBOARD)
        for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
            if (keys[i].key == shown.value) return keys[i].label;
    if (shown.device == SR_DEVICE_GAMEPAD && shown.style == SR_PAD_STYLE_GENERIC &&
        shown.value > SR_PAD_NORTH && shown.value <= SR_PAD_RIGHT_STICK)
        return pad[shown.value];
    return sr_input_value_label(shown.device, shown.value, shown.style);
}

const char *mga2_button_icon_name(int action) {
    static char name[40];
    Shown shown = shown_for(action);
    if (shown.device < 0 || is_arrow(shown, action)) return "";
    snprintf(name, sizeof(name), "%s", short_label(shown));
    return name;
}

/* ---- drawing ---- */

static uint8_t *s_canvas;

static float clamp01(float v) {
    return v < 0 ? 0 : v > 1 ? 1 : v;
}

/* Cover the points nearer than `radius` to a shape, with one pixel of softness. */
static void cover(int x, int y, float distance, float radius, int erase) {
    float amount = clamp01(radius - distance + 0.5f);
    uint8_t *p = &s_canvas[y * ICON_SIZE + x];
    float old = *p / 255.0f;
    float now = erase ? old * (1 - amount) : old + (1 - old) * amount;
    *p = (uint8_t)(now * 255 + 0.5f);
}

static void line(float x0, float y0, float x1, float y1, float radius, int erase) {
    float dx = x1 - x0, dy = y1 - y0, length = dx * dx + dy * dy;
    for (int y = 0; y < ICON_SIZE; y++)
        for (int x = 0; x < ICON_SIZE; x++) {
            float px = x + 0.5f - x0, py = y + 0.5f - y0;
            float t = length > 0 ? clamp01((px * dx + py * dy) / length) : 0;
            cover(x, y, hypotf(px - t * dx, py - t * dy), radius, erase);
        }
}

/* A rounded box, filled (radius grows it) or as an outline. */
static float box_distance(int x, int y, float left, float top, float right, float bottom,
                          float corner) {
    float qx = fabsf(x + 0.5f - (left + right) / 2) - (right - left) / 2 + corner;
    float qy = fabsf(y + 0.5f - (top + bottom) / 2) - (bottom - top) / 2 + corner;
    float outside = hypotf(qx > 0 ? qx : 0, qy > 0 ? qy : 0);
    float inside = qx > qy ? qx : qy;
    return outside + (inside < 0 ? inside : 0) - corner;
}

static void fill_box(float left, float top, float right, float bottom, float corner, int erase) {
    for (int y = 0; y < ICON_SIZE; y++)
        for (int x = 0; x < ICON_SIZE; x++)
            cover(x, y, box_distance(x, y, left, top, right, bottom, corner), 0, erase);
}

/* Letters come from the PC, cut out of the shape behind them. */
static void letters(const char *text, float width, float height) {
    BITMAPINFO info = {{sizeof(info.bmiHeader), ICON_SIZE, -ICON_SIZE, 1, 32, BI_RGB,
                        0, 0, 0, 0, 0}, {{0}}};
    void *bits = NULL;
    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP bitmap = dc ? CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, NULL, 0) : NULL;
    if (bitmap && bits) {
        HGDIOBJ old_bitmap = SelectObject(dc, bitmap);
        int size = (int)(height * 1.45f), length = (int)strlen(text);
        HFONT font = NULL;
        HGDIOBJ old_font = NULL;
        SIZE extent = {0, 0};
        for (int i = 0; i < 2; i++) {
            int narrow = i ? (int)(size * 0.42f * width / (float)extent.cx) : 0;
            HFONT next = CreateFontA(-size, narrow, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
                                     OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                                     DEFAULT_PITCH, "Segoe UI");
            if (!next) break;
            HGDIOBJ previous = SelectObject(dc, next);
            if (!old_font) old_font = previous;
            if (font) DeleteObject(font);
            font = next;
            GetTextExtentPoint32A(dc, text, length, &extent);
            if (extent.cx <= (LONG)width) break;
        }
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        TEXTMETRICA metrics;
        GetTextMetricsA(dc, &metrics);
        /* centre the capitals, not the box they sit in */
        int capital = (int)((metrics.tmAscent - metrics.tmInternalLeading) * 0.94f);
        TextOutA(dc, (ICON_SIZE - extent.cx) / 2,
                 (ICON_SIZE + capital) / 2 - metrics.tmAscent, text, length);
        GdiFlush();
        const uint8_t *source = (const uint8_t *)bits;
        for (int i = 0; i < ICON_SIZE * ICON_SIZE; i++)
            s_canvas[i] = (uint8_t)(s_canvas[i] * (255 - source[i * 4 + 1]) / 255);
        if (old_font) SelectObject(dc, old_font);
        if (font) DeleteObject(font);
        SelectObject(dc, old_bitmap);
    }
    if (bitmap) DeleteObject(bitmap);
    if (dc) DeleteDC(dc);
}

static void arrow(int direction, float radius, int erase) {   /* up, right, down, left */
    static const float at[4][3][2] = {
        {{48, 22}, {26, 48}, {70, 48}}, {{74, 48}, {48, 26}, {48, 70}},
        {{48, 74}, {26, 48}, {70, 48}}, {{22, 48}, {48, 26}, {48, 70}}};
    const float (*p)[2] = at[direction];
    line(p[0][0], p[0][1], p[1][0], p[1][1], radius, erase);
    line(p[0][0], p[0][1], p[2][0], p[2][1], radius, erase);
    line(p[0][0], p[0][1], 96 - p[0][0], 96 - p[0][1], radius, erase);
}

static void draw_key(int key, const char *label) {
    fill_box(3, 7, 93, 89, 16, 0);
    switch (key) {
    case SR_KEY_ENTER:
        line(72, 26, 72, 54, 5, 1);
        line(72, 54, 24, 54, 5, 1);
        line(24, 54, 40, 38, 5, 1);
        line(24, 54, 40, 70, 5, 1);
        return;
    case SR_KEY_BACKSPACE:
        line(20, 48, 76, 48, 5, 1);
        line(20, 48, 38, 30, 5, 1);
        line(20, 48, 38, 66, 5, 1);
        return;
    case SR_KEY_TAB:
        line(20, 48, 66, 48, 5, 1);
        line(66, 48, 50, 32, 5, 1);
        line(66, 48, 50, 64, 5, 1);
        line(77, 30, 77, 66, 5, 1);
        return;
    case SR_KEY_SPACE:
        line(22, 48, 22, 62, 5, 1);
        line(22, 62, 74, 62, 5, 1);
        line(74, 62, 74, 48, 5, 1);
        return;
    case SR_KEY_UP: arrow(0, 5, 1); return;
    case SR_KEY_RIGHT: arrow(1, 5, 1); return;
    case SR_KEY_DOWN: arrow(2, 5, 1); return;
    case SR_KEY_LEFT: arrow(3, 5, 1); return;
    default: letters(label, 76, 52);
    }
}

static void draw_mouse(int button) {
    fill_box(17, 2, 79, 94, 31, 0);
    fill_box(24, 9, 72, 87, 24, 1);
    line(24, 44, 72, 44, 3, 0);
    line(48, 6, 48, 44, 3, 0);
    if (button == SR_MOUSE_LEFT || button == SR_MOUSE_RIGHT) {
        /* fill that button: the part of the inside above the line, on its side */
        for (int y = 9; y < 44; y++)
            for (int x = 24; x < 72; x++)
                if ((x < 48) == (button == SR_MOUSE_LEFT))
                    cover(x, y, box_distance(x, y, 24, 9, 72, 87, 24), 1, 0);
    } else if (button == SR_MOUSE_X1 || button == SR_MOUSE_X2) {
        line(24, button == SR_MOUSE_X1 ? 66.0f : 54.0f, 36,
             button == SR_MOUSE_X1 ? 66.0f : 54.0f, 6, 0);
    } else {
        fill_box(38, 14, 58, 38, 8, 0);
    }
}

static void draw_pad(int value, int style, const char *label) {
    if (value >= SR_PAD_DPAD_UP && value <= SR_PAD_DPAD_LEFT) {
        fill_box(34, 6, 62, 90, 6, 0);
        fill_box(6, 34, 90, 62, 6, 0);
        fill_box(41, 13, 55, 83, 2, 1);
        fill_box(13, 41, 83, 55, 2, 1);
        if (value == SR_PAD_DPAD_UP) fill_box(36, 8, 60, 44, 4, 0);
        if (value == SR_PAD_DPAD_DOWN) fill_box(36, 52, 60, 88, 4, 0);
        if (value == SR_PAD_DPAD_LEFT) fill_box(8, 36, 44, 60, 4, 0);
        if (value == SR_PAD_DPAD_RIGHT) fill_box(52, 36, 88, 60, 4, 0);
        return;
    }
    if (value < SR_PAD_SOUTH || value > SR_PAD_NORTH) {
        fill_box(3, 16, 93, 80, 20, 0);
        letters(label, 78, 44);
        return;
    }
    if (style == SR_PAD_STYLE_PLAYSTATION) {    /* plain shapes, as the game draws them */
        switch (value) {
        case SR_PAD_SOUTH:
            line(18, 18, 78, 78, 6, 0);
            line(78, 18, 18, 78, 6, 0);
            return;
        case SR_PAD_EAST:
            fill_box(8, 8, 88, 88, 40, 0);
            fill_box(20, 20, 76, 76, 28, 1);
            return;
        case SR_PAD_WEST:
            fill_box(12, 12, 84, 84, 2, 0);
            fill_box(24, 24, 72, 72, 1, 1);
            return;
        default:
            line(48, 16, 12, 78, 6, 0);
            line(12, 78, 84, 78, 6, 0);
            line(84, 78, 48, 16, 6, 0);
            return;
        }
    }
    if (style == SR_PAD_STYLE_GENERIC) {        /* four buttons, one of them filled */
        static const int at[4][2] = {{48, 76}, {76, 48}, {20, 48}, {48, 20}};
        for (int i = 0; i < 4; i++) {
            float x = (float)at[i][0], y = (float)at[i][1];
            fill_box(x - 17, y - 17, x + 17, y + 17, 17, 0);
            if (i != value - SR_PAD_SOUTH) fill_box(x - 11, y - 11, x + 11, y + 11, 11, 1);
        }
        return;
    }
    fill_box(3, 3, 93, 93, 45, 0);
    letters(label, 70, 60);
}

#define MAX_MASKS 128
static struct { Shown shown; uint8_t *pixels; } s_masks[MAX_MASKS];
static int s_mask_count;

static const uint8_t *mask_for(Shown shown) {
    for (int i = 0; i < s_mask_count; i++)
        if (same(s_masks[i].shown, shown)) return s_masks[i].pixels;
    if (s_mask_count == MAX_MASKS) return NULL;
    s_canvas = (uint8_t *)calloc(ICON_SIZE, ICON_SIZE);
    if (!s_canvas) return NULL;
    const char *label = short_label(shown);
    if (shown.device == SR_DEVICE_MOUSE) draw_mouse(shown.value);
    else if (shown.device == SR_DEVICE_GAMEPAD) draw_pad(shown.value, shown.style, label);
    else draw_key(shown.value, label);
    s_masks[s_mask_count].shown = shown;
    s_masks[s_mask_count].pixels = s_canvas;
    return s_masks[s_mask_count++].pixels;
}

/* ---- the game's small pictures ---- */

typedef struct {
    uint64_t hash;                  /* of its pixels, as stored */
    uint16_t width, height;
    uint8_t solid;
    struct { int8_t action; uint16_t x, y, width, height; } spot[ICON_SPOTS];
} KnownPicture;

#define NONE {-1, 0, 0, 0, 0}
static const KnownPicture s_known[] = {
#include "button_pictures.inc"
};
#undef NONE
#define KNOWN (sizeof(s_known) / sizeof(s_known[0]))

static uint64_t fnv64(const uint8_t *bytes, size_t size) {
    uint64_t hash = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < size; i++) hash = (hash ^ bytes[i]) * UINT64_C(1099511628211);
    return hash;
}

#define MAX_PICTURES 512
static struct {
    const KnownPicture *known;
    Shown shown[ICON_SPOTS];
    IconPicture picture;
} s_pictures[MAX_PICTURES];
static int s_picture_count;

static const IconPicture *picture_for(const KnownPicture *known) {
    Shown shown[ICON_SPOTS];
    int any = 0;
    for (int i = 0; i < ICON_SPOTS; i++) {
        int action = known->spot[i].action;
        shown[i] = (Shown){-1, 0, 0};
        if (action < 0) continue;
        shown[i] = shown_for(action);
        if (is_arrow(shown[i], action)) shown[i].device = -1;
        any |= shown[i].device >= 0;
    }
    if (!any) return NULL;
    for (int i = 0; i < s_picture_count; i++)
        if (s_pictures[i].known == known && same(s_pictures[i].shown[0], shown[0]) &&
            same(s_pictures[i].shown[1], shown[1])) return &s_pictures[i].picture;
    if (s_picture_count == MAX_PICTURES) return NULL;
    IconPicture picture = {0};
    picture.solid = known->solid;
    for (int i = 0; i < ICON_SPOTS; i++) {
        if (shown[i].device < 0) continue;
        IconSpot *spot = &picture.spot[picture.spots];
        spot->mask = mask_for(shown[i]);
        if (!spot->mask) return NULL;
        spot->x = known->spot[i].x;
        spot->y = known->spot[i].y;
        spot->width = known->spot[i].width;
        spot->height = known->spot[i].height;
        picture.spots++;
    }
    s_pictures[s_picture_count].known = known;
    memcpy(s_pictures[s_picture_count].shown, shown, sizeof(shown));
    s_pictures[s_picture_count].picture = picture;
    return &s_pictures[s_picture_count++].picture;
}

const IconPicture *mga2_icon_picture(const uint8_t *indices, int width, int height) {
    uint64_t hash = 0;
    /* only 44 rows of the camera panel are its own, and most of it is one colour */
    if (height == 64 && (indices[256] != 0x11 || indices[600] != 0x11)) return NULL;
    int rows = height == 64 ? 40 : height == 32 ? 24 : height;      /* 32: some store no more */
    if (height == 512) {            /* a whole page: look at one place before all of it */
        rows = height = indices[33412] == 0x0d ? 272 : indices[31492] == 0x99 ? 264 : 0;
        if (!rows) return NULL;
    }
    for (size_t i = 0; i < KNOWN; i++) {
        if (s_known[i].width != width || s_known[i].height != height) continue;
        if (!hash) hash = fnv64(indices, (size_t)width * rows / 2);
        if (s_known[i].hash == hash) return picture_for(&s_known[i]);
    }
    return NULL;
}

/* ---- the letters of the game's fonts ---- */

#define FONTS 0x08a9a500u
#define FONT_BYTES 68u
#define FONT_COUNT 2
#define FIRST_SYMBOL 166            /* circle, triangle, square, cross */
#define SPARE_SYMBOL 163             /* two Japanese letters that no other language uses */
#define LARGEST_CELL 24

static const int s_symbols[4] = {
    SR_INPUT_CIRCLE, SR_INPUT_TRIANGLE, SR_INPUT_SQUARE, SR_INPUT_CROSS};

static int in_ram(uint32_t address, uint32_t size) {
    return address >= 0x08800000u && address < 0x0a000000u && size <= 0x0a000000u - address;
}

/* The picture made small, in the font's four shades. */
static void font_cell(const uint8_t *mask, int width, int height, uint8_t *cell) {
    memset(cell, 0, (size_t)(width * height / 4));
    int side = width < height ? width : height;
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++) {
            int sum = 0, count = 0;
            for (int sy = y * ICON_SIZE / side; sy < (y + 1) * ICON_SIZE / side; sy++)
                for (int sx = x * ICON_SIZE / side; sx < (x + 1) * ICON_SIZE / side; sx++) {
                    if (sx < ICON_SIZE && sy < ICON_SIZE) sum += mask[sy * ICON_SIZE + sx];
                    count++;
                }
            int shade = count ? (sum * 3 + 127 * count) / (255 * count) : 0;
            int at = y * width + x;
            cell[at / 4] |= (uint8_t)(shade << (6 - 2 * (at % 4)));
        }
}

static int s_spare_letters;         /* fonts that have them */

static void update_fonts(void) {
    static const uint64_t original_hash[FONT_COUNT] = {
        UINT64_C(0x43244e7162556b46), UINT64_C(0x1122a2730d638123)};
    static uint8_t original[FONT_COUNT][4 * LARGEST_CELL * LARGEST_CELL / 4];
    static uint8_t written[FONT_COUNT][4 * LARGEST_CELL * LARGEST_CELL / 4];
    static int known[FONT_COUNT];
    for (int n = 0; n < FONT_COUNT; n++) {
        const uint8_t *font = (const uint8_t *)SR_HOST(FONTS + FONT_BYTES * (uint32_t)n);
        int width = font[4], height = font[5];
        uint32_t bytes = (uint32_t)(width * height / 4), cells, base;
        if (!bytes || width > LARGEST_CELL || height > LARGEST_CELL) continue;
        memcpy(&base, font + 16, 4);
        cells = base + FIRST_SYMBOL * bytes;
        if (!in_ram(base, 1) || !in_ram(cells, bytes * 4)) continue;
        uint8_t *live = (uint8_t *)SR_HOST(cells);
        if (!known[n] || memcmp(live, written[n], bytes * 4) != 0) {
            /* a font that was just loaded, or some other font we must not touch */
            if (fnv64(live, bytes * 4) != original_hash[n]) continue;
            memcpy(original[n], live, bytes * 4);
            known[n] = 1;
        }
        for (int i = 0; i < 4; i++) {
            Shown shown = shown_for(s_symbols[i]);
            const uint8_t *mask = shown.device >= 0 ? mask_for(shown) : NULL;
            if (mask) font_cell(mask, width, height, written[n] + bytes * i);
            else memcpy(written[n] + bytes * i, original[n] + bytes * i, bytes);
        }
        memcpy(live, written[n], bytes * 4);
        /* "9mm x4" and the squares of an attack area are not buttons: see plain_symbols */
        uint8_t *spare = (uint8_t *)SR_HOST(base + SPARE_SYMBOL * bytes);
        memcpy(spare, original[n] + bytes * 3, bytes);
        memcpy(spare + bytes, original[n] + bytes * 2, bytes);
        s_spare_letters |= 1 << n;
    }
}

/* ---- the same letters in other uses ---- */

#define LEAST_TEXT 16

static int plain_character(uint8_t c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
           (c && strchr(" \n.,;:+-%()[]/&'\"#=!?|", c));
}

/* A symbol in the text: two bytes. */
static int is_symbol(const uint8_t *p) {
    return (p[0] == 0x82 && (p[1] == 0x53 || p[1] == 0x54)) ||
           (p[0] == 0x83 && p[1] >= 1 && p[1] <= 5) || (p[0] == 0x88 && p[1] >= 2 && p[1] <= 8);
}

/* The cross also stands for "times", and the square for a square of the map. Those keep their
 * own shapes, as other letters. Only in a stretch of plain text, so nothing else is touched.
 * 1 if the symbol at `at` was such a one. */
static int plain_symbol(uint8_t *text, size_t size, size_t at) {
    uint8_t *p = text + at;
    if (at + 3 > size || p[0] != 0x83 || (p[1] != 4 && p[1] != 5)) return 0;
    if (p[1] == 5) {
        const uint8_t *next = p + 2;
        if (at + 9 <= size && *next == '\n' && (!memcmp(next + 1, "button", 6) ||
                                                !memcmp(next + 1, "Button", 6))) return 0;
        int number = *next >= '0' && *next <= '9';
        if (*next != '\n' && *next != '#' && !number &&
            !((*next | 32) >= 'a' && (*next | 32) <= 'z')) return 0;
        if (!number && (!at || p[-1] == '\n')) return 0;
    } else {
        int before = at >= 3 && p[-1] == ' ' && is_symbol(p - 3);
        int after = at + 5 <= size && p[2] == ' ' && is_symbol(p + 3);
        if (!before && !after) return 0;
    }
    size_t start = at, end = at + 2;
    while (end - start < LEAST_TEXT) {
        if (start >= 2 && is_symbol(text + start - 2)) start -= 2;
        else if (start && plain_character(text[start - 1])) start--;
        else break;
    }
    while (end - start < LEAST_TEXT) {
        if (end + 2 <= size && is_symbol(text + end)) end += 2;
        else if (end < size && plain_character(text[end])) end++;
        else return 0;
    }
    p[0] = 0x82;
    p[1] = p[1] == 5 ? 0x53 : 0x54;
    return 1;
}

int mga2_button_plain_symbols(uint8_t *text, size_t size) {
    int changed = 0;
    for (size_t i = 0; i + 2 < size; i++) changed += plain_symbol(text, size, i);
    return changed;
}

/* ---- words ---- */

#define LONGEST_LINE 96
#define MAX_LINES 512
#define SCAN_BYTES 0x40000u

typedef struct {
    uint32_t address;
    int length;
    char original[LONGEST_LINE], written[LONGEST_LINE];
} Line;

static Line s_lines[MAX_LINES];
static int s_line_count;

static int starts(const char *text, size_t left, const char *word) {
    size_t length = strlen(word);
    return left >= length && !memcmp(text, word, length);
}

/* "Q" -> "Q key"; "LB" -> "LB button"; with `room` for no more than the PSP's own words. */
static void button_name(char *out, size_t size, int action, int upper, int bare) {
    Shown shown = shown_for(action);
    const char *label = short_label(shown);
    const char *kind = shown.device == SR_DEVICE_KEYBOARD ? " key"
        : shown.device == SR_DEVICE_GAMEPAD ? " button" : "";
    snprintf(out, size, "%s%s", label, bare ? "" : kind);
    if (upper) for (char *p = out; *p; p++) if (*p >= 'a' && *p <= 'z') *p -= 32;
}

static int arrows_for_directions(void) {
    for (int i = SR_INPUT_UP; i <= SR_INPUT_LEFT; i++)
        if (!is_arrow(shown_for(i), i)) return 0;
    return 1;
}

static int build_line(const char *line, size_t length, int bare, char *out, size_t *out_length) {
    static const struct { const char *word; int action, upper; } buttons[] = {
        {"SELECT button", SR_INPUT_SELECT, 0}, {"SELECT Button", SR_INPUT_SELECT, 0},
        {"START button", SR_INPUT_START, 0}, {"START BUTTON", SR_INPUT_START, 1},
        {"L button", SR_INPUT_L, 0}, {"R button", SR_INPUT_R, 0},
        {"L BUTTON", SR_INPUT_L, 1}, {"R BUTTON", SR_INPUT_R, 1}};
    int style, changed = 0, device = device_in_hand(&style);
    const SrInputConfig *config = sr_input_config_get();
    int pad = device == SR_DEVICE_GAMEPAD;
    size_t used = 0;
    if (!config || config->psp_button_icons) return 0;
    if (device == SR_DEVICE_MOUSE && starts(line, length, "PRESS START BUTTON")) {
        memcpy(out, "CLICK TO START", 14);      /* the title: any click will do */
        memcpy(out + 14, line + 18, length - 18);
        *out_length = length - 4;
        return 1;
    }
    for (size_t i = 0; i < length;) {
        char name[64] = "";
        size_t taken = 0, left = length - i;
        int word_start = !i || line[i - 1] == ' ' || line[i - 1] == '(' || line[i - 1] == '>' ||
                         (line[i - 1] & 0x80);
        if (word_start)
            for (size_t k = 0; k < sizeof(buttons) / sizeof(buttons[0]) && !taken; k++)
                if (starts(line + i, left, buttons[k].word) &&
                    shown_for(buttons[k].action).device >= 0) {
                    taken = strlen(buttons[k].word);
                    button_name(name, sizeof(name), buttons[k].action, buttons[k].upper, bare);
                }
        if (!taken && (starts(line + i, left, "Analog stick") ||
                       starts(line + i, left, "analog stick"))) {
            taken = 12;
            if (pad) snprintf(name, sizeof(name), "%ceft stick", line[i] == 'A' ? 'L' : 'l');
            else {
                for (int d = 0; d < 4; d++) {   /* up, left, down, right: W A S D */
                    static const int order[] = {
                        SR_INPUT_ANALOG_UP, SR_INPUT_ANALOG_LEFT,
                        SR_INPUT_ANALOG_DOWN, SR_INPUT_ANALOG_RIGHT};
                    const SrInputBinding *key = &config->analog_keyboard[order[d]];
                    int value = key->count ? key->values[0] : 0;
                    if (value <= ' ' || value > 126) taken = 0;
                    else name[d] = (char)value;
                }
                if (taken) snprintf(name + 4, sizeof(name) - 4, " keys");
            }
        }
        if (!taken && (starts(line + i, left, "Directional buttons") ||
                       starts(line + i, left, "directional buttons")) &&
            arrows_for_directions()) {
            taken = 19;             /* the plural's length */
            snprintf(name, sizeof(name), "%s", pad ? "D-pad"
                     : line[i] == 'D' ? "Arrow keys" : "arrow keys");
        }
        if (!taken && word_start && starts(line + i, left, "directional button") &&
            arrows_for_directions()) {
            taken = 18;
            snprintf(name, sizeof(name), "%s", pad ? "D-pad" : "arrow keys");
        }
        if (!taken && word_start && !pad && arrows_for_directions()) {
            static const char *const directions[] = {
                "left button", "right button", "up button", "down button"};
            for (int d = 0; d < 4; d++)
                if (starts(line + i, left, directions[d])) {
                    taken = strlen(directions[d]);
                    snprintf(name, sizeof(name), "%.*s key", (int)taken - 7, line + i);
                }
        }
        if (!taken && !pad && arrows_for_directions() &&
            (starts(line + i, left, "Left/Right buttons") ||
             starts(line + i, left, "Up/Down buttons"))) {
            taken = line[i] == 'L' ? 18 : 15;
            snprintf(name, sizeof(name), "%.*s keys", (int)taken - 8, line + i);
        }
        if (!taken && left >= 9 && line[i] == (char)0x83 && line[i + 1] >= 2 && line[i + 1] <= 5 &&
            starts(line + i + 2, left - 2, " button") &&
            shown_for(s_symbols[line[i + 1] - 2]).device == SR_DEVICE_KEYBOARD) {
            taken = 9;
            snprintf(name, sizeof(name), "%c%c key", line[i], line[i + 1]);
        }
        if (!taken && left >= 9 && line[i] == (char)0x83 && line[i + 1] >= 2 && line[i + 1] <= 5 &&
            starts(line + i + 2, left - 2, "\nbutton") &&      /* the line ended in between */
            shown_for(s_symbols[line[i + 1] - 2]).device == SR_DEVICE_KEYBOARD) {
            taken = 9;
            snprintf(name, sizeof(name), "%c%c\nkey", line[i], line[i + 1]);
        }
        size_t add = taken ? strlen(name) : 1;
        if (used + add > length) return 0;
        memcpy(out + used, taken ? name : line + i, add);
        used += add;
        i += taken ? taken : 1;
        changed |= taken != 0;
    }
    *out_length = used;
    return changed;
}

int mga2_button_words(const char *line, size_t length, char *out) {
    size_t used;
    if (length > LONGEST_LINE) return 0;
    if (!build_line(line, length, 0, out, &used) && !build_line(line, length, 1, out, &used))
        return 0;
    /* The rest of the line is blank. Titles in capitals stand in the middle, so stay there. */
    size_t spare = length - used, before = 0;
    if (starts(line, length, "PRESS ")) before = spare / 2;
    memmove(out + before, out, used);
    memset(out, ' ', before);
    memset(out + before + used, ' ', spare - before);
    return 1;
}

/* ---- what the game has drawn already ---- */

#define TEXT_BOX 0x089864a8u        /* a box of text: its own copy of it, drawn once */
#define LONG_TEXT_BOX 0x08987b8cu   /* the same for a page of text */
#define BOX_TASK_FLAGS 0x0cu
#define BOX_ASLEEP 0x20u
#define BOX_STEP 0x48u              /* 0 hides it before a change, 1 draws and shows it again */
#define BOX_DRAW 1u
#define BOX_CHANGES 0x4cu
#define BOX_NEW_TEXT 1u
#define BOX_TEXT 0x50u
#define BOX_SIZE 0x54u
#define LONGEST_BOX 0x4000u
#define MAX_BOXES 64
#define MAX_TASKS 256

static uint32_t rd(uint32_t address) {
    uint32_t value = 0;
    if (!(address & 3u) && in_ram(address, 4)) memcpy(&value, SR_HOST(address), sizeof(value));
    return value;
}

static void wr(uint32_t address, uint32_t value) {
    if (!(address & 3u) && in_ram(address, 4)) memcpy(SR_HOST(address), &value, sizeof(value));
}

static void each_task(void (*visit)(uint32_t task)) {
    static const uint32_t lists[] = {0x08a79560u, 0x08a79670u, 0x08a79780u, 0x08a79890u};
    for (size_t i = 0; i < sizeof(lists) / sizeof(lists[0]); i++) {
        uint32_t task = rd(lists[i]);
        for (int n = 0; n < MAX_TASKS && task && task != lists[i]; n++, task = rd(task)) visit(task);
    }
}

typedef struct { uint32_t task, text, size; } Box;
static Box s_boxes[MAX_BOXES];
static int s_box_count;

static void note_box(uint32_t task) {
    Box box = {task, rd(task + BOX_TEXT), rd(task + BOX_SIZE)};
    uint32_t update = rd(task + 4u);
    if ((update != TEXT_BOX && update != LONG_TEXT_BOX) || s_box_count == MAX_BOXES || !box.size ||
        box.size > LONGEST_BOX || !in_ram(box.text, box.size)) return;
    s_boxes[s_box_count++] = box;
}

/* Ask for it as the game's own routine for new text does (0x08986ee0). A box that is on the screen
 * would be gone for one picture then, each time the mouse is used after a key. For the same text
 * with other buttons there is no need to hide it, so that step is left out. */
static void redraw_box(const Box *box) {
    if (!rd(box->task + BOX_CHANGES) && !rd(box->task + BOX_STEP)) wr(box->task + BOX_STEP, BOX_DRAW);
    wr(box->task + BOX_CHANGES, rd(box->task + BOX_CHANGES) | BOX_NEW_TEXT);
    wr(box->task + BOX_TASK_FLAGS, rd(box->task + BOX_TASK_FLAGS) & ~BOX_ASLEEP);
}

/* What people say is typed into a picture of its own. The box lets go of the text once all of it
 * is there; given it back with an empty picture, it draws the same letters again (0x08910e78). */
#define SPEECH_LIST 0x08a80fecu
#define SPEECH_KIND 0x400u
#define SPEECH_TYPED 0x2cu          /* the routine for each letter */
#define SPEECH_TYPED_ROUTINE 0x08910b2cu
#define SPEECH_NEXT_PAGE 0x38u
#define SPEECH_PICTURE_SIZE 0x1c8u
#define SPEECH_WAITED 0x1f0u
#define DRAW_NOW 1000u
#define SPEECH_TEXT 0x21cu
#define SPEECH_PICTURE 0x350u
#define MAX_SPEECH 16

enum { SPEECH_DONE, SPEECH_ASKED, SPEECH_EMPTY };
typedef struct { uint32_t object, text, size; int step; } Speech;
static Speech s_speech[MAX_SPEECH];
static int s_speech_count;

static void note_speech(void) {
    Speech now[MAX_SPEECH];
    int count = 0;
    uint32_t node = rd(SPEECH_LIST);
    for (int n = 0; n < 64 && node && count < MAX_SPEECH; n++, node = rd(node + 4u)) {
        uint32_t entry = rd(node + 8u), object = rd(entry + 0x10u), text = rd(object + SPEECH_TEXT);
        if (rd(entry + 4u) != SPEECH_KIND || rd(object + SPEECH_TYPED) != SPEECH_TYPED_ROUTINE)
            continue;
        int step = SPEECH_DONE;
        for (int i = 0; i < s_speech_count; i++)
            if (s_speech[i].object == object) {
                if (!text) text = s_speech[i].text;
                if (text == s_speech[i].text) step = s_speech[i].step;
            }
        if (!in_ram(text, LONGEST_BOX)) continue;
        const char *end = memchr(SR_HOST(text), 0, LONGEST_BOX);
        if (!end) continue;
        now[count++] = (Speech){object, text, (uint32_t)(end - (const char *)SR_HOST(text)),
                                step};
    }
    memcpy(s_speech, now, sizeof(now[0]) * (size_t)count);
    s_speech_count = count;
}

/* The time waited is 0 only between two drawings: the game counts it up first and clears it last.
 * Half way through one, the letters still to come would be left alone in the empty picture. After
 * one the game may yet let go of the text, so it is given back until the next drawing begins. */
static void speech_step(Speech *speech) {
    uint32_t size = rd(speech->object + SPEECH_PICTURE_SIZE);
    uint32_t waited = rd(speech->object + SPEECH_WAITED);
    if (!size || size > 0x40000u || !in_ram(speech->object + SPEECH_PICTURE, size))
        speech->step = SPEECH_DONE;
    if (speech->step == SPEECH_ASKED && !waited) {
        memset(SR_HOST(speech->object + SPEECH_PICTURE), 0, size);
        wr(speech->object + SPEECH_WAITED, waited = DRAW_NOW);  /* not at the next letter */
        speech->step = SPEECH_EMPTY;
    }
    if (speech->step != SPEECH_EMPTY) return;
    if (waited == DRAW_NOW) {
        wr(speech->object + SPEECH_NEXT_PAGE, 0);
        wr(speech->object + SPEECH_TEXT, speech->text);
    } else {
        speech->step = SPEECH_DONE;
    }
}

static void redraw_speech(Speech *speech) {
    if (speech->step != SPEECH_EMPTY || rd(speech->object + SPEECH_WAITED) != DRAW_NOW)
        speech->step = SPEECH_ASKED;
    speech_step(speech);
}

static int has_symbols(uint32_t address, uint32_t size) {
    const uint8_t *text = (const uint8_t *)SR_HOST(address);
    for (uint32_t k = 0; k + 1 < size && text[k]; k++)
        if (text[k] == 0x83 && text[k + 1] >= 2 && text[k + 1] <= 5) return 1;
    return 0;
}

static void redraw_text_at(uint32_t address) {
    for (int i = 0; i < s_speech_count; i++)
        if (address + LONGEST_LINE > s_speech[i].text &&
            address < s_speech[i].text + s_speech[i].size)
            redraw_speech(&s_speech[i]);
    for (int i = 0; i < s_box_count; i++) {
        /* A longer text may have been there before: what is left of it is not shown. */
        const char *text = (const char *)SR_HOST(s_boxes[i].text);
        if (address >= s_boxes[i].text &&
            address - s_boxes[i].text < strnlen(text, s_boxes[i].size)) redraw_box(&s_boxes[i]);
    }
}

static void redraw_symbols(void) {
    for (int i = 0; i < s_box_count; i++)
        if (has_symbols(s_boxes[i].text, s_boxes[i].size)) redraw_box(&s_boxes[i]);
    for (int i = 0; i < s_speech_count; i++)
        if (has_symbols(s_speech[i].text, s_speech[i].size)) redraw_speech(&s_speech[i]);
}

/* The game's own words for a line that was copied after its buttons were put in. */
#define MAX_KNOWN_LINES 1024
static struct { int length; char original[LONGEST_LINE]; } s_originals[MAX_KNOWN_LINES];
static int s_original_count;

static void remember(const Line *line) {
    if (!memcmp(line->original, line->written, (size_t)line->length)) return;
    for (int i = 0; i < s_original_count; i++)
        if (s_originals[i].length == line->length &&
            !memcmp(s_originals[i].original, line->original, (size_t)line->length)) return;
    if (s_original_count == MAX_KNOWN_LINES) return;
    s_originals[s_original_count].length = line->length;
    memcpy(s_originals[s_original_count++].original, line->original, (size_t)line->length);
}

/* The copy may be from when another device was in use. */
static int words_for_any_device(const char *original, const char *text, size_t length) {
    static const int devices[][2] = {
        {SR_DEVICE_KEYBOARD, 0}, {SR_DEVICE_MOUSE, 0}, {SR_DEVICE_GAMEPAD, SR_PAD_STYLE_GENERIC},
        {SR_DEVICE_GAMEPAD, SR_PAD_STYLE_XBOX}, {SR_DEVICE_GAMEPAD, SR_PAD_STYLE_PLAYSTATION},
        {SR_DEVICE_GAMEPAD, SR_PAD_STYLE_NINTENDO}};
    char words[LONGEST_LINE];
    int same = 0;
    for (size_t i = 0; i < sizeof(devices) / sizeof(devices[0]) && !same; i++) {
        s_asked_device = devices[i][0];
        s_asked_style = devices[i][1];
        same = mga2_button_words(original, length, words) && !memcmp(words, text, length);
    }
    s_asked_device = -1;
    return same;
}

static const char *original_of(const char *text, int length) {
    for (int i = 0; i < s_original_count; i++)
        if (s_originals[i].length == length &&
            words_for_any_device(s_originals[i].original, text, (size_t)length))
            return s_originals[i].original;
    return NULL;
}

static void write_line(Line *line) {
    char *live = (char *)SR_HOST(line->address);
    char next[LONGEST_LINE];
    if (!mga2_button_words(line->original, (size_t)line->length, next))
        memcpy(next, line->original, (size_t)line->length);
    memcpy(line->written, next, (size_t)line->length);
    remember(line);
    if (!memcmp(live, next, (size_t)line->length)) return;
    memcpy(live, next, (size_t)line->length);
    redraw_text_at(line->address);
}

static int line_character(uint8_t c) {      /* text, or the second half of a symbol */
    return (c >= ' ' && c != '|') || (c >= 2 && c <= 8);
}

static void found_words(uint32_t at) {
    uint32_t start = at, end = at;
    const uint8_t *ram = (const uint8_t *)SR_HOST(0x08800000u) - 0x08800000u;
    while (start > 0x08800000u && at - start < LONGEST_LINE && line_character(ram[start - 1]))
        start--;
    while (end < 0x0a000000u && end - start < LONGEST_LINE && line_character(ram[end])) end++;
    if (end - start >= LONGEST_LINE) return;
    /* the title's words follow two bytes that are not text */
    if (end - start == 20 && ram[start] == 0x80) start += 2;
    /* a symbol at the end of the line above belongs to the "button" that starts this one */
    if (start == at && start > 0x08800003u && ram[start - 1] == '\n' && ram[start - 3] == 0x83 &&
        ram[start - 2] >= 2 && ram[start - 2] <= 5 && end - start + 3 < LONGEST_LINE) {
        start -= 3;
        for (int i = 0; i < s_line_count; i++)
            if (s_lines[i].address < start &&
                s_lines[i].address + (uint32_t)s_lines[i].length > start) {
                start += 3;                     /* part of a line that has its own */
                break;
            }
    }
    for (int i = 0; i < s_line_count; i++)
        if (s_lines[i].address == start) {
            if (s_lines[i].length == (int)(end - start) &&
                !memcmp(ram + start, s_lines[i].written, end - start)) return;
            s_lines[i] = s_lines[--s_line_count];
            break;
        }
    if (s_line_count == MAX_LINES) return;
    if (s_spare_letters)
        mga2_button_plain_symbols((uint8_t *)SR_HOST(0x08800000u) + (start - 0x08800000u),
                                  end - start);
    Line *line = &s_lines[s_line_count];
    line->address = start;
    line->length = (int)(end - start);
    memcpy(line->original, ram + start, end - start);
    s_line_count++;
    write_line(line);
}

static int known_line(uint32_t address, int length) {
    for (int i = 0; i < s_line_count; i++)
        if (s_lines[i].address == address && s_lines[i].length == length &&
            !memcmp(SR_HOST(address), s_lines[i].written, (size_t)length)) return 1;
    return 0;
}

/* A box may hold a copy that never had the PSP's words. Find those once for each new text. */
static void adopt_copies(Box box) {
    static struct { uint32_t text, sum; } seen[MAX_BOXES];
    static int next;
    const uint8_t *text = (const uint8_t *)SR_HOST(box.text);
    uint32_t size = 0, sum = 5381;
    while (size < box.size && text[size]) sum = sum * 33 + text[size++];
    for (int i = 0; i < MAX_BOXES; i++)
        if (seen[i].text == box.text && seen[i].sum == sum) return;
    seen[next].text = box.text;
    seen[next].sum = sum;
    next = (next + 1) % MAX_BOXES;
    for (uint32_t start = 0, end; start < size; start = end + 1) {
        for (end = start; end < size && line_character(text[end]);) end++;
        int length = (int)(end - start);
        if (length < 4 || length >= LONGEST_LINE || known_line(box.text + start, length)) continue;
        const char *original = original_of((const char *)text + start, length);
        if (!original || s_line_count == MAX_LINES) continue;
        Line *line = &s_lines[s_line_count++];
        line->address = box.text + start;
        line->length = length;
        memcpy(line->original, original, (size_t)length);
        write_line(line);
    }
}

/* Words put together from single letters. For new text the game stores the letters, then finds
 * each one's picture and place (0x088cff98, 0x088c9458). */
#define LAYOUT 0x40u
#define LAYOUT_PARTS 0x54u
#define PART_FLAGS 0x14u
#define PART_IS_TEXT 0x00080000u
#define PART_CHANGED 0x00800000u
#define PART_LETTERS 0x54u
#define LETTER_SIZE 0x18u
#define LETTER_TEXT 0x10u
#define PART_FONT 0x2cu
#define PART_ALPHABET 0x30u
#define PART_WIDTH 0x38u
#define PART_ALIGN 0x48u            /* 0 left, 1 right, 2 middle */
#define PART_SPACING 0x4au
#define LAYOUT_FONTS 0xd0u
#define FONT_SIZE 0x20u
#define FONT_ACROSS 0x10u           /* then down, and where the letters start in the picture */
#define LAYOUT_ALPHABETS 0xf4u
#define SYMBOL_SIZE 16u
#define MAX_LETTER_LINES 256

typedef struct {
    uint32_t letters;
    int length, names_none;         /* how many originals it was compared with, if no button */
    char original[LONGEST_LINE], written[LONGEST_LINE];
} LetterLine;
static LetterLine s_letter_lines[MAX_LETTER_LINES];
static int s_letter_line_count, s_letters_refresh;

static int rd16(uint32_t address) {
    int16_t value = 0;
    if (!(address & 1u) && in_ram(address, 2)) memcpy(&value, SR_HOST(address), sizeof(value));
    return value;
}

static void wr16(uint32_t address, int value) {
    int16_t half = (int16_t)value;
    if (!(address & 1u) && in_ram(address, 2)) memcpy(SR_HOST(address), &half, sizeof(half));
}

static int in_picture(uint32_t at, uint32_t font, uint32_t axis) {
    float place = (float)(uint16_t)rd16(at) / 65535.0f * (float)rd(font + FONT_ACROSS + axis) +
                  (float)rd(font + FONT_ACROSS + 8u + axis);
    return (int)(place * 16.0f + 0.5f);
}

/* Give a single line of letters its new pictures and places. 0 if the font is not all there. */
static int place_letters(uint32_t layout, uint32_t part, uint32_t letters, const char *text,
                         int length) {
    uint32_t font_number = rd(part + PART_FONT), alphabet_number = rd(part + PART_ALPHABET);
    uint32_t alphabets = rd(layout + LAYOUT_ALPHABETS + 4u), symbols[LONGEST_LINE];
    int across = 0, spacing = rd16(part + PART_SPACING), align = rd16(part + PART_ALIGN);
    if (!font_number || font_number > rd(layout + LAYOUT_FONTS + 4u) || !alphabet_number ||
        alphabet_number > rd(layout + LAYOUT_ALPHABETS)) return 0;
    uint32_t font = rd(layout + LAYOUT_FONTS) + (font_number - 1u) * FONT_SIZE;
    uint32_t alphabet = rd(alphabets + (alphabet_number - 1u) * 4u);
    uint32_t count = (uint16_t)rd16(alphabet + 4u);
    if (!in_ram(font, FONT_SIZE) || !in_ram(alphabet, 8u + count * SYMBOL_SIZE)) return 0;
    for (int i = 0; i < length; i++) {
        uint32_t k = 0, symbol = alphabet + 8u;
        while (k < count && rd(symbol + 12u) != (uint8_t)text[i]) k++, symbol += SYMBOL_SIZE;
        if (k == count) return 0;
        symbols[i] = symbol;
        across += rd16(symbol) + spacing;
    }
    int x = align == 1 ? rd16(part + PART_WIDTH) - (across - spacing)
          : align == 2 ? rd16(part + PART_WIDTH) / 2 - (across - spacing) / 2 : 0;
    for (int i = 0; i < length; i++) {
        uint32_t at = letters + (uint32_t)i * LETTER_SIZE, symbol = symbols[i];
        wr16(at, x);
        wr16(at + 4u, rd16(symbol));
        wr16(at + 6u, rd16(symbol + 2u));
        wr16(at + 8u, in_picture(symbol + 4u, font, 0));
        wr16(at + 10u, in_picture(symbol + 8u, font, 4));
        wr16(at + 12u, in_picture(symbol + 6u, font, 0));
        wr16(at + 14u, in_picture(symbol + 10u, font, 4));
        wr(at + LETTER_TEXT, (uint8_t)text[i]);
        x += rd16(symbol) + spacing;
    }
    return 1;
}

static void letter_line(uint32_t layout, uint32_t part) {
    uint32_t text = rd(part + PART_LETTERS), letters = rd(text + 4u);
    int length = (int)(rd(text + 8u) >> 16);
    char now[LONGEST_LINE], next[LONGEST_LINE];
    if (!text || length < 4 || length >= LONGEST_LINE || (letters & 3u) ||
        !in_ram(letters, (uint32_t)length * LETTER_SIZE)) return;
    for (int i = 0; i < length; i++) {
        uint32_t letter = rd(letters + (uint32_t)i * LETTER_SIZE + LETTER_TEXT);
        if (letter < ' ' || letter > 126) return;       /* one plain letter each */
        now[i] = (char)letter;
    }
    LetterLine *line = NULL;
    for (int i = 0; i < s_letter_line_count && !line; i++)
        if (s_letter_lines[i].letters == letters) line = &s_letter_lines[i];
    int same = line && line->length == length && !memcmp(line->written, now, (size_t)length);
    if (same && line->names_none && line->names_none == s_original_count + 1) return;
    if (same && !line->names_none && !s_letters_refresh) return;
    if (same && line->names_none) same = 0;
    if (!same) {
        const char *original = original_of(now, length);
        int none = !original && !mga2_button_words(now, (size_t)length, next);
        if (!line) {
            if (s_letter_line_count == MAX_LETTER_LINES) s_letter_line_count = 0;
            line = &s_letter_lines[s_letter_line_count++];
        }
        line->letters = letters;
        line->length = length;
        line->names_none = none ? s_original_count + 1 : 0;
        memcpy(line->original, original ? original : now, (size_t)length);
        memcpy(line->written, now, (size_t)length);
        if (none) return;
    }
    if (!mga2_button_words(line->original, (size_t)length, next))
        memcpy(next, line->original, (size_t)length);
    if (rd16(part + PART_ALIGN) == 0) {     /* it starts where the game's own words did */
        int blank = 0;
        while (blank < length && next[blank] == ' ' && line->original[blank] != ' ') blank++;
        memmove(next, next + blank, (size_t)(length - blank));
        memset(next + length - blank, ' ', (size_t)blank);
    }
    memcpy(line->written, now, (size_t)length);
    if (!memcmp(next, now, (size_t)length) ||
        !place_letters(layout, part, letters, next, length)) return;
    memcpy(line->written, next, (size_t)length);
    wr(part + PART_FLAGS, rd(part + PART_FLAGS) | PART_CHANGED);
}

static void letter_lines(uint32_t task) {
    uint32_t layout = rd(task + LAYOUT), count = rd(layout + LAYOUT_PARTS);
    uint32_t parts = rd(layout + LAYOUT_PARTS + 12u);
    if (rd(task + 4u) == TEXT_BOX || !layout || !count || count > 2048u ||
        !in_ram(parts, count * 4u + 4u)) return;
    for (uint32_t i = 1; i <= count; i++) {
        uint32_t part = rd(parts + i * 4u), flags = rd(part + PART_FLAGS);
        if ((flags & 15u) == 10u && (flags & PART_IS_TEXT)) letter_line(layout, part);
    }
}

/* Text comes and goes with each part of the game, so look for new text all the time, a little
 * at a time: once round every hundred pictures. */
static void find_words_in(uint32_t from, uint32_t end) {
    const uint8_t *ram = (const uint8_t *)SR_HOST(0x08800000u) - 0x08800000u;
    for (uint32_t a = from; a < end - 4; a++) {
        if (ram[a] == 0x83 && s_spare_letters)
            plain_symbol((uint8_t *)SR_HOST(0x08800000u), 0x01800000u, a - 0x08800000u);
        if (ram[a + 1] != 't' && ram[a + 1] != 'T') continue;
        uint32_t word;
        memcpy(&word, ram + a, 4);
        if (word == 0x6f747475u || word == 0x4f545455u) found_words(a);     /* utto, UTTO */
        else if (word == 0x63697473u && a > 0x08800010u &&                  /* analog stic */
                 !memcmp(ram + a - 6, "nalog ", 6)) found_words(a);
    }
}

static void find_words(void) {
    static uint32_t s_at = 0x08800000u;
    uint32_t end = s_at + SCAN_BYTES;
    find_words_in(s_at, end);
    s_at = end - 8 < 0x0a000000u - 16 ? end - 8 : 0x08800000u;
    if (s_at + SCAN_BYTES > 0x0a000000u) s_at = 0x0a000000u - SCAN_BYTES;
    if (end >= 0x0a000000u) s_at = 0x08800000u;
}

static uint32_t buttons_signature(void) {
    uint32_t signature = 5381;
    const SrInputConfig *config = sr_input_config_get();
    for (int i = 0; i < SR_INPUT_ACTIONS; i++) {
        Shown shown = shown_for(i);
        signature = signature * 33 + (uint32_t)(shown.device * 1024 + shown.value * 8 + shown.style);
    }
    for (int i = 0; config && i < SR_INPUT_ANALOG_DIRECTIONS; i++)
        signature = signature * 33 + (uint32_t)config->analog_keyboard[i].values[0];
    return signature;
}

void mga2_button_icons_step(void) {
    static uint32_t shown;
    static int frames, registered;
    if (!registered) {
        registered = 1;
        sr_mga2_card_mod_set_icons(mga2_icon_picture);
    }
    uint32_t now = buttons_signature();
    int changed = now != shown;
    s_box_count = 0;
    each_task(note_box);
    note_speech();
    for (int i = 0; i < s_speech_count; i++) speech_step(&s_speech[i]);
    if (changed) {
        const uint8_t *ram = (const uint8_t *)SR_HOST(0x08800000u) - 0x08800000u;
        shown = now;
        for (int i = 0; i < s_line_count;) {
            Line *line = &s_lines[i];
            if (memcmp(ram + line->address, line->written, (size_t)line->length)) {
                *line = s_lines[--s_line_count];     /* other text is there now */
                continue;
            }
            write_line(line);
            i++;
        }
        frames = 0;
    }
    if (frames++ % 30 == 0) update_fonts();
    if (changed) redraw_symbols();
    for (int i = 0; i < s_box_count; i++) {
        if (s_boxes[i].size > 4) find_words_in(s_boxes[i].text, s_boxes[i].text + s_boxes[i].size);
        adopt_copies(s_boxes[i]);
    }
    for (int i = 0; i < s_speech_count; i++)
        if (s_speech[i].size > 4) {
            find_words_in(s_speech[i].text, s_speech[i].text + s_speech[i].size);
            adopt_copies((Box){0, s_speech[i].text, s_speech[i].size});
        }
    find_words();
    s_letters_refresh = changed;
    if (changed || frames % 8 == 0) each_task(letter_lines);
}

const uint8_t *mga2_button_icon_mask(int device, int value, int style) {
    return mask_for((Shown){device, value, style});
}
