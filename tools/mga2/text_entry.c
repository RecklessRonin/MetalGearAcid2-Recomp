/* The game's text entry. See text_entry.h. */
#include "text_entry.h"

#include "button_icons.h"
#include "input_config.h"
#include "letters.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

#define BUTTON_START 0x0008u
#define BUTTON_UP 0x0010u
#define BUTTON_RIGHT 0x0020u
#define BUTTON_DOWN 0x0040u
#define BUTTON_LEFT 0x0080u
#define BUTTON_CIRCLE 0x2000u
#define BUTTON_CROSS 0x4000u

#define LIMIT_MAX 63
#define PROMPT_MAX 64

/* Keys that are not a character. */
enum { KEY_SHIFT = 1, KEY_DELETE, KEY_OK, KEY_CANCEL };

typedef struct {
    char key;
    float left, top, width;
    int row;
} Key;

#define KEY_HEIGHT 24.0f
#define KEY_STEP 27.0f
#define KEYS_TOP 104.0f
#define KEYS_MAX 64

static struct {
    int open, state, limit, shifted, browsing, here, pointed, blink;
    uint32_t kinds;
    char prompt[PROMPT_MAX], text[LIMIT_MAX + 1];
    Key keys[KEYS_MAX];
    int count;
} s_entry;

/* ---- what may be typed ---- */

static int is_kind(char c, uint32_t kind) {
    switch (kind) {
    case TEXT_DIGITS: return c >= '0' && c <= '9';
    case TEXT_LOWER: return c >= 'a' && c <= 'z';
    case TEXT_UPPER: return c >= 'A' && c <= 'Z';
    default:
        return c >= ' ' && c <= '~' && !is_kind(c, TEXT_DIGITS) && !is_kind(c, TEXT_LOWER) &&
               !is_kind(c, TEXT_UPPER);
    }
}

static int allowed(char c) {
    for (uint32_t kind = TEXT_DIGITS; kind <= TEXT_UPPER; kind <<= 1)
        if (s_entry.kinds & kind && is_kind(c, kind)) return 1;
    return 0;
}

/* A letter that is only wrong in its case is put right. */
static char accepted(char c) {
    if (allowed(c)) return c;
    if (is_kind(c, TEXT_LOWER) && allowed((char)(c - 'a' + 'A'))) return (char)(c - 'a' + 'A');
    if (is_kind(c, TEXT_UPPER) && allowed((char)(c - 'A' + 'a'))) return (char)(c - 'A' + 'a');
    return 0;
}

static void add(char c) {
    size_t length = strlen(s_entry.text);
    c = accepted(c);
    if (!c || length >= (size_t)s_entry.limit) return;
    s_entry.text[length] = c;
    s_entry.text[length + 1] = 0;
}

static void take_back(void) {
    size_t length = strlen(s_entry.text);
    if (length) s_entry.text[length - 1] = 0;
}

/* ---- the keys ---- */

static void row_of_keys(const char *letters, int row, float step) {
    int count = 0;
    for (const char *c = letters; *c; c++) count += accepted(*c) != 0;
    float left = 240.0f - (step * (float)count - (step - KEY_HEIGHT)) / 2;
    for (; *letters; letters++) {
        if (!accepted(*letters)) continue;
        Key *key = &s_entry.keys[s_entry.count++];
        *key = (Key){*letters, left, KEYS_TOP + KEY_STEP * (float)row, KEY_HEIGHT, row};
        left += step;
    }
}

static void lay_out(void) {
    static const char *const letters[] = {"QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"};
    int both = s_entry.kinds & TEXT_LOWER && s_entry.kinds & TEXT_UPPER, row = 0;
    s_entry.count = 0;
    if (s_entry.kinds & TEXT_DIGITS) row_of_keys("1234567890", row++, KEY_STEP);
    if (s_entry.kinds & (TEXT_LOWER | TEXT_UPPER))
        for (int i = 0; i < 3; i++) {
            char line[12];
            snprintf(line, sizeof(line), "%s", letters[i]);
            for (char *c = line; *c; c++)
                if (both ? !s_entry.shifted : !(s_entry.kinds & TEXT_UPPER))
                    *c = (char)(*c - 'A' + 'a');
            row_of_keys(line, row++, KEY_STEP);
        }
    if (s_entry.kinds & TEXT_SYMBOLS && row < 5) row_of_keys(".-_/:!?'&@", row++, KEY_STEP);
    static const struct { char key; float width; } last[] = {
        {KEY_SHIFT, 56}, {' ', 56}, {KEY_DELETE, 64}, {KEY_CANCEL, 64}, {KEY_OK, 56}};
    float width = -4;
    for (int pass = 0; pass < 2; pass++) {
        float left = 240.0f - width / 2;
        for (int i = 0; i < 5; i++) {
            if ((last[i].key == KEY_SHIFT && !both) ||
                (last[i].key == ' ' && !(s_entry.kinds & TEXT_SYMBOLS)))
                continue;
            if (!pass) width += last[i].width + 4;
            else {
                s_entry.keys[s_entry.count++] =
                    (Key){last[i].key, left, KEYS_TOP + KEY_STEP * (float)row + 3, last[i].width,
                          row};
                left += last[i].width + 4;
            }
        }
    }
}

static int find_key(char key) {
    for (int i = 0; i < s_entry.count; i++)
        if (s_entry.keys[i].key == key) return i;
    return 0;
}

static void press(char key) {
    switch (key) {
    case KEY_SHIFT:
        s_entry.shifted = !s_entry.shifted;
        lay_out();
        break;
    case KEY_DELETE: take_back(); break;
    case KEY_OK: s_entry.state = TEXT_DONE; break;
    case KEY_CANCEL: s_entry.state = TEXT_CANCELLED; break;
    default: add(key); break;
    }
}

static float middle(const Key *key) {
    return key->left + key->width / 2;
}

static void move(int across, int down) {
    const Key *here = &s_entry.keys[s_entry.here];
    int rows = s_entry.keys[s_entry.count - 1].row + 1;
    int row = (here->row + down + rows) % rows, best = s_entry.here;
    if (across) {
        int next = s_entry.here + across;
        if (next < 0 || next >= s_entry.count || s_entry.keys[next].row != here->row)
            while (s_entry.keys[best].row == here->row) {       /* round to the other end */
                next = best;
                best -= across;
                if (best < 0 || best >= s_entry.count) break;
            }
        s_entry.here = next;
        return;
    }
    float nearest = 1000;
    for (int i = 0; i < s_entry.count; i++) {
        float away = middle(&s_entry.keys[i]) - middle(here);
        if (away < 0) away = -away;
        if (s_entry.keys[i].row != row || away >= nearest) continue;
        nearest = away;
        best = i;
    }
    s_entry.here = best;
}

/* ---- input and drawing ---- */

static void typed(int c) {
    switch (c) {
    case SR_TYPED_LEFT: move(-1, 0); break;
    case SR_TYPED_RIGHT: move(1, 0); break;
    case SR_TYPED_UP: move(0, -1); break;
    case SR_TYPED_DOWN: move(0, 1); break;
    case SR_TYPED_DELETE:
        s_entry.browsing = 0;
        take_back();
        return;
    case SR_TYPED_ENTER:            /* the key the arrows went to, or done */
        press(s_entry.browsing ? s_entry.keys[s_entry.here].key : KEY_OK);
        return;
    case SR_TYPED_ESCAPE: press(KEY_CANCEL); return;
    default:
        s_entry.browsing = 0;
        if (c >= ' ' && c <= '~') {
            add((char)c);
            for (int i = 0; i < s_entry.count; i++)     /* show the key that was typed */
                if (accepted((char)c) && s_entry.keys[i].key == accepted((char)c))
                    s_entry.here = i;
        }
        return;
    }
    s_entry.browsing = 1;
}

static int key_at(float x, float y) {
    for (int i = 0; i < s_entry.count; i++) {
        const Key *key = &s_entry.keys[i];
        if (x >= key->left && x < key->left + key->width && y >= key->top &&
            y < key->top + KEY_HEIGHT)
            return i;
    }
    return -1;
}

static void step(void *context, const UiInput *input) {
    (void)context;
    int c, over = key_at(input->x, input->y);
    uint32_t pressed = input->buttons_pressed;
    s_entry.blink++;
    while (s_entry.state == TEXT_TYPING && (c = sr_input_typed()) != 0) typed(c);
    if (s_entry.state != TEXT_TYPING) return;
    if (input->moved && over >= 0) s_entry.here = over;
    if (input->pressed && over >= 0) {
        s_entry.here = over;
        press(s_entry.keys[over].key);
        return;
    }
    int across = !!(pressed & BUTTON_RIGHT) - !!(pressed & BUTTON_LEFT);
    int down = !!(pressed & BUTTON_DOWN) - !!(pressed & BUTTON_UP);
    if (across || down) move(across, across ? 0 : down);
    if (pressed & BUTTON_CIRCLE) press(s_entry.keys[s_entry.here].key);
    else if (pressed & BUTTON_START) press(KEY_OK);
    else if (pressed & BUTTON_CROSS)     /* goes back: a letter, or out. The right button, out. */
        press(s_entry.text[0] && sr_input_active_device(NULL) != SR_DEVICE_MOUSE ? KEY_DELETE
                                                                                  : KEY_CANCEL);
}

static const char *label_of(char key, char *one) {
    switch (key) {
    case KEY_SHIFT: return "SHIFT";
    case KEY_DELETE: return "DELETE";
    case KEY_OK: return "OK";
    case KEY_CANCEL: return "CANCEL";
    case ' ': return "SPACE";
    default:
        one[0] = key;
        one[1] = 0;
        return one;
    }
}

static void draw_text(float x, float y, float scale, uint32_t colour, const char *text) {
    if (mga2_letters_known(text)) mga2_letters_draw(x, y, scale, colour, text);
    else ui_text(x, y - 3 * scale, 470, 12 * scale, colour, text);
}

static float text_width(float scale, const char *text) {
    return mga2_letters_known(text) ? mga2_letters_width(scale, text)
                                    : ui_text_width(text, 12 * scale);
}

static void draw(void *context) {
    (void)context;
    ui_shade(0xb0000000u);
    ui_box(63, 19, 417, 253, UI_YELLOW);
    ui_box(64, 20, 416, 252, UI_PANEL);
    ui_box(64, 20, 416, 40, UI_YELLOW);
    ui_text(72, 21, 412, 18, UI_BLACK, s_entry.prompt);

    /* a place for every character that fits */
    float step = 300.0f / (float)s_entry.limit, left;
    int length = (int)strlen(s_entry.text);
    if (step > 24) step = 24;
    left = 240 - step * (float)s_entry.limit / 2;
    float scale = step >= 20 ? 2.5f : step >= 14 ? 2.0f : step / 8;
    for (int i = 0; i < s_entry.limit; i++) {
        float x = left + step * (float)i;
        int next = i == length;
        char one[2] = {i < length ? s_entry.text[i] : 0, 0};
        ui_box(x + 1, 88, x + step - 1, next ? 91.0f : 90.0f,
               next && s_entry.blink / 30 % 2 == 0 ? UI_YELLOW : UI_GREY);
        if (one[0])
            draw_text(x + (step - text_width(scale, one)) / 2, 62, scale, UI_WHITE, one);
    }
    char how[96], ok[24];
    snprintf(ok, sizeof(ok), "%s", mga2_button_icon_name(SR_INPUT_START));
    if (sr_input_active_device(NULL) == SR_DEVICE_GAMEPAD)
        snprintf(how, sizeof(how), "%s: OK", *ok ? ok : "Start");
    else snprintf(how, sizeof(how), "Type, or click the letters.  Enter: OK   Esc: cancel");
    ui_text(72, 42, 412, 13, 0xffc0c0c0u, how);

    for (int i = 0; i < s_entry.count; i++) {
        const Key *key = &s_entry.keys[i];
        char one[2];
        const char *label = label_of(key->key, one);
        int here = i == s_entry.here, wide = label != one;
        float size = wide ? 1.25f : 2.0f;
        ui_box(key->left, key->top, key->left + key->width, key->top + KEY_HEIGHT,
               here ? UI_YELLOW : UI_GREY);
        ui_box(key->left + 1, key->top + 1, key->left + key->width - 1,
               key->top + KEY_HEIGHT - 1, here ? UI_YELLOW : 0xff282828u);
        draw_text(key->left + (key->width - text_width(size, label)) / 2,
                  key->top + (KEY_HEIGHT - 7 * size) / 2, size, here ? UI_BLACK : UI_WHITE,
                  label);
    }
}

static void close_entry(void) {
    s_entry.open = 0;
    sr_input_set_typing(0);
    ui_close();
}

int mga2_text_entry(const char *prompt, const char *initial, uint32_t kinds, int limit,
                    char *out) {
    static const UiCanvas canvas = {step, draw, NULL};
    if (!s_entry.open) {
        if (ui_active()) return TEXT_TYPING;        /* another screen first */
        memset(&s_entry, 0, sizeof(s_entry));
        s_entry.open = 1;
        s_entry.kinds = kinds & 0xfu ? kinds & 0xfu : 0xfu;
        /* The game asks for capitals only, but one of its passwords has a digit. */
        if (s_entry.kinds == TEXT_UPPER) s_entry.kinds |= TEXT_DIGITS;
        s_entry.limit = limit < 1 ? 1 : limit > LIMIT_MAX ? LIMIT_MAX : limit;
        s_entry.shifted = !(s_entry.kinds & TEXT_LOWER);
        snprintf(s_entry.prompt, sizeof(s_entry.prompt), "%s", prompt);
        for (; *initial; initial++) add(*initial);
        lay_out();
        s_entry.here = find_key(s_entry.kinds & TEXT_UPPER && s_entry.shifted ? 'Q' : 'q');
        sr_input_set_typing(1);
        ui_open_canvas(&canvas);
    }
    if (s_entry.state == TEXT_TYPING) return TEXT_TYPING;
    int state = s_entry.state;
    if (state == TEXT_DONE) memcpy(out, s_entry.text, strlen(s_entry.text) + 1);
    close_entry();
    return state;
}
