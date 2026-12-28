/* Asks before the lesson about the deck editor. See deck_lesson.h. */
#include "deck_lesson.h"

#include "menu_pointer.h"
#include "recomp.h"
#include "solid_eye.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

#define STAGE_PATH 0x089f2a16u      /* of the current stage */
#define STORY 0x089eca28u           /* the story's variables; the first counts how far it is */
#define STORY_BEFORE 12
#define STORY_LESSON 13             /* set as the lesson begins, and 14 as it ends */

/* The loaded script is a list of blocks: a word each with its place, then where they start. */
#define SCRIPT_TABLE 0x08a7c3c8u
#define SCRIPT_BLOCKS 0x08a7c3d8u
#define MEMORY_START 0x08800000u
#define MEMORY_END 0x0a000000u
#define BLOCK_LESSON 213u
#define BLOCK_THEATRE 198u          /* "SOLID EYE THEATER added." */

/* The lesson's block is run three times: to begin, for the lesson, and to end. The middle part
 * only makes a list of what is to happen. It starts by counting itself and telling what is new. */
#define LESSON_PART 164u
#define TOLD 27u
static const unsigned char s_made[TOLD + 5] = {
    0x37, 0x12, 0x10, 0x01, 0x1f, 0xc3, 0xb6, 0xa0,                     /* the next part is 2 */
    0x6a, 0xc9, 0x2b, 0x08, 0x05, 0x06, 0x9d, 0x78, 0x77, 0xd0, 0x00,   /* wait */
    0x73, 0xc6, 0x00, 0x00, 0x73, 0xc7, 0x00, 0x00,                     /* what is new */
    0x74, 0x23, 0x00, 0xc1, 0x00};
/* While the player is asked: wait, and then the same part once more. */
static const unsigned char s_wait[] = {
    0x6a, 0xc9, 0x2b, 0x08, 0x05, 0x06, 0x9d, 0x78, 0x77, 0xc6, 0x00,
    0x6c, 0xc9, 0x2b, 0x08, 0x07, 0x06, 0x23, 0xf0, 0x29, 0x08, 0xd5, 0x00, 0x00, 0x00};
/* After what is new: the lesson's own last line, which ends the scene and starts the last part. */
static const unsigned char s_end[] = {
    0x6d, 0x0f, 0xc9, 0x2b, 0x08, 0x0a, 0x06, 0x23, 0xf0, 0x29, 0x08, 0x25, 0x00,
    0x08, 0xd5, 0x00, 0x00, 0x00};

static UiMenu s_question;
static int s_asking, s_answered;
static uint32_t s_part;             /* where the middle part is while it waits */
static unsigned char s_kept[TOLD + sizeof(s_end)];

static uint32_t block(uint32_t number) {
    uint32_t table = mga2_menu_read(SCRIPT_TABLE), blocks = mga2_menu_read(SCRIPT_BLOCKS);
    if (table < MEMORY_START || table >= MEMORY_END || blocks <= table || blocks >= MEMORY_END ||
        (blocks - table) / 4u < number)
        return 0;
    uint32_t at = blocks + mga2_menu_read(blocks) + 4u +
                  (mga2_menu_read(table + 4u + (number - 2u) * 4u) & 0xffffffu);
    return at >= MEMORY_START && at < MEMORY_END - 0x1000u ? at : 0;
}

static void lesson_row(void *context, int index, UiRow *row) {
    (void)context;
    snprintf(row->text, sizeof(row->text), index ? "Skip the training" : "Play the training");
    snprintf(row->detail, sizeof(row->detail), index ? "Go straight to the menu."
             : "A short lesson in changing your deck and upgrading cards.");
}

static void ask(void) {
    memset(&s_question, 0, sizeof(s_question));
    snprintf(s_question.title, sizeof(s_question.title), "Deck editor");
    s_question.tall = 1;
    s_question.count = 2;
    s_question.row = lesson_row;
    s_asking = 1;
    ui_open(&s_question);
}

static void hold(void) {
    uint32_t part = block(BLOCK_LESSON), theatre = block(BLOCK_THEATRE);
    if (!part || memcmp(SR_HOST(part + LESSON_PART), s_made, sizeof(s_made))) return;
    s_part = part + LESSON_PART;
    memcpy(s_kept, SR_HOST(s_part), sizeof(s_kept));
    memcpy(SR_HOST(s_part), s_wait, sizeof(s_wait));
    /* An empty block: its two bytes of kind and length, and then its end. */
    if (!SOLID_EYE_SHOW && theatre && *(unsigned char *)SR_HOST(theatre) == 0x8d)
        *(unsigned char *)SR_HOST(theatre + 2u) = 0;
}

static void go_on(int skip) {
    memcpy(SR_HOST(s_part), s_kept, sizeof(s_kept));
    if (skip) memcpy(SR_HOST(s_part + TOLD), s_end, sizeof(s_end));
    s_part = 0;
    s_answered = 1;
}

void mga2_deck_lesson_step(void) {
    uint32_t story = mga2_menu_read(STORY);
    int far = story ? (int)(mga2_menu_read(story) & 0xffffu) : 0;
    int there = (far == STORY_BEFORE || far == STORY_LESSON) &&
                !strncmp((const char *)SR_HOST(STAGE_PATH), "/stage/intermission/", 20);
    if (s_asking && (!there || s_question.state != UI_OPEN)) {
        s_asking = 0;
        ui_close();
        if (there) go_on(s_question.state == UI_CHOSEN && s_question.cursor == 1);
    }
    if (!there) {                   /* another stage brings its own script */
        s_part = 0;
        s_answered = 0;
        return;
    }
    if (s_answered) return;
    if (!s_part) hold();
    else if (far == STORY_LESSON && !s_asking && !ui_active()) ask();
}
