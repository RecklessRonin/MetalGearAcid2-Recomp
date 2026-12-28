/* mga2 --extract-music [folder]: the music and background sound on the player's own disc, as
 * WAV files. Nothing leaves the player's PC. */
#include "music_export.h"

#include "atrac_decode.h"
#include "iso.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ATRAC3PLUS 0x1000
#define ATRAC3 0x1001
#define RATE 44100u

static uint32_t rd32(const uint8_t *at) {
    return (uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 | (uint32_t)at[3] << 24;
}
static uint32_t rd16(const uint8_t *at) { return (uint32_t)at[0] | (uint32_t)at[1] << 8; }
static void wr32(uint8_t *at, uint32_t value) {
    for (int i = 0; i < 4; i++) at[i] = (uint8_t)(value >> 8 * i);
}

int mga2_music_read(const uint8_t *file, uint32_t size, Mga2Music *music) {
    memset(music, 0, sizeof(*music));
    if (size < 12 || memcmp(file, "RIFF", 4) || memcmp(file + 8, "WAVE", 4)) return 0;
    uint32_t offset = 12, first = 0, start = 0, end = 0;
    int looped = 0;
    while (offset <= size && size - offset >= 8 && !music->data) {
        const uint8_t *chunk = file + offset + 8;
        uint32_t length = rd32(file + offset + 4), left = size - offset - 8;
        if (!memcmp(file + offset, "data", 4)) {
            music->data = offset + 8;
            music->data_size = length < left ? length : left;
            break;
        }
        if (length > left) return 0;
        if (!memcmp(file + offset, "fmt ", 4) && length >= 16) {
            uint32_t format = rd16(chunk);
            music->codec = format == 0x270 ? ATRAC3 : format == 0xfffe ? ATRAC3PLUS : 0;
            music->channels = (int)rd16(chunk + 2);
            music->frame_bytes = rd16(chunk + 12);
            if (rd32(chunk + 4) != RATE) return 0;
        } else if (!memcmp(file + offset, "fact", 4) && length >= 4) {
            music->samples = rd32(chunk);
            if (length >= 8) first = rd32(chunk + 4);
        } else if (!memcmp(file + offset, "smpl", 4) && length >= 56 && rd32(chunk + 28)) {
            looped = 1;
            start = rd32(chunk + 44);
            end = rd32(chunk + 48);
        }
        offset += 8 + length + (length & 1);
    }
    if (!music->codec || !music->data || !music->frame_bytes ||
        (music->channels != 1 && music->channels != 2))
        return 0;
    music->frame_samples = music->codec == ATRAC3 ? 1024 : 2048;
    /* As in the PSP's own library: the codec's delay follows the encoder's. */
    music->skip = first + (music->codec == ATRAC3 ? 0x45 : 0x170);
    uint64_t all = (uint64_t)(music->data_size / music->frame_bytes) * music->frame_samples;
    if (all <= music->skip) return 0;
    if (!music->samples || music->samples > all - music->skip)
        music->samples = (uint32_t)(all - music->skip);
    start = start > first ? start - first : 0;
    end = end > first ? end - first : 0;
    if (end >= music->samples) end = music->samples - 1;
    if (looped && start < end) {
        music->loop_start = start;
        music->loop_end = end;
    }
    return 1;
}

int mga2_music_write(const uint8_t *file, const Mga2Music *music, FILE *out) {
    static int16_t samples[2048 * 2];
    uint8_t header[44] = "RIFF____WAVEfmt ";
    uint32_t align = 2u * (uint32_t)music->channels, bytes = music->samples * align;
    int looped = music->loop_end != 0, ok = 1, heard = 0;
    SrAtracDecoder *decoder =
        sr_atrac_decoder_create(music->codec, music->channels, (int)music->frame_bytes);
    if (!decoder) return 0;
    wr32(header + 4, 36 + bytes + (looped ? 68 : 0));
    wr32(header + 16, 16);
    wr32(header + 20, 1u | (uint32_t)music->channels << 16);
    wr32(header + 24, RATE);
    wr32(header + 28, RATE * align);
    wr32(header + 32, align | 16u << 16);
    memcpy(header + 36, "data", 4);
    wr32(header + 40, bytes);
    ok = fwrite(header, sizeof(header), 1, out) == 1;
    uint32_t skip = music->skip, left = music->samples;
    for (uint32_t at = 0; ok && left && at + music->frame_bytes <= music->data_size;
         at += music->frame_bytes) {
        int got = 0;
        if (sr_atrac_decoder_decode(decoder, file + music->data + at, (int)music->frame_bytes,
                                    samples, music->channels, 2048, &got) < 0)
            ok = 0;
        uint32_t from = skip < (uint32_t)got ? skip : (uint32_t)got;
        uint32_t count = (uint32_t)got - from < left ? (uint32_t)got - from : left;
        skip -= from;
        left -= count;
        for (uint32_t i = 0; i < count * (uint32_t)music->channels && !heard; i++)
            heard = abs(samples[from * (uint32_t)music->channels + i]) > 8;
        if (ok && count)
            ok = fwrite(samples + from * (uint32_t)music->channels, align, count, out) == count;
    }
    if (left) ok = 0;
    if (ok && looped) {                         /* loop points, for players that know them */
        uint8_t loop[68] = "smpl";
        wr32(loop + 4, 60);
        wr32(loop + 16, 1000000000u / RATE);
        wr32(loop + 20, 60);
        wr32(loop + 36, 1);
        wr32(loop + 52, music->loop_start);
        wr32(loop + 56, music->loop_end);
        ok = fwrite(loop, sizeof(loop), 1, out) == 1;
    }
    sr_atrac_decoder_destroy(decoder);
    return !ok ? 0 : heard ? 1 : 2;
}

/* As mga2_music_write. */
static int export_file(const IsoDirEntry *entry, const char *folder) {
    char path[MAX_PATH], temporary[MAX_PATH];
    Mga2Music music;
    int ok = 0, length = (int)strcspn(entry->name, ".");
    uint8_t *file = (uint8_t *)malloc(entry->size ? entry->size : 1);
    if (!file) return 0;
    /* The name comes from the disc: keep it inside the folder. */
    if (strpbrk(entry->name, "/\\:") ||
        snprintf(path, sizeof(path), "%s\\%.*s.wav", folder, length, entry->name) >=
            (int)sizeof(path) ||
        snprintf(temporary, sizeof(temporary), "%s.part", path) >= (int)sizeof(temporary) ||
        iso_read(entry->lba, 0, file, entry->size) != (int)entry->size ||
        !mga2_music_read(file, entry->size, &music)) {
        fprintf(stderr, "music: cannot read %s\n", entry->name);
    } else {
        FILE *out = fopen(temporary, "wb");
        ok = out ? mga2_music_write(file, &music, out) : 0;
        if (out && fclose(out)) ok = 0;
        if (ok == 1) ok = MoveFileExA(temporary, path, MOVEFILE_REPLACE_EXISTING) != 0;
        else if (ok == 2) DeleteFileA(temporary);
        if (!ok) {
            if (out) DeleteFileA(temporary);
            fprintf(stderr, "music: cannot write %s\n", path);
        }
    }
    free(file);
    return ok;
}

int mga2_music_export(const char *folder) {
    static IsoDirEntry entries[256];
    char beside[MAX_PATH];
    int count = 0, done = 0, failed = 0;
    if (!folder || !folder[0]) {
        DWORD length = GetModuleFileNameA(NULL, beside, sizeof(beside));
        char *slash = length && length < sizeof(beside) ? strrchr(beside, '\\') : NULL;
        if (!slash || slash - beside + 7 >= (int)sizeof(beside)) return 2;
        strcpy(slash + 1, "Music");
        folder = beside;
    }
    if (iso_init() != 0 ||
        iso_list("disc0:/PSP_GAME/USRDIR/a3p", entries, 256, &count) != 0 || count < 1) {
        fprintf(stderr, "music: the game's disc image was not found; set PSP_ISO\n");
        return 2;
    }
    if (!CreateDirectoryA(folder, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
        fprintf(stderr, "music: cannot create %s\n", folder);
        return 2;
    }
    for (int i = 0; i < count && i < 256; i++) {
        if (entries[i].is_dir) continue;
        int result = export_file(&entries[i], folder);
        done += result == 1;
        failed += !result;
    }
    printf("%d tracks saved in %s\n", done, folder);
    if (failed) printf("%d could not be saved\n", failed);
    return failed ? 1 : 0;
}
