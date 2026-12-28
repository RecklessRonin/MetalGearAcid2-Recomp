#ifndef MGA2_RENDERER_START_H
#define MGA2_RENDERER_START_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Which renderer to start, what to do when it cannot, and what the player is told. The numbers
 * are those of graphics_config.h. */
enum { MGA2_AUTOMATIC, MGA2_D3D12, MGA2_SOFTWARE, MGA2_VULKAN, MGA2_RENDERERS };

/* What to try for a choice, in order; returns how many. A choice of the player is tried alone.
 * What this program was built without is left out. */
int mga2_renderer_order(int choice, int with_d3d12, int with_vulkan, int order[3]);

/* The first thing that went wrong since the last start, for the message. Also written to the log. */
#if defined(__clang__)
__attribute__((format(printf, 1, 2)))
#endif
void mga2_renderer_fault(const char *format, ...);
void mga2_renderer_clear_fault(void);
const char *mga2_renderer_last_fault(void);

/* For tests: whether SR_TEST_RENDERER_FAILS, a list with commas, names this step. */
int mga2_renderer_test_fails(const char *step);
/* The same for a device that is lost in play: "d3d12-lost@600" is after 600 pictures. */
int mga2_renderer_test_lost(const char *step);

const char *mga2_renderer_title(int renderer);
/* `choice` could not start, for a reason that may be NULL. Of an automatic start nothing did. */
void mga2_renderer_failed_text(int choice, const char *why, char *text, size_t size);
enum { MGA2_START_CLOSE, MGA2_START_AUTOMATIC, MGA2_START_SETTINGS };
/* Tell the player and ask what to do. Closes without a question unless
 * a player started the game. */
int mga2_renderer_ask(int choice, const char *why);

/* An automatic start ended with this renderer and not the first: said once, in the game. */
void mga2_renderer_fell_back(int renderer);
/* The line to draw now or NULL. Call once for each picture; it starts at the title. */
const char *mga2_renderer_notice(int at_title);

/* The graphics driver stopped or was replaced while playing: say so, and end the program. */
#ifndef __cplusplus
__declspec(noreturn)
#endif
void mga2_renderer_lost(int renderer);

#ifdef __cplusplus
}
#endif

#endif
