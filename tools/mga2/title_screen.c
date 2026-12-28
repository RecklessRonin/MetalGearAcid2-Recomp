/* The main menu: a credit under the copyright line, and QUIT GAME in place of a link that a PC cannot
 * make.
 * The game's files are not changed; see "The title screen" in docs/FINDINGS.md. */
#include "title_screen.h"

#include "film_mod.h"
#include "graphics_config.h"
#include "letters.h"
#include "menu_pointer.h"
#include "quit_game.h"
#include "ui.h"

#include <string.h>

#define BUTTON_UP 0x0010u
#define BUTTON_DOWN 0x0040u
#define BUTTON_CROSS 0x4000u
#define BUTTON_CIRCLE 0x2000u
#define BUTTON_START 0x0008u

/* Main menu program, at 0x09a12b78 */
#define TASK_MISSING 0x4cu          /* rows left off the end; none are */
#define TASK_STATE 0x48u
#define STATE_START 2u
#define TASK_CURSOR 0x54u
#define IDLE_COUNT 0x08a7c52cu      /* pictures of the game's since a button; 1800 start a film */
#define ROWS 7u

/* Its picture */
#define NODE_LAST_WORDS 0x650938u   /* the words of the last row */
#define NODE_WORDS 0x54u
#define WORDS_LETTERS 4u
#define WORDS_COUNT 8u              /* how many fit, and in the high half how many there are */
#define LETTER_BYTES 24u
#define NODE_COPYRIGHT 0x541e61u
#define NODE_PRESS_START 0x6a34f4u
#define NODE_PRESS_START_BACK 0x305fbcu
#define NODE_FLAGS 0x14u
#define NODE_COLOUR 0x1cu           /* as drawn: 0x80 is unchanged */
#define FLAG_HIDDEN 0x10000000u     /* it or a group it is in */
#define FLAG_SHOWN 0x00400000u
#define FLAG_CHANGED 0x00800000u

#define CREDIT_LEFT 56.0f
#define CREDIT_TOP 254.0f           /* the game's line ends at 252 */
#define CREDIT_STEP 9.0f

#define WRAP_POLLS 3

int mga2_title_credit(void) {
    MainMenu menu;
    uint32_t node;
    if (!mga2_menu_main(&menu) || !(node = mga2_menu_node(menu.layout, NODE_COPYRIGHT)) ||
        mga2_menu_read(node + NODE_FLAGS) & FLAG_HIDDEN)
        return 0;
    uint32_t alpha = mga2_menu_read(node + NODE_COLOUR) >> 24;     /* it fades with the game's */
    if (!alpha) return 0;
    alpha = alpha >= 0x80u ? 0xffu : alpha * 2u;
    static const char *const lines[] = {TITLE_CREDIT, TITLE_PROJECT_LINK};
    for (int i = 0; i < 2; i++)
        mga2_letters_draw_edge(CREDIT_LEFT, CREDIT_TOP + CREDIT_STEP * (float)i, 1, 1, alpha << 24,
                               lines[i]);
    for (int i = 0; i < 2; i++)
        mga2_letters_draw(CREDIT_LEFT, CREDIT_TOP + CREDIT_STEP * (float)i, 1,
                          alpha << 24 | 0xa0a0a0u, lines[i]);
    return 1;
}

static void hide(uint32_t layout, uint32_t id) {
    uint32_t node = mga2_menu_node(layout, id);
    uint32_t flags = node ? mga2_menu_read(node + NODE_FLAGS) : 0;
    if (flags & FLAG_SHOWN)
        mga2_menu_write(node + NODE_FLAGS, (flags & ~FLAG_SHOWN) | FLAG_CHANGED);
}

static void show(uint32_t layout, uint32_t id) {
    uint32_t node = mga2_menu_node(layout, id);
    uint32_t flags = node ? mga2_menu_read(node + NODE_FLAGS) : FLAG_SHOWN;
    if (!(flags & FLAG_SHOWN))
        mga2_menu_write(node + NODE_FLAGS, flags | FLAG_SHOWN | FLAG_CHANGED);
}

/* Spells other words with the game's own letters, so they have its look and its highlight. Each has
 * a place, a size, a corner in the picture of the alphabet and another, in sixteenths of a pixel,
 * and then the character. A to Z are 9 pixels apart there, in the second row. */
static void write_words(uint32_t layout, uint32_t id, const char *words) {
    uint32_t node = mga2_menu_node(layout, id), about = node ? mga2_menu_read(node + NODE_WORDS) : 0;
    uint32_t at = about ? mga2_menu_read(about + WORDS_LETTERS) : 0, x = 0, count = 0;
    if (!at || (mga2_menu_read(at + 16u) & 0xffu) == (uint8_t)words[0]) return;
    if (mga2_menu_read(about + WORDS_COUNT) >> 16 < strlen(words)) return;
    for (; words[count]; count++, at += LETTER_BYTES) {
        uint32_t letter = (uint8_t)words[count], blank = letter == ' ';
        uint32_t wide = blank ? 0x30u : letter == 'I' ? 0x60u : letter == 'M' || letter == 'W' ? 0x90u : 0x80u;
        uint32_t left = blank ? 0 : (letter - 'A' + 1u) * 0x90u, top = blank ? 0 : 0x100u;
        mga2_menu_write(at, x);
        mga2_menu_write(at + 4u, wide | 0x100u << 16);
        mga2_menu_write(at + 8u, left | top << 16);
        mga2_menu_write(at + 12u, (left + wide) | (top + 0x100u) << 16);
        mga2_menu_write(at + 16u, letter);
        x += wide - 0x10u;
    }
    mga2_menu_write(about + WORDS_COUNT,
                    (mga2_menu_read(about + WORDS_COUNT) & 0xffffu) | count << 16);
    mga2_menu_write(node + NODE_FLAGS, mga2_menu_read(node + NODE_FLAGS) | FLAG_CHANGED);
}

/* "Press start" goes on and off ten times a second. Make that once in two seconds. */
static void calm_press_start(const MainMenu *menu) {
    static int beat;
    beat = (beat + 1) % 120;
    void (*wanted)(uint32_t, uint32_t) = beat < 90 ? show : hide;
    wanted(menu->layout, NODE_PRESS_START);
    wanted(menu->layout, NODE_PRESS_START_BACK);
}

int mga2_startup_over(void) {
    static int over;
    MainMenu menu;
    if (over < 2 && mga2_menu_main(&menu) && menu.task) over = menu.choosing ? 2 : 1;
    return over;
}

#define FILM_AT 1790u               /* pictures without a button: a film is about to start */
#define FILM_STILL 30               /* no new film picture for so long: it is over */
#define LOGOS_LAST 3600             /* give up */

static int s_title_film;            /* its picture is on screen */

int mga2_title_hurry(void) {
    static int film, still;
    static unsigned pictures;
    MainMenu menu;
    unsigned now = mga2_film_pictures();
    if (mga2_menu_main(&menu) && menu.task) {
        film = mga2_menu_read(IDLE_COUNT) >= FILM_AT;
        s_title_film = 0;
        still = 0;
        pictures = now;
        return 0;
    }
    if (!film) return 0;
    if (now != pictures) {
        film = 2;
        still = 0;
        pictures = now;
    }
    if (++still > LOGOS_LAST) film = 0;
    s_title_film = film == 2 && still <= FILM_STILL;
    return film == 2 && still > FILM_STILL;
}

/* The game leaves that film for the cross button only. */
uint32_t mga2_title_film_buttons(uint32_t buttons) {
    const uint32_t leave = BUTTON_CIRCLE | BUTTON_START;
    return s_title_film && (buttons & leave) ? (buttons & ~leave) | BUTTON_CROSS : buttons;
}

void mga2_title_step(void) {
    MainMenu menu;
    if (!mga2_menu_main(&menu)) return;
    /* A minute without a button plays a film. */
    const SrGraphicsConfig *graphics = sr_graphics_config_get();
    if (menu.task && graphics && !graphics->title_films)
        mga2_menu_write(IDLE_COUNT, 0);
    if (menu.task && graphics && graphics->calm_flashing &&
        mga2_menu_read(menu.task + TASK_STATE) == STATE_START)
        calm_press_start(&menu);
    if (!TITLE_SHOW_MGS3_LINK) write_words(menu.layout, NODE_LAST_WORDS, TITLE_QUIT);
}

/* The game stops at each end. Put its cursor just past the other end, and the press that is about
 * to be read moves it on with the game's own sound and highlight. */
void mga2_title_buttons(uint32_t pressed) {
    static uint32_t from;
    static int waiting;
    MainMenu menu;
    /* There is nowhere further back than "press start" but out of the game. */
    if ((pressed & BUTTON_CROSS) && mga2_menu_main(&menu) && menu.task &&
        mga2_menu_read(menu.task + TASK_STATE) == STATE_START)
        mga2_quit_ask(0);
    if (!mga2_menu_main(&menu) || !menu.task || !menu.choosing) {
        waiting = 0;
        return;
    }
    uint32_t at = menu.task + TASK_CURSOR, cursor = mga2_menu_read(at);
    uint32_t rows = ROWS - mga2_menu_read(menu.task + TASK_MISSING);
    if (rows > ROWS) return;
    if (waiting && cursor < rows) waiting = 0;
    if (waiting && !--waiting) mga2_menu_write(at, from);           /* it was not read */
    if (waiting || cursor >= rows) return;
    if (pressed == BUTTON_DOWN && cursor == rows - 1u) mga2_menu_write(at, 0xffffffffu);
    else if (pressed == BUTTON_UP && cursor == 0) mga2_menu_write(at, rows);
    else return;
    from = cursor;
    waiting = WRAP_POLLS;
}
