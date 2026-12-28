/* What is tried, what the player reads, and the switch that makes a renderer fail. */
#include "renderer_start.h"

#include "crash_report.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

static void check(const char *what, int ok) {
    if (ok) return;
    fprintf(stderr, "FAIL: %s\n", what);
    failures++;
}

static void orders(void) {
    int order[3];
    check("automatic", mga2_renderer_order(MGA2_AUTOMATIC, 1, 1, order) == 3 &&
          order[0] == MGA2_D3D12 && order[1] == MGA2_VULKAN && order[2] == MGA2_SOFTWARE);
    check("without Direct3D 12", mga2_renderer_order(MGA2_AUTOMATIC, 0, 1, order) == 2 &&
          order[0] == MGA2_VULKAN && order[1] == MGA2_SOFTWARE);
    check("software alone", mga2_renderer_order(MGA2_AUTOMATIC, 0, 0, order) == 1 &&
          order[0] == MGA2_SOFTWARE);
    for (int choice = MGA2_D3D12; choice < MGA2_RENDERERS; choice++)
        check("a choice is tried alone",
              mga2_renderer_order(choice, 1, 1, order) == 1 && order[0] == choice);
}

static void faults(void) {
    char longest[1000];
    check("no fault yet", mga2_renderer_last_fault() == NULL);
    mga2_renderer_fault("ged3d12: %s failed (HRESULT 0x%08x)", "make device", 0x887a0004u);
    mga2_renderer_fault("gui_init: and so nothing started");
    check("the first is kept", !strcmp(mga2_renderer_last_fault(),
          "ged3d12: make device failed (HRESULT 0x887a0004)"));
    mga2_renderer_clear_fault();
    check("cleared", mga2_renderer_last_fault() == NULL);
    memset(longest, 'x', sizeof(longest) - 1);
    longest[sizeof(longest) - 1] = 0;
    mga2_renderer_fault("%s", longest);
    check("a long one is cut", strlen(mga2_renderer_last_fault()) < 240);
}

static void texts(void) {
    char text[1024];
    mga2_renderer_failed_text(MGA2_VULKAN, "sdl3vk: no usable Vulkan device", text, sizeof(text));
    check("names the choice", strstr(text, "ask for Vulkan,") != NULL);
    check("says why", strstr(text, "What went wrong: no usable Vulkan device\n") != NULL);
    check("says what to choose", strstr(text, "Yes: start with Automatic this once") != NULL);
    mga2_renderer_failed_text(MGA2_D3D12, NULL, text, sizeof(text));
    check("without a reason", strstr(text, "Direct3D 12,") && !strstr(text, "went wrong"));
    mga2_renderer_failed_text(MGA2_AUTOMATIC, "gui_init: no window", text, sizeof(text));
    check("nothing worked", strstr(text, "none of them") && !strstr(text, "Yes:"));
    check("no window opens in a test", mga2_renderer_ask(MGA2_VULKAN, NULL) == MGA2_START_CLOSE);
}

static void notice(void) {
    int shown = 0;
    check("none on a normal start", mga2_renderer_notice(1) == NULL);
    mga2_renderer_fell_back(MGA2_VULKAN);
    for (int i = 0; i < 5000; i++) shown += mga2_renderer_notice(i >= 100) != NULL;
    check("shown once for ten seconds", shown == 600);
    mga2_renderer_fell_back(MGA2_SOFTWARE);
    const char *text = mga2_renderer_notice(1);
    check("names Software", text && strstr(text, "using Software") != NULL);
}

static void switches(void) {
    check("off", !mga2_renderer_test_fails("d3d12-adapter"));
    _putenv("SR_TEST_RENDERER_FAILS=d3d12-adapter,vulkan-lost@2");
    check("first", mga2_renderer_test_fails("d3d12-adapter"));
    check("not part of a name", !mga2_renderer_test_fails("d3d12"));
    check("not another", !mga2_renderer_test_fails("vulkan-device"));
    check("picture 1", !mga2_renderer_test_lost("vulkan-lost"));
    check("picture 2", !mga2_renderer_test_lost("vulkan-lost"));
    check("picture 3", mga2_renderer_test_lost("vulkan-lost"));
    check("once", !mga2_renderer_test_lost("vulkan-lost"));
}

int main(void) {
    orders();
    faults();
    texts();
    notice();
    switches();
    if (!failures) puts("renderer start tests passed");
    return failures != 0;
}
