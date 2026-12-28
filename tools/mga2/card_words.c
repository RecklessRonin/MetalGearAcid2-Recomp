/* Clear words on small cards. See card_words.h, and "Letters" in docs/FINDINGS.md. */
#include "card_words.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>

#define MAX_SCALE 8u
#define FAR 1.0e6f

/* lay_card_prm3d.txp, the words the US game shows. The corner is that of the letters. */
#define WORD(small, large, apart, size, large_x) \
    {UINT64_C(small), UINT64_C(large), apart, 64, 16, 96, 24, size, 5, 4, large_x, 6, 1.1f}
static const CardWord s_words[] = {
    WORD(0x45aab7dcfa931047, 0x5d31f0fce6ef34c0, 53 - 70, 0.60f, 7),    /* Use */
    WORD(0x014d59733dc886af, 0x3fbd37756f68c5cd, 49 - 71, 0.60f, 7),    /* Linkage */
    WORD(0xc07e136076e72f8d, 0x4ef008509f6c539f, 50 - 74, 0.56f, 7),    /* Supplement */
    WORD(0xb0925e64f3f84f78, 0xc6358e6f81a813bc, 55 - 75, 0.60f, 7),    /* Equip */
    WORD(0x2f2b8b1b47f20cb4, 0x8b5dde8dbb52bd54, 48 - 76, 0.60f, 7),    /* Move */
    WORD(0x4ecce9efbbdaf3e9, 0xc704bef62b6eda3d, 45 - 79, 0.60f, 6),    /* Trap */
    /* 0 to 9 below each other, exactly half as large */
    {UINT64_C(0x0199867960450af9), UINT64_C(0x5416e3b48f4f6b7f), 19 - 38, 16, 176, 32, 352,
     0.5f, 0, 0, 0, 0, 1.3f},
};
#define WORDS (sizeof(s_words) / sizeof(s_words[0]))

const CardWord *mga2_card_word(uint64_t hash) {
    for (size_t i = 0; i < WORDS; i++)
        if (s_words[i].small == hash) return &s_words[i];
    return NULL;
}

int mga2_card_word_size(uint32_t width, uint32_t height) {
    for (size_t i = 0; i < WORDS; i++)
        if (s_words[i].width == width && s_words[i].height <= height &&
            height < 2u * s_words[i].height) return 1;
    return 0;
}

/* Mitchell and Netravali's curve: smooth, with next to no rings. */
static float weight(float far_off) {
    float t = fabsf(far_off);
    if (t < 1) return (7 * t * t * t - 12 * t * t + 16.0f / 3) / 6;
    if (t < 2) return (-7.0f / 3 * t * t * t + 12 * t * t - 20 * t + 32.0f / 3) / 6;
    return 0;
}

/* For each dot of a side: the first of four dots of the large picture, and their shares. */
typedef struct { int from; float share[4]; } Reach;

static void reach(Reach *to, uint32_t count, uint32_t scale, float size, float at, float large_at) {
    for (uint32_t i = 0; i < count; i++) {
        float middle = (((float)i + 0.5f) / (float)scale - at) / size + large_at - 0.5f;
        to[i].from = (int)floorf(middle) - 1;
        for (int n = 0; n < 4; n++) to[i].share[n] = weight(middle - (float)(to[i].from + n));
    }
}

/* How white a dot is: the line around the letters is black, and the rest is clear. */
static float light(const CardWord *word, const uint32_t *large, int x, int y) {
    if (x < 0 || y < 0 || x >= (int)word->large_width || y >= (int)word->large_height) return 0;
    uint32_t dot = large[(uint32_t)y * word->large_width + (uint32_t)x];
    return (float)(dot & 255u) * (float)(dot >> 24) / (255.0f * 255.0f);
}

static float step(float value) {
    return value <= 0 ? 0 : value >= 1 ? 1 : value;
}

int mga2_card_word_draw(const CardWord *word, const uint32_t *large, uint32_t scale, uint32_t *to) {
    if (!word || !large || !to || !scale || scale > MAX_SCALE) return 0;
    uint32_t width = word->width * scale, height = word->height * scale;
    size_t dots = (size_t)width * height;
    Reach *across = (Reach *)malloc((width + height) * sizeof(*across)), *down = across + width;
    float *core = (float *)malloc(dots * sizeof(*core));
    float *above = (float *)malloc(dots * sizeof(*above));
    if (!across || !core || !above) {
        free(across);
        free(core);
        free(above);
        return 0;
    }
    reach(across, width, scale, word->size, word->x, word->large_x);
    reach(down, height, scale, word->size, word->y, word->large_y);
    /* The large letters have soft edges. Halfway up is the edge, made about a dot wide again. */
    float slope = 0.48f * (float)scale * word->size;
    if (slope < 1) slope = 1;
    for (uint32_t y = 0; y < height; y++)
        for (uint32_t x = 0; x < width; x++) {
            float sum = 0;
            for (int j = 0; j < 4; j++)
                for (int i = 0; i < 4; i++)
                    sum += down[y].share[j] * across[x].share[i] *
                           light(word, large, across[x].from + i, down[y].from + j);
            core[(size_t)y * width + x] = step((sum - 0.5f) * slope + 0.5f);
        }
    /* The black line: how far each dot is from a letter, first straight up and down. */
    for (uint32_t x = 0; x < width; x++) {
        float far_off = FAR;
        for (uint32_t y = 0; y < height; y++) {
            far_off = core[(size_t)y * width + x] >= 0.5f ? 0 : far_off + 1;
            above[(size_t)y * width + x] = far_off;
        }
        far_off = FAR;
        for (uint32_t y = height; y--;) {
            float *at = &above[(size_t)y * width + x];
            far_off = *at == 0 ? 0 : far_off + 1;
            if (far_off < *at) *at = far_off;
        }
    }
    float line = word->line * (float)scale;
    int most = (int)line + 2;
    for (uint32_t y = 0; y < height; y++)
        for (uint32_t x = 0; x < width; x++) {
            float nearest = FAR * FAR;
            for (int i = -most; i <= most; i++) {
                int from = (int)x + i;
                if (from < 0 || from >= (int)width) continue;
                float up = above[(size_t)y * width + (uint32_t)from];
                float square = up * up + (float)(i * i);
                if (square < nearest) nearest = square;
            }
            float letter = core[(size_t)y * width + x];
            float covered = step(line - sqrtf(nearest) + 0.5f);
            if (covered < letter) covered = letter;
            uint32_t shade = covered > 0 ? (uint32_t)(letter / covered * 255 + 0.5f) : 0;
            to[(size_t)y * width + x] = (uint32_t)(covered * 255 + 0.5f) << 24 | shade * 0x010101u;
        }
    free(across);
    free(core);
    free(above);
    return 1;
}
