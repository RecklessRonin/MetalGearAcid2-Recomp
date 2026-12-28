#include "card_mods.h"
#include "button_icons.h"

extern "C" {
#include "card_words.h"
#include "recomp.h"
#include "settings_path.h"
#include "smooth_text.h"
#include "texture_scaler.h"
}

#include <windows.h>
#include <wincodec.h>

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MGA2_CARD_MAX_RECORDS 4096u
#define MGA2_CARD_MAX_SCALE 8u
#define MGA2_CARD_MAX_BYTES (512ull * 1024ull * 1024ull)

struct SrMGA2CardMod {
    char pack[3];
    uint32_t index, identifier, count, descriptors, metadata, palette_offset;
    uint32_t storage_width, storage_height, format, width, height;
    uint64_t indices_hash, palette_hash;
    uint32_t scale;
    uint32_t *pixels;
    uint32_t *native;
    bool reported;
    const IconPicture *icon;    /* not a card: the player's buttons over a small picture */
    TextFont text;              /* nor these: the game's own text, enlarged */
    TextPart part;
    TextEdge edge;
    bool blank;                 /* a picture left out */
};

struct KnownCard {
    char pack[3];
    uint32_t index, identifier;
};

static SrMGA2CardMod *s_mods;
static uint32_t s_mod_count;
static uint64_t s_mod_bytes;
static int s_initialized;
static int s_registered_cleanup;

static uint64_t fnv64(const uint8_t *bytes, size_t size) {
    uint64_t hash = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < size; i++) {
        hash ^= bytes[i];
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

static uint32_t next_power_of_two(uint32_t value) {
    uint32_t result = 1;
    while (result < value) result <<= 1;
    return result;
}

static bool supported_pack(const char *pack) {
    return strcmp(pack, "ac") == 0 || strcmp(pack, "ch") == 0 ||
           strcmp(pack, "it") == 0 || strcmp(pack, "sp") == 0 ||
           strcmp(pack, "wp") == 0;
}

static bool parse_record(const char *line, SrMGA2CardMod *record) {
    unsigned long long indices_hash, palette_hash;
    char extra;
    memset(record, 0, sizeof(*record));
    int count = sscanf(
        line, "%2s %" SCNu32 " %" SCNx32 " %" SCNu32 " %" SCNu32
        " %" SCNu32 " %" SCNu32 " %" SCNu32 " %" SCNu32 " %" SCNu32
        " %" SCNu32 " %" SCNu32 " %llx %llx %c",
        record->pack, &record->index, &record->identifier, &record->count,
        &record->descriptors, &record->metadata, &record->palette_offset,
        &record->storage_width, &record->storage_height, &record->format,
        &record->width, &record->height, &indices_hash, &palette_hash, &extra);
    if (count != 14 || !supported_pack(record->pack) ||
        !record->count || record->count > MGA2_CARD_MAX_RECORDS ||
        record->index >= record->count ||
        !record->width || record->width > record->storage_width ||
        !record->height || record->height > record->storage_height ||
        record->storage_width > 255u || record->storage_height > 255u ||
        (record->format != 4u && record->format != 5u) ||
        record->storage_height % 8u ||
        (record->storage_width * (record->format == 4u ? 4u : 8u)) % 128u ||
        record->descriptors > 0x1000000u || record->metadata > 0x1000000u ||
        record->palette_offset > 0x1000000u) {
        return false;
    }
    record->indices_hash = (uint64_t)indices_hash;
    record->palette_hash = (uint64_t)palette_hash;
    return true;
}

static bool card_filename(
    const SrMGA2CardMod *record, char *out, size_t out_size) {
    int length = snprintf(out, out_size, "%s_%03" PRIu32 "_%08" PRIx32 ".png",
                          record->pack, record->index, record->identifier);
    return length > 0 && (size_t)length < out_size;
}

/* Renderers tell replacements apart by their address and may still be reading the pixels of one
 * when it is given up. So the pixels stay until the next time and the addresses are not reused. */
struct Retired {
    SrMGA2CardMod *mods;
    uint32_t count;
    Retired *next;
};
static Retired *s_retired;

static void free_pixels(SrMGA2CardMod *mods, uint32_t count) {
    for (uint32_t i = 0; i < count; i++) {
        free(mods[i].pixels);
        free(mods[i].native);
        mods[i].pixels = mods[i].native = nullptr;
    }
}

static void retire(SrMGA2CardMod *mods, uint32_t count) {
    Retired *retired = mods ? (Retired *)malloc(sizeof(*retired)) : nullptr;
    if (!retired) return;               /* out of memory: leave them */
    retired->mods = mods;
    retired->count = count;
    retired->next = s_retired;
    s_retired = retired;
}

static void release_mods(void) {
    retire(s_mods, s_mod_count);
    s_mods = nullptr;
    s_mod_count = 0;
    s_mod_bytes = 0;
}

static bool load_png(
    IWICImagingFactory *factory, const char *path, SrMGA2CardMod *record,
    uint64_t *used, uint64_t limit) {
    wchar_t wide_path[1024];
    if (!MultiByteToWideChar(
            CP_ACP, MB_ERR_INVALID_CHARS, path, -1,
            wide_path, (int)(sizeof(wide_path) / sizeof(wide_path[0])))) {
        fprintf(stderr, "card mods: cannot convert PNG path %s (error %lu)\n",
                path, (unsigned long)GetLastError());
        return false;
    }
    IWICBitmapDecoder *decoder = nullptr;
    IWICBitmapFrameDecode *frame = nullptr;
    IWICFormatConverter *converter = nullptr;
    HRESULT hr = factory->CreateDecoderFromFilename(
        wide_path, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &decoder);
    if (SUCCEEDED(hr)) {
        GUID format;
        hr = decoder->GetContainerFormat(&format);
        if (SUCCEEDED(hr) && !IsEqualGUID(format, GUID_ContainerFormatPng))
            hr = WINCODEC_ERR_UNKNOWNIMAGEFORMAT;
    }
    if (SUCCEEDED(hr)) hr = decoder->GetFrame(0, &frame);
    UINT width = 0, height = 0;
    if (SUCCEEDED(hr)) hr = frame->GetSize(&width, &height);
    if (FAILED(hr)) {
        fprintf(stderr, "card mods: cannot decode PNG %s (HRESULT 0x%08lx)\n",
                path, (unsigned long)hr);
        if (frame) frame->Release();
        if (decoder) decoder->Release();
        return false;
    }
    if (!width || !height || width % record->width ||
        height % record->height ||
        width / record->width != height / record->height ||
        width / record->width > MGA2_CARD_MAX_SCALE) {
        fprintf(stderr,
                "card mods: %s is %ux%u; expected %ux%u multiplied by "
                "the same integer from 1 to %u\n",
                path, width, height, record->width, record->height,
                MGA2_CARD_MAX_SCALE);
        frame->Release();
        decoder->Release();
        return false;
    }
    uint32_t scale = width / record->width;
    uint64_t pixels = (uint64_t)width * height;
    uint64_t native_pixels = (uint64_t)record->width * record->height;
    uint64_t bytes = (pixels + native_pixels) * sizeof(uint32_t);
    if (bytes > limit - *used ||
        pixels > UINT32_MAX / sizeof(uint32_t)) {
        fprintf(stderr, "card mods: PNG memory limit exceeded for %s\n", path);
        frame->Release();
        decoder->Release();
        return false;
    }
    uint32_t *rgba = (uint32_t *)malloc((size_t)pixels * sizeof(uint32_t));
    uint32_t *native = (uint32_t *)malloc(
        (size_t)native_pixels * sizeof(uint32_t));
    if (!rgba || !native) {
        fprintf(stderr, "card mods: cannot allocate pixels for %s\n", path);
        free(rgba);
        free(native);
        frame->Release();
        decoder->Release();
        return false;
    }
    hr = factory->CreateFormatConverter(&converter);
    if (SUCCEEDED(hr)) {
        hr = converter->Initialize(
            frame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone,
            nullptr, 0.0, WICBitmapPaletteTypeCustom);
    }
    if (SUCCEEDED(hr)) {
        hr = converter->CopyPixels(
            nullptr, width * sizeof(uint32_t),
            (UINT)(pixels * sizeof(uint32_t)), (BYTE *)rgba);
    }
    if (converter) converter->Release();
    frame->Release();
    decoder->Release();
    if (FAILED(hr)) {
        fprintf(stderr, "card mods: cannot read pixels from %s (HRESULT 0x%08lx)\n",
                path, (unsigned long)hr);
        free(rgba);
        free(native);
        return false;
    }
    for (uint32_t y = 0; y < record->height; y++) {
        for (uint32_t x = 0; x < record->width; x++) {
            uint32_t channels[4] = {0, 0, 0, 0};
            for (uint32_t sy = 0; sy < scale; sy++) {
                for (uint32_t sx = 0; sx < scale; sx++) {
                    uint32_t color = rgba[(y * scale + sy) * width + x * scale + sx];
                    for (uint32_t c = 0; c < 4; c++)
                        channels[c] += (color >> (c * 8u)) & 0xffu;
                }
            }
            uint32_t samples = scale * scale;
            native[y * record->width + x] =
                ((channels[0] + samples / 2u) / samples) |
                (((channels[1] + samples / 2u) / samples) << 8) |
                (((channels[2] + samples / 2u) / samples) << 16) |
                (((channels[3] + samples / 2u) / samples) << 24);
        }
    }
    record->scale = scale;
    record->pixels = rgba;
    record->native = native;
    *used += bytes;
    return true;
}

static bool known_filename(
    const char *name, const KnownCard *known, uint32_t known_count) {
    char expected[64];
    for (uint32_t i = 0; i < known_count; i++) {
        int length = snprintf(
            expected, sizeof(expected), "%s_%03" PRIu32 "_%08" PRIx32 ".png",
            known[i].pack, known[i].index, known[i].identifier);
        if (length > 0 && (size_t)length < sizeof(expected) &&
            _stricmp(name, expected) == 0) return true;
    }
    return false;
}

static void report_unknown_pngs(
    const char *directory, const KnownCard *known, uint32_t known_count) {
    char pattern[1024];
    int length = snprintf(pattern, sizeof(pattern), "%s\\*.png", directory);
    if (length < 0 || (size_t)length >= sizeof(pattern)) {
        fprintf(stderr, "card mods: mod directory path is too long\n");
        return;
    }
    WIN32_FIND_DATAA found;
    HANDLE search = FindFirstFileA(pattern, &found);
    if (search == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        if (error != ERROR_FILE_NOT_FOUND)
            fprintf(stderr, "card mods: cannot scan %s (error %lu)\n",
                    directory, (unsigned long)error);
        return;
    }
    do {
        if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
            !known_filename(found.cFileName, known, known_count)) {
            fprintf(stderr, "card mods: unknown replacement PNG %s\\%s\n",
                    directory, found.cFileName);
        }
    } while (FindNextFileA(search, &found));
    DWORD error = GetLastError();
    if (error != ERROR_NO_MORE_FILES)
        fprintf(stderr, "card mods: cannot finish scanning %s (error %lu)\n",
                directory, (unsigned long)error);
    FindClose(search);
}

static void initialize(void) {
    if (s_initialized) return;
    s_initialized = 1;
    if (!s_registered_cleanup) {
        if (atexit(sr_mga2_card_mod_shutdown) != 0) {
            fprintf(stderr, "card mods: cannot register cleanup\n");
            return;
        }
        s_registered_cleanup = 1;
    }
    char directory[1024], catalog[1024], error[256];
    if (!sr_settings_path(
            "mods\\cards", directory, sizeof(directory), error, sizeof(error)) ||
        !sr_settings_path(
            "mods\\cards\\catalog.txt", catalog, sizeof(catalog),
            error, sizeof(error))) {
        fprintf(stderr, "card mods: %s\n", error);
        return;
    }
    DWORD attributes = GetFileAttributesA(directory);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        DWORD code = GetLastError();
        if (code != ERROR_FILE_NOT_FOUND && code != ERROR_PATH_NOT_FOUND)
            fprintf(stderr, "card mods: cannot access %s (error %lu)\n",
                    directory, (unsigned long)code);
        return;
    }
    if (!(attributes & FILE_ATTRIBUTE_DIRECTORY)) {
        fprintf(stderr, "card mods: %s is not a directory\n", directory);
        return;
    }
    FILE *stream = fopen(catalog, "rb");
    if (!stream) {
        fprintf(stderr, "card mods: cannot open catalog %s: %s\n",
                catalog, strerror(errno));
        return;
    }
    char line[512];
    if (!fgets(line, sizeof(line), stream) ||
        (strcmp(line, "MGA2_CARD_CATALOG 1\n") != 0 &&
         strcmp(line, "MGA2_CARD_CATALOG 1\r\n") != 0)) {
        fprintf(stderr, "card mods: invalid catalog header in %s\n", catalog);
        fclose(stream);
        return;
    }
    KnownCard *known = (KnownCard *)calloc(MGA2_CARD_MAX_RECORDS, sizeof(*known));
    s_mods = (SrMGA2CardMod *)calloc(MGA2_CARD_MAX_RECORDS, sizeof(*s_mods));
    if (!known || !s_mods) {
        free(known);
        fprintf(stderr, "card mods: cannot allocate catalog records\n");
        fclose(stream);
        return;
    }
    HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    bool uninitialize_com = SUCCEEDED(com);
    IWICImagingFactory *factory = nullptr;
    if (FAILED(com) && com != RPC_E_CHANGED_MODE) {
        fprintf(stderr, "card mods: COM initialization failed (HRESULT 0x%08lx)\n",
                (unsigned long)com);
        free(known);
        fclose(stream);
        return;
    }
    HRESULT hr = CoCreateInstance(
        CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&factory));
    if (FAILED(hr)) {
        fprintf(stderr, "card mods: PNG decoder initialization failed (HRESULT 0x%08lx)\n",
                (unsigned long)hr);
        if (uninitialize_com) CoUninitialize();
        free(known);
        fclose(stream);
        return;
    }
    uint32_t known_count = 0;
    uint32_t line_number = 1;
    bool bad_catalog = false;
    while (fgets(line, sizeof(line), stream)) {
        line_number++;
        SrMGA2CardMod record;
        if (!strchr(line, '\n') || !parse_record(line, &record) ||
            known_count >= MGA2_CARD_MAX_RECORDS) {
            fprintf(stderr, "card mods: invalid catalog entry at %s:%" PRIu32 "\n",
                    catalog, line_number);
            bad_catalog = true;
            break;
        }
        for (uint32_t i = 0; i < known_count; i++) {
            if (strcmp(known[i].pack, record.pack) == 0 &&
                known[i].index == record.index) {
                fprintf(stderr, "card mods: duplicate catalog entry at %s:%" PRIu32 "\n",
                        catalog, line_number);
                bad_catalog = true;
                break;
            }
        }
        if (bad_catalog) break;
        memcpy(known[known_count].pack, record.pack, sizeof(record.pack));
        known[known_count].index = record.index;
        known[known_count].identifier = record.identifier;
        known_count++;
        char name[64], path[1024];
        if (!card_filename(&record, name, sizeof(name))) {
            fprintf(stderr, "card mods: invalid replacement filename at %s:%" PRIu32 "\n",
                    catalog, line_number);
            bad_catalog = true;
            break;
        }
        int length = snprintf(path, sizeof(path), "%s\\%s", directory, name);
        if (length < 0 || (size_t)length >= sizeof(path)) {
            fprintf(stderr, "card mods: replacement path is too long: %s\n", name);
            bad_catalog = true;
            break;
        }
        DWORD file_attributes = GetFileAttributesA(path);
        if (file_attributes == INVALID_FILE_ATTRIBUTES) {
            DWORD code = GetLastError();
            if (code != ERROR_FILE_NOT_FOUND && code != ERROR_PATH_NOT_FOUND)
                fprintf(stderr, "card mods: cannot access %s (error %lu)\n",
                        path, (unsigned long)code);
            continue;
        }
        if (file_attributes & FILE_ATTRIBUTE_DIRECTORY) {
            fprintf(stderr, "card mods: replacement is a directory: %s\n", path);
            continue;
        }
        if (load_png(factory, path, &record, &s_mod_bytes, MGA2_CARD_MAX_BYTES)) {
            s_mods[s_mod_count++] = record;
            fprintf(stderr, "card mods: loaded %s (%" PRIu32 "x)\n", name, record.scale);
        }
    }
    if (ferror(stream)) {
        fprintf(stderr, "card mods: cannot read catalog %s: %s\n",
                catalog, strerror(errno));
        bad_catalog = true;
    }
    if (bad_catalog) {
        fprintf(stderr, "card mods: disabling replacements from the invalid catalog\n");
        release_mods();
    } else {
        report_unknown_pngs(directory, known, known_count);
    }
    factory->Release();
    if (uninitialize_com) CoUninitialize();
    free(known);
    fclose(stream);
}

static bool guest_ram_range(uint32_t address, uint64_t size) {
    uint32_t physical = SR_PHYS(address);
    return size && physical >= 0x08000000u &&
           (uint64_t)physical + size <= UINT64_C(0x0c000000);
}

static uint32_t guest_u32(uint32_t address) {
    uint32_t value;
    memcpy(&value, SR_HOST(address), sizeof(value));
    return value;
}

/* ---- button pictures ---- */

#define MGA2_ICON_SCALE 4u
#define MGA2_MAX_ICONS 512u

static const IconPicture *(*s_find_icon)(const uint8_t *indices, int width, int height);
static SrMGA2CardMod s_icons[MGA2_MAX_ICONS];
static uint32_t s_icon_count;

extern "C" void sr_mga2_card_mod_set_icons(
    const IconPicture *(*find)(const uint8_t *indices, int width, int height)) {
    s_find_icon = find;
}

static const SrMGA2CardMod *icon_find(const GeState *state) {
    bool coloured = state && state->tex_fmt == 5u && state->tex_w == 32 && state->tex_h == 32;
    if (!s_find_icon || !state || !state->tex_enable || state->clear ||
        !state->tex_swizzle || (state->tex_fmt != 4u && !coloured) ||
        !((state->tex_h == 32 && state->tex_w == 32) || coloured ||
          (state->tex_h == 16 && (state->tex_w == 32 || state->tex_w == 64)) ||
          (state->tex_h == 64 && state->tex_w == 64) ||
          (state->tex_h == 512 && state->tex_w == 256)) ||
        ge_texture_buffer_width(state->tex_fmt, state->tex_bufw) != (uint32_t)state->tex_w ||
        !guest_ram_range(state->tex_addr, (uint64_t)state->tex_w * state->tex_h)) return nullptr;
    const IconPicture *icon = s_find_icon(
        (const uint8_t *)SR_HOST(state->tex_addr), coloured ? 64 : state->tex_w, state->tex_h);
    if (!icon) return nullptr;
    for (uint32_t i = 0; i < s_icon_count; i++)
        if (s_icons[i].icon == icon) return &s_icons[i];
    if (s_icon_count == MGA2_MAX_ICONS) return nullptr;
    SrMGA2CardMod *mod = &s_icons[s_icon_count++];
    mod->icon = icon;
    mod->scale = MGA2_ICON_SCALE;
    return mod;
}

/* The mean of the picture over a box given in 1/`scale` texels. False outside every spot. */
static bool icon_pixel(
    const IconPicture *icon, uint32_t x, uint32_t y, uint32_t scale, uint32_t *rgba) {
    for (int i = 0; i < icon->spots; i++) {
        const IconSpot *spot = &icon->spot[i];
        uint32_t left = (uint32_t)spot->x * scale, top = (uint32_t)spot->y * scale;
        uint32_t width = (uint32_t)spot->width * scale, height = (uint32_t)spot->height * scale;
        if (x < left || y < top || x >= left + width || y >= top + height) continue;
        /* the picture is square: centre it */
        uint32_t side = width < height ? width : height;
        int32_t px = (int32_t)(x - left) - (int32_t)(width - side) / 2;
        int32_t py = (int32_t)(y - top) - (int32_t)(height - side) / 2;
        uint32_t sum = 0, count = 0;
        if (px >= 0 && py >= 0 && px < (int32_t)side && py < (int32_t)side) {
            uint32_t x0 = (uint32_t)px * ICON_SIZE / side, x1 = ((uint32_t)px + 1u) * ICON_SIZE / side;
            uint32_t y0 = (uint32_t)py * ICON_SIZE / side, y1 = ((uint32_t)py + 1u) * ICON_SIZE / side;
            if (x1 == x0) x1++;
            if (y1 == y0) y1++;
            for (uint32_t sy = y0; sy < y1; sy++)
                for (uint32_t sx = x0; sx < x1; sx++, count++)
                    sum += spot->mask[sy * ICON_SIZE + sx];
        }
        uint32_t shade = count ? sum / count : 0;
        *rgba = icon->solid == 1 ? 0xff000000u | shade * 0x010101u
              : icon->solid == 2 ? shade << 24
              : icon->solid == 3 ? 0xff000000u | shade * 0x78u / 255u * 0x010101u
              : icon->solid == 4 ? 0xff000000u | shade
                                 : 0x00ffffffu | shade << 24;
        return true;
    }
    return false;
}

static int icon_compose(
    const IconPicture *icon, const uint32_t *original, uint32_t width, uint32_t height,
    uint32_t scale, uint32_t level, uint32_t output_width, uint32_t output_height,
    uint32_t *destination) {
    bool whole = !level && output_width == width * scale && output_height == height * scale;
    if (!whole || scale == 1u ||
        !sr_texture_scale_rgba(original, width, height, scale, destination))
        for (uint32_t y = 0; y < output_height && original != destination; y++)
            for (uint32_t x = 0; x < output_width; x++)
                destination[(size_t)y * output_width + x] =
                    original[(size_t)((uint64_t)y * height / output_height) * width +
                             (uint64_t)x * width / output_width];
    if (!whole) return 1;       /* these pictures have no smaller levels */
    for (uint32_t y = 0; y < output_height; y++)
        for (uint32_t x = 0; x < output_width; x++)
            icon_pixel(icon, x, y, scale, &destination[(size_t)y * output_width + x]);
    return 1;
}

/* ---- the game's text ---- */

/* Another edge is another picture, and so is another part with text. */
#define TEXT_MODS 256u
static SrMGA2CardMod s_texts[TEXT_MODS];

static const SrMGA2CardMod *text_find(const GeState *state) {
    uint32_t scale = mga2_text_scale();
    if (!scale || !state || !state->tex_enable || state->clear || state->tex_fmt != 4u || state->tex_w <= 0 || state->tex_h <= 0)
        return nullptr;
    TextPart part;
    TextFont font = mga2_text_picture(state->tex_addr, (uint32_t)state->tex_w,
                                      (uint32_t)state->tex_h, &part);
    if (font == TEXT_NONE) return nullptr;
    TextEdge edge = mga2_text_edge();
    for (uint32_t i = 0; i < TEXT_MODS; i++) {
        SrMGA2CardMod *mod = &s_texts[i];
        if (mod->text && (mod->text != font || mod->edge != edge || mod->part.across != part.across ||
                          mod->part.down != part.down)) continue;
        mod->text = font;
        mod->edge = edge;
        mod->part = part;
        mod->scale = scale;
        return mod;
    }
    return nullptr;
}

/* ---- texture packs ----
 * A PNG in mods\textures whose name ends in _<hash>.png, or is just <hash>.png, replaces the
 * picture with that hash, which covers its size, pixels and the colors it uses. It may be in any
 * folder below, except "originals", "templates" and those that start with an underscore. While
 * mods\textures\templates exists, pictures are written there as they are drawn. Only pictures
 * with palettes take part, which leaves out films and the screen. */

/* The Memory Stick over the start-up message, and the one with a cross. */
#define MEMORY_STICK_PICTURE UINT64_C(0xdb439f106064bdde)
#define NO_MEMORY_STICK_PICTURE UINT64_C(0x9f06815f99007b78)
#define MEMORY_STICK_WIDTH 128u
#define MEMORY_STICK_HEIGHT 64u

#define TEXTURE_MAX_FILES 16384u
#define TEXTURE_MAX_BYTES (2048ull * 1024ull * 1024ull)
#define TEXTURE_MAX_SIDE 2048u
#define TEXTURE_MAX_DEPTH 6
#define TEXTURE_CACHE 8192u
#define TEXTURE_MAX_TEMPLATES 20000u

struct TextureFile {
    uint64_t hash;
    char *path;
    SrMGA2CardMod *mod;
    bool tried;
};

struct TextureSeen {
    uint64_t key;
    TextureFile *file;
    const CardWord *word;       /* on a small card, to be drawn from the large card's */
    bool left_out;
};

static TextureFile *s_files;            /* in order of hash */
static SrMGA2CardMod *s_file_mods;
static uint32_t s_file_count;
static uint64_t s_file_bytes;
static TextureSeen *s_seen;
static bool s_textures_ready, s_write_templates;
static uint32_t s_templates;
static char s_texture_directory[900];

static int compare_hashes(const void *a, const void *b) {
    uint64_t x = ((const TextureFile *)a)->hash, y = ((const TextureFile *)b)->hash;
    return x < y ? -1 : x > y;
}

static int compare_files(const void *a, const void *b) {
    int order = compare_hashes(a, b);
    return order ? order : _stricmp(((const TextureFile *)a)->path, ((const TextureFile *)b)->path);
}

static bool is_directory(const char *path) {
    DWORD attributes = GetFileAttributesA(path);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
}

/* The hash at the end of a file's name. */
static bool name_hash(const char *name, uint64_t *hash) {
    size_t length = strlen(name);
    if (length < 20u || _stricmp(name + length - 4u, ".png") != 0 ||
        (length > 20u && name[length - 21u] != '_')) return false;
    char *end;
    if (strspn(name + length - 20u, "0123456789abcdefABCDEF") != 16u) return false;
    *hash = _strtoui64(name + length - 20u, &end, 16);
    return end == name + length - 4u;
}

static void find_files(const char *directory, int depth) {
    char path[1024];
    WIN32_FIND_DATAA found;
    if (snprintf(path, sizeof(path), "%s\\*", directory) >= (int)sizeof(path)) return;
    HANDLE search = FindFirstFileA(path, &found);
    if (search == INVALID_HANDLE_VALUE) return;
    do {
        const char *name = found.cFileName;
        size_t length = strlen(name);
        uint64_t hash;
        if (snprintf(path, sizeof(path), "%s\\%s", directory, name) >= (int)sizeof(path)) continue;
        if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (name[0] != '.' && name[0] != '_' && depth < TEXTURE_MAX_DEPTH &&
                _stricmp(name, "originals") != 0 && _stricmp(name, "templates") != 0)
                find_files(path, depth + 1);
        } else if (length < 4u || _stricmp(name + length - 4u, ".png") != 0) {
            continue;
        } else if (!name_hash(name, &hash)) {
            fprintf(stderr, "texture mods: %s is not named after an original\n", name);
        } else if (s_file_count == TEXTURE_MAX_FILES) {
            fprintf(stderr, "texture mods: too many pictures; %s is left out\n", name);
        } else if ((s_files[s_file_count].path = _strdup(path)) != nullptr) {
            s_files[s_file_count++].hash = hash;
        }
    } while (FindNextFileA(search, &found));
    FindClose(search);
}

static void textures_initialize(void) {
    char error[256], path[1024];
    if (s_textures_ready) return;
    s_textures_ready = true;
    s_seen = (TextureSeen *)calloc(TEXTURE_CACHE, sizeof(*s_seen));
    if (!sr_settings_path("mods\\textures", s_texture_directory, sizeof(s_texture_directory),
                          error, sizeof(error)) || !is_directory(s_texture_directory)) return;
    snprintf(path, sizeof(path), "%s\\templates", s_texture_directory);
    s_write_templates = is_directory(path);
    s_files = (TextureFile *)calloc(TEXTURE_MAX_FILES, sizeof(*s_files));
    if (s_files) find_files(s_texture_directory, 0);
    if (s_file_count) {
        uint32_t kept = 0;
        qsort(s_files, s_file_count, sizeof(*s_files), compare_files);
        for (uint32_t i = 0; i < s_file_count; i++) {
            if (kept && s_files[kept - 1u].hash == s_files[i].hash) {
                fprintf(stderr, "texture mods: %s is used instead of %s\n",
                        s_files[kept - 1u].path, s_files[i].path);
                free(s_files[i].path);
            } else {
                s_files[kept++] = s_files[i];
            }
        }
        s_file_mods = (SrMGA2CardMod *)calloc(kept, sizeof(*s_file_mods));
        s_file_count = s_file_mods ? kept : 0u;
        for (uint32_t i = 0; i < s_file_count; i++) s_files[i].mod = &s_file_mods[i];
    }
    if (s_file_count || s_write_templates)
        fprintf(stderr, "texture mods: %" PRIu32 " pictures%s\n", s_file_count,
                s_write_templates ? ", writing templates" : "");
}

static void textures_release(void) {
    for (uint32_t i = 0; i < s_file_count; i++) free(s_files[i].path);
    retire(s_file_mods, s_file_count);
    free(s_files);
    free(s_seen);
    s_files = nullptr;
    s_file_mods = nullptr;
    s_seen = nullptr;
    s_file_count = s_templates = 0;
    s_file_bytes = 0;
    s_textures_ready = s_write_templates = false;
}

static IWICImagingFactory *imaging(void) {
    IWICImagingFactory *factory = nullptr;
    HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(com) && com != RPC_E_CHANGED_MODE) return nullptr;
    /* COM stays ready on this thread: pictures are read as they are first drawn */
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory)))) return nullptr;
    return factory;
}

int sr_mga2_write_png(const char *path, uint32_t stride, uint32_t width, uint32_t height,
                      const uint32_t *rgba) {
    wchar_t wide[1024];
    if (!MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, path, -1, wide, 1024)) return 0;
    bool written = false;
    size_t count = (size_t)width * height;
    uint32_t *bgra = (uint32_t *)malloc(count * sizeof(uint32_t));
    IWICImagingFactory *factory = bgra ? imaging() : nullptr;
    IWICStream *stream = nullptr;
    IWICBitmapEncoder *encoder = nullptr;
    IWICBitmapFrameEncode *frame = nullptr;
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    if (factory) {
        for (size_t i = 0; i < count; i++) {
            uint32_t color = rgba[i / width * stride + i % width];
            bgra[i] = (color & 0xff00ff00u) | (color >> 16 & 0xffu) | (color & 0xffu) << 16;
        }
        HRESULT hr = factory->CreateStream(&stream);
        if (SUCCEEDED(hr)) hr = stream->InitializeFromFilename(wide, GENERIC_WRITE);
        if (SUCCEEDED(hr)) hr = factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder);
        if (SUCCEEDED(hr)) hr = encoder->Initialize(stream, WICBitmapEncoderNoCache);
        if (SUCCEEDED(hr)) hr = encoder->CreateNewFrame(&frame, nullptr);
        if (SUCCEEDED(hr)) hr = frame->Initialize(nullptr);
        if (SUCCEEDED(hr)) hr = frame->SetSize(width, height);
        if (SUCCEEDED(hr)) hr = frame->SetPixelFormat(&format);
        if (SUCCEEDED(hr) && !IsEqualGUID(format, GUID_WICPixelFormat32bppBGRA)) hr = E_FAIL;
        if (SUCCEEDED(hr)) hr = frame->WritePixels(height, width * 4u,
                                                   (UINT)(count * 4u), (BYTE *)bgra);
        if (SUCCEEDED(hr)) hr = frame->Commit();
        if (SUCCEEDED(hr)) hr = encoder->Commit();
        written = SUCCEEDED(hr);
        if (!written)
            fprintf(stderr, "texture mods: cannot write %s (HRESULT 0x%08lx)\n",
                    path, (unsigned long)hr);
    }
    if (frame) frame->Release();
    if (encoder) encoder->Release();
    if (stream) stream->Release();
    if (factory) factory->Release();
    free(bgra);
    return written;
}

static void write_template(uint64_t hash, uint32_t stride, uint32_t width, uint32_t height,
                           const uint32_t *rgba) {
    char path[1024];
    snprintf(path, sizeof(path), "%s\\templates\\%016" PRIx64 ".png", s_texture_directory, hash);
    if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) return;
    s_templates++;
    sr_mga2_write_png(path, stride, width, height, rgba);
}

static uint64_t mix(uint64_t hash, uint64_t value) {
    hash = (hash ^ value) * UINT64_C(0x9e3779b97f4a7c15);
    return hash ^ hash >> 29;
}

uint64_t sr_mga2_texture_hash(
    uint32_t width, uint32_t height, uint32_t stored, uint32_t stride, uint32_t format,
    int swizzled, const uint8_t *data, uint32_t bytes, const uint32_t *colors) {
    bool used[256] = {};
    uint64_t hash = mix(width | height << 16, (uint64_t)stored << 32 | stride << 8 |
                        format << 1 | (swizzled ? 1u : 0u));
    for (uint32_t i = 0; i < bytes; i++) {
        if (format == 5u) used[data[i]] = true;
        else used[data[i] & 15u] = used[data[i] >> 4] = true;
    }
    hash = mix(hash, fnv64(data, bytes));
    for (uint32_t i = 0; i < (format == 4u ? 16u : 256u); i++)
        if (used[i]) hash = mix(hash, (uint64_t)colors[i] << 32 | i);
    return hash;
}

/* Where the palette register finds an index: see get_clut in the toolkit. */
static uint32_t palette_color(const GeState *state, uint32_t index) {
    uint32_t word = state->clut_fmt, value = 0;
    uint32_t start = (word >> 16 & 31u) << 4, limit = (word & 3u) == 3u ? 0xffu : 0x1ffu;
    index = ((index >> (word >> 2 & 31u)) & (word >> 8 & 255u)) | (start & limit);
    if ((word & 3u) == 3u) memcpy(&value, state->clutram + (index * 4u & 2047u), 4);
    else memcpy(&value, state->clutram + (index * 2u & 2047u), 2);
    return value;
}

/* A texture's height is rounded up, so what follows the picture in memory is part of it. The
 * game's own record of the picture says where it ends. */
static uint32_t picture_record(const GeState *state, uint32_t stride) {
    /* the record: width and its logarithm, height and its logarithm, format, pixels, palette */
    uint32_t palette = SR_PHYS(state->clut_addr);
    if (!guest_ram_range(palette, 4u)) return 0;
    uint32_t stop = palette > 0x08900000u ? palette - 0x100000u : 0x08800000u;
    for (uint32_t at = palette & ~3u; at >= stop + 12u; at -= 4u) {
        if (SR_PHYS(guest_u32(at)) != palette ||
            (guest_u32(at - 8u) & 0xffu) != state->tex_fmt) continue;
        uint32_t size = guest_u32(at - 12u);
        if ((size & 0xfffu) == stride && 1u << (size >> 12 & 15u) == (uint32_t)state->tex_w &&
            (size >> 16 & 0xfffu) && 1u << (size >> 28) == (uint32_t)state->tex_h &&
            (size >> 16 & 0xfffu) <= (uint32_t)state->tex_h) return at - 12u;
    }
    return 0;
}

static uint32_t stored_height(uint32_t record, uint32_t height) {
    return record ? guest_u32(record) >> 16 & 0xfffu : height;
}

/* Scenery is copied to video memory, so its pictures are read there. */
static bool texture_range(uint32_t address, uint32_t size) {
    uint32_t physical = SR_PHYS(address);
    return guest_ram_range(address, size) ||
           (physical >= 0x04000000u && physical + size <= 0x04200000u);
}

static TextureFile *texture_file(uint64_t hash) {
    TextureFile wanted = {};
    wanted.hash = hash;
    if (!s_file_count) return nullptr;
    TextureFile *file =
        (TextureFile *)bsearch(&wanted, s_files, s_file_count, sizeof(*s_files), compare_hashes);
    return file;
}

/* Pictures of the PSP that make no sense here, by the hash that texture packs use. A pack can
 * still put its own in their place. */
static uint64_t s_left_out[3] = {MEMORY_STICK_PICTURE, NO_MEMORY_STICK_PICTURE};
static SrMGA2CardMod s_blank;

extern "C" void sr_mga2_card_mod_leave_out(uint64_t hash) {
    s_left_out[2] = hash;
}

/* ---- the words on small cards ---- */

#define CARD_WORDS 16u
static SrMGA2CardMod s_card_words[CARD_WORDS];
static const CardWord *s_card_word_of[CARD_WORDS];

/* The large card's picture of the same word, from the pack in memory; the caller frees it. */
static uint32_t *large_word(const CardWord *word, uint32_t record) {
    uint32_t at = record + (uint32_t)(word->apart * 16), colors[256];
    if (!record || !guest_ram_range(at, 16u)) return nullptr;
    uint32_t size = guest_u32(at), kind = guest_u32(at + 4u);
    uint32_t source = SR_PHYS(guest_u32(at + 8u)), palette = SR_PHYS(guest_u32(at + 12u));
    uint32_t stride = size & 0xfffu, stored = size >> 16 & 0xfffu;
    uint32_t bytes = kind == 4u ? stride * stored / 2u : stride * stored;
    uint32_t count = kind == 4u ? 16u : 256u, row = kind == 4u ? stride / 2u : stride;
    if ((kind != 4u && kind != 5u) || stride != word->large_width || stored != word->large_height ||
        row % 16u || stored % 8u || !guest_ram_range(source, bytes) ||
        !guest_ram_range(palette, count * 4u)) return nullptr;
    const uint8_t *data = (const uint8_t *)SR_HOST(source);
    for (uint32_t i = 0; i < count; i++) colors[i] = guest_u32(palette + i * 4u);
    if (sr_mga2_texture_hash(1u << (size >> 12 & 15u), 1u << (size >> 28), stored, stride, kind, 1,
                             data, bytes, colors) != word->large) return nullptr;
    uint32_t *pixels = (uint32_t *)malloc((size_t)stride * stored * sizeof(*pixels));
    for (uint32_t y = 0; pixels && y < stored; y++)
        for (uint32_t x = 0; x < stride; x++) {
            uint32_t column = kind == 4u ? x / 2u : x;
            uint8_t value = data[y / 8u * row * 8u + column / 16u * 128u + y % 8u * 16u +
                                 column % 16u];
            if (kind == 4u) value = x & 1u ? value >> 4 : value & 15u;
            pixels[y * stride + x] = colors[value];
        }
    return pixels;
}

/* Drawn once for each sharpness, and kept. Not at the PSP's own size, where there is no room for
 * better letters. */
static const SrMGA2CardMod *card_word_find(const GeState *state, uint32_t stride, TextureSeen *seen) {
    uint32_t scale = 2u * mga2_text_scale();
    if (scale > MGA2_CARD_MAX_SCALE) scale = MGA2_CARD_MAX_SCALE;
    if (!scale) return nullptr;
    for (uint32_t i = 0; i < CARD_WORDS; i++) {
        SrMGA2CardMod *mod = &s_card_words[i];
        if (mod->pixels) {
            if (s_card_word_of[i] == seen->word && mod->scale == scale) return mod;
            continue;
        }
        uint32_t *large = large_word(seen->word, picture_record(state, stride));
        size_t dots = (size_t)seen->word->width * seen->word->height * scale * scale;
        uint32_t *pixels = large ? (uint32_t *)malloc(dots * sizeof(*pixels)) : nullptr;
        if (pixels && mga2_card_word_draw(seen->word, large, scale, pixels)) {
            mod->width = seen->word->width;
            mod->height = seen->word->height;
            mod->scale = scale;
            mod->pixels = pixels;
            s_card_word_of[i] = seen->word;
        } else {
            free(pixels);
            seen->word = nullptr;       /* not again for this picture */
        }
        free(large);
        return mod->pixels ? mod : nullptr;
    }
    return nullptr;
}

static const SrMGA2CardMod *texture_find(const GeState *state) {
    textures_initialize();
    if (!s_seen || !state || !state->tex_enable || state->clear ||
        (state->tex_fmt != 4u && state->tex_fmt != 5u) || (state->tex_mode & 0x100u) ||
        state->tex_w < 8 || state->tex_h < 8 || state->tex_w > 512 || state->tex_h > 512)
        return nullptr;
    uint32_t width = (uint32_t)state->tex_w, height = (uint32_t)state->tex_h;
    if (!s_file_count && !s_write_templates && !s_left_out[2] &&
        !(width == MEMORY_STICK_WIDTH && height == MEMORY_STICK_HEIGHT) &&
        !mga2_card_word_size(width, height)) return nullptr;
    uint32_t stride = ge_texture_buffer_width(state->tex_fmt, state->tex_bufw);
    uint32_t bytes = state->tex_fmt == 4u ? stride * height / 2u : stride * height;
    uint32_t shown = stride < width ? stride : width;
    if (stride < 8u || stride > 1024u || !texture_range(state->tex_addr, bytes))
        return nullptr;
    const uint8_t *data = (const uint8_t *)SR_HOST(state->tex_addr);
    uint32_t colors = state->tex_fmt == 4u ? 16u : 256u;
    uint64_t key = mix(state->tex_addr, (uint64_t)bytes << 32 | width << 16 | stride);
    key = mix(key, (uint64_t)state->clut_fmt << 32 | state->tex_fmt << 1 |
                   (state->tex_swizzle ? 1u : 0u));
    for (uint32_t i = 0; i < 64u; i++) {
        uint64_t part;
        memcpy(&part, data + (size_t)i * (bytes - 8u) / 63u, sizeof(part));
        key = mix(key, part);
    }
    for (uint32_t i = 0; i < colors; i++) key = mix(key, palette_color(state, i));
    TextureSeen *seen = &s_seen[key % TEXTURE_CACHE];
    if (seen->key != key) {
        uint32_t stored = stored_height(picture_record(state, stride), height);
        uint32_t used_bytes = state->tex_fmt == 4u ? stride * stored / 2u : stride * stored;
        uint32_t palette[256];
        for (uint32_t i = 0; i < colors; i++) palette[i] = palette_color(state, i);
        uint64_t hash = sr_mga2_texture_hash(width, height, stored, stride, state->tex_fmt,
                                             state->tex_swizzle != 0, data, used_bytes, palette);
        seen->key = key;
        seen->file = texture_file(hash);
        seen->word = mga2_card_word(hash);
        seen->left_out = hash && (hash == s_left_out[0] || hash == s_left_out[1] ||
                                   hash == s_left_out[2]);
        if (s_write_templates && s_templates < TEXTURE_MAX_TEMPLATES) {
            uint32_t *pixels = (uint32_t *)malloc((size_t)width * height * sizeof(uint32_t));
            if (pixels) {
                ge_decode_tex_rgba(pixels);
                write_template(hash, width, shown, stored, pixels);
                free(pixels);
            }
        }
        if (seen->file && !seen->file->tried) {
            IWICImagingFactory *factory = imaging();
            SrMGA2CardMod *mod = seen->file->mod;
            seen->file->tried = true;
            mod->width = shown;
            mod->height = stored;
            if (factory && load_png(factory, seen->file->path, mod, &s_file_bytes, TEXTURE_MAX_BYTES)) {
                uint32_t side = width > height ? width : height;
                if (side * mod->scale > TEXTURE_MAX_SIDE)
                    mod->scale = 0;
                fprintf(stderr, "texture mods: %s %s\n", seen->file->path,
                        mod->scale ? "applied" : "is too large: no side may pass 2048");
            }
            if (factory) factory->Release();
        }
    }
    if (seen->file && seen->file->mod->pixels && seen->file->mod->scale) return seen->file->mod;
    if (!seen->left_out) return seen->word ? card_word_find(state, stride, seen) : nullptr;
    s_blank.blank = true;
    s_blank.scale = 1u;
    return &s_blank;
}

static const SrMGA2CardMod *card_find(const GeState *state) {
    initialize();
    if (!s_mod_count || !state || !state->tex_enable || state->clear ||
        !state->tex_swizzle || (state->tex_fmt != 4u && state->tex_fmt != 5u) ||
        (state->clut_fmt & 3u) != 3u || ((state->clut_fmt >> 2) & 31u) ||
        ((state->clut_fmt >> 16) & 31u) || (state->tex_mode & 0x100u)) {
        return nullptr;
    }
    uint32_t mask = (state->clut_fmt >> 8) & 255u;
    if ((state->tex_fmt == 5u && mask != 255u) ||
        (state->tex_fmt == 4u && mask != 15u && mask != 255u))
        return nullptr;
    uint32_t palette = SR_PHYS(state->clut_addr);
    for (uint32_t i = 0; i < s_mod_count; i++) {
        SrMGA2CardMod *mod = &s_mods[i];
        if (state->tex_fmt != mod->format ||
            ge_texture_buffer_width(state->tex_fmt, state->tex_bufw) !=
                mod->storage_width ||
            state->tex_w != (int)next_power_of_two(mod->storage_width) ||
            state->tex_h != (int)next_power_of_two(mod->storage_height) ||
            palette < mod->palette_offset) continue;
        uint32_t base = palette - mod->palette_offset;
        uint64_t descriptor = (uint64_t)base + mod->descriptors + mod->index * 16u;
        uint64_t metadata = (uint64_t)base + mod->metadata + mod->index * 48u;
        uint32_t palette_bytes = mod->format == 4u ? 64u : 1024u;
        uint32_t index_bytes = mod->storage_width * mod->storage_height *
                               (mod->format == 4u ? 4u : 8u) / 8u;
        if (!guest_ram_range(base, 32u) || descriptor > UINT32_MAX ||
            metadata > UINT32_MAX ||
            !guest_ram_range((uint32_t)descriptor, 16u) ||
            !guest_ram_range((uint32_t)metadata, 48u) ||
            !guest_ram_range(palette, palette_bytes) ||
            !guest_ram_range(state->tex_addr, index_bytes)) continue;
        if ((guest_u32(base + 4u) & 0xffffu) != 0x800cu ||
            guest_u32(base + 8u) != mod->count ||
            SR_PHYS(guest_u32(base + 12u)) != base + mod->descriptors ||
            guest_u32(base + 16u) != mod->count ||
            SR_PHYS(guest_u32(base + 20u)) != base + mod->metadata ||
            (guest_u32((uint32_t)descriptor) & 0x00ff00ffu) !=
                (mod->storage_width | (mod->storage_height << 16)) ||
            guest_u32((uint32_t)descriptor + 4u) != (0x00020000u | mod->format) ||
            SR_PHYS(guest_u32((uint32_t)descriptor + 12u)) != palette ||
            guest_u32((uint32_t)metadata + 4u) != mod->identifier ||
            guest_u32((uint32_t)metadata + 12u) !=
                (mod->width | (mod->height << 16))) continue;
        const uint8_t *colors = (const uint8_t *)SR_HOST(palette);
        if (memcmp(colors, state->clutram, palette_bytes) != 0 ||
            fnv64(colors, palette_bytes) != mod->palette_hash) continue;
        const uint8_t *indices = (const uint8_t *)SR_HOST(state->tex_addr);
        if (fnv64(indices, index_bytes) != mod->indices_hash) continue;
        if (!mod->reported) {
            char name[64];
            if (card_filename(mod, name, sizeof(name)))
                fprintf(stderr, "card mods: applying %s\n", name);
            mod->reported = true;
        }
        return mod;
    }
    return nullptr;
}

const SrMGA2CardMod *sr_mga2_card_mod_find(const GeState *state) {
    const SrMGA2CardMod *mod = icon_find(state);
    if (!mod) mod = card_find(state);
    if (!mod) mod = texture_find(state);
    return mod ? mod : text_find(state);
}

uint32_t sr_mga2_card_mod_scale(const SrMGA2CardMod *mod) {
    return mod ? mod->scale : 1u;
}

uint64_t sr_mga2_card_mod_max_pixels(uint32_t texture_scale) {
    (void)texture_scale;
    initialize();
    textures_initialize();
    /* Cards are at most 256 a side and 8 times that. Pictures can be added while playing, so
     * there is always room for the largest. */
    return (uint64_t)TEXTURE_MAX_SIDE * TEXTURE_MAX_SIDE;
}

int sr_mga2_card_mod_sample(
    const SrMGA2CardMod *mod, uint32_t u, uint32_t v, uint32_t *rgba) {
    if (mod && mod->text) return 0;
    if (mod && rgba && mod->blank) {
        *rgba = 0;
        return 1;
    }
    if (mod && rgba && mod->icon) return icon_pixel(mod->icon, u, v, 1u, rgba);
    if (!mod || !rgba || !mod->native || u >= mod->width || v >= mod->height) return 0;
    *rgba = mod->native[v * mod->width + u];
    return 1;
}

int sr_mga2_card_mod_mip_dimensions(
    uint32_t width, uint32_t height, uint32_t scale, uint32_t level,
    uint32_t *output_width, uint32_t *output_height) {
    if (!width || width > 512u || !height || height > 512u || !scale ||
        scale > MGA2_CARD_MAX_SCALE || level >= 16u ||
        !output_width || !output_height) return 0;
    *output_width = (width * scale) >> level;
    *output_height = (height * scale) >> level;
    if (!*output_width) *output_width = 1u;
    if (!*output_height) *output_height = 1u;
    return 1;
}

int sr_mga2_card_mod_compose(
    const SrMGA2CardMod *mod, const uint32_t *original, uint32_t width,
    uint32_t height, uint32_t scale, uint32_t level, uint32_t output_width,
    uint32_t output_height, uint32_t *destination) {
    if (!mod || !original || !destination || !width || !height ||
        width > 512u || height > 512u || !scale ||
        scale > MGA2_CARD_MAX_SCALE || level >= 16u ||
        !output_width || output_width > width * scale ||
        !output_height || output_height > height * scale ||
        (original == destination &&
         (output_width != width || output_height != height))) return 0;
    if (mod->blank) {
        memset(destination, 0, (size_t)output_width * output_height * sizeof(*destination));
        return 1;
    }
    if (mod->icon)
        return icon_compose(mod->icon, original, width, height, scale, level,
                            output_width, output_height, destination);
    if (mod->text && !level && output_width == width * scale && output_height == height * scale &&
        mga2_text_enlarge(mod->text, mod->edge, original, width, height,
                          mod->part, scale, destination)) return 1;
    for (uint32_t y = 0; y < output_height; y++) {
        uint32_t source_y = (uint32_t)((uint64_t)y * height / output_height);
        for (uint32_t x = 0; x < output_width; x++) {
            uint32_t source_x = (uint32_t)((uint64_t)x * width / output_width);
            destination[(size_t)y * output_width + x] =
                original[(size_t)source_y * width + source_x];
        }
    }
    if (mod->text) return 1;
    uint32_t divisor = 1u << level;
    uint32_t art_width = (mod->width * scale + divisor - 1u) / divisor;
    uint32_t art_height = (mod->height * scale + divisor - 1u) / divisor;
    if (!level && (art_width > output_width || art_height > output_height))
        return 0;
    if (art_width > output_width) art_width = output_width;
    if (art_height > output_height) art_height = output_height;
    uint32_t source_width = mod->width * mod->scale;
    uint32_t source_height = mod->height * mod->scale;
    for (uint32_t y = 0; y < art_height; y++) {
        uint32_t source_y = (uint32_t)((uint64_t)y * source_height / art_height);
        for (uint32_t x = 0; x < art_width; x++) {
            uint32_t source_x = (uint32_t)((uint64_t)x * source_width / art_width);
            destination[(size_t)y * output_width + x] =
                mod->pixels[(size_t)source_y * source_width + source_x];
        }
    }
    return 1;
}

int sr_mga2_card_mods_reload(void) {
    for (Retired *retired = s_retired; retired; retired = retired->next)
        free_pixels(retired->mods, retired->count);
    release_mods();
    textures_release();
    s_initialized = 0;
    initialize();
    textures_initialize();
    return (int)(s_mod_count + s_file_count);
}

int sr_mga2_card_mods_count(void) {
    return (int)(s_mod_count + s_file_count);
}

void sr_mga2_card_mod_shutdown(void) {
    release_mods();
    textures_release();
    free_pixels(s_card_words, CARD_WORDS);
    s_initialized = 0;
    while (s_retired) {
        Retired *next = s_retired->next;
        free_pixels(s_retired->mods, s_retired->count);
        free(s_retired->mods);
        free(s_retired);
        s_retired = next;
    }
}
