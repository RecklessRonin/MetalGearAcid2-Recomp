/* A settings file with a mistake loses that line and nothing else, and stays as it is. */
#include "graphics_config.h"
#include "input_config.h"
#include "settings_path.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

static int failures;

static void check(const char *what, int ok) {
    if (ok) return;
    fprintf(stderr, "FAIL: %s\n", what);
    failures++;
}

static int parse(void *config, const char *text, char *error, size_t size) {
    return sr_graphics_config_parse((SrGraphicsConfig *)config, text, error, size);
}

/* Names a line that is not there. */
static int parse_wrong(void *config, const char *text, char *error, size_t size) {
    (void)config, (void)text;
    snprintf(error, size, "line 9: no such line");
    return 0;
}

static SrGraphicsConfig config;

static int read_text(const char *source, size_t length) {
    char *text = (char *)malloc(length + 1);
    memcpy(text, source, length);
    text[length] = 0;
    sr_graphics_config_defaults(&config);
    int mistakes = sr_settings_read_lines(
        "graphics.ini", text, length, &config, sizeof(config), parse);
    free(text);
    return mistakes;
}

static int read_lines(const char *source) { return read_text(source, strlen(source)); }

static void lines(void) {
    SrGraphicsConfig usual;
    char junk[1000], many[2000] = "";
    sr_graphics_config_defaults(&usual);
    check("no mistake", read_lines("volume = 40\n") == 0 && config.volume == 40);
    check("one value", read_lines("volume = 40\nanti_aliasing = smoo\ninternal_resolution = 5\n") == 1 &&
          config.volume == 40 && config.anti_aliasing == usual.anti_aliasing &&
          config.internal_resolution == 5);
    check("one name", read_lines("volum = 40\n\n\nfullscreen = on") == 1 &&
          config.volume == usual.volume && config.fullscreen == 1);
    check("first, last and no sign", read_lines("hello\r\n\r\nvolume = 7\r\nhide_dial") == 2 &&
          config.volume == 7);
    /* The parsers count an empty start of the file as one line, and no other empty lines. */
    check("lines 1 and 2", read_lines("hello\nworld\nvolume = 7\nfullscreen = on\n") == 2 &&
          config.volume == 7 && config.fullscreen == 1);
    check("lines 1 and 5", read_lines("hello\nvolume = 7\nfullscreen = on\nhide_dial = on\nworld\n"
                                      "internal_resolution = 5\n") == 2 &&
          config.volume == 7 && config.fullscreen == 1 && config.hide_dial == 1 &&
          config.internal_resolution == 5);
    check("empty lines first", read_lines("\r\n\r\nhello\r\nvolume = 7\r\nworld\r\nfullscreen = on\r\n") == 2 &&
          config.volume == 7 && config.fullscreen == 1);
    check("one empty line first", read_lines("\nhello\nvolume = 7\n") == 1 && config.volume == 7);
    check("a mark and a mistake", read_lines("\xef\xbb\xbfhello\nworld\nvolume = 7\n") == 2 &&
          config.volume == 7);
    check("a mark and an empty line", read_lines("\xef\xbb\xbf\n\nhello\nvolume = 7\n") == 1 &&
          config.volume == 7);
    check("said twice", read_lines("volume = 7\nvolume = 9\n") == 1 && config.volume == 7);
    check("a mark at the start", read_lines("\xef\xbb\xbfvolume = 7\n") == 0 && config.volume == 7);
    memset(junk, 'x', sizeof(junk));
    memcpy(junk + sizeof(junk) - 12, "\nvolume = 7\n", 12);
    check("a line without end", read_text(junk, sizeof(junk)) == 1 && config.volume == 7);
    memset(junk, 0, sizeof(junk));
    check("only zeros", read_text(junk, sizeof(junk)) > 0 && !memcmp(&config, &usual, sizeof(usual)));
    for (int i = 0; i < 100; i++) strcat(many, "who knows\n");
    strcat(many, "volume = 7\n");
    check("another kind of file", read_lines(many) > 0 && !memcmp(&config, &usual, sizeof(usual)));
    char two[] = "volume = 7\nvolume = 8\n";
    check("nothing to take out", sr_settings_read_lines("graphics.ini", two, strlen(two), &config,
          sizeof(config), parse_wrong) > 0 && !strcmp(two, "volume = 7\nvolume = 8\n"));
    check("no file", sr_settings_read_lines("graphics.ini", NULL, 0, &config, sizeof(config), parse) > 0 &&
          !memcmp(&config, &usual, sizeof(usual)));
}

static void put(const char *name, const char *text) {
    FILE *file = fopen(name, "wb");
    if (!file) exit(1);
    fputs(text, file);
    fclose(file);
}

static int same(const char *name, const char *text) {
    char found[1000];
    FILE *file = fopen(name, "rb");
    if (!file) return 0;
    found[fread(found, 1, sizeof(found) - 1, file)] = 0;
    fclose(file);
    return !strcmp(found, text);
}

/* The two files as the game reads them, with the version line that has old files rewritten. */
static void files(void) {
    static const char graphics[] = "# mine\nrenderer = vulcan\n\nvolume = 40\n";
    static const char keys[] =
        "# KZL input config v4\nkeyboard.cross = J\nkeyboard.circel = K\ncontrols.rumble = 9\n";
    char folder[MAX_PATH], one[MAX_PATH + 20], two[MAX_PATH + 20], error[256];
    int shown = 0;
    GetTempPathA(sizeof(folder), folder);
    snprintf(folder + strlen(folder), 40, "mga2-mistakes-%lu", GetCurrentProcessId());
    CreateDirectoryA(folder, NULL);
    snprintf(one, sizeof(one), "%s\\graphics.ini", folder);
    snprintf(two, sizeof(two), "%s\\input.ini", folder);
    put(one, graphics);
    put(two, keys);
    _putenv_s("SR_SETTINGS_DIR", folder);
    _putenv_s("SR_GRAPHICS_CONFIG", "");
    _putenv_s("SR_INPUT_CONFIG", "");
    check("graphics.ini starts", sr_graphics_config_init() && !sr_graphics_config_first_run());
    check("the rest of it counts", sr_graphics_config_get()->volume == 40);
    check("no renderer was chosen",
          sr_graphics_config_get()->renderer == SR_GRAPHICS_RENDERER_AUTO);
    check("its line is named", strstr(sr_settings_notice(1), "Line 2 of graphics.ini") != NULL);
    check("input.ini starts", sr_input_init());
    check("its good line counts", sr_input_config_get()->keyboard[SR_INPUT_CROSS].values[0] == 'J');
    check("both stay as they were", same(one, graphics) && same(two, keys));
    check("two files", strstr(sr_settings_notice(0), "mga2-log.txt") != NULL);
    for (int i = 0; i < 2000; i++) shown += sr_settings_notice(0) != NULL;
    check("said once", shown == 599);
    check("saving writes a good file", sr_graphics_config_save(sr_graphics_config_get(), error, sizeof(error)) &&
          !same(one, graphics));
    DeleteFileA(one);
    DeleteFileA(two);
    RemoveDirectoryA(folder);
}

int main(void) {
    check("nothing to say", sr_settings_notice(1) == NULL);
    files();
    lines();
    if (failures) return 1;
    puts("settings mistakes tests passed");
    return 0;
}
