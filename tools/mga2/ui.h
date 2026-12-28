#ifndef MGA2_UI_H
#define MGA2_UI_H

#include "mouse_input.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Menus the port draws over the game, in the game's own 480x272 picture. They work with every
 * renderer, because they are drawn with PSP graphics commands, and take the game's buttons from
 * any device as well as the pointer. The game sees no buttons while one is open. */

typedef struct {
    char text[96];
    char detail[128];               /* second line, in tall rows */
    char value[48];                 /* on the right */
    int greyed;                     /* cannot be chosen */
} UiRow;

enum { UI_OPEN, UI_CHOSEN, UI_BACK };

typedef struct UiMenu {
    char title[96];
    char help[160];
    int tall;                       /* rows have a second line */
    int count, cursor, top;
    void (*row)(void *context, int index, UiRow *row);
    void (*change)(void *context, int index, int step);    /* left and right, or NULL */
    void *context;
    int state;
} UiMenu;

void ui_open(UiMenu *menu);
void ui_close(void);
int ui_active(void);

/* A screen that is not a list: it draws itself and takes the input whole. */
typedef struct {
    float x, y;                     /* the pointer */
    int moved, pressed, held;       /* of the left button */
    int wheel;                      /* notches, up is positive */
    uint32_t buttons, buttons_pressed;
} UiInput;
typedef struct {
    void (*step)(void *context, const UiInput *input);
    void (*draw)(void *context);
    void *context;
} UiCanvas;
void ui_open_canvas(const UiCanvas *canvas);
#define UI_YELLOW 0xff00f7ffu       /* alpha, blue, green, red */
#define UI_BLACK 0xff000000u
#define UI_WHITE 0xffffffffu
#define UI_GREY 0xff808080u
#define UI_PANEL 0xff141414u
void ui_box(float left, float top, float right, float bottom, uint32_t colour);
/* Any four corners in order, under the boxes and letters. */
void ui_shape(const float x[4], const float y[4], uint32_t colour);
void ui_shade(uint32_t colour);     /* over the whole picture, however wide */
/* Text that does not fit before `right` is cut off. */
void ui_text(float x, float y, float right, float height, uint32_t colour, const char *string);
float ui_text_width(const char *string, float height);
enum { UI_ICON_LEFT, UI_ICON_RIGHT, UI_ICONS };     /* a mouse with that button filled in */
void ui_icon(int icon, float x, float y, float size, uint32_t colour);

/* A small label at the bottom of the picture that can be clicked while no menu is open, or NULL. */
void ui_badge(const char *text);
int ui_badge_clicked(void);         /* once for every click */

/* One step of input: buttons newly pressed. Drawing is separate so this can be tested. */
void ui_step(uint32_t pressed);
void ui_scroll(int notches);         /* of the wheel, up is positive */
void ui_point(float x, float y, int moved, int clicked);

/* Hooks. The first runs just before a picture is shown; the second is asked for the buttons the
 * game may see; the third takes the pointer while a menu is open. */
void mga2_ui_present(uint32_t framebuffer, uint32_t format, uint32_t stride);
uint32_t mga2_ui_game_buttons(uint32_t buttons);
int mga2_ui_pointer(SrMouseInput *mouse);

#ifdef __cplusplus
}
#endif

#endif
