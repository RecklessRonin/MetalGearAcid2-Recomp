#ifndef MGA2_EASY_START_H
#define MGA2_EASY_START_H

#define MGA2_LOG_FILE "mga2-log.txt"            /* messages of this run, beside the program */
#define MGA2_LOG_BEFORE "mga2-log-before.txt"   /* and of the one before */

/* Starting mga2.exe on its own, without the batch file: Steam and Proton start a program, not a
 * batch file. Finds the disc image and the saves beside the program, as the batch file does. */

/* What to run when the program was given no arguments. Fills in PSP_ISO and SR_MEMSTICK where
 * they are missing, for the two ways of starting the game that need them. `argument` is the first
 * one or NULL; the result replaces it. */
const char *mga2_easy_start(const char *argument);

/* Whether a file can be made in a folder. */
int mga2_can_save_in(const char *folder);

/* Look for the disc image in a given folder. `iso_size` is what the right disc image has. */
int mga2_easy_start_find_iso(const char *folder, long long iso_size, char *path, int path_size);

#endif
