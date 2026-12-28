/* The install assistant: one window that takes the player's disc image and a folder, unpacks
 * the build kit that is attached to this program and runs build_game.py from it.
 *
 * The kit is appended by package.py: files packed one after another and compressed with
 * LZMA, then a footer. Nothing is written outside the chosen folder, except the
 * shortcuts the player asks for. */
#define COBJMACROS
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

#include "unlzma.h"

#define TITLE L"Metal Gear Acid 2 install assistant " L"" MGA2_VERSION
#define DISC_BYTES 917307392LL
#define NEED_BYTES 4000000000ULL
#define KIT_MAGIC 0x324b32414741474dULL     /* "MGAGA2K2" */
#define PATH_CHARS 1024

typedef struct { ULONGLONG packed, size, crc, magic; } Footer;

enum { DROP = 100, FOLDER, BROWSE, DESKTOP, STARTMENU, COPYDISC, MAIN, SECOND, THIRD };
enum { WM_LINE = WM_APP + 1, WM_ENDED };
typedef enum { CHOOSE, WORKING, FINISHED, STOPPED } Page;

static HWND s_window, s_drop, s_folder, s_browse, s_desktop, s_startmenu, s_copydisc;
static HWND s_main, s_second, s_third, s_bar;
static HFONT s_font, s_bold, s_large;
static int s_dpi = 96;
static Page s_page;
static wchar_t s_disc[PATH_CHARS], s_install[PATH_CHARS], s_step[256], s_note[1024], s_problem[1600];
static wchar_t s_disc_note[400];
static int s_disc_ok, s_update;
static volatile LONG s_cancelled;
static int s_removed;                   /* the player had the unfinished files removed */
static double s_progress;
static ULONGLONG s_started;
static HANDLE s_job, s_thread;

static int px(int value) { return MulDiv(value, s_dpi, 96); }

static int joined(wchar_t *path, const wchar_t *folder, const wchar_t *name) {
    int length = _snwprintf(path, PATH_CHARS, L"%s%s%s", folder,
                            folder[0] && folder[wcslen(folder) - 1] == L'\\' ? L"" : L"\\", name);
    return length > 0 && length < PATH_CHARS;
}

static int exists(const wchar_t *path) {
    return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

/* ---- the kit ---- */

static int make_folders(wchar_t *path) {
    for (wchar_t *at = path + 3; *at; at++) {
        if (*at != L'\\') continue;
        *at = 0;
        CreateDirectoryW(path, NULL);
        *at = L'\\';
    }
    return 1;
}

static int unpack_files(const BYTE *data, SIZE_T size, const wchar_t *folder) {
    /* Each file: length of its name, length of its data, name in UTF-8, data. */
    SIZE_T at = 0;
    while (at < size) {
        UINT32 name_size;
        ULONGLONG file_size;
        char name[512];
        wchar_t wide[512], path[PATH_CHARS];
        DWORD wrote;
        if (size - at < 12) return 0;
        memcpy(&name_size, data + at, 4);
        memcpy(&file_size, data + at + 4, 8);
        at += 12;
        if (!name_size || name_size >= sizeof(name) || name_size > size - at ||
            file_size > size - at - name_size || file_size > 0x7fffffff)
            return 0;
        memcpy(name, data + at, name_size);
        name[name_size] = 0;
        at += name_size;
        if (strstr(name, "..") || strchr(name, ':') || name[0] == '\\' ||
            !MultiByteToWideChar(CP_UTF8, 0, name, -1, wide, ARRAYSIZE(wide)) ||
            !joined(path, folder, wide) || !make_folders(path))
            return 0;
        HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        if (file == INVALID_HANDLE_VALUE) return 0;
        BOOL ok = WriteFile(file, data + at, (DWORD)file_size, &wrote, NULL) && wrote == file_size;
        CloseHandle(file);
        if (!ok) return 0;
        at += (SIZE_T)file_size;
    }
    return 1;
}

/* Returns NULL or what went wrong. */
static const wchar_t *unpack_kit(const wchar_t *folder) {
    static const wchar_t damaged[] =
        L"The install assistant's file is damaged. Please download it again.";
    const wchar_t *problem = damaged;
    wchar_t self[PATH_CHARS];
    LARGE_INTEGER size;
    HANDLE file, map = NULL;
    BYTE *view = NULL, *data = NULL;
    Footer footer;
    GetModuleFileNameW(NULL, self, ARRAYSIZE(self));
    file = CreateFileW(self, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE || !GetFileSizeEx(file, &size)) return damaged;
    map = CreateFileMappingW(file, NULL, PAGE_READONLY, 0, 0, NULL);
    view = map ? MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0) : NULL;
    if (view) {
        memcpy(&footer, view + size.QuadPart - sizeof(footer), sizeof(footer));
        if (footer.magic == KIT_MAGIC && footer.size < 0x40000000 &&
            footer.packed < (ULONGLONG)size.QuadPart - sizeof(footer)) {
            data = VirtualAlloc(NULL, (SIZE_T)footer.size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
            if (!data) problem = L"There is not enough free memory. Close some programs and try again.";
            else if (mga2_unlzma(view + size.QuadPart - sizeof(footer) - footer.packed,
                                 (size_t)footer.packed, data, (size_t)footer.size) &&
                     mga2_crc32(data, (size_t)footer.size) == footer.crc)
                problem = unpack_files(data, (SIZE_T)footer.size, folder) ? NULL :
                    L"The files could not be written. Check that the drive has 4 GB free and that "
                    L"your antivirus is not blocking the folder.";
        }
    }
    if (data) VirtualFree(data, 0, MEM_RELEASE);
    if (view) UnmapViewOfFile(view);
    if (map) CloseHandle(map);
    CloseHandle(file);
    return problem;
}

static int remove_folder(const wchar_t *path);

/* After a build that did not finish: the tools come along each time, the finished parts stay. A
 * folder that we made and that holds nothing goes too. */
static void leave_the_parts(const wchar_t *build, const wchar_t *kit, int ours) {
    remove_folder(kit);
    if (ours) RemoveDirectoryW(build);          /* only if it is empty */
}

/* ---- the build, on a thread of its own ---- */

typedef struct { wchar_t disc[PATH_CHARS], install[PATH_CHARS]; int copy_disc, launcher; } Order;

static void post_line(const char *text) {
    int size = MultiByteToWideChar(CP_UTF8, 0, text, -1, NULL, 0);
    wchar_t *wide = malloc(size * sizeof(wchar_t));
    MultiByteToWideChar(CP_UTF8, 0, text, -1, wide, size);
    if (!PostMessageW(s_window, WM_LINE, 0, (LPARAM)wide)) free(wide);
}

static void post_error(const wchar_t *text) {
    wchar_t *copy = malloc((wcslen(text) + 8) * sizeof(wchar_t));
    wcscpy(copy, L"@error ");
    wcscat(copy, text);
    PostMessageW(s_window, WM_LINE, 0, (LPARAM)copy);
}

static int start_tool(const Order *order, const wchar_t *build, HANDLE *output, HANDLE *process) {
    static wchar_t command[PATH_CHARS * 8];
    SECURITY_ATTRIBUTES shared = {sizeof(shared), NULL, TRUE};
    PROCESS_INFORMATION started = {0};
    STARTUPINFOW how = {sizeof(how)};
    HANDLE write, nothing;
    int length = _snwprintf(
        command, ARRAYSIZE(command),
        L"\"%s\\kit\\python\\python.exe\" -u \"%s\\kit\\project\\tools\\mga2\\player\\build_game.py\" "
        L"\"%s\" --install \"%s\" --work \"%s\\work\" --toolkit \"%s\\kit\\toolkit\" "
        L"--compiler \"%s\\kit\\compiler\" --runtime \"%s\\kit\\runtime\"%s%s",
        build, build, order->disc, order->install, build, build, build, build,
        order->copy_disc ? L" --copy-disc" : L"", order->launcher ? L" --launcher" : L"");
    if (length < 0 || !CreatePipe(output, &write, &shared, 0)) return 0;
    SetHandleInformation(*output, HANDLE_FLAG_INHERIT, 0);
    nothing = CreateFileW(L"NUL", GENERIC_READ, 0, &shared, OPEN_EXISTING, 0, NULL);
    how.dwFlags = STARTF_USESTDHANDLES;
    how.hStdOutput = how.hStdError = write;
    how.hStdInput = nothing;
    BOOL ok = CreateProcessW(NULL, command, NULL, NULL, TRUE,
                             CREATE_NO_WINDOW | CREATE_SUSPENDED | BELOW_NORMAL_PRIORITY_CLASS,
                             NULL, build, &how, &started);
    CloseHandle(write);
    CloseHandle(nothing);
    if (!ok) return 0;
    AssignProcessToJobObject(s_job, started.hProcess);
    if (s_cancelled) TerminateJobObject(s_job, 1);  /* stopped just before it was in the job */
    ResumeThread(started.hThread);
    CloseHandle(started.hThread);
    *process = started.hProcess;
    return 1;
}

static DWORD WINAPI work(void *argument) {
    Order *order = argument;
    wchar_t build[PATH_CHARS], kit[PATH_CHARS], log_path[PATH_CHARS];
    HANDLE output, process;
    wchar_t parts[PATH_CHARS];
    int done = 0;
    joined(build, order->install, L"_mga2_build");
    joined(parts, build, L"work");
    joined(kit, build, L"kit");
    joined(log_path, order->install, L"install-log.txt");
    post_line("@unpack");
    int ours = CreateDirectoryW(build, NULL);
    const wchar_t *problem = unpack_kit(kit);
    if (problem) post_error(problem);
    else if (s_cancelled) problem = L"";
    else if (!start_tool(order, build, &output, &process))
        post_error(problem = L"The build could not be started. Your antivirus may be blocking it.");
    if (!problem) {
        FILE *log = _wfopen(log_path, L"wb"), *lines;
        static char line[16384];
        lines = _fdopen(_open_osfhandle((intptr_t)output, 0), "rb");
        while (fgets(line, sizeof(line), lines)) {
            if (log) { fputs(line, log); fflush(log); }
            line[strcspn(line, "\r\n")] = 0;
            if (line[0] == '@') post_line(line);
        }
        fclose(lines);
        if (log) fclose(log);
        WaitForSingleObject(process, INFINITE);
        DWORD code = 1;
        GetExitCodeProcess(process, &code);
        CloseHandle(process);
        done = code == 0;
    }
    if (!done && !exists(parts)) leave_the_parts(build, kit, ours);     /* a refused disc */
    PostMessageW(s_window, WM_ENDED, done, 0);
    free(order);
    return 0;
}

static int remove_folder(const wchar_t *path) {
    wchar_t twice[PATH_CHARS + 2] = {0};
    if (!exists(path)) return 1;
    wcsncpy(twice, path, PATH_CHARS);
    SHFILEOPSTRUCTW what = {0};
    what.wFunc = FO_DELETE;
    what.pFrom = twice;
    what.fFlags = FOF_NO_UI;
    return SHFileOperationW(&what) == 0;
}

static void remove_build(void) {
    wchar_t build[PATH_CHARS];
    if (s_install[0] && joined(build, s_install, L"_mga2_build")) remove_folder(build);
}

/* ---- without a window, for game launchers: --prepare DISC FOLDER ---- */

static void print_line(const wchar_t *text) {
    char line[2048];
    DWORD wrote;
    int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, line, sizeof(line) - 1, NULL, NULL);
    if (size < 1) return;
    line[size - 1] = '\n';
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), line, size, &wrote, NULL);
}

static void new_job(void) {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {0};
    if (s_job) CloseHandle(s_job);
    s_job = CreateJobObjectW(NULL, NULL);
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(s_job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
}

/* The launcher reads what the build prints, and stops it by ending this program. */
static int prepare(const wchar_t *disc, const wchar_t *folder) {
    static Order order;
    wchar_t build[PATH_CHARS], kit[PATH_CHARS];
    HANDLE output, process;
    char data[4096];
    DWORD size, wrote, code = 1;
    if (!GetFullPathNameW(disc, PATH_CHARS, order.disc, NULL) ||
        !GetFullPathNameW(folder, PATH_CHARS, order.install, NULL))
        return 1;
    PathRemoveBackslashW(order.install);
    wcscpy(s_install, order.install);
    order.launcher = 1;
    joined(build, order.install, L"_mga2_build");
    joined(kit, build, L"kit");
    print_line(L"progress 0 Unpacking the build tools");
    CreateDirectoryW(order.install, NULL);
    int ours = CreateDirectoryW(build, NULL);
    const wchar_t *problem = unpack_kit(kit);
    new_job();
    if (!problem && !start_tool(&order, build, &output, &process))
        problem = L"The build could not be started. Your antivirus may be blocking it.";
    if (problem) {
        print_line(problem);
        leave_the_parts(build, kit, ours);
        return 1;
    }
    while (ReadFile(output, data, sizeof(data), &size, NULL) && size)
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), data, size, &wrote, NULL);
    WaitForSingleObject(process, INFINITE);
    GetExitCodeProcess(process, &code);
    if (code == 0) remove_build();
    else leave_the_parts(build, kit, ours);
    return (int)code;
}

/* ---- the choices ---- */

static void choose_disc(const wchar_t *path) {
    WIN32_FILE_ATTRIBUTE_DATA about;
    const wchar_t *kind = PathFindExtensionW(path), *name = PathFindFileNameW(path);
    wcsncpy(s_disc, path, PATH_CHARS - 1);
    s_disc_ok = 0;
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &about) ||
        (about.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
        wcscpy(s_disc_note, L"That is a folder. Drop the disc image file itself.");
    } else if (!_wcsicmp(kind, L".iso")) {
        LONGLONG bytes = (LONGLONG)about.nFileSizeHigh << 32 | about.nFileSizeLow;
        s_disc_ok = bytes == DISC_BYTES;
        _snwprintf(s_disc_note, ARRAYSIZE(s_disc_note),
                   s_disc_ok ? L"%.150s\nThe size is right. It is checked fully when you install."
                             : L"%.150s\nThis is not the USA version 1.00 disc: its size is different.",
                   name);
    } else if (!_wcsicmp(kind, L".zip") || !_wcsicmp(kind, L".cso") || !_wcsicmp(kind, L".chd")) {
        s_disc_ok = 1;
        _snwprintf(s_disc_note, ARRAYSIZE(s_disc_note),
                   L"%.150s\nIt will be unpacked into the game's folder and checked.", name);
    } else {
        _snwprintf(s_disc_note, ARRAYSIZE(s_disc_note),
                   L"%.150s\nThis is not a disc image. Use an ISO, ZIP, CSO or CHD file.", name);
    }
    if (!s_disc_ok) s_disc[0] = 0;
    EnableWindow(s_main, s_disc_ok);
    SetWindowTextW(s_drop, s_disc_note);
    InvalidateRect(s_window, NULL, TRUE);
}

static int ask_path(int folder, wchar_t *path) {
    IFileOpenDialog *dialog;
    IShellItem *item;
    wchar_t *chosen = NULL;
    FILEOPENDIALOGOPTIONS options;
    if (FAILED(CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER,
                                &IID_IFileOpenDialog, (void **)&dialog)))
        return 0;
    IFileOpenDialog_GetOptions(dialog, &options);
    if (folder) {
        IFileOpenDialog_SetOptions(dialog, options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        IFileOpenDialog_SetTitle(dialog, L"Where should the game go?");
    } else {
        COMDLG_FILTERSPEC kinds[] = {{L"Disc images", L"*.iso;*.zip;*.cso;*.chd"}};
        IFileOpenDialog_SetFileTypes(dialog, 1, kinds);
        IFileOpenDialog_SetTitle(dialog, L"Choose your Metal Gear Acid 2 disc image");
    }
    if (SUCCEEDED(IFileOpenDialog_Show(dialog, s_window)) &&
        SUCCEEDED(IFileOpenDialog_GetResult(dialog, &item))) {
        IShellItem_GetDisplayName(item, SIGDN_FILESYSPATH, &chosen);
        IShellItem_Release(item);
    }
    IFileOpenDialog_Release(dialog);
    if (!chosen) return 0;
    wcsncpy(path, chosen, PATH_CHARS - 1);
    path[PATH_CHARS - 1] = 0;
    CoTaskMemFree(chosen);
    return 1;
}

static void complain(const wchar_t *text) {
    MessageBoxW(s_window, text, TITLE, MB_OK | MB_ICONINFORMATION);
}

/* A folder of its own: one that holds other things gets a new folder inside it. */
static void use_folder(const wchar_t *path) {
    wchar_t full[PATH_CHARS], game[PATH_CHARS], build[PATH_CHARS];
    wcsncpy(full, path, PATH_CHARS - 1);
    full[PATH_CHARS - 1] = 0;
    if (exists(full) && !PathIsDirectoryEmptyW(full) && joined(game, full, L"mga2.exe") &&
        joined(build, full, L"_mga2_build") && !exists(game) && !exists(build))
        joined(full, path, L"Metal Gear Acid 2");
    SetWindowTextW(s_folder, full);
}

static int folder_ready(void) {
    wchar_t probe[PATH_CHARS], full[PATH_CHARS];
    ULARGE_INTEGER free_bytes;
    GetWindowTextW(s_folder, s_install, ARRAYSIZE(s_install));
    PathRemoveBlanksW(s_install);
    PathUnquoteSpacesW(s_install);
    if (PathIsRelativeW(s_install) || wcslen(s_install) < 4 || s_install[1] != L':') {
        complain(L"Choose a folder on one of this PC's drives, such as\nC:\\Games\\Metal Gear Acid 2");
        return 0;
    }
    PathRemoveBackslashW(s_install);
    use_folder(s_install);
    GetWindowTextW(s_folder, s_install, ARRAYSIZE(s_install));
    if (wcslen(s_install) > 120) {
        complain(L"That folder's name is too long. Choose a shorter one, such as\n"
                 L"C:\\Games\\Metal Gear Acid 2");
        return 0;
    }
    joined(full, s_install, L"x");
    make_folders(full);
    joined(probe, s_install, L"_mga2_write_test");
    HANDLE file = CreateFileW(probe, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                              FILE_FLAG_DELETE_ON_CLOSE, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        complain(L"Windows does not allow writing in that folder. Choose another one, such as\n"
                 L"C:\\Games\\Metal Gear Acid 2");
        return 0;
    }
    CloseHandle(file);
    if (GetDiskFreeSpaceExW(s_install, &free_bytes, NULL, NULL) && free_bytes.QuadPart < NEED_BYTES) {
        complain(L"That drive needs 4 GB of free space while the game is built.\n"
                 L"Afterwards the game takes about 250 MB.");
        return 0;
    }
    return 1;
}

static void add_shortcut(int place) {
    wchar_t path[PATH_CHARS], target[PATH_CHARS];
    PWSTR folder = NULL;
    IShellLinkW *link;
    IPersistFile *file;
    if (FAILED(SHGetKnownFolderPath(place == DESKTOP ? &FOLDERID_Desktop : &FOLDERID_Programs, 0,
                                    NULL, &folder)))
        return;
    joined(path, folder, L"Metal Gear Acid 2.lnk");
    CoTaskMemFree(folder);
    joined(target, s_install, L"mga2.exe");
    if (FAILED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW,
                                (void **)&link)))
        return;
    IShellLinkW_SetPath(link, target);
    IShellLinkW_SetWorkingDirectory(link, s_install);
    if (SUCCEEDED(IShellLinkW_QueryInterface(link, &IID_IPersistFile, (void **)&file))) {
        IPersistFile_Save(file, path, TRUE);
        IPersistFile_Release(file);
    }
    IShellLinkW_Release(link);
}

/* ---- the window ---- */

static void show_page(Page page) {
    static const wchar_t *const labels[][3] = {
        {L"Install", L"Close", NULL},
        {NULL, L"Stop", NULL},
        {L"Play", L"Close", L"Open folder"},
        {L"Try again", L"Close", L"Remove unfinished files"},
    };
    HWND choices[] = {s_drop, s_folder, s_browse, s_desktop, s_startmenu, s_copydisc};
    HWND buttons[] = {s_main, s_second, s_third};
    s_page = page;
    for (int i = 0; i < ARRAYSIZE(choices); i++) ShowWindow(choices[i], page == CHOOSE ? SW_SHOW : SW_HIDE);
    for (int i = 0; i < 3; i++) {
        ShowWindow(buttons[i], labels[page][i] ? SW_SHOW : SW_HIDE);
        if (labels[page][i]) SetWindowTextW(buttons[i], labels[page][i]);
    }
    if (page == CHOOSE && s_update) SetWindowTextW(s_main, L"Update");
    ShowWindow(s_bar, page == WORKING ? SW_SHOW : SW_HIDE);
    EnableWindow(s_main, page != CHOOSE || s_disc_ok);
    EnableWindow(s_second, TRUE);
    SetThreadExecutionState(ES_CONTINUOUS | (page == WORKING ? ES_SYSTEM_REQUIRED : 0));
    if (page == FINISHED || page == STOPPED) {
        FLASHWINFO flash = {sizeof(flash), s_window, FLASHW_ALL | FLASHW_TIMERNOFG, 3, 0};
        FlashWindowEx(&flash);
    }
    SetFocus(page == WORKING ? s_second : IsWindowEnabled(s_main) ? s_main : s_drop);
    InvalidateRect(s_window, NULL, TRUE);
}

static void begin(void) {
    if (!s_disc_ok || !folder_ready()) return;
    Order *order = calloc(1, sizeof(*order));
    wcscpy(order->disc, s_disc);
    wcscpy(order->install, s_install);
    order->copy_disc = IsDlgButtonChecked(s_window, COPYDISC) == BST_CHECKED;
    s_cancelled = 0;
    s_removed = 0;
    s_progress = 0;
    s_problem[0] = s_note[0] = 0;
    wcscpy(s_step, L"Getting ready");
    s_started = GetTickCount64();
    new_job();
    SendMessageW(s_bar, PBM_SETPOS, 0, 0);
    show_page(WORKING);
    if (s_thread) CloseHandle(s_thread);
    s_thread = CreateThread(NULL, 0, work, order, 0, NULL);
}

static void stop(void) {
    s_cancelled = 1;
    EnableWindow(s_second, FALSE);
    TerminateJobObject(s_job, 1);
}

static void time_left(void) {
    double seconds = (GetTickCount64() - s_started) / 1000.0;
    if (s_progress < 0.3 || seconds < 30)
        wcscpy(s_note, L"This usually takes 5 to 30 minutes, depending on your processor.");
    else {
        int minutes = (int)(seconds / s_progress * (1 - s_progress) / 60 + 0.99);
        if (minutes <= 1) wcscpy(s_note, L"About a minute left.");
        else _snwprintf(s_note, ARRAYSIZE(s_note), L"About %d minutes left.", minutes);
    }
}

static void got_line(const wchar_t *line) {
    int step, steps, used = 0;
    if (swscanf(line, L"@step %d %d %n", &step, &steps, &used) == 2 && used) {
        _snwprintf(s_step, ARRAYSIZE(s_step), L"Step %d of %d: %s", step, steps, line + used);
    } else if (!wcsncmp(line, L"@progress ", 10)) {
        s_progress = wcstod(line + 10, NULL);
        SendMessageW(s_bar, PBM_SETPOS, (WPARAM)(s_progress * 1000), 0);
    } else if (!wcsncmp(line, L"@error ", 7)) {
        int out = 0;
        for (const wchar_t *at = line + 7; *at && out < ARRAYSIZE(s_problem) - 1; at++)
            s_problem[out++] = *at == L'\t' ? L'\n' : *at;
        s_problem[out] = 0;
    }
    time_left();
    InvalidateRect(s_window, NULL, FALSE);
}

static void ended(int done) {
    if (done) {
        remove_build();
        if (IsDlgButtonChecked(s_window, DESKTOP) == BST_CHECKED) add_shortcut(DESKTOP);
        if (IsDlgButtonChecked(s_window, STARTMENU) == BST_CHECKED) add_shortcut(STARTMENU);
    } else if (s_cancelled) {
        wcscpy(s_problem, L"You stopped the installation.");
    } else if (!s_problem[0]) {
        wcscpy(s_problem, L"The build stopped unexpectedly.");
    }
    show_page(done ? FINISHED : STOPPED);
}

static void text(HDC dc, HFONT font, COLORREF color, int x, int y, int width, int height,
                 const wchar_t *what) {
    RECT box = {px(x), px(y), px(x + width), px(y + height)};
    SelectObject(dc, font);
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, what, -1, &box, DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL);
}

#define INK RGB(28, 32, 36)
#define SOFT RGB(90, 98, 106)
#define RED RGB(176, 32, 32)
#define GREEN RGB(24, 110, 58)

static void paint(HDC dc) {
    wchar_t long_text[2600];
    if (s_page == CHOOSE) {
        text(dc, s_large, INK, 28, 20, 584, 36, s_update ? L"Update Metal Gear Acid 2" : L"Install Metal Gear Acid 2");
        text(dc, s_font, SOFT, 28, 60, 584, 42, s_update
             ? L"Your settings, saves and disc image stay as they are. The game is only built "
               L"again if its code has changed."
             : L"The game is built on this PC from your own copy of the disc. "
             L"Nothing else needs to be installed.");
        text(dc, s_bold, INK, 28, 112, 584, 20, L"1.  Your disc image");
        text(dc, s_bold, INK, 28, 282, 584, 20, L"2.  The game's folder");
        text(dc, s_font, SOFT, 28, 338, 584, 40,
             L"The game, its settings and your saves all go here. Building needs 4 GB of free "
             L"space; afterwards the game takes about 250 MB.");
    } else if (s_page == WORKING) {
        text(dc, s_large, INK, 28, 20, 584, 36, L"Building your game");
        text(dc, s_font, SOFT, 28, 60, 584, 42,
             L"You can keep using your PC. The build gives way to other programs, and the PC "
             L"stays awake until it is done.");
        text(dc, s_bold, INK, 28, 150, 584, 22, s_step);
        text(dc, s_font, SOFT, 28, 214, 584, 22, s_note);
    } else if (s_page == FINISHED) {
        text(dc, s_large, GREEN, 28, 20, 584, 36, L"Metal Gear Acid 2 is ready");
        _snwprintf(long_text, ARRAYSIZE(long_text),
                   L"It is in this folder:\n%s\n\n"
                   L"Start it with mga2.exe in that folder or with the shortcut you chose.\n\n"
                   L"Keep your disc image where it is, because the game reads it while you play. "
                   L"If you move it, run this assistant again.\n\n"
                   L"To remove the game, uninstall it in Windows' settings if it is listed there "
                   L"under Installed apps. Otherwise delete its folder and the shortcuts. Your "
                   L"saves are in the folder \"memstick\" inside it: keep that if you want them.",
                   s_install);
        text(dc, s_font, INK, 28, 68, 584, 330, long_text);
    } else {
        text(dc, s_large, s_cancelled ? INK : RED, 28, 20, 584, 36, L"The game is not installed yet");
        _snwprintf(long_text, ARRAYSIZE(long_text),
                   L"%s\n\n%s If it keeps failing, send us install-log.txt from the game's folder. "
                   L"It lists folder names on your PC, so read it through first.", s_problem,
                   s_removed ? L"The unfinished files are removed. Trying again starts from the beginning."
                             : L"Finished parts are kept, so trying again carries on from here.");
        text(dc, s_font, INK, 28, 68, 584, 330, long_text);
    }
}

static void draw_drop(const DRAWITEMSTRUCT *item) {
    RECT box = item->rcItem;
    int chosen = s_disc_note[0] != 0;
    COLORREF color = !chosen ? RGB(120, 130, 140) : s_disc_ok ? GREEN : RED;
    HBRUSH back = CreateSolidBrush(!chosen ? RGB(246, 248, 250)
                                           : s_disc_ok ? RGB(240, 249, 243) : RGB(253, 243, 243));
    HPEN pen = CreatePen(PS_DASH, 1, color);
    FillRect(item->hDC, &box, back);
    HGDIOBJ old_pen = SelectObject(item->hDC, pen), old = SelectObject(item->hDC, GetStockObject(NULL_BRUSH));
    Rectangle(item->hDC, box.left, box.top, box.right, box.bottom);
    const wchar_t *what = chosen ? s_disc_note
        : L"Drop your disc image here, or click to choose it\n"
          L"USA version 1.00 (ULUS-10077), as an ISO, ZIP, CSO or CHD file";
    RECT size = box;
    InflateRect(&size, -px(16), 0);
    RECT place = size;
    SelectObject(item->hDC, s_font);
    SetBkMode(item->hDC, TRANSPARENT);
    SetTextColor(item->hDC, chosen ? color : INK);
    DrawTextW(item->hDC, what, -1, &size, DT_WORDBREAK | DT_CENTER | DT_NOPREFIX | DT_CALCRECT);
    place.top += ((box.bottom - box.top) - (size.bottom - size.top)) / 2;
    DrawTextW(item->hDC, what, -1, &place, DT_WORDBREAK | DT_CENTER | DT_NOPREFIX);
    if (item->itemState & ODS_FOCUS && !(item->itemState & ODS_NOFOCUSRECT)) {
        InflateRect(&box, -px(4), -px(4));
        DrawFocusRect(item->hDC, &box);
    }
    SelectObject(item->hDC, old);
    SelectObject(item->hDC, old_pen);
    DeleteObject(pen);
    DeleteObject(back);
}

static HWND control(const wchar_t *kind, const wchar_t *label, DWORD style, int id, int x, int y,
                    int width, int height) {
    HWND made = CreateWindowExW(!wcscmp(kind, L"EDIT") ? WS_EX_CLIENTEDGE : 0, kind, label,
                                WS_CHILD | style, px(x), px(y), px(width), px(height), s_window,
                                (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    SendMessageW(made, WM_SETFONT, (WPARAM)s_font, TRUE);
    return made;
}

static HFONT font(int size, int weight) {
    return CreateFontW(-px(size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY,
                       0, L"Segoe UI");
}

/* An update: the folder this program is in, or the one the Start menu's shortcut leads to, already
 * holds the game. Offer it with the disc image it was built from. */
static int installed_in(wchar_t *folder) {
    wchar_t path[PATH_CHARS];
    PWSTR programs = NULL;
    IShellLinkW *link;
    IPersistFile *file;
    GetModuleFileNameW(NULL, folder, PATH_CHARS);
    PathRemoveFileSpecW(folder);
    if (joined(path, folder, L"mga2.exe") && exists(path)) return 1;
    folder[0] = 0;
    if (FAILED(SHGetKnownFolderPath(&FOLDERID_Programs, 0, NULL, &programs))) return 0;
    joined(path, programs, L"Metal Gear Acid 2.lnk");
    CoTaskMemFree(programs);
    if (FAILED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW,
                                (void **)&link)))
        return 0;
    if (SUCCEEDED(IShellLinkW_QueryInterface(link, &IID_IPersistFile, (void **)&file))) {
        if (SUCCEEDED(IPersistFile_Load(file, path, STGM_READ)))
            IShellLinkW_GetPath(link, folder, MAX_PATH, NULL, 0);
        IPersistFile_Release(file);
    }
    IShellLinkW_Release(link);
    if (!folder[0] || !exists(folder)) return 0;
    PathRemoveFileSpecW(folder);
    return 1;
}

static void offer_update(void) {
    wchar_t folder[PATH_CHARS], path[PATH_CHARS], disc[PATH_CHARS];
    char line[PATH_CHARS * 3];
    if (!installed_in(folder)) return;
    SetWindowTextW(s_folder, folder);
    if (!joined(path, folder, L"mga2_game.dll") || !exists(path)) return;  /* fresh from the MSI */
    s_update = 1;
    CheckDlgButton(s_window, DESKTOP, BST_UNCHECKED);
    CheckDlgButton(s_window, STARTMENU, BST_UNCHECKED);
    joined(path, folder, L"iso-path.txt");
    FILE *note = _wfopen(path, L"rb");
    if (!note) return;
    if (fgets(line, sizeof(line), note)) {
        line[strcspn(line, "\r\n")] = 0;
        if (MultiByteToWideChar(CP_UTF8, 0, line, -1, disc, ARRAYSIZE(disc)) && exists(disc))
            choose_disc(disc);
    }
    fclose(note);
}

static void create(HWND window) {
    wchar_t start[PATH_CHARS] = L"C:\\Games\\Metal Gear Acid 2", drive[8];
    s_window = window;
    s_font = font(14, FW_NORMAL);
    s_bold = font(14, FW_SEMIBOLD);
    s_large = font(24, FW_SEMIBOLD);
    if (GetEnvironmentVariableW(L"SystemDrive", drive, ARRAYSIZE(drive)) == 2) start[0] = drive[0];
    s_drop = control(L"BUTTON", L"Choose your disc image", WS_TABSTOP | BS_OWNERDRAW, DROP, 28, 138, 584, 92);
    s_copydisc = control(L"BUTTON", L"Copy the disc image into the game's folder (0.9 GB)",
                         WS_TABSTOP | BS_AUTOCHECKBOX, COPYDISC, 28, 240, 584, 24);
    s_folder = control(L"EDIT", start, WS_TABSTOP | ES_AUTOHSCROLL, FOLDER, 28, 308, 474, 26);
    s_browse = control(L"BUTTON", L"Browse...", WS_TABSTOP, BROWSE, 512, 307, 100, 28);
    s_desktop = control(L"BUTTON", L"Put a shortcut on the desktop", WS_TABSTOP | BS_AUTOCHECKBOX, DESKTOP, 28, 386, 280, 24);
    s_startmenu = control(L"BUTTON", L"Add it to the Start menu", WS_TABSTOP | BS_AUTOCHECKBOX, STARTMENU, 316, 386, 296, 24);
    s_third = control(L"BUTTON", L"", WS_TABSTOP, THIRD, 28, 430, 200, 32);
    s_main = control(L"BUTTON", L"", WS_TABSTOP | BS_DEFPUSHBUTTON, MAIN, 392, 430, 106, 32);
    s_second = control(L"BUTTON", L"", WS_TABSTOP, SECOND, 506, 430, 106, 32);
    s_bar = control(PROGRESS_CLASSW, L"", 0, 0, 28, 180, 584, 22);
    SendMessageW(s_bar, PBM_SETRANGE32, 0, 1000);
    SendMessageW(s_folder, EM_SETLIMITTEXT, 240, 0);
    CheckDlgButton(window, DESKTOP, BST_CHECKED);
    CheckDlgButton(window, STARTMENU, BST_CHECKED);
    DragAcceptFiles(window, TRUE);
    offer_update();
}

static int may_close(void) {
    if (s_page != WORKING) return 1;
    if (MessageBoxW(s_window, L"Stop building the game?\n\nFinished parts are kept for next time.",
                    TITLE, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES && s_page == WORKING)
        stop();
    return 0;
}

static void pressed(int id) {
    wchar_t path[PATH_CHARS];
    if (id == DROP && ask_path(0, path)) choose_disc(path);
    else if (id == BROWSE && ask_path(1, path)) use_folder(path);
    else if (id == MAIN && s_page == CHOOSE) begin();
    else if (id == MAIN && s_page == STOPPED) show_page(CHOOSE);
    else if (id == MAIN && s_page == FINISHED) {
        joined(path, s_install, L"mga2.exe");
        ShellExecuteW(s_window, NULL, path, NULL, s_install, SW_SHOWNORMAL);
        DestroyWindow(s_window);
    } else if (id == THIRD && s_page == FINISHED) {
        ShellExecuteW(s_window, NULL, s_install, NULL, NULL, SW_SHOWNORMAL);
    } else if (id == THIRD && s_page == STOPPED) {
        remove_build();
        s_removed = 1;
        ShowWindow(s_third, SW_HIDE);
        InvalidateRect(s_window, NULL, TRUE);
    } else if ((id == SECOND || id == IDCANCEL) && may_close()) DestroyWindow(s_window);
}

static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM w, LPARAM l) {
    switch (message) {
    case WM_CREATE: create(window); return 0;
    case WM_COMMAND: if (HIWORD(w) == BN_CLICKED) pressed(LOWORD(w)); return 0;
    case WM_DRAWITEM: draw_drop((const DRAWITEMSTRUCT *)l); return TRUE;
    case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN:
        SetBkColor((HDC)w, RGB(255, 255, 255));
        return (LRESULT)GetStockObject(WHITE_BRUSH);
    case WM_DROPFILES: {
        wchar_t path[PATH_CHARS];
        if (s_page == CHOOSE && DragQueryFileW((HDROP)w, 0, path, ARRAYSIZE(path))) choose_disc(path);
        DragFinish((HDROP)w);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT area;
        RECT box;
        HDC dc = BeginPaint(window, &area), memory = CreateCompatibleDC(dc);
        GetClientRect(window, &box);
        HBITMAP picture = CreateCompatibleBitmap(dc, box.right, box.bottom);
        HGDIOBJ old = SelectObject(memory, picture);
        FillRect(memory, &box, GetStockObject(WHITE_BRUSH));
        paint(memory);
        BitBlt(dc, 0, 0, box.right, box.bottom, memory, 0, 0, SRCCOPY);
        SelectObject(memory, old);
        DeleteObject(picture);
        DeleteDC(memory);
        EndPaint(window, &area);
        return 0;
    }
    case WM_LINE: got_line((const wchar_t *)l); free((void *)l); return 0;
    case WM_ENDED: ended((int)w); return 0;
    case WM_CLOSE: if (may_close()) DestroyWindow(window); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(window, message, w, l);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR line, int show) {
    WNDCLASSW kind = {0};
    MSG message;
    int count;
    (void)previous; (void)line;
    wchar_t **arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    if (count == 4 && !wcscmp(arguments[1], L"--prepare")) return prepare(arguments[2], arguments[3]);
    HDC screen = GetDC(NULL);
    s_dpi = GetDeviceCaps(screen, LOGPIXELSX);
    ReleaseDC(NULL, screen);
    if (FAILED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED))) return 1;
    INITCOMMONCONTROLSEX controls = {sizeof(controls), ICC_STANDARD_CLASSES | ICC_PROGRESS_CLASS};
    InitCommonControlsEx(&controls);
    kind.lpfnWndProc = procedure;
    kind.hInstance = instance;
    kind.hCursor = LoadCursorW(NULL, IDC_ARROW);
    kind.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    kind.lpszClassName = L"mga2_setup";
    RegisterClassW(&kind);
    RECT box = {0, 0, px(640), px(482)};
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    AdjustWindowRect(&box, style, FALSE);
    HWND window = CreateWindowExW(0, kind.lpszClassName, TITLE, style, CW_USEDEFAULT, CW_USEDEFAULT,
                                  box.right - box.left, box.bottom - box.top, NULL, NULL, instance, NULL);
    show_page(CHOOSE);
    /* Dropping the disc image on the program's own icon works too. The second and third
     * arguments are for tests: the folder, and "start" to begin at once without shortcuts. */
    if (count > 1) choose_disc(arguments[1]);
    if (count > 2) SetWindowTextW(s_folder, arguments[2]);
    ShowWindow(window, show);
    if (count > 3 && !wcscmp(arguments[3], L"start")) {
        CheckDlgButton(window, DESKTOP, BST_UNCHECKED);
        CheckDlgButton(window, STARTMENU, BST_UNCHECKED);
        begin();
    }
    while (GetMessageW(&message, NULL, 0, 0) > 0) {
        if (IsDialogMessageW(window, &message)) continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (s_job) CloseHandle(s_job);
    return 0;
}
