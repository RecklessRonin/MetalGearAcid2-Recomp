/* Saves the game's pictures from the player's own disc image, ready to be replaced.
 *
 * Every stage has a _zar: a zlib stream of named files. Those called *.qar are archives of
 * texture packs (*.txp), which hold pictures with palettes. */
#include "texture_export.h"
#include "card_mods.h"
#include "iso.h"
#include "settings_path.h"

#include <windows.h>
#include <ctype.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_ARCHIVE (64u << 20)
#define MAX_ENTRIES 4096u

static uint32_t rd32(const uint8_t *at) {
    return (uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 | (uint32_t)at[3] << 24;
}
static uint32_t rd16(const uint8_t *at) { return (uint32_t)at[0] | (uint32_t)at[1] << 8; }

/* ---- zlib ---- */

typedef struct {
    const uint8_t *from, *end;
    uint32_t bits;
    int count, bad;
} Bits;

typedef struct { uint16_t counts[16], symbols[288]; } Codes;

static uint32_t take(Bits *in, int count) {
    while (in->count < count) {
        if (in->from == in->end) { in->bad = 1; return 0; }
        in->bits |= (uint32_t)*in->from++ << in->count;
        in->count += 8;
    }
    uint32_t value = in->bits & ((1u << count) - 1u);
    in->bits >>= count;
    in->count -= count;
    return value;
}

static int make_codes(Codes *codes, const uint8_t *lengths, int count) {
    uint16_t starts[16];
    int left = 1;
    memset(codes->counts, 0, sizeof(codes->counts));
    for (int i = 0; i < count; i++) codes->counts[lengths[i]]++;
    codes->counts[0] = 0;
    for (int i = 1; i < 16; i++) {
        left = left * 2 - codes->counts[i];
        if (left < 0) return 0;
    }
    starts[1] = 0;
    for (int i = 1; i < 15; i++) starts[i + 1] = (uint16_t)(starts[i] + codes->counts[i]);
    for (int i = 0; i < count; i++)
        if (lengths[i]) codes->symbols[starts[lengths[i]]++] = (uint16_t)i;
    return 1;
}

static int symbol(Bits *in, const Codes *codes) {
    int code = 0, first = 0, index = 0;
    for (int length = 1; length < 16; length++) {
        code |= (int)take(in, 1);
        if (in->bad) return -1;
        int count = codes->counts[length];
        if (code - count < first) return codes->symbols[index + code - first];
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    in->bad = 1;
    return -1;
}

static int read_codes(Bits *in, Codes *literals, Codes *distances) {
    static const uint8_t order[19] =
        {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    uint8_t lengths[320] = {0};
    int literal_count = (int)take(in, 5) + 257, distance_count = (int)take(in, 5) + 1;
    int count = (int)take(in, 4) + 4, at = 0;
    if (literal_count > 286) return 0;
    for (int i = 0; i < count; i++) lengths[order[i]] = (uint8_t)take(in, 3);
    if (in->bad || !make_codes(literals, lengths, 19)) return 0;
    memset(lengths, 0, sizeof(lengths));
    while (at < literal_count + distance_count) {
        int next = symbol(in, literals), repeat;
        uint8_t value = 0;
        if (next < 0) return 0;
        if (next < 16) { lengths[at++] = (uint8_t)next; continue; }
        if (next == 16) {
            if (!at) return 0;
            value = lengths[at - 1];
            repeat = 3 + (int)take(in, 2);
        } else {
            repeat = next == 17 ? 3 + (int)take(in, 3) : 11 + (int)take(in, 7);
        }
        if (in->bad || at + repeat > literal_count + distance_count) return 0;
        while (repeat--) lengths[at++] = value;
    }
    return lengths[256] && make_codes(literals, lengths, literal_count) &&
           make_codes(distances, lengths + literal_count, distance_count);
}

int mga2_inflate(const uint8_t *from, size_t length, uint8_t *to, size_t size) {
    static const uint16_t bases[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const uint8_t extra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
        3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const uint16_t far_bases[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129,
        193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    Bits in = {from, from + length, 0, 0, 0};
    Codes literals, distances;
    size_t done = 0;
    int last;
    if (length < 6 || (from[0] & 15) != 8 || (from[0] << 8 | from[1]) % 31 || (from[1] & 32))
        return 0;
    in.from += 2;
    do {
        last = (int)take(&in, 1);
        int kind = (int)take(&in, 2);
        if (in.bad || kind == 3) return 0;
        if (!kind) {
            in.bits = 0;
            in.count = 0;
            if (in.end - in.from < 4) return 0;
            uint32_t count = rd16(in.from);
            if ((count ^ rd16(in.from + 2)) != 0xffffu) return 0;
            in.from += 4;
            if (count > (size_t)(in.end - in.from) || count > size - done) return 0;
            memcpy(to + done, in.from, count);
            in.from += count;
            done += count;
            continue;
        }
        if (kind == 1) {
            uint8_t lengths[288];
            for (int i = 0; i < 288; i++)
                lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            make_codes(&literals, lengths, 288);
            memset(lengths, 5, 30);
            make_codes(&distances, lengths, 30);
        } else if (!read_codes(&in, &literals, &distances)) {
            return 0;
        }
        for (;;) {
            int next = symbol(&in, &literals);
            if (next < 0) return 0;
            if (next == 256) break;
            if (next < 256) {
                if (done == size) return 0;
                to[done++] = (uint8_t)next;
                continue;
            }
            next -= 257;
            if (next >= 29) return 0;
            size_t run = bases[next] + take(&in, extra[next]);
            next = symbol(&in, &distances);
            if (next < 0 || next >= 30) return 0;
            size_t distance = far_bases[next] + take(&in, next < 2 ? 0 : next / 2 - 1);
            if (in.bad || distance > done || run > size - done) return 0;
            for (; run; run--, done++) to[done] = to[done - distance];
        }
    } while (!last);
    if (done != size || in.end - in.from < 4) return 0;
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < size; i++) {
        a += to[i];
        if (a >= 65521u) a -= 65521u;
        b += a;
        if (b >= 65521u) b -= 65521u;
    }
    return (b << 16 | a) == ((uint32_t)in.from[0] << 24 | (uint32_t)in.from[1] << 16 |
                             (uint32_t)in.from[2] << 8 | in.from[3]);
}

/* ---- packs ---- */

static int inside(uint32_t at, uint64_t length, uint32_t size) {
    return at <= size && length <= size - at;
}

int mga2_texture_pack_count(const uint8_t *pack, uint32_t size) {
    if (size < 32u || rd32(pack)) return -1;
    uint32_t count = rd32(pack + 8);
    return count && count <= MAX_ENTRIES && inside(rd32(pack + 12), count * 16ull, size)
        ? (int)count : -1;
}

int mga2_texture_pack_read(const uint8_t *pack, uint32_t size, uint32_t index, Mga2Picture *out) {
    const uint8_t *entry = pack + rd32(pack + 12) + index * 16u;
    uint32_t across = rd32(entry), format = rd16(entry + 4), packed = rd16(entry + 6);
    uint32_t source = rd32(entry + 8), palette = rd32(entry + 12);
    uint32_t stride = across & 0xfffu, stored = across >> 16 & 0xfffu;
    uint32_t width = 1u << (across >> 12 & 15u), height = 1u << (across >> 28);
    uint32_t colors[256] = {0};
    memset(out, 0, sizeof(*out));
    if ((format != 4u && format != 5u) || (packed && packed != 2u) || !stride || !stored ||
        stride > 1024u || stored > height) return 0;
    if (width > 512u || height > 512u) return 2;
    uint32_t row = format == 4u ? stride / 2u : stride, bytes = row * stored;
    uint32_t shown = stride < width ? stride : width;
    uint32_t color_bytes = format == 4u ? 64u : 1024u;
    if (row % 16u || stored % 8u || !inside(palette, color_bytes, size)) return 0;
    for (uint32_t i = 0; i < color_bytes / 4u; i++) colors[i] = rd32(pack + palette + i * 4u);
    uint8_t *data = (uint8_t *)malloc(bytes);
    uint32_t *rgba = (uint32_t *)malloc((size_t)shown * stored * 4u);
    int ok = data && rgba;
    if (ok && packed) {
        ok = inside(source, 4u, size) && inside(source + 4u, rd32(pack + source), size) &&
             mga2_inflate(pack + source + 4u, rd32(pack + source), data, bytes);
    } else if (ok) {
        ok = inside(source, bytes, size);
        if (ok) memcpy(data, pack + source, bytes);
    }
    if (ok) {
        for (uint32_t y = 0; y < stored; y++)
            for (uint32_t x = 0; x < shown; x++) {
                uint32_t column = format == 4u ? x / 2u : x;
                uint8_t value = data[y / 8u * row * 8u + column / 16u * 128u + y % 8u * 16u +
                                     column % 16u];
                if (format == 4u) value = x & 1u ? value >> 4 : value & 15u;
                rgba[y * shown + x] = colors[value];
            }
        out->width = shown;
        out->height = stored;
        out->rgba = rgba;
        out->hash = sr_mga2_texture_hash(width, height, stored, stride, format, 1, data, bytes,
                                         colors);
    } else {
        free(rgba);
    }
    free(data);
    return ok;
}

/* ---- the disc ---- */

typedef struct {
    const char *folder;
    uint64_t *hashes;               /* every picture so far: an open hash table */
    uint32_t capacity, pictures;
    int saved, failed;
    const char *wanted;             /* only this pack's picture `index`, and to memory */
    uint32_t index;
    Mga2Picture *found;
} Export;

/* Whether this picture is new. Stages repeat the packs that they share. */
static int is_new(Export *export, uint64_t hash) {
    if (!hash) hash = 1;
    if (export->pictures * 2u >= export->capacity) {
        uint32_t capacity = export->capacity ? export->capacity * 2u : 16384u;
        uint64_t *hashes = (uint64_t *)calloc(capacity, sizeof(*hashes));
        if (!hashes) return 0;
        for (uint32_t i = 0; i < export->capacity; i++) {
            uint32_t at = (uint32_t)export->hashes[i] & (capacity - 1u);
            if (!export->hashes[i]) continue;
            while (hashes[at]) at = (at + 1u) & (capacity - 1u);
            hashes[at] = export->hashes[i];
        }
        free(export->hashes);
        export->hashes = hashes;
        export->capacity = capacity;
    }
    uint32_t at = (uint32_t)hash & (export->capacity - 1u);
    for (; export->hashes[at]; at = (at + 1u) & (export->capacity - 1u))
        if (export->hashes[at] == hash) return 0;
    export->hashes[at] = hash;
    export->pictures++;
    return 1;
}

static void export_pack(Export *export, const char *name, const uint8_t *pack, uint32_t size) {
    char folder[MAX_PATH], path[MAX_PATH], temporary[MAX_PATH];
    int count = mga2_texture_pack_count(pack, size), made = 0;
    int length = (int)strcspn(name, ".");
    if (export->wanted) {
        if (!strcmp(name, export->wanted) && !export->saved && count > (int)export->index)
            export->saved = mga2_texture_pack_read(pack, size, export->index, export->found) == 1;
        return;
    }
    /* The name comes from the disc: keep it inside the folder. */
    for (int i = 0; i < length; i++)
        if (!isalnum((unsigned char)name[i]) && name[i] != '_' && name[i] != '-') count = -1;
    if (count < 0 || !length ||
        snprintf(folder, sizeof(folder), "%s\\%.*s", export->folder, length, name) >=
            (int)sizeof(folder) - 40) {
        fprintf(stderr, "textures: cannot read the pack %s\n", name);
        export->failed++;
        return;
    }
    for (uint32_t i = 0; i < (uint32_t)count; i++) {
        Mga2Picture picture;
        int read = mga2_texture_pack_read(pack, size, i, &picture);
        if (read == 2) continue;
        if (!read) {
            fprintf(stderr, "textures: cannot read picture %u of %s\n", i, name);
            export->failed++;
            continue;
        }
        if (is_new(export, picture.hash)) {
            snprintf(path, sizeof(path), "%s\\%03u_%016" PRIx64 ".png", folder, i, picture.hash);
            snprintf(temporary, sizeof(temporary), "%s.part", path);
            if (!made) made = CreateDirectoryA(folder, NULL) ||
                              GetLastError() == ERROR_ALREADY_EXISTS;
            if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES ||
                (sr_mga2_write_png(temporary, picture.width, picture.width, picture.height,
                                   picture.rgba) && MoveFileA(temporary, path))) {
                export->saved++;
            } else {
                DeleteFileA(temporary);
                fprintf(stderr, "textures: cannot write %s\n", path);
                export->failed++;
            }
        }
        free(picture.rgba);
    }
}

static void export_archive(Export *export, const uint8_t *archive, uint32_t size) {
    uint32_t table = size >= 8u ? rd32(archive + size - 4u) : size, at = 0;
    if (!inside(table, 8u, size)) { export->failed++; return; }
    uint32_t count = rd32(archive + table), names = table + 4u + count * 8u;
    if (count > MAX_ENTRIES || !inside(names, 4u, size)) { export->failed++; return; }
    for (uint32_t i = 0; i < count; i++) {
        uint32_t length = rd32(archive + table + 8u + i * 8u);
        const char *name = (const char *)archive + names;
        const char *end = (const char *)memchr(name, 0, size - 4u - names);
        if (!end || !inside(at, length, table)) { export->failed++; return; }
        if (end - name > 4 && !strcmp(end - 4, ".txp"))
            export_pack(export, name, archive + at, length);
        names += (uint32_t)(end - name) + 1u;
        at = (at + length + 127u) & ~127u;
    }
}

static void export_stage(Export *export, const char *stage) {
    char path[MAX_PATH];
    uint32_t lba, size, unpacked, at = 4;
    uint8_t *file = NULL, *files = NULL;
    snprintf(path, sizeof(path), "disc0:/PSP_GAME/USRDIR/stage/%s/_zar", stage);
    if (iso_lookup(path, &lba, &size) != 0) return;
    if (size > 4u && size <= MAX_ARCHIVE) file = (uint8_t *)malloc(size);
    if (file && iso_read(lba, 0, file, size) == (int)size && (unpacked = rd32(file)) > 4u &&
        unpacked <= MAX_ARCHIVE && (files = (uint8_t *)malloc(unpacked)) != NULL &&
        mga2_inflate(file + 4, size - 4u, files, unpacked)) {
        uint32_t count = rd32(files);
        for (; count; count--) {
            const char *name = (const char *)files + at;
            const char *end = at < unpacked ? (const char *)memchr(name, 0, unpacked - at) : NULL;
            if (!end) break;
            at = (at + (uint32_t)(end - name) + 1u + 3u) & ~3u;
            if (!inside(at, 4u, unpacked)) break;
            uint32_t length = rd32(files + at);
            at = (at + 4u + 15u) & ~15u;
            if (!inside(at, length, unpacked)) break;
            if (end - name > 4 && !strcmp(end - 4, ".qar"))
                export_archive(export, files + at, length);
            at += length + 1u;
        }
        if (count) export->failed++;
    } else {
        fprintf(stderr, "textures: cannot read the pictures of %s\n", stage);
        export->failed++;
    }
    free(files);
    free(file);
}

int mga2_texture_from_disc(const char *stage, const char *pack, uint32_t index, Mga2Picture *out) {
    Export export = {0};
    export.wanted = pack;
    export.index = index;
    export.found = out;
    memset(out, 0, sizeof(*out));
    if (iso_init() == 0) export_stage(&export, stage);
    return export.saved;
}

/* Creates the folder and those above it. */
static int make_folders(const char *folder) {
    char path[MAX_PATH];
    if (snprintf(path, sizeof(path), "%s", folder) >= (int)sizeof(path)) return 0;
    for (char *at = path; *at; at++)
        if ((*at == '\\' || *at == '/') && at > path && at[-1] != ':') {
            char was = *at;
            *at = 0;
            CreateDirectoryA(path, NULL);
            *at = was;
        }
    return CreateDirectoryA(path, NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
}

static void write_help(const char *folder) {
    char path[MAX_PATH];
    if (snprintf(path, sizeof(path), "%s\\READ ME.txt", folder) >= (int)sizeof(path)) return;
    FILE *stream = fopen(path, "w");
    if (!stream) return;
    fputs("These are the game's own pictures, from your disc. The game does not read this folder.\n"
          "\n"
          "To change one:\n"
          "1. Make a folder for your pack in mods\\textures, for example mods\\textures\\My pack.\n"
          "2. Copy the picture there and edit the copy. It may be 2, 3 or up to 8 times the size,\n"
          "   with no side over 2048.\n"
          "3. You may rename it, but keep the end: an underscore and the 16 letters and digits.\n"
          "   \"Snake face_0123456789abcdef.png\" is fine.\n"
          "4. In the game press F1 and choose \"Reload texture packs\".\n"
          "\n"
          "To switch a pack off, put an underscore in front of its folder's name and reload.\n"
          "Share only pictures you made, not these.\n", stream);
    fclose(stream);
}

int mga2_texture_export(const char *folder) {
    static IsoDirEntry entries[256];
    char beside[900], error[256];
    Export export = {0};
    int count = 0;
    if (!folder || !folder[0]) {
        if (!sr_settings_path("mods\\textures\\originals", beside, sizeof(beside),
                              error, sizeof(error))) {
            fprintf(stderr, "textures: %s\n", error);
            return 2;
        }
        folder = beside;
    }
    if (iso_init() != 0 ||
        iso_list("disc0:/PSP_GAME/USRDIR/stage", entries, 256, &count) != 0 || count < 1) {
        fprintf(stderr, "textures: the game's disc image was not found; set PSP_ISO\n");
        return 2;
    }
    if (!make_folders(folder)) {
        fprintf(stderr, "textures: cannot create %s\n", folder);
        return 2;
    }
    export.folder = folder;
    write_help(folder);
    for (int i = 0; i < count && i < 256; i++)
        if (entries[i].is_dir) export_stage(&export, entries[i].name);
    free(export.hashes);
    printf("%d pictures saved in %s\n", export.saved, folder);
    if (export.failed) printf("%d could not be saved\n", export.failed);
    return export.failed || !export.saved ? 1 : 0;
}
