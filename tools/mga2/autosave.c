/* The automatic save. See autosave.h, and "Saving" in docs/FINDINGS.md.
 *
 * The game does not save its live state. At its own checkpoints it copies that aside, and its
 * save screen writes the copy: a version, the player's data, then the story script's variables.
 * Between missions the copy is complete, so the same bytes can be written without the screen. */
#include "autosave.h"
#include "save_words.h"

#include "graphics_config.h"
#include "menu_pointer.h"
#include "recomp.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

#define VERSION 0x08a9aefcu         /* the word a save starts with */
#define PLAYER 0x089eca24u          /* pointers to the copies */
#define SCRIPT 0x089eca2cu
#define PLAYER_SIZE 0xa28cu
#define SCRIPT_SIZE 0x1c00u
#define SAVE_SIZE (4u + PLAYER_SIZE + SCRIPT_SIZE)

#define PLAYED 0x3cu                /* in the player's data: two clocks, in frames */
#define CLOCKS 8u
#define TURNING 0x5ee4u             /* and how far the model behind that menu has turned */
#define TURNING_SIZE 0x20u
#define CLEARED 0x00u
#define LANGUAGE 0x04u
#define DIFFICULTY 0x48u
#define AREA 0x65u                  /* in the variables: what the save screen calls this place */

/* In the program of the menu between missions, which holds the save screen too. */
#define NAMES 0x09a264b0u           /* pointers to text, for each language */
#define NAMES_SIZE 0xccu
#define LANGUAGES 6u
#define NAME_TIME 2u
#define NAME_CLEARED 3u
#define NAME_DIFFICULTY 4u
#define NAME_AREA 8u
#define AREAS 24u
#define KEY 0x09a2435cu

#define SETTLED 30                  /* frames in the menu before looking */
#define AGAIN 120                   /* and between looks */
#define SHOWN 300                   /* frames that the message stays */
#define FAILED_SHOWN 900
#define FAILED_AGAIN 1800           /* frames until the next try */

int sr_savedata_store(const char *save, const char *file_name, const uint8_t *data,
                      uint32_t size, const uint8_t key[16], const char *title,
                      const char *save_title, const char *detail);

static int s_failed;                /* frames left of the message about it */
static uint64_t s_known;            /* the last one loaded or saved, without what always moves */

static uint32_t rd(uint32_t address) {
    uint32_t value;
    memcpy(&value, g_mem + (address - 0x08000000u), 4);
    return value;
}

static int in_memory(uint32_t address, uint32_t size) {
    return address >= 0x08800000u && address <= 0x0a000000u - size;
}

static uint64_t sum_of(const uint8_t *data) {
    uint64_t sum = 14695981039346656037ull;
    for (uint32_t i = 0; i < SAVE_SIZE; i++) {
        if (i - (4u + PLAYED) < CLOCKS || i - (4u + TURNING) < TURNING_SIZE) continue;
        sum = (sum ^ data[i]) * 1099511628211ull;
    }
    return sum;
}

void mga2_autosave_known(const void *data, uint32_t size) {
    if (data && size == SAVE_SIZE) s_known = sum_of(data);
}

static const char *name(uint32_t language, uint32_t index) {
    uint32_t text = rd(NAMES + language * NAMES_SIZE + index * 4u);
    if (!in_memory(text, 128)) return NULL;
    const char *found = (const char *)g_mem + (text - 0x08000000u);
    return found[0] && memchr(found, 0, 128) ? found : NULL;
}

static int store(const uint8_t *data) {
    const uint8_t *player = data + 4, *script = player + PLAYER_SIZE;
    uint32_t frames, difficulty, area = script[AREA];
    int16_t language, cleared;
    char detail[512];
    memcpy(&frames, player + PLAYED, 4);
    memcpy(&difficulty, player + DIFFICULTY, 4);
    memcpy(&language, player + LANGUAGE, 2);
    memcpy(&cleared, player + CLEARED, 2);
    if (language < 0 || language >= (int)LANGUAGES || area > AREAS) return 0;
    if (difficulty > 3u) difficulty = 3u;
    const char *title = name((uint32_t)language, 0), *place = name((uint32_t)language, NAME_AREA + area);
    const char *level = name((uint32_t)language, NAME_DIFFICULTY + difficulty);
    const char *time = name((uint32_t)language, NAME_TIME);
    const char *times = name((uint32_t)language, NAME_CLEARED);
    if (!title || !place || !level || !time || !times) return 0;
    uint32_t seconds = frames / 30u;
    snprintf(detail, sizeof(detail), "%s\n%s %02u:%02u:%02u\n%s %d\n", level, time,
             seconds / 3600u, seconds / 60u % 60u, seconds % 60u, times, cleared);
    return sr_savedata_store(SR_SAVE_AUTO, "00000000.000", data, SAVE_SIZE,
                             g_mem + (KEY - 0x08000000u), title, place, detail);
}

void mga2_save_failed(void) {
    fprintf(stderr, "save: could not be written\n");
    s_failed = FAILED_SHOWN;
}

void mga2_autosave_step(void) {
    static uint8_t data[SAVE_SIZE];
    static int settled, shown;
    if (s_failed && s_failed--) ui_badge("NOT SAVED: the save folder cannot be written");
    else if (shown && shown--) ui_badge("Autosaved");
    const SrGraphicsConfig *graphics = sr_graphics_config_get();
    if (!g_mem || !graphics || !graphics->autosave || !mga2_menu_between_missions()) {
        settled = 0;
        return;
    }
    if (++settled < SETTLED) return;
    settled = SETTLED - AGAIN;
    uint32_t player = rd(PLAYER), script = rd(SCRIPT);
    if (!in_memory(player, PLAYER_SIZE) || !in_memory(script, SCRIPT_SIZE)) return;
    memcpy(data, g_mem + (VERSION - 0x08000000u), 4);
    memcpy(data + 4, g_mem + (player - 0x08000000u), PLAYER_SIZE);
    memcpy(data + 4 + PLAYER_SIZE, g_mem + (script - 0x08000000u), SCRIPT_SIZE);
    uint64_t sum = sum_of(data);
    if (sum == s_known) return;
    if (!store(data)) {
        settled = SETTLED - FAILED_AGAIN;
        mga2_save_failed();
        return;
    }
    s_known = sum;
    s_failed = 0;
    mga2_save_icon_show();
    shown = SHOWN;
}
