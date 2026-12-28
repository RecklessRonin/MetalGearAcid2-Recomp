/* See picture_filter.h. */
#include "picture_filter.h"

#include <math.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#undef near
#undef far
#endif

#define BANDS 8

/* Windows keeps the threads. Each buffer below that a band writes is its thread's own. */
typedef struct {
    void (*work)(void *with, uint32_t first, uint32_t last);
    void *with;
    uint32_t count;
    volatile long next;
} Bands;

static void one_band(Bands *bands, uint32_t i) {
    uint32_t first = (uint32_t)((uint64_t)bands->count * i / BANDS);
    uint32_t last = (uint32_t)((uint64_t)bands->count * (i + 1) / BANDS);
    if (first < last) bands->work(bands->with, first, last);
}

#ifdef _WIN32
static VOID CALLBACK pool_band(PTP_CALLBACK_INSTANCE instance, PVOID bands, PTP_WORK work) {
    (void)instance;
    (void)work;
    one_band(bands, (uint32_t)InterlockedIncrement(&((Bands *)bands)->next) - 1);
}
#endif

void mga2_in_bands(void (*work)(void *with, uint32_t first, uint32_t last), void *with,
                   uint32_t count) {
    Bands bands = {work, with, count, 0};
#ifdef _WIN32
    PTP_WORK pool = CreateThreadpoolWork(pool_band, &bands, NULL);
    if (pool) {
        for (int i = 0; i < BANDS; i++) SubmitThreadpoolWork(pool);
        WaitForThreadpoolWorkCallbacks(pool, FALSE);
        CloseThreadpoolWork(pool);
        return;
    }
#endif
    for (uint32_t i = 0; i < BANDS; i++) one_band(&bands, i);
}

#define BYTES (MGA2_FILM_WIDTH * MGA2_FILM_SCALE_MAX * 4)

/* Catmull-Rom weights in 1/128 for every place between two pixels. */
static void find_weights(uint32_t scale, int16_t weights[MGA2_FILM_SCALE_MAX][4], int *first) {
    for (uint32_t i = 0; i < scale; i++) {
        float place = ((float)i + 0.5f) / (float)scale - 0.5f;
        float t = place < 0 ? place + 1 : place;
        first[i] = place < 0 ? -2 : -1;
        float w[4] = {
            0.5f * (-t + 2 * t * t - t * t * t), 0.5f * (2 - 5 * t * t + 3 * t * t * t),
            0.5f * (t + 4 * t * t - 3 * t * t * t), 0.5f * (-t * t + t * t * t)};
        int sum = 0;
        for (int k = 0; k < 4; k++) sum += weights[i][k] = (int16_t)lrintf(w[k] * 128);
        weights[i][t < 0.5f ? 1 : 2] += (int16_t)(128 - sum);
    }
}

/* Kept between the two pixels around the place, so that edges get no halo. */
static void mix(const uint8_t *a, const uint8_t *b, const uint8_t *c, const uint8_t *d,
                const int16_t *w, uint8_t *restrict to, int count) {
    const int16_t w0 = w[0], w1 = w[1], w2 = w[2], w3 = w[3];
    for (int i = 0; i < count; i++) {
        int16_t low = b[i] < c[i] ? b[i] : c[i], high = b[i] < c[i] ? c[i] : b[i];
        int16_t value =
            (int16_t)((a[i] * w0 + b[i] * w1 + c[i] * w2 + d[i] * w3 + 64) >> 7);
        value = value < low ? low : value;
        to[i] = (uint8_t)(value > high ? high : value);
    }
}

static int within(int value, int count) {
    return value < 0 ? 0 : value >= count ? count - 1 : value;
}

typedef struct {
    const uint32_t *from;
    uint32_t scale;
    uint8_t *to;
    size_t to_pitch;
} Enlarge;

static void enlarge_rows(void *with, uint32_t first_row, uint32_t last_row) {
    static _Thread_local uint8_t rows[4][BYTES], out[BYTES];
    static _Thread_local uint8_t shifted[MGA2_FILM_WIDTH + 4][4], part[MGA2_FILM_WIDTH * 4];
    const Enlarge *job = with;
    const uint32_t *from = job->from, scale = job->scale;
    int16_t weights[MGA2_FILM_SCALE_MAX][4];
    int first[MGA2_FILM_SCALE_MAX], held[4] = {-1, -1, -1, -1};
    const int width = MGA2_FILM_WIDTH * (int)scale;
    find_weights(scale, weights, first);
    for (int y = (int)first_row; y < (int)last_row; y++) {
        int phase = y % (int)scale;
        const uint8_t *near[4];
        for (int k = 0; k < 4; k++) {
            int row = within(y / (int)scale + first[phase] + k, MGA2_FILM_HEIGHT);
            uint8_t *wide = rows[row & 3];
            near[k] = wide;
            if (held[row & 3] == row) continue;
            held[row & 3] = row;
            const uint32_t *source = from + (size_t)row * MGA2_FILM_WIDTH;
            memcpy(shifted[2], source, MGA2_FILM_WIDTH * 4);
            memcpy(shifted[0], source, 4);
            memcpy(shifted[1], source, 4);
            memcpy(shifted[MGA2_FILM_WIDTH + 2], source + MGA2_FILM_WIDTH - 1, 4);
            memcpy(shifted[MGA2_FILM_WIDTH + 3], source + MGA2_FILM_WIDTH - 1, 4);
            for (uint32_t i = 0; i < scale; i++) {
                const uint8_t *at = shifted[2 + first[i]];
                /* the last pixel's fourth neighbour is past the copy when the place is after it */
                mix(at, at + 4, at + 8, at + 12, weights[i], part, MGA2_FILM_WIDTH * 4);
                for (int x = 0; x < MGA2_FILM_WIDTH; x++)
                    memcpy(wide + ((size_t)x * scale + i) * 4, part + x * 4, 4);
            }
        }
        mix(near[0], near[1], near[2], near[3], weights[phase], out, width * 4);
        memcpy(job->to + (size_t)y * job->to_pitch, out, (size_t)width * 4);
    }
}

void mga2_film_enlarge(const uint32_t *from, uint32_t scale, uint8_t *to, size_t to_pitch) {
    Enlarge job = {from, scale, to, to_pitch};
    if (!scale || scale > MGA2_FILM_SCALE_MAX) return;
    mga2_in_bands(enlarge_rows, &job, MGA2_FILM_HEIGHT * scale);
}

/* The game shows films from three buffers in turn. */
#define NOTES 4
#define SAMPLES (MGA2_FILM_HEIGHT / 4)

static struct { const uint8_t *at; uint32_t pixels[SAMPLES]; } s_notes[NOTES];

static void sample(const uint8_t *at, size_t row_bytes, uint32_t *to) {
    for (size_t i = 0; i < SAMPLES; i++)
        memcpy(&to[i], at + (i * 4 + 2) * row_bytes + i * 37 % (MGA2_FILM_WIDTH / 2) * 4, 4);
}

void mga2_film_note(const void *pixels, size_t row_bytes) {
    static unsigned next;
    unsigned slot = 0;
    while (slot < NOTES && s_notes[slot].at != pixels) slot++;
    if (slot == NOTES) slot = next++ % NOTES;
    s_notes[slot].at = pixels;
    sample(pixels, row_bytes, s_notes[slot].pixels);
}

int mga2_film_shown(const void *pixels, size_t row_bytes) {
    uint32_t now[SAMPLES];
    for (unsigned i = 0; i < NOTES; i++) {
        if (!pixels || s_notes[i].at != pixels) continue;
        sample(pixels, row_bytes, now);
        return !memcmp(now, s_notes[i].pixels, sizeof(now));
    }
    return 0;
}

void mga2_film_colour(const uint8_t *uv, size_t stride, int width, int height, int x, int y,
                      int *u, int *v) {
    /* colour samples sit on the even columns and between each pair of rows */
    int columns = (width + 1) / 2, rows = (height + 1) / 2;
    int left = x / 2, right = within(left + (x & 1), columns);
    int near = y / 2, far = within(near + (y & 1 ? 1 : -1), rows);
    const uint8_t *a = uv + (size_t)near * stride, *b = uv + (size_t)far * stride;
    *u = (3 * (a[left * 2] + a[right * 2]) + b[left * 2] + b[right * 2] + 4) >> 3;
    *v = (3 * (a[left * 2 + 1] + a[right * 2 + 1]) + b[left * 2 + 1] + b[right * 2 + 1] + 4) >> 3;
}

void mga2_texture_half(const uint32_t *from, uint32_t width, uint32_t height, uint32_t *to) {
    uint32_t half_width = width > 1 ? width / 2 : 1, half_height = height > 1 ? height / 2 : 1;
    for (uint32_t y = 0; y < half_height; y++) {
        const uint32_t *upper = from + (size_t)y * 2 * width;
        const uint32_t *lower = height > 1 ? upper + width : upper;
        for (uint32_t x = 0; x < half_width; x++) {
            uint32_t left = x * 2, right = width > 1 ? left + 1 : left;
            uint32_t a = upper[left], b = upper[right], c = lower[left], d = lower[right];
            uint32_t even = (a & 0xff00ffu) + (b & 0xff00ffu) + (c & 0xff00ffu) +
                            (d & 0xff00ffu) + 0x20002u;
            uint32_t odd = (a >> 8 & 0xff00ffu) + (b >> 8 & 0xff00ffu) + (c >> 8 & 0xff00ffu) +
                           (d >> 8 & 0xff00ffu) + 0x20002u;
            to[(size_t)y * half_width + x] = (even >> 2 & 0xff00ffu) | (odd >> 2 & 0xff00ffu) << 8;
        }
    }
}
