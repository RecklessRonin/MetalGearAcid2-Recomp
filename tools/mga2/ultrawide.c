/* The picture on wide screens. See ultrawide.h. */
#include "ultrawide.h"

#include "graphics_config.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PICTURE_SHAPE (480.0f / 272.0f)
#define WIDEST (32.0f / 9.0f)

#define TARGETS 8
#define VIDEO_MEMORY 0x001fffffu
#define SCREEN_SIZE 0x88000u        /* 512 by 272, four bytes each */

typedef struct {
    uint32_t address;
    int known, screen;              /* screen: it has been shown */
    int started;                    /* something was drawn since */
    float factor;
} Target;

static Target s_targets[TARGETS];
static Target *s_shown;             /* being shown, or NULL */
static int s_next;
static float s_window = 1.0f;       /* the factor for the window */
static int s_scene, s_wide;         /* in the picture being drawn; in the one before */

/* ---- the factor ---- */

void mga2_wide_window(int width, int height) {
    static float forced = -1;
    if (forced < 0) {               /* for tests: the shape of the screen, as 2.333 */
        const char *text = getenv("MGA2_WIDE_SHAPE");
        forced = text ? (float)atof(text) : 0;
    }
    float shape = forced > 0 ? forced : height > 0 ? (float)width / (float)height : 0;
    if (!sr_graphics_config_get()->ultrawide) shape = 0;
    if (shape > WIDEST) shape = WIDEST;
    /* 16:9 is itself a hair wider than the PSP's picture */
    s_window = shape > 16.0f / 9.0f + 0.01f ? PICTURE_SHAPE / shape : 1.0f;
}

float mga2_wide_factor(void) { return s_window; }

static int in_video_memory(uint32_t address) {
    return (address & 0x0fffffffu) >= 0x04000000u && (address & 0x0fffffffu) < 0x04800000u;
}

/* The target a picture is taken from. Part of the screen may be used, from any place in it. */
static Target *source_of(uint32_t address) {
    if (!in_video_memory(address)) return NULL;
    address &= VIDEO_MEMORY;
    for (int i = 0; i < TARGETS; i++) {
        Target *target = &s_targets[i];
        uint32_t size = target->screen ? SCREEN_SIZE : 1u;
        if (target->known && address >= target->address && address - target->address < size)
            return target;
    }
    return NULL;
}

static Target *find(uint32_t address) {
    address &= VIDEO_MEMORY;
    for (int i = 0; i < TARGETS; i++)
        if (s_targets[i].known && s_targets[i].address == address) return &s_targets[i];
    Target *target = &s_targets[s_next];
    for (int i = 0; i < TARGETS && target->screen; i++) {
        s_next = (s_next + 1) % TARGETS;
        target = &s_targets[s_next];
    }
    s_next = (s_next + 1) % TARGETS;
    memset(target, 0, sizeof(*target));
    target->address = address;
    target->known = 1;
    target->factor = 1.0f;
    return target;
}

float mga2_wide_draw(uint32_t address, int scene, uint32_t texture, int *whole) {
    Target *target = find(address);
    Target *source = texture ? source_of(texture) : NULL;
    *whole = source && source->factor < 1.0f;
    if (!target->screen) {
        /* a copy of the picture, to be blurred and put back */
        target->factor = *whole ? source->factor : 1.0f;
        *whole = 1;
        return 1.0f;
    }
    if (target == s_shown) return target->factor;
    if (scene) s_scene = 1;
    if (!target->started) {
        target->started = 1;
        target->factor = s_wide ? s_window : 1.0f;
    }
    return target->factor;
}

void mga2_wide_shown(uint32_t address) {
    Target *target = find(address);
    target->screen = 1;
    if (target->started) {
        s_wide = s_scene;
        s_scene = 0;
    }
    target->started = 0;
    s_shown = target;
}

void mga2_wide_done(void) { s_shown = NULL; }

float mga2_wide_shown_factor(void) { return s_shown ? s_shown->factor : 1.0f; }

int mga2_wide_width(int width, int height) {
    int wide = (int)lroundf((float)height * PICTURE_SHAPE / mga2_wide_shown_factor());
    return wide < width ? wide : width;
}

void mga2_wide_film(uint32_t address) {
    Target *target = find(address);
    target->factor = 1.0f;
    s_wide = s_scene = 0;
}

/* ---- flat points ---- */

#define AT(p, i) (*(float *)((char *)(p) + (size_t)(i) * (size_t)stride))

static int across(float a, float b) {
    return (a <= 0.0f && b >= 480.0f) || (b <= 0.0f && a >= 480.0f);
}

void mga2_wide_points(float *x, float *y, int stride, int count, int kind, int textured,
                      int clearing, float factor) {
    float left, right;
    int sprites = kind == 6, level = 1;
    if (count < 1 || factor >= 1.0f) return;
    left = right = AT(x, 0);
    for (int i = 0; i < count; i++) {
        if (AT(x, i) < left) left = AT(x, i);
        if (AT(x, i) > right) right = AT(x, i);
        if (sprites && AT(y, i) != AT(y, i & 1)) level = 0;     /* not one band of strips */
    }
    if (across(left, right) && (clearing || (!textured && (!sprites || level)))) return;
    for (int i = 0; i < count; i++) {
        if (sprites && !textured && !(i & 1) && i + 1 < count && across(AT(x, i), AT(x, i + 1))) {
            i++;
            continue;
        }
        AT(x, i) = mga2_wide_x(AT(x, i), factor);
    }
}
