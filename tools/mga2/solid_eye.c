/* Leaves out what needs the Solid Eye viewer. See solid_eye.h. */
#include "solid_eye.h"

#include "menu_pointer.h"
#include "recomp.h"

/* A list of rows, and a list inside a row: count, flags, cursor +8, rows +0xc.
 * A row is 16 bytes: flags +4, the list inside it +0xc. */
#define TURN_MENU 0x1b4u
#define LIST_ROWS 0xcu
#define ROW_BYTES 16u
#define ROW_FLAGS 4u
#define ROW_LIST 0xcu
#define ROW_KIND 6u                 /* these bits of the flags */
#define ROW_LEFT_OUT 2u             /* the cursor passes over it; 4 is a row to choose */
#define SYSTEM_ROW 4u
#define SYSTEM_ROWS 4u

/* What is drawn: a group for each row's words and arrow, and one for each row's black strip.
 * Groups have a place of their own, in sixteenths of a PSP pixel, in the high half of +0x34. */
#define NODE_WORDS 0x20bb8bu
#define NODE_STRIP 0x282da7u
#define NODE_FLAGS 0x14u
#define NODE_PLACE 0x34u
#define FLAG_SHOWN 0x00400000u
#define FLAG_CHANGED 0x00800000u
#define ROW_HEIGHT 16u

#define PLACE_THEATRE 3u
#define FROM_MENU 0x09a163e0u       /* where the menu between missions asks for its places */

#define LIST_DISPLAY 0x08a79890u    /* tasks: next, update +4 */
#define PAGE_UPDATE 0x089a6da8u
#define TASKS 128
#define PAGE_LONGEST 900            /* pictures; the one at the start takes some 650 */

#define GAME_STATE 0x089eca20u      /* points at what a save can bring back */
#define STATE_MODE 8u
#define MODE_SOLID 0x200u           /* the picture in 3D is on */

static void hide(uint32_t layout, uint32_t id) {
    uint32_t node = mga2_menu_node(layout, id), flags = node ? mga2_menu_read(node + NODE_FLAGS) : 0;
    if (flags & FLAG_SHOWN)
        mga2_menu_write(node + NODE_FLAGS, (flags & ~FLAG_SHOWN) | FLAG_CHANGED);
}

/* The rows below move up into its place. */
static void close_gap(uint32_t layout) {
    hide(layout, NODE_WORDS + SOLID_EYE_ROW);
    hide(layout, NODE_STRIP + SYSTEM_ROWS - 1u);
    for (uint32_t row = SOLID_EYE_ROW + 1u; row < SYSTEM_ROWS; row++) {
        uint32_t node = mga2_menu_node(layout, NODE_WORDS + row);
        uint32_t place = node ? mga2_menu_read(node + NODE_PLACE) : 0;
        uint32_t wanted = (place & 0xffffu) | (uint32_t)(-(int32_t)(ROW_HEIGHT * 16u)) << 16;
        if (!node || place == wanted) continue;
        mga2_menu_write(node + NODE_PLACE, wanted);
        mga2_menu_write(node + NODE_FLAGS, mga2_menu_read(node + NODE_FLAGS) | FLAG_CHANGED);
    }
}

uint32_t mga2_system_rows(void) {
    uint32_t turn = mga2_menu_turn();
    uint32_t rows = turn ? mga2_menu_read(mga2_menu_read(turn + TURN_MENU) + LIST_ROWS) : 0;
    uint32_t list = rows ? mga2_menu_read(rows + SYSTEM_ROW * ROW_BYTES + ROW_LIST) : 0;
    return list ? mga2_menu_read(list + LIST_ROWS) : 0;
}

static void mode_off(void) {
    uint32_t state = SOLID_EYE_SHOW ? 0 : mga2_menu_read(GAME_STATE);
    uint32_t mode = state ? mga2_menu_read(state + STATE_MODE) : 0;
    if (mode & MODE_SOLID) mga2_menu_write(state + STATE_MODE, mode & ~MODE_SOLID);
}

void mga2_solid_eye_step(void) {
    mode_off();
    uint32_t rows = SOLID_EYE_SHOW ? 0 : mga2_system_rows(), layout;
    if (!rows) return;
    uint32_t at = rows + SOLID_EYE_ROW * ROW_BYTES + ROW_FLAGS, flags = mga2_menu_read(at);
    if ((flags & ROW_KIND) != ROW_LEFT_OUT)
        mga2_menu_write(at, (flags & ~ROW_KIND) | ROW_LEFT_OUT);
    if ((layout = mga2_menu_turn_layout())) close_gap(layout);
}

/* With the mode on, a page can wait for a button. One that stays is shown, to be answered. */
int mga2_solid_eye_page(void) {
    static int pictures;
    uint32_t task = SOLID_EYE_SHOW ? 0 : mga2_menu_read(LIST_DISPLAY);
    for (int i = 0; task && task != LIST_DISPLAY && i < TASKS; i++, task = mga2_menu_read(task))
        if (mga2_menu_read(task + 4u) == PAGE_UPDATE) {
            if (pictures < PAGE_LONGEST) pictures++;
            return pictures < PAGE_LONGEST;
        }
    pictures = 0;
    return 0;
}

uint32_t mga2_solid_eye_places(uint32_t places) {
    return SOLID_EYE_SHOW ? places : places | 1u << PLACE_THEATRE;
}

void f_088a7de0_game(CpuState *s);
/* The game's routine that says which parts of it are NOT open to the player yet, a bit for each. */
void f_088a7de0(CpuState *s) {
    int menu = s->r[31] == FROM_MENU;
    f_088a7de0_game(s);
    if (menu) s->r[2] = mga2_solid_eye_places(s->r[2]);
}
