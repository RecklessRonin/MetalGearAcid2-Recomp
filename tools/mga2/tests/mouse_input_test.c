/* Mouse clicks, wheel notches and the menu-friendly default buttons (runtime/input.patch). */
#include "mouse_input.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#define CIRCLE 0x2000u
#define CROSS 0x4000u
#define UP 0x0010u
#define DOWN 0x0040u

static int failures;

static void check(const char *name, long long got, long long expected) {
    if (got != expected) {
        fprintf(stderr, "FAIL: %s: got 0x%llx, expected 0x%llx\n", name, got, expected);
        failures++;
    }
}

static uint32_t buttons(const SrInputConfig *config, SrMouseInput *mouse) {
    return sr_input_config_buttons(config, NULL, NULL, sr_mouse_down, mouse, NULL, NULL);
}

/* Count separate presses of a button over a number of frames. */
static int presses(
    const SrInputConfig *config, SrMouseInput *mouse, uint32_t button, int frames) {
    int count = 0;
    int previous = 0;
    for (int i = 0; i < frames; i++) {
        sr_mouse_poll(mouse);
        int now = (buttons(config, mouse) & button) != 0;
        count += now && !previous;
        previous = now;
    }
    return count;
}

static void test_buttons(void) {
    SrInputConfig config;
    SrMouseInput mouse;
    sr_input_config_defaults(&config);
    sr_mouse_reset(&mouse);
    sr_mouse_poll(&mouse);
    check("idle", buttons(&config, &mouse), 0);

    /* A click shorter than one frame still reaches the game, once. */
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 1);
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 0);
    check("quick left click confirms once", presses(&config, &mouse, CIRCLE, 30), 1);
    check("released after a quick click", buttons(&config, &mouse), 0);

    sr_mouse_button(&mouse, SR_MOUSE_RIGHT, 1);
    for (int i = 0; i < 60; i++) {
        sr_mouse_poll(&mouse);
        check("held right button", buttons(&config, &mouse), CROSS);
    }
    sr_mouse_button(&mouse, SR_MOUSE_RIGHT, 0);
    sr_mouse_poll(&mouse);
    check("released right button", buttons(&config, &mouse), 0);

    /* Only the release of a click that began in another window arrives. */
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 0);
    check("launcher click does not leak", presses(&config, &mouse, CIRCLE, 10), 0);

    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 1);
    sr_mouse_reset(&mouse);
    check("focus loss releases", presses(&config, &mouse, CIRCLE, 10), 0);
}

static void test_wheel(void) {
    SrInputConfig config;
    SrMouseInput mouse;
    sr_input_config_defaults(&config);
    sr_mouse_reset(&mouse);
    sr_mouse_wheel(&mouse, 3.0f);
    check("the wheel does nothing until bound", presses(&config, &mouse, 0xffff, 40), 0);
    sr_input_config_bind(&config, SR_DEVICE_MOUSE, SR_INPUT_UP, SR_MOUSE_SCROLL_UP, 0);
    sr_input_config_bind(&config, SR_DEVICE_MOUSE, SR_INPUT_DOWN, SR_MOUSE_SCROLL_DOWN, 0);
    sr_mouse_wheel(&mouse, 1.0f);
    check("one notch up", presses(&config, &mouse, UP, 30), 1);
    sr_mouse_wheel(&mouse, -3.0f);
    check("three notches down", presses(&config, &mouse, DOWN, 40), 3);
    for (int i = 0; i < 4; i++) sr_mouse_wheel(&mouse, 0.25f);
    check("smooth wheel adds up", presses(&config, &mouse, UP, 30), 1);
    sr_mouse_wheel(&mouse, 5.0f);
    sr_mouse_wheel(&mouse, -1.0f);
    check("reversing drops queued notches", presses(&config, &mouse, UP, 1), 0);
    check("reversing takes effect", presses(&config, &mouse, DOWN, 30), 1);
    sr_mouse_wheel(&mouse, 100.0f);
    check("a fast spin is limited", presses(&config, &mouse, UP, 200), SR_MOUSE_WHEEL_QUEUE);
}

static int one_down(void *context, int value) { return *(const int *)context == value; }

static uint32_t press(const SrInputConfig *config, int device, int value) {
    SrInputDownFn down[SR_INPUT_DEVICES] = {0};
    down[device] = one_down;
    return sr_input_config_buttons(
        config, down[0], &value, down[1], &value, down[2], &value);
}

static void test_swap(void) {
    SrInputConfig config;
    char error[256];
    sr_input_config_defaults(&config);
    check("off by default", config.swap_confirm, 0);
    check("Enter confirms", press(&config, SR_DEVICE_KEYBOARD, SR_KEY_ENTER), CIRCLE);
    check("Backspace goes back", press(&config, SR_DEVICE_KEYBOARD, SR_KEY_BACKSPACE), CROSS);
    check("read the setting", sr_input_config_parse(
        &config, "gamepad.circle = right_stick\ncontrols.swap_confirm = true\n",
        error, sizeof(error)), 1);
    check("bottom button confirms", press(&config, SR_DEVICE_GAMEPAD, SR_PAD_SOUTH), CIRCLE);
    check("a custom Circle goes back", press(&config, SR_DEVICE_GAMEPAD, SR_PAD_RIGHT_STICK), CROSS);
    check("keyboard swaps too", press(&config, SR_DEVICE_KEYBOARD, SR_KEY_ENTER), CROSS);
    check("left click still confirms", press(&config, SR_DEVICE_MOUSE, SR_MOUSE_LEFT), CIRCLE);
    check("right click still goes back", press(&config, SR_DEVICE_MOUSE, SR_MOUSE_RIGHT), CROSS);
    check("other buttons stay", press(&config, SR_DEVICE_KEYBOARD, SR_KEY_UP), UP);
    check("bad value refused", sr_input_config_parse(
        &config, "controls.swap_confirm = maybe\n", error, sizeof(error)), 0);
}

static void test_rebinding(void) {
    SrInputConfig config, reread;
    char error[256], text[128], label[128];
    sr_input_config_defaults(&config);
    check("Space clashes with Circle", sr_input_config_clash(
        &config, SR_DEVICE_KEYBOARD, SR_INPUT_CROSS, SR_KEY_SPACE, -1), SR_INPUT_CIRCLE);
    check("W clashes with the stick", sr_input_config_clash(
        &config, SR_DEVICE_KEYBOARD, SR_INPUT_CROSS, 'W', -1), SR_INPUT_ACTIONS);
    check("no clash with itself", sr_input_config_clash(
        &config, SR_DEVICE_KEYBOARD, SR_INPUT_CIRCLE, SR_KEY_SPACE, -1), -1);
    check("mouse and keys do not clash", sr_input_config_clash(
        &config, SR_DEVICE_MOUSE, SR_INPUT_UP, SR_MOUSE_SCROLL_UP, -1), -1);
    sr_input_config_unbind(&config, SR_DEVICE_KEYBOARD, SR_INPUT_CIRCLE, SR_KEY_ENTER);
    check("one key left", config.keyboard[SR_INPUT_CIRCLE].count, 1);
    check("Space kept", config.keyboard[SR_INPUT_CIRCLE].values[0], SR_KEY_SPACE);
    check("add a key", sr_input_config_bind(
        &config, SR_DEVICE_KEYBOARD, SR_INPUT_CIRCLE, SR_KEY_F5, 1), 1);
    sr_input_config_label(
        &config, SR_DEVICE_KEYBOARD, SR_INPUT_CIRCLE, 0, label, sizeof(label));
    check("label", strcmp(label, "Space / F5"), 0);
    check("replace", sr_input_config_bind(
        &config, SR_DEVICE_KEYBOARD, SR_INPUT_CIRCLE, 'C', 0), 1);
    check("replaced", config.keyboard[SR_INPUT_CIRCLE].count, 1);
    for (int key = '1'; key <= '3'; key++)
        sr_input_config_bind(&config, SR_DEVICE_KEYBOARD, SR_INPUT_CIRCLE, key, 1);
    check("four at most", sr_input_config_bind(
        &config, SR_DEVICE_KEYBOARD, SR_INPUT_CIRCLE, '4', 1), 0);
    check("no stick on the mouse", sr_input_config_bind(
        &config, SR_DEVICE_MOUSE, SR_INPUT_ACTIONS, SR_MOUSE_LEFT, 0), 0);
    sr_input_config_bind(&config, SR_DEVICE_GAMEPAD, SR_INPUT_CIRCLE, SR_PAD_NORTH, 0);
    sr_input_config_reset_device(&config, SR_DEVICE_KEYBOARD);
    check("keys reset", config.keyboard[SR_INPUT_CIRCLE].values[0], SR_KEY_ENTER);
    check("gamepad not reset", config.gamepad[SR_INPUT_CIRCLE].values[0], SR_PAD_NORTH);
    check("Xbox name", strcmp(sr_input_value_label(
        SR_DEVICE_GAMEPAD, SR_PAD_EAST, SR_PAD_STYLE_XBOX), "B"), 0);
    check("Switch name", strcmp(sr_input_value_label(
        SR_DEVICE_GAMEPAD, SR_PAD_EAST, SR_PAD_STYLE_NINTENDO), "A"), 0);

    /* Every key has a position, a name that reads back and a label. */
    static const char *const names[] = {
#define KEY_NAME(id, name, sdl, scan, label) name,
        SR_INPUT_NAMED_KEYS(KEY_NAME)
    };
    for (int key = SR_KEY_NAMED_FIRST + 1; key < SR_KEY_END_OF_LIST; key++) {
        const char *name = names[key - SR_KEY_NAMED_FIRST - 1];
        snprintf(text, sizeof(text), "keyboard.start = %s\n", name);
        sr_input_config_defaults(&reread);
        check(name, sr_input_config_parse(&reread, text, error, sizeof(error)), 1);
        check(name, reread.keyboard[SR_INPUT_START].values[0], key);
        check(name, sr_input_key_from_scancode(sr_input_key_scancode(key)), key);
        check(name, sr_input_value_label(SR_DEVICE_KEYBOARD, key, 0)[0] != 0, 1);
    }
    for (int key = '0'; key <= 'Z'; key++)
        if (key <= '9' || key >= 'A')
            check("letters and digits",
                  sr_input_key_from_scancode(sr_input_key_scancode(key)), key);
}

/* argv[1] selects a saved file; each runs in its own process because init happens once. */
static int test_saved_file(const char *name) {
    static const char old_mouse[] =
        "mouse.l = x2\nmouse.r = right\nmouse.triangle = middle\n"
        "mouse.circle = x1\nmouse.square = left\n";
    static const char custom_mouse[] =
        "mouse.l = none\nmouse.r = none\nmouse.triangle = none\n"
        "mouse.circle = right\nmouse.square = left\n";
    int version = strcmp(name, "chosen") == 0 ? 5 : 4;
    int custom = strcmp(name, "custom") == 0;
    int keys = strcmp(name, "keys") == 0;   /* a version 4 file nobody edited */
    char directory[MAX_PATH], path[MAX_PATH + 16], text[8192];
    snprintf(directory, sizeof(directory), "mouse_input_%s_%lu", name, GetCurrentProcessId());
    snprintf(path, sizeof(path), "%s\\input.ini", directory);
    CreateDirectoryA(directory, NULL);
    FILE *file = fopen(path, "wb");
    if (!file) return 2;
    fprintf(file, "# KZL input config v%d\nkeyboard.cross = %s\n"
            "keyboard.circle = G\nkeyboard.square = F\nkeyboard.start = enter\ngamepad.circle = south\n"
            "gamepad.cross = east\nanalog.deadzone = 0.5\n%s"
            "mouse.up = none\nmouse.down = none\nmouse.cross = none\n",
            version, keys ? "space" : "B", custom ? custom_mouse : old_mouse);
    fclose(file);
    _putenv_s("SR_INPUT_CONFIG", "");
    _putenv_s("SR_SETTINGS_DIR", directory);
    check("load", sr_input_init(), 1);
    const SrInputConfig *config = sr_input_config_get();
    int left = config->mouse[SR_INPUT_CIRCLE].values[0] == SR_MOUSE_LEFT;
    check("left click confirms", left, keys || strcmp(name, "old") == 0);
    if (custom)
        check("custom mouse kept",
              config->mouse[SR_INPUT_CIRCLE].values[0], SR_MOUSE_RIGHT);
    check("keyboard", config->keyboard[SR_INPUT_CROSS].values[0],
          keys ? SR_KEY_BACKSPACE : 'B');
    check("confirm key", config->keyboard[SR_INPUT_CIRCLE].values[0],
          keys ? SR_KEY_ENTER : 'G');
    check("custom gamepad kept",
          config->gamepad[SR_INPUT_CIRCLE].values[0], SR_PAD_SOUTH);
    check("custom deadzone kept", config->deadzone == 0.5, 1);

    file = fopen(path, "rb");
    size_t length = file ? fread(text, 1, sizeof(text) - 1, file) : 0;
    if (file) fclose(file);
    text[length] = 0;
    if (strcmp(name, "old") == 0) {
        check("saved version", strstr(text, "# KZL input config v6") != NULL, 1);
        check("saved left click", strstr(text, "mouse.circle = left") != NULL, 1);
        check("wheel left alone", strstr(text, "mouse.up = none") != NULL, 1);
        check("no swap saved", strstr(text, "swap_confirm") == NULL, 1);
        check("saved keyboard", strstr(text, "keyboard.cross = B") != NULL, 1);
        SrInputConfig reread;
        char error[256];
        sr_input_config_defaults(&reread);
        check("saved file parses",
              sr_input_config_parse(&reread, text, error, sizeof(error)), 1);
        check("swap while running", sr_input_set_swap_confirm(1, error, sizeof(error)), 1);
        check("swap in use", press(config, SR_DEVICE_GAMEPAD, SR_PAD_EAST), CIRCLE);
        check("swap reread", sr_input_config_reload(error, sizeof(error)), 1);
        check("swap kept in the file", sr_input_config_get()->swap_confirm, 1);
        check("bindings kept with it",
              sr_input_config_get()->keyboard[SR_INPUT_CROSS].values[0], 'B');
    }
    DeleteFileA(path);
    RemoveDirectoryA(directory);
    return failures ? 1 : 0;
}

static int key_w(void *context, int key) {
    (void)context;
    return key == 'W';
}

/* On the map WASD is the D-pad, and must not push the stick, which moves the view. */
static void test_axis_keys(void) {
    int x = 0, y = 0;
    _putenv("SR_INPUT_CONFIG=0");       /* the defaults, and no file */
    sr_input_init();
    _putenv("SR_INPUT_CONFIG=");
    check("W is up on the map", sr_input_axis_keys_as_pad(key_w, NULL, 1), 0x10);
    sr_input_keyboard_axis(key_w, NULL, &x, &y);
    check("and does not push the stick", x == 0 && y == 0, 1);
    check("elsewhere it is no button", sr_input_axis_keys_as_pad(key_w, NULL, 0), 0);
    sr_input_keyboard_axis(key_w, NULL, &x, &y);
    check("but the stick", x == 0 && y < 0, 1);
}

int main(int argc, char **argv) {
    if (argc > 1) return test_saved_file(argv[1]);
    test_buttons();
    test_wheel();
    test_swap();
    test_rebinding();
    test_axis_keys();
    static const char *files[] = {"old", "custom", "chosen", "keys"};
    for (int i = 0; i < 4; i++) {
        char command[MAX_PATH * 2];
        snprintf(command, sizeof(command), "\"\"%s\" %s\"", argv[0], files[i]);
        if (system(command) != 0) {
            fprintf(stderr, "FAIL: saved file case %s\n", files[i]);
            failures++;
        }
    }
    if (failures) return 1;
    puts("mouse input tests passed");
    return 0;
}
