/* Reading the music's headers and writing WAV files, with a decoder that counts samples. */
#include "music_export.h"

#include "atrac_decode.h"
#include "iso.h"

#include <stdio.h>
#include <string.h>

static int failures, frame;

static void check(const char *what, long long got, long long expected) {
    if (got == expected) return;
    fprintf(stderr, "FAIL: %s: got %lld, expected %lld\n", what, got, expected);
    failures++;
}

SrAtracDecoder *sr_atrac_decoder_create(int codec, int channels, int block_align) {
    check("codec", codec, 0x1000);
    check("channels", channels, 2);
    check("frame size", block_align, 8);
    frame = 0;
    return (SrAtracDecoder *)&frame;
}
void sr_atrac_decoder_destroy(SrAtracDecoder *decoder) { (void)decoder; }
int sr_atrac_decoder_decode(SrAtracDecoder *decoder, const uint8_t *input, int input_bytes,
                            int16_t *output, int channels, int capacity, int *samples) {
    (void)decoder;
    if (input[0] == 0xff) return -1;
    for (int i = 0; i < capacity; i++)
        for (int c = 0; c < channels; c++) output[i * channels + c] = (int16_t)(frame + i);
    frame += capacity;
    *samples = capacity;
    return input_bytes;
}
int iso_init(void) { return -1; }
int iso_list(const char *path, IsoDirEntry *entries, int capacity, int *count) {
    (void)path; (void)entries; (void)capacity; (void)count;
    return -1;
}
int iso_read(uint32_t lba, uint32_t offset, void *to, uint32_t bytes) {
    (void)lba; (void)offset; (void)to; (void)bytes;
    return 0;
}

static uint8_t file[512];
static uint32_t size;
static void word(uint32_t value) {
    for (int i = 0; i < 4; i++) file[size++] = (uint8_t)(value >> 8 * i);
}
static void name(const char *text) { memcpy(file + size, text, 4); size += 4; }

/* Four frames of 2048 samples; the encoder's delay is 100 samples, the codec's 0x170. */
static void make(uint32_t samples, uint32_t loop_from, uint32_t loop_to) {
    memset(file, 0, sizeof(file));
    size = 0;
    name("RIFF"); word(0); name("WAVE");
    name("fmt "); word(16); word(0xfffeu | 2u << 16); word(44100); word(8096); word(8);
    name("fact"); word(8); word(samples); word(100);
    if (loop_to) {
        name("smpl"); word(60);
        for (int i = 0; i < 7; i++) word(0);
        word(1); word(0); word(0); word(0);
        word(loop_from); word(loop_to); word(0); word(0);
        size = 12 + 24 + 16 + 8 + 60;
    }
    name("data"); word(32);
    size += 32;
}

int main(void) {
    Mga2Music music;
    static int16_t wave[2 * 9000];
    uint8_t header[44];
    make(5000, 1100, 4100);
    check("reads", mga2_music_read(file, size, &music), 1);
    check("samples", music.samples, 5000);
    check("both delays", music.skip, 100 + 0x170);
    check("loop start", music.loop_start, 1000);
    check("loop end", music.loop_end, 4000);
    FILE *out = tmpfile();
    if (!out) return 1;
    check("writes", mga2_music_write(file, &music, out), 1);
    check("file size", ftell(out), 44 + 5000 * 4 + 68);
    rewind(out);
    check("header", fread(header, sizeof(header), 1, out), 1);
    check("samples back", fread(wave, 4, 5000, out), 5000);
    check("starts after the delays", wave[0], 100 + 0x170);
    check("ends on time", wave[2 * 4999], 100 + 0x170 + 4999);
    fclose(out);

    make(0, 0, 0);
    check("no length given", mga2_music_read(file, size, &music), 1);
    check("uses it all", music.samples, 4 * 2048 - 100 - 0x170);
    check("no loop", music.loop_end, 0);
    file[music.data + 8] = 0xff;
    out = tmpfile();
    check("a damaged frame fails", mga2_music_write(file, &music, out), 0);
    fclose(out);
    check("cut short", mga2_music_read(file, 30, &music), 0);
    for (uint32_t cut = 0; cut < size; cut++) mga2_music_read(file, cut, &music);
    file[0] = 'X';
    check("something else", mga2_music_read(file, size, &music), 0);
    check("no disc", mga2_music_export("nowhere"), 2);
    if (!failures) puts("music export tests passed");
    return failures != 0;
}
