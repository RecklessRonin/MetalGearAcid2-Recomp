/* The options menu over the game. See options_menu.h. */
#include "options_menu.h"
#include "quit_game.h"

#include "audio.h"
#include "graphics_config.h"
#include "hud_edit.h"
#include "hud_parts.h"
#include "hud_place.h"
#include "input_config.h"
#include "recomp.h"
#include "rumble.h"
#include "skip_scene.h"
#include "solid_eye.h"
#include "smooth_text.h"
#include "title_screen.h"
#include "ui.h"
#include "card_mods.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

enum {
    SCENE, FULLSCREEN, VOLUME, OUTLINES, SMOOTHING, RESOLUTION, TEXTURES, SURFACES, FILMS, LETTERS, WIDE, LABELS, ALERT,
    STATUS, DIAL, HUD_KEYS, PLACES, SWAP, BUTTONS, RUMBLE, AUTOSAVE, SKIP, RELOAD, PICTURES, FILM_FILES, MUSIC, QUIT, CLOSE,
    PAUSE, REELS, FLASHING, BOXES,
    TO_GRAPHICS, TO_HUD, TO_CONTROLS, TO_COMFORT, TO_GAME, TO_FILES,
    NONE
};

/* The menu's pages. The first leads to the others, in the same order. */
typedef struct {
    const char *title;
    int items[12];                      /* up to NONE */
} Page;
#ifndef MGA2_VERSION
#define MGA2_VERSION "of a test"
#endif
static const Page s_pages[] = {
    {"Options, version " MGA2_VERSION, {CLOSE, SCENE, VOLUME, TO_GRAPHICS, TO_HUD, TO_CONTROLS, TO_COMFORT, TO_GAME,
                 TO_FILES, QUIT, NONE}},
    {"Graphics", {FULLSCREEN, WIDE, RESOLUTION, TEXTURES, SMOOTHING, SURFACES, OUTLINES, FILMS,
                  NONE}},
    {"On the screen during play", {STATUS, ALERT, LABELS, DIAL, HUD_KEYS, PLACES, NONE}},
    {"Controls", {BUTTONS, SWAP, RUMBLE, NONE}},
    {"Easier to read", {LETTERS, BOXES, FLASHING, NONE}},
    {"Saving, pausing and starting", {AUTOSAVE, PAUSE, SKIP, REELS, NONE}},
    {"Mods and files", {RELOAD, PICTURES, FILM_FILES, MUSIC, NONE}},
};
#define PAGES (int)(sizeof(s_pages) / sizeof(s_pages[0]))
static int s_page;

static UiMenu s_menu;
static int s_open;
static SrGraphicsConfig s_started;      /* what this run began with */

static int item_at(int index) {
    return s_pages[s_page].items[index];
}
static uint32_t s_text_scale;           /* that smoother letters would have in it */

/* A copy of the game that writes files from the disc. */
typedef struct {
    const char *argument, *size;
    int state;                          /* 0 not asked, 1 running, 2 done, 3 failed */
    PROCESS_INFORMATION process;
} Export;
static Export s_music = {"--extract-music", "About 1 GB", 0, {0}};
static Export s_pictures = {"--extract-textures", "About 40 MB", 0, {0}};
static Export s_films = {"--extract-films", "About 600 MB", 0, {0}};

static void put(char *to, size_t size, const char *from) {
    snprintf(to, size, "%s", from);
}

static void scale(char *to, size_t size, uint32_t now, uint32_t started) {
    snprintf(to, size, now == started ? "%ux" : "%ux, from next start", now);
}

static void export_row(const Export *export, UiRow *row) {
    put(row->value, sizeof(row->value), export->state == 1 ? "Saving..." :
        export->state == 2 ? "Done" : export->state == 3 ? "Failed" : export->size);
    row->greyed = export->state == 1;
}

static void options_row(void *context, int index, UiRow *row) {
    const SrGraphicsConfig *graphics = sr_graphics_config_get();
    const SrInputConfig *input = sr_input_config_get();
    char *value = row->value;
    const size_t size = sizeof(row->value);
    (void)context;
    index = item_at(index);
    if (index >= TO_GRAPHICS && index <= TO_FILES) {
        put(row->text, sizeof(row->text), s_pages[index - TO_GRAPHICS + 1].title);
        put(value, size, ">");
        return;
    }
    switch (index) {
    case PAUSE:
        put(row->text, sizeof(row->text), "Pause when another window is in use");
        put(value, size, graphics->pause_unfocused ? "On" : "Off");
        break;
    case REELS:
        put(row->text, sizeof(row->text), "Reels: films that play at the title");
        put(value, size, graphics->title_films ? "On" : "Off");
        break;
    case FLASHING:
        put(row->text, sizeof(row->text), "Flashing texts and arrows");
        put(value, size, graphics->calm_flashing ? "Slow" : "Original");
        break;
    case BOXES:
        put(row->text, sizeof(row->text), "Edges of letters");
        put(value, size, graphics->dark_letters ? "Dark" : "Grey, original");
        row->greyed = !s_text_scale || !graphics->smooth_text;
        break;
    case SCENE:
        put(row->text, sizeof(row->text), "Skip this cutscene");
        put(value, size, "F4");
        break;
    case FULLSCREEN:
        put(row->text, sizeof(row->text), "Full screen");
        put(value, size, sr_window_fullscreen() > 0 ? "On" : "Off");
        row->greyed = sr_window_fullscreen() < 0;
        break;
    case VOLUME:
        put(row->text, sizeof(row->text), "Volume");
        snprintf(value, size, "%u%%", graphics->volume);
        break;
    case OUTLINES:
        put(row->text, sizeof(row->text), "Character outlines");
        put(value, size, graphics->outlines == SR_GRAPHICS_OUTLINES_ORIGINAL ? "Original" :
            graphics->outlines == SR_GRAPHICS_OUTLINES_SHARPER ? "Sharper" : "Off");
        break;
    case SMOOTHING:
        put(row->text, sizeof(row->text), "Smooth jagged edges");
        row->greyed = s_started.renderer != SR_GRAPHICS_RENDERER_D3D12 &&
                      s_started.renderer != SR_GRAPHICS_RENDERER_AUTO;
        put(value, size, row->greyed ? "Direct3D 12 only" : graphics->anti_aliasing ? "On" : "Off");
        break;
    case RESOLUTION:
        put(row->text, sizeof(row->text), "Picture sharpness");
        scale(value, size, graphics->internal_resolution, s_started.internal_resolution);
        break;
    case TEXTURES:
        put(row->text, sizeof(row->text), "Texture sharpness");
        scale(value, size, graphics->texture_scale, s_started.texture_scale);
        break;
    case SURFACES:
        put(row->text, sizeof(row->text), "Surface detail");
        row->greyed = s_started.renderer != SR_GRAPHICS_RENDERER_D3D12 &&
                      s_started.renderer != SR_GRAPHICS_RENDERER_AUTO;
        put(value, size, row->greyed ? "Direct3D 12 only" :
            graphics->smooth_surfaces ? "Smoother" : "Original");
        break;
    case FILMS:
        put(row->text, sizeof(row->text), "Cutscenes");
        put(value, size, graphics->smooth_video ? "Smoother" : "Original");
        break;
    case LETTERS:
        put(row->text, sizeof(row->text), "Letters");
        row->greyed = !s_text_scale;
        put(value, size, row->greyed ? "Needs a sharper picture" :
            graphics->smooth_text ? "Smoother" : "Original");
        break;
    case WIDE:
        put(row->text, sizeof(row->text), "Fill ultrawide screens");
        put(value, size, graphics->ultrawide ? "On" : "Off");
        break;
    case LABELS:
        put(row->text, sizeof(row->text), "Labels beside characters");
        put(value, size, graphics->hide_labels ? "Hidden" : "Shown");
        break;
    case ALERT:
        put(row->text, sizeof(row->text), "Alert meter");
        put(value, size, graphics->hide_alert ? "Hidden" : "Shown");
        break;
    case STATUS:
        put(row->text, sizeof(row->text), "Status panel");
        put(value, size, graphics->hide_status ? "Hidden" : "Shown");
        break;
    case DIAL:
        put(row->text, sizeof(row->text), "Camera dial");
        put(value, size, graphics->hide_dial ? "Hidden" : "Shown");
        break;
    case HUD_KEYS:
        put(row->text, sizeof(row->text), "Buttons at the sides");
        put(value, size, graphics->hide_buttons ? "Only with the mouse" : "Shown");
        break;
    case PLACES:
        put(row->text, sizeof(row->text), "Move and resize the HUD");
        for (int i = 0; i < SR_GRAPHICS_PLACES; i++)
            if (graphics->places[i].x || graphics->places[i].y || graphics->places[i].size != 100)
                put(value, size, "Changed");
        break;
    case SWAP:
        put(row->text, sizeof(row->text), "Swap O and X (confirm, back)");
        put(value, size, input->swap_confirm ? "On" : "Off");
        break;
    case BUTTONS:
        put(row->text, sizeof(row->text), "Buttons shown in the game");
        put(value, size, input->psp_button_icons ? "PSP" : "Match my controls");
        break;
    case RUMBLE: {
        static const char *const names[] = {"Off", "Light", "Medium", "Strong"};
        put(row->text, sizeof(row->text), "Controller rumble");
        put(value, size, names[input->rumble]);
        break;
    }
    case AUTOSAVE:
        put(row->text, sizeof(row->text), "Autosave between missions");
        put(value, size, graphics->autosave ? "On" : "Off");
        break;
    case SKIP:
        put(row->text, sizeof(row->text), "Skip the opening logos");
        put(value, size, graphics->skip_startup ? "On" : "Off");
        break;
    case RELOAD:
        put(row->text, sizeof(row->text), "Reload texture packs");
        snprintf(value, size, "%d pictures", sr_mga2_card_mods_count());
        break;
    case PICTURES:
        put(row->text, sizeof(row->text), "Save the pictures as PNG files");
        export_row(&s_pictures, row);
        break;
    case FILM_FILES:
        put(row->text, sizeof(row->text), "Save the cutscenes as MP4 files");
        export_row(&s_films, row);
        break;
    case MUSIC:
        put(row->text, sizeof(row->text), "Save the music as WAV files");
        export_row(&s_music, row);
        break;
    case QUIT:
        put(row->text, sizeof(row->text), "Quit the game");
        break;
    default:
        put(row->text, sizeof(row->text), "Return to the game");
        break;
    }
}

/* The disc is in use here, so another copy of the program does the work. */
static void start_export(Export *export) {
    char program[MAX_PATH], command[MAX_PATH + 32];
    STARTUPINFOA start = {sizeof(start)};
    DWORD length = GetModuleFileNameA(NULL, program, sizeof(program));
    if (export->state == 1) return;
    export->state = 3;
    if (!length || length >= sizeof(program)) return;
    snprintf(command, sizeof(command), "\"%s\" %s", program, export->argument);
    if (!CreateProcessA(program, command, NULL, NULL, FALSE,
                        CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, NULL, NULL, &start,
                        &export->process))
        return;
    CloseHandle(export->process.hThread);
    export->state = 1;
}

static void watch_export(Export *export) {
    DWORD result;
    if (export->state != 1 ||
        WaitForSingleObject(export->process.hProcess, 0) != WAIT_OBJECT_0) return;
    export->state = GetExitCodeProcess(export->process.hProcess, &result) && !result ? 2 : 3;
    CloseHandle(export->process.hProcess);
}

static uint32_t turn(uint32_t value, int step, uint32_t low, uint32_t high) {
    uint32_t count = high - low + 1u;
    return low + (value - low + count + (uint32_t)step) % count;
}

static void options_change(void *context, int index, int step) {
    SrGraphicsConfig graphics = *sr_graphics_config_get();
    const SrInputConfig *input = sr_input_config_get();
    char error[256] = "";
    int ok = 1;
    (void)context;
    index = item_at(index);
    switch (index) {
    case PAUSE: graphics.pause_unfocused = !graphics.pause_unfocused; break;
    case REELS: graphics.title_films = !graphics.title_films; break;
    case FLASHING: graphics.calm_flashing = !graphics.calm_flashing; break;
    case BOXES:
        if (!s_text_scale || !graphics.smooth_text) return;
        graphics.dark_letters = !graphics.dark_letters; break;
    case FULLSCREEN:
        if (sr_window_fullscreen() < 0) return;
        graphics.fullscreen = !sr_window_fullscreen();     /* F11 may have changed it */
        sr_window_ask_fullscreen((int)graphics.fullscreen);
        break;
    case VOLUME:
        if (step > 0 && graphics.volume >= 100u) return;
        if (step < 0 && !graphics.volume) return;
        graphics.volume = graphics.volume / 10u * 10u + (uint32_t)(step * 10);
        sr_audio_set_volume((float)graphics.volume / 100.0f);
        break;
    case OUTLINES:
        do {                        /* the software renderer refuses to start with these */
            graphics.outlines = (int)turn((uint32_t)graphics.outlines, step, 0,
                                          SR_GRAPHICS_OUTLINES_OFF);
        } while (graphics.outlines == SR_GRAPHICS_OUTLINES_SHARPER &&
                 s_started.renderer == SR_GRAPHICS_RENDERER_SOFTWARE);
        break;
    case SMOOTHING:
        if (s_started.renderer != SR_GRAPHICS_RENDERER_D3D12 &&
            s_started.renderer != SR_GRAPHICS_RENDERER_AUTO)
            return;
        graphics.anti_aliasing = !graphics.anti_aliasing;
        break;
    case RESOLUTION:
        graphics.internal_resolution = turn(graphics.internal_resolution, step,
                                            SR_GRAPHICS_SCALE_MIN, SR_GRAPHICS_SCALE_MAX);
        break;
    case TEXTURES:
        graphics.texture_scale = turn(graphics.texture_scale, step,
                                      SR_TEXTURE_SCALE_MIN, SR_TEXTURE_SCALE_MAX);
        break;
    case SURFACES:
        if (s_started.renderer != SR_GRAPHICS_RENDERER_D3D12 &&
            s_started.renderer != SR_GRAPHICS_RENDERER_AUTO)
            return;
        graphics.smooth_surfaces = !graphics.smooth_surfaces;
        break;
    case FILMS: graphics.smooth_video = !graphics.smooth_video; break;
    case LETTERS:
        if (!s_text_scale) return;
        graphics.smooth_text = !graphics.smooth_text;
        break;
    case WIDE: graphics.ultrawide = !graphics.ultrawide; break;
    case LABELS: graphics.hide_labels = !graphics.hide_labels; break;
    case ALERT: graphics.hide_alert = !graphics.hide_alert; break;
    case STATUS: graphics.hide_status = !graphics.hide_status; break;
    case DIAL: graphics.hide_dial = !graphics.hide_dial; break;
    case HUD_KEYS: graphics.hide_buttons = !graphics.hide_buttons; break;
    case AUTOSAVE: graphics.autosave = !graphics.autosave; break;
    case SKIP: graphics.skip_startup = !graphics.skip_startup; break;
    case SWAP: ok = sr_input_set_swap_confirm(!input->swap_confirm, error, sizeof(error)); break;
    case BUTTONS:
        ok = sr_input_set_psp_button_icons(!input->psp_button_icons, error, sizeof(error));
        break;
    case RUMBLE:
        ok = sr_input_set_rumble((int)turn((uint32_t)input->rumble, step, 0, SR_RUMBLE_MAX),
                                 error, sizeof(error));
        sr_input_rumble(0.8f, 0.6f, 250);   /* to feel the choice */
        break;
    default: return;
    }
    if (index != SWAP && index != BUTTONS && index != RUMBLE)
        ok = sr_graphics_config_save(&graphics, error, sizeof(error));
    snprintf(s_menu.help, sizeof(s_menu.help), "%s",
             ok ? "Saved. Left and right change a setting." : "This could not be saved.");
    if (!ok) fprintf(stderr, "options: %s\n", error);
}

/* Open a page with the cursor on an item. */
static void open_page(int page, int item) {
    s_page = page;
    memset(&s_menu, 0, sizeof(s_menu));
    put(s_menu.title, sizeof(s_menu.title), s_pages[page].title);
    put(s_menu.help, sizeof(s_menu.help),
        page ? "Left and right change a setting." :
        "F2 or the left stick held in: faster. F4 skips a cutscene.");
    while (item_at(s_menu.count) != NONE) {
        if (item_at(s_menu.count) == item) s_menu.cursor = s_menu.count;
        s_menu.count++;
    }
    s_menu.row = options_row;
    s_menu.change = options_change;
    s_open = 1;
    ui_open(&s_menu);
}

static void open_item(int item) {
    for (int page = 0; page < PAGES; page++)
        for (int i = 0; s_pages[page].items[i] != NONE; i++)
            if (s_pages[page].items[i] == item) open_page(page, item);
}

int mga2_options_find(const char *text) {
    for (int page = 0; page < PAGES; page++)
        for (int i = 0; s_pages[page].items[i] != NONE; i++) {
            UiRow row;
            memset(&row, 0, sizeof(row));
            s_page = page;
            options_row(NULL, i, &row);
            if (strncmp(row.text, text, strlen(text))) continue;
            open_page(page, item_at(i));
            return 1;
        }
    return 0;
}

/* The places being tried out while they are edited, or the saved ones. */
static void place_hud(const SrGraphicsConfig *graphics) {
    int done;
    const SrGraphicsPlace *trying = mga2_hud_edit_places(&done);
    mga2_hud_place_step(trying ? trying : graphics->places);
    if (!done) return;
    SrGraphicsConfig changed = *graphics;
    char error[256] = "";
    memcpy(changed.places, trying, sizeof(changed.places));
    if (memcmp(changed.places, graphics->places, sizeof(changed.places)) &&
        !sr_graphics_config_save(&changed, error, sizeof(error)))
        fprintf(stderr, "options: %s\n", error);
    if (!ui_active()) open_item(PLACES);
}

void mga2_options_input(int open_pressed) {
    static int started;
    const SrGraphicsConfig *graphics = sr_graphics_config_get();
    if (!graphics) return;
    if (!started) {
        started = 1;
        uint32_t resolution = 1;
        s_started = *graphics;
        if (s_started.renderer != SR_GRAPHICS_RENDERER_SOFTWARE &&
            sr_graphics_effective_scale(&resolution, NULL, 0))
            s_text_scale = mga2_text_scale_for(resolution);
        sr_audio_set_volume((float)graphics->volume / 100.0f);
    }
    mga2_hud_parts_step(
        (graphics->hide_labels ? HUD_LABELS : 0u) | (graphics->hide_alert ? HUD_ALERT : 0u) |
        (graphics->hide_status ? HUD_STATUS : 0u) |
        /* With a mouse and keyboard map_marks.c says what they do instead. */
        (graphics->hide_dial || sr_input_active_device(NULL) != SR_DEVICE_GAMEPAD ? HUD_DIAL : 0u) |
        (graphics->hide_buttons || sr_input_active_device(NULL) != SR_DEVICE_GAMEPAD ?
             HUD_BUTTONS : 0u));
    place_hud(graphics);
    mga2_text_set_scale(graphics->smooth_text ? s_text_scale : 0);
    mga2_text_set_edge(graphics->dark_letters ? EDGE_DARK : EDGE_GAME);
    mga2_rumble_step();
    watch_export(&s_music);
    watch_export(&s_pictures);
    watch_export(&s_films);
    if (!s_open) {
        if (open_pressed && !ui_active()) open_page(0, CLOSE);     /* not over another screen */
        return;
    }
    int item = item_at(s_menu.cursor);
    if (s_menu.state == UI_CHOSEN && item != CLOSE) {
        if (item >= TO_GRAPHICS && item <= TO_FILES) {
            open_page(item - TO_GRAPHICS + 1, NONE);
            return;
        }
        if (item == PLACES) {
            s_open = 0;
            mga2_hud_edit_open(sr_graphics_config_get()->places);
            return;
        }
        if (item == SCENE) {
            s_open = 0;
            ui_close();
            mga2_skip_ask();
            return;
        }
        if (item == QUIT) {
            s_open = 0;
            ui_close();
            mga2_quit_ask(1);
            return;
        }
        if (item == MUSIC) start_export(&s_music);
        else if (item == PICTURES) start_export(&s_pictures);
        else if (item == FILM_FILES) start_export(&s_films);
        else if (item == RELOAD) sr_mga2_card_mods_reload();
        else if (item != VOLUME) options_change(NULL, s_menu.cursor, 1);
        else if (sr_graphics_config_get()->volume) options_change(NULL, s_menu.cursor, -1);
        else for (int i = 0; i < 10; i++) options_change(NULL, s_menu.cursor, 1);
        s_menu.state = UI_OPEN;
    }
    if (!open_pressed && s_menu.state == UI_BACK && s_page) {
        open_page(0, TO_GRAPHICS + s_page - 1);
        return;
    }
    if (open_pressed || s_menu.state != UI_OPEN) {
        s_open = 0;
        ui_close();
    }
}

void mga2_options_step(void) {
    static int held, skip_held, stick;
    DWORD process = 0;
    int now = sr_input_right_stick_button();
    int faster = GetAsyncKeyState(VK_F2) < 0;
    int skip = GetAsyncKeyState(VK_F4) < 0 && GetAsyncKeyState(VK_MENU) >= 0;
    if (faster || skip || GetAsyncKeyState(VK_F1) < 0)
        GetWindowThreadProcessId(GetForegroundWindow(), &process);
    if (process != GetCurrentProcessId()) faster = skip = 0;
    else now |= GetAsyncKeyState(VK_F1) < 0;
    mga2_options_input(now && !held);
    if (skip && !skip_held && !ui_active()) mga2_skip_ask();
    skip_held = skip;
    /* A stick is pressed in by accident easily, so it counts after a third of a second. */
    stick = sr_input_left_stick_button() ? stick + 1 : 0;
    int logos = mga2_title_hurry();
    sched_hurry(mga2_solid_eye_page() ? 3 : mga2_skip_on() || logos ? 2
                : (faster || stick > 20) && !ui_active());
    held = now;
}
