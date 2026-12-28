/* A part of the HUD is a task with a layout. Each layer of a layout has a hide bit which the
 * game's drawing routine (0x088cdf64) obeys, leaving the rest of the part's state alone. */
#include "hud_parts.h"

#include <stdint.h>
#include <string.h>

#define LIST_DISPLAY 0x08a79890u
#define LIST_CONTROL 0x08a79780u    /* where the buttons are */
#define LABEL_UPDATE 0x0886fc8cu
#define ALERT_UPDATE 0x0887b340u
#define STATUS_UPDATE 0x089a38e0u
#define DIAL_UPDATE 0x0886ec84u
#define BUTTONS_UPDATE 0x08879ed4u
#define PART_LAYOUT 0x40u
#define DIAL_MODELS 0x40u           /* three of them */
#define DIAL_LAYOUT 0x4cu
#define DIAL_STATE 0x54u            /* bit 0 while the game itself hides the dial */
#define MODEL_FLAGS 0x5cu
#define MODEL_HIDE 0x3000u
#define LAYER_SIZE 0x18u
#define LAYER_FLAGS 0x16u
#define LAYER_HIDE 1u
#define MAX_HIDDEN 256

extern uint8_t *g_mem;

static uint32_t s_hidden[MAX_HIDDEN];   /* layers hidden here, so only those are shown again */
static int s_count;

static int in_memory(uint32_t address, uint32_t size) {
    return address >= 0x08800000u && address < 0x0a000000u - size && !(address & 3u);
}

static uint32_t rd(uint32_t address) {
    uint32_t value = 0;
    if (in_memory(address, 4)) memcpy(&value, g_mem + (address - 0x08000000u), sizeof(value));
    return value;
}

static int find(uint32_t layer) {
    for (int i = 0; i < s_count; i++)
        if (s_hidden[i] == layer) return i;
    return -1;
}

static void set_layout(uint32_t layout, int hide) {
    uint32_t count = rd(layout + 0x48u), layer = rd(layout + 0x4cu);
    if (!layout || count > 16u) return;
    for (uint32_t i = 0; i < count; i++, layer += LAYER_SIZE) {
        uint16_t flags;
        uint8_t *at;
        int known = find(layer);
        if (!in_memory(layer, LAYER_SIZE)) return;
        at = g_mem + (layer + LAYER_FLAGS - 0x08000000u);
        memcpy(&flags, at, sizeof(flags));
        if (hide && !(flags & LAYER_HIDE)) {
            if (known < 0 && s_count == MAX_HIDDEN) return;
            if (known < 0) s_hidden[s_count++] = layer;
            flags |= LAYER_HIDE;
        } else if (!hide && known >= 0) {
            s_hidden[known] = s_hidden[--s_count];
            flags &= (uint16_t)~LAYER_HIDE;
        } else {
            continue;
        }
        memcpy(at, &flags, sizeof(flags));
    }
}

/* The ring is three models, which the game hides with these bits when it wants no dial. */
static void set_dial(uint32_t task, int hide) {
    static uint32_t hidden;
    set_layout(rd(task + DIAL_LAYOUT), hide);
    if (!hide && hidden != task) return;
    for (uint32_t i = 0; i < 3; i++) {
        uint32_t at = rd(task + DIAL_MODELS + i * 4u) + MODEL_FLAGS, flags = rd(at);
        if (!in_memory(at, 4)) return;
        if (hide) flags |= MODEL_HIDE;
        else if (!(rd(task + DIAL_STATE) & 1u)) flags &= ~MODEL_HIDE;
        memcpy(g_mem + (at - 0x08000000u), &flags, sizeof(flags));
    }
    hidden = hide ? task : 0;
}

static int set_list(uint32_t list, unsigned hide) {
    uint32_t task = rd(list);
    int seen = 0;
    for (int i = 0; i < 128 && task && task != list; i++, task = rd(task)) {
        unsigned part;
        switch (rd(task + 4u)) {
        case LABEL_UPDATE: part = HUD_LABELS; break;
        case ALERT_UPDATE: part = HUD_ALERT; break;
        case STATUS_UPDATE: part = HUD_STATUS; break;
        case BUTTONS_UPDATE: part = HUD_BUTTONS; break;
        case DIAL_UPDATE: part = HUD_DIAL; break;
        default: continue;
        }
        if (part == HUD_DIAL) set_dial(task, (hide & part) != 0);
        else set_layout(rd(task + PART_LAYOUT), (hide & part) != 0);
        seen = 1;
    }
    return seen;
}

void mga2_hud_parts_step(unsigned hide) {
    static unsigned hidden;             /* last time */
    if (!g_mem || (!hide && !hidden)) return;
    hidden = hide;
    /* with none of them the mission is over and its layers are gone */
    if (!(set_list(LIST_DISPLAY, hide) | set_list(LIST_CONTROL, hide))) s_count = 0;
}
