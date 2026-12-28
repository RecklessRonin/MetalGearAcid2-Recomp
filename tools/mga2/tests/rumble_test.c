/* What shakes the controller, on made-up characters. */
#include "rumble.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint8_t *g_mem;
static int failures, shakes;
static float heavy, light;

void sr_input_rumble(float h, float l, int milliseconds) {
    (void)milliseconds;
    shakes++;
    heavy = h;
    light = l;
}

static void wr(uint32_t a, uint32_t v) { memcpy(g_mem + (a - 0x08000000u), &v, 4); }

static void check(const char *what, int got, int expected) {
    if (got == expected) return;
    fprintf(stderr, "FAIL: %s: got %d, expected %d\n", what, got, expected);
    failures++;
}

static int step(void) {
    shakes = 0;
    mga2_rumble_step();
    return shakes;
}

#define LIST 0x08a79670u
#define SHOWN 0x08a79890u
#define TURN 0x09500000u
#define HERO 0x09600000u
#define GUARD 0x09610000u
#define METER 0x09620000u

static void life(uint32_t who, uint32_t now, uint32_t most) { wr(who + 0x50, now | most << 16); }

int main(void) {
    g_mem = calloc(1, 0x02000000u);
    if (!g_mem) return 1;
    check("no game yet", step(), 0);
    wr(LIST, HERO);
    wr(HERO, GUARD);
    wr(HERO + 4, 0x088201bcu);
    wr(GUARD, LIST);
    wr(GUARD + 4, 0x088201bcu);
    life(HERO, 600, 600);
    life(GUARD, 50, 50);
    wr(0x08a5be00u, 0x09510000u);
    wr(0x09510040u, TURN);
    wr(TURN + 0x14, 0x088df560u);
    wr(TURN + 0x58, HERO);
    wr(TURN + 0x13c, TURN);
    wr(TURN + 0x134, 2);
    check("everyone appears", step(), 0);
    check("nothing happens", step(), 0);
    wr(0x09510040u, 0);                     /* the others' turn */
    life(HERO, 588, 600);
    check("the player is hit", step(), 1);
    check("strongly", heavy > 0.5f, 1);
    float little = heavy;
    check("once", step(), 0);
    life(HERO, 400, 600);
    check("a big one", step(), 1);
    check("stronger", heavy > little, 1);
    life(HERO, 500, 600);
    check("healing", step(), 0);
    life(GUARD, 40, 50);
    check("a guard is hit", step(), 1);
    check("lightly", heavy == 0 && light > 0, 1);
    life(GUARD, 30, 40);
    check("someone else at that place", step(), 0);

    wr(SHOWN, METER);
    wr(METER, SHOWN);
    wr(METER + 4, 0x0887b340u);
    wr(METER + 0x50, 29999);
    check("a meter that starts full", step(), 0);
    wr(METER + 0x50, 9000);
    check("calming down", step(), 0);
    wr(METER + 0x50, 29999);
    check("the alarm", step(), 1);
    check("no more of it", step(), 0);
    wr(LIST, LIST);
    wr(SHOWN, SHOWN);
    check("the mission is over", step(), 0);
    life(HERO, 100, 600);
    wr(LIST, HERO);
    check("the next begins", step(), 0);
    if (!failures) puts("rumble tests passed");
    return failures != 0;
}
