/* Rumble for a game without any. See rumble.h. */
#include "rumble.h"

#include "input_config.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LIST_SYSTEM 0x08a79670u
#define LIST_DISPLAY 0x08a79890u
#define CHARACTER_UPDATE 0x088201bcu
#define CHARACTER_LIFE 0x50u        /* halfwords: now, and at most */
#define CHARACTER_LIFE_MAX 0x52u

#define CAMERA 0x08a5be00u
#define CAMERA_TURN 0x40u
#define TURN_UPDATE 0x088df560u     /* at +0x14 */
#define TURN_CHARACTER 0x58u
#define TURN_STATE 0x134u
#define STATE_HAND 2                /* picking a card, which only the player does */

#define ALERT_UPDATE 0x0887b340u
#define ALERT_VALUE 0x50u           /* 10000 for each phase; above 20000 is a full alert */
#define ALERT_FULL 20000

#define MAX_CHARACTERS 64

extern uint8_t *g_mem;

typedef struct { uint32_t at; int life, most, mine; } Character;

static Character s_known[MAX_CHARACTERS];
static int s_count;
static int s_alert = -1;            /* the meter's value, or -1 with no meter */

static uint32_t rd(uint32_t address) {
    uint32_t value;
    if (address < 0x08800000u || address > 0x09fffffcu || (address & 3u)) return 0;
    memcpy(&value, g_mem + (address - 0x08000000u), sizeof(value));
    return value;
}

static int halves(uint32_t address, int high) {
    return (int16_t)(rd(address) >> (high ? 16 : 0));
}

static uint32_t player_character(void) {
    uint32_t turn = rd(rd(CAMERA) + CAMERA_TURN);
    if (!turn || rd(turn + 0x14u) != TURN_UPDATE || rd(turn + TURN_STATE + 8u) != turn ||
        halves(turn + TURN_STATE, 0) != STATE_HAND)
        return 0;
    return rd(turn + TURN_CHARACTER);
}

static void shake(float heavy, float light, int milliseconds) {
    static int log = -1;
    if (log < 0) log = getenv("SR_INPUT_LOG") != NULL;
    if (log)
        fprintf(stderr, "rumble: %.2f %.2f for %d ms\n", (double)heavy, (double)light, milliseconds);
    sr_input_rumble(heavy, light, milliseconds);
}

static const Character *known(uint32_t at) {
    for (int i = 0; i < s_count; i++)
        if (s_known[i].at == at) return &s_known[i];
    return NULL;
}

/* A hit on the player is strong, and more so the more life it takes; one on anyone else is a
 * light tap. */
static void hit(const Character *who, int lost) {
    float part = who->most > 0 ? (float)lost / (float)who->most : 0;
    if (part > 0.25f) part = 0.25f;
    if (who->mine) shake(0.55f + part * 1.8f, 0.4f + part * 2.0f, 180);
    else if (who->life <= 0) shake(0.35f, 0.35f, 160);
    else shake(0, 0.3f, 80);
}

static void watch_characters(void) {
    Character now[MAX_CHARACTERS];
    uint32_t player = player_character(), task = rd(LIST_SYSTEM);
    int count = 0;
    for (int i = 0; i < 256 && task && task != LIST_SYSTEM && count < MAX_CHARACTERS;
         i++, task = rd(task)) {
        if (rd(task + 4u) != CHARACTER_UPDATE) continue;
        Character *who = &now[count++];
        const Character *before = known(task);
        who->at = task;
        who->life = halves(task + CHARACTER_LIFE, 0);
        who->most = halves(task + CHARACTER_LIFE, 1);
        who->mine = task == player || (before && before->mine);
        /* someone else at the same place in memory has another amount at most */
        if (before && before->most == who->most && who->life < before->life)
            hit(who, before->life - who->life);
    }
    memcpy(s_known, now, sizeof(now[0]) * (size_t)count);
    s_count = count;
}

static void watch_alert(void) {
    uint32_t task = rd(LIST_DISPLAY);
    int value = -1;
    for (int i = 0; i < 128 && task && task != LIST_DISPLAY; i++, task = rd(task))
        if (rd(task + 4u) == ALERT_UPDATE) value = (int)rd(task + ALERT_VALUE);
    if (s_alert >= 0 && s_alert <= ALERT_FULL && value > ALERT_FULL)
        shake(0.7f, 0.5f, 350);
    s_alert = value;
}

void mga2_rumble_step(void) {
    if (!g_mem) return;
    watch_characters();
    watch_alert();
}
