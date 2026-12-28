#ifndef MGA2_FILM_MOD_H
#define MGA2_FILM_MOD_H

/* Films from mods\films shown in place of the game's own, for example mods\films\opening.mp4.
 * The game's film keeps playing underneath: it sets the time, gives the sound, and is what the
 * player sees whenever the replacement has no picture to show. */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Mixes a 2,048-byte block of a film into a key; the first two blocks tell the films apart. */
uint64_t mga2_film_key(const void *block, uint64_t key);

/* A film starts: open its replacement, if there is one. */
void mga2_film_begin(uint64_t key);
/* The game's picture number `index` was written to `pixels`, row_bytes apart. */
void mga2_film_next(void *pixels, size_t row_bytes, unsigned index);
void mga2_film_end(void);
/* How many pictures of films the game has shown so far. */
unsigned mga2_film_pictures(void);

/* Draws the replacement for what the game last wrote to `pixels`, at scale times 480x272, blue
 * first. Returns 0 when there is none. */
int mga2_film_draw(const void *pixels, uint32_t scale, uint8_t *to, size_t to_pitch);

/* Saves the pictures of every film on the disc as NAME.mp4 without changing them, by default to
 * mods\films\originals. Returns 0, 1 when some failed, 2 when nothing could start. */
int mga2_film_export(const char *folder);

/* For tests: where to look for replacements, and a name for a key without a disc. */
void mga2_film_test(const char *folder, uint64_t key, const char *name);
/* For tests: how long to wait for a picture that is not decoded yet. The game waits 12 ms and
 * then keeps the one before, so on a busy PC what is shown depends on the time. */
void mga2_film_test_patience(unsigned ms);

#ifdef __cplusplus
}
#endif

#endif
