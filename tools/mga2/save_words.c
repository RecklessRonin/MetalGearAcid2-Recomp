/* Messages about saving. See save_words.h. */
#include "save_words.h"

#include "graphics_config.h"
#include "recomp.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

#define WORD "Memory Stick"
#define TEXT_MAX 256
#define PLACE 0x083f0000u           /* for our text: kernel memory, which no game code uses */
#define SHOWN 210                   /* pictures */

typedef struct {
    const char *start;              /* of the game's text, enough to know it by */
    int from_line;                  /* the game's lines from here on are kept */
    const char *text;
} Words;

static const Words s_words[] = {
    {"Checking Memory", -1, "Checking your save data...\n"},
    {"The Memory Stick", 1, "The save folder cannot be used.\n"},
    {"Insufficient space", 1, "Not enough space for save data.\n"},
    {"Delete data on", 1, "Delete some of your save data\n"},
    /* the first game: see first_game.h */
    {"One card and 1/100th", -1,
     "Did you play the first \"Metal Gear Acid\"?\nThen take one of its cards with you,\n"
     "and some PTS to spend.\n"},
    {"Insert a Memory", -1, "I played the first\n\"Metal Gear Acid\".\nShow me the cards!\n"},
    {"The game will begin without", -1, "Start without a card\nfrom the first\n\"Metal Gear Acid\"?\n"},
    {"\"Metal Gear Acid\" data was", -1, "Welcome back!\nThese are the cards.\nChoose one to keep.\n"},
    {"Do you want to transfer", -1, "Do you want this card?\n"},
    {"Card transfer complete", -1, "The card is yours.\n"},
    /* what the SYSTEM menu says about its SAVE */
    {"Abort the current mission", -1, "Save, and go back to the title.\n"},
};
static const char s_automatic[] =
    "This game saves automatically.\nDo not close it while you\nsee this icon.\n";

static int s_shown, s_at_start, s_our_start;    /* s_our_start: until the next real message */

static const char *past_colour(const char *text) {      /* a colour may be in front of a text */
    while ((unsigned char)*text >= 0x80) text++;
    return text;
}

const char *mga2_save_words(const char *text, int autosave, char *out, int size) {
    text = past_colour(text);
    if (!strstr(text, WORD) && !strstr(text, "ransfer") && strncmp(text, "Abort", 5)) return NULL;
    for (size_t i = 0; i < sizeof(s_words) / sizeof(s_words[0]); i++) {
        const Words *words = &s_words[i];
        if (strncmp(text, words->start, strlen(words->start))) continue;
        const char *rest = "";
        for (int line = 0; line < words->from_line; line++) {
            text = strchr(text, '\n');
            if (!text) return NULL;
            rest = ++text;
        }
        if (!i && autosave) return s_automatic;
        snprintf(out, (size_t)size, "%s%s", words->text, rest);
        return out;
    }
    return NULL;
}

void f_088a2d00_game(CpuState *s);
/* The game's routine that draws a text into a picture: a text box, then the text. */
void f_088a2d00(CpuState *s) {
    static char ours[TEXT_MAX];
    uint32_t at = s->r[5];
    if (at >= 0x08800000u && at < 0x0a000000u - TEXT_MAX) {
        const char *text = (const char *)g_mem + (at - 0x08000000u);
        if (memchr(text, 0, TEXT_MAX)) {
            const SrGraphicsConfig *graphics = sr_graphics_config_get();
            const char *words = mga2_save_words(text, graphics && graphics->autosave, ours,
                                                sizeof(ours));
            if (words) {
                memcpy(g_mem + (PLACE - 0x08000000u), words, strlen(words) + 1);
                s->r[5] = PLACE;
            }
            const char *letters = past_colour(text);
            int at_start = words == s_automatic, dots = !letters[strspn(letters, ". \n")];
            if (!dots) s_our_start = at_start;
            /* The game's dots for "still checking" would land between our lines. */
            if (dots && s_our_start) {
                memcpy(g_mem + (PLACE - 0x08000000u), " ", 2);
                s->r[5] = PLACE;
                if (s_shown < 45) s_shown = 45;
            }
            /* Something else to read is made a moment before the message goes. */
            if (s_at_start && !at_start && s_shown < 45) s_shown = 45;
            s_at_start = at_start;
        }
    }
    f_088a2d00_game(s);
}

void mga2_save_icon_show(void) {
    s_shown = SHOWN;
}

/* An arrow into a tray, drawn for this. A bit for each dot. */
static const uint16_t s_picture[14] = {
    0x0300, 0x0300, 0x0300, 0x0300, 0x0fc0, 0x0780, 0x0300,
    0x3003, 0x3003, 0x3003, 0x3003, 0x3fff, 0x3fff, 0x0000};

int mga2_save_icon_step(void) {
    static int beat;
    if (s_shown) s_shown--;
    else if (!s_at_start) return 0;
    beat++;
    const float x = 446, y = 226, dot = 1.25f;
    ui_box(x - 4, y - 4, x + 22, y + 22, UI_BLACK);
    ui_box(x - 3, y - 3, x + 21, y + 21, beat / 20 % 2 ? 0xff20b8c8u : UI_YELLOW);
    for (int row = 0; row < 14; row++)
        for (int column = 0; column < 14; column++)
            if (s_picture[row] >> (13 - column) & 1)
                ui_box(x + (float)column * dot, y + 1 + (float)row * dot,
                       x + (float)(column + 1) * dot, y + 1 + (float)(row + 1) * dot, UI_BLACK);
    return 1;
}
