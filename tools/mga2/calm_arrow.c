/* The arrow at the end of a page of text goes on and off ten times a second. The game shows it with a
 * moving picture that repeats, and gives every one of those a speed, so this one gets a lower one. */
#include "graphics_config.h"
#include "menu_pointer.h"
#include "recomp.h"

#include <string.h>

#define ARROW 0xbe7797u
#define LAYOUT_MOVING 0xa8u         /* a chain of the ones that run */
#define MOVING_ID 4u
#define MOVING_SPEED 0x18u          /* 1 is as made */
#define CALM_SPEED 0.05f            /* one step each picture, the least: on and off in 0.8 seconds */

void f_088cf268_game(CpuState *s);
/* The game's routine that starts one and lets it repeat: layout, id. */
void f_088cf268(CpuState *s) {
    uint32_t layout = s->r[4], id = s->r[5] & 0xffffffu;
    f_088cf268_game(s);
    const SrGraphicsConfig *config = sr_graphics_config_get();
    if (id != ARROW || !config || !config->calm_flashing) return;
    uint32_t moving = mga2_menu_read(layout + LAYOUT_MOVING), speed;
    const float calm = CALM_SPEED;
    memcpy(&speed, &calm, sizeof(speed));
    for (int i = 0; moving && i < 64; i++) {
        if (mga2_menu_read(moving + MOVING_ID) == id) mga2_menu_write(moving + MOVING_SPEED, speed);
        moving = mga2_menu_read(moving);
    }
}
