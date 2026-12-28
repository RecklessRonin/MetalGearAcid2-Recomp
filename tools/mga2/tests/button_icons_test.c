/* The player's buttons in the game's pictures, letters and words. */
#include "button_icons.h"

#include "input_config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint8_t *g_mem;
uint8_t g_scratchpad[0x4000];
void sr_mga2_card_mod_set_icons(
    const IconPicture *(*find)(const uint8_t *indices, int width, int height)) { (void)find; }

static int failures;

static void check_text(const char *what, const char *got, const char *expected) {
    if (!strcmp(got, expected)) return;
    fprintf(stderr, "FAIL: %s: got '%s', expected '%s'\n", what, got, expected);
    failures++;
}

static void words(const char *line, const char *expected) {
    char out[97] = "";
    size_t length = strlen(line);
    memcpy(out, line, length);
    mga2_button_words(line, length, out);
    if (strlen(out) != length) {
        fprintf(stderr, "FAIL: '%s' changed length\n", line);
        failures++;
    }
    for (size_t end = strlen(out); end && out[end - 1] == ' ';) out[--end] = 0;
    check_text(line, out, expected);
}

static void symbols(const char *text, const char *expected) {
    char line[128];
    size_t size = strlen(text) + 1;
    memcpy(line, text, size);
    mga2_button_plain_symbols((uint8_t *)line, size);
    check_text("symbols", line, expected);
}

static void draw_all(const char *path) {        /* for looking at: button_icons_tests out.pgm */
    FILE *file = fopen(path, "wb");
    if (!file) return;
    static const int items[][3] = {
        {0, SR_KEY_ENTER, 0}, {0, SR_KEY_BACKSPACE, 0}, {0, SR_KEY_TAB, 0}, {0, SR_KEY_SPACE, 0},
        {0, 'Q', 0}, {0, 'W', 0}, {0, SR_KEY_LEFT_SHIFT, 0}, {0, SR_KEY_LEFT, 0},
        {0, SR_KEY_F12, 0}, {0, SR_KEY_NUMPAD_5, 0}, {1, SR_MOUSE_LEFT, 0}, {1, SR_MOUSE_RIGHT, 0},
        {1, SR_MOUSE_MIDDLE, 0}, {1, SR_MOUSE_X1, 0}, {2, SR_PAD_SOUTH, 1}, {2, SR_PAD_EAST, 1},
        {2, SR_PAD_WEST, 1}, {2, SR_PAD_NORTH, 1}, {2, SR_PAD_LEFT_SHOULDER, 1},
        {2, SR_PAD_SOUTH, 2}, {2, SR_PAD_EAST, 2}, {2, SR_PAD_WEST, 2}, {2, SR_PAD_NORTH, 2},
        {2, SR_PAD_RIGHT_SHOULDER, 2}, {2, SR_PAD_SOUTH, 3}, {2, SR_PAD_NORTH, 3},
        {2, SR_PAD_SOUTH, 0}, {2, SR_PAD_NORTH, 0}, {2, SR_PAD_DPAD_UP, 0}, {2, SR_PAD_START, 2}};
    enum { COUNT = sizeof(items) / sizeof(items[0]) };
    fprintf(file, "P5\n%d %d\n255\n", ICON_SIZE * 10, ICON_SIZE * ((COUNT + 9) / 10));
    for (int row = 0; row < (COUNT + 9) / 10; row++)
        for (int y = 0; y < ICON_SIZE; y++)
            for (int i = 0; i < 10; i++) {
                const int *item = items[(row * 10 + i) % COUNT];
                fwrite(mga2_button_icon_mask(item[0], item[1], item[2]) + y * ICON_SIZE,
                       1, ICON_SIZE, file);
            }
    fclose(file);
}

/* ---- text that is on screen when the player picks up something else ---- */

static void put(uint32_t address, uint32_t value) {
    memcpy(g_mem + (address - 0x08000000u), &value, sizeof(value));
}

static uint32_t get(uint32_t address) {
    uint32_t value;
    memcpy(&value, g_mem + (address - 0x08000000u), sizeof(value));
    return value;
}

static void check_number(const char *what, uint32_t got, uint32_t expected) {
    if (got == expected) return;
    fprintf(stderr, "FAIL: %s: got %x, expected %x\n", what, got, expected);
    failures++;
}

enum { BOX = 0x09000000, TITLE = 0x09001000, LAYOUT = 0x09002000, PART = 0x09003000,
       SPEECH = 0x0900a000, SAID = 0x0900c000,
       LETTERS = 0x09004000, FONT = 0x09005000, ALPHABET = 0x09006000, TEXT = 0x09008000 };

static void title_reads(const char *expected) {
    char now[19] = "";
    for (int i = 0; i < 18; i++) now[i] = (char)get(LETTERS + 24u * i + 16u);
    for (int end = 18; end && now[end - 1] == ' ';) now[--end] = 0;
    check_text("the title", now, expected);
}

static void text_on_screen(void) {
    const char *title = "PRESS START BUTTON", *page = "Warning\nSTART button: stop";
    g_mem = calloc(1, 0x02000000);
    if (!g_mem) { failures++; return; }
    for (uint32_t list = 0x08a79560u; list <= 0x08a79890u; list += 0x110u) put(list, list);
    put(0x08a79890u, BOX);
    put(BOX, TITLE); put(BOX + 4, 0x08987b8cu); put(BOX + 0x0c, 0x24); put(BOX + 0x50, TEXT);
    put(BOX + 0x54, 64);
    memcpy(g_mem + (TEXT - 0x08000000), page, strlen(page));
    put(TITLE, 0x08a79890u); put(TITLE + 4, 0x09a13f38u); put(TITLE + 0x40, LAYOUT);
    put(LAYOUT + 0x54, 1); put(LAYOUT + 0x60, LAYOUT + 0x100); put(LAYOUT + 0x104, PART);
    put(LAYOUT + 0xd0, FONT); put(LAYOUT + 0xd4, 1);
    put(LAYOUT + 0xf4, 1); put(LAYOUT + 0xf8, LAYOUT + 0x180); put(LAYOUT + 0x180, ALPHABET);
    put(FONT + 0x10, 0x120); put(FONT + 0x14, 0x30);
    put(ALPHABET + 4, 96);
    for (uint32_t i = 0; i < 96; i++) {
        put(ALPHABET + 8 + 16 * i, 0x01000080);         /* 8 by 16, in 1/16 */
        put(ALPHABET + 8 + 16 * i + 4, i);
        put(ALPHABET + 8 + 16 * i + 12, ' ' + i);
    }
    put(ALPHABET + 8 + 16 * ('P' - ' ') + 4, 0x871c8000u);   /* the game's own P */
    put(ALPHABET + 8 + 16 * ('P' - ' ') + 8, 0xaaaa5555u);
    put(PART + 0x14, 0x1a4e000a); put(PART + 0x2c, 1); put(PART + 0x30, 1);
    put(PART + 0x54, PART + 0x100); put(PART + 0x104, LETTERS); put(PART + 0x108, 0x00120012);
    for (int i = 0; i < 18; i++) put(LETTERS + 24u * i + 16u, (uint8_t)title[i]);

    /* someone talking, with all of it typed already */
    put(0x08a80fecu, SPEECH); put(SPEECH + 8, SPEECH + 0x20);
    put(SPEECH + 0x24, 0x400); put(SPEECH + 0x30, SPEECH + 0x100);
    put(SPEECH + 0x100 + 0x2c, 0x08910b2cu); put(SPEECH + 0x100 + 0x1c8, 64);
    put(SPEECH + 0x100 + 0x21c, SAID);
    strcpy((char *)g_mem + (SAID - 0x08000000), "Then press the\n\x83\x02 button.");
    mga2_button_icons_step();
    put(SPEECH + 0x100 + 0x1f0, 0);
    mga2_button_icons_step();
    put(SPEECH + 0x100 + 0x1f0, 0);
    put(SPEECH + 0x100 + 0x21c, 0); put(SPEECH + 0x100 + 0x350, 0x11111111);
    mga2_button_icons_step();
    check_number("what is said is left alone", get(SPEECH + 0x100 + 0x350), 0x11111111);
    sr_input_note_device(SR_DEVICE_MOUSE, 0);
    mga2_button_icons_step();
    check_number("what is said is typed again", get(SPEECH + 0x100 + 0x21c), SAID);
    check_number("in an empty picture", get(SPEECH + 0x100 + 0x350), 0);
    check_text("what is said", (char *)g_mem + (SAID - 0x08000000) + 15, "\x83\x02 button.");
    /* a change while the game is half way through the letters waits until it is done */
    sr_input_note_device(SR_DEVICE_GAMEPAD, SR_PAD_STYLE_XBOX);
    put(SPEECH + 0x100 + 0x1f0, 1010); put(SPEECH + 0x100 + 0x350, 0x22222222);
    mga2_button_icons_step();
    check_number("the letters are left alone", get(SPEECH + 0x100 + 0x350), 0x22222222);
    put(SPEECH + 0x100 + 0x1f0, 0); put(SPEECH + 0x100 + 0x21c, 0);
    mga2_button_icons_step();
    check_number("then they are typed again", get(SPEECH + 0x100 + 0x21c), SAID);
    check_number("in an empty picture too", get(SPEECH + 0x100 + 0x350), 0);
    put(SPEECH + 0x100 + 0x21c, 0);             /* the game lets go of it after its last drawing */
    mga2_button_icons_step();
    check_number("until the game begins", get(SPEECH + 0x100 + 0x21c), SAID);
    put(SPEECH + 0x100 + 0x1f0, 1010);
    mga2_button_icons_step();
    put(SPEECH + 0x100 + 0x1f0, 0); put(SPEECH + 0x100 + 0x21c, 0);
    mga2_button_icons_step();
    check_number("once", get(SPEECH + 0x100 + 0x21c), 0);

    sr_input_note_device(SR_DEVICE_KEYBOARD, 0);
    for (int i = 0; i < 9; i++) mga2_button_icons_step();
    check_text("what is said", (char *)g_mem + (SAID - 0x08000000) + 15, "\x83\x02 key.   ");

    /* the next thing said is a copy made while the keyboard was in use */
    sr_input_note_device(SR_DEVICE_GAMEPAD, SR_PAD_STYLE_XBOX);
    mga2_button_icons_step();
    strcpy((char *)g_mem + (SAID + 0x100 - 0x08000000), "Then press the\n\x83\x02 key.   ");
    put(SPEECH + 0x100 + 0x21c, SAID + 0x100);
    mga2_button_icons_step();
    check_text("a copy", (char *)g_mem + (SAID + 0x100 - 0x08000000) + 15, "\x83\x02 button.");
    sr_input_note_device(SR_DEVICE_KEYBOARD, 0);
    for (int i = 0; i < 9; i++) mga2_button_icons_step();
    check_text("a copy", (char *)g_mem + (SAID + 0x100 - 0x08000000) + 15, "\x83\x02 key.   ");

    title_reads("PRESS TAB KEY");
    check_number("the title's letters are drawn again", get(PART + 0x14) & 0x00800000u, 0x00800000u);
    check_number("P stands first", get(LETTERS), 0);
    check_number("P in the game's picture, left and top", get(LETTERS + 8), 0x01000900);
    check_number("P in the game's picture, right and bottom", get(LETTERS + 12), 0x02000980);
    check_number("the next letter follows", get(LETTERS + 24), 0x80);
    check_text("the page", (char *)g_mem + (TEXT - 0x08000000) + 8, "Tab key: stop     ");
    check_number("the page is drawn again", get(BOX + 0x4c), 1);
    check_number("the page is awake", get(BOX + 0x0c), 4);
    check_number("the page is not put away first", get(BOX + 0x48), 1);

    put(BOX + 0x48, 0); put(BOX + 0x4c, 0); put(BOX + 0x0c, 0x24); put(PART + 0x14, 0x1a4e000a);
    for (int i = 0; i < 9; i++) mga2_button_icons_step();
    check_number("the page is left alone", get(BOX + 0x4c), 0);
    check_number("the title is left alone", get(PART + 0x14), 0x1a4e000a);

    sr_input_note_device(SR_DEVICE_MOUSE, 0);
    mga2_button_icons_step();
    title_reads("CLICK TO START");
    sr_input_note_device(SR_DEVICE_GAMEPAD, SR_PAD_STYLE_XBOX);
    mga2_button_icons_step();
    title_reads("PRESS MENU BUTTON");
    check_text("the page", (char *)g_mem + (TEXT - 0x08000000) + 8, "Menu button: stop ");
    check_number("the page is drawn at once", get(BOX + 0x4c), 1);

    /* what is left of a longer text after a new one is no reason to draw that again */
    put(BOX + 0x48, 0); put(BOX + 0x4c, 0);
    memcpy(g_mem + (TEXT - 0x08000000), "End.", 5);
    sr_input_note_device(SR_DEVICE_KEYBOARD, 0);
    for (int i = 0; i < 9; i++) mga2_button_icons_step();
    check_number("other text is left alone", get(BOX + 0x4c), 0);
    check_number("other text stays", get(BOX + 0x48), 0);
    memcpy(g_mem + (TEXT - 0x08000000), page, strlen(page));
    sr_input_note_device(SR_DEVICE_GAMEPAD, SR_PAD_STYLE_XBOX);
    for (int i = 0; i < 9; i++) mga2_button_icons_step();
    /* new text the game has asked for itself goes the game's way */
    put(BOX + 0x48, 0); put(BOX + 0x4c, 1);
    sr_input_note_device(SR_DEVICE_KEYBOARD, 0);
    mga2_button_icons_step();
    check_number("new text is put away as ever", get(BOX + 0x48), 0);
    sr_input_note_device(SR_DEVICE_GAMEPAD, SR_PAD_STYLE_PLAYSTATION);
    mga2_button_icons_step();
    title_reads("PRESS OPTIONS");
    sr_input_note_device(SR_DEVICE_GAMEPAD, SR_PAD_STYLE_NINTENDO);
    mga2_button_icons_step();
    title_reads("PRESS + BUTTON");
}

int main(int argc, char **argv) {
    _putenv("SR_INPUT_CONFIG=0");
    if (!sr_input_init()) return 2;
    SrInputConfig *config = (SrInputConfig *)sr_input_config_get();
    if (argc > 1) draw_all(argv[1]);

    sr_input_note_device(SR_DEVICE_KEYBOARD, 0);
    check_text("keyboard confirm", mga2_button_icon_name(SR_INPUT_CIRCLE), "Enter");
    check_text("keyboard back", mga2_button_icon_name(SR_INPUT_CROSS), "Bksp");
    check_text("arrows stay as they are", mga2_button_icon_name(SR_INPUT_UP), "");
    words("SELECT button, you can switch", "Shift key, you can switch");
    words("START button:", "Tab key:");
    words("L button and R button:", "Q key and E key:");
    words("Analog stick: Rotate Perspective", "WASD keys: Rotate Perspective");
    words("Directional buttons:", "Arrow keys:");
    words("use the directional buttons to", "use the arrow keys to");
    words("Left/Right buttons:", "Left/Right keys:");
    words("\x83\x02 button: Make Selection", "\x83\x02 key: Make Selection");
    words("PRESS START BUTTON", "  PRESS TAB KEY");
    words("<C=3>The left button<C=0> and", "<C=3>The left key<C=0> and");
    words("Try <C=3>the up button<C=0> or <C=3>the down button<C=0>",
          "Try <C=3>the up key<C=0> or <C=3>the down key<C=0>");
    words("with the directional button.", "with the arrow keys.");
    words("Press the \x83\x03\nbutton to run", "Press the \x83\x03\nkey to run");
    symbols("USE type 9mm\x83\x05" "4 REA:0%", "USE type 9mm\x82" "S4 REA:0%");
    symbols("Area of Effect: 3\x83\x05" "3\nKnocks", "Area of Effect: 3\x82" "S3\nKnocks");
    symbols("shots\x83\x05HIT\nThe greater", "shots\x82" "SHIT\nThe greater");
    symbols("ATK:#cards\x83\x05\n200 against", "ATK:#cards\x82" "S\n200 against");
    symbols("[Attack Area]\n\x83\x04 \x88\x05 \x83\x04\n\x83\x04 \x83\x04",
            "[Attack Area]\n\x82T \x88\x05 \x82T\n\x82T \x82T");
    symbols("Total dmg. is\n\x83\x05" "1.5; closer", "Total dmg. is\n\x82" "S1.5; closer");
    symbols("Adds (300\x83\x05#enemies)", "Adds (300\x82" "S#enemies)");
    symbols("Push the \x83\x05 button to end", "Push the \x83\x05 button to end");
    symbols("Push the \x83\x05\nbutton to end", "Push the \x83\x05\nbutton to end");
    symbols("Selection\n\x83\x04 key: Switch Cards", "Selection\n\x83\x04 key: Switch Cards");
    symbols("ooo\x07" "3||w}\x83\x05ooL\x07\x07\x07", "ooo\x07" "3||w}\x83\x05ooL\x07\x07\x07");
    words("buttonhole and unrelated text", "buttonhole and unrelated text");

    text_on_screen();
    sr_input_note_device(SR_DEVICE_KEYBOARD, 0);

    config->swap_confirm = 1;
    check_text("swapped confirm", mga2_button_icon_name(SR_INPUT_CIRCLE), "Bksp");
    sr_input_note_device(SR_DEVICE_MOUSE, 0);
    check_text("the mouse does not swap", mga2_button_icon_name(SR_INPUT_CIRCLE), "Left click");
    words("\x83\x02 button: Confirm", "\x83\x02 button: Confirm");
    config->swap_confirm = 0;
    check_text("a side button: its key", mga2_button_icon_name(SR_INPUT_L), "Q");

    sr_input_note_device(SR_DEVICE_GAMEPAD, SR_PAD_STYLE_XBOX);
    check_text("Xbox confirm", mga2_button_icon_name(SR_INPUT_CIRCLE), "B");
    words("L button and R button:", "LB and RB:");
    words("START button:", "Menu button:");
    words("Analog stick:", "Left stick:");
    words("Directional buttons:", "D-pad:");
    config->swap_confirm = 1;
    check_text("Xbox confirm, swapped", mga2_button_icon_name(SR_INPUT_CIRCLE), "A");
    config->swap_confirm = 0;
    sr_input_note_device(SR_DEVICE_GAMEPAD, SR_PAD_STYLE_PLAYSTATION);
    check_text("PlayStation confirm", mga2_button_icon_name(SR_INPUT_CIRCLE), "Circle");
    words("START button:", "Options:");

    sr_input_note_device(SR_DEVICE_KEYBOARD, 0);
    config->keyboard[SR_INPUT_CIRCLE].values[0] = 'F';
    config->keyboard[SR_INPUT_UP].values[0] = 'I';
    check_text("a new key is shown", mga2_button_icon_name(SR_INPUT_CIRCLE), "F");
    check_text("a new key for up is shown", mga2_button_icon_name(SR_INPUT_UP), "I");
    words("Directional buttons:", "Directional buttons:");
    config->psp_button_icons = 1;
    check_text("the PSP's own", mga2_button_icon_name(SR_INPUT_CIRCLE), "");
    words("START button:", "START button:");
    if (failures) return 1;
    puts("button icon tests passed");
    return 0;
}
