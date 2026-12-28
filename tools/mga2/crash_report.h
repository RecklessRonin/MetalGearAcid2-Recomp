#ifndef MGA2_CRASH_REPORT_H
#define MGA2_CRASH_REPORT_H

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

/* When the game stops with a fault, a short text and a memory dump of the threads' stacks are
 * left in "Crash reports" beside the program. They stay on the player's PC. Nothing is written
 * unless this has been turned on, which starting the game normally does. */
void mga2_crash_report_enable(void);
void mga2_crash_report_write(EXCEPTION_POINTERS *exception);
/* The same for an end that the program chose because it could not go on: abort(), or `code` other
 * than 0. Does not return. */
__declspec(noreturn) void mga2_stopped(int code);
/* What the player is told instead of "stopped because of a fault", where more is known. */
void mga2_crash_report_about(const char *message);
/* Whether this is a player's start, who is told things in a window. */
int mga2_crash_report_tells(void);
/* For tests: another folder, and no message. */
void mga2_crash_report_quiet(const char *folder);

#endif
