#ifndef MGA2_WHEEL_H
#define MGA2_WHEEL_H

#include "mouse_input.h"

/* The notches the wheel was turned, up is positive. Before anyone here is asked, the first of them
 * has already become a button press, for whatever the player bound the wheel to: with only the
 * rest, one slow notch did nothing at all. */
static inline int mga2_wheel_turned(const SrMouseInput *mouse) {
    int fresh = mouse->wheel_button && mouse->wheel_polls == SR_MOUSE_PRESS_POLLS;
    return mouse->wheel_steps + (!fresh ? 0 : mouse->wheel_button == SR_MOUSE_SCROLL_UP ? 1 : -1);
}

/* The same, and nobody else gets them. */
static inline int mga2_wheel_take(SrMouseInput *mouse) {
    int notches = mga2_wheel_turned(mouse);
    mouse->wheel_steps = 0;
    mouse->wheel_button = SR_MOUSE_NONE;
    mouse->wheel_gap = 0;
    return notches;
}

#endif
