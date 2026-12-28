/* Mouse pointing for menus, cards and movement (USA v1.00).
 *
 * Everything happens by pressing buttons: the D-pad until the game's own cursor reaches what is
 * under the pointer, then Circle. Sounds, animations, limits and rules stay the game's. Two things
 * are written: the angle of the free camera, and a cursor that has far to go, which is put next
 * to its goal just before the game reads the press, so that it arrives in one step. What the game
 * then draws for the place it seems to come from is lent to it for that step. Nothing else is
 * written, and nothing is bought, sold or set by pointing. Positions come from the layout nodes
 * and camera the game draws with.
 *
 * Tasks: next +0, update function +4, previous +0x10, own handle +0x18 and +0x1c, layout +0x40.
 * A handle is (address >> 4) with a generation count above it.
 * Layouts: node count +0x54, node pointer table (from 1) +0x60. Nodes: id +0x10, flags +0x14,
 * inherited position +0x20; then rectangles have their origin at +0x30 and size at +0x34, and
 * other nodes their own offset at +0x34. All are pairs of 12.4 values. */
#include "menu_pointer.h"
#include "solid_eye.h"

#include "deck_find.h"

#include "free_camera.h"
#include "hud_place.h"
#include "map_pointer.h"
#include "map_view.h"
#include "recomp.h"
#include "ui.h"
#include "wheel.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define LIST_CONTROL 0x08a79780u
#define LIST_DISPLAY 0x08a79890u
#define LIST_SYSTEM 0x08a79670u

/* Title program */
#define MAIN_UPDATE 0x09a12b78u
#define MAIN_DISPLAY_UPDATE 0x09a13f38u
#define MAIN_STATE_PRESS_START 2u
#define MAIN_STATE_SELECT 6u
#define MAIN_STATE_DIFFICULTY 10u
#define MAIN_FIRST_ROW_NODE 0x8a2c6eu
#define MAIN_ROWS 7u
#define DIFFICULTY_FIRST_ROW_NODE 0x8a2c8eu

#define OPTIONS_UPDATE 0x09a182ecu
#define OPTIONS_ROW_UPDATE 0x09a19748u
#define OPTIONS_STATE_SELECT 2u
#define OPTIONS_ROW_NODE 0x8b3bf7u
#define OPTIONS_CURSOR 0xf8u
#define OPTIONS_ROW_HANDLES 0x78u   /* 8 bytes each */

/* The menu between missions: a column of icons on a wheel, the chosen one in the middle. */
#define WHEEL_UPDATE 0x09a1603cu
#define WHEEL_MOVING 0x48u          /* what is playing; the cursor follows when it is over */
#define WHEEL_MOVING_DOWN 0x2b70bbu
#define WHEEL_MOVING_UP 0xba77fbu
#define WHEEL_CURSOR 0x80u          /* halfword */
#define WHEEL_ABOVE_NODE 0x27ef1eu  /* the icons next to the one in the middle */
#define WHEEL_BELOW_NODE 0x27f71eu
#define WHEEL_STATE 0x86u           /* halfword */
#define WHEEL_STATE_SELECT 1
#define WHEEL_STATE_INSIDE 4        /* the icon chosen has its own screen */
#define WHEEL_COUNT 0xb0u
#define WHEEL_PLACES 0xb4u          /* what each icon is; some come later in the game */
#define WHEEL_MISSIONS 0u
#define WHEEL_DECK 1u
#define WHEEL_THEATRE 3u
#define WHEEL_OPTIONS 6u

#define DECK_UPDATE 0x09a14420u
#define DECK_VIEW 0x6390u           /* halfwords from here on */
#define DECK_TAB 0x6392u
#define DECK_ROW 0x6396u            /* index - top */
#define DECK_INDEX 0x6398u
#define DECK_TOP 0x639au
#define DECK_STATE 0x639cu
#define DECK_STATE_TABS 1
#define DECK_STATE_LIST 2
#define DECK_COUNTS 0x4cu           /* one for every two bytes of view */
#define DECK_ROWS 10
#define DECK_LIST_TABS 4            /* the first four edit the deck and count its cards */

#define THEATRE_UPDATE 0x09a19c60u
#define THEATRE_VIEW 0x29dau        /* halfwords from here on */
#define THEATRE_ROW 0x29e0u         /* index - top */
#define THEATRE_INDEX 0x29e2u
#define THEATRE_TOP 0x29e4u
#define THEATRE_COUNTS 0x4cu
#define THEATRE_STATE 0x29e6u

#define WHEEL_SHOP 2u
#define MISSIONS_UPDATE 0x09a17804u /* the mission map */
#define MISSIONS_AT 0xb4u           /* the place chosen now */
#define MISSIONS_LEVEL 0xb8u        /* and which of its extra missions */
#define MISSIONS_COUNT 0xbcu
#define MISSIONS_PLACES 0xc0u
#define MISSIONS_STATE 0x130cu      /* halfwords: the state, and whether it has just begun */
#define MISSIONS_STATE_PLACES 2
#define MISSIONS_STATE_ONE 3        /* seen from nearby, about to go there */
#define MISSIONS_WAIT 0x1310u       /* polls until it takes another press */
#define MISSIONS_ANGLE 0x1316u      /* halfword, in eighths of a turn */
#define MISSIONS_NEXT 0x1318u       /* the place where the story goes on */
#define MISSIONS_MODEL 0x1308u
#define MISSIONS_PICTURE 0x1330u    /* handle of the layout with the extra missions */
#define LAYOUT_KEEPS 0xcu           /* bit 0: an animation taken off is kept, by name, and not freed */
#define LAYOUT_MOVING 0xa8u         /* the running ones: next, name */
#define PLACE_SIZE 0x60u
#define PLACE_JOINT 4u
#define PLACE_BESIDE 8u             /* the places next to it, four ways, or -1 */
#define PLACE_LINES 0x20u           /* and what is drawn between them */
#define PLACE_OPEN 0x30u
#define PLACE_LEVELS 0x34u
#define PLACE_REACH 6000.0f         /* how far round its middle the pointer finds it */
#define FIRST_INSIDE 10             /* from here on the map shows the inside of the last building */
#define MAX_PLACES 32
#define VIEW_AND_PROJECTION 0x08ab38c0u
#define SHOP_UPDATE 0x09a1be1cu
#define SHOP_BUSY 0x48u             /* what is moving, or 0 */
#define SHOP_FLAGS 0xacu
#define SHOP_FLAG_DETAILS 0x10u
#define SHOP_LEVEL 0xb0u            /* until it is more than 0 there are only packs to buy */
#define SHOP_PACKS 0xb4u
#define SHOP_STATE 0xc8u
#define SHOP_STEP 0xd0u
#define SHOP_NEW_STEP 0xd2u
#define SHOP_TAB 0xd8u
#define SHOP_PACK 0xdcu
#define SHOP_CARD 0xe0u
#define SHOP_WAIT 0xfcu             /* pictures before the new cards can be left */
enum { SHOP_TABS = 2, SHOP_CHOOSE_PACK, SHOP_SINGLES, SHOP_SELL, SHOP_NEW_CARDS };
enum { SHOP_TAB_PACKS, SHOP_TAB_SINGLES, SHOP_TAB_SELL };
#define SELL_UPDATE 0x09a1e7a4u
#define SELL_VIEW 0x2c28u           /* halfwords from here on, as in the deck editor */
#define SELL_ROW 0x2c2eu
#define SELL_INDEX 0x2c30u
#define SELL_TOP 0x2c32u
#define SETTINGS_UPDATE 0x09a1f360u
#define SETTINGS_CURSOR 0xf8u

/* A box of text that asks for a yes or a no. */
#define QUESTION_UPDATE 0x0887f180u
#define DETAILS_UPDATE 0x0890e2d4u
#define DETAILS_KIND 231
#define DETAILS_PAGE 0x48u          /* and how many there are */
#define DETAILS_TITLE 0x60u           /* handle of its title's text */
#define QUESTION_THUMBS 0x23af29u

/* The equipment boxes at the top right, drawn in 3D but always in the same place. */
#define CHARACTER_SLOT_COLUMNS 0x3a8u   /* halfwords */
#define CHARACTER_SLOT_ROWS 0x3aau
#define SLOTS_LEFT 402.0f
#define SLOTS_TOP 4.0f
#define SLOT_WIDTH 37.0f
#define SLOT_HEIGHT 48.0f

/* The guide's list of subjects. */
#define GUIDE_UPDATE 0x089a5cc8u
#define GUIDE_COUNT 0x158u
#define GUIDE_CURSOR 0x15cu
#define GUIDE_OWN_CURSOR 0x160u     /* the one above is a copy */
#define GUIDE_TOP 0x164u
#define GUIDE_STATE 0x168u
#define GUIDE_STATE_LIST 3u
#define GUIDE_ROWS 11
#define GUIDE_ROW_TOP 40.0f
#define GUIDE_ROW_HEIGHT 20.0f

#define CHARACTER_HAND_COUNT 0xbcu  /* halfword; +4 points at {card, state} halfwords */
#define CARD_AVAILABLE 1u
#define MAX_TARGETS 16

/* A line of text with a thumb down for back and a thumb up for go: "OK?", "SELECT TARGET" */
#define PROMPT_UPDATE 0x089a4ce0u
#define PROMPT_PAIR_LEFT 0x75e555u
#define PROMPT_PAIR_CENTRE 0x75e556u
#define PROMPT_ONE_LEFT 0x521997u
#define PROMPT_ONE_CENTRE 0x521998u

#define TURN_MENU_UPDATE 0x08878e30u
#define TURN_MENU_FIRST_NODE 0x64219au
#define TURN_SUBMENU_FIRST_NODE 0x6421bau
#define TURN_MENU_ROWS 6u
/* Halfwords: the turn's own cursors. The menu has copies, set once the turn has moved them. */
#define TURN_MENU_CURSOR 0x089ed600u
#define TURN_SUBMENU_CURSOR 0x089ed59cu
#define GUIDE_KIND 210
#define GUIDE_PAGE_KIND 211
#define TURN_MENU_KIND 100          /* the submenu is the next one */

#define HAND_LIST_UPDATE 0x08888514u
#define HAND_SLOT_NODE 0x2b7c8du    /* one every 2 */
#define HAND_SLOTS 6u
#define TURN_HAND_CHOICE 0x1bdu     /* byte: 0 use, 1 move; kept from one card to the next */
#define HAND_LIST_CARDS 0x9cu       /* halfwords: which card is in each place */
#define HAND_LIST_AWAY 0x44u        /* 0 once the cards are there */
#define HAND_LIST_OPENING 0xb4u     /* what moves while they come up or leave */
#define HAND_LIST_SHOWN 0xb8u       /* the place shown as chosen, some pictures after the cursor */
#define HAND_LIST_CHOICES 0xbcu     /* halfword: how many things can be done with this one */
#define CARDS 0x08a910d4u           /* the game's table of cards */
#define CARD_BYTES 0x34u
#define CARD_KIND 0xeu              /* halfword */

/* The cards of the first game, in the title's code: questions, and a list like the deck's */
#define FIRST_GAME_UPDATE 0x09a17914u
#define FIRST_GAME_COUNT 0x4cu
#define FIRST_GAME_ROW 0x6148u      /* index - top */
#define FIRST_GAME_INDEX 0x614au
#define FIRST_GAME_TOP 0x614cu
#define FIRST_GAME_STATE 0x614eu    /* 3 is the list, also behind "Do you want this card?" */
#define FIRST_GAME_STATE_LIST 3
#define FIRST_GAME_ASKING 0x6152u
#define DIALOGUE_UPDATE 0x0891e080u /* exists while someone is talking */

/* "SELECT TARGET BLOCK": squares to aim at, which are not always next to each other */
#define AREA_UPDATE 0x08865bc4u
#define AREA_COUNT 0x44u
#define AREA_TILES 0x48u
#define AREA_COLOURS 0x4cu          /* of each square, */
#define AREA_CURSOR 0x50u
#define AREA_COLOUR 0x54u           /* and of the one marked, before it was */
#define AREA_PICTURE 0x40u          /* +0xb0: four corners of 0x14 bytes each, colour first at +4 */
#define MAX_AREA 250

#define NODE_HIDDEN 0x10000000u
#define NODE_RECT 2u

#define MAX_SPOTS 40
#define PRESS_POLLS 3
#define GAP_POLLS 2
#define UNREAD_POLLS 40             /* longest wait for the game to read the pad */
#define STEP_TIMEOUT 12             /* polls for the game's cursor to answer a D-pad press */
#define REST 4.0f                   /* a menu that opens under the pointer waits for it to move */
#define CALM_POLLS 20               /* one right click opens the turn menu or closes it, not both */
#define WHEEL_REST 15               /* polls after which the wheel is turned anew */
#define SWING_POLLS 3               /* on one thing before a view that moves is moved to it */
#define SWING_POLLS_AFTER 10        /* and once it has moved, as it brings others to the pointer */
#define SWING_LEAVE 8.0f            /* the pointer has left what it chose */
#define MAX_WRITES 8
#define SCROLL_POLLS 8               /* between rows while pointing past the end of a list */

/* What a click does once the cursor is there. SCROLL lies past the end of a list. */
enum { CONFIRM, PIN, PRESS, SCROLL };

typedef struct {
    Row area;
    int list;                       /* which cursor reaches it, or -1 for PRESS */
    int index;
    int action;
    uint32_t button;                /* for PRESS */
    int choice;                     /* what to do with a card: 0 nothing special, or one of these */
    int row;                        /* 1 + where the second cursor has to be as well, or 0 */
} Spot;

enum { USE_CARD = 1, MOVE_WITH_CARD };

typedef struct {
    int cursor;
    uint32_t back, forward;
    uint32_t at;                    /* where the game keeps it, if it may be moved there, or 0 */
    int bytes;
    uint32_t row_at;                /* halfword that goes with it: its row on the screen, or 0 */
    int around;                     /* how many there are, if it goes round from last to first */
    void (*lend)(uint32_t task, int from, int beside, int goal);
} List;

typedef struct {
    uint32_t task;                  /* 0: no pointing here, a click is just Circle */
    int kind;
    int ready;                      /* taking input now, not animating */
    uint32_t turn;                  /* set while choosing a square to walk to */
    uint32_t facing;                /* set while turning on the spot */
    uint32_t area;                  /* set while choosing a square to aim at */
    uint32_t missions;              /* set while choosing a place on the mission map */
    int look;                       /* set while looking round the map */
    int swings;                     /* the view moves with the cursor, under the pointer */
    uint32_t elsewhere;             /* button for a click on nothing in particular */
    List lists[2];
    Spot spots[MAX_SPOTS];
    int count;
} Screen;

typedef struct {
    uint32_t at, value, old;
    int bytes;
    int lent;                       /* put back once the game has used it */
} Write;

typedef struct {
    uint32_t task;
    int kind;
    int hover;                      /* follow the pointer until the cursor is under it */
    float rest_x, rest_y;           /* the pointer when this screen came up */
    float last_x, last_y;           /* and at the poll before this one */
    int resting;                    /* and it has hardly moved since */
    int passed;                     /* 1 + a row the game skips, as it is unavailable */
    int pressed_on;                 /* where the left button went down: on something, and what */
    uint32_t pressed_task;
    int pressed_kind;
    Row pressed_area;
    int handles_left, handles_right;    /* they are bound to Circle and Cross */
    int calm;                       /* polls until the turn menu may be opened or closed again */
    int wheel_rest;
    int click;                      /* a click is waiting to be carried out */
    Spot target;
    uint32_t press;                 /* button held down now */
    uint32_t last;                  /* button released last */
    uint32_t asked;                 /* the one the writes below are for */
    int polls;                      /* left of the press, or of the gap when press is 0 */
    int unread;                     /* polls spent waiting for the game to notice */
    int list;                       /* cursor being moved by the press, or -1 */
    int from;
    int goal;                       /* the row that press was for */
    Write writes[MAX_WRITES];       /* to do just before the game reads that press */
    int write_count;
    int written;
    int jump_to;                    /* where they put the cursor */
    int jumped_from;                /* 1 + where it was before that */
    uint32_t answer_at, answer_was; /* the game has drawn its step once this has changed */
    uint32_t no_jump;               /* one that did not answer to that: step there */
    int waited;
    int scroll;                     /* polls until the list moves on by another row */
    int confirm;                    /* Circle was seen at "Press Start" */
    int dragging;                   /* the button went down over the map, not on something */
    float drag_x, drag_y;
    int turning;                    /* the view, with the right button */
    int pointing;                   /* the mouse was used last, not a key or a controller */
    int swung;                      /* a view that moves: this pointer has moved it, */
    int stays;                      /* and has not left the place it did that from */
    int pressed_stays;              /* so for the button too */
    float swung_x, swung_y;
    int over, over_polls;           /* 1 + what the pointer is on in such a view, and how long */
    int only_pointed;               /* the click being carried out is only pointing */
} Drive;

static Drive s_drive;

static uint32_t find_task(uint32_t list, uint32_t update) {
    uint32_t task = rd(list);
    for (int i = 0; i < 128 && task && task != list; i++) {
        if (rd(task + 4u) == update && rd(task + 0x18u) << 4 >> 4 == task >> 4)
            return task;
        task = rd(task);
    }
    return 0;
}

/* Is the screen being pointed at still there? */
static int find_task_again(void) {
    uint32_t task = s_drive.task, handle = rd(task + 0x18u);
    return task && (handle << 4 >> 4 == task >> 4 || rd(task + 0x14u) == TURN_UPDATE);
}

static uint32_t from_handle(uint32_t at) {
    uint32_t object = rd(at) << 4;
    return object && rd(object + 0x18u) == rd(at) && rd(object + 0x1cu) == rd(at + 4u)
               ? object : 0;
}

static uint32_t visible_node(uint32_t layout, uint32_t id) {
    uint32_t node = mga2_menu_node(layout, id);
    return node && rd(node + 0x14u) & NODE_HIDDEN ? 0 : node;
}

static int node_rect(uint32_t layout, uint32_t id, Row *row) {
    uint32_t node = visible_node(layout, id);
    if (!node || (rd(node + 0x14u) & 15u) != NODE_RECT) return 0;
    uint32_t base = rd(node + 0x20u);
    uint32_t origin = rd(node + 0x30u);
    uint32_t size = rd(node + 0x34u);
    row->left = fixed(base, 0) + fixed(origin, 0);
    row->top = fixed(base, 1) + fixed(origin, 1);
    row->right = row->left + fixed(size, 0);
    row->bottom = row->top + fixed(size, 1);
    mga2_hud_place_seen(layout, &row->left, &row->top, &row->right, &row->bottom);
    return row->right > row->left && row->bottom > row->top;
}

/* A node that only has a position, with a size known from the artwork. */
static int node_place(uint32_t layout, uint32_t id, float width, float height, Row *row) {
    uint32_t node = visible_node(layout, id);
    if (!node) return 0;
    row->left = fixed(rd(node + 0x20u), 0) + fixed(rd(node + 0x34u), 0);
    row->top = fixed(rd(node + 0x20u), 1) + fixed(rd(node + 0x34u), 1);
    row->right = row->left + width;
    row->bottom = row->top + height;
    mga2_hud_place_seen(layout, &row->left, &row->top, &row->right, &row->bottom);
    return 1;
}

static Spot *add_spot(Screen *screen, int list, int index, int action) {
    Spot *spot = &screen->spots[screen->count < MAX_SPOTS ? screen->count : MAX_SPOTS - 1];
    memset(spot, 0, sizeof(*spot));
    spot->list = list;
    spot->index = index;
    spot->action = action;
    return spot;
}

static void keep_spot(Screen *screen) {
    if (screen->count < MAX_SPOTS) screen->count++;
}

static void set_list(Screen *screen, int list, int cursor, uint32_t back, uint32_t forward) {
    screen->lists[list].cursor = cursor;
    screen->lists[list].back = back;
    screen->lists[list].forward = forward;
}

/* This list's cursor is all there is to it: the game works out the rest when a press moves it. */
static void may_jump(Screen *screen, int list, uint32_t at, int bytes) {
    screen->lists[list].at = at;
    screen->lists[list].bytes = bytes;
}

/* The same for a list whose cursor is only a copy of the halfword that counts. The copy follows
 * once the game has moved that. */
static void may_jump_copied(Screen *screen, int list, uint32_t at) {
    int jumped = s_drive.jumped_from && s_drive.kind == screen->kind;
    if (!jumped && rd16(at) != screen->lists[list].cursor) return;
    screen->lists[list].cursor = rd16(at);
    may_jump(screen, list, at, 2);
}

static void put(uint32_t at, int bytes, uint32_t value) {
    if (readable(at, (uint32_t)bytes)) memcpy(g_mem + (at - 0x08000000u), &value, (size_t)bytes);
}

static uint32_t get(uint32_t at, int bytes) {
    uint32_t value = 0;
    if (readable(at, (uint32_t)bytes)) memcpy(&value, g_mem + (at - 0x08000000u), (size_t)bytes);
    return value;
}

static void plan(uint32_t at, int bytes, uint32_t value, int lent) {
    if (s_drive.write_count >= MAX_WRITES) return;
    Write *write = &s_drive.writes[s_drive.write_count++];
    write->at = at;
    write->bytes = bytes;
    write->value = value;
    write->lent = lent;
}

/* Put back what was written: all of it, or only what was lent. */
static void take_back(int all) {
    if (!s_drive.written || !find_task_again()) return;
    for (int i = s_drive.write_count - 1; i >= 0; i--) {
        Write *write = &s_drive.writes[i];
        if (write->bytes && (all || write->lent)) put(write->at, write->bytes, write->old);
        if (all || write->lent) write->bytes = 0;
    }
}

static void add_button(Screen *screen, Row area, uint32_t button) {
    Spot *spot = add_spot(screen, -1, 0, PRESS);
    spot->area = area;
    spot->button = button;
    keep_spot(screen);
}

/* A plain list of rows. Pointing just past either end scrolls it, so no wheel is needed. */
typedef struct {
    float left, right, top, height;
    int first, shown, count;
} Table;

static void add_table(Screen *screen, const Table *table) {
    int last = table->first + table->shown;
    if (last > table->count) last = table->count;
    float bottom = table->top + table->height * (float)(last - table->first);
    for (int i = table->first - 1; i <= last; i++) {
        int scroll = i < table->first || i == last;
        if (i < 0 || i >= table->count) continue;
        Row area = {table->left, i < table->first ? table->top - table->height : bottom,
                    table->right, i < table->first ? table->top : 272.0f};
        if (!scroll) {
            area.top = table->top + table->height * (float)(i - table->first);
            area.bottom = area.top + table->height;
        }
        add_spot(screen, 0, i, scroll ? SCROLL : CONFIRM)->area = area;
        keep_spot(screen);
    }
}

/* The title program is an overlay: check that its code is loaded, not another stage's. */
static int main_code_loaded(void) {
    return rd(MAIN_UPDATE) == 0x27bdfff0u && rd(MAIN_UPDATE + 8u) == 0x3c0208aau &&
           rd(0x09a1304cu) == 0x32220800u && rd(0x09a13104u) == 0x8e03004cu &&
           rd(0x09a13110u) == 0x00431023u;
}

static int options_code_loaded(void) {
    return rd(OPTIONS_UPDATE) == 0x27bdffe0u && rd(OPTIONS_UPDATE + 12u) == 0x2484004cu &&
           rd(0x09a184c0u) == 0x8e620048u && rd(0x09a184dcu) == 0x8e6300f8u;
}

/* Rows with consecutive node ids. Rows after the last one are hidden. */
static int add_rows(Screen *screen, uint32_t layout, uint32_t first, uint32_t limit) {
    int added = 0;
    for (uint32_t i = 0; i < limit; i++) {
        if (first == TURN_SUBMENU_FIRST_NODE && i == SOLID_EYE_ROW && !SOLID_EYE_SHOW) continue;
        if (!node_rect(layout, first + i, &add_spot(screen, 0, (int)i, CONFIRM)->area)) break;
        keep_spot(screen);
        added++;
    }
    return added;
}

static int read_main_menu(Screen *screen) {
    uint32_t task, display;
    if (!main_code_loaded() || !(task = find_task(LIST_CONTROL, MAIN_UPDATE)) ||
        !(display = find_task(LIST_DISPLAY, MAIN_DISPLAY_UPDATE)))
        return 0;
    uint32_t state = rd(task + 0x48u);
    uint32_t layout = rd(display + 0x40u);
    if (state == MAIN_STATE_SELECT) {
        uint32_t missing = rd(task + 0x4cu);    /* rows left off the end */
        uint32_t cursor = rd(task + 0x54u);
        if (missing >= MAIN_ROWS || cursor >= MAIN_ROWS - missing ||
            add_rows(screen, layout, MAIN_FIRST_ROW_NODE, MAIN_ROWS - missing) !=
                (int)(MAIN_ROWS - missing))
            return 0;
        set_list(screen, 0, (int)cursor, BUTTON_UP, BUTTON_DOWN);
        may_jump(screen, 0, task + 0x54u, 4);
    } else if (state == MAIN_STATE_DIFFICULTY) {
        uint32_t cursor = rd(task + 0x5cu);
        int rows = add_rows(screen, layout, DIFFICULTY_FIRST_ROW_NODE, 4);
        if (!rows || cursor >= (uint32_t)rows) return 0;
        set_list(screen, 0, (int)cursor, BUTTON_UP, BUTTON_DOWN);
        may_jump(screen, 0, task + 0x5cu, 4);
    } else if (state == MAIN_STATE_PRESS_START) {
        screen->elsewhere = BUTTON_START;
    } else {
        return 0;
    }
    screen->task = task;
    screen->kind = (int)state;
    screen->ready = 1;
    return 1;
}

uint32_t mga2_menu_node(uint32_t layout, uint32_t id) {
    uint32_t count = rd(layout + 0x54u);
    uint32_t table = rd(layout + 0x60u);
    if (!table || count > 1024u) return 0;
    for (uint32_t i = 1; i <= count; i++) {
        uint32_t node = rd(table + i * 4u);
        if (node && rd(node + 0x10u) == id) return node;
    }
    return 0;
}

uint32_t mga2_menu_read(uint32_t address) {
    return rd(address);
}

void mga2_menu_write(uint32_t address, uint32_t value) {
    if (readable(address, 4)) memcpy(g_mem + (address - 0x08000000u), &value, 4);
}

int mga2_menu_main(MainMenu *menu) {
    uint32_t display;
    if (!g_mem || !main_code_loaded() ||
        !(display = find_task(LIST_DISPLAY, MAIN_DISPLAY_UPDATE)) ||
        !(menu->layout = rd(display + 0x40u)))
        return 0;
    menu->display = display;
    menu->task = find_task(LIST_CONTROL, MAIN_UPDATE);
    menu->choosing = menu->task && rd(menu->task + 0x48u) == MAIN_STATE_SELECT;
    return 1;
}

int mga2_menu_on_link(void) {
    uint32_t task;
    return g_mem && main_code_loaded() && (task = find_task(LIST_CONTROL, MAIN_UPDATE)) != 0 &&
           rd(task + 0x48u) == MAIN_STATE_SELECT && rd(task + 0x4cu) == 0 &&
           rd(task + 0x54u) == MAIN_ROWS - 1u;
}

/* The game puts out the rows on either side of the one it lights, so for that step the row that
 * is lit now stands in for the one next to the goal. */
static void lend_options(uint32_t task, int from, int beside, int goal) {
    uint32_t table = task + OPTIONS_ROW_HANDLES;
    (void)goal;
    for (uint32_t half = 0; half < 8u; half += 4u) {
        uint32_t lit = table + (uint32_t)from * 8u + half;
        uint32_t next = table + (uint32_t)beside * 8u + half;
        plan(next, 4, rd(lit), 1);
        plan(lit, 4, rd(next), 1);
    }
    s_drive.answer_at = task + OPTIONS_CURSOR;
}

static int read_options(Screen *screen) {
    uint32_t task;
    if (!options_code_loaded() || !(task = find_task(LIST_DISPLAY, OPTIONS_UPDATE)) ||
        rd(task + 0x100u) != OPTIONS_STATE_SELECT)
        return 0;
    uint32_t count = rd(task + 0x10cu);
    uint32_t cursor = rd(task + OPTIONS_CURSOR);
    if (!count || count > 8u || cursor >= count) return 0;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t row = from_handle(task + 0x78u + i * 8u);
        if (!row || rd(row + 4u) != OPTIONS_ROW_UPDATE ||
            !node_rect(rd(row + 0x40u), OPTIONS_ROW_NODE,
                       &add_spot(screen, 0, (int)i, CONFIRM)->area))
            return 0;
        keep_spot(screen);
    }
    set_list(screen, 0, (int)cursor, BUTTON_UP, BUTTON_DOWN);
    may_jump(screen, 0, task + OPTIONS_CURSOR, 4);
    screen->lists[0].lend = lend_options;
    screen->task = task;
    screen->ready = rd(task + 0x48u) == 0;      /* nonzero while a transition plays */
    return 1;
}

static int read_turn_menu(Screen *screen, uint32_t turn) {
    uint32_t menu = find_task(LIST_DISPLAY, TURN_MENU_UPDATE);
    if (!menu) return 0;
    uint32_t layout = rd(menu + 0x40u);
    int submenu = add_rows(screen, layout, TURN_SUBMENU_FIRST_NODE, TURN_MENU_ROWS) > 0;
    if (!submenu && !add_rows(screen, layout, TURN_MENU_FIRST_NODE, TURN_MENU_ROWS)) return 0;
    uint32_t cursor = rd(menu + (submenu ? 0x50u : 0x48u));
    if (cursor >= TURN_MENU_ROWS) return 0;
    screen->task = turn;
    screen->kind = submenu ? TURN_MENU_KIND + 1 : TURN_MENU_KIND;
    set_list(screen, 0, (int)cursor, BUTTON_UP, BUTTON_DOWN);
    if (turn && rd16(turn + TURN_STATE) == STATE_MENU)
        may_jump_copied(screen, 0, submenu ? TURN_SUBMENU_CURSOR : TURN_MENU_CURSOR);
    screen->ready = 1;
    return 1;
}

/* The thumbs under a prompt, or a lone back arrow. Returns how many there are. */
static int add_prompt(Screen *screen, uint32_t prompt) {
    uint32_t layout = rd(prompt + 0x40u);
    Row area;
    if (node_place(layout, PROMPT_PAIR_LEFT, 32, 16, &area) ||
        node_place(layout, PROMPT_PAIR_CENTRE, 32, 16, &area)) {
        add_button(screen, area, BUTTON_CROSS);
        area.left += 32;
        area.right += 32;
        add_button(screen, area, BUTTON_CIRCLE);
        return 2;
    }
    if (node_place(layout, PROMPT_ONE_LEFT, 32, 16, &area) ||
        node_place(layout, PROMPT_ONE_CENTRE, 32, 16, &area)) {
        add_button(screen, area, BUTTON_CROSS);
        return 1;
    }
    return 0;
}

static uint32_t current_turn(void);

static int read_hand(Screen *screen, uint32_t turn) {
    uint32_t character = rd(turn + TURN_CHARACTER);
    uint32_t list = from_handle(turn + TURN_HAND_LIST);
    if (!character || !list || rd(list + 4u) != HAND_LIST_UPDATE) return 0;
    uint32_t layout = rd(list + 0x40u);
    uint32_t cards = rd(character + CHARACTER_HAND_COUNT + 4u);
    int count = rd16(character + CHARACTER_HAND_COUNT);
    for (int i = 0; i < count && i < (int)HAND_SLOTS; i++) {
        if (rd16(cards + (uint32_t)i * 4u + 2u) != (int)CARD_AVAILABLE) continue;
        Spot *spot = add_spot(screen, 0, i, CONFIRM);
        if (!node_place(layout, HAND_SLOT_NODE + (uint32_t)i * 2u, 64, 74, &spot->area))
            continue;
        if (rd16(turn + TURN_STATE) == STATE_HAND) spot->choice = USE_CARD;
        keep_spot(screen);
    }
    if (!screen->count) return 0;
    uint32_t prompt = find_task(LIST_CONTROL, PROMPT_UPDATE);
    if (prompt) add_prompt(screen, prompt);     /* "2 LEFT" to discard, "REST ZERO" */
    set_list(screen, 0, (int8_t)rd8(turn + TURN_HAND_CURSOR), BUTTON_LEFT, BUTTON_RIGHT);
    may_jump(screen, 0, turn + TURN_HAND_CURSOR, 1);
    set_list(screen, 1, rd8(turn + TURN_HAND_CHOICE), BUTTON_UP, BUTTON_DOWN);
    screen->task = turn;
    screen->kind = rd16(turn + TURN_STATE);
    screen->ready = 1;
    return 1;
}

/* What the card under the cursor can be used for (its kind, or 0) and whether to move with it. */
static uint32_t card_choices(uint32_t turn, int *use, int *move) {
    uint32_t list = from_handle(turn + TURN_HAND_LIST);
    int place = (int8_t)rd8(turn + TURN_HAND_CURSOR);
    *use = *move = 0;
    if (!list || rd(list + 4u) != HAND_LIST_UPDATE || place < 0 || place >= (int)HAND_SLOTS)
        return 0;
    int card = rd16(list + HAND_LIST_CARDS + (uint32_t)place * 2u);
    if (card < 0) return 0;
    *use = rd16(CARDS + (uint32_t)card * CARD_BYTES + CARD_KIND);
    *move = !*use || rd16(list + HAND_LIST_CHOICES) > 1;
    return list;
}

int mga2_menu_hand(HandCard *card) {
    uint32_t turn = g_mem ? current_turn() : 0;
    uint32_t list = turn ? from_handle(turn + TURN_HAND_LIST) : 0;
    int state = turn ? rd16(turn + TURN_STATE) : 0, use, move;
    Row area;
    memset(card, 0, sizeof(*card));
    if (!list || rd(list + 4u) != HAND_LIST_UPDATE) return 0;
    card->layout = rd(list + 0x40u);
    card->mouse = s_drive.handles_left && s_drive.handles_right;
    /* The guide, for one, opens over it without a change of state. */
    if (s_drive.task != turn || s_drive.kind != state) return 1;
    if ((state != STATE_HAND && state != STATE_DISCARD) || !card_choices(turn, &use, &move))
        return 1;
    /* not before the cards are up, or over the card before this one */
    if (rd(list + HAND_LIST_AWAY) || rd(list + HAND_LIST_OPENING) ||
        (state == STATE_HAND && rd(list + HAND_LIST_SHOWN) != rd8(turn + TURN_HAND_CURSOR)))
        return 1;
    if (!node_place(card->layout, HAND_SLOT_NODE + (uint32_t)rd8(turn + TURN_HAND_CURSOR) * 2u, 64,
                    74, &area))
        return 1;
    card->left = area.left;
    card->right = area.right;
    card->top = area.top;
    static const char *const uses[] = {NULL, "EQUIP", "USE", "ATTACH"};
    card->use = state == STATE_DISCARD ? "DISCARD" : use > 0 && use < 4 ? uses[use] : NULL;
    card->move = state == STATE_HAND && move;
    return 1;
}

/* A yes or no under a box of text. Nothing else on the screen answers it. */
static int read_question(Screen *screen) {
    uint32_t box = find_task(LIST_CONTROL, QUESTION_UPDATE);
    Row area;
    if (!box) box = find_task(LIST_DISPLAY, QUESTION_UPDATE);
    if (!box || !node_place(rd(box + 0x40u), QUESTION_THUMBS, 32, 16, &area)) return 0;
    add_button(screen, area, BUTTON_CROSS);
    area.left += 32;
    area.right += 32;
    add_button(screen, area, BUTTON_CIRCLE);
    screen->task = box;
    /* about the first game: a click anywhere goes on, but does not take a card */
    uint32_t first = find_task(LIST_SYSTEM, FIRST_GAME_UPDATE);
    if (first && rd16(first + FIRST_GAME_STATE) != FIRST_GAME_STATE_LIST)
        screen->elsewhere = BUTTON_CIRCLE;
    screen->kind = 230;
    screen->ready = 1;
    return 1;
}

/* All about a card, in a window over everything else. */
static int read_details(Screen *screen) {
    uint32_t window = find_task(LIST_CONTROL, DETAILS_UPDATE);
    if (!window) return 0;
    /* the window is lower in the deck editor than in a mission; its title says where it is */
    uint32_t title = (rd(window + DETAILS_TITLE) & 0x0fffffffu) << 4;
    int down = 0;
    if (title >= 0x08800000u && title < 0x0a000000u) down = (int)rd(title + 0x64u) - 23;
    if (down < 0 || down > 38) down = 0;
    const float top = 212.0f + (float)down, bottom = 234.0f + (float)down;
    const Row back = {152, top, 192, bottom}, before = {412, top, 436, bottom},
              after = {450, top, 474, bottom};
    uint32_t page = rd(window + DETAILS_PAGE), pages = rd(window + DETAILS_PAGE + 4u);
    add_button(screen, back, BUTTON_CROSS);
    if (page) add_button(screen, before, BUTTON_LEFT);
    if (page + 1 < pages) add_button(screen, after, BUTTON_RIGHT);
    screen->task = window;
    screen->kind = DETAILS_KIND;
    screen->ready = 1;
    return 1;
}

static int intermission_code_loaded(void) {
    return rd(0x09a12aecu) == 0x8c8363e4u && rd(0x09a12b34u) == 0x96026396u &&
           rd(WHEEL_UPDATE) == 0x27bdfff0u && rd(0x09a1786cu) == 0x8523130cu;
}

/* The buttons named in the bottom right corner. */
static void add_footer(Screen *screen, int info) {
    static const Row circle = {448, 256, 480, 272}, cross = {416, 256, 448, 272},
                     square = {384, 256, 416, 272};
    add_button(screen, circle, BUTTON_CIRCLE);
    add_button(screen, cross, BUTTON_CROSS);
    if (info) add_button(screen, square, BUTTON_SQUARE);
}

/* The cards of the first game, one of which can be taken along. */
static int read_first_game(Screen *screen) {
    uint32_t task = find_task(LIST_SYSTEM, FIRST_GAME_UPDATE);
    if (!task || rd16(task + FIRST_GAME_STATE) != FIRST_GAME_STATE_LIST ||
        rd16(task + FIRST_GAME_ASKING))
        return 0;
    int at = rd16(task + FIRST_GAME_INDEX);
    Table table = {144, 472, 72, 16, rd16(task + FIRST_GAME_TOP), 10,
                   rd16(task + FIRST_GAME_COUNT)};
    if (table.count < 1 || at < 0 || at >= table.count) return 0;
    add_table(screen, &table);
    for (int i = 0; i < screen->count; i++) {
        Spot *spot = &screen->spots[i];
        if (spot->action == SCROLL && spot->area.bottom > 256) spot->area.bottom = 256;
    }
    set_list(screen, 0, at, BUTTON_UP, BUTTON_DOWN);
    may_jump(screen, 0, task + FIRST_GAME_INDEX, 2);
    screen->lists[0].row_at = task + FIRST_GAME_ROW;
    add_footer(screen, 0);
    screen->task = task;
    screen->kind = 232;
    screen->ready = 1;
    return 1;
}

/* The deck editor: tabs along the top, then a list of cards. In a deck, the count at the end
 * of the row is changed with left and right. */
static int read_deck(Screen *screen) {
    static const float tab_x[7] = {48, 88, 128, 168, 216, 256, 296};
    uint32_t deck = find_task(LIST_SYSTEM, DECK_UPDATE);
    if (!deck) deck = find_task(LIST_SYSTEM, DECK_FIND_UPDATE);
    if (!deck) return 0;
    int state = rd16(deck + DECK_STATE), tab = rd16(deck + DECK_TAB);
    if (tab > 6) return 0;
    screen->task = deck;
    screen->kind = 240 + state;
    screen->ready = 1;
    if (state == DECK_STATE_TABS) {
        for (int i = 0; i < 7; i++) {
            Row area = {tab_x[i], 20, tab_x[i] + 32, 52};
            add_spot(screen, 0, i, CONFIRM)->area = area;
            keep_spot(screen);
        }
        set_list(screen, 0, tab, BUTTON_LEFT, BUTTON_RIGHT);
        may_jump(screen, 0, deck + DECK_TAB, 2);
        Row below = {0, 72, 480, 256};      /* the list, still greyed out: open it */
        add_button(screen, below, BUTTON_CIRCLE);
        add_footer(screen, 0);
        return 1;
    }
    if (state != DECK_STATE_LIST) return 0;
    int view = rd16(deck + DECK_VIEW), at = rd16(deck + DECK_INDEX);
    Table table = {144, 472, 72, 16, rd16(deck + DECK_TOP), DECK_ROWS, 0};
    if (view > 16) return 0;
    table.count = rd16(deck + DECK_COUNTS + (uint32_t)view * 2u);
    if (table.count < 1 || at >= table.count) return 0;
    add_table(screen, &table);
    for (int i = 0; i < screen->count; i++) {
        Spot *spot = &screen->spots[i];
        /* Circle leaves a deck and offers to save it, so a click there only picks a card. */
        if (tab < DECK_LIST_TABS && spot->action == CONFIRM) spot->action = PIN;
        if (spot->action == SCROLL && spot->area.bottom > 256) spot->area.bottom = 256;
    }
    set_list(screen, 0, at, BUTTON_UP, BUTTON_DOWN);
    may_jump(screen, 0, deck + DECK_INDEX, 2);
    screen->lists[0].row_at = deck + DECK_ROW;
    if (tab < DECK_LIST_TABS) {
        float top = table.top + 16.0f * (float)(at - table.first);
        Row left = {400, top, 420, top + 16}, right = {452, top, 472, top + 16};
        add_button(screen, left, BUTTON_LEFT);
        add_button(screen, right, BUTTON_RIGHT);
    }
    for (int i = 0; i < 7; i++) {   /* the tabs again: back to choosing one */
        Row area = {tab_x[i], 20, tab_x[i] + 32, 52};
        add_button(screen, area, BUTTON_CROSS);
    }
    add_footer(screen, 1);
    return 1;
}

/* The cards that can be sold: the list of the deck editor, with the number to sell in each row. */
static int read_sell_list(Screen *screen) {
    uint32_t list = find_task(LIST_SYSTEM, SELL_UPDATE);
    int view = list ? rd16(list + SELL_VIEW) : 17, at = rd16(list + SELL_INDEX);
    if (view > 16) return 0;
    Table table = {144, 472, 72, 16, rd16(list + SELL_TOP), DECK_ROWS,
                   rd16(list + DECK_COUNTS + (uint32_t)view * 2u)};
    if (table.count < 1 || at >= table.count) return 0;
    add_table(screen, &table);
    for (int i = 0; i < screen->count; i++) {
        Spot *spot = &screen->spots[i];
        if (spot->action == CONFIRM) spot->action = PIN;    /* Circle sells all that was picked */
        if (spot->action == SCROLL && spot->area.bottom > 256) spot->area.bottom = 256;
    }
    set_list(screen, 0, at, BUTTON_UP, BUTTON_DOWN);
    may_jump(screen, 0, list + SELL_INDEX, 2);
    screen->lists[0].row_at = list + SELL_ROW;
    float top = table.top + 16.0f * (float)(at - table.first);
    Row less = {400, top, 420, top + 16}, more = {452, top, 472, top + 16};
    add_button(screen, less, BUTTON_LEFT);
    add_button(screen, more, BUTTON_RIGHT);
    return 1;
}

/* The card shop: buy or sell, then packs or single cards, then the things themselves. Those are
 * bought at once and without a question, so only a click right on one does that. */
static int read_shop(Screen *screen) {
    static const float tab_x[4] = {48, 88, 136, 176};       /* buy, sell; packs, singles */
    uint32_t shop = find_task(LIST_SYSTEM, SHOP_UPDATE);
    int state = shop ? rd16(shop + SHOP_STATE) : 0, more = (int)rd(shop + SHOP_LEVEL) > 0;
    int step = rd16(shop + SHOP_STEP), tab = (int)rd(shop + SHOP_TAB);
    if (state < SHOP_TABS || state > SHOP_NEW_CARDS || tab < 0 || tab > SHOP_TAB_SELL) return 0;
    int packs = (int)rd(shop + SHOP_PACKS), pack = (int)rd(shop + SHOP_PACK);
    int card = (int)rd(shop + SHOP_CARD);
    const Row circle = {448, 256, 480, 272}, middle = {416, 256, 448, 272},
              left = {384, 256, 416, 272}, below = {0, 56, 480, 256};
    screen->task = shop;
    screen->ready = !rd(shop + SHOP_BUSY) && !(rd(shop + SHOP_FLAGS) & SHOP_FLAG_DETAILS);
    if (state == SHOP_NEW_CARDS)
        screen->ready &= step == 1 && !rd16(shop + SHOP_NEW_STEP) && (int)rd(shop + SHOP_WAIT) <= 1;
    else if (state != SHOP_TABS)
        screen->ready &= step == 0;
    /* A click while something is still moving, such as the pack that opens, is not for what
     * comes after that. */
    screen->kind = 260 + state * 4 + (state == SHOP_TABS ? step : 0) + (screen->ready ? 0 : 2);
    for (int i = 0; i < (more ? 4 : 1) && state != SHOP_NEW_CARDS; i++) {
        Row area = {tab_x[i], 20, tab_x[i] + 32, 52};
        if (state == SHOP_TABS && (step == 1) == (i >= 2)) {
            add_spot(screen, 0, i & 1, CONFIRM)->area = area;
            keep_spot(screen);
        } else if (state == SHOP_TABS && !step) {
            add_spot(screen, 0, 0, CONFIRM)->area = area;   /* they belong to buying */
            keep_spot(screen);
        } else {
            add_button(screen, area, BUTTON_CROSS);
        }
    }
    add_button(screen, circle, BUTTON_CIRCLE);
    if (state == SHOP_NEW_CARDS) {
        add_button(screen, middle, BUTTON_SQUARE);
    } else {
        add_button(screen, middle, BUTTON_CROSS);
        if (state == SHOP_SINGLES || state == SHOP_SELL) add_button(screen, left, BUTTON_SQUARE);
    }
    switch (state) {
    case SHOP_TABS:                 /* one press from one to the other */
        add_button(screen, below, BUTTON_CIRCLE);
        set_list(screen, 0, tab != SHOP_TAB_PACKS, BUTTON_LEFT, BUTTON_RIGHT);
        return 1;
    case SHOP_CHOOSE_PACK:
        if (packs < 1 || packs > 4 || pack < 0 || pack >= packs) return 0;
        for (int i = 0; i < packs; i++) {
            float x = 244.0f - 52.0f * (float)packs + 104.0f * (float)i;
            Row area = {x, 64, x + 96, 249};
            add_spot(screen, 0, i, CONFIRM)->area = area;
            keep_spot(screen);
        }
        set_list(screen, 0, pack, BUTTON_LEFT, BUTTON_RIGHT);
        may_jump(screen, 0, shop + SHOP_PACK, 4);
        return 1;
    case SHOP_SELL:
        return read_sell_list(screen);
    default:
        if (card < 0 || card > 2) return 0;
        for (int i = 0; i < 3; i++) {
            float x = 38.0f + 138.0f * (float)i;
            Row area = {x, 64, x + 128, 256};
            add_spot(screen, 0, i, CONFIRM)->area = area;
            keep_spot(screen);
        }
        set_list(screen, 0, card, BUTTON_LEFT, BUTTON_RIGHT);
        may_jump(screen, 0, shop + SHOP_CARD, 4);
        if (state == SHOP_NEW_CARDS) screen->elsewhere = BUTTON_CIRCLE;
        return 1;
    }
}

/* The film list is drawn twice, once for each eye. */
static int read_theatre(Screen *screen) {
    uint32_t theatre = find_task(LIST_SYSTEM, THEATRE_UPDATE);
    if (!theatre || rd16(theatre + THEATRE_STATE) != 1) return 0;
    int view = rd16(theatre + THEATRE_VIEW), at = rd16(theatre + THEATRE_INDEX);
    if (view > 16) return 0;
    Table table = {8, 232, 80, 16, rd16(theatre + THEATRE_TOP), 10,
                   rd16(theatre + THEATRE_COUNTS + (uint32_t)view * 2u)};
    if (table.count < 1 || at >= table.count) return 0;
    for (int side = 0; side < 2; side++) {
        add_table(screen, &table);
        table.left += 236;
        table.right += 236;
    }
    for (int side = 0; side < 2; side++) {
        float left = side ? 236.0f : 0.0f;
        Row back = {left + 168, 254, left + 200, 272}, play = {left + 200, 254, left + 232, 272};
        add_button(screen, back, BUTTON_CROSS);
        add_button(screen, play, BUTTON_CIRCLE);
    }
    set_list(screen, 0, at, BUTTON_UP, BUTTON_DOWN);
    screen->task = theatre;
    screen->kind = 250;
    /* Its warning is up before the list with nothing to tell them apart. It takes no steps, so
     * there a jump is taken back. */
    may_jump(screen, 0, theatre + THEATRE_INDEX, 2);
    screen->lists[0].row_at = theatre + THEATRE_ROW;
    screen->ready = 1;
    return 1;
}

static int read_settings(Screen *screen) {
    uint32_t settings = find_task(LIST_DISPLAY, SETTINGS_UPDATE);
    if (!settings) return 0;
    for (int i = 0; i < 2; i++) {
        float top = 16.0f + 16.0f * (float)i;
        Row area = {40, top, 264, top + 16};
        add_spot(screen, 0, i, CONFIRM)->area = area;
        keep_spot(screen);
    }
    add_footer(screen, 0);
    set_list(screen, 0, (int)rd(settings + SETTINGS_CURSOR), BUTTON_UP, BUTTON_DOWN);
    screen->task = settings;
    screen->kind = 251;
    screen->ready = 1;
    return 1;
}

/* The picture on an icon of the wheel: each has one of its own in the layout. */
static uint32_t wheel_picture(uint32_t layout, uint32_t id, uint32_t *node) {
    *node = mga2_menu_node(layout, id);
    uint32_t picture = *node ? rd(*node + 0x2cu) : 0, pictures = rd(layout + 0xd0u);
    return picture && picture <= rd(layout + 0xd8u) && pictures ? pictures + (picture - 1u) * 32u
                                                                : 0;
}

/* The wheel after a jump: the game drew the icon it came from next to the goal. */
static struct {
    uint32_t planned;               /* the wheel, until the press is seen */
    uint32_t task, node, picture;
    int from;                       /* until the cursor has left this */
    int polls;
    uint32_t words[7];
} s_icon;

static void mend_icon(void) {
    if (!s_icon.task) return;
    if (find_task(LIST_SYSTEM, WHEEL_UPDATE) != s_icon.task || --s_icon.polls < 0) {
        s_icon.task = 0;
        return;
    }
    if (rd16(s_icon.task + WHEEL_CURSOR) == s_icon.from) return;
    for (uint32_t i = 0; i < 7u; i++) put(s_icon.picture + 4u + i * 4u, 4, s_icon.words[i]);
    put(s_icon.node + 0x14u, 4, rd(s_icon.node + 0x14u) | 0x00800000u);
    s_icon.task = 0;
}

/* The chosen icon rolls away as the goal rolls in, so for that step it stands in the place next
 * to the goal. The one that belongs there was next to it, and is put back when they have stopped. */
static void lend_wheel(uint32_t task, int from, int beside, int goal) {
    uint32_t places = task + WHEEL_PLACES, layout = rd(task + 0x40u), node;
    int down = goal > from;
    uint32_t seen = wheel_picture(layout, down ? WHEEL_BELOW_NODE : WHEEL_ABOVE_NODE, &node);
    s_drive.answer_at = task + WHEEL_MOVING;
    plan(places + (uint32_t)beside * 4u, 4, rd(places + (uint32_t)from * 4u), 1);
    s_icon.picture = wheel_picture(layout, down ? WHEEL_ABOVE_NODE : WHEEL_BELOW_NODE, &node);
    if (!seen || !s_icon.picture) return;
    for (uint32_t i = 0; i < 7u; i++) s_icon.words[i] = rd(seen + 4u + i * 4u);
    s_icon.node = node;
    s_icon.from = beside;
    s_icon.planned = task;
}

static uint32_t mission_place(uint32_t missions, int index) {
    return missions + MISSIONS_PLACES + (uint32_t)index * PLACE_SIZE;
}

/* The middle of a place on the screen, and how far round it the pointer still finds it. */
static int see_place(uint32_t missions, int index, float *x, float *y, float *reach) {
    uint32_t model = rd(missions + MISSIONS_MODEL), joints = rd(model + 8u);
    uint32_t name = rd(mission_place(missions, index) + PLACE_JOINT);
    float m[16], p[4], q[4];
    if (!model || joints > 256) return 0;
    for (uint32_t i = 0; i < joints; i++) {
        uint32_t joint = model + 0x10u + i * 0x50u;
        if (rd(joint) != name) continue;
        read_matrix(VIEW_AND_PROJECTION, m);
        for (uint32_t k = 0; k < 4; k++) p[k] = k < 3 ? rdf(joint + 0x40u + k * 4u) : 1.0f;
        for (int k = 0; k < 4; k++)
            q[k] = p[0] * m[k] + p[1] * m[4 + k] + p[2] * m[8 + k] + p[3] * m[12 + k];
        if (!(q[3] > 1.0f)) return 0;
        *x = 240.0f + 240.0f * q[0] / q[3];
        *y = 136.0f - 136.0f * q[1] / q[3];
        *reach = PLACE_REACH * 480.0f / q[3];
        return 1;
    }
    return 0;
}

/* The place under the pointer: the nearest of those to be seen. The game shows the outside or the
 * inside of the last building, and from one only the next place leads to the other. */
static const Spot *mission_at(const Screen *screen, float x, float y, Spot *spot) {
    uint32_t missions = screen->missions;
    int count = (int)rd(missions + MISSIONS_COUNT), at = screen->lists[0].cursor, found = -1;
    float nearest = 0;
    for (int i = 0; i < count; i++) {
        uint32_t place = mission_place(missions, i);
        int seen = (i < FIRST_INSIDE) == (at < FIRST_INSIDE);
        float place_x, place_y, reach;
        for (uint32_t k = 0; k < 4 && !seen; k++)
            seen = (int)rd(mission_place(missions, at) + PLACE_BESIDE + k * 4u) == i;
        if (!seen || !rd(place + PLACE_OPEN) || !see_place(missions, i, &place_x, &place_y, &reach))
            continue;
        float far = hypotf(x - place_x, y - place_y);
        if (far > reach || (found >= 0 && far >= nearest)) continue;
        found = i;
        nearest = far;
    }
    if (found < 0) return NULL;
    memset(spot, 0, sizeof(*spot));
    spot->index = found;
    spot->action = found == at ? CONFIRM : PIN;
    spot->area = (Row){x - REST, y - REST, x + REST, y + REST};
    return spot;
}

/* D-pad button that takes the choice to a place, or 0. The game goes to the place it has down as
 * the next one that way. So for one further off, that is changed for as long as the press takes:
 * the game then moves, draws and speaks of nothing in between. */
static uint32_t place_press(uint32_t missions, int goal) {
    static const uint32_t buttons[4] = {BUTTON_DOWN, BUTTON_RIGHT, BUTTON_UP, BUTTON_LEFT};
    int at = (int)rd(missions + MISSIONS_AT), way = -1, lent = 1;
    uint32_t beside = mission_place(missions, at) + PLACE_BESIDE;
    for (int i = 0; i < 4; i++) {
        int next = (int)rd(beside + (uint32_t)i * 4u);
        if (next == goal && lent) {
            way = i;
            lent = 0;
        } else if (next < 0 && way < 0) way = i;    /* nothing is drawn between them */
    }
    if (way < 0) way = 3;           /* the one place with something on every side has one twice */
    if (lent) {
        if (s_drive.no_jump == missions + MISSIONS_AT) return 0;
        plan(beside + (uint32_t)way * 4u, 4, (uint32_t)goal, 1);
        plan(mission_place(missions, at) + PLACE_LINES + (uint32_t)way * 4u, 4, 0, 1);
        s_drive.answer_at = missions + MISSIONS_AT;
        s_drive.jump_to = at;
    }
    return buttons[(way - (rd16(missions + MISSIONS_ANGLE) >> 1)) & 3];
}

/* The name the game gives the animation that marks an extra mission. */
static uint32_t mission_mark(int index) {
    char name[16];
    uint32_t value = 0;
    snprintf(name, sizeof(name), "sel%d", index + 1);
    for (const char *c = name; *c; c++)
        value = ((value << 5 | value >> 19) + (uint8_t)*c) & 0xffffffu;
    return value;
}

/* The game takes the mark off the extra mission it believes chosen. That is the one next to the
 * goal then, so the mark on the old one goes by that one's name until the game has taken it off.
 * If the game keeps it, it gets its own name back. If it is freed, nothing is written there. */
static void lend_mission(uint32_t missions, int from, int beside, int goal) {
    uint32_t layout = rd((rd(missions + MISSIONS_PICTURE) << 4) + 0x40u);
    uint32_t mark = rd(layout + LAYOUT_MOVING), name = mission_mark(from);
    (void)goal;
    s_drive.answer_at = missions + MISSIONS_LEVEL;
    for (int i = 0; mark && i < 64; i++, mark = rd(mark))
        if (rd(mark + 4u) == name) {
            plan(mark + 4u, 4, mission_mark(beside),
                 (int)(rd(layout + LAYOUT_KEEPS) & 1u));
            return;
        }
}

/* The extra missions of a place that is done: two columns of five, the right one first. */
static void add_extra_missions(Screen *screen, uint32_t missions, int at) {
    int count = (int)rd(mission_place(missions, at) + PLACE_LEVELS);
    int level = (int)rd(missions + MISSIONS_LEVEL);
    if (at == (int)rd(missions + MISSIONS_NEXT) || count < 1 || count > 10) return;
    if (level < 0 || level >= count) return;
    for (int i = 0; i < count; i++) {
        float left = i < 5 ? 432.0f : 392.0f, top = 42.0f + 40.0f * (float)(i % 5);
        add_spot(screen, 0, i, CONFIRM)->area = (Row){left, top, left + 40.0f, top + 40.0f};
        keep_spot(screen);
    }
    set_list(screen, 0, level, BUTTON_UP, BUTTON_DOWN);
    may_jump(screen, 0, missions + MISSIONS_LEVEL, 4);
    screen->lists[0].lend = lend_mission;
}

/* The mission map. The view goes along with the choice, as when choosing a target. */
static int read_missions(Screen *screen) {
    static const Row back = {418, 256, 448, 272}, go = {448, 256, 480, 272};
    uint32_t missions = find_task(LIST_CONTROL, MISSIONS_UPDATE);
    if (!missions) return 0;
    int state = rd16(missions + MISSIONS_STATE), at = (int)rd(missions + MISSIONS_AT);
    int count = (int)rd(missions + MISSIONS_COUNT);
    if (count < 1 || count > MAX_PLACES || at < 0 || at >= count) return 0;
    if (state != MISSIONS_STATE_PLACES && state != MISSIONS_STATE_ONE) return 0;
    screen->task = missions;
    screen->kind = 290 + state;
    screen->ready = !rd16(missions + MISSIONS_STATE + 2u);
    screen->elsewhere = BUTTON_CIRCLE;
    add_button(screen, back, BUTTON_CROSS);
    add_button(screen, go, BUTTON_CIRCLE);
    if (state == MISSIONS_STATE_ONE) {
        add_extra_missions(screen, missions, at);
        return 1;
    }
    if ((int)rd(missions + MISSIONS_WAIT) > 1) screen->ready = 0;
    set_list(screen, 0, at, 0, 0);
    may_jump(screen, 0, missions + MISSIONS_AT, 4);
    screen->missions = missions;
    screen->swings = 1;
    return 1;
}

static int read_intermission(Screen *screen) {
    static const Row places[5] = {{32, 32, 64, 64}, {32, 64, 64, 96}, {16, 96, 80, 160},
                                  {32, 160, 64, 192}, {32, 192, 64, 224}};
    uint32_t wheel;
    if (!intermission_code_loaded() || !(wheel = find_task(LIST_SYSTEM, WHEEL_UPDATE))) return 0;
    uint32_t count = rd(wheel + WHEEL_COUNT), moving = rd(wheel + WHEEL_MOVING);
    uint32_t cursor = (uint32_t)rd16(wheel + WHEEL_CURSOR);
    int state = rd16(wheel + WHEEL_STATE);
    if (state == WHEEL_STATE_SELECT && moving == WHEEL_MOVING_DOWN) cursor++;
    if (state == WHEEL_STATE_SELECT && moving == WHEEL_MOVING_UP) cursor--;
    if (count > 16 || cursor >= count) return 0;
    if (state == WHEEL_STATE_INSIDE) {
        uint32_t place = rd(wheel + WHEEL_PLACES + cursor * 4u);
        if (place == WHEEL_DECK) return read_deck(screen);
        if (place == WHEEL_SHOP) return read_shop(screen);
        if (place == WHEEL_THEATRE) return read_theatre(screen);
        if (place == WHEEL_OPTIONS) return read_settings(screen);
        if (place == WHEEL_MISSIONS) return read_missions(screen);
        return 0;
    }
    if (state != WHEEL_STATE_SELECT) return 0;
    for (int i = 0; i < 5; i++) {
        int index = (int)cursor + i - 2;
        if (index < 0 || index >= (int)count) continue;
        add_spot(screen, 0, index, CONFIRM)->area = places[i];
        keep_spot(screen);
    }
    Row up = {32, 16, 64, 32}, down = {32, 224, 64, 240}, confirm = {448, 256, 480, 272};
    add_button(screen, up, BUTTON_UP);
    add_button(screen, down, BUTTON_DOWN);
    add_button(screen, confirm, BUTTON_CIRCLE);
    set_list(screen, 0, (int)cursor, BUTTON_UP, BUTTON_DOWN);
    screen->task = wheel;
    may_jump(screen, 0, wheel + WHEEL_CURSOR, 2);
    screen->lists[0].lend = lend_wheel;
    screen->kind = 235;
    screen->ready = moving == 0;
    screen->swings = 1;
    return 1;
}

/* Something is about to be thrown away for good, so only the thumbs answer. */
static int read_removal(Screen *screen, uint32_t turn) {
    uint32_t prompt = find_task(LIST_CONTROL, PROMPT_UPDATE);
    screen->task = turn;
    screen->kind = 240 + rd16(turn + TURN_STATE);
    screen->ready = 1;
    if (prompt) add_prompt(screen, prompt);
    return 1;
}

/* The equipment boxes: where a card goes, or which one to throw away. */
static int read_slots(Screen *screen, uint32_t turn, uint32_t cursor, int bytes) {
    int column = (int)get(cursor, bytes), at = (int)get(cursor + (uint32_t)bytes, bytes);
    uint32_t character = rd(turn + TURN_CHARACTER);
    int columns = rd16(character + CHARACTER_SLOT_COLUMNS);
    int rows = rd16(character + CHARACTER_SLOT_ROWS);
    if (columns < 1 || columns > 4 || rows < 1 || rows > 4) return 0;
    for (int row = 0; row < rows; row++)
        for (int i = 0; i < columns; i++) {
            Row area = {SLOTS_LEFT + SLOT_WIDTH * 2.0f / (float)columns * (float)i,
                        SLOTS_TOP + SLOT_HEIGHT * (float)row, 0, 0};
            area.right = area.left + SLOT_WIDTH * 2.0f / (float)columns;
            area.bottom = area.top + SLOT_HEIGHT;
            Spot *spot = add_spot(screen, i == column, i == column ? row : i, CONFIRM);
            spot->area = area;
            if (i != column) spot->row = row + 1;
            keep_spot(screen);
        }
    set_list(screen, 0, column, BUTTON_LEFT, BUTTON_RIGHT);
    set_list(screen, 1, at, BUTTON_UP, BUTTON_DOWN);
    may_jump(screen, 0, cursor, bytes);
    may_jump(screen, 1, cursor + (uint32_t)bytes, bytes);
    screen->lists[0].around = columns;
    screen->lists[1].around = rows;
    screen->task = turn;
    screen->kind = rd16(turn + TURN_STATE);
    screen->ready = 1;
    if (screen->kind == STATE_SLOT) {
        screen->ready = rd16(turn + TURN_STEP) == 0;
        screen->elsewhere = BUTTON_CIRCLE;
    }
    return 1;
}

static int read_guide(Screen *screen) {
    uint32_t guide = find_task(LIST_CONTROL, GUIDE_UPDATE);
    if (!guide) guide = find_task(LIST_DISPLAY, GUIDE_UPDATE);
    if (!guide || rd(guide + GUIDE_STATE) != GUIDE_STATE_LIST) return 0;
    if (rd(guide + GUIDE_CURSOR) == 0xffffffffu) {      /* reading one: a click turns the page */
        static const Row back = {160, 248, 204, 272}, before = {420, 248, 443, 272};
        add_button(screen, back, BUTTON_CROSS);
        add_button(screen, before, BUTTON_LEFT);
        screen->task = guide;
        screen->kind = GUIDE_PAGE_KIND;
        screen->ready = 1;
        screen->elsewhere = BUTTON_RIGHT;
        return 1;
    }
    Table table = {8, 216, GUIDE_ROW_TOP, GUIDE_ROW_HEIGHT,
                   rd16(guide + GUIDE_TOP), GUIDE_ROWS, rd16(guide + GUIDE_COUNT)};
    if (table.count < 1 || table.count > 64 || table.first >= table.count) return 0;
    add_table(screen, &table);
    set_list(screen, 0, rd16(guide + GUIDE_CURSOR), BUTTON_UP, BUTTON_DOWN);
    screen->task = guide;
    screen->kind = GUIDE_KIND;
    may_jump_copied(screen, 0, guide + GUIDE_OWN_CURSOR);
    screen->ready = 1;
    return 1;
}

static uint32_t current_turn(void) {
    uint32_t turn = rd(rd(CAMERA) + CAMERA_TURN);
    if (!turn || rd(turn + 0x14u) != TURN_UPDATE || rd(turn + TURN_STATE + 8u) != turn)
        return 0;
    return find_task(LIST_CONTROL, DIALOGUE_UPDATE) ? 0 : turn;
}

uint32_t mga2_menu_turn(void) {
    return g_mem ? current_turn() : 0;
}

uint32_t mga2_menu_turn_layout(void) {
    uint32_t menu = g_mem ? find_task(LIST_DISPLAY, TURN_MENU_UPDATE) : 0;
    return menu ? rd(menu + 0x40u) : 0;
}

static int read_turn(Screen *screen) {
    uint32_t turn = current_turn();
    if (!turn) return 0;
    int state = rd16(turn + TURN_STATE);
    if (state == STATE_DISCARD && rd8(turn + TURN_PICKED) > 1) return read_removal(screen, turn);
    if (state == STATE_HAND || state == STATE_DISCARD || state == STATE_PICK_ANOTHER)
        return read_hand(screen, turn);
    if (state == STATE_SLOT)
        return read_slots(screen, turn, turn + TURN_SLOT_COLUMN, 1);
    if (state == STATE_EQUIPMENT) {
        uint32_t view = rd(turn + TURN_VIEW);
        if (rd(turn + TURN_ASKING)) return read_removal(screen, turn);
        if (view) return read_slots(screen, turn, view, 4);
        screen->task = turn;        /* still opening */
        screen->kind = STATE_EQUIPMENT;
        return 1;
    }
    if (state == STATE_MENU) return read_turn_menu(screen, turn);
    if (state == STATE_LOOK) {
        screen->task = turn;
        screen->kind = STATE_LOOK;
        screen->ready = 1;
        screen->look = 1;
        return 1;
    }
    if ((state != STATE_MOVE && state != STATE_STEP) ||
        (rd(turn + TURN_FLAGS) & FLAG_CONFIRMING))
        return 0;
    screen->task = turn;
    screen->kind = STATE_MOVE;
    int facing = 0;
    for (uint32_t i = 0; i < 4; i++)
        facing += rd8(turn + TURN_PAD_ACTION + i) == PAD_FACE;
    if (facing == 4 && state == STATE_MOVE) {
        screen->kind = 220;
        screen->facing = turn;
        screen->ready = 1;
        return 1;
    }
    screen->turn = turn;
    screen->ready = state == STATE_MOVE &&
                    rd16(rd(turn + TURN_CHARACTER) + CHARACTER_WALKING) == 0;
    return 1;
}

/* The same menu shown outside a turn, as after a failed mission. */
static int read_menu(Screen *screen) {
    return read_turn_menu(screen, find_task(LIST_DISPLAY, TURN_MENU_UPDATE));
}

static const Spot *spot_at(const Screen *screen, float x, float y) {
    const Spot *found = NULL;       /* rows overlap by one line: the lower one is on top */
    for (int i = 0; i < screen->count; i++) {
        const Row *area = &screen->spots[i].area;
        if (x >= area->left && x < area->right && y >= area->top && y < area->bottom)
            found = &screen->spots[i];
    }
    return found;
}

/* Choosing what to attack. The camera swings round to each target. A click on the one aimed at
 * attacks, on another it only aims at that, and anywhere else it aims at the next one. */
static int read_targets(Screen *screen) {
    uint32_t turn = current_turn();
    int state = turn ? rd16(turn + TURN_STATE) : 0;
    if (state != STATE_TARGET && state != STATE_TARGET_BY_HAND) return 0;
    int count = rd8(turn + TURN_TARGET_COUNT), at = rd8(turn + TURN_TARGET_AT);
    float depth[MAX_TARGETS];
    Row area[MAX_TARGETS];
    Camera camera;
    if (!count || count > MAX_TARGETS || at >= count) return 0;
    read_camera(&camera);
    for (int i = 0; i < count; i++) {
        uint32_t object = rd(turn + TURN_TARGETS + (uint32_t)i * 0x38u + 0x30u);
        uint32_t character = rd16(object + OBJECT_KIND) ? 0 : rd(object + OBJECT_CHARACTER);
        uint32_t position =
            character ? character + CHARACTER_POSITION : object + OBJECT_POSITION;
        float place[3], tall = 1800.0f;
        for (uint32_t k = 0; k < 3; k++) place[k] = rdf(position + k * 4u);
        if (!character) tall = rdf(object + OBJECT_HEIGHT) * 2.0f;
        depth[i] = body_area(&camera, place[0] / TILE_SIZE, place[1] / HEIGHT_SIZE,
                             place[2] / TILE_SIZE, tall / HEIGHT_SIZE, &area[i]);
    }
    for (;;) {                      /* furthest first: the last one added is on top */
        int next = -1;
        for (int i = 0; i < count; i++)
            if (depth[i] > 0 && (next < 0 || depth[i] > depth[next])) next = i;
        if (next < 0) break;
        depth[next] = 0;
        add_spot(screen, 0, next, next == at ? CONFIRM : PIN)->area = area[next];
        keep_spot(screen);
    }
    uint32_t prompt = find_task(LIST_CONTROL, PROMPT_UPDATE);
    if (prompt) add_prompt(screen, prompt);
    set_list(screen, 0, at, BUTTON_RIGHT, BUTTON_LEFT);
    may_jump(screen, 0, turn + TURN_TARGET_AT, 1);
    screen->lists[0].around = count;
    screen->task = turn;
    screen->kind = state;
    screen->ready = rd16(turn + TURN_STEP) == 0;
    screen->swings = 1;
    screen->elsewhere = count > 1 ? BUTTON_LEFT : 0;
    return 1;
}

static int read_area(uint32_t area, uint32_t tiles[MAX_AREA]) {
    int count = (int)rd(area + AREA_COUNT);
    uint32_t list = rd(area + AREA_TILES);
    if (count < 1 || count > MAX_AREA || !list) return 0;
    for (int i = 0; i < count; i++)
        if (!(tiles[i] = rd(list + (uint32_t)i * 4u))) return 0;
    return count;
}

/* Choosing a square to aim at. The view follows the choice, so again only a click changes it:
 * on the one marked to go ahead, on another to mark that. Anywhere else does nothing. */
static int read_target_block(Screen *screen) {
    uint32_t turn = current_turn(), tiles[MAX_AREA];
    if (!turn || rd16(turn + TURN_STATE) != STATE_TARGET_BLOCK) return 0;
    uint32_t area = find_task(LIST_SYSTEM, AREA_UPDATE);
    int count = area ? read_area(area, tiles) : 0, at = (int)rd(area + AREA_CURSOR);
    if (!count || at < 0 || at >= count) return 0;
    uint32_t prompt = find_task(LIST_CONTROL, PROMPT_UPDATE);
    if (prompt) add_prompt(screen, prompt);
    set_list(screen, 0, at, 0, 0);
    screen->task = turn;
    screen->kind = STATE_TARGET_BLOCK;
    screen->ready = 1;
    screen->area = area;
    screen->swings = 1;
    return 1;
}

/* Where the game takes the mark for a press in the direction (x, z): the nearest square
 * straight that way, or else the nearest one on that side. The first of equals wins. */
static int area_next(const Square *squares, int count, int from, int x, int z) {
    for (int straight = 1; straight >= 0; straight--) {
        int found = -1, nearest = 0;
        for (int i = 0; i < count; i++) {
            int dx = squares[i].x - squares[from].x, dz = squares[i].z - squares[from].z;
            int along = dx * x + dz * z, across = dx * z + dz * x;
            int far = dx * dx + dz * dz;
            if (i == from || along <= 0 || (straight && across)) continue;
            if (found < 0 || far < nearest) {
                found = i;
                nearest = far;
            }
        }
        if (found >= 0) return found;
    }
    return -1;
}

/* D-pad button that takes the mark to a square, or 0. If that is more than one press away the mark
 * first goes to a square it is one press from, and the one marked now gets its own colour back, as
 * the game does for the one it leaves. */
static uint32_t area_press(uint32_t area, int goal) {
    static const uint32_t buttons[4] = {BUTTON_LEFT, BUTTON_UP, BUTTON_RIGHT, BUTTON_DOWN};
    static const int way_x[4] = {1, 0, -1, 0}, way_z[4] = {0, 1, 0, -1};
    uint32_t tiles[MAX_AREA], camera = rd(CAMERA);
    Square squares[MAX_AREA];
    int count = read_area(area, tiles), at = (int)rd(area + AREA_CURSOR);
    int quarter = rd(camera + CAMERA_FIXED) & 3u ? 2 : rd16(camera + CAMERA_ANGLE) >> 14;
    if (at < 0 || at >= count || goal >= count) return 0;
    for (int i = 0; i < count; i++) squares[i] = square_of(tiles[i]);
    for (int i = -1; i < count; i++) {
        int from = i < 0 ? at : i;
        for (int b = 0; b < 4; b++) {
            int way = (b + 4 - quarter) & 3;
            if (from == goal || area_next(squares, count, from, way_x[way], way_z[way]) != goal)
                continue;
            s_drive.jump_to = from;
            if (from == at) return buttons[b];
            uint32_t colours = rd(area + AREA_COLOURS), colour = rd(area + AREA_COLOUR);
            uint32_t corners = rd(rd(area + AREA_PICTURE) + 0xb0u) + (uint32_t)at * 80u + 4u;
            for (uint32_t k = 0; k < 4u; k++) plan(corners + k * 0x14u, 4, colour, 0);
            plan(area + AREA_COLOUR, 4, rd(colours + (uint32_t)from * 4u), 0);
            plan(colours + (uint32_t)at * 4u, 4, colour, 0);
            plan(area + AREA_CURSOR, 4, (uint32_t)from, 0);
            return buttons[b];
        }
    }
    return 0;
}

/* Any other prompt with thumbs: a click elsewhere goes ahead, or back if that is the only way. */
static int read_prompt(Screen *screen) {
    uint32_t prompt = find_task(LIST_CONTROL, PROMPT_UPDATE);
    if (!prompt) return 0;
    int thumbs = add_prompt(screen, prompt);
    if (!thumbs) return 0;
    screen->task = prompt;
    screen->kind = 200;
    screen->ready = 1;
    screen->elsewhere = thumbs == 1 ? BUTTON_CROSS : BUTTON_CIRCLE;
    return 1;
}

static int only_left(void *context, int button) {
    (void)context;
    return button == SR_MOUSE_LEFT;
}

static int only_right(void *context, int button) {
    (void)context;
    return button == SR_MOUSE_RIGHT;
}

static int only_wheel(void *context, int button) {
    (void)context;
    return button == SR_MOUSE_SCROLL_UP || button == SR_MOUSE_SCROLL_DOWN;
}

static void forget_writes(void) {
    take_back(0);
    s_drive.write_count = 0;
    s_drive.written = 0;
    s_drive.answer_at = 0;
    s_icon.planned = 0;
}

static void stop(void) {
    s_drive.hover = 0;
    s_drive.click = 0;
    s_drive.only_pointed = 0;
    s_drive.list = -1;
    forget_writes();
    s_drive.jumped_from = 0;
    s_drive.waited = 0;
}

/* What the pointer chose was not reached, so a click there is not for what is chosen now. */
static void give_up(void) {
    stop();
    s_drive.stays = 0;
}

static uint32_t begin_press(uint32_t button) {
    s_drive.press = s_drive.asked = button;
    s_drive.polls = PRESS_POLLS;
    s_drive.unread = UNREAD_POLLS;
    s_drive.waited = 0;
    return button;
}

static void write_jump(uint32_t pressed) {
    if (!s_drive.write_count || s_drive.written || !(pressed & s_drive.asked)) return;
    for (int i = 0; i < s_drive.write_count; i++)
        s_drive.writes[i].old = get(s_drive.writes[i].at, s_drive.writes[i].bytes);
    for (int i = 0; i < s_drive.write_count; i++)
        put(s_drive.writes[i].at, s_drive.writes[i].bytes, s_drive.writes[i].value);
    s_drive.written = 1;
    s_drive.answer_was = rd(s_drive.answer_at);
    s_drive.jumped_from = s_drive.from + 1;
    s_drive.from = s_drive.jump_to;
    if (s_icon.planned) s_icon.polls = 120;
    s_icon.task = s_icon.planned;
    s_icon.planned = 0;
}

/* The turn draws with its cursors too, between the pad being read and its asking for the buttons:
 * there it has to be written in the middle of that, or it shows for a picture. */
static int asked_by_turn(void) {
    return s_drive.task && rd(s_drive.task + 0x14u) == TURN_UPDATE;
}

void mga2_menu_pointer_pressed(uint32_t pressed) {
    if (!asked_by_turn()) write_jump(pressed);
}

void f_088dfcec_game(CpuState *s);
/* The game's routine that gives the turn the newly pressed buttons. */
void f_088dfcec(CpuState *s) {
    f_088dfcec_game(s);
    if (s_drive.write_count && asked_by_turn()) write_jump(s->r[2]);
}

/* The game did not take the press after its cursor was moved: put that back. */
static void undo_jump(const Screen *screen) {
    if (!s_drive.jumped_from || s_drive.list < 0) return;
    const List *list = &screen->lists[s_drive.list];
    if (!list->at || list->cursor != s_drive.from) return;
    take_back(1);
    s_icon.task = 0;
}

/* The last place on the way that the cursor can be at. From one it cannot, such as an empty
 * place in the hand, the game's next step goes astray. */
static int before(const Screen *screen, int list, int from, int to) {
    int found = from;
    if (screen->lists[list].around) return from < to ? to - 1 : to + 1;     /* all of them */
    for (int i = 0; i < screen->count; i++) {
        const Spot *spot = &screen->spots[i];
        if (spot->list == list && (from < to ? spot->index > found && spot->index < to
                                             : spot->index < found && spot->index > to))
            found = spot->index;
    }
    return found;
}

/* The square to aim at that is under the pointer. */
static const Spot *square_at(const Screen *screen, float x, float y, Spot *spot) {
    uint32_t tiles[MAX_AREA];
    int count = read_area(screen->area, tiles);
    uint32_t tile = tile_among(screen->task, tiles, count, x, y);
    for (int i = 0; tile && i < count; i++) {
        if (tiles[i] != tile) continue;
        memset(spot, 0, sizeof(*spot));
        spot->index = i;
        spot->action = i == screen->lists[0].cursor ? CONFIRM : PIN;
        /* a click may slip a little, but not on to the next square */
        spot->area = (Row){x - REST, y - REST, x + REST, y + REST};
        return spot;
    }
    return NULL;
}

/* The pointer has chosen something that the view now moves to. */
static void choose_in_view(float x, float y) {
    s_drive.swung = s_drive.stays = 1;
    s_drive.swung_x = x;
    s_drive.swung_y = y;
    s_drive.only_pointed = 1;
}

/* In a view that moves with the cursor other things come under the pointer when it does. So once
 * it has moved, the pointer has to leave its place before it chooses again, and then to rest on
 * something, or the view would run on. */
static void point_at_view(const Screen *screen, const Spot *spot, float x, float y) {
    int over = spot && spot->list == 0 && spot->index != screen->lists[0].cursor
                   ? spot->index + 1 : 0;
    if (!spot) s_drive.swung = 0;   /* it comes to what it chooses next from outside */
    if (s_drive.click || s_drive.stays || !s_drive.hover || !screen->ready || !over) {
        s_drive.over = 0;
        return;
    }
    if (over != s_drive.over) {
        s_drive.over = over;
        s_drive.over_polls = 0;
    }
    if (++s_drive.over_polls < (s_drive.swung ? SWING_POLLS_AFTER : SWING_POLLS)) return;
    s_drive.over = 0;
    s_drive.click = 1;
    s_drive.target = *spot;
    s_drive.target.action = PIN;
    choose_in_view(x, y);
}

static int aiming(uint32_t turn) {
    int state = rd16(turn + TURN_STATE);
    return state == STATE_TARGET || state == STATE_TARGET_BY_HAND ||
           state == STATE_TARGET_BLOCK || state == STATE_USE;
}

static void log_pointer(const char *what, const Screen *screen, const Spot *spot) {
    static int enabled = -1;
    if (enabled < 0) enabled = getenv("SR_INPUT_LOG") ? 1 : 0;
    if (enabled)
        fprintf(stderr, "POINTER %s kind=%d list=%d row=%d spots=%d\n", what, screen->kind,
                spot ? spot->list : -1, spot ? spot->index : -1, screen->count);
}


static void read_screen(Screen *screen) {
    static int (*const readers[])(Screen *) = {
        read_question, read_first_game, read_details, read_main_menu, read_options,
        read_intermission, read_guide, read_turn, read_menu, read_targets, read_target_block,
        read_prompt};
    for (size_t i = 0; i < sizeof(readers) / sizeof(readers[0]); i++) {
        memset(screen, 0, sizeof(*screen));
        if (readers[i](screen)) return;
    }
    memset(screen, 0, sizeof(*screen));
}

SceneKind mga2_menu_scene(void) {
    Screen screen;
    if (!g_mem) return SCENE_WAITING;
    read_screen(&screen);
    if (screen.task) return SCENE_WAITING;
    if (find_task(LIST_CONTROL, DIALOGUE_UPDATE)) return SCENE_TALK;
    /* a page to read, or a question that is still opening */
    if (find_task(LIST_CONTROL, GUIDE_UPDATE) || find_task(LIST_DISPLAY, GUIDE_UPDATE) ||
        find_task(LIST_CONTROL, QUESTION_UPDATE) || find_task(LIST_DISPLAY, QUESTION_UPDATE))
        return SCENE_WAITING;
    return current_turn() ? SCENE_TURN : SCENE_OTHER;
}

/* The card under the pointer and the button that shows it large, or 0. In the lists of cards the
 * chosen one is also drawn on the left. */
static int card_at(const Screen *screen, const Spot *spot, float x, float y, Spot *card) {
    int deck = screen->kind == 240 + DECK_STATE_LIST, sell = screen->kind == 260 + SHOP_SELL * 4;
    memset(card, 0, sizeof(*card));
    card->list = -1;
    card->action = PRESS;
    card->button = BUTTON_SQUARE;
    if (!screen->ready) return 0;
    if (deck || sell) {
        if (y < 72 || y >= 256 || (spot && spot->action == SCROLL)) return 0;
        if (spot && spot->list == 0) card->list = 0;
        else if (x >= 140 && !spot) return 0;
    } else if (screen->kind == STATE_HAND || screen->kind == STATE_DISCARD ||
               screen->kind == 260 + SHOP_SINGLES * 4 || screen->kind == 260 + SHOP_NEW_CARDS * 4) {
        if (!spot || spot->list != 0) return 0;
        card->list = 0;
    } else return 0;
    if (card->list == 0) card->index = spot->index;
    return 1;
}

/* The wheel. In a turn it brings the view nearer and further, whatever is up: the hand of cards, a
 * card shown large, a target or the turn menu. Only the guide's pages leave no view to see. Outside
 * a turn, up shows the card under the pointer large and down puts it back. Returns the notches for
 * the view, and a button to press at once. What the player has bound the wheel to comes first,
 * except on the map. */
static int turn_wheel(SrMouseInput *mouse, const Screen *screen, const Spot *spot, float x, float y,
                      uint32_t *button) {
    int steps = mga2_wheel_turned(mouse), map = screen->turn || screen->facing || screen->look;
    int details = screen->kind == DETAILS_KIND, large = 0;
    Spot card;
    *button = 0;
    if (s_drive.wheel_rest > 0) s_drive.wheel_rest--;
    if (!steps) return 0;
    if (!map && sr_input_buttons(NULL, NULL, only_wheel, NULL, NULL, NULL)) return 0;
    if (screen->kind == GUIDE_PAGE_KIND || screen->kind == GUIDE_KIND) return 0;
    if (current_turn()) {
        mga2_wheel_take(mouse);
        s_drive.wheel_rest = 0;
        return steps;
    }
    if (!details && steps > 0) large = card_at(screen, spot, x, y, &card);
    if (!details && !large) return 0;
    mga2_wheel_take(mouse);
    int rest = s_drive.wheel_rest;  /* the rest of the same turn of the wheel does nothing */
    s_drive.wheel_rest = WHEEL_REST;
    if (rest > 0 || (details && steps > 0)) return 0;
    if (details) *button = BUTTON_CROSS;
    else if (!s_drive.click) {
        s_drive.click = 1;
        s_drive.target = card;
    }
    return 0;
}

uint32_t mga2_menu_pointer(SrMouseInput *mouse) {
    if (mga2_ui_pointer(mouse)) {   /* one of our own menus is open */
        stop();
        s_drive.press = 0;
        mouse->right_wanted = 0;    /* there it is a button like any other */
        mouse->keys_are_pad = 0;
        sr_mouse_right_click(mouse);
        return 0;
    }
    if (s_drive.written && s_drive.answer_at && rd(s_drive.answer_at) != s_drive.answer_was)
        take_back(0);
    mend_icon();
    Screen screen;
    int moved = mouse->pointer_moved;
    int pressed = mouse->left_pressed;
    int clicked = mouse->left_clicked;
    int other = mouse->other_input;
    int right = sr_mouse_right_click(mouse);
    mouse->pointer_moved = 0;
    mouse->left_pressed = 0;
    mouse->left_clicked = 0;
    mouse->other_input = 0;

    read_screen(&screen);
    if (screen.task != s_drive.task || screen.kind != s_drive.kind) {
        s_drive.jumped_from = 0;    /* that cursor may be gone */
        s_drive.no_jump = 0;
        s_drive.swung = s_drive.stays = s_drive.over = 0;
        stop();
        s_drive.passed = 0;
        s_drive.resting = 1;
        s_drive.rest_x = s_drive.last_x;
        s_drive.rest_y = s_drive.last_y;
        s_drive.task = screen.task;
        s_drive.kind = screen.kind;
    }
    if (other) {                    /* keys, controller and other clicks take over at once */
        undo_jump(&screen);
        stop();
        s_drive.press = 0;
        s_drive.polls = GAP_POLLS;
    }

    int handles_left =
        (sr_input_buttons(NULL, NULL, only_left, NULL, NULL, NULL) & BUTTON_CIRCLE) != 0;
    if (pressed && handles_left) mouse->left_captured = 1;
    /* Taken only while there is something here to point at: elsewhere, as in a film, it stays a
     * button that can be held. */
    int handles_right =
        sr_input_buttons(NULL, NULL, only_right, NULL, NULL, NULL) == BUTTON_CROSS;
    mouse->right_wanted = (screen.task || current_turn()) && handles_right;
    s_drive.handles_left = handles_left;
    s_drive.handles_right = handles_right;
    if (!handles_left) clicked = 0;
    int mouse_was_clicked = clicked;

    float x = mouse->pointer_x, y = mouse->pointer_y;
    s_drive.last_x = x;
    s_drive.last_y = y;
    Spot aimed;
    const Spot *spot = spot_at(&screen, x, y);
    if (screen.area && !spot) spot = square_at(&screen, x, y, &aimed);
    if (screen.missions && !spot) spot = mission_at(&screen, x, y, &aimed);
    if (s_drive.stays &&
        (fabsf(x - s_drive.swung_x) >= SWING_LEAVE || fabsf(y - s_drive.swung_y) >= SWING_LEAVE))
        s_drive.stays = 0;
    if (pressed) {
        s_drive.pressed_stays = s_drive.stays;
        s_drive.dragging = handles_left && !spot;
        s_drive.pressed_on = spot != NULL;
        s_drive.pressed_task = screen.task;
        s_drive.pressed_kind = screen.kind;
        if (spot) s_drive.pressed_area = spot->area;
        s_drive.drag_x = x;
    }
    /* A click starts and ends on the same thing, not on what came up in its place. */
    if (clicked && (spot || s_drive.pressed_on) &&
        (!spot || !s_drive.pressed_on || s_drive.pressed_task != screen.task ||
         s_drive.pressed_kind != screen.kind || x < s_drive.pressed_area.left ||
         x >= s_drive.pressed_area.right || y < s_drive.pressed_area.top ||
         y >= s_drive.pressed_area.bottom))
        clicked = 0;
    /* The view has moved something else under the pointer, but this is what it was pointed at. */
    if (mouse_was_clicked && s_drive.pressed_stays && s_drive.stays &&
        s_drive.pressed_task == screen.task && s_drive.pressed_kind == screen.kind) {
        memset(&aimed, 0, sizeof(aimed));
        aimed.index = s_drive.click ? s_drive.target.index : screen.lists[0].cursor;
        spot = &aimed;
        clicked = 1;
    }
    if (!spot || s_drive.passed != spot->index + 1) s_drive.passed = 0;
    float drag = 0, tilt = 0;
    int turn = current_turn() != 0, wheel = 0;
    if (s_drive.dragging && mouse->held[SR_MOUSE_LEFT] && mouse->left_dragged) {
        drag = x - s_drive.drag_x;
        s_drive.drag_x = x;
    } else if (sr_mouse_right_drag(mouse)) {
        if (s_drive.turning) {
            drag = x - s_drive.drag_x;
            tilt = y - s_drive.drag_y;
        }
        s_drive.turning = 1;
        s_drive.drag_x = x;
        s_drive.drag_y = y;
    }
    if (!sr_mouse_right_drag(mouse)) s_drive.turning = 0;
    uint32_t wheel_button;
    wheel = turn_wheel(mouse, &screen, spot, x, y, &wheel_button);
    if (turn) mga2_free_camera(drag);
    mga2_camera_aim(turn && aiming(current_turn()));
    mga2_camera_height(turn ? tilt : 0, wheel, turn);
    mouse->keys_are_pad = screen.turn || screen.facing || screen.look;
    if (wheel_button) {
        stop();
        return begin_press(wheel_button);
    }
    if (moved || pressed || right) s_drive.pointing = 1;
    else if (other) s_drive.pointing = 0;
    if (moved && s_drive.resting) {
        s_drive.resting = fabsf(x - s_drive.rest_x) < REST && fabsf(y - s_drive.rest_y) < REST;
        moved = !s_drive.resting;
    }
    if (moved || (spot && spot->action == SCROLL)) s_drive.hover = 1;
    if (s_drive.calm > 0) s_drive.calm--;
    if (right && spot && spot->choice) {        /* on a card: move with it */
        log_pointer("right", &screen, spot);
        right = 0;
        s_drive.click = 1;
        s_drive.target = *spot;
        s_drive.target.choice = MOVE_WITH_CARD;
    } else if (right && (screen.kind == STATE_HAND || screen.kind == TURN_MENU_KIND)) {
        if (s_drive.calm > 0) right = 0;
        else s_drive.calm = CALM_POLLS;
    }
    MapPoll map = {
        .turn = screen.turn, .facing = screen.facing, .look = screen.look ? screen.task : 0,
        .ready = screen.ready, .clicked = clicked && !spot && !s_drive.click,
        .right = right, .other = other || (clicked && spot),
        .pointing = s_drive.pointing, .x = x, .y = y};
    uint32_t map_buttons;
    if (mga2_map_pointer(&map, &map_buttons)) {
        stop();
        s_drive.press = 0;
        return map_buttons;
    }
    if (map.clicked && (map.turn || map.facing || map.look)) clicked = 0;
    if (right) {                    /* nobody wanted it: back, as the button is bound */
        stop();
        return begin_press(BUTTON_CROSS);
    }
    if (clicked && s_drive.only_pointed) {
        if (spot && spot->list == s_drive.target.list &&
            spot->index == s_drive.target.index) {
            s_drive.target.action = spot->action;       /* on its way there: then go ahead */
            clicked = 0;
        } else {
            s_drive.click = 0;
        }
        s_drive.only_pointed = 0;
    }
    if (clicked && !s_drive.click) {
        log_pointer("click", &screen, spot);
        if (!screen.task || (!spot && screen.elsewhere)) {
            s_drive.click = 1;      /* nothing to point at: a plain button press */
            memset(&s_drive.target, 0, sizeof(s_drive.target));
            s_drive.target.list = -1;
            s_drive.target.action = PRESS;
            s_drive.target.button = screen.task ? screen.elsewhere : BUTTON_CIRCLE;
        } else if (spot) {
            s_drive.click = 1;
            s_drive.target = *spot;
            if (screen.swings && spot->list == 0 && spot->action == PIN) choose_in_view(x, y);
        }
    }
    if (screen.swings) point_at_view(&screen, spot, x, y);

    /* The game skips reading the pad for a few frames now and then, so hold a button until it
     * has seen it, and leave it up until it has seen that. */
    uint32_t held = (uint32_t)rd16(PAD_HELD);
    /* "Press Start": the button that confirms everywhere else will do too. */
    if (!screen.task || screen.elsewhere != BUTTON_START) s_drive.confirm = 0;
    else if (held & BUTTON_CIRCLE) s_drive.confirm = 1;
    if (s_drive.press) {
        if (s_drive.polls > 0) s_drive.polls--;
        int moved_on = s_drive.list >= 0 && screen.lists[s_drive.list].cursor != s_drive.from;
        int unread = !(held & s_drive.press) && s_drive.unread-- > 0;
        if (!moved_on && (s_drive.polls > 0 || unread)) return s_drive.press;
        s_drive.last = s_drive.press;
        s_drive.press = 0;
        s_drive.polls = GAP_POLLS;
        s_drive.unread = UNREAD_POLLS;
        return 0;
    }
    if (s_drive.polls > 0) {
        s_drive.polls--;
        return 0;
    }
    if (held & s_drive.last) {
        if (s_drive.unread-- > 0) return 0;
        s_drive.last = 0;
    }
    if (s_drive.confirm && !(held & BUTTON_CIRCLE)) {
        s_drive.confirm = 0;
        return begin_press(BUTTON_START);
    }

    int skipped = 0;
    if (s_drive.list >= 0) {        /* did the last D-pad press move the cursor? */
        int cursor = screen.lists[s_drive.list].cursor;
        if (cursor == s_drive.from && ++s_drive.waited < STEP_TIMEOUT) return 0;
        if (cursor == s_drive.from) {
            int again = s_drive.jumped_from != 0;
            undo_jump(&screen);
            if (again) s_drive.no_jump = screen.lists[s_drive.list].at;
            forget_writes();
            s_drive.list = -1;
            s_drive.jumped_from = 0;
            s_drive.waited = 0;
            if (!again) give_up();
            return 0;
        }
        skipped = cursor - s_drive.from;
        s_drive.jumped_from = 0;
    }

    const Spot *target = s_drive.click ? &s_drive.target : s_drive.hover ? spot : NULL;
    if (!s_drive.click && target &&
        (screen.swings || target->action == PRESS || s_drive.passed == target->index + 1))
        target = NULL;
    if (!target) {
        int hover = s_drive.hover && screen.swings;
        stop();
        s_drive.hover = hover;      /* still to rest on something */
        return 0;
    }
    if (screen.task && !screen.ready) return 0;
    forget_writes();
    if (target->action == SCROLL) {
        int left = target->index - screen.lists[target->list].cursor;
        if (left >= -1 && left <= 1 && s_drive.scroll > 0) {
            s_drive.scroll--;
            return 0;
        }
        s_drive.scroll = SCROLL_POLLS;
    }
    if (target->list >= 0) {
        int to_list = target->list, to = target->index;
        int other_row = target->row && screen.lists[1].cursor != target->row - 1;
        if (other_row && (screen.lists[1].at == s_drive.no_jump ||
                          screen.lists[0].cursor == to)) {          /* by itself */
            to_list = 1;
            to = target->row - 1;
        }
        const List *list = &screen.lists[to_list];
        if (list->cursor != to && (screen.area || screen.missions)) {
            uint32_t button = screen.area ? area_press(screen.area, to)
                                          : place_press(screen.missions, to);
            if (!button || (s_drive.list >= 0 && s_drive.goal == to)) {     /* or it went astray */
                give_up();
                return 0;
            }
            s_drive.list = to_list;
            s_drive.from = list->cursor;
            s_drive.goal = to;
            return begin_press(button);
        }
        if (list->cursor != to) {
            /* Going past it means the game skips that row because it is unavailable. */
            if (s_drive.list == to_list && s_drive.goal == to && !list->around &&
                (skipped > 0) != (to > list->cursor)) {
                s_drive.passed = to + 1;
                stop();
                return 0;
            }
            s_drive.list = to_list;
            s_drive.from = s_drive.jump_to = list->cursor;
            s_drive.goal = to;
            int ahead = to > list->cursor;
            int beside = before(&screen, to_list, list->cursor, to);
            if (list->at && list->at != s_drive.no_jump && (beside != list->cursor || other_row)) {
                s_drive.jump_to = beside;
                plan(list->at, list->bytes, (uint32_t)beside, 0);
                if (list->row_at)
                    plan(list->row_at, 2, (uint32_t)(rd16(list->row_at) + beside - list->cursor), 0);
                if (other_row)
                    plan(screen.lists[1].at, screen.lists[1].bytes, (uint32_t)target->row - 1u, 0);
                if (list->lend) list->lend(screen.task, list->cursor, beside, to);
            }
            return begin_press(ahead ? list->forward : list->back);
        }
        if (s_drive.click && target->choice) {
            const List *choices = &screen.lists[1];
            int wanted = target->choice == MOVE_WITH_CARD, use, move;
            card_choices(screen.task, &use, &move);
            if (wanted && !move) {
                stop();
                return 0;
            }
            if (use && move && choices->cursor != wanted) {
                s_drive.list = 1;
                s_drive.from = choices->cursor;
                return begin_press(wanted ? choices->forward : choices->back);
            }
        }
    }
    s_drive.list = -1;
    if (!s_drive.click) {
        log_pointer("hover", &screen, target);
        s_drive.hover = 0;
        return 0;
    }
    int action = target->action;
    uint32_t button = action == PRESS ? target->button : BUTTON_CIRCLE;
    stop();
    if (action == PIN || action == SCROLL) return 0;
    return begin_press(button);
}

int mga2_menu_between_missions(void) {
    if (!g_mem || !intermission_code_loaded()) return 0;
    uint32_t wheel = find_task(LIST_SYSTEM, WHEEL_UPDATE);
    return wheel && rd16(wheel + WHEEL_STATE) == WHEEL_STATE_SELECT;
}
