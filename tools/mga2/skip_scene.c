/* Skipping scenes. See skip_scene.h. */
#include "skip_scene.h"

#include "film_mod.h"
#include "menu_pointer.h"
#include "recomp.h"
#include "ui.h"

#define BUTTON_CIRCLE 0x2000u

#define SURE 45                     /* polls: a film and the speech after it have a pause between */
#define TURN_POLLS 40               /* someone else's turn is not a scene */
#define PRESSED 3
#define RELEASED 4
#define NOTHING 1800                /* polls with neither speech nor a film: give up */
#define SHOWN 150                   /* pictures that "nothing to skip" stays */

static int s_on;
static int s_waiting, s_turn, s_quiet, s_press;
static uint32_t s_previous;
static unsigned s_film;
static const char *s_message;
static int s_shown;

int mga2_skip_on(void) {
    return s_on;
}

static void end(const char *message) {
    s_on = 0;
    s_message = message;
    s_shown = message ? SHOWN : 0;
}

void mga2_skip_ask(void) {
    if (s_on) {
        end(NULL);
        return;
    }
    if (ui_active()) return;            /* such as a word that is being typed */
    SceneKind scene = mga2_menu_scene();
    if (scene == SCENE_WAITING || scene == SCENE_TURN) {
        end("There is no scene to skip here");
        return;
    }
    s_on = 1;
    s_waiting = s_turn = s_quiet = s_press = 0;
    s_film = mga2_film_pictures();
}

uint32_t mga2_skip_buttons(uint32_t buttons) {
    uint32_t pressed = buttons & ~s_previous;
    s_previous = buttons;
    if (!s_on) return buttons;
    if (pressed || ui_active()) {
        end(NULL);
        return 0;
    }
    SceneKind scene = mga2_menu_scene();
    s_waiting = scene == SCENE_WAITING ? s_waiting + 1 : 0;
    s_turn = scene == SCENE_TURN ? s_turn + 1 : 0;
    if (s_waiting >= SURE || s_turn >= TURN_POLLS) {
        end(NULL);
        return 0;
    }
    if (scene == SCENE_TALK || mga2_film_pictures() != s_film) s_quiet = 0;
    else if (++s_quiet >= NOTHING) {
        end("Stopped skipping: nothing more happened");
        return 0;
    }
    s_film = mga2_film_pictures();
    if (scene != SCENE_TALK) {      /* let go at once: the press must not reach a menu */
        s_press = 0;
        return 0;
    }
    s_press = (s_press + 1) % (PRESSED + RELEASED);
    return s_press > RELEASED || !s_press ? BUTTON_CIRCLE : 0;
}

void mga2_skip_step(void) {
    if (s_on) ui_badge("Skipping the scene...  Any button stops");
    else if (s_shown > 0 && s_shown--) ui_badge(s_message);
}
