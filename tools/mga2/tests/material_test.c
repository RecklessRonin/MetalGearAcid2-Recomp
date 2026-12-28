/* Draws a lit triangle through the real command decoder and software renderer.
 * The game's equipment boxes set a white ambient colour, a black diffuse colour
 * and turn every light off, so ambient light alone gives them their colour. */
#include "card_mods.h"
#include "ge_shared.h"
#include "graphics_config.h"
#include "outline_policy.h"
#include "perf_stats.h"
#include "recomp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BELOW_RAM 0x04000000u
#define VERTICES 0x08900000u
#define PIXEL (0x04000000u + (20u * 512u + 20u) * 4u)

uint8_t *g_mem;
uint8_t g_scratchpad[0x4000];
volatile uint32_t sr_perf_alternate_mask;

void sr_oor(uint32_t a, uint32_t v, int store) {
    fprintf(stderr, "out of range %08x %08x %d\n", a, v, store);
    exit(1);
}
SrPerfCategory sr_perf_switch(SrPerfCategory category) { return category; }
void sr_perf_counter_add(SrPerfCounter counter, uint64_t value) {
    (void)counter; (void)value;
}
const SrGraphicsConfig *sr_graphics_config_get(void) {
    static SrGraphicsConfig config;
    return &config;
}
const SrMGA2CardMod *sr_mga2_card_mod_find(const GeState *state) {
    (void)state;
    return NULL;
}
int sr_mga2_card_mod_sample(
    const SrMGA2CardMod *mod, uint32_t u, uint32_t v, uint32_t *rgba) {
    (void)mod; (void)u; (void)v; (void)rgba;
    return 0;
}

static int failures;

static void op(uint32_t command, uint32_t data) {
    ge_execute_op(command << 24 | (data & 0xffffffu), 0);
}

static void opf(uint32_t command, float value) {
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    op(command, bits >> 8);
}

static void matrix(uint32_t number, int columns) {
    op(number, 0);
    for (int c = 0; c < 4; c++)
        for (int r = 0; r < columns; r++) opf(number + 1, r == c ? 1.0f : 0.0f);
}

static void expect(const char *what, uint32_t colour) {
    uint32_t got;
    memset(g_mem - BELOW_RAM, 0, 512u * 64u * 4u);
    op(0x10, 0x080000); op(0x01, VERTICES & 0xffffff);
    op(0x04, 3u << 16 | 3u);
    ge_list_end();
    memcpy(&got, g_mem + (int32_t)(PIXEL - 0x08000000u), sizeof(got));
    if ((got & 0xffffffu) != colour) {
        fprintf(stderr, "%s: wanted %06x, got %06x\n", what, colour, got & 0xffffffu);
        failures++;
    }
}

int main(void) {
    static const float triangle[3][6] = {
        {0, 0, 1, -1, 1, 0}, {0, 0, 1, 3, 1, 0}, {0, 0, 1, -1, -3, 0}};
    uint8_t *memory = calloc(1, BELOW_RAM + 0x04000000u);
    if (!memory) return 2;
    g_mem = memory + BELOW_RAM;
    memcpy(g_mem + (VERTICES - 0x08000000u), triangle, sizeof(triangle));

    ge_list_begin(0);
    op(0x9c, 0); op(0x9d, 0x040000 | 512); op(0xd2, 3);
    op(0x15, 0); op(0x16, 63u << 10 | 63u);
    op(0xd4, 0); op(0xd5, 63u << 10 | 63u);
    op(0x4c, 0); op(0x4d, 0);
    opf(0x42, 32); opf(0x43, -32); opf(0x44, 0);
    opf(0x45, 32); opf(0x46, 32); opf(0x47, 100);
    matrix(0x3a, 3); matrix(0x3c, 3); matrix(0x3e, 4);
    op(0x12, 0x1e0);              /* float normals and positions, no colour */
    op(0x17, 1);
    for (uint32_t i = 0; i < 4; i++) op(0x18 + i, 0);
    op(0x53, 0); op(0x54, 0); op(0x58, 0xff); op(0x5d, 0xff);

    op(0x5c, 0x8e0034); op(0x55, 0xffffff); op(0x56, 0x000000); op(0x57, 0);
    expect("ambient light with a black diffuse colour", 0x8e0034);
    op(0x56, 0x000000); op(0x55, 0xffffff);
    expect("the same colours set in the other order", 0x8e0034);
    op(0x55, 0x000000); op(0x56, 0xffffff);
    expect("no ambient colour and no lights", 0x000000);

    op(0x18, 1); op(0x5f, 0);
    opf(0x63, 0); opf(0x64, 0); opf(0x65, 1);
    op(0x8f, 0); op(0x90, 0x204060); op(0x91, 0);
    expect("a light on the diffuse colour", 0x204060);

    op(0x17, 0); op(0x55, 0x112233); op(0x56, 0xffffff);
    expect("an unlit face uses the ambient colour", 0x112233);

    free(memory);
    if (failures) return 1;
    puts("material tests passed");
    return 0;
}
