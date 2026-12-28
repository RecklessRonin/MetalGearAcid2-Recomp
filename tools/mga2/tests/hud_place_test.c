/* Moving and resizing parts of the HUD, on made-up tasks and layouts. */
#include "hud_place.h"
#include "recomp.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint8_t *g_mem;
static int failures, original_begin, original_end;
static const SrDispatchTable *hooks;
static CpuState cpu;

static void first(CpuState *s) { (void)s; original_begin++; }
static void last(CpuState *s) { (void)s; original_end++; }
static void model(CpuState *s);
RecompFn sr_lookup(uint32_t address) {
    return address == 0x088b696cu ? first : address == 0x088b70ecu ? last :
           address == 0x0886e6e8u ? model : NULL;
}
void dispatch(CpuState *s, uint32_t target) { (void)s; (void)target; }
int sr_activate_dispatch_table(const SrDispatchTable *table) { hooks = table; return 1; }

static void wr(uint32_t a, uint32_t v) { memcpy(g_mem + (a - 0x08000000u), &v, 4); }
static uint32_t rd(uint32_t a) { uint32_t v; memcpy(&v, g_mem + (a - 0x08000000u), 4); return v; }
static void wrf(uint32_t a, float v) { memcpy(g_mem + (a - 0x08000000u), &v, 4); }
static float rdf(uint32_t a) { float v; memcpy(&v, g_mem + (a - 0x08000000u), 4); return v; }

static void check(const char *what, double got, double expected) {
    if (fabs(got - expected) < 0.01) return;
    fprintf(stderr, "FAIL: %s: got %g, expected %g\n", what, got, expected);
    failures++;
}

static void task(uint32_t at, uint32_t next, uint32_t update, uint32_t layout) {
    wr(at, next);
    wr(at + 4, update);
    wr(at + 0x40, layout);
    wr(layout + 0xa0, layout + 0x100);
}

static void call(uint32_t step, uint32_t list) {
    uint32_t to = rd(0x089eccf4u + step * 4);
    cpu.r[4] = list;
    for (uint32_t i = 0; i < hooks->count; i++)
        if (hooks->entries[i].address == to) hooks->entries[i].function(&cpu);
}

/* the dial 207 left of the middle and 100 below it, 300 away */
#define CAMERA 0x09630000u
#define MODEL 0x09631000u
static void model(CpuState *s) {
    (void)s;
    for (uint32_t i = 0; i < 16; i++) wrf(MODEL + 0x10 + i * 4, i % 5 ? 0.0f : 1.0f);
    wrf(MODEL + 0x40, 1000 - 207.0f);
    wrf(MODEL + 0x44, -100);
    wrf(MODEL + 0x48, -300);
}

int main(void) {
    const uint32_t list = 0x08a79890u, controls = 0x08a79780u, status = 0x09600000u,
                   hand = 0x09601000u, card = 0x09602000u, label = 0x09603000u,
                   buttons = 0x09604000u, state = 0x09610000u, commands = 0x09611000u;
    SrGraphicsConfig config;
    float x, y, r, b;
    memset(&config, 0, sizeof(config));
    for (int i = 0; i < PLACE_COUNT; i++) config.places[i].size = 100;
    SrGraphicsPlace *p = config.places;
    g_mem = calloc(1, 0x02000000u);
    if (!g_mem) return 1;
    wr(0x089eccf4u + 0x0c * 4, 0x088b696cu);
    wr(0x089eccf4u + 0x21 * 4, 0x088b70ecu);
    wr(0x08a8809cu, state);
    wr(state + 8, commands);
    wr(list, status);
    task(status, card, 0x089a38e0u, status + 0x200);
    task(card, label, 0x08881a38u, card + 0x200);
    task(label, list, 0x0886fc8cu, label + 0x200);
    wr(controls, buttons);
    task(buttons, controls, 0x08879ed4u, buttons + 0x200);

    mga2_hud_place_step(p);
    check("nothing changed, nothing touched", rd(0x089eccf4u + 0x0c * 4), 0x088b696cu);
    x = 30, y = 20, r = 40, b = 30;
    mga2_hud_place_seen(status + 0x200, &x, &y, &r, &b);
    check("seen where it is", x + y + r + b, 120);

    p[PLACE_STATUS] = (SrGraphicsPlace){100, 10, 200};
    mga2_hud_place_step(p);
    check("begin goes through here", rd(0x089eccf4u + 0x0c * 4) != 0x088b696cu, 1);
    call(0x0c, status + 0x300);
    check("the game's own runs", original_begin, 1);
    check("marked", rd(commands) >> 16, 0x5a);
    check("one command", rd(state + 8) - commands, 4);
    check("moving", mga2_hud_marker(rd(commands), 0), 1);
    x = 16, y = 16;                             /* 10 from the corner at 6, 6 */
    mga2_hud_point(&x, &y);
    check("point across", x, 126);
    check("point down", y, 36);
    call(0x21, status + 0x300);
    check("unmarked", rd(commands + 4), 0x5a0000);
    check("still", mga2_hud_marker(rd(commands + 4), 1), 0);
    check("another NOP changes nothing", mga2_hud_marker(0x123456, 1), 1);
    check("ended by the game's own", original_end, 1);
    x = 16, y = 16, r = 26, b = 26;
    mga2_hud_place_seen(status + 0x200, &x, &y, &r, &b);
    check("seen across", x, 126);
    check("seen bigger", r - x, 20);
    call(0x0c, label + 0x300);
    call(0x21, label + 0x300);
    check("others are left alone", rd(state + 8) - commands, 8);

    p[PLACE_CARDS] = (SrGraphicsPlace){0, 0, 50};
    mga2_hud_place_step(p);
    call(0x0c, card + 0x300);
    check("a card without a hand", rd(state + 8) - commands, 8);
    wr(label, hand);
    task(hand, list, 0x08888514u, hand + 0x200);
    call(0x0c, card + 0x300);
    check("a card in the hand", rd(state + 8) - commands, 12);
    mga2_hud_marker(rd(commands + 8), 0);
    x = 240, y = 72;
    mga2_hud_point(&x, &y);
    check("towards the bottom", y, 172);
    check("and the middle", x, 240);
    call(0x21, card + 0x300);

    /* the halves of the buttons mirror each other */
    p[PLACE_BUTTONS] = (SrGraphicsPlace){10, -20, 50};
    mga2_hud_place_step(p);
    x = 3, y = 188, r = 23, b = 188;
    mga2_hud_place_seen(buttons + 0x200, &x, &y, &r, &b);
    check("left half", x, 13);
    check("left half up", y, 168);
    check("left half inwards", r, 23);
    x = 457, y = 188, r = 477, b = 188;
    mga2_hud_place_seen(buttons + 0x200, &x, &y, &r, &b);
    check("right half", r, 467);
    check("right half inwards", x, 457);

    /* a label grows from its own corner */
    const uint32_t nodes = 0x09620000u, node = 0x09620100u;
    wr(label + 0x254, 1);
    wr(label + 0x260, nodes);
    wr(nodes + 4, node);
    wr(node + 0x14, 2);
    wr(node + 0x20, 300u * 16u | (100u * 16u) << 16);
    p[PLACE_LABELS] = (SrGraphicsPlace){0, 0, 150};
    mga2_hud_place_step(p);
    x = 300, y = 100, r = 320, b = 110;
    mga2_hud_place_seen(label + 0x200, &x, &y, &r, &b);
    check("corner stays", x + y, 400);
    check("bigger", r, 330);

    /* nothing goes off the screen, whatever is asked for */
    for (int part = 0; part < PLACE_COUNT; part++)
        for (int size = -50; size <= 400; size += 25)
            for (int at = -600; at <= 600; at += 40) {
                SrGraphicsPlace place = {at, -at, size};
                mga2_hud_place_limit(part, &place);
                HudBox box = mga2_hud_place_box(part, 0, &place);
                if (part == PLACE_LABELS) continue;
                if (box.left < 0 || box.top < 0 || box.right > 480 || box.bottom > 272 ||
                    place.size < 50 || place.size > 200) {
                    fprintf(stderr, "FAIL: part %d at %d size %d is off the screen\n", part, at, size);
                    failures++;
                }
                if (mga2_hud_place_limit(part, &place)) check("limits settle", 0, 1);
            }
    for (int part = 0; part < PLACE_COUNT; part++) {
        SrGraphicsPlace place = {0, 0, 100};
        check("the usual place is allowed", mga2_hud_place_limit(part, &place), 0);
    }

    /* the dial's models, seen by a camera at x 1000 */
    const uint32_t dial = 0x09632000u;
    wr(list, dial);
    task(dial, list, 0x0886ec84u, dial + 0x200);
    wr(dial + 0x4c, dial + 0x200);
    for (uint32_t i = 0; i < 3; i++) wr(dial + 0x40 + i * 4, MODEL + i * 0x1000);
    wr(MODEL + 0x90, 0x0886e6e8u);
    for (uint32_t i = 0; i < 4; i++) wrf(CAMERA + i * 20, 1);
    wrf(CAMERA + 0x30, 1000);
    wr(CAMERA + 0x1b0, 200);
    wrf(CAMERA + 0x1c8, 3);
    p[PLACE_DIAL] = (SrGraphicsPlace){20, -30, 50};
    mga2_hud_place_step(p);
    check("the model asks here", rd(MODEL + 0x90) != 0x0886e6e8u, 1);
    cpu.r[4] = CAMERA;
    cpu.r[5] = MODEL;
    hooks->entries[2].function(&cpu);
    x = 33, y = 236;
    r = b = 0;
    mga2_hud_place_seen(dial + 0x200, &x, &y, &r, &b);
    check("model with its letters", rdf(MODEL + 0x40), 1000 + x - 240);
    check("and up", rdf(MODEL + 0x44), 136 - y);
    check("as far away", rdf(MODEL + 0x48), -300);
    check("half the size", rdf(MODEL + 0x10), 0.5);

    for (int i = 0; i < PLACE_COUNT; i++) p[i] = (SrGraphicsPlace){0, 0, 100};
    mga2_hud_place_step(p);
    check("put back", rd(0x089eccf4u + 0x0c * 4), 0x088b696cu);
    check("and the end", rd(0x089eccf4u + 0x21 * 4), 0x088b70ecu);
    check("and the model", rd(MODEL + 0x90), 0x0886e6e8u);
    free(g_mem);
    if (!failures) printf("hud place tests passed\n");
    return failures != 0;
}
