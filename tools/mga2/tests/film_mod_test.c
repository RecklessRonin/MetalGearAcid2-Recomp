/* Replacement films: right picture for the time, fallback, folders, and saving the originals.
 * The films are made here with Windows' own encoder: picture n is evenly grey(n). */
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include "film_mod.h"

#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_config.h"
#include "iso.h"

static int s_failed;
static uint32_t s_scale = 2;

static void check(const char *what, long long got, long long want) {
    if (got == want) return;
    printf("FAIL %s: got %lld, want %lld\n", what, got, want);
    s_failed = 1;
}

int sr_graphics_effective_scale(uint32_t *scale, char *error, size_t size) {
    (void)error; (void)size;
    *scale = s_scale;
    return 1;
}

/* a disc with one film */
static uint8_t s_disc[8192];
static uint32_t s_disc_size;
int iso_init(void) { return 0; }
int iso_list(const char *path, IsoDirEntry *entries, int capacity, int *count) {
    (void)capacity;
    check("film folder", strcmp(path, "disc0:/PSP_GAME/USRDIR/mpg"), 0);
    memset(entries, 0, sizeof(*entries) * 2);
    strcpy(entries[0].name, "test.pmf");
    entries[0].size = s_disc_size;
    strcpy(entries[1].name, "notes.txt");
    *count = 2;
    return 0;
}
int iso_read(uint32_t lba, uint32_t offset, void *to, uint32_t bytes) {
    (void)lba;
    if (offset + bytes > sizeof(s_disc)) return 0;
    memcpy(to, s_disc + offset, bytes);
    return (int)bytes;
}

static int grey(int n) { return 40 + n % 8 * 25; }

static int make_film(const char *path, int width, int height, int rate, int base, int count) {
    HMODULE library = LoadLibraryA("mfreadwrite.dll");
    HRESULT (STDAPICALLTYPE *open)(LPCWSTR, IMFByteStream *, IMFAttributes *, IMFSinkWriter **) =
        library ? (void *)GetProcAddress(library, "MFCreateSinkWriterFromURL") : NULL;
    IMFSinkWriter *writer = NULL;
    IMFMediaType *to = NULL, *from = NULL;
    wchar_t wide[MAX_PATH];
    DWORD stream = 0, size = (DWORD)(width * height * 3 / 2);
    MultiByteToWideChar(CP_ACP, 0, path, -1, wide, MAX_PATH);
    if (!open || FAILED(open(wide, NULL, NULL, &writer))) return 0;
    MFCreateMediaType(&to);
    MFCreateMediaType(&from);
    IMFMediaType *types[2] = {to, from};
    for (int i = 0; i < 2; i++) {
        IMFMediaType_SetGUID(types[i], &MF_MT_MAJOR_TYPE, &MFMediaType_Video);
        IMFMediaType_SetGUID(types[i], &MF_MT_SUBTYPE, i ? &MFVideoFormat_NV12 : &MFVideoFormat_H264);
        IMFMediaType_SetUINT64(types[i], &MF_MT_FRAME_SIZE, (UINT64)width << 32 | height);
        IMFMediaType_SetUINT64(types[i], &MF_MT_FRAME_RATE, (UINT64)rate << 32 | base);
        IMFMediaType_SetUINT64(types[i], &MF_MT_PIXEL_ASPECT_RATIO, (UINT64)1 << 32 | 1);
        IMFMediaType_SetUINT32(types[i], &MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    }
    IMFMediaType_SetUINT32(to, &MF_MT_AVG_BITRATE, 4000000);
    int ok = SUCCEEDED(IMFSinkWriter_AddStream(writer, to, &stream)) &&
             SUCCEEDED(IMFSinkWriter_SetInputMediaType(writer, stream, from, NULL)) &&
             SUCCEEDED(IMFSinkWriter_BeginWriting(writer));
    for (int n = 0; ok && n < count; n++) {
        IMFSample *sample;
        IMFMediaBuffer *buffer;
        BYTE *bytes;
        MFCreateSample(&sample);
        MFCreateMemoryBuffer(size, &buffer);
        IMFMediaBuffer_Lock(buffer, &bytes, NULL, NULL);
        memset(bytes, 16 + grey(n) * 219 / 255, (size_t)width * height);
        memset(bytes + width * height, 128, size - (size_t)width * height);
        IMFMediaBuffer_Unlock(buffer);
        IMFMediaBuffer_SetCurrentLength(buffer, size);
        IMFSample_AddBuffer(sample, buffer);
        IMFSample_SetSampleTime(sample, (LONGLONG)n * 10000000 * base / rate);
        IMFSample_SetSampleDuration(sample, (LONGLONG)10000000 * base / rate);
        ok = SUCCEEDED(IMFSinkWriter_WriteSample(writer, stream, sample));
        IMFMediaBuffer_Release(buffer);
        IMFSample_Release(sample);
    }
    ok = ok && SUCCEEDED(IMFSinkWriter_Finalize(writer));
    IMFSinkWriter_Release(writer);
    IMFMediaType_Release(to);
    IMFMediaType_Release(from);
    return ok;
}

#define PITCH (512 * 4)
static uint8_t s_buffers[3][PITCH * 272];

/* What is drawn for the game's picture n: its grey, or -1 for the game's own. */
static int shown(int n, uint32_t scale) {
    static uint32_t out[480 * 4 * 272 * 4];
    void *buffer = s_buffers[n % 3];
    mga2_film_next(buffer, PITCH, (unsigned)n);
    if (!mga2_film_draw(buffer, scale, (uint8_t *)out, 480 * 4 * scale)) return -1;
    uint32_t a = out[0], b = out[480 * scale * 272 * scale - 1];
    if (a >> 24 != 255 || abs((int)(a & 255) - (int)(b & 255)) > 6) return -2;
    return (int)(a >> 8 & 255);
}

#define PATIENCE 5000               /* what is shown must not depend on how busy the PC is */

static void play(const char *what, uint32_t scale, int from, int to, int step, int film_rate) {
    for (int n = from; n < to; n += step) {
        int wrong, got = shown(n, scale), want = grey(n * film_rate / 30);
        wrong = got < 0 || abs(got - want) > 9;
        if (wrong) {
            printf("FAIL %s, picture %d: got %d, want %d\n", what, n, got, want);
            s_failed = 1;
            return;
        }
        Sleep((DWORD)step * 8);           /* four times as fast as it should */
    }
}

static void write_disc(void) {
    /* header, pack header, two video packets with three pictures cut between them */
    static const uint8_t stream[] = {
        0,0,0,1,9,0x10, 0,0,0,1,0x67,0x4d,0x40,0x15,0xb6, 0,0,0,1,0x68,0xee,0x38, 0,0,1,0x65,1,2,3,
        0,0,0,1,9,0x30, 0,0,0,1,0x68,0xee,0x07, 0,0,1,0x41,4,5,
        0,0,0,1,9,0x30, 0,0,1,0x41,6,7,8,9};
    uint8_t *at = s_disc + 2048;
    size_t half = 31;
    memcpy(s_disc, "PSMF0014", 8);
    s_disc[10] = 8;
    memcpy(at, "\0\0\1\xba", 4);
    at += 14;
    for (int i = 0; i < 2; i++) {
        size_t length = i ? sizeof(stream) - half : half;
        memcpy(at, "\0\0\1\xe0", 4);
        at[4] = 0;
        at[5] = (uint8_t)(length + 3);
        at[6] = 0x80;
        memcpy(at + 9, stream + (i ? half : 0), length);
        at += 9 + length;
    }
    s_disc_size = (uint32_t)(at - s_disc);
}

static void test_export(const char *folder) {
    static const uint8_t pictures[] = {
        0,0,0,5,0x67,0x4d,0x40,0x15,0xb6, 0,0,0,3,0x68,0xee,0x38, 0,0,0,4,0x65,1,2,3,
        0,0,0,3,0x68,0xee,0x07, 0,0,0,3,0x41,4,5, 0,0,0,5,0x41,6,7,8,9};
    static uint8_t file[4096];
    char path[MAX_PATH];
    check("export", mga2_film_export(folder), 0);
    snprintf(path, sizeof(path), "%s\\test.mp4", folder);
    FILE *stream = fopen(path, "rb");
    size_t size = stream ? fread(file, 1, sizeof(file), stream) : 0;
    if (stream) fclose(stream);
    check("file size", size > sizeof(pictures) + 400, 1);
    if (size <= sizeof(pictures) + 400) return;
    size_t data = size - sizeof(pictures);
    check("pictures kept whole", memcmp(file + data, pictures, sizeof(pictures)), 0);
    check("mdat", memcmp(file + data - 4, "mdat", 4), 0);
    for (size_t i = 0; i + 20 < data; i++) {
        if (!memcmp(file + i, "stco", 4))
            check("where they start", file[i + 14] << 8 | file[i + 15], (long long)data);
        if (!memcmp(file + i, "stsz", 4)) {
            check("count", file[i + 15], 3);
            check("first", file[i + 19], 24);
            check("second", file[i + 23], 14);
            check("third", file[i + 27], 9);
        }
    }
    snprintf(path, sizeof(path), "%s\\test.part", folder);
    check("nothing left over", GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES, 1);
    check("again", mga2_film_export(folder), 0);
}

int main(void) {
    char root[MAX_PATH], pack[MAX_PATH], path[MAX_PATH];
    GetTempPathA(MAX_PATH, root);
    snprintf(root + strlen(root), 40, "mga2-films-%lu", GetCurrentProcessId());
    CreateDirectoryA(root, NULL);
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    MFStartup(MF_VERSION, MFSTARTUP_LITE);

    mga2_film_test_patience(PATIENCE);
    mga2_film_test(root, 1, "same");
    mga2_film_test(root, 2, "sixty");
    mga2_film_test(root, 3, "broken");
    mga2_film_test(root, 4, "packed");
    mga2_film_test(root, 5, "off");
    mga2_film_test(root, 6, "missing");
#define FILM(name) (snprintf(path, sizeof(path), "%s\\%s", root, name), path)
    check("make a film", make_film(FILM("same.mp4"), 1920, 1080, 30000, 1001, 60), 1);
    check("make a 60 fps film", make_film(FILM("sixty.mp4"), 640, 360, 60000, 1001, 120), 1);
    FILE *stream = fopen(FILM("broken.mp4"), "wb");
    fputs("not a film", stream);
    fclose(stream);
    snprintf(pack, sizeof(pack), "%s\\My pack", root);
    CreateDirectoryA(pack, NULL);
    CreateDirectoryA(FILM("_Off"), NULL);
    snprintf(pack, sizeof(pack), "%s\\sixty.mp4", root);
    check("copy", CopyFileA(pack, FILM("My pack\\packed.mp4"), FALSE) &&
                  CopyFileA(pack, FILM("_Off\\off.mp4"), FALSE), 1);

    check("no film yet", shown(0, 2), -1);
    mga2_film_begin(1);
    play("in step", 2, 0, 50, 1, 30);
    uint32_t number;
    memcpy(&number, s_buffers[49 % 3] + 480 * 4, 4);
    check("the renderer sees a change", number, 49);
    play("picture kept at another size", 3, 50, 58, 1, 30);
    check("after its end the game's own", shown(75, 2), -1);
    mga2_film_begin(1);
    play("again, dropping pictures", 2, 0, 58, 5, 30);
    mga2_film_begin(1);
    play("before falling behind", 2, 0, 5, 1, 30);
    mga2_film_test_patience(0);         /* a PC that is too slow: any earlier picture, or none */
    for (int n = 5; n < 40; n += 5) shown(n, 2);
    mga2_film_test_patience(PATIENCE);
    play("catches up again", 2, 40, 58, 1, 30);
    mga2_film_begin(2);
    play("60 pictures a second", 2, 0, 55, 1, 60);
    mga2_film_begin(3);
    check("broken", shown(0, 2), -1);
    mga2_film_begin(4);
    play("in a pack's folder", 2, 0, 20, 1, 60);
    mga2_film_begin(5);
    check("switched off", shown(0, 2), -1);
    mga2_film_begin(6);
    check("missing", shown(0, 2), -1);
    s_scale = 1;
    mga2_film_begin(1);
    play("at the game's size", 1, 0, 20, 1, 30);
    mga2_film_end();
    check("over", mga2_film_draw(s_buffers[0], 1, s_buffers[1], PITCH), 0);

    write_disc();
    test_export(FILM("originals"));

    const char *const files[] = {"same.mp4", "sixty.mp4", "broken.mp4", "My pack\\packed.mp4",
                                 "_Off\\off.mp4", "originals\\test.mp4", "originals\\READ ME.txt"};
    for (size_t i = 0; i < sizeof(files) / sizeof(*files); i++) DeleteFileA(FILM(files[i]));
    RemoveDirectoryA(FILM("My pack"));
    RemoveDirectoryA(FILM("_Off"));
    RemoveDirectoryA(FILM("originals"));
    check("cleaned up", RemoveDirectoryA(root) != 0, 1);
    if (!s_failed) printf("films ok\n");
    return s_failed;
}
