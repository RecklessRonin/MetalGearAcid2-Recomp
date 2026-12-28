/* A small LZMA decoder for the install assistant's kit: Wine and Proton lack Windows' own. */
#ifndef MGA2_UNLZMA_H
#define MGA2_UNLZMA_H

#include <stddef.h>
#include <stdint.h>

/* Unpacks a raw LZMA1 stream (lc=3, lp=0, pb=2) of a known size. Returns 1 if all of it came out. */
int mga2_unlzma(const uint8_t *packed, size_t packed_size, uint8_t *out, size_t size);
uint32_t mga2_crc32(const uint8_t *data, size_t size);

#endif
