/* Choosing a save slot, and asking before one is replaced or deleted. */
#include "save_picker.h"
#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_SLOTS 99

static SaveSlot s_slots[MAX_SLOTS];
static int s_count, s_purpose, s_asking;
static UiMenu s_list, s_question;

/* The game numbers its slots from 1, and keeps a mission saved part way in slot 0. */
static const char *slot_label(const SaveSlot *slot) {
    static char label[16];
    int number = atoi(slot->name);
    if (!strcmp(slot->name, SR_SAVE_AUTO)) return "Autosave";
    if (!number) return "In progress";
    snprintf(label, sizeof(label), "%d", number);
    return label;
}

static void slot_row(void *context, int index, UiRow *row) {
    (void)context;
    if (!s_count) {
        snprintf(row->text, sizeof(row->text), "No saved games");
        snprintf(row->detail, sizeof(row->detail), "Choose Back to return.");
        row->greyed = 1;
        return;
    }
    const SaveSlot *slot = &s_slots[index];
    if (slot->exists) {
        snprintf(row->text, sizeof(row->text), "%s   %s", slot_label(slot), slot->title);
        snprintf(row->detail, sizeof(row->detail), "%s", slot->detail);
        snprintf(row->value, sizeof(row->value), "%s", slot->date);
    } else {
        snprintf(row->text, sizeof(row->text), "%s   Empty", slot_label(slot));
    }
}

static void question_row(void *context, int index, UiRow *row) {
    (void)context;
    if (!index) snprintf(row->text, sizeof(row->text), "No, go back");
    else if (s_purpose == SAVE_PICK_SAVE) snprintf(row->text, sizeof(row->text), "Yes, replace it");
    else snprintf(row->text, sizeof(row->text), "Yes, delete it for good");
}

void mga2_save_picker_open(int purpose, const SaveSlot *slots, int count) {
    static const char *const titles[] = {"Load game", "Save game", "Delete a save"};
    int newest = -1;
    s_purpose = purpose;
    s_count = 0;
    s_asking = 0;
    for (int i = 0; i < count && s_count < MAX_SLOTS; i++) {
        if (!slots[i].exists && purpose != SAVE_PICK_SAVE) continue;
        s_slots[s_count] = slots[i];
        if (slots[i].exists && (newest < 0 || slots[i].written > s_slots[newest].written))
            newest = s_count;
        s_count++;
    }
    memset(&s_list, 0, sizeof(s_list));
    snprintf(s_list.title, sizeof(s_list.title), "%s", titles[purpose]);
    s_list.tall = 1;
    s_list.count = s_count ? s_count : 1;
    s_list.cursor = newest < 0 ? 0 : newest;
    s_list.row = slot_row;
    ui_open(&s_list);
}

static int finish(int result) {
    ui_close();
    return result;
}

int mga2_save_picker_poll(char name[21]) {
    if (s_asking) {
        if (s_question.state == UI_OPEN) return SAVE_PICK_WAITING;
        s_asking = 0;
        if (s_question.state == UI_BACK || !s_question.cursor) {
            int top = s_list.top;
            ui_open(&s_list);
            s_list.top = top;
            return SAVE_PICK_WAITING;
        }
    } else {
        if (s_list.state == UI_OPEN) return SAVE_PICK_WAITING;
        if (s_list.state == UI_BACK)
            return finish(s_count ? SAVE_PICK_CANCELLED : SAVE_PICK_NOTHING);
        const SaveSlot *slot = &s_slots[s_list.cursor];
        if (slot->exists && s_purpose != SAVE_PICK_LOAD) {
            memset(&s_question, 0, sizeof(s_question));
            snprintf(s_question.title, sizeof(s_question.title), "%s %s, %s?",
                     s_purpose == SAVE_PICK_SAVE ? "Replace" : "Delete",
                     slot_label(slot), slot->title);
            s_question.count = 2;
            s_question.row = question_row;
            s_asking = 1;
            ui_open(&s_question);
            return SAVE_PICK_WAITING;
        }
    }
    memcpy(name, s_slots[s_list.cursor].name, 21);
    return finish(SAVE_PICK_DONE);
}
