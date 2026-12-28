#ifndef MGA2_ULTRAWIDE_H
#define MGA2_ULTRAWIDE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* More of the scene on screens wider than the PSP's.
 *
 * The game keeps drawing on its 480x272 picture. While that picture holds a 3D scene, all of it
 * is squeezed towards the middle by one factor and stretched back when it is shown, so the
 * scene gains at the sides and what is flat keeps its shape. Pictures without a scene, as menus
 * and films, are shown as they always were.
 *
 * The factor is 1 on a 16:9 screen, and then nothing here changes anything. Positions elsewhere
 * in the program stay those of the PSP's picture: the gained sides are left of 0 and right of
 * 480. */

/* The size of the window, before each picture is shown. */
void mga2_wide_window(int width, int height);

/* How much the window lets the picture be squeezed: 1 or less. */
float mga2_wide_factor(void);

/* For what is about to be drawn to a target. `scene` is set for 3D with perspective. `texture`
 * is the address of its picture or 0; `*whole` is set if that is itself a squeezed picture. */
float mga2_wide_draw(uint32_t target, int scene, uint32_t texture, int *whole);

/* A picture is finished and about to be shown. What is drawn to it until the call of
 * mga2_wide_done is put over it in the same shape. */
void mga2_wide_shown(uint32_t address);
void mga2_wide_done(void);

/* The factor the picture being shown was drawn with, and how wide to show it if that is less
 * than 1. It then has the full height of the window. */
float mga2_wide_shown_factor(void);
int mga2_wide_width(int width, int height);

/* A film's picture was put at an address of the game's memory. */
void mga2_wide_film(uint32_t address);

/* Across the PSP's picture to across the squeezed one. */
static inline float mga2_wide_x(float x, float factor) {
    return 240.0f + (x - 240.0f) * factor;
}

/* Squeezes flat points, of which there are `stride` bytes from one x to the next. `kind` is the
 * PSP's number for the kind of shape. What covers the picture from side to side still does,
 * unless it has a picture of its own, which would lose its shape. */
void mga2_wide_points(float *x, float *y, int stride, int count, int kind, int textured,
                      int clearing, float factor);

#ifdef __cplusplus
}
#endif

#endif
