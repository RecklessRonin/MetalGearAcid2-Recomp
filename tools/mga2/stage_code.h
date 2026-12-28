#ifndef MGA2_STAGE_CODE_H
#define MGA2_STAGE_CODE_H

/* The stage modules hold many copies of the same functions, linked at different addresses.
 * share_code.py keeps one copy of each and describes every use of it here. */
#include "recomp.h"

typedef struct {
    const char *name;
    uint32_t base;
    const uint32_t *words;      /* the code expected at base; a call stands for any call */
} StageImage;

typedef struct {
    RecompFn self;
    const StageImage *image;
    const uint32_t *k;          /* values that differ between uses */
    const RecompFn *f;          /* functions it calls */
    const int32_t *runs;        /* its code: distance from `at` and number of words, in turn */
    uint32_t run_count;
    uint32_t at;                /* its address */
} StageCode;

#define STAGE_CALL 0x0c000000u

/* Whether the code in memory is what was translated. If not, the state is ready for the
 * interpreter and the function is not used again. */
int mga2_stage_enter(CpuState *s, const StageCode *code);

#endif
