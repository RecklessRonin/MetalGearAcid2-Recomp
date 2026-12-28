#ifndef MGA2_MUSIC_EXPORT_H
#define MGA2_MUSIC_EXPORT_H

#include <stdint.h>
#include <stdio.h>

typedef struct {
    int codec, channels;
    uint32_t frame_bytes, frame_samples;
    uint32_t data, data_size;
    uint32_t skip;                  /* decoded samples before the first one heard */
    uint32_t samples;
    uint32_t loop_start, loop_end;  /* both 0 without a loop; the end is included */
} Mga2Music;

int mga2_music_read(const uint8_t *file, uint32_t size, Mga2Music *music);
/* 0 when it fails, 2 when there is nothing to hear: the disc has a few empty tracks. */
int mga2_music_write(const uint8_t *file, const Mga2Music *music, FILE *out);
int mga2_music_export(const char *folder);

#endif
