// The game's cache instructions must not stop the interpreter. It runs them when a long loop
// hands compiled routines over to it, as when the tutorial is finished.
#include "interp.h"

#include <cstdio>
#include <cstring>

static const uint32_t s_code[] = {
    0xbe5b0000u,    // cache 0x1b, 0(s2)
    0x24020007u,    // addiu v0, zero, 7
};

static bool read_code(void *, uint32_t address, void *output, std::size_t size) {
    std::memset(output, 0, size);
    if (size == 4 && address >= 0x08804000u && address < 0x08804000u + sizeof(s_code))
        std::memcpy(output, (const char *)s_code + (address - 0x08804000u), size);
    return true;
}

static bool write_nothing(void *, uint32_t, const void *, std::size_t) { return true; }

int main() {
    ref::CpuState state = {};
    state.pc = 0x08804000u;
    ref::Memory memory(nullptr, read_code, write_nothing);
    ref::StepResult result = ref::Run(
        &state, &memory, 2, nullptr, false, 0, nullptr, nullptr, nullptr, nullptr, nullptr,
        nullptr);
    if (result.reason != ref::StopReason::kStepLimit || state.r[2] != 7) {
        std::fprintf(stderr, "FAIL: stopped at 0x%08x, reason %d, v0 %u\n", result.pc,
                     (int)result.reason, state.r[2]);
        return 1;
    }
    std::puts("interpreter tests passed");
    return 0;
}
