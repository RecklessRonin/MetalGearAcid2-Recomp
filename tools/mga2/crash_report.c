/* See crash_report.h. */
#include "crash_report.h"
#include "easy_start.h"

#include <dbghelp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <intrin.h>

#ifndef MGA2_VERSION
#define MGA2_VERSION "of a test"
#endif

static int s_enabled, s_quiet;
static char s_folder[MAX_PATH];
static char s_about[400] = "The game has stopped because of a fault. Your saves are not touched.";

static void on_abort(int signal_number) {
    (void)signal_number;
    mga2_stopped(3);
}

void mga2_crash_report_enable(void) {
    DWORD length = GetModuleFileNameA(NULL, s_folder, sizeof(s_folder));
    char *slash = length && length < sizeof(s_folder) ? strrchr(s_folder, '\\') : NULL;
    if (!slash || slash - s_folder + 15 >= (int)sizeof(s_folder)) return;
    strcpy(slash + 1, "Crash reports");
    s_enabled = 1;
    signal(SIGABRT, on_abort);
}

void mga2_crash_report_about(const char *message) {
    snprintf(s_about, sizeof(s_about), "%s", message);
}

int mga2_crash_report_tells(void) {
    return s_enabled && !s_quiet;
}

void mga2_crash_report_quiet(const char *folder) {
    snprintf(s_folder, sizeof(s_folder), "%s", folder);
    signal(SIGABRT, on_abort);
    s_enabled = s_quiet = 1;
}

/* Where an address is, as a file name and offset: no folders, which can hold a person's name. */
static void place(const void *address, char *text, size_t size) {
    HMODULE module = NULL;
    char path[MAX_PATH];
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (const char *)address, &module) ||
        !GetModuleFileNameA(module, path, sizeof(path))) {
        snprintf(text, size, "unknown");
        return;
    }
    const char *name = strrchr(path, '\\');
    snprintf(text, size, "%s+0x%llx", name ? name + 1 : path,
             (unsigned long long)((const char *)address - (const char *)module));
}

static int write_dump(const char *path, EXCEPTION_POINTERS *exception) {
    typedef BOOL(WINAPI *Write)(HANDLE, DWORD, HANDLE, MINIDUMP_TYPE,
                                PMINIDUMP_EXCEPTION_INFORMATION,
                                PMINIDUMP_USER_STREAM_INFORMATION, PMINIDUMP_CALLBACK_INFORMATION);
    MINIDUMP_EXCEPTION_INFORMATION about = {GetCurrentThreadId(), exception, FALSE};
    HMODULE library = LoadLibraryExA("dbghelp.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    Write write = library ? (Write)(void *)GetProcAddress(library, "MiniDumpWriteDump") : NULL;
    if (!write) return 0;
    HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) return 0;
    int ok = write(GetCurrentProcess(), GetCurrentProcessId(), file, MiniDumpNormal, &about,
                   NULL, NULL) != 0;
    CloseHandle(file);
    return ok;
}

/* The last messages before the end, from the log beside the program. A line with a path is left
 * out, because a path can hold a person's name. */
static void last_messages(FILE *to) {
    enum { LINES = 40, LENGTH = 200 };
    static char lines[LINES][LENGTH];
    char path[MAX_PATH + 32];
    unsigned count = 0;
    snprintf(path, sizeof(path), "%s\\..\\" MGA2_LOG_FILE, s_folder);
    FILE *log = fopen(path, "r");
    if (!log) return;
    fseek(log, 0, SEEK_END);
    fseek(log, ftell(log) > 16384 ? -16384 : 0, ftell(log) > 16384 ? SEEK_END : SEEK_SET);
    while (fgets(lines[count % LINES], LENGTH, log))
        if (!strchr(lines[count % LINES], '\\') && !strchr(lines[count % LINES], '/')) count++;
    fclose(log);
    if (count) fprintf(to, "Last messages:\n");
    for (unsigned i = count > LINES ? count - LINES : 0; i < count; i++)
        fprintf(to, "  %s", lines[i % LINES]);
}

/* `code` is for an end without a fault, and 0 for a fault. */
static void write_report(EXCEPTION_POINTERS *exception, int code) {
    static LONG once;
    char path[MAX_PATH + 64], where[MAX_PATH + 32], message[MAX_PATH + 640];
    SYSTEMTIME now;
    if (!s_enabled || InterlockedExchange(&once, 1)) return;
    const EXCEPTION_RECORD *record = exception->ExceptionRecord;
    GetLocalTime(&now);
    CreateDirectoryA(s_folder, NULL);
    int length = snprintf(path, sizeof(path), "%s\\%04d-%02d-%02d %02d-%02d-%02d", s_folder,
                          now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
    if (length < 0 || length + 5 > (int)sizeof(path)) return;
    strcpy(path + length, ".txt");
    FILE *file = fopen(path, "w");
    if (file) {
        fprintf(file, "Version " MGA2_VERSION "\n");
        place(record->ExceptionAddress, where, sizeof(where));
        if (code) fprintf(file, "Metal Gear Acid 2 could not go on (code %d)\n", code);
        else fprintf(file, "Metal Gear Acid 2 stopped with fault 0x%08lx at %s\n",
                record->ExceptionCode, where);
        if (!code && record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2)
            fprintf(file, "It could not %s address 0x%llx\n",
                    record->ExceptionInformation[0] == 8 ? "run" :
                    record->ExceptionInformation[0] ? "write to" : "read",
                    (unsigned long long)record->ExceptionInformation[1]);
        void *frames[48];
        USHORT count = CaptureStackBackTrace(0, 48, frames, NULL);
        fprintf(file, "Calls, latest first:\n");
        for (USHORT i = 0; i < count; i++) {
            place(frames[i], where, sizeof(where));
            fprintf(file, "  %s\n", where);
        }
        last_messages(file);
        fclose(file);
    }
    strcpy(path + length, ".dmp");
    int dumped = write_dump(path, exception);
    if (s_quiet) return;
    snprintf(message, sizeof(message),
             "%s\n\n%s\n%s\n\nNothing has been sent anywhere.", s_about,
             file || dumped ? "A report was saved in:" : "A report could not be saved in:", s_folder);
    MessageBoxA(NULL, message, "Metal Gear Acid 2", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
}

void mga2_crash_report_write(EXCEPTION_POINTERS *exception) {
    write_report(exception, 0);
}

void mga2_stopped(int code) {
    fflush(stderr);
    if (code) {
        CONTEXT context;
        EXCEPTION_RECORD record = {0};
        EXCEPTION_POINTERS here = {&record, &context};
        RtlCaptureContext(&context);
        record.ExceptionCode = 0xe0000000u | (DWORD)code;
        record.ExceptionAddress = _ReturnAddress();
        write_report(&here, code);
    }
    _Exit(code);
}
