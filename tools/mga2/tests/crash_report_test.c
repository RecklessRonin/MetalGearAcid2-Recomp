/* A fault leaves one text and one dump, naming no folders. */
#include "crash_report.h"

#include <stdio.h>
#include <string.h>

static int failures;

static void check(const char *what, long long got, long long expected) {
    if (got == expected) return;
    fprintf(stderr, "FAIL: %s: got %lld, expected %lld\n", what, got, expected);
    failures++;
}

static LONG report(EXCEPTION_POINTERS *exception) {
    mga2_crash_report_write(exception);
    return EXCEPTION_EXECUTE_HANDLER;
}

__declspec(noinline) static void write_badly(void) {
    *(volatile int *)16 = 1;
}

static void fault(void) {
    __try {
        write_badly();
    } __except (report(GetExceptionInformation())) {
    }
}

int main(void) {
    char temporary[MAX_PATH], folder[MAX_PATH], pattern[MAX_PATH + 8], path[2 * MAX_PATH];
    char text[4096] = "";
    int texts = 0, dumps = 0;
    WIN32_FIND_DATAA found;
    GetTempPathA(sizeof(temporary), temporary);
    snprintf(folder, sizeof(folder), "%smga2-crash-%lu", temporary, GetCurrentProcessId());
    fault();                        /* not turned on: writes nothing, and does not use it up */
    mga2_crash_report_quiet(folder);
    fault();
    fault();
    snprintf(pattern, sizeof(pattern), "%s\\*", folder);
    HANDLE search = FindFirstFileA(pattern, &found);
    check("folder", search != INVALID_HANDLE_VALUE, 1);
    if (search == INVALID_HANDLE_VALUE) return 1;
    do {
        if (found.cFileName[0] == '.') continue;
        snprintf(path, sizeof(path), "%s\\%s", folder, found.cFileName);
        if (strstr(found.cFileName, ".dmp")) {
            dumps++;
            check("dump has content", found.nFileSizeLow > 1000, 1);
        } else {
            FILE *file = fopen(path, "r");
            texts++;
            if (file) {
                text[fread(text, 1, sizeof(text) - 1, file)] = 0;
                fclose(file);
            }
        }
        DeleteFileA(path);
    } while (FindNextFileA(search, &found));
    FindClose(search);
    RemoveDirectoryA(folder);
    check("one text", texts, 1);
    check("one dump", dumps, 1);
    check("fault", strstr(text, "0xc0000005 at mga2_crash_report_tests.exe+0x") != NULL, 1);
    check("address", strstr(text, "write to address 0x10\n") != NULL, 1);
    check("no folders", strchr(text, '\\') == NULL && strchr(text, ':') == strrchr(text, ':'), 1);
    if (!failures) puts("crash report tests passed");
    return failures != 0;
}
