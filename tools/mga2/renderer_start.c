/* See renderer_start.h. */
#include "renderer_start.h"

#include "crash_report.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NOTICE_PICTURES 600         /* ten seconds */

static char s_fault[240];

int mga2_renderer_order(int choice, int with_d3d12, int with_vulkan, int order[3]) {
    int count = 0;
    if (choice != MGA2_AUTOMATIC) {
        order[0] = choice;
        return 1;
    }
    if (with_d3d12) order[count++] = MGA2_D3D12;
    if (with_vulkan) order[count++] = MGA2_VULKAN;
    order[count++] = MGA2_SOFTWARE;
    return count;
}

void mga2_renderer_fault(const char *format, ...) {
    char text[sizeof(s_fault)];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(text, sizeof(text), format, arguments);
    va_end(arguments);
    fprintf(stderr, "%s\n", text);
    if (!s_fault[0]) memcpy(s_fault, text, sizeof(s_fault));
}

void mga2_renderer_clear_fault(void) {
    s_fault[0] = 0;
}

const char *mga2_renderer_last_fault(void) {
    return s_fault[0] ? s_fault : NULL;
}

/* The end of `step` in the list, or NULL. */
static const char *test_step(const char *step) {
    const char *list = getenv("SR_TEST_RENDERER_FAILS");
    size_t length = strlen(step);
    while (list && *list) {
        size_t item = strcspn(list, ",");
        if (item >= length && !strncmp(list, step, length) &&
            (item == length || list[length] == '@'))
            return list + length;
        list += item + (list[item] == ',');
    }
    return NULL;
}

int mga2_renderer_test_fails(const char *step) {
    if (!test_step(step)) return 0;
    mga2_renderer_fault("%s was made to fail by SR_TEST_RENDERER_FAILS", step);
    return 1;
}

int mga2_renderer_test_lost(const char *step) {
    static long left = -1;
    if (left == -1) {
        const char *end = test_step(step);
        left = end ? *end == '@' ? atol(end + 1) : 0 : -2;
    }
    return left >= 0 && left-- == 0;
}

const char *mga2_renderer_title(int renderer) {
    static const char *const titles[MGA2_RENDERERS] = {
        "Automatic", "Direct3D 12", "Software", "Vulkan"};
    return renderer >= 0 && renderer < MGA2_RENDERERS ? titles[renderer] : "?";
}

void mga2_renderer_failed_text(int choice, const char *why, char *text, size_t size) {
    char reason[300] = "";
    static const char *const parts[] = {"ged3d12: ", "sdl3vk: ", "gegpu: ", "gui_init: "};
    for (int i = 0; why && i < 4; i++)          /* names of parts of the program mean nothing here */
        if (!strncmp(why, parts[i], strlen(parts[i]))) why += strlen(parts[i]);
    if (why) snprintf(reason, sizeof(reason), "What went wrong: %s\n\n", why);
    if (choice == MGA2_AUTOMATIC)
        snprintf(text, size,
                 "The game could not show a picture. Direct3D 12, Vulkan and Software were tried, "
                 "and none of them could start.\n\n%s"
                 "A new driver for the graphics card may help. More is in mga2-log.txt, beside "
                 "the game. Your saves are not touched.", reason);
    else
        snprintf(text, size,
                 "Your graphics settings ask for %s, and it could not start on this PC. A new "
                 "driver for the graphics card may help.\n\n%s"
                 "Automatic uses what works here.\n\n"
                 "Yes: start with Automatic this once\n"
                 "No: open the graphics settings, to choose Automatic for good\n"
                 "Cancel: close the game",
                 mga2_renderer_title(choice), reason);
}

int mga2_renderer_ask(int choice, const char *why) {
    char text[1024];
    mga2_renderer_failed_text(choice, why, text, sizeof(text));
    if (!mga2_crash_report_tells()) return MGA2_START_CLOSE;
    int answer = MessageBoxA(NULL, text, "Metal Gear Acid 2",
                             (choice == MGA2_AUTOMATIC ? MB_OK : MB_YESNOCANCEL) |
                                 MB_ICONWARNING | MB_SETFOREGROUND);
    return answer == IDYES ? MGA2_START_AUTOMATIC :
           answer == IDNO ? MGA2_START_SETTINGS : MGA2_START_CLOSE;
}

/* ---- said in the game ---- */

static int s_fell_back, s_notice_left;

void mga2_renderer_fell_back(int renderer) {
    s_fell_back = renderer;
    s_notice_left = NOTICE_PICTURES;
}

const char *mga2_renderer_notice(int at_title) {
    static int begun;
    if (!s_notice_left || !(begun |= at_title)) return NULL;
    s_notice_left--;
    return s_fell_back == MGA2_VULKAN
        ? "Direct3D 12 could not start: using Vulkan, which can be slower"
        : "Direct3D 12 and Vulkan could not start: using Software, which is slower";
}

__declspec(noreturn) void mga2_renderer_lost(int renderer) {
    char text[400];
    fprintf(stderr, "graphics: %s was lost while playing\n", mga2_renderer_title(renderer));
    snprintf(text, sizeof(text),
             "The graphics driver stopped or was updated while the game was running, so the game "
             "had to close. Your saves are not touched. You can start it again now.\n\n"
             "If this keeps happening, choose another renderer in the graphics settings.");
    mga2_crash_report_about(text);
    mga2_stopped(2);
}
