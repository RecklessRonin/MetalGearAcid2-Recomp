/* Moving and resizing parts of the HUD. See hud_place.h.
 *
 * A layout is drawn by running its list of drawing steps, each a byte that picks a routine from
 * the table at 0x089eccf4. The list begins with step 0x0c and ends with 0x21. Those two go
 * through here while something has been moved: they put a NOP with a number into the graphics
 * commands, before and after the layout's own. When the commands are carried out, the points
 * between the two are moved, in fractions of a pixel, for every renderer.
 *
 * The camera's dial is also three models that hang in front of the camera. The game asks a
 * routine for the matrix of each, and what those answer is moved here. */
#include "hud_place.h"

#include "recomp.h"

#include <math.h>
#include <string.h>

#define LIST_CONTROL 0x08a79780u
#define LIST_DISPLAY 0x08a79890u
#define HAND_UPDATE 0x08888514u
#define CARD_UPDATE 0x08881a38u
#define DIAL_UPDATE 0x0886ec84u
#define LABEL_UPDATE 0x0886fc8cu

#define STEPS 0x089eccf4u
#define STEP_BEGIN 0x0cu
#define STEP_END 0x21u
#define BEGIN_ROUTINE 0x088b696cu
#define END_ROUTINE 0x088b70ecu
#define COMMANDS 0x08a8809cu        /* points at {.., .., where the next command goes} */
#define MODEL_ROUTINE 0x90u
#define MODEL_MATRIX 0x10u
#define VIEW_HEIGHT 0x1b0u          /* of the camera */
#define VIEW_SCALE 0x1c8u

/* Below the program, where the game has no code. */
#define HOOKS 0x08800010u
#define MARK 0x5a0000u
#define MARK_UNDER 0x5b0000u
#define LABEL_SLOTS 64

typedef struct {
    float size, x, y, move_x, move_y;       /* about the point x, y, which itself moves */
} Move;

typedef struct {
    uint32_t update;
    HudBox box;
    float hold_x, hold_y;                   /* the point that resizing leaves in place, 0 to 1 */
} Part;

static const Part s_parts[PLACE_COUNT] = {
    {0x089a38e0u, {6, 6, 90, 40}, 0, 0},
    {0x0887b340u, {166, 244, 314, 262}, 0.5f, 1},
    {DIAL_UPDATE, {3, 222, 69, 268}, 0, 1},
    {0x08879ed4u, {3, 116, 110, 260}, 0, 0.5f},         /* the left half; the right mirrors it */
    {LABEL_UPDATE, {265, 100, 302, 150}, 0, 0},
    {HAND_UPDATE, {4, 38, 476, 272}, 0.5f, 1},
    {0x08878e30u, {6, 38, 166, 134}, 0, 0},
};

static Move s_moves[PLACE_COUNT];
static int s_moved[PLACE_COUNT], s_any, s_open;
static Move s_labels[LABEL_SLOTS];          /* each about its own corner */
static int s_next_label;
static Move s_now;                          /* for the points being drawn */
static int s_now_mirrored;
static uint32_t s_under;                    /* layout with something drawn under it */
static uint32_t (*s_note_under)(void);
static void (*s_draw_under)(uint32_t);

static int in_memory(uint32_t address, uint32_t size) {
    return address >= 0x08800000u && address < 0x0a000000u - size && !(address & 3u);
}

static uint32_t rd(uint32_t address) {
    uint32_t value = 0;
    if (in_memory(address, 4)) memcpy(&value, g_mem + (address - 0x08000000u), 4);
    return value;
}

static void wr(uint32_t address, uint32_t value) {
    if (in_memory(address, 4)) memcpy(g_mem + (address - 0x08000000u), &value, 4);
}

static float rdf(uint32_t address) {
    uint32_t bits = rd(address);
    float value;
    memcpy(&value, &bits, 4);
    return value;
}

static void wrf(uint32_t address, float value) {
    uint32_t bits;
    memcpy(&bits, &value, 4);
    wr(address, bits);
}

/* ---- places ---- */

static float hold(float low, float high, float where) { return low + (high - low) * where; }

static Move move_of(int part, const SrGraphicsPlace *place) {
    const Part *p = &s_parts[part];
    Move move = {(float)place->size / 100.0f, hold(p->box.left, p->box.right, p->hold_x),
                 hold(p->box.top, p->box.bottom, p->hold_y), (float)place->x, (float)place->y};
    return move;
}

static void apply(const Move *move, float *x, float *y) {
    *x = move->x + move->move_x + (*x - move->x) * move->size;
    *y = move->y + move->move_y + (*y - move->y) * move->size;
}

static void apply_mirrored(const Move *move, float *x, float *y) {
    int right = *x >= 240.0f;
    if (right) *x = 480.0f - *x;
    apply(move, x, y);
    if (right) *x = 480.0f - *x;
}

HudBox mga2_hud_place_box(int part, int side, const SrGraphicsPlace *place) {
    HudBox box = s_parts[part].box;
    Move move = move_of(part, place);
    apply(&move, &box.left, &box.top);
    apply(&move, &box.right, &box.bottom);
    if (side) {
        float left = box.left;
        box.left = 480.0f - box.right;
        box.right = 480.0f - left;
    }
    return box;
}

int mga2_hud_place_limit(int part, SrGraphicsPlace *place) {
    SrGraphicsPlace before = *place;
    const HudBox *box = &s_parts[part].box;
    float width = part == PLACE_BUTTONS ? 240.0f : 480.0f;      /* halves do not cross over */
    int most = (int)(100.0f * fminf(width / (box->right - box->left),
                                    272.0f / (box->bottom - box->top)));
    if (place->size > 200) place->size = 200;
    if (place->size > most) place->size = most;
    if (place->size < 50) place->size = 50;
    if (part == PLACE_LABELS) {
        place->x = place->y = 0;
    } else {
        HudBox now = mga2_hud_place_box(part, 0, place);
        if (now.right > width) place->x -= (int)ceilf(now.right - width);
        else if (now.left < 0) place->x += (int)ceilf(-now.left);
        if (now.bottom > 272.0f) place->y -= (int)ceilf(now.bottom - 272.0f);
        else if (now.top < 0) place->y += (int)ceilf(-now.top);
    }
    return memcmp(&before, place, sizeof(before)) != 0;
}

/* ---- which part a layout is ---- */

static uint32_t layout_of(uint32_t task) {
    return rd(task + (rd(task + 4u) == DIAL_UPDATE ? 0x4cu : 0x40u));
}

static uint32_t find_task(uint32_t update) {
    static const uint32_t lists[] = {LIST_DISPLAY, LIST_CONTROL};
    for (int l = 0; l < 2; l++) {
        uint32_t task = rd(lists[l]);
        for (int i = 0; i < 128 && task && task != lists[l]; i++, task = rd(task))
            if (rd(task + 4u) == update) return task;
    }
    return 0;
}

/* The part a layout belongs to, or -1. Either the layout or the start of its list is given. */
static int part_of(uint32_t *layout, uint32_t steps) {
    static const uint32_t lists[] = {LIST_DISPLAY, LIST_CONTROL};
    for (int l = 0; l < 2; l++) {
        uint32_t task = rd(lists[l]);
        for (int i = 0; i < 128 && task && task != lists[l]; i++, task = rd(task)) {
            uint32_t update = rd(task + 4u), its;
            int part = update == CARD_UPDATE ? PLACE_CARDS : -1;
            for (int j = 0; j < PLACE_COUNT && part < 0; j++)
                if (s_parts[j].update == update) part = j;
            if (part < 0) continue;
            its = layout_of(task);
            if (!its || (steps ? rd(its + 0xa0u) != steps : its != *layout)) continue;
            /* cards elsewhere, as in the deck, are not the hand */
            if (update == CARD_UPDATE && !find_task(HAND_UPDATE)) return -1;
            *layout = its;
            return part;
        }
    }
    return -1;
}

/* The top left corner of what a label shows. */
static int label_corner(uint32_t layout, float *x, float *y) {
    uint32_t count = rd(layout + 0x54u), table = rd(layout + 0x60u);
    int found = 0;
    if (!table || count > 256u) return 0;
    for (uint32_t i = 1; i <= count; i++) {
        uint32_t node = rd(table + i * 4u), kind = rd(node + 0x14u), base, origin;
        float left, top;
        if (!node || (kind & 0x10000000u) || (kind & 15u) != 2u) continue;
        base = rd(node + 0x20u);
        origin = rd(node + 0x30u);
        left = (float)((int16_t)base + (int16_t)origin) / 16.0f;
        top = (float)((int16_t)(base >> 16) + (int16_t)(origin >> 16)) / 16.0f;
        if (!found || left < *x) *x = left;
        if (!found || top < *y) *y = top;
        found = 1;
    }
    return found;
}

static int label_move(uint32_t layout, Move *move) {
    *move = s_moves[PLACE_LABELS];
    return label_corner(layout, &move->x, &move->y);
}

void mga2_hud_place_seen(uint32_t layout, float *left, float *top, float *right, float *bottom) {
    int part;
    Move move;
    if (!s_any || (part = part_of(&layout, 0)) < 0 || !s_moved[part]) return;
    move = s_moves[part];
    if (part == PLACE_LABELS && !label_move(layout, &move)) return;
    if (part == PLACE_BUTTONS) {
        apply_mirrored(&move, left, top);
        apply_mirrored(&move, right, bottom);
    } else {
        apply(&move, left, top);
        apply(&move, right, bottom);
    }
}

/* ---- drawing ---- */

static void put_command(uint32_t command) {
    uint32_t state = rd(COMMANDS), at = rd(state + 8u) & 0x0fffffffu;
    if (!in_memory(state, 12) || !in_memory(at, 4)) return;
    wr(at, command);
    wr(state + 8u, rd(state + 8u) + 4u);
}

static void run(CpuState *s, uint32_t address) {
    RecompFn function = sr_lookup(address);
    if (function) function(s);
    else dispatch(s, address);
}

void mga2_hud_place_under(uint32_t layout, uint32_t (*note)(void), void (*draw)(uint32_t)) {
    s_under = draw ? layout : 0;
    s_note_under = note;
    s_draw_under = draw;
}

static void begin_layout(CpuState *s) {
    uint32_t layout = 0;
    int under = s_under && rd(s_under + 0xa0u) == s->r[4];
    int part = s_any ? part_of(&layout, s->r[4]) : -1;
    if (part >= 0 && s_moved[part]) {
        uint32_t slot = (uint32_t)part + 1u;
        if (part == PLACE_LABELS) {
            slot = 0;
            if (label_move(layout, &s_labels[s_next_label])) {
                slot = PLACE_COUNT + 1u + (uint32_t)s_next_label;
                s_next_label = (s_next_label + 1) % LABEL_SLOTS;
            }
        }
        if (slot) {
            put_command(MARK | slot);
            s_open = 1;
        }
    }
    run(s, BEGIN_ROUTINE);
    if (under) put_command(MARK_UNDER | (s_note_under() & 0xffffu));
}

static void end_layout(CpuState *s) {
    if (s_open) put_command(MARK);
    s_open = 0;
    run(s, END_ROUTINE);
}

int mga2_hud_marker(uint32_t data, int moving) {
    uint32_t slot = data & 0xffffu;
    if ((data & 0xff0000u) == MARK_UNDER && s_draw_under) s_draw_under(slot);
    if ((data & 0xff0000u) != MARK) return moving;
    if (!slot || slot > PLACE_COUNT + LABEL_SLOTS) return 0;
    s_now = slot > PLACE_COUNT ? s_labels[slot - PLACE_COUNT - 1u] : s_moves[slot - 1u];
    s_now_mirrored = slot == PLACE_BUTTONS + 1u;
    return 1;
}

void mga2_hud_point(float *x, float *y) {
    if (s_now_mirrored) apply_mirrored(&s_now, x, y);
    else apply(&s_now, x, y);
}

/* ---- the dial's models ---- */

static const uint32_t s_dial_routines[3] = {0x0886e6e8u, 0x0886e8a4u, 0x0886e928u};

/* The camera's matrix is at its start: right, up, towards the eye, then its position. The dial
 * is as far away as makes one unit a pixel, or half of one when the picture is twice as wide. */
static void place_model(CpuState *s, int which) {
    uint32_t camera = s->r[4], matrix = s->r[5] + MODEL_MATRIX;
    float at[3], units, seen_x, seen_y, x, y, near_by;
    const Move *move = &s_moves[PLACE_DIAL];
    run(s, s_dial_routines[which]);
    if (!s_moved[PLACE_DIAL]) return;
    for (uint32_t i = 0; i < 3; i++) {          /* where it is, as the camera sees it */
        at[i] = 0;
        for (uint32_t j = 0; j < 3; j++)
            at[i] += (rdf(matrix + 0x30u + j * 4u) - rdf(camera + 0x30u + j * 4u)) *
                     rdf(camera + i * 16u + j * 4u);
    }
    near_by = rdf(camera + VIEW_SCALE) * (float)((int32_t)rd(camera + VIEW_HEIGHT) / 2);
    if (!(near_by > 0) || !(at[2] < 0)) return;
    units = roundf(-at[2] / near_by);
    if (units < 1.0f || units > 4.0f) return;
    x = seen_x = 240.0f + at[0] / units;
    y = seen_y = 136.0f - at[1] / units;
    apply(move, &x, &y);
    for (uint32_t j = 0; j < 3; j++) {
        uint32_t to = matrix + 0x30u + j * 4u;
        wrf(to, rdf(to) + (x - seen_x) * units * rdf(camera + j * 4u) -
                    (y - seen_y) * units * rdf(camera + 16u + j * 4u));
        for (uint32_t i = 0; i < 3; i++)
            wrf(matrix + i * 16u + j * 4u, rdf(matrix + i * 16u + j * 4u) * move->size);
    }
}

static void dial_first(CpuState *s) { place_model(s, 0); }
static void dial_second(CpuState *s) { place_model(s, 1); }
static void dial_third(CpuState *s) { place_model(s, 2); }

/* ---- */

static const SrDispatchEntry s_hooks[] = {
    {HOOKS, begin_layout}, {HOOKS + 4u, end_layout},
    {HOOKS + 8u, dial_first}, {HOOKS + 12u, dial_second}, {HOOKS + 16u, dial_third},
};
static const SrDispatchTable s_table = {"hud places", s_hooks, 5};

/* Changes a pointer in the game only where it is known. */
static void swap(uint32_t at, uint32_t original, uint32_t hook, int use) {
    uint32_t now = rd(at);
    if (use && now == original) wr(at, hook);
    else if (!use && now == hook) wr(at, original);
}

void mga2_hud_place_step(const SrGraphicsPlace places[PLACE_COUNT]) {
    static int ready;
    int any = 0;
    if (!g_mem) return;
    for (int i = 0; i < PLACE_COUNT; i++) {
        SrGraphicsPlace place = places[i];
        mga2_hud_place_limit(i, &place);
        s_moved[i] = place.x || place.y || place.size != 100;
        s_moves[i] = move_of(i, &place);
        any |= s_moved[i];
    }
    any |= s_under != 0;
    if (any && !ready) ready = sr_activate_dispatch_table(&s_table) ? 1 : -1;
    if (ready < 1) return;
    s_any = any;
    swap(STEPS + STEP_BEGIN * 4u, BEGIN_ROUTINE, HOOKS, any);
    /* a layout already begun is still ended here */
    swap(STEPS + STEP_END * 4u, END_ROUTINE, HOOKS + 4u, any);
    uint32_t dial = find_task(DIAL_UPDATE);
    for (uint32_t i = 0; dial && i < 3; i++)
        swap(rd(dial + 0x40u + i * 4u) + MODEL_ROUTINE, s_dial_routines[i], HOOKS + 8u + i * 4u,
             s_moved[PLACE_DIAL]);
}
