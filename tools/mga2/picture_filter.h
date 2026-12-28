#ifndef MGA2_PICTURE_FILTER_H
#define MGA2_PICTURE_FILTER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MGA2_FILM_WIDTH 480
#define MGA2_FILM_HEIGHT 272
#define MGA2_FILM_SCALE_MAX 8

/* Do the parts of one piece of work at the same time: work is called with parts of 0 to count
 * that together are all of it, from several threads, and is over when this returns. */
void mga2_in_bands(void (*work)(void *with, uint32_t first, uint32_t last), void *with,
                   uint32_t count);

/* Enlarge a whole film picture with smooth steps between its pixels and no halos. to_pitch is
 * in bytes; to is only written, a row at a time, by several threads. */
void mga2_film_enlarge(const uint32_t *from, uint32_t scale, uint8_t *to, size_t to_pitch);

/* Remember a film picture just written at the game's own size, and ask later whether what is
 * there now is still that picture, untouched. */
void mga2_film_note(const void *pixels, size_t row_bytes);
int mga2_film_shown(const void *pixels, size_t row_bytes);

/* One film picture's colour, halfway between the four samples around a pixel. u is the plane of
 * interleaved pairs, half the size of the picture both ways. */
void mga2_film_colour(const uint8_t *uv, size_t stride, int width, int height, int x, int y,
                      int *u, int *v);

/* The next smaller size of a texture: every pixel is the average of the four it covers. */
void mga2_texture_half(const uint32_t *from, uint32_t width, uint32_t height, uint32_t *to);

#ifdef __cplusplus
}
#endif

#endif
