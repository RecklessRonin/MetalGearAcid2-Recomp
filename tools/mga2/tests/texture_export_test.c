/* Runs the texture export on a folder that stands for the disc: see test_texture_export_native.py */
#include "texture_export.h"
#include "ge_shared.h"
#include "iso.h"
#include "recomp.h"

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint8_t *g_mem;
uint8_t g_scratchpad[SR_SCRATCHPAD_SIZE];
int g_sr_gpu_vram_read_watch, g_sr_gpu_vram_write_watch;
void sr_gpu_vram_read(uint32_t address, uint32_t bytes) { (void)address; (void)bytes; }
void sr_gpu_vram_dirty(uint32_t address, uint32_t bytes) { (void)address; (void)bytes; }
void sr_gpu_vram_prepare_write(uint32_t address, uint32_t bytes) { (void)address; (void)bytes; }
void ge_decode_tex_rgba(uint32_t *out) { (void)out; }

static const char *disc;
static char files[16][MAX_PATH];
static uint32_t file_count;

int iso_init(void) { return disc ? 0 : -1; }

int iso_list(const char *path, IsoDirEntry *entries, int capacity, int *count) {
    char pattern[MAX_PATH];
    WIN32_FIND_DATAA found;
    (void)path;
    snprintf(pattern, sizeof(pattern), "%s\\*", disc);
    HANDLE search = FindFirstFileA(pattern, &found);
    if (search == INVALID_HANDLE_VALUE) return -1;
    *count = 0;
    do {
        if (found.cFileName[0] == '.' || *count == capacity) continue;
        memset(&entries[*count], 0, sizeof(*entries));
        snprintf(entries[*count].name, sizeof(entries[*count].name), "%s", found.cFileName);
        entries[*count].is_dir = (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        ++*count;
    } while (FindNextFileA(search, &found));
    FindClose(search);
    return 0;
}

int iso_lookup(const char *path, uint32_t *lba, uint32_t *size) {
    const char *stage = strstr(path, "/stage/");
    if (!stage || file_count == 16) return -1;
    snprintf(files[file_count], MAX_PATH, "%s\\%s", disc, stage + 7);
    FILE *stream = fopen(files[file_count], "rb");
    if (!stream) return -1;
    fseek(stream, 0, SEEK_END);
    *size = (uint32_t)ftell(stream);
    *lba = file_count++;
    fclose(stream);
    return 0;
}

int iso_read(uint32_t lba, uint32_t offset, void *to, uint32_t bytes) {
    FILE *stream = lba < file_count ? fopen(files[lba], "rb") : NULL;
    if (!stream) return -1;
    fseek(stream, (long)offset, SEEK_SET);
    int count = (int)fread(to, 1, bytes, stream);
    fclose(stream);
    return count;
}

/* inflate FILE SIZE: exits with 0 and writes FILE.out when the stream holds exactly SIZE bytes */
static int inflate_file(const char *path, size_t size) {
    char out[MAX_PATH];
    uint8_t *from = malloc(1 << 20), *to = malloc(size + 1);
    FILE *stream = fopen(path, "rb");
    if (!stream || !from || !to) return 3;
    size_t length = fread(from, 1, 1 << 20, stream);
    fclose(stream);
    to[size] = 0xa5;
    int ok = mga2_inflate(from, length, to, size);
    if (to[size] != 0xa5) return 4;
    if (!ok) return 1;
    snprintf(out, sizeof(out), "%s.out", path);
    stream = fopen(out, "wb");
    fwrite(to, 1, size, stream);
    fclose(stream);
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 4 && !strcmp(argv[1], "inflate")) return inflate_file(argv[2], strtoul(argv[3], NULL, 10));
    if (argc < 3 || strcmp(argv[1], "export")) return 3;
    disc = argv[2];
    return mga2_texture_export(argc > 3 ? argv[3] : NULL);
}
