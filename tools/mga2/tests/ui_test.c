/* The port's own menus and the save list, without drawing. */
#include "autosave.h"
#include "card_labels.h"
#include "deck_find.h"
#include "graphics_config.h"
#include "input_config.h"
#include "deck_lesson.h"
#include "link_notice.h"
#include "quit_game.h"
#include "menu_pointer.h"
#include "title_screen.h"
#include "options_menu.h"
#include "save_picker.h"
#include "texture_export.h"
#include "skip_scene.h"
#include "first_game.h"
#include "save_words.h"
#include "solid_eye.h"
#include "training_save.h"
#include "smooth_text.h"
#include "text_entry.h"
#include "ui.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "ge_shared.h"
#include "recomp.h"

uint8_t g_scratchpad[SR_SCRATCHPAD_SIZE];
uint8_t *g_mem;
static GeState state;
GeState *ge_state_ptr(void) { return &state; }
void ge_list_begin(uint32_t address) { (void)address; }
void ge_list_end(void) {}
uint32_t sr_present_count(void) { return 0; }
void ge_execute_op(uint32_t op, uint32_t pc) { (void)op; (void)pc; }
static uint32_t pad_buttons;
int gui_on(void) { return 1; }
void mga2_button_icons_step(void) {}
int mga2_map_marks(void) { return 0; }
const uint8_t *mga2_button_icon_mask(int device, int value, int style) {
    (void)device; (void)value; (void)style;
    return NULL;
}
static HandCard hand_card;
static int hand_shown;
void mga2_menu_pointer_pressed(uint32_t pressed) { (void)pressed; }
int mga2_menu_hand(HandCard *card) { *card = hand_card; return hand_shown; }
static int reloads;
int sr_mga2_card_mods_count(void) { return 7 + reloads; }
int sr_mga2_card_mods_reload(void) { return ++reloads; }
uint32_t gui_buttons(void) { return pad_buttons; }
static int hurry;
void sched_hurry(int on) { hurry = on; }
static unsigned film_pictures;
unsigned mga2_film_pictures(void) { return film_pictures; }
static unsigned hidden_parts;
void mga2_rumble_step(void) {}
RecompFn sr_lookup(uint32_t address) { (void)address; return NULL; }
static uint32_t called[8];
static int calls;
void dispatch(CpuState *s, uint32_t target) { (void)s; called[calls++ & 7] = target; }
static RecompFn deck_update;
int sr_activate_dispatch_table(const SrDispatchTable *table) {
    if (table->entries[0].address == DECK_FIND_UPDATE) deck_update = table->entries[0].function;
    return 1;
}
const char *mga2_button_icon_name(int action) { (void)action; return ""; }
void mga2_hud_parts_step(unsigned hide) { hidden_parts = hide; }
static int on_link;
int mga2_menu_on_link(void) { return on_link; }
/* The title's program: its state at 0x48, the main cursor at 0x54 and the list's at 0x5c. */
static int title_on;
static uint32_t title[0x60];
int mga2_menu_main(MainMenu *menu) {
    memset(menu, 0, sizeof(*menu));
    if (title_on) menu->task = 0x1000;
    return title_on;
}
static int hand_nodes;
uint32_t mga2_menu_node(uint32_t layout, uint32_t id) {
    (void)layout;
    return !hand_nodes ? 0 : id == 0xac54ce ? 0x09100000u : id == 0x6aa461 ? 0x09100100u : 0;
}
uint32_t mga2_menu_read(uint32_t address) {
    if (title_on && address >= 0x1000 && address < 0x1060) return title[address - 0x1000];
    return g_mem && address >= 0x08000000u ? *(uint32_t *)(g_mem + (address - 0x08000000u)) : 0;
}
void mga2_menu_write(uint32_t address, uint32_t value) {
    if (address >= 0x1000 && address < 0x1060) title[address - 0x1000] = value;
    else if (g_mem) *(uint32_t *)(g_mem + (address - 0x08000000u)) = value;
}
static uint32_t fake_turn;
uint32_t mga2_menu_turn(void) { return fake_turn; }
uint32_t mga2_menu_turn_layout(void) { return 0; }
static SceneKind scene;
SceneKind mga2_menu_scene(void) { return scene; }
static int between;
int mga2_menu_between_missions(void) { return between; }
static int stores, store_works;
static uint8_t stored[0xbe90];
static char stored_place[64], stored_detail[256];
int sr_savedata_store(const char *save, const char *file, const uint8_t *data, uint32_t size,
                      const uint8_t key[16], const char *title, const char *place,
                      const char *detail) {
    stores++;
    if (strcmp(save, "AUTO") || strcmp(file, "00000000.000") || size != sizeof(stored) ||
        key[0] != 0x0a || strcmp(title, "GAME")) return 0;
    memcpy(stored, data, size);
    snprintf(stored_place, sizeof(stored_place), "%s", place);
    snprintf(stored_detail, sizeof(stored_detail), "%s", detail);
    return store_works;
}
static float volume = -1;
void sr_audio_set_volume(float value) { volume = value; }

#define UP 0x0010u
#define DOWN 0x0040u
#define RIGHT 0x0020u
#define LEFT 0x0080u
#define START 0x0008u
#define CIRCLE 0x2000u
#define CROSS 0x4000u

static int failures;
static char name[21];

static void check(const char *what, long long got, long long expected) {
    if (got == expected) return;
    fprintf(stderr, "FAIL: %s: got %lld, expected %lld\n", what, got, expected);
    failures++;
}

static void open_list(int purpose, const char *existing) {
    static SaveSlot slots[10];
    memset(slots, 0, sizeof(slots));
    for (int i = 0; i < 10; i++) {
        snprintf(slots[i].name, sizeof(slots[i].name), "%03d", i + 1);
        slots[i].exists = existing[i] == 'x';
        slots[i].written = slots[i].exists ? 100u + (unsigned)i : 0;
    }
    name[0] = 0;
    mga2_save_picker_open(purpose, slots, 10);
}

static void row(int index) { ui_point(100, 50.0f + 30.0f * (float)index + 15, 1, 1); }

static int poll(void) { return mga2_save_picker_poll(name); }

static int arrows, choices;         /* whether they were shown when the hand was drawn */
void f_088ce33c(CpuState *s);
void f_088ce33c_game(CpuState *s) {
    (void)s;
    arrows = (mga2_menu_read(0x09100014u) & 0x00400000u) != 0;
    choices = (mga2_menu_read(0x09100114u) & 0x00400000u) != 0;
}

/* The game shows them, then draws. */
static int drawn(uint32_t layout) {
    static CpuState cpu;
    mga2_menu_write(0x09100014u, 0x02c10000u);
    mga2_menu_write(0x09100114u, 0x02c10000u);
    cpu.r[4] = layout;
    f_088ce33c(&cpu);
    return arrows + choices;
}

static void test_card_labels(void) {
    HandCard card = {0x09200000u, 100, 164, 198, "USE", 1, 1};
    if (!(g_mem = calloc(1, 0x02000000u))) return;
    hand_nodes = hand_shown = 1;
    hand_card = card;
    sr_input_note_device(SR_DEVICE_MOUSE, 0);
    check("the game's own are gone before they are drawn", drawn(0x09200000u), 0);
    check("but not for the game", (mga2_menu_read(0x09100014u) & mga2_menu_read(0x09100114u)) >> 22 & 1, 1);
    check("other pictures are left alone", drawn(0x09300000u), 2);
    sr_input_note_device(SR_DEVICE_GAMEPAD, 0);
    check("and so is a hand held with a controller", drawn(0x09200000u), 2);
    for (int device = SR_DEVICE_MOUSE; device <= SR_DEVICE_GAMEPAD; device++) {
        CpuState cpu = {0};
        sr_input_note_device(device, 0);
        mga2_menu_write(0x09100014u, 0x02810000u);
        mga2_menu_write(0x09100114u, 0x02810000u);
        cpu.r[4] = 0x09200000u;
        f_088ce33c(&cpu);
        check("what the game has put away stays away", arrows + choices, 0);
        check("whatever is used", mga2_menu_read(0x09100114u), 0x02810000u);
    }
    hand_nodes = hand_shown = 0;
    memset(&hand_card, 0, sizeof(hand_card));
    free(g_mem);
    g_mem = NULL;
    sr_input_note_device(SR_DEVICE_MOUSE, 0);
    check("no hand, no labels", mga2_card_labels_step(), 0);
    hand_shown = 1;
    check("nothing to pick, no labels", mga2_card_labels_step(), 0);
    hand_card = card;
    check("labels over a card", mga2_card_labels_step(), 1);
    sr_input_note_device(SR_DEVICE_GAMEPAD, 0);
    check("a controller has the game's own", mga2_card_labels_step(), 0);
    sr_input_note_device(SR_DEVICE_MOUSE, 0);
    hand_card.mouse = 0;
    check("as has a mouse with other bindings", mga2_card_labels_step(), 0);
    hand_shown = 0;
    sr_input_note_device(SR_DEVICE_KEYBOARD, 0);
}

static void test_places(const SrGraphicsConfig *now) {
    SrMouseInput mouse;
    memset(&mouse, 0, sizeof(mouse));
    g_mem = calloc(1, 0x02000000u);     /* only for this: with it the screen is drawn */
    if (!g_mem) return;
    ui_step(CIRCLE);
    mga2_options_input(0);
    check("another screen", ui_active(), 1);
    sr_mouse_pointer(&mouse, 20, 20, 480, 272, 0);
    mga2_ui_pointer(&mouse);
    mga2_ui_present(0x04000000u, 3, 512);
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 1);
    mga2_ui_pointer(&mouse);
    mga2_ui_present(0x04000000u, 3, 512);
    sr_mouse_pointer(&mouse, 220, 70, 480, 272, 0);
    mga2_ui_pointer(&mouse);
    mga2_ui_present(0x04000000u, 3, 512);
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 0);
    sr_mouse_wheel(&mouse, 3);
    mga2_ui_pointer(&mouse);
    mga2_ui_present(0x04000000u, 3, 512);
    check("not saved yet", now->places[0].x, 0);
    sr_mouse_pointer(&mouse, 340, 140, 480, 272, 0);     /* Done */
    mga2_ui_pointer(&mouse);
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 1);
    mga2_ui_pointer(&mouse);
    mga2_ui_present(0x04000000u, 3, 512);
    mga2_options_input(0);
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 0);
    mouse.left_clicked = 1;                 /* letting go of Done, over a row of the options */
    int before = now->texture_scale;
    mga2_ui_pointer(&mouse);
    mga2_options_input(0);
    check("Done clicks nothing below it", now->texture_scale, before);
    check("dragged across", now->places[0].x, 200);
    check("and down", now->places[0].y, 50);
    check("the wheel makes it bigger", now->places[0].size, 115);
    check("others stay", now->places[1].x | now->places[1].y | (now->places[1].size ^ 100), 0);
    check("back in the options", ui_active(), 1);
    free(g_mem);
    g_mem = NULL;
}

static void find(const char *text) {
    check(text, mga2_options_find(text), 1);
}

static void test_options(void) {
    char folder[MAX_PATH], graphics[MAX_PATH], input[MAX_PATH];
    GetTempPathA(sizeof(folder), folder);
    snprintf(graphics, sizeof(graphics), "%smga2-ui-g-%lu.ini", folder, GetCurrentProcessId());
    snprintf(input, sizeof(input), "%smga2-ui-i-%lu.ini", folder, GetCurrentProcessId());
    FILE *empty = fopen(input, "wb");
    if (empty) fclose(empty);
    _putenv_s("SR_GRAPHICS_CONFIG", graphics);
    _putenv_s("SR_INPUT_CONFIG", input);
    check("graphics settings", sr_graphics_config_init(), 1);
    check("input settings", sr_input_init(), 1);
    const SrGraphicsConfig *now = sr_graphics_config_get();

    mga2_options_input(0);
    check("starts at full volume", volume == 1.0f, 1);
    check("closed", ui_active(), 0);
    mga2_options_input(1);
    check("opens", ui_active(), 1);
    find("Full screen");
    ui_step(RIGHT);
    check("no full screen without a window", now->fullscreen, 0);
    sr_window_note_fullscreen(0);
    ui_step(RIGHT);
    check("full screen", now->fullscreen, 1);
    check("asks the window", sr_window_take_fullscreen(), 1);
    sr_window_note_fullscreen(1);
    ui_step(LEFT);
    check("windowed", now->fullscreen, 0);
    check("asks again", sr_window_take_fullscreen(), 0);
    mga2_options_find("Return");
    ui_scroll(-3);
    check("the wheel stays within a short list", ui_active(), 1);
    find("Volume");
    ui_step(LEFT);
    check("quieter", now->volume, 90);
    check("at once", volume == 0.9f, 1);
    ui_step(RIGHT);
    ui_step(RIGHT);
    check("never past full", now->volume, 100);
    for (int i = 0; i < 12; i++) ui_step(LEFT);
    check("nor below silent", now->volume, 0);
    ui_step(CIRCLE);
    mga2_options_input(0);
    check("confirm goes back to full", now->volume, 100);
    ui_step(CIRCLE);
    mga2_options_input(0);
    check("then down", now->volume, 90);
    ui_step(DOWN);
    ui_step(CIRCLE);
    mga2_options_input(0);
    check("the next row leads to the graphics", ui_active(), 1);
    ui_step(CROSS);
    mga2_options_input(0);
    check("back leads out of them", ui_active(), 1);
    find("Character outlines");
    ui_step(CIRCLE);
    mga2_options_input(0);
    check("confirm changes too", now->outlines, SR_GRAPHICS_OUTLINES_SHARPER);
    check("and stays open", ui_active(), 1);
    static const struct { const char *text; size_t at; int first; } toggles[] = {
        {"Surface detail", offsetof(SrGraphicsConfig, smooth_surfaces), 0},
        {"Cutscenes", offsetof(SrGraphicsConfig, smooth_video), 0},
        {"Fill ultrawide screens", offsetof(SrGraphicsConfig, ultrawide), 1},
        {"Pause when another window", offsetof(SrGraphicsConfig, pause_unfocused), 1},
        {"Reels", offsetof(SrGraphicsConfig, title_films), 0},
        {"Flashing", offsetof(SrGraphicsConfig, calm_flashing), 1},
        {"Edges of letters", offsetof(SrGraphicsConfig, dark_letters), 1},
        {"Letters", offsetof(SrGraphicsConfig, smooth_text), 1},
    };
    for (size_t i = 0; i < sizeof(toggles) / sizeof(toggles[0]); i++) {
        const uint32_t *value = (const uint32_t *)((const char *)now + toggles[i].at);
        find(toggles[i].text);
        check(toggles[i].text, *value, toggles[i].first);
        ui_step(RIGHT);
        check(toggles[i].text, *value, !toggles[i].first);
    }
    mga2_options_input(0);
    check("the game's letters in use at once", mga2_text_scale(), 0);
    find("Edges of letters");
    ui_step(RIGHT);
    check("which have only one edge", now->dark_letters, 0);
    find("Letters");
    ui_step(RIGHT);
    mga2_options_input(0);
    check("smoother letters too", mga2_text_scale(), 2);
    check("with the edge that was chosen", mga2_text_edge(), EDGE_GAME);
    find("Labels");
    ui_step(RIGHT);
    sr_input_note_device(SR_DEVICE_GAMEPAD, 0);
    mga2_options_input(0);
    check("buttons shown to a controller", hidden_parts >> 3, 0);
    check("labels hidden", hidden_parts & 1u, 1);
    check("alert shown", hidden_parts >> 1 & 1u, 0);
    find("Alert");
    ui_step(RIGHT);
    mga2_options_input(0);
    check("alert hidden", hidden_parts >> 1 & 1u, 1);
    static const char *const parts[] = {"Status", "Camera dial", "Buttons at the sides"};
    for (int i = 0; i < 3; i++) {
        find(parts[i]);
        ui_step(RIGHT);
    }
    mga2_options_input(0);
    check("everything hidden", hidden_parts, 31);
    static const char *const all[] = {"Alert", "Status", "Labels", "Camera dial",
                                      "Buttons at the sides"};
    for (int again = 0; again < 2; again++) {
        for (int i = 0; i < 5; i++) {
            find(all[i]);
            ui_step(RIGHT);
        }
        sr_input_note_device(SR_DEVICE_MOUSE, 0);
        mga2_options_input(0);
        check("a mouse needs no buttons on the screen", hidden_parts, again ? 31 : 24);
    }
    sr_input_note_device(SR_DEVICE_KEYBOARD, 0);
    find("Move and resize");
    test_card_labels();
    test_places(now);
    find("Swap");
    ui_step(RIGHT);
    check("swap", sr_input_config_get()->swap_confirm, 1);
    float heavy, light;
    check("still until asked", sr_input_take_rumble(&heavy, &light), 0);
    check("rumble starts medium", sr_input_config_get()->rumble, 2);
    find("Controller rumble");
    ui_step(RIGHT);
    check("strong", sr_input_config_get()->rumble, 3);
    check("felt at once", sr_input_take_rumble(&heavy, &light) > 0, 1);
    check("once", sr_input_take_rumble(&heavy, &light), 0);
    ui_step(RIGHT);
    check("off", sr_input_config_get()->rumble, 0);
    check("and still", sr_input_take_rumble(&heavy, &light), 0);
    SrInputConfig read;
    char written[8192] = "", problem[256];
    FILE *file_in = fopen(input, "rb");
    if (file_in) {
        written[fread(written, 1, sizeof(written) - 1, file_in)] = 0;
        fclose(file_in);
    }
    sr_input_config_defaults(&read);
    check("input file reads", sr_input_config_parse(&read, written, problem, sizeof(problem)), 1);
    check("saved rumble", read.rumble, 0);
    ui_step(CROSS);
    mga2_options_input(0);
    ui_step(CROSS);
    mga2_options_input(0);
    check("back closes", ui_active(), 0);
    find("Quit the game");
    ui_step(CIRCLE);
    mga2_options_input(0);
    check("quitting asks first", ui_active(), 1);
    ui_step(DOWN);
    ui_step(CIRCLE);
    mga2_options_input(0);
    mga2_quit_step();
    check("then quits", sr_window_take_quit(), 1);
    check("once", sr_window_take_quit(), 0);
    check("with nothing left open", ui_active(), 0);
    mga2_options_input(1);
    mga2_options_input(0);
    ui_step(DOWN);
    mga2_options_input(1);
    check("the same button closes", ui_active(), 0);
    open_list(SAVE_PICK_LOAD, "x.........");
    mga2_options_input(1);
    ui_step(CROSS);
    check("does not cover the save list", poll(), SAVE_PICK_CANCELLED);

    SrGraphicsConfig saved;
    char text[4096] = "", error[256];
    FILE *file = fopen(graphics, "rb");
    if (file) {
        text[fread(text, 1, sizeof(text) - 1, file)] = 0;
        fclose(file);
    }
    sr_graphics_config_defaults(&saved);
    check("saved file reads", sr_graphics_config_parse(&saved, text, error, sizeof(error)), 1);
    check("saved volume", saved.volume, 90);
    check("saved smoothing", saved.smooth_surfaces & saved.smooth_video, 1);
    check("saved wide screens", saved.ultrawide, 0);
    check("saved new ones", saved.pause_unfocused | !saved.title_films | saved.calm_flashing |
          saved.dark_letters, 0);
    check("saved labels", saved.hide_labels, 1);
    check("saved place", saved.places[0].x == 200 && saved.places[0].y == 50 &&
          saved.places[0].size == 115 && saved.places[5].size == 100, 1);
    check("saved alert", saved.hide_alert, 1);
    check("saved others", saved.hide_status & saved.hide_dial & saved.hide_buttons, 1);
    mga2_ui_game_buttons(0);
    DeleteFileA(graphics);
    DeleteFileA(input);
}

/* No disc and no picture here. */
int mga2_texture_from_disc(const char *stage, const char *pack, uint32_t index, Mga2Picture *out) {
    (void)stage; (void)pack; (void)index;
    memset(out, 0, sizeof(*out));
    return 0;
}

static void test_link(void) {
    check("other rows start", mga2_game_buttons(CIRCLE), CIRCLE);
    on_link = 1;
    check("moving is fine", mga2_game_buttons(UP), UP);
    for (int turn = 0; turn < 3; turn++) {
        check("quit game is not for the game", mga2_game_buttons(turn == 1 ? START : CIRCLE), 0);
        check("and asks", ui_active(), 1);
        if (turn == 1) ui_step(CROSS);
        else {
            if (turn) ui_step(DOWN);
            ui_step(CIRCLE);
        }
        uint32_t closing = turn == 1 ? CROSS : CIRCLE;
        check("closing press stays here", mga2_game_buttons(closing), 0);
        check("closed", ui_active(), 0);
        check("no is chosen first, back is no", sr_window_take_quit(), turn == 2);
        check("still held", mga2_game_buttons(closing), 0);
        check("stays closed", ui_active(), 0);
        check("released", mga2_game_buttons(0), 0);
        check("can move on", mga2_game_buttons(UP), UP);
        mga2_game_buttons(0);
    }
    on_link = 0;
}


static void test_skip(void) {
    int circles = 0, last = 0, presses = 0;
    mga2_game_buttons(0);
    scene = SCENE_WAITING;
    mga2_skip_ask();
    check("nothing to skip in a menu", mga2_skip_on(), 0);
    scene = SCENE_TURN;
    mga2_skip_ask();
    check("nor in a turn", mga2_skip_on(), 0);
    scene = SCENE_TALK;
    mga2_skip_ask();
    check("speech can be skipped", mga2_skip_on(), 1);
    mga2_options_step();
    check("as fast as it goes", hurry, 2);
    for (int i = 0; i < 70; i++) {
        int now = mga2_game_buttons(0) == CIRCLE;
        circles += now;
        presses += now && !last;
        last = now;
    }
    check("pressed again and again", presses >= 9 && circles < 40, 1);
    while (mga2_game_buttons(0) != CIRCLE) {}
    scene = SCENE_WAITING;
    check("lets go when a menu comes", mga2_game_buttons(0), 0);
    check("not at once: it may pass", mga2_skip_on(), 1);
    scene = SCENE_OTHER;
    for (int i = 0; i < 100; i++) check("no presses without speech", mga2_game_buttons(0), 0);
    check("still going", mga2_skip_on(), 1);
    scene = SCENE_WAITING;
    for (int i = 0; i < 30; i++) check("nothing pressed in a pause", mga2_game_buttons(0), 0);
    check("a pause between film and speech does not stop it", mga2_skip_on(), 1);
    for (int i = 0; i < 30; i++) check("nothing pressed in the menu", mga2_game_buttons(0), 0);
    check("stops there", mga2_skip_on(), 0);
    mga2_options_step();
    check("at normal speed", hurry, 0);
    check("the player goes on", mga2_game_buttons(UP), UP);
    mga2_game_buttons(0);

    scene = SCENE_TALK;
    mga2_skip_ask();
    check("a button", mga2_game_buttons(CROSS), 0);
    check("stops it", mga2_skip_on(), 0);
    mga2_game_buttons(0);
    mga2_skip_ask();
    mga2_skip_ask();
    check("so does asking again", mga2_skip_on(), 0);

    scene = SCENE_OTHER;
    mga2_skip_ask();
    for (int i = 0; i < 5000; i++) {
        film_pictures++;
        mga2_game_buttons(0);
    }
    check("a long film", mga2_skip_on(), 1);
    for (int i = 0; i < 2000; i++) mga2_game_buttons(0);
    check("but not for good", mga2_skip_on(), 0);
    scene = SCENE_WAITING;
}

/* ---- finding cards in the deck editor, over a made-up game ---- */

#define DECK 0x09000000u
#define PLAYER 0x09100000u
#define TEXTS_AT 0x09200000u

static void put32(uint32_t at, uint32_t value) { memcpy(g_mem + (at - 0x08000000u), &value, 4); }
static void put16(uint32_t at, int value) {
    int16_t half = (int16_t)value;
    memcpy(g_mem + (at - 0x08000000u), &half, 2);
}
static int get16(uint32_t at) {
    int16_t value;
    memcpy(&value, g_mem + (at - 0x08000000u), 2);
    return value;
}

static void fill_deck_list(const int *cards, int count) {
    for (int view = 0; view < 2; view++) {
        put16(DECK + 0x4cu + (uint32_t)view * 2u, count);
        for (int i = 0; i < 0x24e; i++)
            put16(DECK + 0x50u + (uint32_t)(view * 0x24e + i) * 2u, i < count ? cards[i] : -1);
    }
}

/* One picture: the menu's part, then the game's. */
static void deck_frame(void) {
    CpuState cpu;
    memset(&cpu, 0, sizeof(cpu));
    cpu.r[4] = DECK;
    mga2_deck_find_step();
    calls = 0;
    if (deck_update) deck_update(&cpu);
}

static void type(const char *text) { while (*text) mga2_deck_find_key(*text++); }

static int only_enter(void *context, int key) { return *(int *)context && key == SR_KEY_ENTER; }
static int nothing(void *context, int key) { (void)context; (void)key; return 0; }
static uint32_t keyboard(int down) {
    return sr_input_buttons(only_enter, &down, nothing, NULL, nothing, NULL);
}

static void test_typing(void) {
    check("Enter is a button", keyboard(1) != 0, 1);
    sr_input_set_typing(1);
    check("not while typing", keyboard(1), 0);
    sr_input_set_typing(0);
    check("nor while still held", keyboard(1), 0);
    check("Escape does not quit yet", sr_input_typing(), 1);
    check("released", keyboard(0), 0);
    check("a button again", keyboard(1) != 0, 1);
    Sleep(520);
    check("typing is over", sr_input_typing(), 0);
}

static char entered[64];
static int entry(uint32_t kinds, int limit) {
    return mga2_text_entry("Password", "", kinds, limit, entered);
}
static void picture(uint32_t buttons) {
    pad_buttons = buttons;
    mga2_ui_present(0x04000000u, 3, 512);
    pad_buttons = 0;
    mga2_ui_present(0x04000000u, 3, 512);
}
static void key(int typed) { sr_input_add_typed(typed); }

static void test_entry(void) {
    g_mem = calloc(1, 0x02000000u);
    if (!g_mem) return;
    key('z');                               /* nothing is asking yet */
    check("asking", entry(TEXT_UPPER, 5), TEXT_TYPING);
    check("it is on", ui_active() && sr_input_typing(), 1);
    check("nothing waits from before", sr_input_typed(), 0);
    for (const char *c = "a1 b!cdefg"; *c; c++) key(*c);
    picture(0);
    check("still asking", entry(TEXT_UPPER, 5), TEXT_TYPING);
    key(SR_TYPED_DELETE);
    key(SR_TYPED_ENTER);
    key('X');                               /* too late */
    picture(0);
    check("done", entry(TEXT_UPPER, 5), TEXT_DONE);
    check("capitals and digits, as many as fit", strcmp(entered, "A1BC"), 0);
    check("closed", ui_active(), 0);
    check("Escape does not quit yet", sr_input_typing(), 1);

    entry(TEXT_UPPER, 5);                   /* with a controller, from Q */
    picture(0);
    picture(CIRCLE);
    picture(RIGHT);
    picture(CIRCLE);
    picture(LEFT);
    picture(LEFT);                          /* round to P */
    picture(CIRCLE);
    picture(DOWN);
    picture(CIRCLE);                        /* L is the nearest */
    picture(0x4000u);                       /* and Cross takes it back */
    check("not out yet", entry(TEXT_UPPER, 5), TEXT_TYPING);
    picture(0x0008u);
    check("Start is done", entry(TEXT_UPPER, 5), TEXT_DONE);
    check("QWP", strcmp(entered, "QWP"), 0);

    entry(0, 40);                           /* every kind, a long one, and out with Escape */
    picture(0);
    for (const char *c = "Ab 3?"; *c; c++) key(*c);
    key(SR_TYPED_DOWN);
    picture(0);
    check("anything goes", entry(0, 40), TEXT_TYPING);
    key(SR_TYPED_ESCAPE);
    picture(0);
    check("cancelled", entry(0, 40), TEXT_CANCELLED);
    check("the answer is as it was", strcmp(entered, "QWP"), 0);

    entry(TEXT_UPPER, 12);                  /* clicked: A is the first of the third row */
    SrMouseInput mouse;
    memset(&mouse, 0, sizeof(mouse));
    picture(0);
    sr_mouse_pointer(&mouse, 132, 169, 480, 272, 0);
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 1);
    check("the click is not the game's", mga2_ui_pointer(&mouse), 1);
    picture(0);
    key(SR_TYPED_ENTER);
    picture(0);
    check("clicked and done", entry(TEXT_UPPER, 12), TEXT_DONE);
    check("A", strcmp(entered, "A"), 0);
    free(g_mem);
    g_mem = NULL;
}

void f_088a2d00_game(CpuState *s) { called[calls++ & 7] = s->r[5]; }
void f_088a7de0(CpuState *s);
void f_088a7de0_game(CpuState *s) { s->r[2] = 0x84; }

void f_088cf268(CpuState *s);
void f_088cf268_game(CpuState *s) { called[calls++ & 7] = s->r[5]; }
static void test_calm_arrow(void) {
    static CpuState cpu;
    const uint32_t layout = 0x09400000u, first = 0x09401000u, arrow = 0x09402000u;
    float speed = 1;
    if (!(g_mem = calloc(1, 0x02000000u))) return;
    *(uint32_t *)(g_mem + (layout + 0xa8 - 0x08000000u)) = first;
    *(uint32_t *)(g_mem + (first - 0x08000000u)) = arrow;
    *(uint32_t *)(g_mem + (first + 4 - 0x08000000u)) = 0x123456;
    *(uint32_t *)(g_mem + (arrow + 4 - 0x08000000u)) = 0xbe7797;
    memcpy(g_mem + (first + 0x18 - 0x08000000u), &speed, 4);
    memcpy(g_mem + (arrow + 0x18 - 0x08000000u), &speed, 4);
    cpu.r[4] = layout;
    cpu.r[5] = 0xbe7797;
    SrGraphicsConfig config = *sr_graphics_config_get();
    char problem[128];
    config.calm_flashing = 0;
    check("flashing as made", sr_graphics_config_save(&config, problem, sizeof(problem)), 1);
    f_088cf268(&cpu);
    memcpy(&speed, g_mem + (arrow + 0x18 - 0x08000000u), 4);
    check("the arrow as made", speed == 1, 1);
    config.calm_flashing = 1;
    check("calm flashing", sr_graphics_config_save(&config, problem, sizeof(problem)), 1);
    f_088cf268(&cpu);
    memcpy(&speed, g_mem + (arrow + 0x18 - 0x08000000u), 4);
    check("a calmer arrow", speed >= 0.05f && speed < 0.1f, 1);   /* 0.8 seconds on and off */
    memcpy(&speed, g_mem + (first + 0x18 - 0x08000000u), 4);
    check("nothing else", speed == 1, 1);
    DeleteFileA(sr_graphics_config_path());
    free(g_mem);
    g_mem = NULL;
}

void f_089b05f4(CpuState *s);
static uint32_t film_at_end, signalled, signalled_flags, signals;
void sr_syscall_lib(CpuState *s, const char *library, uint32_t nid) {
    check("the signal", !strcmp(library, "ThreadManForUser") && nid == 0x3f53e640u && s->r[5] == 1, 1);
    signals++;
    signalled = s->r[4];
    signalled_flags = *(uint32_t *)(g_mem + (0x0940008cu - 0x08000000u));
    s->r[2] = s->r[4] = s->r[5] = 0;
}
void f_089b05f4_game(CpuState *s) { film_at_end = s->r[4]; }
/* The thread that shows a film's pictures is told to end before its wait is let go, once. */
static void test_film_stop(void) {
    static CpuState cpu;
    const uint32_t film = 0x09400000u;
    static const struct { uint32_t flags, signals, left; } cases[] = {
        {0xd4000001u, 1, 0xdc000001u}, {0xd6000000u, 0, 0xd6000000u}, {0xd0000000u, 0, 0xd0000000u}};
    if (!(g_mem = calloc(1, 0x02000000u))) return;
    uint32_t *flags = (uint32_t *)(g_mem + (film + 0x8c - 0x08000000u));
    *(uint32_t *)(g_mem + (film + 0x98 - 0x08000000u)) = 0x1b4;
    for (int i = 0; i < 3; i++) {
        signals = film_at_end = 0;
        *flags = cases[i].flags;
        cpu.r[4] = film;
        cpu.r[5] = 7;
        f_089b05f4(&cpu);
        check("signals", signals, cases[i].signals);
        check("flags after", *flags, cases[i].left);
        check("the game's own end", film_at_end == film && cpu.r[5] == 7, 1);
    }
    check("the picture semaphore", signalled, 0x1b4);
    check("told to end first", signalled_flags, 0xdc000001u);
    free(g_mem);
    g_mem = NULL;
}

static void test_solid_eye(void) {
    static CpuState cpu;
    g_mem = calloc(1, 0x02000000u);
    if (!g_mem) return;
    const uint32_t other = 0x09410000u, page = 0x09411000u;
    check("no tasks, no page", mga2_solid_eye_page(), 0);
    mga2_menu_write(0x08a79890u, other);
    mga2_menu_write(other, 0x08a79890u);
    mga2_menu_write(other + 4, 0x08888514u);
    check("another task is no page", mga2_solid_eye_page(), 0);
    mga2_menu_write(other, page);
    mga2_menu_write(page, 0x08a79890u);
    mga2_menu_write(page + 4, 0x089a6da8u);
    check("the page about the viewer", mga2_solid_eye_page(), 1);
    int hidden = 1;
    while (hidden < 5000 && mga2_solid_eye_page()) hidden++;
    check("a page that waits is shown", hidden > 650 && hidden < 1000, 1);
    check("and stays", mga2_solid_eye_page(), 0);
    mga2_menu_write(other, 0x08a79890u);
    check("gone", mga2_solid_eye_page(), 0);
    mga2_menu_write(other, page);
    check("the next page is hidden again", mga2_solid_eye_page(), 1);
    const uint32_t state = 0x09412000u;
    mga2_menu_write(0x089eca20u, state);
    mga2_menu_write(state + 8, 0x1201u);
    mga2_solid_eye_step();
    check("a save cannot bring the 3D mode back", (int)mga2_menu_read(state + 8), 0x1001);
    cpu.r[31] = 0x08805c44u;
    f_088a7de0(&cpu);
    check("the game's places", (int)cpu.r[2], 0x84);
    cpu.r[31] = 0x09a163e0u;
    f_088a7de0(&cpu);
    check("no theatre in the menu", (int)cpu.r[2], 0x8c);

    const uint32_t turn = 0x09400000u, menu = 0x09401000u, rows = 0x09402000u, list = 0x09403000u;
    uint32_t inside = 0x09404000u, flags = inside + 20;
    *(uint32_t *)(g_mem + (turn + 0x1b4 - 0x08000000u)) = menu;
    *(uint32_t *)(g_mem + (menu + 0xc - 0x08000000u)) = rows;
    *(uint32_t *)(g_mem + (rows + 0x4c - 0x08000000u)) = list;
    *(uint32_t *)(g_mem + (list + 0xc - 0x08000000u)) = inside;
    *(uint32_t *)(g_mem + (flags - 0x08000000u)) = 0x14;
    mga2_solid_eye_step();
    check("not in a turn", *(int *)(g_mem + (flags - 0x08000000u)), 0x14);
    fake_turn = turn;
    mga2_solid_eye_step();
    check("the cursor passes over it", *(int *)(g_mem + (flags - 0x08000000u)), 0x12);
    const uint32_t save = inside + 36, player = 0x09405000u;
    *(uint32_t *)(g_mem + (save - 0x08000000u)) = 0x12;
    *(uint32_t *)(g_mem + 0x009eca24u) = player;
    memcpy(g_mem + (player + 0x28 - 0x08000000u), "a0001", 6);
    mga2_training_save_step();
    check("saving in a mission is up to the game", *(int *)(g_mem + (save - 0x08000000u)), 0x12);
    memcpy(g_mem + (player + 0x28 - 0x08000000u), "tu0000", 7);
    mga2_training_save_step();
    check("saving in the training", *(int *)(g_mem + (save - 0x08000000u)), 0x14);
    fake_turn = 0;
    free(g_mem);
    g_mem = NULL;
}
void f_088a2d00(CpuState *s);

/* The question before the lesson about the deck editor. */
static void bytes(uint32_t at, const char *hex) {
    for (unsigned value; sscanf(hex, "%2x", &value) == 1; hex += 2)
        g_mem[at++ - 0x08000000u] = (uint8_t)value;
}

static int lesson(int choice) {     /* the first 45 bytes: 1 as made, 2 waiting, 3 cut short */
    const uint32_t script = 0x09400000u, blocks = script + 4 + 240 * 4, story = 0x09500000u;
    const uint32_t lesson = blocks + 0x100 + 4 + 0x1000, theatre = blocks + 0x100 + 4 + 0x800;
    const uint32_t part = lesson + 164;
    static const char made[] = "371210011fc3b6a06ac92b0805069d7877d00073c6000073c700007423 00c100";
    uint8_t *at = g_mem + (part - 0x08000000u), before[64];
    memset(g_mem + (script - 0x08000000u), 0, 0x3000);
    mga2_menu_write(0x08a7c3c8u, script);
    mga2_menu_write(0x08a7c3d8u, blocks);
    mga2_menu_write(blocks, 0x100);
    mga2_menu_write(script + 4 + 211 * 4, 0x03001000u);
    mga2_menu_write(script + 4 + 196 * 4, 0x03000800u);
    bytes(theatre, "8d4674");
    bytes(part, "371210011fc3b6a06ac92b0805069d7877d00073c6000073c70000742300c100");
    (void)made;
    memcpy(before, at, sizeof(before));
    mga2_menu_write(0x089eca28u, story);
    mga2_menu_write(story, 11);
    strcpy((char *)g_mem + 0x009f2a16u, "/stage/intermission/");
    mga2_deck_lesson_step();
    check("lesson: nothing before its time", memcmp(at, before, sizeof(before)), 0);
    mga2_menu_write(story, 12);
    mga2_deck_lesson_step();
    check("lesson: it will wait", at[0] == 0x6a && at[24] == 0, 1);
    check("lesson: the theatre is not announced", g_mem[theatre + 2 - 0x08000000u], 0);
    mga2_deck_lesson_step();
    check("lesson: not asked yet", ui_active(), 0);
    mga2_menu_write(story, 13);
    mga2_deck_lesson_step();
    check("lesson: asked", ui_active(), 1);
    ui_step(0);
    if (choice < 0) ui_step(0x4000u);
    else {
        if (choice) ui_step(0x0040u);
        ui_step(0x2000u);
    }
    mga2_deck_lesson_step();
    check("lesson: answered", ui_active(), 0);
    int result = !memcmp(at, before, sizeof(before)) ? 1
               : !memcmp(at, before, 27) && at[27] == 0x6d && at[39] == 0 && at[40] == 0x08 &&
                 at[44] == 0 && !memcmp(at + 45, before + 45, 19) ? 3 : 2;
    mga2_deck_lesson_step();
    check("lesson: asked once", ui_active(), 0);
    mga2_menu_write(story, 14);
    mga2_deck_lesson_step();
    return result;
}

static void test_deck_lesson(void) {
    if (!(g_mem = calloc(1, 0x02000000u))) return;
    check("lesson: played", lesson(0), 1);
    check("lesson: skipped", lesson(1), 3);
    check("lesson: back is to play it", lesson(-1), 1);
    free(g_mem);
    g_mem = NULL;
}

static void test_save_words(void) {
    char out[256];
    const char *full = mga2_save_words(
        "Insufficient space on the Memory Stick\x1f+.\nThis game requires at least 544KB\nof free.\n",
        1, out, sizeof(out));
    check("the sizes are kept", full && !strcmp(full,
        "Not enough space for save data.\nThis game requires at least 544KB\nof free.\n"), 1);
    check("other text is left", mga2_save_words("Checking the door\n", 1, out, 256) == NULL, 1);
    check("other languages too", mga2_save_words("Controllo Memory Stick\n", 1, out, 256) == NULL,
          1);
    check("with the autosave", strstr(mga2_save_words("Checking Memory Stick\n", 1, out, 256),
                                      "automatically") != NULL, 1);
    check("without it", strstr(mga2_save_words("Checking Memory Stick\n", 0, out, 256),
                               "automatically") == NULL, 1);
    check("what saving in a mission does", strstr(mga2_save_words(
        "Abort the current mission.\n", 1, out, 256), "Save") != NULL, 1);
    check("the first game", strstr(mga2_save_words(
        "One card and 1/100th of the PTS\nearned in the previous title,\ncan be transferred.\n", 1,
        out, 256), "Did you play") != NULL, 1);
    static uint8_t first[0x8000];
    check("no save for this game", mga2_first_game_save("ULUS10077", first, sizeof(first)), 0);
    check("one of the first", mga2_first_game_save("ULUS10006", first, sizeof(first)), 0x7884);
    check("with cards", first[0x457c] & first[0x467b], 1);
    check("and points", first[0x49dc] | first[0x49dd] << 8, 5400);
    check("not in a small place", mga2_first_game_save("ULUS10006", first, 100), 0);
    check("no icon yet", mga2_save_icon_step(), 0);
    g_mem = calloc(1, 0x02000000u);
    if (!g_mem) return;
    CpuState cpu;
    memset(&cpu, 0, sizeof(cpu));
    cpu.r[5] = 0x09000000u;
    calls = 0;
    f_088a2d00(&cpu);
    check("the game's text", called[0], 0x09000000u);
    strcpy((char *)g_mem + 0x01000000u, "Delete data on the Memory Stick\x1f+\nto make space?\n");
    cpu.r[5] = 0x09000000u;
    f_088a2d00(&cpu);
    check("ours", strcmp((char *)g_mem + (called[1] - 0x08000000u),
                         "Delete some of your save data\nto make space?\n"), 0);
    const SrGraphicsConfig *graphics = sr_graphics_config_get();
    int on = graphics && graphics->autosave, longer = 0;
    strcpy((char *)g_mem + 0x01000000u, "Checking Memory Stick\n");
    cpu.r[5] = 0x09000000u;
    f_088a2d00(&cpu);
    check("the icon with its message", mga2_save_icon_step(), on);
    strcpy((char *)g_mem + 0x01000000u, "\x80.");          /* as the game has it */
    cpu.r[5] = 0x09000000u;
    f_088a2d00(&cpu);
    while (longer < 100 && mga2_save_icon_step()) longer++;
    check("and until the message goes", longer, on ? 45 : 0);
    check("no dots between our lines", called[calls - 1] != 0x09000000u, on);
    strcpy((char *)g_mem + 0x01000000u, "Start a new game?\n");
    cpu.r[5] = 0x09000000u;
    f_088a2d00(&cpu);
    strcpy((char *)g_mem + 0x01000000u, "...");
    cpu.r[5] = 0x09000000u;
    f_088a2d00(&cpu);
    check("dots elsewhere stay", called[calls - 1], 0x09000000u);
    free(g_mem);
    g_mem = NULL;
}

static void test_deck(void) {
    static const struct { const char *name; int cost, key, set, owned, deck; } cards[6] = {
        {"Stun Grenade", 6, 0x42, 0, 4, 2}, {"Action+", 5, 0x40, 0, 1, 1},
        {"Ration", 4, 0x41, 2, 3, 0}, {"Front Evade", 5, 0x3f, 2, 2, 0},
        {"Snake", 12, 0x2b, 1, 4, 4}, {"Chaff Grenade", 7, 0x42, 1, 1, 0}};
    static const int all[6] = {0, 1, 2, 3, 4, 5};
    DeckFilter filter;
    int16_t from[6], to[6];
    g_mem = calloc(1, 0x02000000u);
    if (!g_mem) return;
    put32(0x08a79670u, DECK);
    put32(DECK, 0x08a79670u);
    put32(DECK + 4u, 0x09a14420u);
    put32(DECK + 0x18u, DECK >> 4);
    put32(0x089eca20u, PLAYER);
    put32(0x08a75d70u, 0x123456u);
    put32(0x089f2ab0u, 1);
    put32(0x089f2ab8u, 0x123456u);
    put32(0x089f2abcu, 0);
    put32(0x089f3ab4u, TEXTS_AT);
    put32(TEXTS_AT + 4u, TEXTS_AT + 0x100u);
    put32(TEXTS_AT + 8u, TEXTS_AT + 0x1000u);
    for (int i = 0; i < 6; i++) {
        uint32_t card = 0x08a910d4u + (uint32_t)i * 0x34u, list = TEXTS_AT + 0x4000u + (uint32_t)i * 64u;
        int values[] = {cards[i].key, -9999, 0x62, cards[i].set, -9999, 0x91, 4, -9999, -19999};
        from[i] = (int16_t)i;
        put32(card + 0x14u, list);
        put16(card + 0x10u, cards[i].cost);
        for (int k = 0; k < 9; k++) put16(list + (uint32_t)k * 2u, values[k]);
        g_mem[PLAYER + 0x5480u + (uint32_t)i - 0x08000000u] = (uint8_t)cards[i].owned;
        g_mem[DECK + 0xe26u + (uint32_t)i - 0x08000000u] = (uint8_t)cards[i].deck;
        put32(TEXTS_AT + 0x100u + (uint32_t)i * 4u, 0x80000000u | (uint32_t)i * 32u);
        snprintf((char *)g_mem + (TEXTS_AT + 0x1000u + (uint32_t)i * 32u - 0x08000000u), 32, "%s\n",
                 cards[i].name);
    }
    for (int i = 1; i <= 5; i++) {      /* every type is told apart */
        static const int expected[6] = {0, 0, 1, 3, 2, 4};
        memset(&filter, 0, sizeof(filter));
        filter.type = i;
        check("cards of a type", mga2_deck_find_list(DECK, 0, &filter, from, 6, to), i == 1 ? 2 : 1);
        check("the right card", to[0], expected[i]);
    }
    memset(&filter, 0, sizeof(filter));
    filter.copies = COPIES_CAN_ADD;
    check("another copy", mga2_deck_find_list(DECK, 0, &filter, from, 6, to), 4);
    check("the one at its limit is left out", to[3], 5);
    memset(&filter, 0, sizeof(filter));
    filter.cost = 2;
    filter.set = 3;
    check("cost and set", mga2_deck_find_list(DECK, 0, &filter, from, 6, to), 1);
    check("both hold", to[0], 3);
    memset(&filter, 0, sizeof(filter));
    filter.sort = SORT_CHEAP;
    check("sorting keeps all", mga2_deck_find_list(DECK, 0, &filter, from, 6, to), 6);
    check("cheapest", to[0], 2);
    check("equal ones stay in order", to[1] * 10 + to[2], 13);
    filter.sort = SORT_NAME;
    mga2_deck_find_list(DECK, 0, &filter, from, 6, to);
    check("by name", to[0] * 10 + to[5], 10);

    /* in the list, on the fourth card */
    fill_deck_list(all, 6);
    put16(DECK + 0x639cu, 2);
    put16(DECK + 0x6398u, 5);
    put16(DECK + 0x6396u, 5);
    put16(DECK + 0x6394u, 5);
    deck_frame();
    deck_frame();
    check("only the game's update", calls, 1);
    check("nothing is changed", get16(DECK + 0x4cu), 6);
    check("no key opens it by itself", ui_active(), 0);
    mga2_deck_find_key('A');
    ui_badge("F3  Find cards");
    SrMouseInput mouse;
    memset(&mouse, 0, sizeof(mouse));
    sr_mouse_pointer(&mouse, 10, 265, 480, 272, 0);
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 1);
    check("the game gets the rest", mga2_ui_pointer(&mouse), 0);
    check("not the click", mouse.left_pressed, 0);
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 0);
    mouse.left_clicked = 1;
    mga2_ui_pointer(&mouse);
    check("nor its end", mouse.left_clicked, 0);
    deck_frame();
    check("the label opens it", ui_active(), 1);
    check("and typing begins", sr_input_typing(), 1);
    type("GRENX");
    mga2_deck_find_key(VK_BACK);
    check("the list waits", get16(DECK + 0x4cu), 6);
    mga2_deck_find_key(VK_RETURN);
    deck_frame();
    check("closed", ui_active(), 0);
    check("two are left", get16(DECK + 0x4cu), 2);
    check("the first", get16(DECK + 0x50u), 0);
    check("still on the same card", get16(DECK + 0x6398u), 1);
    check("drawn again", calls, 4);
    check("rows", called[1], 0x09a10880u);
    deck_frame();
    check("once", calls, 1);
    fill_deck_list(all, 5);                 /* the game makes its list again */
    deck_frame();
    check("filtered again", get16(DECK + 0x4cu), 1);
    check("the deck is as it was", g_mem[DECK + 0xe26u - 0x08000000u], 2);

    ui_badge_clicked();
    ui_badge("x");
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 1);
    mga2_ui_pointer(&mouse);
    mouse.left_clicked = 1;
    mga2_ui_pointer(&mouse);
    deck_frame();
    type("QQ");
    mga2_deck_find_key(VK_ESCAPE);
    deck_frame();
    check("never an empty list under the cursor", get16(DECK + 0x4cu), 5);
    put32(0x08a79670u, 0);
    mga2_deck_find_step();
    mga2_ui_game_buttons(0);
    free(g_mem);
    g_mem = NULL;
}

static void put_name(uint32_t index, uint32_t at, const char *text) {
    put32(0x09a264b0u + index * 4u, at);
    strcpy((char *)g_mem + at - 0x08000000u, text);
}
static void frames(int count) { while (count--) mga2_autosave_step(); }

static void test_autosave(void) {
    const uint32_t player = 0x08aa518cu, script = 0x08ab1018u;
    char problem[256];
    SrGraphicsConfig config;
    g_mem = calloc(1, 0x02000000u);
    if (!g_mem) { check("memory", 0, 1); return; }
    put32(0x08a9aefcu, 0x438feb8eu);
    put32(0x089eca24u, player);
    put32(0x089eca2cu, script);
    put32(player + 0x3cu, (3723u) * 30u);
    put32(player + 0x48u, 2);
    put32(player + 0x100u, 77);
    g_mem[script + 0x65u - 0x08000000u] = 1;
    put32(0x09a2435cu, 0x0a);
    put_name(0, 0x09000000u, "GAME");
    put_name(2, 0x09000100u, "Time");
    put_name(3, 0x09000200u, "Cleared");
    put_name(6, 0x09000300u, "Extreme");
    put_name(9, 0x09000400u, "Harbor");
    store_works = 1;
    frames(300);
    check("only between missions", stores, 0);
    between = 1;
    frames(20);
    check("not at once", stores, 0);
    frames(20);
    check("autosaved", stores, 1);
    check("version", memcmp(stored, "\x8e\xeb\x8f\x43", 4), 0);
    check("player", memcmp(stored + 4, g_mem + player - 0x08000000u, 0xa28c), 0);
    check("script", memcmp(stored + 0xa290, g_mem + script - 0x08000000u, 0x1c00), 0);
    check("place", strcmp(stored_place, "Harbor"), 0);
    check("detail", strcmp(stored_detail, "Extreme\nTime 01:02:03\nCleared 0\n"), 0);
    frames(500);
    check("once", stores, 1);
    put32(player + 0x3cu, 99);
    put32(player + 0x40u, 99);
    put32(player + 0x5ee4u, 99);
    put32(player + 0x5f00u, 99);
    frames(500);
    check("time alone is nothing new", stores, 1);
    put32(player + 0x100u, 78);
    frames(200);
    check("again when changed", stores, 2);
    put32(player + 0x100u, 79);
    memcpy(stored + 4, g_mem + player - 0x08000000u, 0xa28c);
    mga2_autosave_known(stored, sizeof(stored));
    frames(500);
    check("not what the player saved", stores, 2);
    store_works = 0;
    put32(player + 0x100u, 80);
    frames(500);
    check("a failure is not repeated", stores, 3);
    put32(player + 0x100u, 81);
    g_mem[script + 0x65u - 0x08000000u] = 200;
    frames(500);
    check("unknown place", stores, 3);
    g_mem[script + 0x65u - 0x08000000u] = 1;
    config = *sr_graphics_config_get();
    config.autosave = 0;
    check("switched off", sr_graphics_config_save(&config, problem, sizeof(problem)), 1);
    put32(player + 0x100u, 82);
    frames(500);
    check("off", stores, 3);
    DeleteFileA(sr_graphics_config_path());
    between = 0;
    free(g_mem);
    g_mem = NULL;
}

/* The left stick pressed in speeds the game up, but not by accident or behind a menu. */
static void test_stick_speed(void) {
    sr_input_note_left_stick_button(1);
    for (int i = 0; i < 20; i++) {
        mga2_options_step();
        check("a short press does nothing", hurry, 0);
    }
    mga2_options_step();
    check("held in it speeds up", hurry, 1);
    mga2_options_input(1);
    mga2_options_step();
    check("not behind the options menu", hurry, 0);
    mga2_options_input(1);
    mga2_options_step();
    check("and on again after it", hurry, 1);
    sr_input_note_left_stick_button(0);
    mga2_options_step();
    check("let go", hurry, 0);
    sr_input_note_left_stick_button(1);
    for (int i = 0; i < 30; i++) mga2_options_step();
    sr_input_gamepad_disconnected();
    mga2_options_step();
    check("unplugged", hurry, 0);
    mga2_ui_game_buttons(0);
}

int main(void) {
    _putenv("SR_D3D12_SCALE=4");         /* so that smoother letters have something to do */
    test_options();
    test_stick_speed();
    test_link();
    test_skip();
    test_typing();
    test_entry();
    test_deck_lesson();
    test_save_words();
    test_solid_eye();
    test_calm_arrow();
    test_film_stop();
    test_deck();
    test_autosave();
    check("buttons pass", mga2_ui_game_buttons(CIRCLE), CIRCLE);
    open_list(SAVE_PICK_LOAD, "x..x......");
    check("open", ui_active(), 1);
    check("the game sees no buttons", mga2_ui_game_buttons(CIRCLE), 0);
    check("waiting", poll(), SAVE_PICK_WAITING);
    ui_step(CIRCLE);
    check("starts on the newest", poll(), SAVE_PICK_DONE);
    check("its name", strcmp(name, "004"), 0);
    check("closed", ui_active(), 0);
    check("held button stays hidden", mga2_ui_game_buttons(CIRCLE), 0);
    check("until released", mga2_ui_game_buttons(0), 0);
    check("then passes", mga2_ui_game_buttons(CIRCLE), CIRCLE);

    open_list(SAVE_PICK_LOAD, "x..x......");
    row(0);
    check("loading needs no question", poll(), SAVE_PICK_DONE);
    check("clicked slot", strcmp(name, "001"), 0);

    open_list(SAVE_PICK_LOAD, "..........");
    ui_step(CIRCLE);
    check("nothing to load", poll(), SAVE_PICK_WAITING);
    ui_step(CROSS);
    check("back from nothing", poll(), SAVE_PICK_NOTHING);

    open_list(SAVE_PICK_DELETE, ".x........");
    row(0);
    check("deleting asks", poll(), SAVE_PICK_WAITING);
    ui_step(CIRCLE);
    check("no is the first answer", poll(), SAVE_PICK_WAITING);
    ui_step(CROSS);
    check("nothing deleted", poll(), SAVE_PICK_CANCELLED);
    check("no name", name[0], 0);
    open_list(SAVE_PICK_DELETE, ".x........");
    row(0);
    poll();
    ui_step(DOWN);
    ui_step(CIRCLE);
    check("yes deletes", poll(), SAVE_PICK_DONE);
    check("the right one", strcmp(name, "002"), 0);

    open_list(SAVE_PICK_SAVE, "x.........");
    ui_step(CIRCLE);
    check("replacing asks", poll(), SAVE_PICK_WAITING);
    check("still open", ui_active(), 1);
    ui_step(CROSS);
    check("back to the list", poll(), SAVE_PICK_WAITING);
    ui_step(UP);
    ui_step(CIRCLE);
    check("an empty slot needs no question", poll(), SAVE_PICK_DONE);
    check("wraps to the last", strcmp(name, "010"), 0);

    open_list(SAVE_PICK_SAVE, "x.........");
    for (int i = 0; i < 200; i++) ui_point(240, 50 + 30 * 5 + 5, 0, 0);
    row(4);
    check("resting on the arrow scrolls", poll(), SAVE_PICK_DONE);
    check("to the end", strcmp(name, "010"), 0);
    open_list(SAVE_PICK_SAVE, "x.........");
    ui_point(456 - 100, 252 - 12, 1, 1);
    check("the Back button", poll(), SAVE_PICK_CANCELLED);
    if (!failures) puts("ui tests passed");
    return failures != 0;
}
