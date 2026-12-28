/* Finding the disc image beside the program. */
#include "easy_start.h"

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

static void check(const char *what, int ok) {
    if (ok) return;
    fprintf(stderr, "FAIL: %s\n", what);
    failures++;
}

static char s_folder[MAX_PATH];

static const char *in(const char *name) {
    static char path[4][MAX_PATH];
    static int next;
    char *to = path[next++ & 3];
    snprintf(to, MAX_PATH, "%s\\%s", s_folder, name);
    return to;
}

static void write_file(const char *name, const char *text) {
    FILE *file = fopen(in(name), "wb");
    if (!file) exit(2);
    fputs(text, file);
    fclose(file);
}

int main(void) {
    char temp[MAX_PATH - 40], path[MAX_PATH], line[MAX_PATH + 2];
    if (!GetTempPathA(sizeof(temp), temp)) return 2;
    snprintf(s_folder, sizeof(s_folder), "%smga2 start %lu", temp, GetCurrentProcessId());
    if (!CreateDirectoryA(s_folder, NULL)) return 2;

    check("nothing there", !mga2_easy_start_find_iso(s_folder, 5, path, sizeof(path)));
    write_file("Another game.iso", "123456");
    check("the wrong size", !mga2_easy_start_find_iso(s_folder, 5, path, sizeof(path)));
    write_file("My game (USA).ISO", "12345");
    check("the right size", mga2_easy_start_find_iso(s_folder, 5, path, sizeof(path)) &&
                                !strcmp(path, in("My game (USA).ISO")));
    write_file("iso-path.txt", "Q:\\not here\\any more.iso\r\n");
    check("a noted place that is gone", mga2_easy_start_find_iso(s_folder, 5, path, sizeof(path)) &&
                                            !strcmp(path, in("My game (USA).ISO")));
    snprintf(line, sizeof(line), "%s\r\n", in("Another game.iso"));
    write_file("iso-path.txt", line);
    check("a noted place comes first", mga2_easy_start_find_iso(s_folder, 5, path, sizeof(path)) &&
                                           !strcmp(path, in("Another game.iso")));

    _putenv_s("SR_MEMSTICK", s_folder);
    check("other arguments stay", !strcmp(mga2_easy_start("--boot"), "--boot"));
    _putenv_s("PSP_ISO", "given.iso");
    _putenv_s("SR_MEMSTICK", s_folder);
    _putenv_s("SteamDeck", "");
    check("a PC gets the setup windows", !strcmp(mga2_easy_start(NULL), "--configure"));
    _putenv_s("SteamDeck", "1");
    check("a Deck starts the game", !strcmp(mga2_easy_start(NULL), "--play"));
    check("a Deck can still be set up", !strcmp(mga2_easy_start("--configure"), "--configure"));
    check("what was given is kept", !strcmp(getenv("PSP_ISO"), "given.iso") &&
                                        !strcmp(getenv("SR_MEMSTICK"), s_folder));
    check("a folder that can be written", mga2_can_save_in(s_folder));
    check("a folder that is not there", !mga2_can_save_in(in("nowhere")));

    DeleteFileA(in("Another game.iso"));
    DeleteFileA(in("My game (USA).ISO"));
    DeleteFileA(in("iso-path.txt"));
    RemoveDirectoryA(s_folder);
    if (!failures) printf("easy start: ok\n");
    return failures != 0;
}
