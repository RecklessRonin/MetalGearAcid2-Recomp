#include "stage_code.h"

static int same(uint32_t address, const uint32_t *expected, uint32_t count) {
    const uint32_t *words = (const uint32_t *)SR_HOST(address);
    uint32_t different = 0;
    sr_prepare_read(address, count * 4u);
    for (uint32_t i = 0; i < count; i++)
        different |= (words[i] ^ expected[i]) & (expected[i] == STAGE_CALL ? 0xfc000000u : ~0u);
    return !different;
}

int mga2_stage_enter(CpuState *s, const StageCode *code) {
    SR_YIELD(s);
    for (uint32_t i = 0; i < code->run_count; i++) {
        uint32_t address = code->at + (uint32_t)code->runs[i * 2];
        if (same(address, code->image->words + (address - code->image->base) / 4u,
                 (uint32_t)code->runs[i * 2 + 1]))
            continue;
        sr_disable_native_function(code->self);
        s->pc = code->at;
        s->interp_module = code->image->name;
        return 0;
    }
    return 1;
}
