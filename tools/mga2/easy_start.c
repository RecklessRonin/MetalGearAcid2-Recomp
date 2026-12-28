/* Starting without the batch file. See easy_start.h. */
#include "easy_start.h"

#include "steam_deck.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#include <errno.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef MGA2_VERSION
#define MGA2_VERSION "of a test"
#endif

#ifndef SR_EXPECTED_ISO_SIZE
#define SR_EXPECTED_ISO_SIZE 917307392
#endif

static int join(char *path, int size, const char *folder, const char *name) {
    int length = snprintf(path, (size_t)size, "%s\\%s", folder, name);
    return length > 0 && length < size;
}

static int is_file(const char *path) {
    DWORD attributes = GetFileAttributesA(path);
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

/* The place the installer noted down. It is not there any more when the folder was copied to
 * another machine, such as from a PC to a Steam Deck. */
static int noted_iso(const char *folder, char *path, int size) {
    char note[MAX_PATH];
    if (!join(note, sizeof(note), folder, "iso-path.txt")) return 0;
    FILE *file = fopen(note, "r");
    if (!file) return 0;
    int ok = fgets(path, size, file) != NULL;
    fclose(file);
    if (!ok) return 0;
    path[strcspn(path, "\r\n")] = 0;
    return path[0] && is_file(path);
}

int mga2_easy_start_find_iso(const char *folder, long long iso_size, char *path, int size) {
    char pattern[MAX_PATH];
    WIN32_FIND_DATAA found;
    int ok = 0;
    if (noted_iso(folder, path, size)) return 1;
    if (!join(pattern, sizeof(pattern), folder, "*.iso")) return 0;
    HANDLE search = FindFirstFileA(pattern, &found);
    if (search == INVALID_HANDLE_VALUE) return 0;
    do {
        long long bytes = (long long)found.nFileSizeHigh << 32 | found.nFileSizeLow;
        ok = !(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && bytes == iso_size &&
             join(path, size, folder, found.cFileName);
    } while (!ok && FindNextFileA(search, &found));
    FindClose(search);
    return ok;
}

static int missing(const char *name) {
    const char *value = getenv(name);
    return !value || !value[0];
}

/* Messages go to a file beside the program, however it was started, so that they are still there
 * after a fault. The one before is kept, as a player looks for it after starting again. A text
 * window of our own is closed, and one shared with a prompt or a batch file stays open. Messages
 * that already go to a file or another program are left alone. */
static void messages_to_file(void) {
    DWORD users[2], mode;
    if (!GetConsoleMode((HANDLE)_get_osfhandle(_fileno(stderr)), &mode)) return;
    HANDLE test = CreateFileA(MGA2_LOG_FILE, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0,
                              NULL);
    if (test == INVALID_HANDLE_VALUE) return;       /* a folder that cannot be written */
    CloseHandle(test);
    MoveFileExA(MGA2_LOG_FILE, MGA2_LOG_BEFORE, MOVEFILE_REPLACE_EXISTING);
    if (GetConsoleProcessList(users, 2) == 1)
        FreeConsole();  /* first, as it closes the files that stand in for the window's text */
    else
        fprintf(stderr, "Metal Gear Acid 2 is running. Its messages are in " MGA2_LOG_FILE ".\n");
    if (!freopen(MGA2_LOG_FILE, "w", stdout)) return;
    if (_dup2(_fileno(stdout), _fileno(stderr))) return;
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
}

int mga2_can_save_in(const char *folder) {
    char path[MAX_PATH];
    if (!join(path, sizeof(path), folder, "mga2-test.tmp")) return 0;
    HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                              FILE_FLAG_DELETE_ON_CLOSE, NULL);
    DWORD wrote = 0;
    int ok = file != INVALID_HANDLE_VALUE && WriteFile(file, "test", 4, &wrote, NULL) && wrote == 4;
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    return ok;
}

/* Better known before an hour of play than after it. */
static void warn_if_unsaved(void) {
    char text[MAX_PATH + 256];
    const char *folder = getenv("SR_MEMSTICK");
    if (folder && folder[0] && mga2_can_save_in(folder)) return;
    fprintf(stderr, "start: the save folder cannot be written\n");
    snprintf(text, sizeof(text),
             "The game cannot save here:\n%s\n\nYou can play, but nothing will be kept. Move the "
             "game's folder to a place you can write to, such as Documents, and start it again.",
             folder && folder[0] ? folder : "(no save folder)");
    MessageBoxA(NULL, text, "Metal Gear Acid 2", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND);
}

const char *mga2_easy_start(const char *argument) {
    char folder[MAX_PATH], path[MAX_PATH];
    if (argument && strcmp(argument, "--play") && strcmp(argument, "--configure")) return argument;
    DWORD length = GetModuleFileNameA(NULL, folder, sizeof(folder));
    char *end = length && length < sizeof(folder) ? strrchr(folder, '\\') : NULL;
    if (end) {
        *end = 0;
        if (missing("PSP_ISO") &&
            mga2_easy_start_find_iso(folder, SR_EXPECTED_ISO_SIZE, path, sizeof(path)))
            _putenv_s("PSP_ISO", path);
        if (missing("SR_MEMSTICK") && join(path, sizeof(path), folder, "memstick") &&
            (!_mkdir(path) || errno == EEXIST))
            _putenv_s("SR_MEMSTICK", path);
        /* --play is for launchers, which choose the folder themselves */
        if ((!argument || strcmp(argument, "--play")) && !SetCurrentDirectoryA(folder))
            fprintf(stderr, "start: cannot enter %s\n", folder);
    }
    if (missing("SR_MODULE_LOG")) _putenv_s("SR_MODULE_LOG", "1");
    messages_to_file();
    fprintf(stderr, "Metal Gear Acid 2 Recomp " MGA2_VERSION "\n");
    if (end && !missing("PSP_ISO")) warn_if_unsaved();
    if (argument) return argument;
    /* The setup windows need a mouse, and all they set is in the options menu over the game. */
    return sr_on_steam_deck() ? "--play" : "--configure";
}
