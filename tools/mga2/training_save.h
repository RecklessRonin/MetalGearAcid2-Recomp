#ifndef MGA2_TRAINING_SAVE_H
#define MGA2_TRAINING_SAVE_H

/* The game switches SAVE off in the SYSTEM menu during the training, although saving works there and
 * CONTINUE comes back to the same turn. Nothing is saved by itself before the first mission after
 * the training, so that is an hour of play to lose. Switches it on again. Once per poll. */
void mga2_training_save_step(void);

#endif
