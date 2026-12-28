/* Hiding parts of the HUD, on made-up tasks. */
#include "hud_parts.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint8_t *g_mem;
static int failures;

static void wr(uint32_t a, uint32_t v) { memcpy(g_mem + (a - 0x08000000u), &v, 4); }
static unsigned rd(uint32_t a) {
    uint32_t v;
    memcpy(&v, g_mem + (a - 0x08000000u), 4);
    return v;
}
static unsigned flags(uint32_t layer) {
    uint16_t v;
    memcpy(&v, g_mem + (layer + 0x16u - 0x08000000u), 2);
    return v;
}
static void set(uint32_t layer, uint16_t v) { memcpy(g_mem + (layer + 0x16u - 0x08000000u), &v, 2); }

static void check(const char *what, unsigned got, unsigned expected) {
    if (got == expected) return;
    fprintf(stderr, "FAIL: %s: got %x, expected %x\n", what, got, expected);
    failures++;
}

static void task(uint32_t at, uint32_t next, uint32_t update, uint32_t layers, uint32_t count) {
    wr(at, next);
    wr(at + 4, update);
    wr(at + 0x40, at + 0x100);
    wr(at + 0x148, count);
    wr(at + 0x14c, layers);
}

int main(void) {
    const uint32_t list = 0x08a79890u, label = 0x09600000u, alert = 0x09601000u,
                   other = 0x09602000u, a = 0x09610000u, b = 0x09611000u, c = 0x09612000u;
    g_mem = calloc(1, 0x02000000u);
    if (!g_mem) return 1;
    wr(list, label);
    task(label, alert, 0x0886fc8cu, a, 2);
    task(alert, other, 0x0887b340u, b, 1);
    task(other, list, 0x08881a38u, c, 1);
    set(a + 0x18, 0x101);                       /* the game hides this one itself */
    mga2_hud_parts_step(0);
    check("nothing asked", flags(a), 0);
    mga2_hud_parts_step(HUD_LABELS);
    check("label", flags(a), 1);
    check("alert stays", flags(b), 0);
    check("others stay", flags(c), 0);
    set(a, 0x100);                              /* the game shows it again */
    mga2_hud_parts_step(HUD_LABELS | HUD_ALERT);
    check("hidden again", flags(a), 0x101);
    check("alert", flags(b), 1);
    mga2_hud_parts_step(0);
    check("back, other bits kept", flags(a), 0x100);
    check("alert back", flags(b), 0);
    check("the game's own choice", flags(a + 0x18), 0x101);
    mga2_hud_parts_step(HUD_LABELS | HUD_ALERT);
    wr(alert + 0x140, 0x7fffffffu);
    wr(label + 0x14c, 0x0bfffffcu);
    mga2_hud_parts_step(HUD_LABELS | HUD_ALERT);
    wr(list, list);
    mga2_hud_parts_step(HUD_LABELS | HUD_ALERT);
    mga2_hud_parts_step(0);

    /* the dial is three models and a layout of its own */
    const uint32_t dial = 0x09620000u, model = 0x09621000u, d = 0x09622000u;
    wr(list, dial);
    task(dial, label, 0x0886ec84u, d, 1);
    task(label, list, 0x089a38e0u, a, 2);
    set(a, 0);
    set(a + 0x18, 0);
    wr(dial + 0x4c, dial + 0x100);
    for (uint32_t i = 0; i < 3; i++) {
        wr(dial + 0x40 + 4 * i, model + 0x100 * i);
        wr(model + 0x100 * i + 0x5c, 0x40);
    }
    mga2_hud_parts_step(HUD_DIAL);
    check("dial backing", flags(d), 1);
    check("status stays", flags(a), 0);
    for (uint32_t i = 0; i < 3; i++)
        check("ring", rd(model + 0x100 * i + 0x5c), 0x3040);
    mga2_hud_parts_step(HUD_STATUS);
    check("status", flags(a) & flags(a + 0x18), 1);
    check("dial back", flags(d), 0);
    check("ring back", rd(model + 0x25c), 0x40);
    wr(model + 0x5c, 0x3040);                   /* the game hides it now */
    mga2_hud_parts_step(0);
    check("left to the game", rd(model + 0x5c), 0x3040);
    check("status back", flags(a), 0);
    mga2_hud_parts_step(HUD_DIAL);
    wr(dial + 0x54, 1);
    mga2_hud_parts_step(0);
    check("still the game's choice", rd(model + 0x5c), 0x3040);

    /* the buttons are in the other list */
    const uint32_t keys = 0x09630000u, k = 0x09632000u;
    wr(0x08a79780u, keys);
    task(keys, 0x08a79780u, 0x08879ed4u, k, 1);
    mga2_hud_parts_step(HUD_BUTTONS);
    check("buttons", flags(k), 1);
    mga2_hud_parts_step(0);
    check("buttons back", flags(k), 0);
    if (!failures) puts("hud parts: ok");
    return failures != 0;
}
