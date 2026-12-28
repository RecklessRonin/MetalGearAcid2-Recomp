/* The check of the code in memory before a shared stage function runs. */
#include "stage_code.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BASE 0x09a0b500u

uint8_t *g_mem;
uint8_t g_scratchpad[SR_SCRATCHPAD_SIZE];
int g_sr_gpu_vram_read_watch, g_sr_gpu_vram_write_watch;
int sr_sched_on;
int32_t sr_timeslice;
static RecompFn disabled;
static int yields, failures;

void sr_gpu_vram_read(uint32_t address, uint32_t bytes) { (void)address; (void)bytes; }
void sr_disable_native_function(RecompFn function) { disabled = function; }
void sr_yield(CpuState *s) { (void)s; yields++; sr_timeslice = 10; }

static void function(CpuState *s) { (void)s; }
/* words 0-2 and 5-6 are the function; 3 and 4 are data between them */
static const uint32_t words[] = {0x24020001u, STAGE_CALL, 0x03e00008u, 0u, 0u, 0x8fbf0000u, 0u};
static const int32_t runs[] = {-4, 3, 16, 2};      /* starts one word before the entry */
static const StageImage image = {"stage", BASE, words};
static const StageCode code = {function, &image, NULL, NULL, runs, 2, BASE + 4u};

static void put(int index, uint32_t word) {
    memcpy(g_mem + (BASE - SR_RAM_BASE) + index * 4, &word, 4);
}

static void check(const char *what, int expected) {
    CpuState cpu;
    memset(&cpu, 0, sizeof(cpu));
    cpu.r[4] = 1234;
    disabled = NULL;
    int entered = mga2_stage_enter(&cpu, &code);
    if (entered != expected || disabled != (expected ? NULL : function) || cpu.r[4] != 1234 ||
        (!expected && (cpu.pc != BASE + 4u || strcmp(cpu.interp_module, "stage")))) {
        fprintf(stderr, "FAIL: %s: entered %d, pc %08x\n", what, entered, cpu.pc);
        failures++;
    }
}

int main(void) {
    g_mem = calloc(1, 0x02000000u);
    if (!g_mem) return 1;
    for (int i = 0; i < 7; i++) put(i, words[i]);
    put(1, 0x0c123456u);
    check("the code as translated", 1);
    put(1, 0x0c654321u);
    check("a call to somewhere else", 1);
    put(3, 0x12345678u);
    check("data between the code", 1);
    put(1, 0x08123456u);
    check("a jump in place of the call", 0);
    put(1, 0x0c123456u);
    put(0, 0x24020002u);
    check("the first word changed", 0);
    put(0, words[0]);
    put(6, 1);
    check("the last word changed", 0);
    put(6, words[6]);
    sr_sched_on = 1;
    sr_timeslice = 1;
    check("the end of a time slice", 1);
    if (yields != 1) {
        fprintf(stderr, "FAIL: yielded %d times\n", yields);
        failures++;
    }
    if (!failures) puts("stage code tests passed");
    return failures != 0;
}
