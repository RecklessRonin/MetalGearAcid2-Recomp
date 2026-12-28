/* Rounder letters. See smooth_text.h, and "Letters" in docs/FINDINGS.md. */
#include "smooth_text.h"

#include "recomp.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* In front of the pixels, in the same object, is what the game's text routines need to know:
 * width in the high half of +8, height at +0xc, the pixels at +0x10, then the routines for wide
 * and narrow letters, and the font at +0x20. */
#define FARTHEST 0x400u
/* A text wider than a texture can be is kept as two pictures. The second is anywhere; its address
 * is at +0x250. */
#define WIDEST 512u
#define SECOND 0x250u
#define WIDE_TEXTS 8u
#define WIDE_LETTERS 0x088a2060u
#define NARROW_LETTERS 0x088a1e48u
#define LARGE_FONT 0x08a9a500u
#define SMALL_FONT 0x08a9a544u

#define MAX_SIDE 512u
#define MAX_SCALE 8u
#define TAPS 6

static volatile uint32_t s_scale;
static volatile TextEdge s_edge;
static uint32_t s_wide[WIDE_TEXTS], s_next_wide;   /* the last descriptions of wide texts */

uint32_t mga2_text_scale_for(uint32_t resolution) {
    return resolution > 2u ? (resolution + 1u) / 2u : 0;
}

void mga2_text_set_scale(uint32_t scale) {
    s_scale = scale;
}

uint32_t mga2_text_scale(void) {
    return s_scale;
}

void mga2_text_set_edge(TextEdge edge) {
    s_edge = edge;
}

TextEdge mga2_text_edge(void) {
    return s_edge;
}

static uint32_t rd(uint32_t address) {
    uint32_t value;
    memcpy(&value, SR_HOST(address), sizeof(value));
    return value;
}

static int described(uint32_t at) {
    return rd(at + 0x14u) == WIDE_LETTERS && rd(at + 0x18u) == NARROW_LETTERS;
}

/* The letters of the text described at `at`, if `across` of its dots fit the picture. */
static TextFont letters(uint32_t at, uint32_t across, uint32_t width, uint32_t height,
                        TextPart *part) {
    /* the picture's sides are powers of two that hold the text */
    part->across = across;
    part->down = rd(at + 0xcu) & 0xffffu;
    if (across > width || part->down > height) return TEXT_NONE;
    uint32_t font = rd(at + 0x20u);
    return font == LARGE_FONT ? TEXT_LARGE : font == SMALL_FONT ? TEXT_SMALL : TEXT_NONE;
}

static void remember(uint32_t at) {
    for (uint32_t i = 0; i < WIDE_TEXTS; i++)
        if (s_wide[i] == at) return;
    s_wide[s_next_wide++ % WIDE_TEXTS] = at;
}

TextFont mga2_text_picture(uint32_t address, uint32_t width, uint32_t height, TextPart *part) {
    if (!g_mem || (address & 15u) || address < 0x08800000u + FARTHEST || address >= 0x0a000000u)
        return TEXT_NONE;
    for (uint32_t i = 0; i < WIDE_TEXTS; i++) {
        uint32_t at = s_wide[i];
        if (!at || !described(at) || rd(at + SECOND) != address) continue;
        uint32_t across = rd(at + 8u) >> 16;
        if (across > WIDEST) return letters(at, across - WIDEST, width, height, part);
    }
    for (uint32_t at = address - 0x24u; at >= address - FARTHEST; at -= 4u) {
        if (!described(at)) continue;
        if (rd(at + 0x10u) != address) return TEXT_NONE;
        uint32_t across = rd(at + 8u) >> 16;
        if (across <= WIDEST) return letters(at, across, width, height, part);
        if (across <= 2u * WIDEST) remember(at);
        return letters(at, WIDEST, width, height, part);
    }
    return TEXT_NONE;
}

/* ---- */

typedef struct { float width, slope, middle; } Shape;

/* The game's letters have hard steps. Blurring joins the steps, and the slope makes an edge of it
 * again. The small letters have lines of one pixel, which a wide blur would lose. */
static const Shape s_shapes[] = {
    [TEXT_LARGE] = {0.75f, 3.0f, 0.40f},
    [TEXT_SMALL] = {0.60f, 2.6f, 0.42f},
};

static void weights(float width, uint32_t scale, float to[MAX_SCALE][TAPS]) {
    for (uint32_t phase = 0; phase < scale; phase++) {
        float sum = 0, at = ((float)phase + 0.5f) / (float)scale - 0.5f;
        for (int i = 0; i < TAPS; i++) {
            /* the nearest pixel is number 2 or, right of its middle, still number 2 */
            float far_off = (at - (float)(i - 2)) / width;
            sum += to[phase][i] = expf(-far_off * far_off / 2);
        }
        for (int i = 0; i < TAPS; i++) to[phase][i] /= sum;
    }
}

/* The game's shades are both paler and darker than the letter. That is for a small screen; much
 * larger, the darker part shows as a grey line round every letter. Here a shade says only how much
 * of the dot is covered. Light letters still need something to stand out on a light floor, so they
 * get a thin line of black instead. */
#define EDGE_SLOPE 2.0f              /* times the usual slope: little grey between letter and line */
#define LINE_FROM 0.13f             /* covered so much, a dot is part of that line */
#define LINE_STRENGTH 0.80f
#define LINE_LIGHT 90.0f            /* letters darker than this need none */

/* What color the letter has where it is solid. */
static uint32_t solid_color(uint32_t dot, int shaded) {
    uint32_t alpha = dot >> 24, color = 0;
    if (!shaded || !alpha) return dot;
    for (int c = 0; c < 24; c += 8) {
        uint32_t value = ((dot >> c & 255u) * 255u + alpha / 2u) / alpha;
        color |= (value > 255u ? 255u : value) << c;
    }
    return alpha << 24 | color;
}

static float step(float value) {
    return value <= 0 ? 0 : value >= 1 ? 1 : value;
}

static uint32_t dark_edge(const float *p, float most, const Shape *shape) {
    float share = p[3] / most;
    float core = step((share - shape->middle) * shape->slope * EDGE_SLOPE + 0.5f), light = 0;
    float line = step((share - LINE_FROM) * shape->slope * 1.5f + 0.5f);
    for (int c = 0; c < 3; c++)
        if (p[c] / p[3] > light) light = p[c] / p[3];
    line *= LINE_STRENGTH * step((light - LINE_LIGHT) / 60.0f);
    float covered = core + (1 - core) * line;
    if (covered <= 0) return 0;
    uint32_t pixel = (uint32_t)(covered * most + 0.5f) << 24;
    for (int c = 0; c < 3; c++) {
        float value = p[c] / p[3] * core / covered + 0.5f;
        pixel |= (value > 255 ? 255u : (uint32_t)value) << (8 * c);
    }
    return pixel;
}

int mga2_text_enlarge(TextFont font, TextEdge edge, const uint32_t *from, uint32_t width,
                      uint32_t height, TextPart part, uint32_t scale, uint32_t *to) {
    float shares[MAX_SCALE][TAPS];
    if ((font != TEXT_LARGE && font != TEXT_SMALL) || scale < 2u || scale > MAX_SCALE || !width ||
        !height || width > MAX_SIDE || height > MAX_SIDE || part.across > width ||
        part.down > height) return 0;
    uint32_t across = width * scale, most = 0, least = 255;
    int shaded = edge == EDGE_DARK;             /* no color is brighter than its shade */
    for (uint32_t i = 0; i < width * part.down; i++) {
        if (i % width >= part.across) continue;
        uint32_t alpha = from[i] >> 24;
        if (alpha > most) most = alpha;
        if (alpha < least) least = alpha;
        for (int c = 0; c < 24; c += 8)
            if (alpha && (from[i] >> c & 255u) > alpha + 2u) shaded = 0;
    }
    if (least) return 0;                        /* not letters on a clear ground */
    /* each row once enlarged sideways, as color times coverage, then coverage */
    float *rows = (float *)calloc((size_t)across * 4u * TAPS, sizeof(float));
    float *line = (float *)malloc((size_t)across * 4u * sizeof(float));
    if (!rows || !line) {
        free(rows);
        free(line);
        return 0;
    }
    const Shape *shape = &s_shapes[font];
    weights(shape->width, scale, shares);
    int filled[TAPS] = {0}, ready = -1;         /* rows up to this one are in `rows` */
    for (int y = 0; y < (int)height; y++) {
        for (; ready < y + TAPS - 3; ready++) {
            int row = ready + 1, slot = row % TAPS;
            float *out = rows + (size_t)slot * across * 4u;
            const uint32_t *in = from + (size_t)row * width;
            filled[slot] = 0;
            if (row < (int)part.down)
                for (uint32_t x = 0; x < part.across && !filled[slot]; x++)
                    filled[slot] = in[x] >> 24;
            if (!filled[slot]) continue;
            memset(out, 0, (size_t)across * 4u * sizeof(float));
            /* past the sides the last dot goes on, as a letter may in the other half of a text */
            for (int x = -2; x < (int)width + 3; x++) {
                if (x >= (int)part.across && part.across < width) break;
                uint32_t dot = solid_color(in[x < 0 ? 0 : x < (int)width ? x : (int)width - 1],
                                           shaded);
                float alpha = (float)(dot >> 24);
                if (alpha == 0) continue;
                float color[4] = {(float)(dot & 255u) * alpha, (float)(dot >> 8 & 255u) * alpha,
                                  (float)(dot >> 16 & 255u) * alpha, alpha};
                for (int i = 0; i < TAPS; i++) {        /* pixel x is number i for pixel x+2-i */
                    int home = x + 2 - i;
                    if (home < 0 || home >= (int)width) continue;
                    for (uint32_t phase = 0; phase < scale; phase++) {
                        float *p = out + ((size_t)home * scale + phase) * 4u;
                        for (int c = 0; c < 4; c++) p[c] += color[c] * shares[phase][i];
                    }
                }
            }
        }
        for (uint32_t phase = 0; phase < scale; phase++) {
            uint32_t *out = to + ((size_t)y * scale + phase) * across;
            int any = 0;
            for (int i = 0; i < TAPS; i++) {
                int row = y + i - 2, slot = row % TAPS;
                if (row < 0 || !filled[slot]) continue;
                const float *in = rows + (size_t)slot * across * 4u;
                float share = shares[phase][i];
                if (!any) memset(line, 0, (size_t)across * 4u * sizeof(float));
                any = 1;
                for (uint32_t x = 0; x < across * 4u; x++) line[x] += in[x] * share;
            }
            if (!any) {
                memset(out, 0, across * sizeof(*out));
                continue;
            }
            for (uint32_t x = 0; x < across; x++) {
                const float *p = line + x * 4u;
                if (edge == EDGE_DARK) {
                    out[x] = p[3] > 0 ? dark_edge(p, (float)most, shape) : 0;
                    continue;
                }
                float covered = (p[3] / (float)most - shape->middle) * shape->slope + 0.5f;
                if (covered <= 0 || p[3] <= 0) {
                    out[x] = 0;
                    continue;
                }
                if (covered > 1) covered = 1;
                uint32_t pixel = (uint32_t)(covered * (float)most + 0.5f) << 24;
                for (int c = 0; c < 3; c++) {
                    uint32_t value = (uint32_t)(p[c] / p[3] + 0.5f);
                    pixel |= (value > 255u ? 255u : value) << (8 * c);
                }
                out[x] = pixel;
            }
        }
    }
    free(rows);
    free(line);
    return 1;
}
