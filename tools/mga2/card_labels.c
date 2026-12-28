/* Mouse buttons above the card under the cursor. See card_labels.h. */
#include "card_labels.h"

#include "input_config.h"
#include "menu_pointer.h"
#include "recomp.h"
#include "ui.h"

/* Parts of the picture of the hand that the game shows and hides through their parents, so
 * nothing of the game's own is lost here. */
#define NODE_ARROWS 0xac54ceu       /* left and right of the card */
#define NODE_CHOICES 0x6aa461u      /* use or move, chosen with up and down */
#define NODE_FLAGS 0x14u
#define FLAG_SHOWN 0x00400000u
#define FLAG_CHANGED 0x00800000u

#define ICON 12.0f
#define TEXT 13.0f
#define SPACE 3.0f

static HandCard s_card;

/* Returns the node if it was shown. */
static uint32_t hide(uint32_t layout, uint32_t id) {
    uint32_t node = mga2_menu_node(layout, id);
    uint32_t flags = node ? mga2_menu_read(node + NODE_FLAGS) : 0;
    if (!(flags & FLAG_SHOWN)) return 0;
    mga2_menu_write(node + NODE_FLAGS, (flags & ~FLAG_SHOWN) | FLAG_CHANGED);
    return node;
}

static void show_again(uint32_t node) {
    if (node)
        mga2_menu_write(node + NODE_FLAGS,
                        mga2_menu_read(node + NODE_FLAGS) | FLAG_SHOWN | FLAG_CHANGED);
}

int mga2_card_labels_step(void) {
    return mga2_menu_hand(&s_card) && s_card.mouse && (s_card.use || s_card.move) &&
           sr_input_active_device(NULL) == SR_DEVICE_MOUSE;
}

void f_088ce33c_game(CpuState *s);
/* The game's routine that draws a layout, once its animations have moved. Those show both parts
 * again whenever a card or the whole hand comes up, so at any other time it is too late and they
 * are there for a picture. They are only hidden from this picture: which of them is shown stays
 * as the game has it, for whoever goes on with the keys. */
void f_088ce33c(CpuState *s) {
    HandCard hand;
    uint32_t arrows = 0, choices = 0;
    if (mga2_menu_hand(&hand) && hand.layout == s->r[4]) {
        int with_mouse = hand.mouse && sr_input_active_device(NULL) == SR_DEVICE_MOUSE;
        if (with_mouse) {
            arrows = hide(hand.layout, NODE_ARROWS);
            choices = hide(hand.layout, NODE_CHOICES);
        }
    }
    f_088ce33c_game(s);
    show_again(arrows);
    show_again(choices);
}

static float width_of(const char *word) {
    return word ? ICON + SPACE + ui_text_width(word, TEXT) : 0;
}

static float draw(float x, float y, int icon, const char *word) {
    if (!word) return x;
    ui_icon(icon, x, y + 0.5f, ICON, UI_YELLOW);
    ui_text(x + ICON + SPACE, y, 480, TEXT, UI_WHITE, word);
    return x + width_of(word) + 2 * SPACE;
}

void mga2_card_labels_draw(void) {
    const char *left = s_card.use, *right = s_card.move ? "MOVE" : NULL;
    if (!left) {                    /* either button moves: one is enough to say so */
        left = right;
        right = NULL;
    }
    float width = width_of(left) + (right ? 2 * SPACE + width_of(right) : 0);
    float x = (s_card.left + s_card.right - width) / 2, y = s_card.top - TEXT - 2;
    if (x < 2 * SPACE) x = 2 * SPACE;
    if (x + width > 480 - 2 * SPACE) x = 480 - 2 * SPACE - width;
    ui_box(x - SPACE, y, x + width + SPACE, y + TEXT, 0xd0000000u);
    x = draw(x, y, UI_ICON_LEFT, left);
    draw(x, y, UI_ICON_RIGHT, right);
}
