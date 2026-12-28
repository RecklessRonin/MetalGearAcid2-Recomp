/* The start of mga2.exe in the build for players: loads the game library, or says plainly what
 * is missing. Finding the disc and the saves is left to easy_start.c. */
#include "game_library.h"

#include <windows.h>
#include <shellapi.h>
#include <stdio.h>

int mga2_driver_main(int argc, char **argv);

/* Not built yet, and the install assistant is beside us, as after the MSI: that comes first. */
static int start_assistant(void) {
    wchar_t path[MAX_PATH * 4];
    DWORD length = GetModuleFileNameW(NULL, path, ARRAYSIZE(path));
    wchar_t *slash = length && length < ARRAYSIZE(path) ? wcsrchr(path, L'\\') : NULL;
    if (!slash || slash - path + 40 >= (int)ARRAYSIZE(path)) return 0;
    wcscpy(slash + 1, L"Install Metal Gear Acid 2.exe");
    return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES &&
           (INT_PTR)ShellExecuteW(NULL, NULL, path, NULL, NULL, SW_SHOWNORMAL) > 32;
}

int main(int argc, char **argv) {
    char error[256];
    wchar_t folder[MAX_PATH * 4];
    /* Started from Explorer there is nowhere for messages to go: keep them beside the game. */
    if (!GetStdHandle(STD_ERROR_HANDLE)) {
        DWORD length = GetModuleFileNameW(NULL, folder, ARRAYSIZE(folder) - 8);
        wchar_t *slash = length && length < ARRAYSIZE(folder) - 8 ? wcsrchr(folder, L'\\') : NULL;
        if (slash) {
            wcscpy(slash + 1, L"log.txt");
            if (_wfreopen(folder, L"w", stderr)) setvbuf(stderr, NULL, _IONBF, 0);
        }
    }
    if (!mga2_game_library_load(error, sizeof(error))) {
        fprintf(stderr, "%s\n", error);
        if ((argc < 2 || argv[1][0] == '-') && !start_assistant())
            MessageBoxA(NULL, error, "Metal Gear Acid 2", MB_OK | MB_ICONERROR);
        return 2;
    }
    return mga2_driver_main(argc, argv);
}
