/* See training_save.h. */
#include "training_save.h"

#include "menu_pointer.h"
#include "solid_eye.h"

#define SAVE_ROW 2u                 /* of the SYSTEM menu */
#define ROW_FLAGS (SAVE_ROW * 16u + 4u)
#define ROW_KIND 6u                 /* these bits of the flags */
#define ROW_CHOICE 4u               /* 2 is greyed */
#define PLAYER 0x089eca24u          /* pointer to what is saved */
#define STAGE 0x28u                 /* its name; the training is "tu0000" and on */

void mga2_training_save_step(void) {
    uint32_t rows = mga2_system_rows(), player = mga2_menu_read(PLAYER);
    if (!rows || !player || (mga2_menu_read(player + STAGE) & 0xffffu) != ('t' | 'u' << 8)) return;
    uint32_t flags = mga2_menu_read(rows + ROW_FLAGS);
    if ((flags & ROW_KIND) != ROW_CHOICE)
        mga2_menu_write(rows + ROW_FLAGS, (flags & ~ROW_KIND) | ROW_CHOICE);
}
