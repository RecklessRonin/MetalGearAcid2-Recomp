/* See game_library.h. */
#include "game_library.h"

#include "recomp.h"

#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The C library for the game's code (runtime_exports.def). */
double mga2_c_ceil(double x) { return ceil(x); }
float mga2_c_ceilf(float x) { return ceilf(x); }
double mga2_c_floor(double x) { return floor(x); }
float mga2_c_floorf(float x) { return floorf(x); }
double mga2_c_fmod(double x, double y) { return fmod(x, y); }
float mga2_c_nearbyintf(float x) { return nearbyintf(x); }
float mga2_c_sqrtf(float x) { return sqrtf(x); }
void *mga2_c_memcpy(void *to, const void *from, size_t size) { return memcpy(to, from, size); }
void *mga2_c_memmove(void *to, const void *from, size_t size) { return memmove(to, from, size); }
void *mga2_c_memset(void *to, int value, size_t size) { return memset(to, value, size); }

static void (*s_register_all)(void);
static void (*s_register_policy)(void);
/* The game's own versions of what we replace: WRAPPED in wrap_functions.py. */
#define REPLACED(X) \
    X(0880bc88) X(088a2d00) X(088a7de0) X(088ce33c) X(088cf268) X(088dfcec) X(089b05f4)
/* A build with more in it replaces more, and calls some that it leaves as they are. */
#define EXTRA_REPLACED(X)
#define EXTRA_CALLED(X)
#define POINTER(address) static void (*s_##address)(CpuState *);
REPLACED(POINTER)
EXTRA_REPLACED(POINTER)
EXTRA_CALLED(POINTER)

/* The library finds this program by the name it was built for. Under another name Windows would
 * not find it, or would load a second copy whose variables nobody has set up. */
static int called(const wchar_t *path, const wchar_t *program, char *expected, unsigned size) {
    HMODULE library = LoadLibraryExW(path, NULL, LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    const char *base = (const char *)((UINT_PTR)library & ~(UINT_PTR)3);
    char name[MAX_PATH] = "";
    int ok = 1;
    if (!library) return 1; /* loading it for real says what is wrong */
    WideCharToMultiByte(CP_UTF8, 0, program, -1, name, sizeof(name), NULL, NULL);
    const IMAGE_NT_HEADERS64 *headers =
        (const IMAGE_NT_HEADERS64 *)(base + ((const IMAGE_DOS_HEADER *)base)->e_lfanew);
    DWORD imports =
        headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    const IMAGE_IMPORT_DESCRIPTOR *from = (const IMAGE_IMPORT_DESCRIPTOR *)(base + imports);
    for (; imports && ok && from->Name; from++) {
        const char *wanted = base + from->Name;
        size_t length = strlen(wanted);
        if (length > 4 && !_stricmp(wanted + length - 4, ".exe") && _stricmp(wanted, name)) {
            snprintf(expected, size, "%s", wanted);
            ok = 0;
        }
    }
    FreeLibrary(library);
    return ok;
}

int mga2_game_library_load(char *error, unsigned size) {
    wchar_t path[MAX_PATH * 4];
    DWORD length = GetModuleFileNameW(NULL, path, ARRAYSIZE(path));
    wchar_t *slash = length && length < ARRAYSIZE(path) ? wcsrchr(path, L'\\') : NULL;
    if (!slash || slash - path + 16 >= (int)ARRAYSIZE(path)) {
        snprintf(error, size, "The game's folder has too long a name.");
        return 0;
    }
    wchar_t program[MAX_PATH];
    char expected[MAX_PATH];
    wcsncpy(program, slash + 1, ARRAYSIZE(program) - 1);
    program[ARRAYSIZE(program) - 1] = 0;
    wcscpy(slash + 1, L"" MGA2_GAME_LIBRARY);
    if (!called(path, program, expected, sizeof(expected))) {
        snprintf(error, size, "This program has been renamed. Call it %s again to play.", expected);
        return 0;
    }
    HMODULE library = LoadLibraryExW(path, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR |
                                                     LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!library) {
        DWORD code = GetLastError();
        snprintf(error, size,
                 code == ERROR_MOD_NOT_FOUND || code == ERROR_FILE_NOT_FOUND
                     ? "The game has not been built yet: " MGA2_GAME_LIBRARY " is missing.\n"
                       "Run the install assistant to build it from your disc."
                     : "The game's code could not be loaded (error %lu).\n"
                       "Run the install assistant again to rebuild it.",
                 code);
        return 0;
    }
    const char *version = (const char *)GetProcAddress(library, "mga2_game_version");
    s_register_all = (void (*)(void))GetProcAddress(library, "sr_register_all");
    s_register_policy = (void (*)(void))GetProcAddress(library, "sr_mga2_register_module_policy");
    int all = 1;
#define FIND(address, name) \
    s_##address = (void (*)(CpuState *))GetProcAddress(library, name); \
    all &= s_##address != NULL;
#define FIND_GAMES(address) FIND(address, "f_" #address "_game")
#define FIND_CALLED(address) FIND(address, "f_" #address)
    REPLACED(FIND_GAMES)
    EXTRA_REPLACED(FIND_GAMES)
    EXTRA_CALLED(FIND_CALLED)
    if (!version || strcmp(version, MGA2_GAME_VERSION) != 0 || !s_register_all ||
        !s_register_policy || !all) {
        s_register_all = s_register_policy = NULL;
        FreeLibrary(library);
        snprintf(error, size, "The game was built for another version of this program.\n"
                              "Run the install assistant again to rebuild it.");
        return 0;
    }
    return 1;
}

static void need(void (*function)(void)) {
    char error[256];
    if (!function && !mga2_game_library_load(error, sizeof(error))) {
        fprintf(stderr, "%s\n", error);
        exit(2);
    }
}

void sr_register_all(void) {
    need(s_register_all);
    s_register_all();
}

/* Only the game's own code gets here, so the library is loaded. */
#define CALL_GAMES(address) void f_##address##_game(CpuState *s) { s_##address(s); }
#define CALL(address) void f_##address(CpuState *s) { s_##address(s); }
REPLACED(CALL_GAMES)
EXTRA_REPLACED(CALL_GAMES)
EXTRA_CALLED(CALL)

void sr_mga2_register_module_policy(void) {
    need(s_register_policy);
    s_register_policy();
}
