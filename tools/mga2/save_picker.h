#ifndef MGA2_SAVE_PICKER_H
#define MGA2_SAVE_PICKER_H

#ifdef __cplusplus
extern "C" {
#endif

enum { SAVE_PICK_LOAD, SAVE_PICK_SAVE, SAVE_PICK_DELETE };
enum { SAVE_PICK_WAITING, SAVE_PICK_DONE, SAVE_PICK_CANCELLED, SAVE_PICK_NOTHING };

typedef struct {
    char name[21];                  /* what the game calls the slot */
    int exists;
    char title[80];
    char detail[100];
    char date[32];
    unsigned long long written;     /* larger is newer */
} SaveSlot;

/* The PSP's own list of saves, which the game leaves to the console. Copies the slots. */
void mga2_save_picker_open(int purpose, const SaveSlot *slots, int count);
/* See autosave.h. */
void mga2_autosave_known(const void *data, unsigned size);

/* Call every frame. Once this is SAVE_PICK_DONE the window is gone and `name` is set. */
int mga2_save_picker_poll(char name[21]);

#ifdef __cplusplus
}
#endif

#endif
