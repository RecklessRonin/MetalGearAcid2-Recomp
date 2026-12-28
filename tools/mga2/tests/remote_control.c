/* Test-only: drive the game from another process, one frame at a time.
 *
 * mga2_remote is the normal game with this in front of the menu pointer. A script maps
 * Local\mga2_remote_<pid>, sets buttons or pointer input, and lets the game run for a number
 * of polls; in between the game waits, so its memory can be read. It needs the D3D12 renderer
 * and is not installed. */
#include "menu_pointer.h"

#include "deck_find.h"
#include "film_mod.h"
#include "input_config.h"
#include "options_menu.h"
#include "skip_scene.h"
#include "ui.h"

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

extern uint8_t *g_mem;
int ged3d12_capture_next(const char *path);

typedef struct {
    uint32_t magic;
    uint32_t memory_low, memory_high;   /* host address of guest 0x08000000 */
    volatile LONG polls;                /* done so far */
    volatile LONG run_until;            /* wait once polls reaches this */
    uint32_t buttons, buttons_until;    /* controller buttons until that poll */
    float x, y;
    uint32_t pointer_seq, left_seq, right_seq;
    int32_t wheel;
    uint32_t frame_ms;                  /* 0: as fast as possible */
    uint32_t sent;                      /* buttons the pointer code pressed at the last poll */
    uint32_t hold_left;                 /* keep the left button down */
    uint32_t capture_seq;               /* write the next frame to remote.ppm */
    uint32_t device;                    /* 1 + device used last | pad style << 8 */
    uint32_t options_seq;               /* the options button */
    uint32_t key;                       /* a typed character or SR_TYPED_ key, or F4, then 0 */
    uint32_t scene;                     /* SceneKind | skipping << 8, at the last poll */
    uint32_t hold_right;                /* keep the right button down */
    uint32_t keys;                      /* WASD, as the D-pad's bits */
    uint32_t film;                      /* pictures of films shown so far */
} Remote;

static Remote *s_remote;

static void connect_remote(void) {
    char name[64];
    snprintf(name, sizeof(name), "Local\\mga2_remote_%lu", GetCurrentProcessId());
    HANDLE map = CreateFileMappingA(
        INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(Remote), name);
    s_remote = map ? (Remote *)MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, 0) : NULL;
    if (!s_remote) {
        fprintf(stderr, "remote: cannot create %s\n", name);
        exit(2);
    }
    s_remote->memory_low = (uint32_t)(uintptr_t)g_mem;
    s_remote->memory_high = (uint32_t)((uintptr_t)g_mem >> 32);
    s_remote->magic = 0x3241474du;
}

/* With SR_REMOTE_SOUND, what is played goes to that file: poll, channel and frames, then the
 * samples as the game made them, then as they are heard. */
void mga2_remote_sound(int channel, int16_t *stereo, int frames) {
    static FILE *file;
    static int tried;
    if (!tried) {
        const char *name = getenv("SR_REMOTE_SOUND");
        tried = 1;
        file = name ? fopen(name, "wb") : NULL;
    }
    int32_t head[3] = {s_remote ? s_remote->polls : 0, channel, frames};
    if (file) {
        fwrite(head, 4, 3, file);
        fwrite(stereo, 4, (size_t)frames, file);
    }
    if (file) {
        fwrite(stereo, 4, (size_t)frames, file);
        fflush(file);
    }
}

uint32_t mga2_remote_pointer(SrMouseInput *mouse) {
    static uint32_t pointer_seq, left_seq, right_seq, capture_seq, options_seq;
    static int left_down, right_down;
    if (!s_remote) connect_remote();
    while (s_remote->polls >= s_remote->run_until) {
        MSG message;                    /* stay responsive while waiting */
        while (PeekMessageA(&message, NULL, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) _Exit(0);
            TranslateMessage(&message);
            DispatchMessageA(&message);
        }
        Sleep(1);
    }
    if (s_remote->frame_ms) Sleep(s_remote->frame_ms);
    if (s_remote->device)
        sr_input_note_device((int)(s_remote->device & 255) - 1, (int)(s_remote->device >> 8));

    if (left_down && !s_remote->hold_left && !--left_down)
        sr_mouse_button(mouse, SR_MOUSE_LEFT, 0);
    if (right_down && !--right_down) sr_mouse_button(mouse, SR_MOUSE_RIGHT, 0);
    if (pointer_seq != s_remote->pointer_seq) {
        pointer_seq = s_remote->pointer_seq;
        sr_mouse_pointer(mouse, s_remote->x, s_remote->y, 480, 272, 0);
    }
    static uint32_t right_held;
    if (right_held != s_remote->hold_right) {
        right_held = s_remote->hold_right;
        sr_mouse_button(mouse, SR_MOUSE_RIGHT, right_held != 0);
    }
    if (left_seq != s_remote->left_seq) {
        left_seq = s_remote->left_seq;
        sr_mouse_button(mouse, SR_MOUSE_LEFT, 1);
        left_down = 3;
    }
    if (right_seq != s_remote->right_seq) {
        right_seq = s_remote->right_seq;
        sr_mouse_button(mouse, SR_MOUSE_RIGHT, 1);
        right_down = 3;
    }
    if (capture_seq != s_remote->capture_seq) {
        capture_seq = s_remote->capture_seq;
        ged3d12_capture_next("remote.ppm");
    }
    if (s_remote->wheel) {
        sr_mouse_wheel(mouse, (float)s_remote->wheel);
        s_remote->wheel = 0;
    }
    uint32_t pad =
        (uint32_t)s_remote->polls < s_remote->buttons_until ? s_remote->buttons : 0;
    if (pad) mouse->other_input = 1;
    if (options_seq != s_remote->options_seq) {
        options_seq = s_remote->options_seq;
        mga2_options_input(1);
    }
    if (s_remote->key) {
        if (s_remote->key == VK_F4) mga2_skip_ask();
        else sr_input_add_typed((int)s_remote->key);
        s_remote->key = 0;
    }
    uint32_t pressed = mga2_menu_pointer(mouse);
    s_remote->sent = pressed;
    s_remote->scene = (uint32_t)mga2_menu_scene() | (uint32_t)mga2_skip_on() << 8;
    if (mouse->keys_are_pad && s_remote->keys) {
        pad |= s_remote->keys;
        mouse->other_input = 1;
    }
    s_remote->film = mga2_film_pictures();
    InterlockedIncrement(&s_remote->polls);
    return pad ? pad : pressed;
}
