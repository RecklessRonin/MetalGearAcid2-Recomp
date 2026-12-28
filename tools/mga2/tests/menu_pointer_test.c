/* Pointing with the mouse, against small models of the game's menus, cards and map. */
#include "free_camera.h"
#include "map_marks.h"
#include "map_pointer.h"
#include "menu_pointer.h"
#include "graphics_config.h"
#include "letters.h"
#include "options_menu.h"
#include "title_screen.h"
#include "ui.h"
#include "recomp.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define UP 0x0010u
#define DOWN 0x0040u
#define CIRCLE 0x2000u
#define CROSS 0x4000u
#define LEFT 0x0080u
#define RIGHT 0x0020u
#define TURN 0x09600000u

uint8_t *g_mem;
static SrGraphicsConfig graphics;
const SrGraphicsConfig *sr_graphics_config_get(void) { return &graphics; }
static unsigned film_pictures;
unsigned mga2_film_pictures(void) { return film_pictures; }
static int asked_quit;
void mga2_quit_ask(int playing) { (void)playing; asked_quit++; }
void mga2_hud_place_seen(uint32_t layout, float *l, float *t, float *r, float *b) {
    (void)layout; (void)l; (void)t; (void)r; (void)b;
}
static struct { int count; float left, top, right, bottom; uint32_t colour; } drawn;
void ui_box(float left, float top, float right, float bottom, uint32_t colour) {
    if (!drawn.count++ || left < drawn.left) drawn.left = left;
    if (drawn.count == 1 || top < drawn.top) drawn.top = top;
    if (right > drawn.right) drawn.right = right;
    if (bottom > drawn.bottom) drawn.bottom = bottom;
    drawn.colour = colour;
}
static int own_menu;            /* one of ours is open over the game */
int mga2_ui_pointer(SrMouseInput *mouse) { (void)mouse; return own_menu; }
static SrMouseInput mouse;
static int failures;
static int options;             /* which menu the model shows */
static uint32_t cursor_at;
static int rows;
static uint32_t previous;
static int confirmed;           /* row the game confirmed, or -1 */
static int confirms;
static int steps;

static void check(const char *name, long long got, long long expected) {
    if (got == expected) return;
    fprintf(stderr, "FAIL: %s: got %lld, expected %lld\n", name, got, expected);
    failures++;
}

static void wr(uint32_t address, uint32_t value) {
    memcpy(g_mem + (address - 0x08000000u), &value, 4);
}

static uint32_t rd(uint32_t address) {
    uint32_t value;
    memcpy(&value, g_mem + (address - 0x08000000u), 4);
    return value;
}

static uint32_t pair(int x, int y) {
    return (uint32_t)(uint16_t)(x * 16) | (uint32_t)(uint16_t)(y * 16) << 16;
}

static void task(uint32_t list, uint32_t at, uint32_t update, uint32_t layout) {
    wr(at, list);
    wr(list, at);
    wr(at + 4, update);
    wr(at + 0x18, 0x40000000u | at >> 4);
    wr(at + 0x1c, 4);
    wr(at + 0x40, layout);
}

static void node(uint32_t layout, uint32_t index, uint32_t id, uint32_t flags,
                 uint32_t base, uint32_t origin, uint32_t size) {
    uint32_t table = layout + 0x100, at = layout + 0x200 + index * 0x40;
    wr(layout + 0x60, table);
    if (rd(layout + 0x54) < index) wr(layout + 0x54, index);
    wr(table + index * 4, at);
    wr(at + 0x10, id);
    wr(at + 0x14, flags);
    wr(at + 0x20, base);
    wr(at + 0x30, origin);
    wr(at + 0x34, size);
}

static void start(void) {
    memset(g_mem, 0, 0x2000000);
    memset(&mouse, 0, sizeof(mouse));
    wr(0x08a79780, 0x08a79780);
    wr(0x08a79890, 0x08a79890);
    wr(0x08a79670, 0x08a79670);
    mga2_menu_pointer(&mouse);
    previous = 0;
    confirmed = -1;
    confirms = steps = 0;
}

static void show_main(int missing) {
    start();
    options = 0;
    rows = 7 - missing;
    cursor_at = 0x09500054;
    wr(0x09a12b78, 0x27bdfff0); wr(0x09a12b80, 0x3c0208aa); wr(0x09a1304c, 0x32220800);
    wr(0x09a13104, 0x8e03004c); wr(0x09a13110, 0x00431023);
    task(0x08a79780, 0x09500000, 0x09a12b78, 0);
    task(0x08a79890, 0x09501000, 0x09a13f38, 0x09510000);
    wr(0x09500048, 6);
    wr(0x0950004c, (uint32_t)missing);
    for (int i = 0; i < 8; i++)
        node(0x09510000, (uint32_t)i + 1, 0x8a2c6eu + (uint32_t)i,
             i < rows ? 0x03420002 : 0x13420002, 0, pair(56, 24 + 16 * i), pair(177, 17));
}

static void show_options(void) {
    start();
    options = 1;
    rows = 3;
    cursor_at = 0x095000f8;
    wr(0x09a182ec, 0x27bdffe0); wr(0x09a182f8, 0x2484004c);
    wr(0x09a184c0, 0x8e620048); wr(0x09a184dc, 0x8e6300f8);
    task(0x08a79890, 0x09500000, 0x09a182ec, 0);
    wr(0x09500100, 2);
    wr(0x0950010c, 3);
    for (uint32_t i = 0; i < 3; i++) {
        uint32_t row = 0x09502000 + i * 0x100, layout = 0x09520000 + i * 0x1000;
        wr(row + 4, 0x09a19748);
        wr(row + 0x18, 0xb0000000u | row >> 4);
        wr(row + 0x1c, 4);
        wr(row + 0x40, layout);
        wr(0x09500078 + i * 8, 0xb0000000u | row >> 4);
        wr(0x0950007c + i * 8, 4);
        node(layout, 1, 0x8b3bf7, 0x03420002, pair(40, 16 + 16 * (int)i), 0, pair(224, 16));
    }
}

static void wh(uint32_t address, int value) {
    int16_t half = (int16_t)value;
    memcpy(g_mem + (address - 0x08000000u), &half, 2);
}

void f_088dfcec(CpuState *s);
static uint32_t turn_pressed;
void f_088dfcec_game(CpuState *s) { s->r[2] = turn_pressed; }

static uint32_t drawn_at;       /* a byte the turn draws from before it asks for the buttons */
static unsigned drawn_values;   /* a bit for each value it had then */
static int byte_at(uint32_t address) { return g_mem[address - 0x08000000u]; }

static int stutter;             /* the game misses the pad for 9 frames in every 14 */
static uint32_t press(void) {   /* one frame; the buttons the game sees newly pressed */
    static int clock;
    sr_mouse_poll(&mouse);
    uint32_t now = sr_input_buttons_with_mouse(NULL, NULL, &mouse, NULL, NULL);
    if (stutter && ++clock % 14 < 9) return 0;
    uint32_t pressed = now & ~previous;
    previous = now;
    mga2_menu_pointer_pressed(pressed);
    wh(0x08a9ae6c, (int)now);
    static CpuState cpu;
    if (drawn_at) drawn_values |= 1u << byte_at(drawn_at);
    turn_pressed = pressed;
    f_088dfcec(&cpu);
    return pressed;
}

static uint32_t press_held(void) {       /* one frame; the buttons held down */
    press();
    return previous;
}

/* One frame: poll the mouse, then let the model react to newly pressed buttons. */
static uint32_t frame(void) {
    uint32_t pressed = press();
    uint32_t cursor = rd(cursor_at);
    if ((pressed & UP) && cursor) { wr(cursor_at, cursor - 1); steps++; }
    if ((pressed & DOWN) && (int)cursor < rows - 1) { wr(cursor_at, cursor + 1); steps++; }
    if (pressed & CIRCLE) { confirmed = (int)rd(cursor_at); confirms++; }
    return previous;
}

static void frames(int count) { while (count--) frame(); }
static void point(float x, float y) { sr_mouse_pointer(&mouse, x, y, 480, 272, 0); }
static void click(void) {
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 1);
    frames(2);
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 0);
}

static void test_rows(void) {
    float left = options ? 100.0f : 120.0f, top = options ? 16.0f : 24.0f;
    static const int order[] = {2, 0, 1, 6, 3, 5, 4, 0};
    for (int i = 0; i < 8; i++) {
        int row = order[i] % rows, moves = abs((int)rd(cursor_at) - row);
        if (moves) moves = 1;
        steps = 0;
        point(left + (float)i, top + 16.0f * (float)row + 8.0f);
        frames(12);
        check("straight there", steps, moves);
        frames(48);
        check("hover moves the cursor", rd(cursor_at), row);
        check("hover does not confirm", confirms, 0);
    }
    for (int row = rows - 1; row >= 0; row--) {
        point(left - (float)row, top + 16.0f * (float)row + 1.0f);
        click();
        frames(60);
        check("click confirms its row", confirmed, row);
        check("click confirms once", confirms, rows - row);
    }
    confirms = 0;
    uint32_t before = rd(cursor_at);
    point(400, 200);
    click();
    frames(60);
    check("click outside does nothing", confirms, 0);
    check("click outside leaves the cursor", rd(cursor_at), before);
    point(left, top - 2);
    click();
    frames(60);
    check("click just above does nothing", confirms, 0);
}

static void test_other_input(void) {
    show_main(0);
    point(120, 24 + 16 * 2 + 8);
    frames(60);
    sr_mouse_wheel(&mouse, -1.0f);
    frames(60);
    check("wheel moves on from the pointed row", rd(cursor_at), 3);
    point(120, 24 + 16 * 6 + 8);
    frames(3);
    sr_mouse_wheel(&mouse, 1.0f);
    frames(8);
    uint32_t stopped = rd(cursor_at);
    frames(60);
    check("wheel takes over from a moving highlight", rd(cursor_at), stopped);
    uint32_t seen = 0;
    sr_mouse_button(&mouse, SR_MOUSE_RIGHT, 1);
    for (int i = 0; i < 30; i++) seen |= frame();
    check("the right button waits to be let go", seen & 0x4000u, 0);
    sr_mouse_button(&mouse, SR_MOUSE_RIGHT, 0);
    for (int i = 0; i < 30; i++) seen |= frame();
    check("right click still goes back", seen & 0x4000u, 0x4000);
    sr_mouse_button(&mouse, SR_MOUSE_RIGHT, 1);
    frames(2);
    point(200, 100);
    frames(5);
    check("dragging it is known", sr_mouse_right_drag(&mouse), 1);
    sr_mouse_button(&mouse, SR_MOUSE_RIGHT, 0);
    seen = 0;
    for (int i = 0; i < 30; i++) seen |= frame();
    check("and goes nowhere", seen & 0x4000u, 0);
    start();                        /* nothing to point at: a button like any other */
    frames(3);
    sr_mouse_button(&mouse, SR_MOUSE_RIGHT, 1);
    check("in a film it acts at once", frame() & 0x4000u, 0x4000);
    sr_mouse_button(&mouse, SR_MOUSE_RIGHT, 0);
}

static void test_fallback(void) {
    show_main(0);
    check("not on the link", mga2_menu_on_link(), 0);
    wr(cursor_at, 6);
    check("on the link", mga2_menu_on_link(), 1);
    show_main(1);
    wr(cursor_at, 6);
    check("a menu without it", mga2_menu_on_link(), 0);
    show_main(0);
    wr(0x09500048, 8);          /* a state without a list */
    point(120, 80);
    frames(30);
    check("other menu ignores the pointer", rd(cursor_at), 0);
    click();
    frames(20);
    check("other menu keeps left click", confirms, 1);

    show_main(0);
    wr(0x09a1304c, 0);          /* another stage's code */
    point(120, 80);
    click();
    frames(60);
    check("other code keeps left click", confirms, 1);
    check("other code ignores the pointer", rd(cursor_at), 0);

    show_options();
    wr(0x09500048, 1);          /* opening animation */
    point(100, 56);
    click();
    frames(20);
    check("a click waits for the animation", confirms, 0);
    wr(0x09500048, 0);
    frames(60);
    check("then confirms", confirmed, 2);

    show_main(0);               /* a click handled by the menu does not leak into the next */
    point(120, 32);
    frames(30);
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 1);
    for (int i = 0; i < 30; i++) check("nothing happens while held", frame(), 0);
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 0);
    frames(3);
    wr(0x09500048, 8);
    frames(60);
    check("released click confirms once", confirms, 1);

    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 1);      /* a drag is not a click */
    frames(5);
    point(200, 32);
    frames(5);
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 0);
    frames(30);
    check("a drag does nothing", confirms, 1);
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 1);
    frames(5);
    point(203, 33);
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 0);
    frames(30);
    check("a shaky click still counts", confirms, 2);
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 1);      /* both events within one frame */
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 0);
    frames(30);
    check("a quick click counts", confirms, 3);

    show_main(0);                   /* "Press Start" */
    wr(0x09500048, 2);
    frames(10);
    check("waits at Press Start", frame(), 0);
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 1);
    frames(2);
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 0);
    uint32_t seen = 0;
    for (int i = 0; i < 30; i++) seen |= frame();
    check("a click starts", seen, 0x0008);
    mouse.other_input = 1;
    wr(0x08a9ae6c, CIRCLE);
    seen = mga2_menu_pointer(&mouse);
    check("nothing while Circle is held", seen, 0);
    for (int i = 0; i < 30; i++) seen |= frame();
    check("Circle starts too", seen, 0x0008);
    for (seen = 0; confirms = 0, seen < 30; seen++) check("only once", frame(), 0);
}

static void wb(uint32_t address, int value) {
    g_mem[address - 0x08000000u] = (uint8_t)value;
}

static void tap(void) {
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 1);
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 0);
}

static void show_turn(int state) {
    start();
    wr(0x08a5be00, 0x095f0000);
    wr(0x095f0040, TURN);
    wr(TURN + 0x14, 0x088df560);
    wr(TURN + 0x58, 0x09610000);
    wh(TURN + 0x134, state);
    wr(TURN + 0x13c, TURN);
}

/* END, EQUIPMENT, DISCARD (unavailable), GUIDE, SYSTEM */
#define OWN_CURSOR 0x089ed600u      /* the turn's; the menu gets a copy a frame later */
static int menu_steps, menu_own;
static int menu_frames(int count) {
    int row = -1;
    while (count--) {
        uint32_t now = press();
        int cursor = menu_own ? rd(OWN_CURSOR) & 0xffff : (int)rd(0x09500048);
        if (menu_own) wr(0x09500048, (uint32_t)cursor);
        if (now & (UP | DOWN)) menu_steps++;
        if (now & DOWN) cursor = cursor == 1 ? 3 : (cursor + 1) % 5;
        if (now & UP) cursor = cursor == 3 ? 1 : (cursor + 4) % 5;
        if (menu_own) wh(OWN_CURSOR, cursor);
        else wr(0x09500048, (uint32_t)cursor);
        if (now & CIRCLE) row = cursor;
    }
    return row;
}

static void test_turn_menu(int turn) {
    show_turn(7);
    if (!turn) wr(0x095f0040, 0);           /* the same list after a mission is failed */
    task(0x08a79890, 0x09500000, 0x08878e30, 0x09510000);
    for (int i = 0; i < 5; i++)
        node(0x09510000, (uint32_t)i + 1, 0x64219au + (uint32_t)i, 2,
             pair(8, 40 + 16 * i), 0, pair(184, 16));
    static const int order[] = {4, 1, 3, 0, 4, 0};
    menu_own = turn;
    for (int i = 0; i < 6; i++) {
        menu_steps = 0;
        point(50.0f + (float)i, 48.0f + 16.0f * (float)order[i]);
        check("turn menu hover only moves", menu_frames(160), -1);
        check("turn menu cursor", rd(0x09500048), order[i]);
        if (turn) check("straight to the row", menu_steps, 1);
        tap();
        check("turn menu click", menu_frames(160), order[i]);
    }
    point(50, 48 + 16 * 2);
    tap();
    check("an unavailable row is not confirmed", menu_frames(160), -1);
}

static int hand_choice, hand_choices, hand_steps;
static int hand_frames(int count) { /* the card confirmed, plus 10 per choice, or -1; 100 is back */
    static const int available[6] = {0, 1, 1, 0, 1, 1};
    int result = -1;
    while (count--) {
        uint32_t now = press();
        int cursor = g_mem[TURN + 0x1bc - 0x08000000u];
        if (now & (LEFT | RIGHT)) hand_steps++;
        /* the game first leaves a place it cannot be at, whichever way it is told to go */
        if (now & (LEFT | RIGHT)) while (!available[cursor]) cursor = (cursor + 1) % 6;
        if (now & LEFT) do cursor = (cursor + 5) % 6; while (!available[cursor]);
        if (now & RIGHT) do cursor = (cursor + 1) % 6; while (!available[cursor]);
        wb(TURN + 0x1bc, cursor);
        wr(0x096200b8, (uint32_t)cursor);
        if (hand_choices > 1 && now & UP) hand_choice = 0;
        if (hand_choices > 1 && now & DOWN) hand_choice = 1;
        wb(TURN + 0x1bd, hand_choice);
        if (now & CIRCLE) result = cursor + 10 * hand_choice;
        if (now & CROSS) result = 100;
    }
    return result;
}

static void show_hand(int choices, int kind) {
    show_turn(2);
    hand_choice = 0;
    hand_choices = choices;
    task(0x08a79890, 0x09620000, 0x08888514, 0x09630000);
    wr(TURN + 0x630, rd(0x09620018));
    wr(TURN + 0x634, 4);
    wh(0x096200bc, choices);
    wh(0x08a910d4 + 7 * 0x34 + 0xe, kind);
    wh(0x096100bc, 6);
    wr(0x096100c0, 0x09640000);
    wb(TURN + 0x1bc, 1);
    for (int i = 0; i < 6; i++) {
        int there = i != 0 && i != 3;
        wh(0x09640002u + (uint32_t)i * 4, there ? 1 : 2);
        wh(0x0962009cu + (uint32_t)i * 2, 7);
        node(0x09630000, (uint32_t)i + 1, 0x2b7c8du + (uint32_t)i * 2,
             there ? 0x02410000 : 0x12410000, 0, 256, pair(28 + 72 * i, 198));
    }
}

static void right_tap(void) {
    sr_mouse_button(&mouse, SR_MOUSE_RIGHT, 1);
    sr_mouse_button(&mouse, SR_MOUSE_RIGHT, 0);
}

static void point_at_card(int card) { point(28.0f + 72.0f * (float)card + 30, 240); }

/* In one of our own menus the right button is what it is bound to, back, and the game does not
 * get that click once the menu has closed. */
static void test_right_in_own_menu(void) {
    show_hand(1, 0);
    hand_frames(20);
    check("wanted in the hand", mouse.right_wanted, 1);
    mouse.keys_are_pad = 1;         /* as it is on the map */
    own_menu = 1;
    frame();
    sr_mouse_button(&mouse, SR_MOUSE_RIGHT, 1);
    check("back in our menu", sr_mouse_down(&mouse, SR_MOUSE_RIGHT), 1);
    check("and the keys are its own", mouse.keys_are_pad, 0);
    frame();
    sr_mouse_button(&mouse, SR_MOUSE_RIGHT, 0);
    for (int i = 0; i < 10; i++) frame();
    own_menu = 0;
    uint32_t pressed = 0;
    for (int i = 0; i < 30; i++) pressed |= frame();
    check("and nothing in the game", pressed & 0x4000u, 0);
}

static void test_hand(void) {
    HandCard card;
    show_hand(1, 0);                /* cards to move with only */
    point_at_card(5);
    hand_steps = 0;
    check("card hover only selects", hand_frames(160), -1);
    check("card hover", g_mem[TURN + 0x1bc - 0x08000000u], 5);
    check("straight to the card", hand_steps, 1);
    check("what it does", mga2_menu_hand(&card) && !card.use && card.move, 1);
    wr(0x096200b8, 4);
    check("not while another card is up", mga2_menu_hand(&card) && !card.use && !card.move, 1);
    wr(0x096200b8, 5);
    wr(0x096200b4, 0x6c5e23);
    check("nor while the hand comes up", mga2_menu_hand(&card) && !card.use && !card.move, 1);
    wr(0x096200b4, 0);
    tap();
    check("click uses a card with one choice", hand_frames(160), 5);
    point_at_card(2);
    tap();
    check("one click on another card", hand_frames(160), 2);
    right_tap();
    check("either button moves", hand_frames(160), 2);
    point_at_card(3);
    tap();
    check("an empty slot does nothing", hand_frames(160), -1);

    show_hand(2, 2);                /* cards to use or to move with */
    point_at_card(4);
    tap();
    check("left uses", hand_frames(160), 4);
    check("two choices", mga2_menu_hand(&card) && !strcmp(card.use, "USE") && card.move, 1);
    point_at_card(1);
    right_tap();
    check("right moves", hand_frames(160), 11);
    point_at_card(2);
    tap();
    check("left uses after moving", hand_frames(160), 2);
    point_at_card(5);
    check("pointing never plays a card", hand_frames(160), -1);
    check("and still selects", g_mem[TURN + 0x1bc - 0x08000000u], 5);

    show_hand(1, 1);                /* cards that can only be used */
    point_at_card(4);
    hand_frames(5);
    right_tap();
    check("cannot move with it", hand_frames(160), -1);
    check("no move choice", mga2_menu_hand(&card) && !strcmp(card.use, "EQUIP") && !card.move, 1);
    tap();
    check("but use it", hand_frames(160), 4);

    point(400, 60);                 /* beside the cards: the turn menu */
    right_tap();
    check("right click elsewhere goes back", hand_frames(15), 100);
    right_tap();
    check("a second one so soon does nothing", hand_frames(40), -1);
    right_tap();
    check("later it does", hand_frames(40), 100);
    wh(TURN + 0x134, 3);            /* the card is being played */
    hand_frames(5);
    check("no card to pick", mga2_menu_hand(&card) && !card.use && !card.move, 1);

    show_hand(2, 2);                /* the button went down on a card, came up on a menu */
    point_at_card(4);
    hand_frames(60);
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 1);
    hand_frames(3);
    wh(TURN + 0x134, 18);
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 0);
    check("a click ends where it began", hand_frames(60), -1);
}

/* A menu that opens under the pointer keeps the row it opened on. */
static void test_resting(void) {
    show_main(0);
    wr(0x09500048, 8);
    point(120, 24 + 16 * 4 + 8);
    frames(10);
    wr(0x09500048, 6);
    point(122, 24 + 16 * 4 + 9);
    frames(60);
    check("a small nudge is not pointing", rd(cursor_at), 0);
    point(130, 24 + 16 * 4 + 8);
    frames(60);
    check("moving is", rd(cursor_at), 4);
    for (int wait = 1; wait < 12; wait++) {     /* another row, while still on the way to one */
        point(130, 24 + 16 * 6 + 8);
        frames(wait);
        point(130, 24 + 16 * 1 + 8);
        frames(60);
        check("a change of mind", rd(cursor_at), 1);
    }
    wr(cursor_at, 0);               /* a press the game does not take puts nothing out of place */
    point(120, 24 + 16 * 5 + 8);
    for (int i = 0; i < 40; i++) press();
    check("the cursor is put back", rd(cursor_at), 0);
    point(121, 24 + 16 * 5 + 8);
    frames(120);
    check("and stepped along from then on", rd(cursor_at), 5);
}

/* A map seen straight from above, 20 pixels a square, square (0,0) in the middle. */
#define TILES 0x09700000u
static int tile_x[16], tile_z[16], tile_count;
static int tile_index(int x, int z) {
    for (int i = 0; i < tile_count; i++) if (tile_x[i] == x && tile_z[i] == z) return i;
    return -1;
}

static void count_steps(int from) { /* the game's own count, once it has caught up */
    for (int i = 0; i < tile_count; i++) wh(TILES + (uint32_t)i * 16 + 14, i == from ? 0 : 0xffff);
    for (int step = 1; step < 16; step++)
        for (int a = 0; a < tile_count; a++)
            for (int i = 0; i < tile_count; i++)
                if ((rd(TILES + (uint32_t)a * 16 + 12) >> 16) == (uint32_t)step - 1 &&
                    (rd(TILES + (uint32_t)i * 16 + 12) >> 16) == 0xffff &&
                    abs(tile_x[a] - tile_x[i]) + abs(tile_z[a] - tile_z[i]) == 1)
                    wh(TILES + (uint32_t)i * 16 + 14, step);
    wb(TURN + 0x1e3, tile_count);
}

static void stand_on(int index) {
    static const int dx[4] = {0, 1, 0, -1}, dz[4] = {1, 0, -1, 0};
    wr(TURN + 0x1e8, TILES + (uint32_t)index * 16);
    for (int b = 0; b < 4; b++) {
        int d = g_mem[TURN + 0x218 + (uint32_t)b - 0x08000000u];
        wb(TURN + 0x21c + (uint32_t)b,
           tile_index(tile_x[index] + dx[d], tile_z[index] + dz[d]) < 0 ? 0x40 : 0);
    }
}

static void show_map(const int directions[4], int moves) {
    static const char *map[] = {"111", "100", "111", "001"};    /* x to the right, z down */
    show_turn(21);
    tile_count = 0;
    for (int z = 0; z < 4; z++)
        for (int x = 0; x < 3; x++)
            if (map[z][x] == '1') {
                uint32_t at = TILES + (uint32_t)tile_count * 16;
                tile_x[tile_count] = x;
                tile_z[tile_count] = z;
                wr(at, 0); wr(at + 4, 0);
                wb(at, x); wb(at + 2, z);
                wr(0x09710000u + (uint32_t)tile_count++ * 4, at);
            }
    wr(TURN + 0x1d0, 0x09710000);
    wb(TURN + 0x1e1, moves);
    wb(TURN + 0x1e2, moves);
    wr(TURN + 0x1dc, TURN + 0x1e1);
    for (uint32_t b = 0; b < 4; b++) wb(TURN + 0x220 + b, (int)(9 + b));
    wh(0x08a99ee0, tile_count);
    wr(0x08a99ee8, TILES);
    for (int b = 0; b < 4; b++) wb(TURN + 0x218 + (uint32_t)b, directions[b]);
    float view[16] = {1, 0, 0, 0, 0, 0, 1, 0, 0, -1, 0, 0, 0, 0, -10000, 1};
    float lens[16] = {10000.0f * 20 / (2000 * 240), 0, 0, 0, 0, 10000.0f * 20 / (2000 * 136),
                      0, 0, 0, 0, -1, -1, 0, 0, -600, 0};
    memcpy(g_mem + 0x00a7e6c0, view, sizeof(view));
    memcpy(g_mem + 0x00ab3880, lens, sizeof(lens));
    stand_on(tile_index(2, 0));
    count_steps(tile_index(2, 0));
}

static int walked, map_confirms, postures, leans, walk_polls;
static uint32_t last_pad;
static void map_frames(int count) {
    static const uint32_t pad[4] = {LEFT, RIGHT, UP, DOWN};
    static const int dx[4] = {0, 1, 0, -1}, dz[4] = {1, 0, -1, 0};
    static int moving, late, rest;
    while (count--) {
        uint32_t now = press_held(), pressed = now & ~last_pad;
        uint32_t square = g_mem[TURN + 0x223 - 0x08000000u];
        last_pad = now;
        if (moving && !--moving) {
            wh(0x09610310, 0);
            wh(TURN + 0x134, 21);
            late = 5;
            rest = 5;               /* the game looks at the pad again a little later */
        }
        if (moving) walk_polls++;
        if (late && !--late) count_steps((int)(rd(TURN + 0x1e8) - TILES) / 16);
        if (rest && rest--) continue;
        if (pressed & CIRCLE) map_confirms++;
        if (pressed & 0x8000 && !moving && (square == 12 || square == 13)) {
            postures++;
            wb(TURN + 0x223, 25 - square);
            wr(TURN + 0x1dc, TURN + (square == 12 ? 0x1e2 : 0x1e1));
        }
        for (int b = 0; b < 4; b++) {
            if (!(now & pad[b]) || moving) continue;
            uint32_t at = (rd(TURN + 0x1e8) - TILES) / 16;
            uint32_t action = g_mem[TURN + 0x21c + (uint32_t)b - 0x08000000u];
            if (action == 2) {      /* leaning wants a press of its own */
                if (pressed & pad[b]) leans++;
                continue;
            }
            int d = g_mem[TURN + 0x218 + (uint32_t)b - 0x08000000u];
            int next = tile_index(tile_x[at] + dx[d], tile_z[at] + dz[d]);
            check("only allowed steps", next >= 0, 1);
            if (next < 0) continue;
            stand_on(next);
            walked++;
            wb(TURN + 0x1e1, g_mem[TURN + 0x1e1 - 0x08000000u] - 1);
            wb(TURN + 0x1e2, g_mem[TURN + 0x1e2 - 0x08000000u] - 1);
            wh(0x09610310, 1);
            wh(TURN + 0x134, 6);
            wb(TURN + 0x1e3, 0);
            moving = 32;
        }
    }
}

static int remember = 1;
int mga2_map_remember(void) { return remember; }
void mga2_map_set_remember(int on) { remember = on; }

static void right_click(void) {
    map_frames(2);
    sr_mouse_button(&mouse, SR_MOUSE_RIGHT, 1);
    map_frames(2);
    sr_mouse_button(&mouse, SR_MOUSE_RIGHT, 0);
    map_frames(2);
}

static void point_at_square(int x, int z) {
    point(240 + 20.0f * (float)x + 9, 136 + 20.0f * (float)z + 11);
}

static void test_walk(void) {
    static const int views[4][4] = {{3, 1, 2, 0}, {0, 2, 3, 1}, {1, 3, 0, 2}, {2, 0, 1, 3}};
    for (int v = 0; v < 4; v++) {
        show_map(views[v], 9);
        walked = map_confirms = 0;
        point_at_square(2, 3);
        map_frames(100);
        check("hovering does not walk", walked, 0);
        tap();
        map_frames(400);
        check("walks round the gap", walked, 7);
        check("arrives", (rd(TURN + 0x1e8) - TILES) / 16, tile_index(2, 3));
        check("does not finish the move", map_confirms, 0);
        tap();
        map_frames(60);
        check("clicking where they stand finishes", map_confirms, 1);
        check("without another step", walked, 7);
    }
    show_map(views[0], 6);
    walked = map_confirms = 0;
    point_at_square(2, 3);
    tap();
    map_frames(200);
    check("too far: no wasted steps", walked, 0);
    map_confirms = 0;
    point_at_square(1, 1);
    tap();
    map_frames(200);
    check("not reachable: nothing", walked + map_confirms, 0);

    show_map(views[0], 9);          /* the goal is two up, so it looks a quarter bigger */
    walked = 0;
    wb(TILES + (uint32_t)tile_index(2, 3) * 16 + 1, 2);
    point(240 + 25 * 2 + 4, 136 + 25 * 3 + 4);
    tap();
    map_frames(400);
    check("a raised square", walked, 7);

    show_map(views[0], 9);          /* a bridge over the goal that is out of reach */
    walked = 0;
    wr(TILES + (uint32_t)tile_count * 16, 0x00030102);
    wr(TILES + (uint32_t)tile_count * 16 + 4, 0);
    wr(TILES + (uint32_t)tile_count * 16 + 12, 0xffff0000);
    wh(0x08a99ee0, tile_count + 1);
    point_at_square(2, 3);
    tap();
    map_frames(400);
    check("a hidden square", walked, 0);

    show_map(views[0], 9);          /* the same, but it is the roof they are under too */
    walked = 0;
    wr(TILES + (uint32_t)tile_count * 16, 0x00030102);
    wr(TILES + (uint32_t)tile_count * 16 + 4, 0);
    wr(TILES + (uint32_t)tile_count * 16 + 12, 0xffff0000);
    wr(TILES + (uint32_t)(tile_count + 1) * 16, 0x00000102);
    wr(TILES + (uint32_t)(tile_count + 1) * 16 + 4, 0);
    wr(TILES + (uint32_t)(tile_count + 1) * 16 + 12, 0xffff0000);
    wh(0x08a99ee0, tile_count + 2);
    point_at_square(2, 3);
    tap();
    map_frames(400);
    check("under a roof", walked, 7);

    show_map(views[0], 9);
    walked = 0;
    point_at_square(2, 3);
    tap();
    map_frames(30);
    sr_mouse_button(&mouse, SR_MOUSE_RIGHT, 1);
    map_frames(3);
    sr_mouse_button(&mouse, SR_MOUSE_RIGHT, 0);
    int before = walked;
    map_frames(300);
    check("another button stops the walk", walked, before);
    wr(TURN + 0x5bc, 8);            /* "OK?" */
    map_confirms = 0;
    point(20, 20);
    tap();
    map_frames(30);
    check("OK? takes a click anywhere", map_confirms, 1);
}

/* Nothing between two squares but the game's own look at the pad. */
static void test_smooth(void) {
    static const int view[4] = {3, 1, 2, 0};
    show_map(view, 9);
    walked = walk_polls = 0;
    point_at_square(2, 3);
    tap();
    int polls = 0;
    while (polls < 400 && (rd(TURN + 0x1e8) - TILES) / 16 != (uint32_t)tile_index(2, 3)) {
        map_frames(1);
        polls++;
    }
    map_frames(100);
    check("still the same steps", walked, 7);
    check("without a stop on the way", polls < 6 * 38 + 12, 1);
}

static void test_box(void) {
    static const int view[4] = {3, 1, 2, 0};
    const MapMarks *marks = mga2_map_marks_now();
    show_map(view, 9);
    walked = postures = 0;
    remember = 1;
    point_at_square(0, 0);
    right_click();
    check("the box opens", marks->box, 1);
    float x = marks->box_x + 20, y = marks->box_y + BOX_ROW / 2;
    point(x, y + BOX_ROW * BOX_REMEMBER);
    tap();
    map_frames(10);
    check("remembering is switched off", remember, 0);
    check("and it stays open", marks->box, 1);
    point(x, y);
    tap();
    map_frames(300);
    check("crawls there", walked, 2);
    check("down, and up again at the end", postures, 2);
    remember = 1;
    point_at_square(1, 0);
    right_click();
    point(marks->box_x + 20, marks->box_y + BOX_ROW / 2);
    tap();
    map_frames(200);
    check("stays down", postures, 3);
    point_at_square(2, 0);
    tap();
    map_frames(200);
    check("and goes on that way", postures, 3);
    check("there", walked, 4);
    point_at_square(0, 0);
    right_click();
    right_click();
    check("a second one closes it", marks->box, 0);
    right_click();
    point(20, 20);
    tap();
    map_frames(30);
    check("and so does a click beside it", marks->box + walked, 4);
    remember = 0;
    point_at_square(1, 0);
    tap();
    map_frames(200);
    check("a click runs", postures, 4);
    remember = 1;
}

/* A square under a cover: the game lists it only once they crawl, and the cover hides it. */
static void test_cover(void) {
    static const int view[4] = {3, 1, 2, 0};
    const MapMarks *marks = mga2_map_marks_now();
    for (int right = 0; right < 2; right++) {
        show_map(view, 9);
        walked = postures = 0;
        remember = 1;
        int low = tile_index(0, 0);
        uint32_t tile = TILES + (uint32_t)low * 16, cover = TILES + (uint32_t)tile_count * 16;
        uint32_t list = 0x09710000u, last = list + (uint32_t)(tile_count - 1) * 4;
        wb(tile + 12, 1);
        wr(cover, 0x00000200);
        wr(cover + 4, 0);
        wr(cover + 12, 0xffff0000);
        wh(0x08a99ee0, tile_count + 1);
        wr(list + (uint32_t)low * 4, rd(last));     /* out of the list */
        wb(TURN + 0x1e3, tile_count - 1);
        point_at_square(0, 0);
        map_frames(3);
        check("the square under the cover is marked", marks->mark, MARK_SQUARE);
        wb(TURN + 0x1e2, 1);
        tap();
        map_frames(10);
        check("too far to crawl", marks->box && marks->far && marks->low, 1);
        right_click();
        wb(TURN + 0x1e2, 9);
        if (right) {
            right_click();
            check("no running there", marks->low && !marks->far, 1);
            point(marks->box_x + 20, marks->box_y + BOX_ROW * 1.5f);
            tap();
            map_frames(60);
            check("nor does a click on that", walked + postures, 0);
            point_at_square(0, 0);
            right_click();
            point(marks->box_x + 20, marks->box_y + BOX_ROW / 2);
        }
        tap();
        for (int i = 0; i < 100 && !postures; i++) map_frames(1);
        check("gets down first", postures == 1 && !walked, 1);
        wr(last, rd(list + (uint32_t)low * 4));
        wr(list + (uint32_t)low * 4, tile);
        wb(TURN + 0x1e3, tile_count);
        map_frames(300);
        check("and crawls under it", walked, 2);
        check("without getting up", postures, 1);
    }
}

/* Somebody beside them: turn on the spot, face that one, hit. */
static void test_strike(void) {
    static const int view[4] = {3, 1, 2, 0};
    uint32_t enemy = 0x09800000u;
    for (int there = 0; there < 2; there++) {
        show_map(view, 9);
        walked = 0;
        uint32_t tile = TILES + (uint32_t)tile_count * 16;
        wr(tile, 0x00000003);
        wr(tile + 12, 0xffff0000);
        wh(0x08a99ee0, tile_count + 1);
        wr(0x095f0044, 0x09610000);     /* everybody: the player, then the other */
        wr(0x09610040, enemy);
        wr(0x09610060, 0);
        wr(enemy + 0x40, 0);
        wr(enemy + 0x60, 1);
        wr(enemy + 0xaec, tile);
        point_at_square(3, 0);
        tap();
        uint32_t seen[8] = {0}, before = 0;
        int count = 0, polls = 0;
        for (; polls < 150; polls++) {
            uint32_t now = press_held(), pressed = now & ~before;
            before = now;
            if (!pressed) continue;
            if (count < 8) seen[count++] = pressed;
            if (pressed & 0x1000)       /* on the spot, or done with that */
                for (uint32_t b = 0; b < 4; b++) {
                    int faces = g_mem[TURN + 0x21c + b - 0x08000000u] == 1;
                    wb(TURN + 0x21c + b, faces ? 0x40 : 1);
                    wb(TURN + 0x220 + b, faces ? (int)(9 + b) : b == 2 ? 11 : b ? 16 : 78);
                }
            else if (pressed & RIGHT && there) wb(TURN + 0x220, 14);
        }
        check("first on the spot", seen[0], 0x1000);
        check("then that way", seen[1], RIGHT);
        check("a click hits them, or it goes back to moving", seen[2], there ? CIRCLE : 0x1000);
        check("and that is all", count, 3);
        wr(0x095f0044, 0);
    }
}

static void test_ladder_and_wall(void) {
    static const int view[4] = {3, 1, 2, 0};
    show_map(view, 9);
    wb(TURN + 0x21c, 7);            /* left is up a ladder */
    walked = 0;
    point_at_square(1, 0);
    tap();
    map_frames(100);
    check("climbs a ladder on the way", walked, 1);
    show_map(view, 9);
    wb(TURN + 0x21c, 2);            /* left is a wall to flatten against */
    walked = leans = 0;
    point_at_square(1, 0);
    tap();
    map_frames(200);
    check("does not press against a wall", walked + leans, 0);

    show_map(view, 9);
    for (uint32_t b = 0; b < 4; b++) wb(TURN + 0x21c + b, b == 1 ? 3 : 1);
    point_at_square(1, 0);
    tap();                          /* flattened: right steps away from the wall */
    int right = 0, wrong = 0;
    for (int i = 0; i < 60; i++) {
        uint32_t now = press();
        if (now & RIGHT) {
            right++;
            stand_on(tile_index(2, 0));
        }
        if (now & (UP | DOWN | CIRCLE)) wrong++;
        if (now & LEFT) break;
    }
    check("leaves the wall first", right, 1);
    check("and nothing else", wrong, 0);
    for (int i = 0; i < 40; i++) press();    /* let that press end */

    show_map(view, 9);              /* on the character, whose square is out of sight */
    wr(TILES + (uint32_t)tile_count * 16, 0x00000702);
    wr(TILES + (uint32_t)tile_count * 16 + 4, 0);
    wr(TILES + (uint32_t)tile_count * 16 + 12, 0xffff0000);
    wh(0x08a99ee0, tile_count + 1);
    map_confirms = walked = 0;
    point_at_square(2, 0);
    tap();
    map_frames(30);
    check("clicking the character", map_confirms, 1);
    check("does not walk", walked, 0);
}

static void show_prompt(uint32_t id, int x) {
    task(0x08a79780, 0x09500000, 0x089a4ce0, 0x09510000);
    node(0x09510000, 1, id, 0x03420003, 0, 0, pair(x, 120));
}

static uint32_t tapped(float x, float y) {      /* every button a click there leads to */
    uint32_t all = 0;
    point(x, y);
    tap();
    for (int i = 0; i < 40; i++) all |= press();
    return all;
}

/* The game's way round the targets, and what it attacks, or -1. */
static int target_frames(int count) {
    int result = -1;
    while (count--) {
        uint32_t now = press();
        int at = byte_at(TURN + 0x5b1), all = byte_at(TURN + 0x5b0);
        if (now & (LEFT | RIGHT)) {
            steps++;
            wb(TURN + 0x5b1, (at + (now & LEFT ? 1 : all - 1)) % all);
        }
        if (now & CIRCLE) result = at;
    }
    return result;
}

static void show_targets(int state) {
    static const int view[4] = {3, 1, 2, 0};
    static const float place[2][3] = {{0, 0, 2000}, {6000, 0, 2000}};
    show_map(view, 9);
    wh(TURN + 0x134, state);
    show_prompt(0x75e555, 16);
    wb(TURN + 0x5b0, 2);
    for (uint32_t i = 0; i < 2; i++) {
        uint32_t object = 0x09720000 + i * 0x100, character = 0x09730000 + i * 0x1000;
        wr(TURN + 0x230 + i * 0x38 + 0x30, object);
        if (i) {                    /* a thing, with a place of its own */
            float half = 500;
            wr(object + 4, 1);
            memcpy(g_mem + (object + 0x60 - 0x08000000u), place[i], sizeof(place[i]));
            memcpy(g_mem + (object + 0x44 - 0x08000000u), &half, 4);
        } else {
            wr(object + 0x10, character);
            memcpy(g_mem + (character + 0x870 - 0x08000000u), place[i], sizeof(place[i]));
        }
    }
}

static void test_targets(void) {
    for (int state = 9; state <= 14; state += 5) {
        show_targets(state);
        point(400, 40);
        target_frames(10);
        point(300, 157);
        check("resting on another aims at it", target_frames(30), -1);
        check("that one", byte_at(TURN + 0x5b1), 1);
        steps = 0;
        point(240, 157);                    /* the view has moved: as if this came to the pointer */
        wb(TURN + 0x5b1, 1);
        target_frames(8);
        check("once it has moved, not in passing", steps, 0);
        check("but after a rest", (target_frames(30), byte_at(TURN + 0x5b1)), 0);
        wb(TURN + 0x5b1, 1);                /* now the other is aimed at, and the pointer still */
        steps = 0;
        target_frames(60);
        check("a pointer that stays chooses once", steps, 0);
        check("and a click there attacks what it chose", tapped(243, 157), CIRCLE);
        show_targets(state);
        check("clicking the target attacks", tapped(240, 157), CIRCLE);
        show_targets(state);
        check("clicking another aims at it", tapped(300, 157), LEFT);
        show_targets(state);
        point(300, 157);
        tap();
        check("one click does not attack", target_frames(20), -1);
        tap();
        check("the second does", target_frames(40), 1);
        show_targets(state);
        wb(TURN + 0x5b0, 5);        /* five: one in the middle, one far round */
        for (uint32_t i = 2; i < 5; i++) wr(TURN + 0x230 + i * 0x38 + 0x30, 0x09720000 + i * 0x100);
        wr(TURN + 0x230 + 2 * 0x38 + 0x30, 0x09720100);
        wr(TURN + 0x230 + 0x38 + 0x30, 0x09720200);
        for (uint32_t i = 2; i < 5; i++) wr(0x09720000 + i * 0x100 + 4, 1);
        steps = 0;
        point(300, 157);
        drawn_at = TURN + 0x5b1;
        drawn_values = 0;
        target_frames(30);
        drawn_at = 0;
        check("a target further on takes one press", steps, 1);
        check("and is the one pointed at", byte_at(TURN + 0x5b1), 2);
        check("none in between is ever drawn", drawn_values, 1u << 0 | 1u << 2);
        show_targets(state);
        wb(TURN + 0x5b1, 1);
        check("and back", tapped(240, 157), RIGHT);
        show_targets(state);
        check("clicking nothing: the next one", tapped(400, 40), LEFT);
        wb(TURN + 0x5b0, 1);
        check("or nothing, with only one", tapped(400, 40), 0);
        check("thumb down", tapped(30, 128), CROSS);
        check("thumb up", tapped(62, 128), CIRCLE);
        wh(TURN + 0x5b4, 1);
        check("already attacking", tapped(240, 157), 0);
    }
}

static void test_prompts(void) {
    show_turn(21);
    wr(TURN + 0x5bc, 8);
    show_prompt(0x75e556, 208);
    check("OK? thumb down", tapped(220, 128), CROSS);
    check("OK? thumb up", tapped(250, 128), CIRCLE);
    check("OK? elsewhere", tapped(20, 20), CIRCLE);
    show_turn(12);
    show_prompt(0x521998, 224);
    check("NO AREA: only back works", tapped(20, 20), CROSS);
    show_turn(4);
    show_prompt(0x521998, 224);
    check("CANNOT USE: only back works", tapped(20, 20), CROSS);
}

static void test_facing(void) {
    static const int view[4] = {3, 1, 2, 0}, turned[4] = {0, 2, 3, 1};
    show_map(view, 4);
    for (int b = 0; b < 4; b++) wb(TURN + 0x21c + (uint32_t)b, 1);
    check("face left", tapped(200, 150), LEFT);
    check("face right", tapped(400, 140), RIGHT);
    check("face away", tapped(292, 60), 0x0010);
    check("face the viewer", tapped(288, 250), 0x0040);
    check("the character: done turning", tapped(290, 146), 0x1000);
    show_map(turned, 4);
    for (int b = 0; b < 4; b++) wb(TURN + 0x21c + (uint32_t)b, 1);
    check("face left from the other side", tapped(200, 150), 0x0010);
}

/* Two boxes side by side; with a second row the cursor wraps both ways. */
static int slot_frames(int count, int rows_of_two) {
    int result = -1;
    while (count--) {
        uint32_t now = press();
        int column = byte_at(TURN + 0x1be), row = byte_at(TURN + 0x1bf);
        if (now & (LEFT | RIGHT)) column = !column;
        if ((now & (UP | DOWN)) && rows_of_two > 1) row = !row;
        wb(TURN + 0x1be, column);
        wb(TURN + 0x1bf, row);
        if (now & CIRCLE) result = column + 10 * row;
    }
    return result;
}

static void test_slots(void) {
    show_turn(5);
    wh(0x096103a8, 2);
    wh(0x096103aa, 1);
    point(460, 30);
    check("pointing at a box only selects", slot_frames(100, 1), -1);
    check("second box", byte_at(TURN + 0x1be), 1);
    tap();
    check("click equips there", slot_frames(100, 1), 1);
    point(420, 30);
    tap();
    check("one click moves and equips", slot_frames(100, 1), 0);
    wh(TURN + 0x5b4, 1);
    tap();
    check("not while it is being equipped", slot_frames(100, 1), -1);
    wh(TURN + 0x5b4, 0);
    slot_frames(100, 1);

    show_turn(5);
    wh(0x096103a8, 2);
    wh(0x096103aa, 2);
    point(460, 80);
    slot_frames(100, 2);
    check("the other row", byte_at(TURN + 0x1bf), 1);
    check("and column at once", byte_at(TURN + 0x1be), 1);
    point(420, 30);
    tap();
    check("across to the other corner and equipped", slot_frames(60, 2), 0);
}

/* The equipment from the turn menu: the same boxes with a cursor of its own. */
#define VIEW 0x09740000u
static int view_frames(int count) {
    int result = -1;
    while (count--) {
        uint32_t now = press();
        int column = (int)rd(VIEW), row = (int)rd(VIEW + 4);
        if (now & LEFT) column = (column + 1) % 2;
        if (now & RIGHT) column = (column + 1) % 2;
        if (now & (UP | DOWN)) row = !row;
        wr(VIEW, (uint32_t)column);
        wr(VIEW + 4, (uint32_t)row);
        if (now & CIRCLE) result = column + 10 * row;
        if (now & CROSS) result = 100;
    }
    return result;
}

static void test_equipment(void) {
    show_turn(23);
    wh(0x096103a8, 2);
    wh(0x096103aa, 2);
    point(420, 30);
    tap();
    check("equipment before it opens", press(), 0);
    wr(TURN + 0x5fc, VIEW);
    view_frames(60);
    point(461, 30);
    check("pointing at a box only looks", view_frames(100), -1);
    check("column looked at", (int)rd(VIEW), 1);
    tap();
    check("a click asks to remove it", view_frames(100), 1);
    point(420, 80);
    view_frames(100);
    point(421, 80);
    view_frames(100);
    check("box in the second row", (int)rd(VIEW) + 10 * (int)rd(VIEW + 4), 10);
    point(200, 150);
    tap();
    check("a click elsewhere does nothing", view_frames(100), -1);

    wr(TURN + 0x608, 1);
    show_prompt(0x75e555, 16);
    check("REMOVE OK? not from a stray click", tapped(200, 150), 0);
    check("REMOVE OK? nor from the box", tapped(421, 80), 0);
    check("REMOVE OK? thumb down", tapped(30, 128), CROSS);
    check("REMOVE OK? thumb up", tapped(62, 128), CIRCLE);
}

static void test_details(void) {
    show_hand(1, 0);
    task(0x08a79780, 0x09760000, 0x0890e2d4, 0);
    wr(0x09760048, 1);
    wr(0x0976004c, 3);
    check("details: the page before", tapped(424, 222), LEFT);
    check("details: the page after", tapped(460, 222), RIGHT);
    check("details: back", tapped(170, 222), CROSS);
    check("details: the cards behind are out of reach", tapped(28 + 72 * 2 + 30, 240), 0);
    wr(0x09760048, 2);
    check("details: no page after the last", tapped(460, 222), 0);
    wr(0x09760060, 0x10000000u | 0x09761000u >> 4);     /* lower in the deck editor */
    wr(0x09761064, 47);
    check("details, lower: the page before", tapped(424, 248), LEFT);
    check("details, lower: back", tapped(170, 248), CROSS);
    check("details, lower: nothing where it was", tapped(170, 220), 0);
}

static void test_discard(void) {
    show_hand(1, 0);
    wh(TURN + 0x134, 11);
    show_prompt(0x75e555, 200);
    point(28 + 72 * 2 + 30, 240);
    hand_frames(160);
    tap();
    check("a click picks a card to discard", hand_frames(160), 2);
    wb(TURN + 0x5b2, 1);
    check("back takes it out again", tapped(210, 128), CROSS);
    wb(TURN + 0x5b2, 2);
    check("both picked: a stray click keeps them", tapped(120, 60), 0);
    check("nor a click on another card", tapped(28 + 72 * 4 + 30, 240), 0);
    check("discard: thumb up", tapped(240, 128), CIRCLE);
    check("discard: thumb down", tapped(210, 128), CROSS);
}

/* The mark moves as in the game's code: the best angle first, then the shortest way. */
#define AREA 0x09750000u
#define MARKED 0xff0054ffu
/* As the game does it: the old square gets its own colour back and the new one's is kept. */
static void mark_square(int to) {
    uint32_t colours = rd(AREA + 0x4c), corners = rd(rd(AREA + 0x40) + 0xb0), at = rd(AREA + 0x50);
    for (uint32_t k = 0; colours && k < 4; k++) wr(corners + at * 80 + 4 + k * 20, rd(AREA + 0x54));
    if (colours) wr(colours + at * 4, rd(AREA + 0x54));
    if (colours) wr(AREA + 0x54, rd(colours + (uint32_t)to * 4));
    for (uint32_t k = 0; colours && k < 4; k++) wr(corners + (uint32_t)to * 80 + 4 + k * 20, MARKED);
    wr(AREA + 0x50, (uint32_t)to);
}

static void check_colours(void) {
    uint32_t corners = rd(rd(AREA + 0x40) + 0xb0);
    for (uint32_t i = 0; i < rd(AREA + 0x44); i++)
        for (uint32_t k = 0; k < 4; k++)
            check("a square's colour", rd(corners + i * 80 + 4 + k * 20),
                  i == rd(AREA + 0x50) ? MARKED : 1000 + i);
}

static int square_index(int x, int z) {
    for (int i = 0; i < tile_count; i++)
        if (tile_x[i] == x && tile_z[i] == z) return i;
    return -1;
}

static int area_frames(int count) {
    int result = -1;
    while (count--) {
        uint32_t now = press();
        int at = (int)rd(AREA + 0x50), n = (int)rd(AREA + 0x44), angle_now = (int)(rd(0x095f00a0) & 0xffff);
        int x = now & LEFT ? 1 : now & RIGHT ? -1 : 0, z = x ? 0 : now & UP ? 1 : now & DOWN ? -1 : 0;
        if (now & CIRCLE) result = at;
        if (!x && !z) continue;
        int was_x = x;
        if (angle_now >= 0xc000) x = -z, z = was_x;
        else if (angle_now >= 0x8000) x = -x, z = -z;
        else if (angle_now >= 0x4000) x = z, z = -was_x;
        steps++;
        for (float least = 0.99999f;;) {
            int found = -1;
            float best = 1e7f;
            for (int i = 0; i < n; i++) {
                float dx = (float)(tile_x[i] - tile_x[at]), dz = (float)(tile_z[i] - tile_z[at]);
                float length = sqrtf(dx * dx + dz * dz);
                if (i == at || length == 0) continue;
                if ((dx * (float)x + dz * (float)z) / length < least || length >= best) continue;
                best = length;
                found = i;
            }
            if (found >= 0) mark_square(found);
            if (found >= 0 || least < 0.5f) break;
            least = 1e-5f;
        }
    }
    return result;
}

static void test_area(void) {
    static const int view[4] = {3, 1, 2, 0};
    for (int angle_now = 0; angle_now < 4; angle_now++) {
        show_map(view, 9);
        wh(TURN + 0x134, 12);
        wh(0x095f00a0, angle_now * 0x4000 + 0x1000);
        task(0x08a79670, AREA, 0x08865bc4, 0);
        wr(AREA + 0x44, (uint32_t)tile_count);
        wr(AREA + 0x48, 0x09710000);
        show_prompt(0x75e555, 16);
        /* A roof over all but the first square, which the game leaves out while someone is under it. */
        for (int i = 1; i < tile_count; i++) {
            uint32_t at = TILES + (uint32_t)(tile_count + i - 1) * 16;
            wr(at, 0); wr(at + 4, 0);
            wb(at, tile_x[i]); wb(at + 1, 2); wb(at + 2, tile_z[i]);
        }
        wh(0x08a99ee0, 2 * tile_count - 1);
        float feet[3] = {(float)tile_x[1] * 2000 + 1000, 0, (float)tile_z[1] * 2000 + 1000};
        memcpy(g_mem + 0x01610870, feet, sizeof(feet));
        wr(TURN + 0x1e8, 0);        /* only known while moving */
        uint32_t colours = AREA + 0x1000, corners = AREA + 0x2000;
        wr(AREA + 0x40, AREA + 0x100);
        wr(AREA + 0x100 + 0xb0, corners);
        wr(AREA + 0x4c, colours);
        wr(AREA + 0x54, 1000);
        for (int i = 0; i < tile_count; i++) {
            wr(colours + (uint32_t)i * 4, 1000 + (uint32_t)i);
            for (uint32_t k = 0; k < 4; k++)
                wr(corners + (uint32_t)i * 80 + 4 + k * 20, i ? 1000 + (uint32_t)i : MARKED);
        }
        point_at_square(0, 2);
        steps = 0;
        check("resting on a square only marks it", area_frames(60), -1);
        check("the mark", (int)rd(AREA + 0x50), square_index(0, 2));
        check("in one step", steps, 1);
        check_colours();
        for (int from = 0; from < tile_count; from++)
            for (int to = 0; to < tile_count; to++) {
                mark_square(from);
                steps = 0;
                point_at_square(tile_x[to], tile_z[to]);
                tap();
                int result = area_frames(200);
                check("the mark goes where it was clicked", (int)rd(AREA + 0x50), to);
                check("only the marked square goes ahead", result, from == to ? to : -1);
                check("in one step or none", steps, from != to);
                check_colours();
            }
        check("not on a square that can be aimed at", tapped(400, 40), 0);
        check("aiming: thumb down", tapped(30, 128), CROSS);
        check("aiming: thumb up", tapped(62, 128), CIRCLE);
    }
    wr(AREA + 0x44, 100000);
    check("a list that makes no sense: the prompt is left", tapped(30, 128), CROSS);
}

/* Looking round the map: the view speeds along while a direction is held, then drifts on. */
static float look_x, look_z;
static void look_frames(int count) {
    static float along, up;
    while (count--) {
        uint32_t now = press_held();
        float turned = ((float)(rd(0x095f00a0) & 0xffff) - 32768.0f) * 6.2831853f / 65536.0f;
        float want_along = now & RIGHT ? 210.0f : now & LEFT ? -210.0f : 0;
        float want_up = now & UP ? 210.0f : now & DOWN ? -210.0f : 0;
        along += (want_along - along) * 0.2f;
        up += (want_up - up) * 0.2f;
        if (fabsf(along) < 5) along = 0;
        if (fabsf(up) < 5) up = 0;
        look_x += along * cosf(turned) - up * sinf(turned);
        look_z += -along * sinf(turned) - up * cosf(turned);
        if (look_x < 0) look_x = 0;         /* the edge of the map */
        memcpy(g_mem + 0x015f0240, &look_x, 4);
        memcpy(g_mem + 0x015f0248, &look_z, 4);
        check("looking round presses nothing else", now & (CIRCLE | CROSS), 0);
    }
}

static void test_look(void) {
    static const int view[4] = {3, 1, 2, 0};
    for (int turned = 0; turned < 8; turned++) {
        show_map(view, 9);
        wh(TURN + 0x134, 17);
        wh(0x095f00a0, turned * 0x2000 + 0x100);
        for (int from = 0; from < tile_count; from++)
            for (int to = 0; to < tile_count; to++) {
                look_x = (float)tile_x[from] * 2000 + 1000;
                look_z = (float)tile_z[from] * 2000 + 1000;
                look_frames(4);
                point_at_square(tile_x[to], tile_z[to]);
                look_frames(30);
                tap();
                look_frames(250);
                check("the place clicked comes to the middle",
                      fabsf(look_x - (float)tile_x[to] * 2000 - 1000) < 1000 &&
                          fabsf(look_z - (float)tile_z[to] * 2000 - 1000) < 1000, 1);
            }
    }
    float before = look_x;
    point(400, 40);
    tap();
    look_frames(100);
    check("nothing of the map there", look_x == before, 1);
}

#define GUIDE 0x09500000u
static int guide_frames(int count) {        /* 16 subjects, 11 shown */
    int result = -1;
    while (count--) {
        uint32_t now = press();
        int cursor = (int)rd(GUIDE + 0x160), top = (int)rd(GUIDE + 0x164);
        if ((now & DOWN) && cursor < 15) cursor++;
        if ((now & UP) && cursor > 0) cursor--;
        if (cursor < top) top = cursor;
        if (cursor > top + 10) top = cursor - 10;
        wr(GUIDE + 0x15c, rd(GUIDE + 0x160));     /* a copy, a frame behind */
        wr(GUIDE + 0x160, (uint32_t)cursor);
        wr(GUIDE + 0x164, (uint32_t)top);
        if (now & CIRCLE) result = cursor;
    }
    return result;
}

static void test_guide(void) {
    start();
    task(0x08a79780, GUIDE, 0x089a5cc8, 0);
    wr(GUIDE + 0x158, 16);
    wr(GUIDE + 0x168, 3);
    point(100, 40 + 20 * 4 + 10);
    check("subject hover only moves", guide_frames(200), -1);
    check("subject", rd(GUIDE + 0x15c), 4);
    tap();
    check("subject click", guide_frames(60), 4);
    point(100, 265);
    guide_frames(100);
    int slow = (int)rd(GUIDE + 0x15c);
    check("pointing past the end scrolls", slow > 9, 1);
    guide_frames(400);
    check("down to the last one", rd(GUIDE + 0x15c), 15);
    point(100, 40 + 20 * 10 + 10);
    tap();
    check("the last row", guide_frames(60), 15);
    point(100, 30);
    guide_frames(800);
    check("and back to the first", rd(GUIDE + 0x15c), 0);
    wr(GUIDE + 0x15c, 0xffffffff);
    check("reading: a click turns the page", tapped(300, 150), RIGHT);
    check("page back", tapped(431, 258), LEFT);
    check("leave the page", tapped(180, 258), CROSS);
    wr(GUIDE + 0x168, 0);
    check("closed: a click is just Circle", tapped(100, 50), CIRCLE);
}

#define WHEEL 0x09550000u
#define DECK 0x09560000u
#define SHOP 0x095a0000u
#define SELL 0x095b0000u

static void show_wheel(uint32_t cursor, int state) {
    start();
    wr(0x09a12aec, 0x8c8363e4); wr(0x09a12b34, 0x96026396);
    wr(0x09a1603c, 0x27bdfff0); wr(0x09a1786c, 0x8523130c);
    task(0x08a79670, WHEEL, 0x09a1603c, 0);
    wr(WHEEL + 0x80, cursor);
    static const uint32_t places[7] = {0, 1, 3, 4, 5, 6, 8};
    wr(WHEEL + 0xb0, 7);
    for (uint32_t i = 0; i < 7; i++) wr(WHEEL + 0xb4 + i * 4, places[i]);
    wh(WHEEL + 0x86, state);
}

static void also(uint32_t at, uint32_t update) {    /* a second task after the wheel */
    wr(WHEEL, at);
    wr(at, 0x08a79670);
    wr(at + 4, update);
    wr(at + 0x18, 0x40000000u | at >> 4);
    wr(at + 0x1c, 4);
}

#define FIRST 0x09590000u

static int list_frames(uint32_t at, int count, int moves, uint32_t back, uint32_t forward) {
    int result = -1;
    while (moves--) {
        uint32_t pressed = press();
        int16_t cursor;
        memcpy(&cursor, g_mem + (at - 0x08000000u), 2);
        if ((pressed & back) && cursor) wh(at, cursor - 1);
        if ((pressed & forward) && cursor < count - 1) wh(at, cursor + 1);
        if (at == DECK + 0x6398 || at == SELL + 0x2c30 || at == FIRST + 0x614a) {  /* and its row, moved along with it */
            int16_t row;
            memcpy(&row, g_mem + (at - 2 - 0x08000000u), 2);
            wh(at - 2, row + ((pressed & forward) && cursor < count - 1) -
                           ((pressed & back) && cursor));
        }
        if (pressed & CIRCLE) result = cursor;
    }
    return result;
}

/* The wheel rolls for a while, with the icon it leaves, and only then is its cursor moved. */
static uint32_t rolled_out, rolls;
static int wheel_frames(int count) {
    static int left;
    int result = -1;
    while (count--) {
        uint32_t now = press(), at = rd(WHEEL + 0x80), moving = rd(WHEEL + 0x48);
        if (moving) {
            if (!left--) {
                wr(WHEEL + 0x80, moving == 0x2b70bb ? at + 1 : at - 1);
                wr(WHEEL + 0x48, 0);
            }
            continue;
        }
        if (now & CIRCLE) result = (int)at;
        if (now & (UP | DOWN)) {
            rolled_out = rd(WHEEL + 0xb4 + at * 4);
            rolls++;
            left = 12;
            wr(WHEEL + 0x48, now & DOWN ? 0x2b70bb : 0xba77fb);
        }
    }
    return result;
}

static void check_places(void) {
    static const uint32_t places[7] = {0, 1, 3, 4, 5, 6, 8};
    for (uint32_t i = 0; i < 7; i++) check("the places", rd(WHEEL + 0xb4 + i * 4), places[i]);
}

static void show_shop(int state, int step, int level) {
    show_wheel(2, 4);
    wr(WHEEL + 0xb4 + 8, 2);
    also(SHOP, 0x09a1be1c);
    wr(SHOP + 0xb0, (uint32_t)level);
    wr(SHOP + 0xb4, 4);
    wh(SHOP + 0xc8, state);
    wh(SHOP + 0xd0, step);
}

/* The shop's cursors: left and right, with nothing past the ends. What was confirmed, or -1. */
static int shop_frames(uint32_t at, int last, int each, int count) {
    int result = -1;
    while (count--) {
        uint32_t now = press();
        int cursor = (int)rd(at);
        if ((now & LEFT) && cursor > 0) { wr(at, (uint32_t)(cursor - each)); steps++; }
        if ((now & RIGHT) && cursor < last) { wr(at, (uint32_t)(cursor + each)); steps++; }
        if (now & CIRCLE) result = cursor;
    }
    return result;
}

static void test_shop(void) {
    show_shop(2, 0, 0);
    check("shop: only buying at first", tapped(104, 36), 0);
    check("shop: the packs, still grey, open", tapped(240, 150), CIRCLE);
    show_shop(2, 0, 3);
    point(104, 36);
    check("shop: pointing at sell opens nothing", shop_frames(SHOP + 0xd8, 2, 2, 60), -1);
    check("shop: sell", rd(SHOP + 0xd8), 2);
    point(152, 36);
    tap();
    check("shop: packs are bought", shop_frames(SHOP + 0xd8, 2, 2, 60), 0);
    show_shop(2, 1, 3);
    point(192, 36);
    tap();
    check("shop: singles", shop_frames(SHOP + 0xd8, 1, 1, 60), 1);
    check("shop: from there back to buy or sell", tapped(64, 36), CROSS);

    static const int order[] = {3, 0, 2, 1, 3, 1, 0};
    show_shop(3, 0, 3);
    for (int i = 0; i < 7; i++) {
        steps = 0;
        point(84.0f + 104.0f * (float)order[i], 150.0f + (float)i);
        check("shop: pointing buys no pack", shop_frames(SHOP + 0xdc, 3, 1, 20), -1);
        check("shop: straight to the pack", steps, 1);
        check("shop: that pack", rd(SHOP + 0xdc), order[i]);
    }
    check("shop: beside the packs nothing is bought", tapped(20, 150), 0);
    check("shop: nor between two", tapped(136, 150), 0);
    point(84 + 208, 150);
    tap();
    check("shop: a click buys what it is on", shop_frames(SHOP + 0xdc, 3, 1, 60), 2);
    wh(SHOP + 0xd0, 1);
    check("shop: not while a pack opens", tapped(84, 150), 0);
    wr(SHOP + 0xb4, 1);
    wr(SHOP + 0xdc, 0);
    wh(SHOP + 0xd0, 0);
    check("shop: one pack is in the middle", tapped(240, 150), CIRCLE);
    check("shop: and nowhere else", tapped(84, 150), 0);
    wr(SHOP + 0xb4, 100);
    check("shop: a number that makes no sense", tapped(20, 150), CIRCLE);

    for (int state = 4; state <= 6; state += 2) {
        show_shop(state, state == 6, 3);
        steps = 0;
        point(380, 150);
        check("shop: pointing takes no card", shop_frames(SHOP + 0xe0, 2, 1, 20), -1);
        check("shop: straight to the card", steps, 1);
        check("shop: that card", rd(SHOP + 0xe0), 2);
        point(100, 150);
        tap();
        check("shop: a click takes it", shop_frames(SHOP + 0xe0, 2, 1, 60), 0);
        check("shop: about a card", tapped(state == 6 ? 430 : 400, 264), 0x8000);
        check("shop: beside the cards", tapped(10, 150), state == 6 ? CIRCLE : 0);
        wr(SHOP + 0x48, 5);
        check("shop: not while it moves", tapped(100, 150), 0);
        wr(SHOP + 0x48, 0);
        check("shop: and that click is not kept", shop_frames(SHOP + 0xe0, 2, 1, 40), -1);
    }
    wr(SHOP + 0xfc, 40);
    check("shop: new cards are shown for a while", tapped(100, 150), 0);

    show_shop(5, 0, 3);
    wr(SHOP, SELL);
    wr(SELL, 0x08a79670);
    wr(SELL + 4, 0x09a1e7a4);
    wr(SELL + 0x18, 0x40000000u | SELL >> 4);
    wr(SELL + 0x1c, 5);
    wh(SELL + 0x4c, 17);
    point(200, 72 + 16 * 7 + 8);
    tap();
    check("selling: a click only picks a row", list_frames(SELL + 0x2c30, 17, 40, UP, DOWN), -1);
    check("selling: that row", (int)(rd(SELL + 0x2c30) & 0xffff), 7);
    check("selling: and where it is", (int)(rd(SELL + 0x2c2c) >> 16), 7);
    check("selling: one less", tapped(406, 72 + 16 * 7 + 8), LEFT);
    check("selling: one more", tapped(466, 72 + 16 * 7 + 8), RIGHT);
    check("selling: go ahead", tapped(464, 264), CIRCLE);
}

/* The mission map: 16 places, joined as in the game, seen from above. */
#define MISSIONS 0x095c0000u
#define JOINTS 0x095c4000u
static const int beside[16][4] = {
    {-1, -1, 1, -1}, {0, -1, 2, 2}, {1, 3, 3, -1}, {2, 4, 5, 2}, {-1, -1, -1, 3}, {3, -1, 6, -1},
    {5, 7, -1, 8}, {-1, -1, 9, 6}, {-1, 6, -1, -1}, {7, -1, 10, -1}, {9, -1, 11, 11},
    {10, 10, 12, -1}, {11, -1, 13, -1}, {12, -1, 14, -1}, {13, -1, 15, -1}, {14, -1, -1, -1}};
static const int place_x[16] = {0, 0, -12500, 0, 13000, 0, 0, 12000, -12500, 12500, 5000, -1000,
                                -1000, -1000, 0, 0};
static const int place_z[16] = {12425, 2500, -1000, -6000, -6000, -15500, -23500, -23500, -23500,
                                -33000, -42000, -42000, -44000, -46000, -48000, -54500};

static void show_missions(int state, int at, uint32_t open) {
    show_wheel(0, 4);
    task(0x08a79780, MISSIONS, 0x09a17804, 0);
    wr(MISSIONS + 0xb4, (uint32_t)at);
    wr(MISSIONS + 0xbc, 16);
    wh(MISSIONS + 0x130c, state);
    wr(MISSIONS + 0x1308, JOINTS);
    wr(JOINTS + 8, 16);
    for (uint32_t i = 0; i < 16; i++) {
        uint32_t place = MISSIONS + 0xc0 + i * 0x60, joint = JOINTS + 0x10 + (15 - i) * 0x50;
        float where[3] = {(float)place_x[i], 3000, (float)place_z[i] + 21000};
        wr(place, i);
        wr(place + 4, 0x2b6803 + i);
        wr(joint, 0x2b6803 + i);
        memcpy(g_mem + (joint + 0x40 - 0x08000000u), where, sizeof(where));
        for (uint32_t k = 0; k < 4; k++) {
            wr(place + 8 + k * 4, (uint32_t)beside[i][k]);
            wr(place + 0x20 + k * 4, 500 + i * 4 + k);
        }
        wr(place + 0x30, open >> i & 1);
    }
    float seen[16] = {0};           /* a hundred units to the point across, 176 down */
    seen[0] = seen[9] = 1;
    seen[15] = 24000;
    memcpy(g_mem + 0x00ab38c0, seen, sizeof(seen));
}

static void point_at_place(int i) {
    point(240 + (float)place_x[i] / 100, 136 - ((float)place_z[i] + 21000) * 136 / 24000);
}

/* As the game does it, and what it goes ahead with, or -1. */
static int lines;
static int mission_frames(int count) {
    int result = -1;
    while (count--) {
        uint32_t now = press(), at = rd(MISSIONS + 0xb4), wait = rd(MISSIONS + 0x1310);
        if (now & CIRCLE) result = (int)at;
        if (now & CROSS) result = 100;
        if (wait) wr(MISSIONS + 0x1310, wait - 1);
        if (wait > 1 || !(now & (UP | DOWN | LEFT | RIGHT))) continue;
        uint32_t way = now & DOWN ? 0 : now & RIGHT ? 1 : now & UP ? 2 : 3;
        uint32_t next = rd(MISSIONS + 0xc8 + at * 0x60 + way * 4);
        if (next >= 16 || !rd(MISSIONS + 0xf0 + next * 0x60)) continue;
        lines = (int)rd(MISSIONS + 0xe0 + at * 0x60 + way * 4);
        wr(MISSIONS + 0xb4, next);
        wr(MISSIONS + 0x1310, 4);
        steps++;
    }
    for (uint32_t i = 0; i < 16; i++)
        for (uint32_t k = 0; k < 4; k++) {
            check("what is beside a place", (int)rd(MISSIONS + 0xc8 + i * 0x60 + k * 4), beside[i][k]);
            check("the lines", (int)rd(MISSIONS + 0xe0 + i * 0x60 + k * 4), (int)(500 + i * 4 + k));
        }
    return result;
}

/* The extra missions of a place, seen from nearby. The mark on one is an animation with its name. */
#define MARKS 0x095c8000u
#define FREED 0x0eeefeeeu
static const uint32_t mark_names[10] = {0x3b21b1, 0x3b21b2, 0x3b21b3, 0x3b21b4, 0x3b21b5,
                                        0x3b21b6, 0x3b21b7, 0x3b21b8, 0x3b21b9, 0x643657};

static int marks_kept;

static void show_extra(int count, int level) {
    show_missions(3, 1, 0xffff);
    wr(MISSIONS + 0xf4 + 0x60, (uint32_t)count);
    wr(MISSIONS + 0xb8, (uint32_t)level);
    wr(MISSIONS + 0x1330, MARKS >> 4);
    wr(MARKS + 0x40, MARKS + 0x100);
    wr(MARKS + 0x10c, (uint32_t)marks_kept);
    for (uint32_t i = 0; i < 10; i++) {     /* all but one are put away */
        wr(MARKS + 0x204 + i * 0x20, mark_names[i]);
        wr(MARKS + 0x208 + i * 0x20, i == (uint32_t)level);
        wr(MARKS + 0x200 + i * 0x20, 0);
    }
    wr(MARKS + 0x1a8, MARKS + 0x400);       /* another animation is first */
    wr(MARKS + 0x400, MARKS + 0x200 + (uint32_t)level * 0x20);
    wr(MARKS + 0x404, 0x3d5c8d);
}

/* The one animation of that name that runs, or is put away. */
static uint32_t find_mark(uint32_t name, uint32_t runs) {
    for (uint32_t i = 0; i < 10; i++) {
        uint32_t mark = MARKS + 0x200 + i * 0x20;
        if (rd(mark + 4) == name && rd(mark + 8) == runs) return mark;
    }
    return 0;
}

static void check_marks(int level) {
    for (uint32_t i = 0; i < 10; i++) {
        if (!marks_kept && rd(MARKS + 0x208 + i * 0x20) == FREED) {
            check("nothing is written to a freed one", rd(MARKS + 0x204 + i * 0x20), (int)FREED);
            continue;
        }
        check("each mark has its own name", rd(MARKS + 0x204 + i * 0x20), (int)mark_names[i]);
        check("and only the chosen one runs", rd(MARKS + 0x208 + i * 0x20), i == (uint32_t)level);
    }
}

static int extra_frames(int count, int frames) {
    int result = -1;
    while (frames--) {
        uint32_t now = press();
        int level = (int)rd(MISSIONS + 0xb8), old = level;
        if (now & CIRCLE) result = level;
        if (!(now & (UP | DOWN))) continue;
        level += now & DOWN ? 1 : -1;
        level = level < 0 ? count - 1 : level >= count ? 0 : level;
        uint32_t off = find_mark(mark_names[old], 1), on;
        check("the mark is found and taken off", off != 0, 1);
        if (off) wr(off + 8, marks_kept ? 0 : FREED);
        if (off && !marks_kept) wr(off + 4, FREED);
        on = find_mark(mark_names[level], 0);
        if (on) wr(on + 8, 1);
        wr(MARKS + 0x400, on);
        wr(MISSIONS + 0xb8, (uint32_t)level);
        steps++;
    }
    return result;
}

static void test_extra_missions(void) {
    for (int count = 1; count <= 10; count++)
        for (int from = 0; from < count; from++)
            for (int to = 0; to < count; to++) {
                show_extra(count, from);
                steps = 0;
                point(to < 5 ? 452 : 412, 62 + 40 * (to % 5));
                check("pointing at an extra mission starts nothing", extra_frames(count, 60), -1);
                check("the extra mission pointed at", (int)rd(MISSIONS + 0xb8), to);
                check("in one step", steps, from != to);
                tap();
                check("a click starts it", extra_frames(count, 60), to);
                check_marks(to);
            }
    show_extra(10, 0);
    point(412, 222);
    for (int i = 0; i < 300; i++) press();          /* a game that does not answer */
    check("the choice is put back", (int)rd(MISSIONS + 0xb8), 0);
    check_marks(0);
    show_extra(10, 0);
    wr(MISSIONS + 0x1318, 1);       /* the story goes on here: none are shown */
    point(412, 222);
    for (int i = 0; i < 60; i++) check("nothing to choose here", press(), 0);
}

static void test_missions(void) {
    for (int from = 0; from < 16; from++)
        for (int to = 0; to < 16; to++) {
            int next = 0;
            for (int k = 0; k < 4; k++) next |= beside[from][k] == to;
            show_missions(2, from, 0xffff);
            steps = 0;
            point_at_place(to);
            int seen = (from < 10) == (to < 10) || next;
            check("pointing at a place goes nowhere", mission_frames(100), -1);
            if (!seen) {
                check("one that is not to be seen", (int)rd(MISSIONS + 0xb4) != to, 1);
                continue;
            }
            check("the place pointed at", (int)rd(MISSIONS + 0xb4), to);
            check("in one step", steps, from != to);
            if (from != to) check("a line only to the next place", lines > 0, next);
            tap();
            check("a click goes there", mission_frames(100), to);
            check("without another step", steps, from != to);
        }
    show_missions(2, 0, 0x0b);      /* 0, 1 and 3 are open */
    point_at_place(2);
    mission_frames(100);
    check("a closed place is not chosen", (int)rd(MISSIONS + 0xb4) != 2, 1);
    show_missions(2, 0, 0x0b);
    point_at_place(3);
    tap();
    check("a click on another only chooses it", mission_frames(100), -1);
    check("past a closed place", (int)rd(MISSIONS + 0xb4), 3);
    show_missions(2, 0, 1);
    point(20, 100);
    tap();
    check("a click elsewhere: the place chosen", mission_frames(60), 0);
    point(433, 264);
    tap();
    check("the sign to go back", mission_frames(60), 100);
    point(464, 264);
    tap();
    check("the thumb", mission_frames(60), 0);
    show_missions(2, 0, 0xffff);
    point_at_place(9);
    for (int i = 0; i < 300; i++) press();          /* a game that does not answer */
    check("it is put back", mission_frames(1), -1);
    show_missions(3, 0, 0xffff);
    point_at_place(9);
    check("from nearby pointing does nothing", mission_frames(100), -1);
    tap();
    check("and a click goes ahead", mission_frames(60), 0);
    wr(MISSIONS + 0xbc, 99999);
    check("a map that makes no sense: just Circle", tapped(200, 100), CIRCLE);
}

static void test_intermission(void) {
    show_wheel(1, 1);
    rolls = 0;
    point(48, 208);
    check("pointing opens nothing", wheel_frames(100), -1);
    check("the icon pointed at comes round", rd(WHEEL + 0x80), 3);
    check("in one roll", rolls, 1);
    check("with the old one rolling out", rolled_out, 1);
    check_places();
    point(48, 128);
    tap();
    check("the middle icon opens", wheel_frames(60), 3);
    point(48, 80);
    tap();
    check("a click on another opens it", wheel_frames(100), 2);
    check_places();
    show_wheel(0, 1);
    point(48, 208);
    for (int i = 0; i < 150; i++) press();          /* a game that does not answer */
    check("an unanswered jump is taken back", rd(WHEEL + 0x80), 0);
    check_places();
    point(49, 209);
    wheel_frames(200);
    check("from the first icon", rd(WHEEL + 0x80), 2);
    check_places();
    show_wheel(4, 4);
    check("an unknown screen: a click is just Circle", tapped(100, 100), CIRCLE);

    show_wheel(1, 4);
    also(DECK, 0x09a14420);
    wh(DECK + 0x639c, 1);
    point(230, 36);
    tap();
    check("deck tab", list_frames(DECK + 0x6392, 7, 120, LEFT, RIGHT), 4);

    show_wheel(1, 4);
    also(DECK, 0x09a14420);
    wh(DECK + 0x639c, 2);
    wh(DECK + 0x6392, 1);
    wh(DECK + 0x4c, 17);
    point(200, 72 + 16 * 3 + 8);
    tap();
    check("a deck row is only picked", list_frames(DECK + 0x6398, 17, 100, UP, DOWN), -1);
    check("deck row", (int)(rd(DECK + 0x6398) & 0xffff), 3);
    check("and where it is on the screen", (int)(rd(DECK + 0x6394) >> 16), 3);
    check("put one in", tapped(406, 72 + 16 * 3 + 8), LEFT);
    check("take one out", tapped(466, 72 + 16 * 3 + 8), RIGHT);
    check("card details", tapped(400, 265), 0x8000);
    check("leave by a tab", tapped(60, 36), CROSS);
    wh(DECK + 0x6392, 6);
    point(200, 72 + 16 * 5 + 8);
    tap();
    check("a shop row is chosen", list_frames(DECK + 0x6398, 17, 100, UP, DOWN), 5);

    task(0x08a79780, 0x09570000, 0x0887f180, 0x09580000);
    node(0x09580000, 1, 0x23af29, 0x02460003, pair(0, -36), 0, pair(400, 168));
    check("no", tapped(414, 140), CROSS);
    check("yes", tapped(446, 140), CIRCLE);
    check("a question must be answered", tapped(100, 200), 0);
    task(0x08a79670, FIRST, 0x09a17914, 0);
    wh(FIRST + 0x614e, 1);
    check("but not about the first game", tapped(100, 200), CIRCLE);
    check("where no is still no", tapped(414, 140), CROSS);
    wh(FIRST + 0x614e, 3);
    wh(FIRST + 0x6152, 2);
    check("a card is not taken by a click beside the answers", tapped(100, 200), 0);
    check("but by yes", tapped(446, 140), CIRCLE);

    start();
    task(0x08a79670, FIRST, 0x09a17914, 0);
    wh(FIRST + 0x614e, 3);
    wh(FIRST + 0x4c, 191);
    point(200, 72 + 16 * 6 + 8);
    tap();
    check("one of the first game's cards", list_frames(FIRST + 0x614a, 191, 100, UP, DOWN), 6);
    check("its row on the screen", (int)(rd(FIRST + 0x6148) & 0xffff), 6);
    check("back from there", tapped(430, 264), CROSS);
}

static void test_window(void) {
    memset(&mouse, 0, sizeof(mouse));
    sr_mouse_pointer(&mouse, 960, 540, 1920, 1080, 0);
    check("fullscreen centre x", (long long)mouse.pointer_x, 240);
    check("fullscreen centre y", (long long)mouse.pointer_y, 136);
    sr_mouse_pointer(&mouse, 0, 0, 1920, 1200, 0);          /* 16:10: bars above and below */
    check("top bar is outside", mouse.pointer_y < 0, 1);
    sr_mouse_pointer(&mouse, 1720, 720, 3440, 1440, 0);     /* ultrawide: bars at the sides */
    check("ultrawide centre", (long long)(mouse.pointer_x + 0.5f), 240);
    sr_mouse_pointer(&mouse, 100, 720, 3440, 1440, 0);
    check("side bar is outside", mouse.pointer_x < 0, 1);
    sr_mouse_pointer(&mouse, 250, 500, 500, 1000, 1);
    check("stretched x", (long long)(mouse.pointer_x + 0.5f), 240);
    check("stretched y", (long long)(mouse.pointer_y + 0.5f), 136);
}

static int angle(void) { return (int)(uint16_t)rd(0x095000a0); }

static void stick(int x) {
    SrInputSticks sticks = {0, 0, x, 0};
    uint8_t lx, ly;
    sr_input_gamepad_sticks(0, &sticks, &lx, &ly);
}

static void test_free_camera(void) {
    static const int directions[4] = {3, 1, 2, 0};
    show_map(directions, 9);
    task(0x08a79560, 0x09500000, 0x088134c0, 0);
    wr(0x095000a0, 0x4000);
    walked = map_confirms = 0;
    point_at_square(2, 3);
    map_frames(3);
    check("pointing leaves the view alone", angle(), 0x4000);
    float x = mouse.pointer_x, y = mouse.pointer_y;
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 1);
    map_frames(3);
    point(x + 20, y);
    map_frames(3);
    point(x + 40, y);
    map_frames(3);
    check("dragging turns the view", angle(), 0x4000 + 40 * 75);
    sr_mouse_button(&mouse, SR_MOUSE_LEFT, 0);
    map_frames(300);
    check("it stays", angle(), 0x4000 + 40 * 75);
    check("a drag is not a click", walked + map_confirms, 0);
    wr(0x095000a0, 0x4000 + 40 * 75 - 0x2000);      /* the game's L */
    map_frames(2);
    check("L goes back to the last stop", angle(), 0x4000);
    wr(0x095000a0, 0x2000);
    map_frames(2);
    check("and then on as usual", angle(), 0x2000);
    stick(32767);
    map_frames(10);
    int turned = angle();
    check("the stick turns it", turned > 0x2000 + 3000 && turned < 0x2000 + 3600, 1);
    wr(0x095000a0, (uint32_t)turned + 0x2000);      /* the game's R */
    stick(0);
    map_frames(2);
    check("R goes on to the next stop", angle(), 0x4000);
    stick(5000);
    map_frames(10);
    check("a small push does nothing", angle(), 0x4000);
    stick(-32768);
    wr(TURN + 0x14, 0);                             /* no turn on */
    map_frames(10);
    check("other scenes are left alone", angle(), 0x4000);
    sr_input_gamepad_disconnected();
}

/* The film that the title screen plays by itself, and the logos after it. */
static void test_title_film(void) {
    const uint32_t layout = 0x09510000, idle = 0x08a7c52c, press = layout + 0x200 + 9 * 0x40 + 0x14;
    show_main(0);
    wr(idle, 1799);
    mga2_title_step();
    check("no film by itself", rd(idle), 0);
    graphics.title_films = 1;
    wr(idle, 1799);
    mga2_title_step();
    check("unless asked for", rd(idle), 1799);
    check("the menu is not hurried", mga2_title_hurry(), 0);
    check("a click in the menu is a click", mga2_title_film_buttons(0x2000), 0x2000);
    uint32_t task_list = rd(0x08a79780);
    wr(0x08a79780, 0x08a79780);                     /* the menu goes, the film comes */
    int hurried = 0;
    for (int i = 0; i < 200; i++) {
        film_pictures += i % 2;
        hurried += mga2_title_hurry();
    }
    check("nor the film", hurried, 0);
    check("a click leaves the film", mga2_title_film_buttons(0x2000), 0x4000);
    check("and so does START", mga2_title_film_buttons(0x0008), 0x4000);
    check("other buttons are left alone", mga2_title_film_buttons(0x0110), 0x0110);
    for (int i = 0; i < 40; i++) hurried += mga2_title_hurry();
    check("the logos after it are", hurried > 5 && mga2_title_hurry(), 1);
    check("and take a click as one", mga2_title_film_buttons(0x2000), 0x2000);
    wr(0x08a79780, task_list);
    check("until the menu is back", mga2_title_hurry(), 0);
    wr(idle, 5);
    mga2_title_hurry();
    wr(0x08a79780, 0x08a79780);
    for (int i = 0; i < 100; i++) {
        film_pictures += i < 20;
        hurried = mga2_title_hurry();
    }
    check("a story film is not one of these", hurried, 0);
    check("nor left by a click", mga2_title_film_buttons(0x2000), 0x2000);
    wr(0x08a79780, task_list);
    graphics.title_films = 0;

    node(layout, 9, 0x6a34f4, 0x22410000, 0, 0, 0);
    wr(0x09500048, 2);
    graphics.calm_flashing = 1;
    int changes = 0;
    uint32_t last = rd(press) & 0x00400000;
    for (int i = 0; i < 240; i++) {
        if (i % 6 < 4) wr(press, rd(press) & ~0x00400000u); /* the game's own flashing */
        else wr(press, rd(press) | 0x00400000u);
        mga2_title_step();
        changes += last != (rd(press) & 0x00400000);
        last = rd(press) & 0x00400000;
    }
    check("press start goes on and off slowly", changes >= 3 && changes <= 5, 1);
    graphics.calm_flashing = 0;
}

/* The game's own steps through the main menu, which stop at each end. */
static void title_press(uint32_t pressed) {
    mga2_title_buttons(pressed);
    int cursor = (int)rd(cursor_at);
    if (pressed & UP) { if (cursor > 0) wr(cursor_at, (uint32_t)cursor - 1); }
    else if ((pressed & DOWN) && cursor < 6 - (int)rd(0x0950004c)) wr(cursor_at, (uint32_t)cursor + 1);
}

static void test_title(void) {
    const uint32_t layout = 0x09510000, copyright = layout + 0x200 + 11 * 0x40;
    show_main(0);
    const uint32_t words = layout + 0x200 + 30 * 0x40, about = 0x09520000, letters = 0x09520100;
    node(layout, 30, 0x650938, 0x0a4e000a, 0, 0, 0);
    wr(words + 0x54, about);
    wr(about + 4, letters);
    wr(about + 8, 21u << 16 | 12u);
    wr(letters + 16, 'M');
    node(layout, 11, 0x541e61, 0x12460003, 0, 0, 0);
    wr(cursor_at, 6);
    mga2_title_step();
    char spelled[16] = "";
    for (int i = 0; i < 9; i++) spelled[i] = (char)rd(letters + 24u * (uint32_t)i + 16);
    check("the last row's words", strcmp(spelled, "QUIT GAME"), 0);
    check("as many letters", rd(about + 8), 9u << 16 | 12u);
    /* as the game itself has them in NEW GAME */
    check("the place of G", rd(letters + 5 * 24), 0x1c0);
    check("the size of G", rd(letters + 5 * 24 + 4), 0x01000080);
    check("the picture of G", rd(letters + 5 * 24 + 8), 0x010003f0);
    check("the end of G", rd(letters + 5 * 24 + 12), 0x02000470);
    check("the place of the last", rd(letters + 8 * 24), 0x320);
    check("seen by the game", rd(words + 0x14) & 0x00800000u, 0x00800000);
    wr(words + 0x14, 0x0a4e000a);
    mga2_title_step();
    check("spelled once", rd(words + 0x14), 0x0a4e000a);
    check("all rows", rd(0x0950004c), 0);
    check("the cursor stays", rd(cursor_at), 6);
    check("on the last row", mga2_menu_on_link(), 1);
    title_press(DOWN);
    check("down from the last row", rd(cursor_at), 0);
    title_press(0);
    title_press(UP);
    check("up from the first row", rd(cursor_at), 6);
    title_press(0);
    title_press(UP);
    check("up as before", rd(cursor_at), 5);
    title_press(DOWN);
    check("down as before", rd(cursor_at), 6);
    title_press(DOWN | CIRCLE);
    check("not while choosing", rd(cursor_at), 6);
    mga2_title_buttons(DOWN);           /* the game misses this one */
    for (int i = 0; i < 3; i++) mga2_title_buttons(0);
    check("put back when missed", rd(cursor_at), 6);
    wr(0x09500048, 8);
    mga2_title_buttons(DOWN);
    check("not in another list", rd(cursor_at), 6);

    check("no credit before the title", mga2_title_credit(), 0);
    wr(copyright + 0x14, 0x02460003);
    wr(copyright + 0x1c, 0x00808080);
    check("nor while it is clear", mga2_title_credit(), 0);
    wr(copyright + 0x1c, 0x40808080);
    drawn.count = 0;
    check("credit", mga2_title_credit(), 1);
    check("fades too", drawn.colour >> 24, 0x80);
    check("below the game's line", drawn.top >= 253 && drawn.bottom <= 272, 1);
    check("in the picture", drawn.left >= 48 && drawn.right <= 470, 1);
    check("every letter is known", mga2_letters_known(TITLE_PROJECT_LINK), 1);
    wr(0x08a79890, 0x08a79890);
    check("gone with the title", mga2_title_credit(), 0);
}

/* The wheel, not bound to anything: the view in a turn, and a card large and back elsewhere. */
#define SQUARE 0x8000u
static void bind_wheel(int on) {
    SrInputConfig *config = (SrInputConfig *)sr_input_config_get();
    for (int down = 0; down < 2; down++) {
        int slot = down ? SR_INPUT_DOWN : SR_INPUT_UP;
        int value = down ? SR_MOUSE_SCROLL_DOWN : SR_MOUSE_SCROLL_UP;
        if (on) sr_input_config_bind(config, SR_DEVICE_MOUSE, slot, value, 0);
        else sr_input_config_unbind(config, SR_DEVICE_MOUSE, slot, value);
    }
}

static uint32_t wheeled(float notches, int count) {     /* all that was pressed */
    uint32_t all = 0;
    sr_mouse_wheel(&mouse, notches);
    while (count--) all |= press();
    return all;
}

/* Every notch goes to the view, and nothing is pressed. The game has three views, for a square, for
 * the cards and for looking around: they go together, so nothing jumps when the cards go away. */
#define VIEW_TASK 0x09780000u
static void views_at(const char *what, float zoom) {
    static const int own[3][3] = {{0x1f8, 12000, 0x2000}, {0x200, 7000, 0x12c0}, {0x228, 30000, 0x3200}};
    for (int i = 0; i < 3; i++) {
        check(what, abs((int)rd(VIEW_TASK + (uint32_t)own[i][0]) - (int)((float)own[i][1] * zoom)) < 60, 1);
        check(what, (int)rd(VIEW_TASK + (uint32_t)own[i][0] + 4), own[i][2]);
    }
}
static float pictured[3], pictured_at[3];
void f_0880bc88(CpuState *s);
void f_0880bc88_game(CpuState *s) {
    memcpy(pictured, g_mem + (s->r[4] + 0x20u - 0x08000000u), sizeof(pictured));
    memcpy(pictured_at, g_mem + (s->r[4] + 0x30u - 0x08000000u), sizeof(pictured_at));
}
/* How far back a view was pictured from, in hundredths of its own distance. */
static int pictured_from(uint32_t scene, uint32_t view) {
    static const float place[3] = {1000, 2000, 3000}, at[3] = {1000, 2000, 1000};
    static CpuState cpu;
    uint8_t *where = g_mem + (scene + 0x20u - 0x08000000u);
    wr(scene + 8u, view);
    memcpy(where, place, sizeof(place));
    memcpy(where + 16, at, sizeof(at));
    cpu.r[4] = scene;
    f_0880bc88(&cpu);
    check("the game's place for a view stays", memcmp(where, place, sizeof(place)), 0);
    check("a view goes on looking at the same", memcmp(pictured_at, at, sizeof(at)), 0);
    check("and from the same side", pictured[0] == 1000 && pictured[1] == 2000, 1);
    return (int)lroundf((pictured[2] - 1000) / 20);
}
static void aim_at(int state) {         /* with the map zoomed in */
    show_turn(state);
    point(240, 100);
    wr(VIEW_TASK + 0x1f8, 12000);
    wr(VIEW_TASK + 0x1fc, 0x2000);
    task(0x08a79560, VIEW_TASK, 0x088134c0, 0);
    mga2_camera_height(0, 0, 0);
    mga2_camera_height(0, 100, 1);
    for (int i = 0; i < 60; i++) mga2_camera_height(0, 0, 1);
}
static void test_aim(void) {
    const uint32_t scene = 0x08a4e100u, other = 0x095a4f90u, own = VIEW_TASK + 0x770u;
    static const struct { int state, zooms; } states[] = {
        {9, 1}, {2, 0}, {12, 1}, {7, 0}, {13, 1}, {14, 1}, {17, 0}, {21, 0}};
    bind_wheel(0);
    for (size_t i = 0; i < sizeof(states) / sizeof(*states); i++) {
        if (!states[i].zooms) continue;
        aim_at(states[i].state);
        int near = (int)rd(VIEW_TASK + 0x1f8);
        check("aiming: starts as the game has it", pictured_from(scene, other), 100);
        check("aiming: presses nothing", wheeled(-20, 60), 0);
        check("aiming: seen from farther", pictured_from(scene, other), 170);
        check("aiming: not another scene", pictured_from(scene + 0x430u, other), 100);
        for (int k = 0; k < 4; k++) wheeled(6, 60);
        check("aiming: and nearer", pictured_from(scene, other), 40);
        check("aiming: the map stays as it was", (int)rd(VIEW_TASK + 0x1f8), near);
        check("aiming: not the map's own views", pictured_from(scene, own), 100);
        wheeled(-1, 60);
        check("aiming: with the map's view the wheel is for the map",
              (int)rd(VIEW_TASK + 0x1f8) > near, 1);
        wr(VIEW_TASK + 0x300u, 0x8020);         /* the game holds the map's camera still */
        near = (int)rd(VIEW_TASK + 0x1f8);
        pictured_from(scene, own);
        for (int k = 0; k < 6; k++) wheeled(-6, 60);
        check("held: seen from farther", pictured_from(scene, own), 170);
        check("held: the map stays as it was", (int)rd(VIEW_TASK + 0x1f8), near);
        wr(VIEW_TASK + 0x300u, 0x8022);
        check("held no more: as the map has it", pictured_from(scene, own), 100);
        for (int k = 0; k < 4; k++) wheeled(6, 60);
        show_turn(2);
        task(0x08a79560, VIEW_TASK, 0x088134c0, 0);
        wheeled(0, 5);
        check("aiming: over", pictured_from(scene, other), 100);
    }
    for (size_t i = 0; i < sizeof(states) / sizeof(*states); i++) {
        if (states[i].zooms) continue;
        aim_at(states[i].state);
        pictured_from(scene, other);
        wheeled(-20, 60);
        check("not aiming: other cameras are left alone", pictured_from(scene, other), 100);
        wheeled(40, 60);
    }
    wr(scene + 8u, 0);
    wr(0x08a79560, 0x08a79560);
}

static void view_only(const char *what) {
    mga2_camera_height(0, 0, 0);
    for (int i = 0; i < 60; i++) mga2_camera_height(0, 0, 1);
    wr(VIEW_TASK + 0x1f8, 12000);
    wr(VIEW_TASK + 0x1fc, 0x2000);
    wr(VIEW_TASK + 0x200, 7000);
    wr(VIEW_TASK + 0x204, 0x12c0);
    wr(VIEW_TASK + 0x228, 30000);
    wr(VIEW_TASK + 0x22c, 0x3200);
    task(0x08a79560, VIEW_TASK, 0x088134c0, 0);
    mga2_camera_height(0, 100, 1);                  /* as near as it goes, */
    mga2_camera_height(0, -4, 1);                   /* and four back */
    for (int i = 0; i < 60; i++) mga2_camera_height(0, 0, 1);
    views_at(what, 0.4f * 1.5735f);
    uint32_t pressed = wheeled(-1, 1);
    pressed |= wheeled(-1, 1);                      /* at once: no notch is lost */
    pressed |= wheeled(-1, 60);
    views_at(what, 0.4f * 1.5735f * 1.4049f);
    pressed |= wheeled(3, 60);
    views_at(what, 0.4f * 1.5735f);
    check(what, pressed, 0);
    check(what, mouse.wheel_steps, 0);
}

static void test_wheel(void) {
    bind_wheel(0);
    show_hand(1, 0);
    point_at_card(2);
    hand_frames(160);
    view_only("wheel: on a card");
    point(240, 100);
    view_only("wheel: beside the cards");
    show_hand(2, 2);
    point_at_card(1);
    hand_frames(160);
    view_only("wheel: a card that can be used or moved with");
    task(0x08a79780, 0x09760000, 0x0890e2d4, 0);    /* one shown large */
    wr(0x0976004c, 3);
    press();
    view_only("wheel: over a large card");
    wr(0x08a79780, 0x08a79780);
    static const int states[] = {5, 6, 7, 9, 11, 12, 14, 17, 18, 21, 23};
    for (size_t i = 0; i < sizeof(states) / sizeof(*states); i++) {
        char what[48];
        show_turn(states[i]);
        point(240, 100);
        snprintf(what, sizeof(what), "wheel: turn state %d", states[i]);
        view_only(what);
    }
    /* Looking around: its own view, which the game gives a distance and a pitch only once. */
    const uint32_t look = VIEW_TASK + 0xaa0u;
    show_turn(17);
    point(240, 100);
    wr(look + 0x38u, 12);
    wr(look + 0x30u, 0xc0003200u);
    view_only("looking around: no such view");
    check("looking around: left alone", (int)rd(look + 0x38u), 12);
    wr(look + 0x38u, 30000);
    view_only("looking around");
    check("looking around: shown from the wheel's distance", rd(look + 0x38u), rd(VIEW_TASK + 0x228u));
    check("looking around: the rest of the word stays", rd(look + 0x30u) >> 16, 0xc000);
    check("looking around: the pitch", rd(look + 0x30u) & 0xffffu, rd(VIEW_TASK + 0x22cu));
    wr(look + 0x38u, 0);
    show_hand(1, 0);
    point_at_card(2);
    hand_frames(160);
    wr(0x08a79560, 0x08a79560);

    /* not in a turn */
    wr(TURN + 0x14, 0);
    task(0x08a79780, 0x09760000, 0x0890e2d4, 0);
    wr(0x0976004c, 3);
    press();
    check("wheel: up on a large card does nothing", wheeled(3, 40), 0);
    check("wheel: down puts it back, once", wheeled(-4, 40), CROSS);
    wr(0x08a79780, 0x08a79780);
    show_wheel(1, 4);
    also(DECK, 0x09a14420);
    wh(DECK + 0x639c, 2);
    wh(DECK + 0x6392, 1);
    wh(DECK + 0x4c, 17);
    point(200, 72 + 16 * 3 + 8);
    list_frames(DECK + 0x6398, 17, 100, UP, DOWN);
    check("wheel: a card in the deck editor", wheeled(1, 40), SQUARE);
    point(70, 150);
    press();
    check("wheel: and its picture", wheeled(1, 40), SQUARE);
    point(230, 36);
    press();
    check("wheel: not on the tabs", wheeled(1, 40), 0);
    show_shop(4, 0, 3);
    point(100, 150);
    shop_frames(SHOP + 0xe0, 2, 1, 40);
    check("wheel: a card in the shop", wheeled(1, 40), SQUARE);
    bind_wheel(1);
    show_hand(1, 0);
    point_at_card(2);
    hand_frames(160);
    check("wheel: what it is bound to comes first", wheeled(1, 40) & SQUARE, 0);
}

int main(void) {
    g_mem = (uint8_t *)malloc(0x2000000);
    if (!g_mem) return 2;
    _putenv_s("SR_INPUT_CONFIG", "0");      /* default bindings, no file */
    if (!sr_input_init()) return 2;
    /* The wheel is off until the player binds it. */
    SrInputConfig *config = (SrInputConfig *)sr_input_config_get();
    sr_input_config_bind(config, SR_DEVICE_MOUSE, SR_INPUT_UP, SR_MOUSE_SCROLL_UP, 0);
    sr_input_config_bind(config, SR_DEVICE_MOUSE, SR_INPUT_DOWN, SR_MOUSE_SCROLL_DOWN, 0);
    test_window();
    show_main(0);
    test_rows();
    show_main(1);
    test_rows();
    show_options();
    test_rows();
    test_other_input();
    test_resting();
    test_fallback();
    test_title();
    test_title_film();
    test_turn_menu(1);
    test_turn_menu(0);
    test_right_in_own_menu();
    test_hand();
    test_walk();
    test_smooth();
    test_box();
    test_cover();
    test_strike();
    test_ladder_and_wall();
    test_targets();
    test_prompts();
    test_facing();
    test_free_camera();
    test_slots();
    test_equipment();
    test_details();
    test_wheel();
    test_aim();
    test_discard();
    test_area();
    test_look();
    test_guide();
    test_intermission();
    test_missions();
    for (marks_kept = 0; marks_kept < 2; marks_kept++) test_extra_missions();
    test_shop();
    stutter = 1;
    test_turn_menu(1);
    test_hand();
    test_targets();
    test_shop();
    if (!failures) puts("menu pointer tests passed");
    return failures != 0;
}
