/* The game's text pictures are recognised, and enlarging one moves nothing. */
#include "smooth_text.h"

#include "recomp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint8_t *g_mem;
uint8_t g_scratchpad[SR_SCRATCHPAD_SIZE];

#define PICTURE 0x09000000u
#define OBJECT (PICTURE - 0x2a8u)
#define SECOND 0x09009310u
#define W 64u
#define H 32u

static const TextPart whole = {W, H};
static TextPart part;
static int failures;

static void check(const char *what, long got, long expected) {
    if (got == expected) return;
    fprintf(stderr, "FAIL: %s: got %ld, expected %ld\n", what, got, expected);
    failures++;
}

static void put(uint32_t address, uint32_t value) {
    memcpy(g_mem + (address - 0x08000000u), &value, sizeof(value));
}

static void test_picture(void) {
    check("nothing there", mga2_text_picture(PICTURE, 512, 128, &part), TEXT_NONE);
    put(OBJECT + 8, 480u << 16 | 240u);
    put(OBJECT + 0xc, 88);
    put(OBJECT + 0x10, PICTURE);
    put(OBJECT + 0x14, 0x088a2060u);
    put(OBJECT + 0x18, 0x088a1e48u);
    put(OBJECT + 0x20, 0x08a9a500u);
    check("large letters", mga2_text_picture(PICTURE, 512, 128, &part), TEXT_LARGE);
    check("a picture too small for the text", mga2_text_picture(PICTURE, 256, 128, &part), TEXT_NONE);
    check("a picture too low for the text", mga2_text_picture(PICTURE, 512, 64, &part), TEXT_NONE);
    check("elsewhere", mga2_text_picture(PICTURE + 16, 512, 128, &part), TEXT_NONE);
    put(OBJECT + 0x20, 0x08a9a544u);
    check("small letters", mga2_text_picture(PICTURE, 512, 128, &part), TEXT_SMALL);
    put(OBJECT + 0x20, 0x08a9a588u);
    check("another font", mga2_text_picture(PICTURE, 512, 128, &part), TEXT_NONE);
    check("outside", mga2_text_picture(0x04000000u, 512, 128, &part), TEXT_NONE);
    check("the very start", mga2_text_picture(0x08800000u, 512, 128, &part), TEXT_NONE);

    /* 672 dots across: 512 here and 160 in a second picture */
    put(OBJECT + 0x20, 0x08a9a500u);
    put(OBJECT + 8, 672u << 16 | 336u);
    put(OBJECT + 0xc, 0x021f0070u);
    put(OBJECT + 0x250, SECOND);
    check("the second half before the first", mga2_text_picture(SECOND, 256, 128, &part), TEXT_NONE);
    check("the first half", mga2_text_picture(PICTURE, 512, 128, &part), TEXT_LARGE);
    check("all of it", part.across == 512 && part.down == 112, 1);
    check("the second half", mga2_text_picture(SECOND, 256, 128, &part), TEXT_LARGE);
    check("the rest", part.across == 160 && part.down == 112, 1);
    check("too small for the second half", mga2_text_picture(SECOND, 128, 128, &part), TEXT_NONE);
    check("beside it", mga2_text_picture(SECOND + 16, 256, 128, &part), TEXT_NONE);
    put(OBJECT + 8, 480u << 16 | 240u);
    check("the next text is not as wide", mga2_text_picture(SECOND, 256, 128, &part), TEXT_NONE);
    put(OBJECT + 8, 672u << 16 | 336u);
    put(OBJECT + 0x14, 0);
    check("the text is gone", mga2_text_picture(SECOND, 256, 128, &part), TEXT_NONE);
}

static uint32_t from[W * H], to[W * H * 64];

static unsigned coverage(uint32_t scale, uint32_t x, uint32_t y) {
    return to[(size_t)y * W * scale + x] >> 24;
}

static void test_enlarge(void) {
    const uint32_t color = 0x00e0c080u;
    /* a letter L of two pixels wide, touching the left and top edges, and a dot at the end */
    for (uint32_t i = 0; i < W * H; i++) from[i] = color;
    for (uint32_t y = 0; y < 20; y++) from[y * W] = from[y * W + 1] = 0xff000000u | color;
    for (uint32_t x = 0; x < 12; x++)
        from[18 * W + x] = from[19 * W + x] = 0xff000000u | color;
    from[H * W - 1] = from[H * W - 2] = from[(H - 1) * W - 1] = from[(H - 1) * W - 2] =
        0xff000000u | color;
    for (int font = TEXT_LARGE; font <= TEXT_SMALL; font++)
        for (uint32_t scale = 2; scale <= 8; scale++) {
            long wrong = 0, spilt = 0, weight = 0, expected = 0;
            memset(to, 0xa5, sizeof(to));
            check("done", mga2_text_enlarge((TextFont)font, EDGE_GAME, from, W, H, whole, scale, to), 1);
            for (uint32_t y = 0; y < H * scale; y++)
                for (uint32_t x = 0; x < W * scale; x++) {
                    uint32_t pixel = to[(size_t)y * W * scale + x];
                    unsigned near_ink = 0;
                    if (pixel >> 24 && (pixel & 0xffffffu) != color) wrong++;
                    for (int dy = -1; dy <= 1; dy++)
                        for (int dx = -1; dx <= 1; dx++) {
                            int px = (int)(x / scale) + dx, py = (int)(y / scale) + dy;
                            if (px >= 0 && py >= 0 && px < (int)W && py < (int)H)
                                near_ink |= from[py * (int)W + px] >> 24;
                        }
                    if (!near_ink && pixel) spilt++;
                    weight += pixel >> 24;
                }
            for (uint32_t i = 0; i < W * H; i++) expected += (long)(from[i] >> 24);
            check("only the letter's own color", wrong, 0);
            check("nothing more than a pixel away", spilt, 0);
            weight = weight / (long)(scale * scale) * 100 / expected;
            if (weight < 80 || weight > 125) check("as heavy as before, percent", weight, 100);
            check("solid inside", coverage(scale, scale, 10 * scale), 255);
            check("solid at the end", coverage(scale, W * scale - scale, H * scale - scale), 255);
            if (sizeof(to) > (size_t)W * H * scale * scale * 4)
                check("nothing past the end", to[W * H * scale * scale], (int32_t)0xa5a5a5a5);
        }

    /* a bar that goes on in the other half of a text is as solid at the side */
    for (uint32_t i = 0; i < W * H; i++) from[i] = i / W >= 8 && i / W < 12 ? 0xff000000u | color : color;
    check("across the side", mga2_text_enlarge(TEXT_LARGE, EDGE_GAME, from, W, H, whole, 4, to), 1);
    for (uint32_t y = 0; y < H * 4; y++)
        if (coverage(4, 0, y) != coverage(4, W * 2, y) || coverage(4, W * 4 - 1, y) != coverage(4, W * 2, y)) {
            check("the same at both sides, row", y, -1);
            break;
        }
    for (uint32_t i = 0; i < W * H; i++) from[i] = color;
    for (uint32_t y = 0; y < 20; y++) from[y * W] = from[y * W + 1] = 0xff000000u | color;

    /* a picture fading out keeps its faintness */
    for (uint32_t i = 0; i < W * H; i++) from[i] = (from[i] >> 24 ? 0x40000000u : 0) | color;
    check("faint", mga2_text_enlarge(TEXT_LARGE, EDGE_GAME, from, W, H, whole, 4, to), 1);
    check("as faint", coverage(4, 4, 40), 0x40);

    memset(from, 0, sizeof(from));
    memset(to, 0xa5, sizeof(to));
    check("empty", mga2_text_enlarge(TEXT_LARGE, EDGE_GAME, from, W, H, whole, 4, to), 1);
    check("stays empty", to[W * H * 16 - 1], 0);
    memset(from, 0xff, sizeof(from));
    check("no clear ground", mga2_text_enlarge(TEXT_LARGE, EDGE_GAME, from, W, H, whole, 4, to), 0);
    check("no font", mga2_text_enlarge(TEXT_NONE, EDGE_GAME, from, W, H, whole, 4, to), 0);
    check("not larger", mga2_text_enlarge(TEXT_LARGE, EDGE_GAME, from, W, H, whole, 1, to), 0);
}

/* White letters in the game's three shades, and the same in black. */
static void test_dark_edge(void) {
    static const uint32_t shades[] = {0, 0x55555555u, 0x9f9f9f9fu, 0xffffffffu};
    static const int across[] = {0, 1, 2, 3, 3, 3, 2, 1, 0};
    for (int black = 0; black < 2; black++) {
        memset(from, 0, sizeof(from));
        for (uint32_t y = 4; y < 28; y++)
            for (uint32_t x = 0; x < 9; x++)
                from[y * W + 20 + x] = shades[across[x]] & (black ? 0xff000000u : 0xffffffffu);
        check("dark edge", mga2_text_enlarge(TEXT_LARGE, EDGE_DARK, from, W, H, whole, 4, to), 1);
        const uint32_t *row = to + (size_t)(16 * 4) * W * 4;
        int solid = 0, grey = 0, line = 0;
        for (uint32_t x = 0; x < W * 4; x++) {
            uint32_t alpha = row[x] >> 24, light = row[x] & 255u;
            if (alpha > 250 && light == (black ? 0u : 255u)) solid++;
            else if (alpha > 128 && light > 60 && light < 200) grey++;
            else if (alpha > 128 && light <= 60) line++;
        }
        /* five dots are at least half covered */
        check("letter as wide as its shades say", solid >= 18 && solid <= 26, 1);
        check("hardly any grey", grey <= 2, 1);
        /* round a black letter these are its own soft edge, so there it must be no wider for them */
        check("a dark line round light letters", black || (line >= 2 && line <= 10), 1);
        check("and none round dark ones", !black || solid + line <= 24, 1);
        check("nothing far out", row[17 * 4] | row[31 * 4], 0);
    }
    /* colors that are not made darker by their shade stay as they are */
    memset(from, 0, sizeof(from));
    for (uint32_t y = 4; y < 28; y++)
        for (uint32_t x = 0; x < 9; x++)
            from[y * W + 20 + x] = across[x] ? (shades[across[x]] & 0xff000000u) | 0x2020b4u : 0;
    check("plain color", mga2_text_enlarge(TEXT_LARGE, EDGE_DARK, from, W, H, whole, 4, to), 1);
    check("in the middle", to[(size_t)(16 * 4) * W * 4 + 24 * 4 + 2], (int32_t)0xff2020b4u);
}

/* What lies in the picture beside the text and below it does not show, not even its edge. */
static void test_part(void) {
    static uint32_t from[W * H], clean[W * H], to[W * H * 16], expected[W * H * 16];
    const TextPart some = {40, 24};
    for (uint32_t y = 0; y < H; y++)
        for (uint32_t x = 0; x < W; x++) {
            int text = x < some.across && y < some.down;
            from[y * W + x] = !text || (x > 30 && y > 14) ? 0xffffffffu : 0;
            clean[y * W + x] = text ? from[y * W + x] : 0;
        }
    for (int edge = EDGE_GAME; edge <= EDGE_DARK; edge++) {
        check("part", mga2_text_enlarge(TEXT_LARGE, (TextEdge)edge, from, W, H, some, 4, to), 1);
        check("the text alone", mga2_text_enlarge(TEXT_LARGE, (TextEdge)edge, clean, W, H, whole, 4,
                                                  expected), 1);
        check("nothing of the rest", memcmp(to, expected, sizeof(to)), 0);
    }
    check("a part too large", mga2_text_enlarge(TEXT_LARGE, EDGE_DARK, from, W, H,
                                                (TextPart){W + 1, H}, 4, to), 0);
}

int main(void) {
    check("text is as sharp as the screen", mga2_text_scale_for(1) + mga2_text_scale_for(2), 0);
    check("at 3", mga2_text_scale_for(3), 2);
    check("at 4", mga2_text_scale_for(4), 2);
    check("at 8", mga2_text_scale_for(8), 4);
    g_mem = calloc(1, 0x02000000);
    if (!g_mem) return 1;
    test_picture();
    test_enlarge();
    test_dark_edge();
    if (!failures) puts("ok");
    return failures != 0;
}
