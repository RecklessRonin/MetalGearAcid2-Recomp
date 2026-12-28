/* See film_mod.h. Windows' own Media Foundation reads the replacements, on a thread of its own. */
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include "film_mod.h"

#include <windows.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_config.h"
#include "iso.h"
#include "picture_filter.h"

#define FOLDER "disc0:/PSP_GAME/USRDIR/mpg"
#define BLOCK 2048
#define WIDTH MGA2_FILM_WIDTH
#define HEIGHT MGA2_FILM_HEIGHT
#define BUFFERS 4                 /* the game shows films from three buffers in turn */
#define PICTURES 8                /* those on show and those decoded ahead */
#define AHEAD 4
#define LATE 80000                /* 8 ms, in Media Foundation's units of 100 ns */

typedef HRESULT (STDAPICALLTYPE *OpenReader)(LPCWSTR, IMFAttributes *, IMFSourceReader **);

typedef struct { uint32_t *pixels; int width, height, users; LONGLONG at; } Picture;

static struct { uint64_t key; char name[64]; } s_names[256];
static int s_name_count = -1;
static char s_folder[MAX_PATH];

static CRITICAL_SECTION s_lock;
static CONDITION_VARIABLE s_wake, s_ready;
static HANDLE s_thread;
static Picture s_pictures[PICTURES];
static Picture *s_queue[AHEAD];
static int s_queued;
static struct { const void *pixels; Picture *picture; } s_shown[BUFFERS];
static unsigned s_film;           /* changes with every film; 0 is none */
static int s_open;                /* the current film has a replacement that can still give pictures */
static int s_started;             /* and has given one */
static LONGLONG s_wanted;
static char s_path[MAX_PATH];
static uint32_t s_scale;

uint64_t mga2_film_key(const void *block, uint64_t key) {
    const uint8_t *at = block;
    if (!key) key = 14695981039346656037ull;
    for (int i = 0; i < BLOCK; i++) key = (key ^ at[i]) * 1099511628211ull;
    return key;
}

static int beside(const char *name, char *to, size_t size) {
    DWORD length = GetModuleFileNameA(NULL, to, (DWORD)size);
    char *slash = length && length < size ? strrchr(to, '\\') : NULL;
    if (!slash || (size_t)(slash - to) + strlen(name) + 2 > size) return 0;
    strcpy(slash + 1, name);
    return 1;
}

static uint32_t be32(const uint8_t *at) {
    return (uint32_t)at[0] << 24 | (uint32_t)at[1] << 16 | (uint32_t)at[2] << 8 | at[3];
}

static void read_names(void) {
    static IsoDirEntry entries[256];
    static uint8_t block[BLOCK];
    int count = 0;
    if (s_name_count >= 0) return;
    s_name_count = 0;
    if (iso_init() != 0 || iso_list(FOLDER, entries, 256, &count) != 0) return;
    for (int i = 0; i < count && i < 256; i++) {
        char *dot = strrchr(entries[i].name, '.');
        if (entries[i].is_dir || !dot || _stricmp(dot, ".pmf") ||
            dot - entries[i].name >= (int)sizeof(s_names[0].name) ||
            iso_read(entries[i].lba, 0, block, BLOCK) != BLOCK) continue;
        uint32_t start = be32(block + 8);
        uint64_t key = mga2_film_key(block, 0);
        if (iso_read(entries[i].lba, start, block, BLOCK) != BLOCK) continue;
        *dot = 0;
        s_names[s_name_count].key = mga2_film_key(block, key);
        strcpy(s_names[s_name_count++].name, entries[i].name);
    }
}

static const char *name_of(uint64_t key) {
    read_names();
    for (int i = 0; i < s_name_count; i++)
        if (s_names[i].key == key) return s_names[i].name;
    return NULL;
}

void mga2_film_test(const char *folder, uint64_t key, const char *name) {
    snprintf(s_folder, sizeof(s_folder), "%s", folder);
    if (s_name_count < 0) s_name_count = 0;
    s_names[s_name_count].key = key;
    snprintf(s_names[s_name_count++].name, sizeof(s_names[0].name), "%s", name);
}

static int find_in(const char *folder, const char *name, char *to) {
    static const char *const kinds[] = {"mp4", "m4v", "mov", "mkv", "avi", "wmv"};
    for (size_t i = 0; i < sizeof(kinds) / sizeof(*kinds); i++) {
        if (snprintf(to, MAX_PATH, "%s\\%s.%s", folder, name, kinds[i]) >= MAX_PATH) return 0;
        DWORD found = GetFileAttributesA(to);
        if (found != INVALID_FILE_ATTRIBUTES && !(found & FILE_ATTRIBUTE_DIRECTORY)) return 1;
    }
    return 0;
}

/* In mods\films itself, else in the first of its folders that has the film. */
static int find_film(const char *name, char *to) {
    char pattern[MAX_PATH], folder[MAX_PATH], best[MAX_PATH] = "", path[MAX_PATH];
    WIN32_FIND_DATAA found;
    if (!name || find_in(s_folder, name, to)) return name != NULL;
    if (snprintf(pattern, sizeof(pattern), "%s\\*", s_folder) >= MAX_PATH) return 0;
    HANDLE list = FindFirstFileA(pattern, &found);
    if (list == INVALID_HANDLE_VALUE) return 0;
    do {
        if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || found.cFileName[0] == '.' ||
            found.cFileName[0] == '_' || !_stricmp(found.cFileName, "originals")) continue;
        if (snprintf(folder, sizeof(folder), "%s\\%s", s_folder, found.cFileName) < MAX_PATH &&
            find_in(folder, name, path) && (!best[0] || _stricmp(path, best) < 0))
            strcpy(best, path);
    } while (FindNextFileA(list, &found));
    FindClose(list);
    if (!best[0]) return 0;
    strcpy(to, best);
    return 1;
}

/* ---- the thread that decodes ---- */

/* 1920x1080 is not quite the PSP's shape. Describing the pixels as slightly wide or narrow makes
 * Windows fill the picture instead of leaving black lines at two edges. */
static void fill_screen(IMFSourceReader *reader, IMFMediaType *type) {
    IMFMediaType *own = NULL;
    UINT64 size = 0, shape = (UINT64)1 << 32 | 1;
    if (FAILED(IMFSourceReader_GetNativeMediaType(
            reader, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, &own))) return;
    IMFMediaType_GetUINT64(own, &MF_MT_FRAME_SIZE, &size);
    IMFMediaType_GetUINT64(own, &MF_MT_PIXEL_ASPECT_RATIO, &shape);
    IMFMediaType_Release(own);
    UINT64 across = (size >> 32) * (shape >> 32) * HEIGHT;
    UINT64 down = (UINT32)size * (UINT64)(UINT32)shape * WIDTH;
    while (across > 0xffff || down > 0xffff) { across >>= 1; down >>= 1; }
    if (across && down)
        IMFMediaType_SetUINT64(type, &MF_MT_PIXEL_ASPECT_RATIO, across << 32 | down);
}

static IMFSourceReader *open_film(const char *path, uint32_t scale, int *width, int *height,
                                  LONG *stride) {
    static OpenReader open_reader;
    IMFAttributes *settings = NULL;
    IMFSourceReader *reader = NULL;
    IMFMediaType *type = NULL;
    wchar_t wide[MAX_PATH];
    int ok = 0;
    if (!open_reader) {               /* a Windows without it can still play the game */
        HMODULE library = LoadLibraryExA("mfreadwrite.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (library)
            open_reader = (OpenReader)(void *)GetProcAddress(library, "MFCreateSourceReaderFromURL");
    }
    if (!open_reader || !MultiByteToWideChar(CP_ACP, 0, path, -1, wide, MAX_PATH) ||
        FAILED(MFCreateAttributes(&settings, 1))) return NULL;
    IMFAttributes_SetUINT32(settings, &MF_SOURCE_READER_ENABLE_ADVANCED_VIDEO_PROCESSING, TRUE);
    if (FAILED(open_reader(wide, settings, &reader))) reader = NULL;
    IMFAttributes_Release(settings);
    if (!reader) return NULL;
    IMFSourceReader_SetStreamSelection(reader, (DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE);
    IMFSourceReader_SetStreamSelection(reader, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);
    /* first at the size it is drawn, else at its own */
    for (int own_size = 0; own_size < 2 && !ok; own_size++) {
        if (FAILED(MFCreateMediaType(&type))) break;
        IMFMediaType_SetGUID(type, &MF_MT_MAJOR_TYPE, &MFMediaType_Video);
        IMFMediaType_SetGUID(type, &MF_MT_SUBTYPE, &MFVideoFormat_RGB32);
        if (!own_size) {
            IMFMediaType_SetUINT64(type, &MF_MT_FRAME_SIZE,
                                   (UINT64)(WIDTH * scale) << 32 | HEIGHT * scale);
            fill_screen(reader, type);
        }
        ok = SUCCEEDED(IMFSourceReader_SetCurrentMediaType(
            reader, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, NULL, type));
        IMFMediaType_Release(type);
    }
    type = NULL;
    if (ok && SUCCEEDED(IMFSourceReader_GetCurrentMediaType(
                  reader, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, &type))) {
        UINT64 size = 0;
        UINT32 step = 0;
        IMFMediaType_GetUINT64(type, &MF_MT_FRAME_SIZE, &size);
        *width = (int)(size >> 32);
        *height = (int)(UINT32)size;
        *stride = SUCCEEDED(IMFMediaType_GetUINT32(type, &MF_MT_DEFAULT_STRIDE, &step))
                      ? (LONG)step : *width * 4;
        IMFMediaType_Release(type);
        if (*width > 0 && *height > 0 && *width <= 7680 && *height <= 4352) return reader;
    }
    IMFSourceReader_Release(reader);
    return NULL;
}

static int copy_picture(IMFSample *sample, int width, int height, LONG stride, uint32_t *to) {
    IMFMediaBuffer *buffer = NULL;
    BYTE *from = NULL;
    DWORD length = 0;
    size_t step = (size_t)(stride < 0 ? -stride : stride);
    int ok = 0;
    if (FAILED(IMFSample_ConvertToContiguousBuffer(sample, &buffer))) return 0;
    if (SUCCEEDED(IMFMediaBuffer_Lock(buffer, &from, NULL, &length))) {
        ok = step >= (size_t)width * 4 && length >= step * (size_t)height;
        for (int y = 0; ok && y < height; y++) {
            const uint32_t *row =
                (const uint32_t *)(from + step * (size_t)(stride < 0 ? height - 1 - y : y));
            for (int x = 0; x < width; x++) to[(size_t)y * width + x] = row[x] | 0xff000000u;
        }
        IMFMediaBuffer_Unlock(buffer);
    }
    IMFMediaBuffer_Release(buffer);
    return ok;
}

static Picture *unused_picture(void) {
    for (int i = 0; i < PICTURES; i++)
        if (!s_pictures[i].users) return &s_pictures[i];
    return NULL;
}

static DWORD WINAPI decode(LPVOID unused) {
    IMFSourceReader *reader = NULL;
    unsigned film = 0;
    int width = 0, height = 0, usable;
    LONG stride = 0;
    LONGLONG first = -1;
    (void)unused;
    usable = SUCCEEDED(CoInitializeEx(NULL, COINIT_MULTITHREADED)) &&
             SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE));
    EnterCriticalSection(&s_lock);
    for (;;) {
        Picture *picture = NULL;
        if (film != s_film) {
            char path[MAX_PATH];
            uint32_t scale = s_scale;
            film = s_film;
            strcpy(path, s_path);
            LeaveCriticalSection(&s_lock);
            if (reader) IMFSourceReader_Release(reader);
            reader = film && usable ? open_film(path, scale, &width, &height, &stride) : NULL;
            first = -1;
            if (film && !reader)
                fprintf(stderr, "films: Windows cannot play %s\n", path);
            else if (film)
                fprintf(stderr, "films: playing %s\n", path);
            EnterCriticalSection(&s_lock);
            if (film == s_film && !reader) { s_open = 0; WakeAllConditionVariable(&s_ready); }
            continue;
        }
        if (!s_open || s_queued == AHEAD || !(picture = unused_picture())) {
            SleepConditionVariableCS(&s_wake, &s_lock, INFINITE);
            continue;
        }
        picture->users = 1;
        LONGLONG wanted = s_wanted, at = 0;
        LeaveCriticalSection(&s_lock);
        DWORD flags = 0;
        IMFSample *sample = NULL;
        HRESULT result = IMFSourceReader_ReadSample(
            reader, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, NULL, &flags, &at, &sample);
        int more = SUCCEEDED(result) && !(flags & MF_SOURCE_READERF_ENDOFSTREAM), good = 0;
        if (sample) {
            if (first < 0) first = at;
            at -= first;
            /* one that is already long past is not worth copying */
            if (at + 1000000 >= wanted) {
                if (picture->width != width || picture->height != height || !picture->pixels) {
                    free(picture->pixels);
                    picture->pixels = malloc((size_t)width * height * 4);
                    picture->width = width;
                    picture->height = height;
                }
                good = picture->pixels && copy_picture(sample, width, height, stride,
                                                       picture->pixels);
                if (!good) more = 0;
            }
            IMFSample_Release(sample);
        }
        EnterCriticalSection(&s_lock);
        picture->users = 0;
        if (film != s_film) continue;
        if (good) {
            picture->at = at;
            picture->users = 1;
            s_queue[s_queued++] = picture;
        }
        if (!more) s_open = 0;
        WakeAllConditionVariable(&s_ready);
    }
}

/* ---- called by the game's film player and the renderer ---- */

static BOOL CALLBACK prepare(PINIT_ONCE once, PVOID unused, PVOID *context) {
    (void)once; (void)unused; (void)context;
    InitializeCriticalSection(&s_lock);
    InitializeConditionVariable(&s_wake);
    InitializeConditionVariable(&s_ready);
    return TRUE;
}

static void enter(void) {
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
    InitOnceExecuteOnce(&once, prepare, NULL, NULL);
    EnterCriticalSection(&s_lock);
}

static void clear_film(void) {
    while (s_queued) s_queue[--s_queued]->users--;
    for (int i = 0; i < BUFFERS; i++) {
        if (s_shown[i].picture) s_shown[i].picture->users--;
        s_shown[i].pixels = NULL;
        s_shown[i].picture = NULL;
    }
    s_open = s_started = 0;
    s_wanted = 0;
}

static DWORD s_patience = 12;       /* how long the game may be held up for a picture, in ms */
static unsigned s_seen;             /* pictures of any film the game has shown */

void mga2_film_begin(uint64_t key) {
    static unsigned films;
    char path[MAX_PATH], error[256];
    if (!s_folder[0] && !beside("mods\\films", s_folder, sizeof(s_folder))) return;
    if (GetFileAttributesA(s_folder) == INVALID_FILE_ATTRIBUTES) return;
    int found = find_film(name_of(key), path);
    enter();
    clear_film();
    s_film = 0;
    if (found) {
        if (!sr_graphics_effective_scale(&s_scale, error, sizeof(error)) || !s_scale ||
            s_scale > MGA2_FILM_SCALE_MAX) s_scale = MGA2_FILM_SCALE_MAX;
        strcpy(s_path, path);
        if (!s_thread) s_thread = CreateThread(NULL, 0, decode, NULL, 0, NULL);
        if (s_thread) {
            s_film = ++films ? films : ++films;
            s_open = 1;
        }
    }
    WakeAllConditionVariable(&s_wake);
    LeaveCriticalSection(&s_lock);
}

void mga2_film_end(void) {
    if (!s_thread) return;
    enter();
    clear_film();
    s_film = 0;
    for (int i = 0; i < PICTURES; i++) {      /* the thread may still hold one */
        if (s_pictures[i].users) continue;
        free(s_pictures[i].pixels);
        memset(&s_pictures[i], 0, sizeof(s_pictures[i]));
    }
    WakeAllConditionVariable(&s_wake);
    LeaveCriticalSection(&s_lock);
}

void mga2_film_test_patience(unsigned ms) {
    s_patience = ms;
}

unsigned mga2_film_pictures(void) {
    return s_seen;
}

void mga2_film_next(void *pixels, size_t row_bytes, unsigned index) {
    static Picture *current;
    s_seen++;
    if (!s_film) return;
    enter();
    int slot = 0;
    while (slot < BUFFERS && s_shown[slot].pixels != pixels) slot++;
    if (slot == BUFFERS) {
        for (slot = 0; slot < BUFFERS && s_shown[slot].pixels; slot++) {}
        if (slot == BUFFERS) slot = (int)(index % BUFFERS);
    }
    LONGLONG now = (LONGLONG)index * 10000000 * 1001 / 30000 + LATE;
    s_wanted = now;
    /* give the first picture time to be ready, later ones only a moment */
    ULONGLONG until = GetTickCount64() + (s_started ? s_patience : s_patience + 388u);
    for (;;) {
        while (s_queued > 1 && s_queue[1]->at <= now) {
            s_queue[0]->users--;
            memmove(s_queue, s_queue + 1, sizeof(*s_queue) * (size_t)--s_queued);
            WakeAllConditionVariable(&s_wake);
        }
        /* the one shown now may only be kept once its successor is known, or the film is over */
        if (s_queued > 1 || !s_open || (s_queued && s_queue[0]->at + 200000 > now)) break;
        ULONGLONG time = GetTickCount64();
        if (time >= until ||
            !SleepConditionVariableCS(&s_ready, &s_lock, (DWORD)(until - time))) break;
    }
    /* after its last picture, or when it falls behind, the game's film shows again */
    current = s_queued && s_queue[0]->at <= now && now - s_queue[0]->at < 2500000 ? s_queue[0]
                                                                                  : NULL;
    if (current) { current->users++; s_started = 1; }
    if (s_shown[slot].picture) s_shown[slot].picture->users--;
    s_shown[slot].pixels = pixels;
    s_shown[slot].picture = current;
    /* the renderer only looks again at memory that changed: number the picture past its edge */
    if (row_bytes >= (WIDTH + 1) * 4) memcpy((uint8_t *)pixels + WIDTH * 4, &index, 4);
    WakeAllConditionVariable(&s_wake);
    LeaveCriticalSection(&s_lock);
}

static void draw_scaled(const Picture *from, uint32_t scale, uint8_t *to, size_t to_pitch) {
    static uint32_t row[WIDTH * MGA2_FILM_SCALE_MAX];
    const int width = (int)(WIDTH * scale), height = (int)(HEIGHT * scale);
    for (int y = 0; y < height; y++) {
        const uint32_t *source =
            from->pixels + (size_t)((2 * y + 1) * from->height / (2 * height)) * from->width;
        for (int x = 0; x < width; x++) row[x] = source[(2 * x + 1) * from->width / (2 * width)];
        memcpy(to + (size_t)y * to_pitch, row, (size_t)width * 4);
    }
}

int mga2_film_draw(const void *pixels, uint32_t scale, uint8_t *to, size_t to_pitch) {
    int drawn = 0;
    if (!s_film || !pixels || !scale || scale > MGA2_FILM_SCALE_MAX) return 0;
    enter();
    for (int i = 0; i < BUFFERS && !drawn; i++) {
        const Picture *picture = s_shown[i].picture;
        if (s_shown[i].pixels != pixels || !picture) continue;
        if (picture->width == (int)(WIDTH * scale) && picture->height == (int)(HEIGHT * scale)) {
            for (int y = 0; y < picture->height; y++)
                memcpy(to + (size_t)y * to_pitch, picture->pixels + (size_t)y * picture->width,
                       (size_t)picture->width * 4);
        } else {
            draw_scaled(picture, scale, to, to_pitch);
        }
        drawn = 1;
    }
    LeaveCriticalSection(&s_lock);
    return drawn;
}

/* ---- saving the game's own ---- */

/* The film's H.264 stream, taken out of the PSP's container. */
static uint8_t *video_of(const uint8_t *film, uint32_t size, uint32_t *length) {
    uint8_t *video = size >= BLOCK ? malloc(size) : NULL;
    uint32_t at = size >= BLOCK ? be32(film + 8) : 0;
    *length = 0;
    while (video && at < size && size - at >= 14) {
        const uint8_t *here = film + at;
        uint32_t left = size - at;
        if (here[0] || here[1] || here[2] != 1) { at++; continue; }
        if (here[3] == 0xba) { at += 14 + (here[13] & 7); continue; }
        if (here[3] < 0xbb) { at += 4; continue; }
        uint32_t whole = 6 + ((uint32_t)here[4] << 8 | here[5]), start = 9 + here[8];
        if (whole > left) break;
        if (here[3] >= 0xe0 && here[3] <= 0xef && start <= whole) {
            memcpy(video + *length, here + start, whole - start);
            *length += whole - start;
        }
        at += whole;
    }
    return video;
}

/* Bytes that grow as they are written, for the boxes that make up an .mp4 file. */
typedef struct { uint8_t *at; size_t used, size; int failed; } Bytes;

static void put(Bytes *to, const void *from, size_t length) {
    if (to->used + length > to->size) {
        size_t size = (to->used + length) * 2 + 1024;
        uint8_t *grown = realloc(to->at, size);
        if (!grown) { to->failed = 1; return; }
        to->at = grown;
        to->size = size;
    }
    memcpy(to->at + to->used, from, length);
    to->used += length;
}

static void put32(Bytes *to, uint32_t value) {
    uint8_t bytes[4] = {(uint8_t)(value >> 24), (uint8_t)(value >> 16), (uint8_t)(value >> 8),
                        (uint8_t)value};
    put(to, bytes, 4);
}

static void put16(Bytes *to, uint32_t value) {
    uint8_t bytes[2] = {(uint8_t)(value >> 8), (uint8_t)value};
    put(to, bytes, 2);
}

static void zeros(Bytes *to, int count) {
    while (count--) put(to, "", 1);
}

static size_t box(Bytes *to, const char *name) {
    size_t start = to->used;
    put32(to, 0);
    put(to, name, 4);
    return start;
}

static void close_box(Bytes *to, size_t start) {
    uint32_t length = (uint32_t)(to->used - start);
    if (to->failed) return;
    for (int i = 0; i < 4; i++) to->at[start + i] = (uint8_t)(length >> (24 - 8 * i));
}

static void matrix(Bytes *to) {
    static const uint32_t same[9] = {0x10000, 0, 0, 0, 0x10000, 0, 0, 0, 0x40000000};
    for (int i = 0; i < 9; i++) put32(to, same[i]);
}

typedef struct { uint32_t at, length; } Part;   /* of the stream, without its start code */

static int next_part(const uint8_t *video, uint32_t length, uint32_t *at, Part *part) {
    uint32_t i = *at;
    while (i + 3 < length && (video[i] || video[i + 1] || video[i + 2] != 1)) i++;
    if (i + 3 >= length) return 0;
    part->at = i += 3;
    while (i + 2 < length && (video[i] || video[i + 1] || video[i + 2] > 1)) i++;
    if (i + 2 >= length) i = length;
    *at = i;
    while (i > part->at && !video[i - 1]) i--;
    part->length = i - part->at;
    return 1;
}

/* An .mp4 with one track. The settings of the PSP's films change as they play, so they stay
 * between the pictures; Windows' own writer keeps only the first. */
static int write_film(const char *path, const uint8_t *video, uint32_t length) {
    Bytes data = {0}, sizes = {0}, keys = {0}, head = {0};
    Part part, sequence = {0}, picture = {0};
    uint32_t at = 0, count = 0, key_count = 0;
    size_t start = 0;
    int key = 0;
    while (next_part(video, length, &at, &part)) {
        int kind = part.length ? video[part.at] & 31 : 0;
        if (kind == 9) {
            if (data.used > start) {
                put32(&sizes, (uint32_t)(data.used - start));
                count++;
                if (key) { put32(&keys, count); key_count++; }
            }
            start = data.used;
            key = 0;
            continue;
        }
        if (kind == 7 && !sequence.length) sequence = part;
        if (kind == 8 && !picture.length) picture = part;
        if (kind == 5) key = 1;
        put32(&data, part.length);
        put(&data, video + part.at, part.length);
    }
    if (data.used > start) {
        put32(&sizes, (uint32_t)(data.used - start));
        count++;
        if (key) { put32(&keys, count); key_count++; }
    }
    int ok = count && sequence.length > 3 && picture.length;
    if (ok) {
        const uint32_t time = count * 1001;
        size_t moov, trak, mdia, minf, dinf, stbl, stsd, avc1, one;
        one = box(&head, "ftyp");
        put(&head, "isom\0\0\2\0isomiso2avc1mp41", 24);
        close_box(&head, one);
        moov = box(&head, "moov");
        one = box(&head, "mvhd");
        zeros(&head, 12); put32(&head, 30000); put32(&head, time);
        put32(&head, 0x10000); put16(&head, 0x100); zeros(&head, 10);
        matrix(&head); zeros(&head, 24); put32(&head, 2);
        close_box(&head, one);
        trak = box(&head, "trak");
        one = box(&head, "tkhd");
        put32(&head, 3); zeros(&head, 8); put32(&head, 1); zeros(&head, 4); put32(&head, time);
        zeros(&head, 16); matrix(&head);
        put32(&head, WIDTH << 16); put32(&head, HEIGHT << 16);
        close_box(&head, one);
        mdia = box(&head, "mdia");
        one = box(&head, "mdhd");
        zeros(&head, 12); put32(&head, 30000); put32(&head, time); put16(&head, 0x55c4);
        zeros(&head, 2);
        close_box(&head, one);
        one = box(&head, "hdlr");
        zeros(&head, 8); put(&head, "vide", 4); zeros(&head, 12); put(&head, "Video", 6);
        close_box(&head, one);
        minf = box(&head, "minf");
        one = box(&head, "vmhd");
        put32(&head, 1); zeros(&head, 8);
        close_box(&head, one);
        dinf = box(&head, "dinf");
        one = box(&head, "dref");
        zeros(&head, 4); put32(&head, 1); put32(&head, 12); put(&head, "url ", 4); put32(&head, 1);
        close_box(&head, one);
        close_box(&head, dinf);
        stbl = box(&head, "stbl");
        stsd = box(&head, "stsd");
        zeros(&head, 4); put32(&head, 1);
        avc1 = box(&head, "avc1");
        zeros(&head, 6); put16(&head, 1); zeros(&head, 16); put16(&head, WIDTH);
        put16(&head, HEIGHT); put32(&head, 0x480000); put32(&head, 0x480000); zeros(&head, 4);
        put16(&head, 1); zeros(&head, 32); put16(&head, 24); put16(&head, 0xffff);
        one = box(&head, "avcC");
        put(&head, "\1", 1); put(&head, video + sequence.at + 1, 3); put(&head, "\xff\xe1", 2);
        put16(&head, sequence.length); put(&head, video + sequence.at, sequence.length);
        put(&head, "\1", 1); put16(&head, picture.length);
        put(&head, video + picture.at, picture.length);
        close_box(&head, one);
        close_box(&head, avc1);
        close_box(&head, stsd);
        one = box(&head, "stts");
        zeros(&head, 4); put32(&head, 1); put32(&head, count); put32(&head, 1001);
        close_box(&head, one);
        one = box(&head, "stss");
        zeros(&head, 4); put32(&head, key_count); put(&head, keys.at, keys.used);
        close_box(&head, one);
        one = box(&head, "stsc");
        zeros(&head, 4); put32(&head, 1); put32(&head, 1); put32(&head, count); put32(&head, 1);
        close_box(&head, one);
        one = box(&head, "stsz");
        zeros(&head, 8); put32(&head, count); put(&head, sizes.at, sizes.used);
        close_box(&head, one);
        one = box(&head, "stco");
        /* the pictures follow this box, once the ones around it are closed */
        zeros(&head, 4); put32(&head, 1); put32(&head, (uint32_t)head.used + 4 + 8);
        close_box(&head, one);
        close_box(&head, stbl);
        close_box(&head, minf);
        close_box(&head, mdia);
        close_box(&head, trak);
        close_box(&head, moov);
        put32(&head, (uint32_t)data.used + 8);
        put(&head, "mdat", 4);
        ok = !head.failed && !data.failed && !sizes.failed && !keys.failed;
    }
    FILE *file = ok ? fopen(path, "wb") : NULL;
    ok = file && fwrite(head.at, 1, head.used, file) == head.used &&
         fwrite(data.at, 1, data.used, file) == data.used;
    if (file && fclose(file)) ok = 0;
    free(data.at); free(sizes.at); free(keys.at); free(head.at);
    return ok;
}

static int export_film(const IsoDirEntry *entry, const char *folder) {
    char path[MAX_PATH], part[MAX_PATH];
    const char *dot = strrchr(entry->name, '.');
    uint32_t length = 0;
    if (!dot || _stricmp(dot, ".pmf")) return 1;
    int stem = (int)(dot - entry->name);
    if (snprintf(path, sizeof(path), "%s\\%.*s.mp4", folder, stem, entry->name) >= MAX_PATH ||
        snprintf(part, sizeof(part), "%s\\%.*s.part", folder, stem, entry->name) >= MAX_PATH)
        return 0;
    if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) return 1;
    uint8_t *film = malloc(entry->size), *video = NULL;
    int ok = film && iso_read(entry->lba, 0, film, entry->size) == (int)entry->size &&
             (video = video_of(film, entry->size, &length)) != NULL &&
             write_film(part, video, length) && MoveFileExA(part, path, 0);
    if (!ok) {
        fprintf(stderr, "films: cannot save %s\n", entry->name);
        DeleteFileA(part);
    }
    free(video);
    free(film);
    return ok;
}

static void write_help(const char *folder) {
    char path[MAX_PATH];
    if (snprintf(path, sizeof(path), "%s\\READ ME.txt", folder) >= MAX_PATH) return;
    FILE *stream = fopen(path, "w");
    if (!stream) return;
    fputs("These are the game's own films, from your disc, without sound. The game does not read\n"
          "this folder.\n"
          "\n"
          "To replace one, put a better version with the same name in mods\\films, for example\n"
          "mods\\films\\opening.mp4. It must run for the same time: the sound stays the game's.\n"
          "H.264 in an .mp4 of 1920x1088 or 1920x1080 is a good choice.\n"
          "Share only films you made, not these.\n", stream);
    fclose(stream);
}

int mga2_film_export(const char *folder) {
    static IsoDirEntry entries[256];
    char own[MAX_PATH];
    int count = 0, done = 0, failed = 0;
    if (iso_init() != 0 || iso_list(FOLDER, entries, 256, &count) != 0 || count < 1) {
        fprintf(stderr, "films: the game's disc image was not found; set PSP_ISO\n");
        return 2;
    }
    if (!folder || !folder[0]) {
        if (!beside("mods", own, sizeof(own))) return 2;
        CreateDirectoryA(own, NULL);
        if (!beside("mods\\films", own, sizeof(own))) return 2;
        CreateDirectoryA(own, NULL);
        if (!beside("mods\\films\\originals", own, sizeof(own))) return 2;
        folder = own;
    }
    if (!CreateDirectoryA(folder, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
        fprintf(stderr, "films: cannot create %s\n", folder);
        return 2;
    }
    write_help(folder);
    for (int i = 0; i < count && i < 256; i++) {
        if (entries[i].is_dir) continue;
        if (export_film(&entries[i], folder)) done++;
        else failed++;
    }
    printf("%d films saved in %s\n", done, folder);
    if (failed) printf("%d could not be saved\n", failed);
    return failed ? 1 : 0;
}
