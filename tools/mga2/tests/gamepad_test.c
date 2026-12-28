/* Drives SDL's virtual controllers, with the ids of real ones, through the runtime's gamepad
 * code: naming, buttons, hot-plugging and which device is in control. */
#include "input_sdl.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
static SrSdlPads pads;
static SrInputConfig config;

static void check(const char *name, long long got, long long expected) {
    if (got != expected) {
        fprintf(stderr, "FAIL: %s: got 0x%llx, expected 0x%llx\n", name, got, expected);
        failures++;
    }
}

static void pump(void) {
    SDL_Event event;
    SDL_UpdateJoysticks();
    while (SDL_PollEvent(&event)) sr_sdl_device_event(&pads, NULL, &event);
}

static uint32_t buttons(void) {
    SDL_Gamepad *pad = sr_sdl_pads_active(&pads);
    return sr_input_config_buttons(
        &config, NULL, NULL, NULL, NULL, pad ? sr_input_sdl_pad_down : NULL, pad);
}

/* What the window code does for the stick buttons in every picture. */
static int left_stick_in(void) {
    if (!sr_sdl_pads_active(&pads)) sr_input_gamepad_disconnected();
    sr_sdl_options_update(NULL, &pads);
    return sr_input_left_stick_button();
}

static int shakes, heavy_motor;
static bool SDLCALL shake(void *context, Uint16 heavy, Uint16 light) {
    (void)context;
    (void)light;
    shakes++;
    heavy_motor = heavy;
    return true;
}

static SDL_JoystickID attach(Uint16 vendor, Uint16 product, const char *name) {
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.vendor_id = vendor;
    desc.product_id = product;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_DPAD_RIGHT + 1;
    desc.button_mask = (1u << desc.nbuttons) - 1u;
    desc.axis_mask = (1u << desc.naxes) - 1u;
    desc.name = name;
    desc.Rumble = shake;
    SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    if (!id) fprintf(stderr, "FAIL: attach %s: %s\n", name, SDL_GetError()), failures++;
    return id;
}

static void hold(SDL_JoystickID id, int button, bool down) {
    SDL_SetJoystickVirtualButton(SDL_GetJoystickFromID(id), button, down);
    pump();
}

int main(void) {
    static const struct { Uint16 vendor, product; const char *name; int style; } models[] = {
        {0x045e, 0x028e, "Xbox 360 Controller", SR_PAD_STYLE_XBOX},
        {0x045e, 0x0b12, "Xbox Series X Controller", SR_PAD_STYLE_XBOX},
        {0x054c, 0x09cc, "DualShock 4", SR_PAD_STYLE_PLAYSTATION},
        {0x054c, 0x0ce6, "DualSense", SR_PAD_STYLE_PLAYSTATION},
        {0x057e, 0x2009, "Switch Pro Controller", SR_PAD_STYLE_NINTENDO},
    };
    static const struct { int button; uint32_t psp; } layout[] = {
        {SDL_GAMEPAD_BUTTON_SOUTH, 0x4000}, {SDL_GAMEPAD_BUTTON_EAST, 0x2000},
        {SDL_GAMEPAD_BUTTON_WEST, 0x8000}, {SDL_GAMEPAD_BUTTON_NORTH, 0x1000},
        {SDL_GAMEPAD_BUTTON_BACK, 0x0001}, {SDL_GAMEPAD_BUTTON_START, 0x0008},
        {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, 0x0100}, {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, 0x0200},
        {SDL_GAMEPAD_BUTTON_DPAD_UP, 0x0010}, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 0x0020},
        {SDL_GAMEPAD_BUTTON_DPAD_DOWN, 0x0040}, {SDL_GAMEPAD_BUTTON_DPAD_LEFT, 0x0080},
    };
    SDL_JoystickID ids[2];
    int style = -1;

    /* Only the controllers made here: a real one on this PC must not disturb the test. */
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_DIRECTINPUT, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_WGI, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_GAMEINPUT, "0");
    SDL_SetHint(SDL_HINT_XINPUT_ENABLED, "0");
    if (!SDL_Init(SDL_INIT_GAMEPAD)) {
        fprintf(stderr, "FAIL: SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    sr_input_config_defaults(&config);
    char error[256];
    _putenv_s("SR_INPUT_CONFIG", "gamepad_test_input.ini");
    FILE *empty = fopen("gamepad_test_input.ini", "wb");
    if (empty) fclose(empty);
    check("settings", sr_input_init(), 1);
    check("strength", sr_input_set_rumble(1, error, sizeof(error)), 1);
    remove("gamepad_test_input.ini");
    sr_sdl_pads_open_all(&pads);
    if (pads.count) {
        fprintf(stderr, "FAIL: %d unexpected gamepads\n", pads.count);
        return 1;
    }

    for (int i = 0; i < (int)(sizeof(models) / sizeof(models[0])); i++) {
        SDL_JoystickID id = attach(models[i].vendor, models[i].product, models[i].name);
        pump();
        check(models[i].name, pads.count, 1);
        if (!pads.count) continue;
        for (int b = 0; b < (int)(sizeof(layout) / sizeof(layout[0])); b++) {
            hold(id, layout[b].button, true);
            check(models[i].name, buttons(), layout[b].psp);
            hold(id, layout[b].button, false);
            check("released", buttons(), 0);
        }
        SDL_SetJoystickVirtualAxis(
            SDL_GetJoystickFromID(id), SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767);
        pump();
        check("right trigger is R", buttons(), 0x0200);
        check("device", sr_input_active_device(&style), SR_DEVICE_GAMEPAD);
        check(models[i].name, style, models[i].style);
        shakes = 0;
        sr_sdl_rumble_update(NULL, &pads);
        check("still", shakes, 0);
        sr_input_rumble(1, 1, 100);
        sr_sdl_rumble_update(NULL, &pads);
        check(models[i].name, shakes, 1);
        check("a third of full strength", heavy_motor, 65535 / 3);
        check("not while the keyboard is used", (sr_input_note_device(SR_DEVICE_KEYBOARD, 0),
              sr_input_rumble(1, 1, 100), sr_sdl_rumble_update(NULL, &pads)), 0);
        SDL_DetachVirtualJoystick(id);
        pump();
        check("unplugged", pads.count, 0);
        check("nothing stays held", buttons(), 0);
    }

    /* Two at once: the one used last is in control, and unplugging it hands over. */
    ids[0] = attach(0x045e, 0x0b12, "first");
    ids[1] = attach(0x054c, 0x0ce6, "second");
    pump();
    check("both open", pads.count, 2);
    hold(ids[1], SDL_GAMEPAD_BUTTON_SOUTH, true);
    check("the second takes over", buttons(), 0x4000);
    hold(ids[0], SDL_GAMEPAD_BUTTON_EAST, true);
    check("the first takes over", buttons(), 0x2000);
    SDL_DetachVirtualJoystick(ids[0]);
    pump();
    check("one left", pads.count, 1);
    check("the other is in control", buttons(), 0x4000);

    /* Drift does not take control from the keyboard; a push does. */
    sr_input_note_device(SR_DEVICE_KEYBOARD, 0);
    SDL_SetJoystickVirtualAxis(SDL_GetJoystickFromID(ids[1]), SDL_GAMEPAD_AXIS_LEFTX, 3000);
    pump();
    check("drift ignored", sr_input_active_device(NULL), SR_DEVICE_KEYBOARD);
    SDL_SetJoystickVirtualAxis(SDL_GetJoystickFromID(ids[1]), SDL_GAMEPAD_AXIS_LEFTX, 30000);
    pump();
    check("stick noticed", sr_input_active_device(NULL), SR_DEVICE_GAMEPAD);

    /* Pressing the left stick in speeds the game up. Pushing it any way does not. */
    for (int x = -32767; x <= 32767; x += 32767)
        for (int y = -32767; y <= 32767; y += 32767) {
            SDL_Joystick *stick = SDL_GetJoystickFromID(ids[1]);
            SDL_SetJoystickVirtualAxis(stick, SDL_GAMEPAD_AXIS_LEFTX, (Sint16)x);
            SDL_SetJoystickVirtualAxis(stick, SDL_GAMEPAD_AXIS_LEFTY, (Sint16)y);
            pump();
            check("pushing the left stick", left_stick_in(), 0);
        }
    hold(ids[1], SDL_GAMEPAD_BUTTON_SOUTH, false);
    for (int b = 0; b < (int)(sizeof(layout) / sizeof(layout[0])); b++) {
        hold(ids[1], layout[b].button, true);
        check("another button", left_stick_in(), 0);
        hold(ids[1], layout[b].button, false);
    }
    hold(ids[1], SDL_GAMEPAD_BUTTON_LEFT_STICK, true);
    check("the left stick pressed in", left_stick_in(), 1);
    check("is no button of the game", buttons(), 0);
    hold(ids[1], SDL_GAMEPAD_BUTTON_LEFT_STICK, false);
    check("let go", left_stick_in(), 0);
    hold(ids[1], SDL_GAMEPAD_BUTTON_LEFT_STICK, true);
    check("pressed in again", left_stick_in(), 1);
    SDL_DetachVirtualJoystick(ids[1]);
    pump();
    check("unplugged while pressed in", left_stick_in(), 0);

    sr_sdl_pads_close_all(&pads);
    SDL_Quit();
    if (failures) return 1;
    puts("gamepad tests passed");
    return 0;
}
