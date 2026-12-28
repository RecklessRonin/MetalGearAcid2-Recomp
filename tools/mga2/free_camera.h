#ifndef MGA2_FREE_CAMERA_H
#define MGA2_FREE_CAMERA_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Turn the view in play to any angle. The game keeps one angle for its camera and moves the
 * view there itself, around walls as usual; it only ever sets 45 degree stops. This sets the
 * angles in between, and looks at nothing else, so scenes with their own cameras are left
 * alone. L and R go on to the game's next stop.
 *
 * Call once per poll while a turn is on. `drag` is how far the pointer moved with the button
 * down, in game pixels. */
void mga2_free_camera(float drag);

/* How high and how far away that camera is. The game has one height and one distance for a map,
 * which it goes up from where walls are in the way; both are moved from there, within limits.
 * `drag` is up and down in game pixels, `wheel` in notches; call it every poll. While `on` is 0,
 * outside a turn, the game's own are put back. */
void mga2_camera_height(float drag, int wheel, int on);
/* Whether someone or something is being aimed at; call it before the one above. That is mostly
 * shown by a camera of its own, which has no distance to change: the wheel then takes its picture
 * from nearer or farther back, until the aiming is over. */
void mga2_camera_aim(int on);
uint32_t mga2_map_camera_task(void);

#ifdef __cplusplus
}
#endif

#endif
