/* Finding cards in the deck editor. See deck_find.h.
 *
 * The editor keeps the cards it shows in one list per character, a count and the numbers of the
 * cards. It fills the list when a tab is chosen and draws ten rows of it. What is in the deck is
 * kept elsewhere, as a number of copies for every card, and nothing but the drawing and the
 * cursor reads the list. So the list is made shorter or put in another order after the game has
 * filled it, and the game is asked to draw its rows again. */
#include "deck_find.h"

#include "button_icons.h"
#include "input_config.h"
#include "ui.h"

#include "recomp.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define LIST_SYSTEM 0x08a79670u
#define UPDATE 0x09a14420u
#define DRAW_ROWS 0x09a10880u
#define SET_CURSOR 0x09a10f10u          /* (deck, row on the screen, or -1) */
#define DRAW_BAR 0x09a0fc3cu

#define COUNTS 0x4cu                    /* halfwords, one for each character */
#define CARDS 0x50u                     /* halfwords, CARD_MAX for each character */
#define IN_DECK 0xe26u                  /* bytes, CARD_MAX for each character */
#define VIEW 0x6390u                    /* halfwords from here on */
#define TAB 0x6392u
#define CARD 0x6394u
#define ROW 0x6396u
#define INDEX 0x6398u
#define TOP 0x639au
#define STATE 0x639cu
#define SUB_STATE 0x639eu               /* a question is being asked */
#define FLAGS 0x63a8u
#define FLAG_TWO 1u                     /* two characters, each with a deck */
#define PRESSED 0x63b4u
#define STATE_TABS 1
#define STATE_LIST 2
#define EDIT_TABS 4
#define ROWS_SHOWN 10

#define CARD_MAX 0x24e
#define CARD_TABLE 0x08a910d4u
#define CARD_SIZE 0x34u
#define PLAYER 0x089eca20u              /* points at the player's data */
#define OWNED 0x5480u
#define KEY_LIMIT 0x91                  /* copies allowed in a deck */
#define KEY_SET 0x62
#define LIST_END (-19999)
#define VALUES_END (-9999)
#define NAME_KEY 0x08a75d70u
#define TEXTS 0x089f2ab0u               /* a count, then {file, key, first text, 0} */
#define TEXT_FILES 0x089f3ab4u

#define BUTTON_UP 0x0010u
#define BUTTON_RIGHT 0x0020u
#define BUTTON_DOWN 0x0040u
#define BUTTON_LEFT 0x0080u
#define BUTTON_TRIANGLE 0x1000u
#define BUTTON_CIRCLE 0x2000u

enum { NAME, LETTER, TYPE, COST, SET, COPIES, SORT, CLEAR, DONE, ROWS };

static const char *const s_types[] = {
    "Any", "Weapons", "Actions", "Movement", "Items", "Characters"};
static const struct { const char *text; int low, high; } s_costs[] = {
    {"Any", 0, 0}, {"4 or less", 0, 4}, {"5", 5, 5}, {"6", 6, 6}, {"7", 7, 7}, {"8", 8, 8},
    {"9 to 11", 9, 11}, {"12 or more", 12, 1000}};
static const char *const s_sets[] = {
    "Any", "MGS1", "MGS2", "MGS3", "CHRN", "ITGL", "SBST", "SBSS", "ULMT"};
static const char *const s_copies[COPIES_CHOICES] = {
    "Any", "In this deck", "Not in this deck", "Another copy can be added"};
static const char *const s_sorts[SORT_CHOICES] = {
    "As the tab does", "Name", "Lowest cost first", "Highest cost first", "Most copies first"};
#define COUNT_OF(list) ((int)(sizeof(list) / sizeof((list)[0])))

typedef struct {
    int16_t count[2], cards[2][CARD_MAX];
} Lists;

static DeckFilter s_filter;
static Lists s_game, s_shown;           /* as the game made them, and as they are left */
static int s_known;                     /* the two above are filled in */
static int s_apply;
static int s_open;
static UiMenu s_menu;

/* ---- the game's memory ---- */

static int in_memory(uint32_t address, uint32_t size) {
    return address >= 0x08800000u && address < 0x0a000000u - size;
}

static uint32_t rd(uint32_t address) {
    uint32_t value = 0;
    if (in_memory(address, 4)) memcpy(&value, g_mem + (address - 0x08000000u), 4);
    return value;
}

static int rd16(uint32_t address) {
    int16_t value = 0;
    if (in_memory(address, 2)) memcpy(&value, g_mem + (address - 0x08000000u), 2);
    return value;
}

static int rd8(uint32_t address) {
    return in_memory(address, 1) ? g_mem[address - 0x08000000u] : 0;
}

static void wr(uint32_t address, uint32_t value) {
    if (in_memory(address, 4)) memcpy(g_mem + (address - 0x08000000u), &value, 4);
}

static void wr16(uint32_t address, int value) {
    int16_t half = (int16_t)value;
    if (in_memory(address, 2)) memcpy(g_mem + (address - 0x08000000u), &half, 2);
}

static uint32_t find_deck(void) {
    uint32_t task = rd(LIST_SYSTEM);
    for (int i = 0; i < 128 && task && task != LIST_SYSTEM; i++) {
        uint32_t update = rd(task + 4u);
        if ((update == UPDATE || update == DECK_FIND_UPDATE) &&
            rd(task + 0x18u) << 4 >> 4 == task >> 4)
            return task;
        task = rd(task);
    }
    return 0;
}

/* ---- the cards ---- */

/* Something a card has: a list of {key, values.., -9999}, ended by -19999. As the game does, a
 * key without a value is 1. */
static int card_value(int card, int key, int missing) {
    uint32_t at = rd(CARD_TABLE + (uint32_t)card * CARD_SIZE + 0x14u);
    for (int i = 0; at && i < 512; i++) {
        int found = rd16(at);
        if (found == LIST_END) break;
        at += 2;
        if (found == key) {
            int value = rd16(at);
            return value == VALUES_END || value == LIST_END ? 1 : value;
        }
        for (; i < 512 && rd16(at) != VALUES_END; i++, at += 2)
            if (rd16(at) == LIST_END) return missing;
        at += 2;
    }
    return missing;
}

/* In the order the editor counts them along the bottom. */
static int card_type(int card) {
    if (card_value(card, 0x2b, 0)) return 5;
    if (card_value(card, 0x42, 0)) return 1;
    if (card_value(card, 0x40, 0)) return 2;
    return card_value(card, 0x41, 0) ? 4 : 3;
}

static int card_cost(int card) {
    return rd16(CARD_TABLE + (uint32_t)card * CARD_SIZE + 0x10u);
}

/* In the language being played. */
static void card_name(int card, char *out, size_t size) {
    uint32_t key = (rd(NAME_KEY) & 0xffffffu) | (uint32_t)rd8(rd(PLAYER) + 4u) << 24;
    uint32_t count = rd(TEXTS);
    size_t length = 0;
    for (uint32_t i = 0; i < count && i < 256; i++) {
        uint32_t entry = TEXTS + 4u + i * 16u;
        if (rd(entry + 4u) != key) continue;
        uint32_t file = rd(TEXT_FILES + rd(entry) * 4u), at = 0;
        uint32_t where = rd(file + 4u) + (rd(entry + 8u) + (uint32_t)card) * 4u;
        for (uint32_t k = 0; k < 4; k++) at |= (uint32_t)rd8(where + k) << (k * 8u);
        at = rd(file + 8u) + (at & 0x7fffffffu);
        while (length + 1 < size && rd8(at) >= ' ') out[length++] = (char)rd8(at++);
        break;
    }
    out[length] = 0;
}

static int contains(const char *text, const char *part) {
    for (; *text; text++) {
        size_t i = 0;
        while (part[i] && toupper((unsigned char)text[i]) == toupper((unsigned char)part[i])) i++;
        if (!part[i]) return 1;
    }
    return !*part;
}

static int owned(int card) {
    return (int8_t)rd8(rd(PLAYER) + OWNED + (uint32_t)card);
}

static int in_deck(uint32_t deck, int view, int card) {
    return rd8(deck + IN_DECK + (uint32_t)(view * CARD_MAX + card));
}

static char s_names[CARD_MAX][64];      /* of the cards in the list being made */

static int passes(uint32_t deck, int view, const DeckFilter *filter, int card) {
    const char *name = s_names[card];
    int mine = in_deck(deck, view, card);
    if (!contains(name, filter->name)) return 0;
    if (filter->letter && toupper((unsigned char)name[0]) != 'A' + filter->letter - 1) return 0;
    if (filter->type && card_type(card) != filter->type) return 0;
    if (filter->cost && (card_cost(card) < s_costs[filter->cost].low ||
                         card_cost(card) > s_costs[filter->cost].high))
        return 0;
    if (filter->set && card_value(card, KEY_SET, -1) != filter->set - 1) return 0;
    if (filter->copies == COPIES_IN_DECK) return mine > 0;
    if (filter->copies == COPIES_NOT_IN_DECK) return mine == 0;
    if (filter->copies == COPIES_CAN_ADD) {
        int other = (rd(deck + FLAGS) & FLAG_TWO) ? in_deck(deck, !view, card) : 0;
        return owned(card) - mine - other > 0 && mine < card_value(card, KEY_LIMIT, 4);
    }
    return 1;
}

static int before(int sort, int a, int b) {
    if (sort == SORT_NAME) return _stricmp(s_names[a], s_names[b]) < 0;
    if (sort == SORT_CHEAP) return card_cost(a) < card_cost(b);
    if (sort == SORT_DEAR) return card_cost(a) > card_cost(b);
    if (sort == SORT_OWNED) return owned(a) > owned(b);
    return 0;
}

int mga2_deck_find_list(uint32_t deck, int view, const DeckFilter *filter,
                        const int16_t *from, int count, int16_t *to) {
    int kept = 0;
    for (int i = 0; i < count && i < CARD_MAX; i++) {
        int card = from[i], at = kept;
        if (card < 0 || card >= CARD_MAX) continue;
        card_name(card, s_names[card], sizeof(s_names[card]));
        if (!passes(deck, view, filter, card)) continue;
        /* cards that are equal keep the game's order */
        while (at > 0 && before(filter->sort, card, to[at - 1])) {
            to[at] = to[at - 1];
            at--;
        }
        to[at] = (int16_t)card;
        kept++;
    }
    return kept;
}

static int is_set(const DeckFilter *filter) {
    static const DeckFilter none;
    return memcmp(filter, &none, sizeof(none)) != 0;
}

/* ---- the list ---- */

static void read_lists(uint32_t deck, Lists *lists) {
    memcpy(lists->count, g_mem + (deck + COUNTS - 0x08000000u), sizeof(lists->count));
    memcpy(lists->cards, g_mem + (deck + CARDS - 0x08000000u), sizeof(lists->cards));
}

static void write_lists(uint32_t deck, const Lists *lists) {
    memcpy(g_mem + (deck + COUNTS - 0x08000000u), lists->count, sizeof(lists->count));
    memcpy(g_mem + (deck + CARDS - 0x08000000u), lists->cards, sizeof(lists->cards));
}

static void run(CpuState *s, uint32_t address, uint32_t deck, uint32_t second) {
    RecompFn function = sr_lookup(address);
    s->r[4] = deck;
    s->r[5] = second;
    if (function) function(s);
    else dispatch(s, address);
}

static int same(const Lists *a, const Lists *b) {
    for (int view = 0; view < 2; view++) {
        int count = a->count[view];
        if (count != b->count[view] || count < 0 || count > CARD_MAX ||
            memcmp(a->cards[view], b->cards[view], (size_t)count * 2u))
            return 0;
    }
    return 1;
}

/* Put the filtered list in the game's place for it. In the list the cursor has to be on a card,
 * so filters that leave none are dropped there. */
static void apply(uint32_t deck) {
    int two = rd(deck + FLAGS) & FLAG_TWO, view = rd16(deck + VIEW) != 0;
    int list = rd16(deck + STATE) == STATE_LIST;
    memset(&s_shown, 0xff, sizeof(s_shown));
    for (int i = 0; i < 2; i++)
        s_shown.count[i] = (int16_t)mga2_deck_find_list(
            deck, i, &s_filter, s_game.cards[i], s_game.count[i], s_shown.cards[i]);
    if (list && !s_shown.count[view] && s_game.count[view]) {
        memset(&s_filter, 0, sizeof(s_filter));
        s_shown = s_game;
    }
    /* the other character is a button away from here, and must have a card to stand on too */
    if (two && !s_shown.count[!view]) {
        memcpy(s_shown.cards[!view], s_game.cards[!view], sizeof(s_shown.cards[0]));
        s_shown.count[!view] = s_game.count[!view];
    }
    write_lists(deck, &s_shown);
}

static void show(CpuState *s, uint32_t deck) {
    int view = rd16(deck + VIEW) != 0, count = s_shown.count[view], index = 0, top = 0;
    int list = rd16(deck + STATE) == STATE_LIST;
    if (list && count) {
        for (int i = 0; i < count; i++)     /* stay on the same card */
            if (s_shown.cards[view][i] == rd16(deck + CARD)) index = i;
        top = index - rd16(deck + ROW);
        if (top > count - ROWS_SHOWN) top = count - ROWS_SHOWN;
        if (top < index - ROWS_SHOWN + 1) top = index - ROWS_SHOWN + 1;
        if (top < 0) top = 0;
    }
    wr16(deck + INDEX, index);
    wr16(deck + TOP, top);
    wr16(deck + ROW, index - top);
    run(s, DRAW_ROWS, deck, 0);
    run(s, SET_CURSOR, deck, list ? (uint32_t)(index - top) : ~0u);
    run(s, DRAW_BAR, deck, 0);
}

static int editing(uint32_t deck) {
    int state = rd16(deck + STATE), tab = rd16(deck + TAB);
    return (state == STATE_TABS || state == STATE_LIST) && !rd16(deck + SUB_STATE) &&
           tab >= 0 && tab < EDIT_TABS;
}

/* The editor's update, then this: the list may just have been filled again. */
static void update(CpuState *s) {
    static Lists now;
    uint32_t deck = s->r[4];
    run(s, UPDATE, deck, s->r[5]);
    uint32_t result = s->r[2];
    if (rd(deck + 4u) == DECK_FIND_UPDATE && editing(deck)) {
        read_lists(deck, &now);
        if (!s_known || !same(&now, &s_shown)) {
            s_game = s_shown = now;
            s_known = 1;
            s_apply |= is_set(&s_filter);
        }
        if (s_apply) {
            apply(deck);
            show(s, deck);
        }
        s_apply = 0;
    }
    s->r[2] = result;
}

/* ---- the menu ---- */

static int matches(void) {
    static int16_t kept[CARD_MAX];
    uint32_t deck = find_deck();
    int view = rd16(deck + VIEW) != 0;
    return deck ? mga2_deck_find_list(deck, view, &s_filter, s_game.cards[view],
                                      s_game.count[view], kept) : 0;
}

static void put(char *out, size_t size, const char *text) { snprintf(out, size, "%s", text); }

static void menu_row(void *context, int index, UiRow *row) {
    static const char *const names[ROWS] = {
        "Name has", "Starts with", "Type", "Cost", "Set", "Copies", "Order", "Show every card",
        "Done"};
    (void)context;
    put(row->text, sizeof(row->text), names[index]);
    switch (index) {
    case NAME:
        snprintf(row->value, sizeof(row->value), "%s_", s_filter.name);
        break;
    case LETTER:
        if (s_filter.letter)
            snprintf(row->value, sizeof(row->value), "%c", 'A' + s_filter.letter - 1);
        else put(row->value, sizeof(row->value), "Any");
        break;
    case TYPE: put(row->value, sizeof(row->value), s_types[s_filter.type]); break;
    case COST: put(row->value, sizeof(row->value), s_costs[s_filter.cost].text); break;
    case SET: put(row->value, sizeof(row->value), s_sets[s_filter.set]); break;
    case COPIES: put(row->value, sizeof(row->value), s_copies[s_filter.copies]); break;
    case SORT: put(row->value, sizeof(row->value), s_sorts[s_filter.sort]); break;
    case CLEAR: row->greyed = !is_set(&s_filter); break;
    }
}

static void set_title(void) {
    int found = matches();
    snprintf(s_menu.title, sizeof(s_menu.title), "Find cards: %d shown", found);
    put(s_menu.help, sizeof(s_menu.help),
        found ? "Type a name. Left and right change the rest." :
                "No card on this tab matches.");
}

static void menu_change(void *context, int index, int step) {
    static const struct { int row, choices; int *value; } settings[] = {
        {LETTER, 27, &s_filter.letter}, {TYPE, COUNT_OF(s_types), &s_filter.type},
        {COST, COUNT_OF(s_costs), &s_filter.cost}, {SET, COUNT_OF(s_sets), &s_filter.set},
        {COPIES, COPIES_CHOICES, &s_filter.copies}, {SORT, SORT_CHOICES, &s_filter.sort}};
    (void)context;
    for (int i = 0; i < COUNT_OF(settings); i++)
        if (settings[i].row == index)
            *settings[i].value =
                (*settings[i].value + step + settings[i].choices) % settings[i].choices;
    set_title();
}

static void open_menu(void) {
    memset(&s_menu, 0, sizeof(s_menu));
    s_menu.count = ROWS;
    s_menu.row = menu_row;
    s_menu.change = menu_change;
    set_title();
    s_open = 1;
    sr_input_set_typing(1);
    ui_open(&s_menu);
}

static void close_menu(void) {
    s_open = 0;
    s_apply = 1;
    sr_input_set_typing(0);
    ui_close();
}

void mga2_deck_find_key(int key) {
    size_t length = strlen(s_filter.name);
    if (!s_open || !ui_active()) return;
    switch (key) {
    case SR_TYPED_UP: ui_step(BUTTON_UP); return;
    case SR_TYPED_DOWN: ui_step(BUTTON_DOWN); return;
    case SR_TYPED_LEFT: ui_step(BUTTON_LEFT); return;
    case SR_TYPED_RIGHT: ui_step(BUTTON_RIGHT); return;
    case SR_TYPED_ENTER: ui_step(BUTTON_CIRCLE); return;
    case SR_TYPED_ESCAPE: s_menu.state = UI_BACK; return;
    case SR_TYPED_DELETE:
        if (length) s_filter.name[length - 1] = 0;
        break;
    default:
        if (key >= 'a' && key <= 'z') key += 'A' - 'a';
        if (!(key >= 'A' && key <= 'Z') && !(key >= '0' && key <= '9') && key != ' ' &&
            key != '-' && key != '.' && key != '+')
            return;
        if (length + 1 >= sizeof(s_filter.name) || (key == ' ' && !length)) return;
        s_filter.name[length] = (char)key;
    }
    s_menu.cursor = NAME;
    /* the rest of the name stays zero, so that an empty filter compares equal */
    length = strlen(s_filter.name);
    memset(s_filter.name + length, 0, sizeof(s_filter.name) - length);
    set_title();
}

/* Whether F3 was pressed. What is typed while the search is open goes into it. */
static int poll_keys(void) {
    static int down;
    DWORD process = 0;
    int key;
    while (s_open && (key = sr_input_typed()) != 0) mga2_deck_find_key(key);
    int now = GetAsyncKeyState(VK_F3) < 0;
    if (now) GetWindowThreadProcessId(GetForegroundWindow(), &process);
    now = now && process == GetCurrentProcessId();
    int pressed = now && !down;
    down = now;
    return pressed;
}

void mga2_deck_find_step(void) {
    static const SrDispatchEntry hooks[] = {{DECK_FIND_UPDATE, update}};
    static const SrDispatchTable table = {"deck search", hooks, 1};
    static int ready, was_pressed;
    if (!g_mem) return;
    uint32_t deck = find_deck();
    if (!deck) {
        if (s_open) close_menu();
        s_known = s_apply = 0;
        memset(&s_filter, 0, sizeof(s_filter));
        ui_badge(NULL);
        return;
    }
    int find = poll_keys();
    if (!ready) ready = sr_activate_dispatch_table(&table) ? 1 : -1;
    if (ready < 1) return;
    if (rd(deck + 4u) == UPDATE) wr(deck + 4u, DECK_FIND_UPDATE);

    /* Triangle does nothing in the game while a tab is being chosen. */
    int pressed = rd16(deck + STATE) == STATE_TABS && (rd(deck + PRESSED) & BUTTON_TRIANGLE);
    find |= ui_badge_clicked() | (pressed && !was_pressed);
    was_pressed = pressed;
    if (s_open) {
        if (s_menu.state == UI_CHOSEN && s_menu.cursor == CLEAR) {
            memset(&s_filter, 0, sizeof(s_filter));
            set_title();
            s_menu.state = UI_OPEN;
        } else if (s_menu.state == UI_CHOSEN && s_menu.cursor > NAME &&
                   s_menu.cursor < CLEAR) {
            menu_change(NULL, s_menu.cursor, 1);
            s_menu.state = UI_OPEN;
        }
        if (find || s_menu.state != UI_OPEN || !editing(deck)) close_menu();
    } else if (find && s_known && editing(deck) && !ui_active()) open_menu();

    char text[96], key[24];
    if (!editing(deck) || !s_known || s_open) ui_badge(NULL);
    else {
        int view = rd16(deck + VIEW) != 0;
        const char *label = mga2_button_icon_name(SR_INPUT_TRIANGLE);
        put(key, sizeof(key), *label ? label : "Triangle");
        int pad = sr_input_active_device(NULL) == SR_DEVICE_GAMEPAD;
        if (pad && rd16(deck + STATE) != STATE_TABS) put(key, sizeof(key), "");
        if (is_set(&s_filter))
            snprintf(text, sizeof(text), "%s  %d of %d shown", pad ? key : "F3",
                     s_shown.count[view], s_game.count[view]);
        else snprintf(text, sizeof(text), "%s  Find cards", pad ? key : "F3");
        ui_badge(text);
    }
}
