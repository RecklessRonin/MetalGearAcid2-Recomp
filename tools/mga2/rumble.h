#ifndef MGA2_RUMBLE_H
#define MGA2_RUMBLE_H

#ifdef __cplusplus
extern "C" {
#endif

/* Shakes the controller when a hit lands and when an alert begins. The game has no rumble, so
 * this watches everyone's life and the alert meter. Once for every picture shown. */
void mga2_rumble_step(void);

#ifdef __cplusplus
}
#endif

#endif
