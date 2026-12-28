#include "unlzma.h"

#include <stdlib.h>

enum { LITERALS = 0x300 << 3, STATES = 12, POSITIONS = 4 };
typedef uint16_t Prob;

typedef struct { Prob choice, choice2, low[POSITIONS][8], mid[POSITIONS][8], high[256]; } Length;

typedef struct {
    const uint8_t *at, *end;
    uint32_t range, code;
    int bad;
    Prob literal[LITERALS], match[STATES][POSITIONS], rep[STATES], rep0[STATES], rep1[STATES],
        rep2[STATES], rep0_long[STATES][POSITIONS], slot[4][64], special[128], align[16];
    Length length, rep_length;
} Decoder;

static void normalize(Decoder *d) {
    if (d->range >= 1u << 24) return;
    d->range <<= 8;
    if (d->at == d->end) d->bad = 1;
    d->code = d->code << 8 | (d->at < d->end ? *d->at++ : 0);
}

static unsigned bit(Decoder *d, Prob *p) {
    normalize(d);
    uint32_t bound = (d->range >> 11) * *p;
    if (d->code < bound) {
        d->range = bound;
        *p += (2048 - *p) >> 5;
        return 0;
    }
    d->range -= bound;
    d->code -= bound;
    *p -= *p >> 5;
    return 1;
}

static unsigned tree(Decoder *d, Prob *p, int bits) {
    unsigned m = 1;
    for (int i = 0; i < bits; i++) m = m << 1 | bit(d, p + m);
    return m - (1u << bits);
}

static unsigned reverse_tree(Decoder *d, Prob *p, int bits) {
    unsigned m = 1, value = 0;
    for (int i = 0; i < bits; i++) {
        unsigned b = bit(d, p + m);
        m = m << 1 | b;
        value |= b << i;
    }
    return value;
}

static unsigned direct(Decoder *d, int bits) {
    unsigned value = 0;
    while (bits--) {
        normalize(d);
        d->range >>= 1;
        unsigned b = d->code >= d->range;
        if (b) d->code -= d->range;
        value = value << 1 | b;
    }
    return value;
}

static unsigned length(Decoder *d, Length *l, unsigned position) {
    if (!bit(d, &l->choice)) return 2 + tree(d, l->low[position], 3);
    if (!bit(d, &l->choice2)) return 10 + tree(d, l->mid[position], 3);
    return 18 + tree(d, l->high, 8);
}

static uint32_t distance(Decoder *d, unsigned count) {
    unsigned slot = tree(d, d->slot[count < 6 ? count - 2 : 3], 6);
    if (slot < 4) return slot;
    int bits = (int)(slot >> 1) - 1;
    uint32_t value = (2 | (slot & 1)) << bits;
    if (slot < 14) return value + reverse_tree(d, d->special + value - slot, bits);
    value += direct(d, bits - 4) << 4;
    return value + reverse_tree(d, d->align, 4);
}

int mga2_unlzma(const uint8_t *packed, size_t packed_size, uint8_t *out, size_t size) {
    Decoder *d;
    size_t done = 0;
    uint32_t back[4] = {0};
    unsigned state = 0;
    if (packed_size < 5 || packed[0] || !(d = malloc(sizeof(*d)))) return 0;
    for (Prob *p = d->literal; p < (Prob *)(d + 1); p++) *p = 1024;
    d->at = packed + 5;
    d->end = packed + packed_size;
    d->range = 0xffffffffu;
    d->code = (uint32_t)packed[1] << 24 | packed[2] << 16 | packed[3] << 8 | packed[4];
    d->bad = 0;
    while (done < size && !d->bad) {
        unsigned position = done & 3, count;
        if (!bit(d, &d->match[state][position])) {
            Prob *p = d->literal + 0x300 * (done ? out[done - 1] >> 5 : 0);
            unsigned m = 1;
            if (state >= 7) {
                unsigned like = out[done - back[0] - 1];
                while (m < 0x100) {
                    unsigned expected = like >> 7 & 1, b;
                    like <<= 1;
                    b = bit(d, p + ((1 + expected) << 8) + m);
                    m = m << 1 | b;
                    if (b != expected) break;
                }
            }
            while (m < 0x100) m = m << 1 | bit(d, p + m);
            out[done++] = (uint8_t)m;
            state = state < 4 ? 0 : state < 10 ? state - 3 : state - 6;
            continue;
        }
        if (!bit(d, &d->rep[state])) {
            back[3] = back[2];
            back[2] = back[1];
            back[1] = back[0];
            count = length(d, &d->length, position);
            back[0] = distance(d, count);
            state = state < 7 ? 7 : 10;
        } else {
            if (!bit(d, &d->rep0[state])) {
                if (!bit(d, &d->rep0_long[state][position])) {
                    if (back[0] >= done) break;
                    out[done] = out[done - back[0] - 1];
                    done++;
                    state = state < 7 ? 9 : 11;
                    continue;
                }
            } else {
                uint32_t chosen;
                if (!bit(d, &d->rep1[state])) chosen = back[1];
                else {
                    if (!bit(d, &d->rep2[state])) chosen = back[2];
                    else {
                        chosen = back[3];
                        back[3] = back[2];
                    }
                    back[2] = back[1];
                }
                back[1] = back[0];
                back[0] = chosen;
            }
            count = length(d, &d->rep_length, position);
            state = state < 7 ? 8 : 11;
        }
        if (back[0] >= done || count > size - done) break;
        for (; count; count--, done++) out[done] = out[done - back[0] - 1];
    }
    int ok = done == size && !d->bad;
    free(d);
    return ok;
}

uint32_t mga2_crc32(const uint8_t *data, size_t size) {
    uint32_t table[256], crc = 0xffffffffu;
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t value = i;
        for (int k = 0; k < 8; k++) value = value >> 1 ^ (value & 1 ? 0xedb88320u : 0);
        table[i] = value;
    }
    while (size--) crc = table[(crc ^ *data++) & 0xff] ^ crc >> 8;
    return ~crc;
}
