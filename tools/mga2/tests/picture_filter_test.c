/* Enlarging films and making smaller textures. */
#include "picture_filter.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W MGA2_FILM_WIDTH
#define H MGA2_FILM_HEIGHT

static int failures;

static void check(const char *what, long got, long expected) {
    if (got == expected) return;
    fprintf(stderr, "FAIL: %s: got %lx, expected %lx\n", what, got, expected);
    failures++;
}

static uint32_t grey(unsigned v) { return 0xff000000u | v * 0x10101u; }

typedef struct { volatile long seen[1000]; } Counted;

static void count_band(void *with, uint32_t first, uint32_t last) {
    for (uint32_t i = first; i < last; i++) ((Counted *)with)->seen[i]++;
}

static void test_bands(void) {
    static const uint32_t counts[] = {0, 1, 7, 8, 272, 999};
    for (size_t c = 0; c < sizeof(counts) / sizeof(*counts); c++) {
        Counted counted = {{0}};
        long wrong = 0;
        mga2_in_bands(count_band, &counted, counts[c]);
        for (uint32_t i = 0; i < 1000; i++) wrong += counted.seen[i] != (i < counts[c]);
        check("each part once, and all of them", wrong, 0);
    }
}

int main(void) {
    test_bands();
    uint32_t *from = malloc(W * H * 4);
    for (uint32_t scale = 2; scale <= MGA2_FILM_SCALE_MAX; scale++) {
        const size_t pitch = W * scale * 4 + 64;
        uint8_t *to = malloc(pitch * H * scale);
        long wrong = 0, outside = 0, falls = 0, spilt = 0;
        if (!from || !to) return 1;

        for (int i = 0; i < W * H; i++) from[i] = 0xff123456u;
        memset(to, 0xa5, pitch * H * scale);
        mga2_film_enlarge(from, scale, to, pitch);
        for (uint32_t y = 0; y < H * scale; y++) {
            const uint32_t *row = (const uint32_t *)(to + y * pitch);
            for (uint32_t x = 0; x < W * scale; x++) wrong += row[x] != 0xff123456u;
            for (int i = 0; i < 64; i++) spilt += to[y * pitch + W * scale * 4 + i] != 0xa5;
        }
        check("one colour stays, to the edges", wrong, 0);
        check("nothing past a row", spilt, 0);

        /* an upright edge between two greys: no halo, and never back again */
        for (int i = 0; i < W * H; i++) from[i] = grey(i % W < W / 2 ? 40 : 200);
        mga2_film_enlarge(from, scale, to, pitch);
        const uint32_t *row = (const uint32_t *)(to + (H * scale / 2) * pitch);
        for (uint32_t x = 0; x < W * scale; x++) {
            unsigned v = row[x] & 0xff;
            outside += v < 40 || v > 200;
            falls += x && v < (row[x - 1] & 0xff);
        }
        check("no halo", outside, 0);
        check("no ripple", falls, 0);
        check("far left", row[0] & 0xff, 40);
        check("far right", row[W * scale - 1] & 0xff, 200);

        /* and the same lying down */
        for (int i = 0; i < W * H; i++) from[i] = grey(i / W < H / 2 ? 40 : 200);
        mga2_film_enlarge(from, scale, to, pitch);
        falls = 0;
        for (uint32_t y = 1; y < H * scale; y++)
            falls += to[y * pitch] < to[(y - 1) * pitch];
        check("no ripple downwards", falls, 0);
        check("top", to[0], 40);
        check("bottom", to[(H * scale - 1) * pitch], 200);
        free(to);
    }

    for (int i = 0; i < W * H; i++) from[i] = (uint32_t)i * 2654435761u;
    check("no film yet", mga2_film_shown(from, W * 4), 0);
    mga2_film_note(from, W * 4);
    check("the film", mga2_film_shown(from, W * 4), 1);
    check("somewhere else", mga2_film_shown(from + W, W * 4), 0);
    for (int i = 0; i < W * 40; i++) from[W * 100 + i] = 0;
    check("drawn over", mga2_film_shown(from, W * 4), 0);
    mga2_film_note(from, W * 4);
    check("the next picture", mga2_film_shown(from, W * 4), 1);

    int u, v;
    const uint8_t uv[] = {10, 100, 50, 140, 90, 180, 130, 220};    /* 2 pairs by 2 rows */
    mga2_film_colour(uv, 4, 4, 4, 0, 0, &u, &v);
    check("corner", u << 8 | v, 10 << 8 | 100);
    mga2_film_colour(uv, 4, 4, 4, 1, 0, &u, &v);
    check("between two across", u << 8 | v, 30 << 8 | 120);
    mga2_film_colour(uv, 4, 4, 4, 0, 1, &u, &v);
    check("a quarter of the way down", u << 8 | v, 30 << 8 | 120);
    mga2_film_colour(uv, 4, 4, 4, 3, 3, &u, &v);
    check("last corner", u << 8 | v, 130 << 8 | 220);

    const uint32_t four[] = {0x00000000u, 0xff0000ffu, 0xff00ff00u, 0xffff0000u};
    uint32_t half = 0;
    mga2_texture_half(four, 2, 2, &half);
    check("average", (long)half, (long)0xbf404040u);
    mga2_texture_half(four, 2, 1, &half);
    check("one row", (long)half, (long)0x80000080u);
    free(from);
    if (failures) return 1;
    puts("picture filter tests passed");
    return 0;
}
