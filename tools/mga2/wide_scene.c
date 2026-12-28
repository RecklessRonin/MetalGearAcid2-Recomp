/* More of the scene on wide screens: what the game leaves out beside its picture.
 *
 * These take the place of the game's own functions of the same names, which become f_X_game
 * (wrap_functions.py reads the list below). They are compiled with the game's code, on the
 * player's PC too, so of the program they may only use what is in player/runtime_exports.def.
 *
 * The four routines that decide what is left out are widened: one is given a box, one a point,
 * one works out where a point is on the screen and says whether it can be seen, and one is given
 * the box of a character or of one of its parts. What is written beside a character is kept
 * inside the old picture and cut at its edges, so that is widened too. */
#include "recomp.h"
#include "ultrawide.h"

#include <math.h>
#include <string.h>

#define VIEWS 0x08ab3800u           /* four of them */
#define VIEW_SIZE 0x2f0u
#define VIEW_MATRIX 0xc0u           /* from the world to the picture */
#define VIEW_FLAGS 0x1ccu           /* bit 0: in use */

void f_0881242c_game(CpuState *s);
void f_0886f158_game(CpuState *s);
void f_088738ec_game(CpuState *s);
void f_08873114_game(CpuState *s);
void f_088ac824_game(CpuState *s);
void f_088ac938_game(CpuState *s);
void f_088b3724_game(CpuState *s);
void f_088b6a14_game(CpuState *s);
void f_0881242c(CpuState *s);
void f_0886f158(CpuState *s);
void f_088738ec(CpuState *s);
void f_08873114(CpuState *s);
void f_088ac824(CpuState *s);
void f_088ac938(CpuState *s);
void f_088b3724(CpuState *s);
void f_088b6a14(CpuState *s);

static void wrf(uint32_t address, float value) {
    uint32_t bits;
    memcpy(&bits, &value, 4);
    MEM_W32(address, bits);
}

static float rdf(uint32_t address) {
    uint32_t bits = MEM_R32(address);
    float value;
    memcpy(&value, &bits, 4);
    return value;
}

/* Which sides of the widened picture a point is beyond. */
static int beyond(const float m[16], const float p[4]) {
    float at[4];
    for (int i = 0; i < 4; i++)
        at[i] = m[i] * p[0] + m[4 + i] * p[1] + m[8 + i] * p[2] + m[12 + i] * p[3];
    float edge = fabsf(at[3]), side = edge / mga2_wide_factor();
    return (at[0] > side) | (at[1] > edge) << 1 | (at[2] > edge) << 2 |
           (at[0] < -side) << 3 | (at[1] < -edge) << 4 | (at[2] < -edge) << 5;
}

/* Where a box or a point is out of view: a bit for each of the four views. Both routines count
 * a view that is not asked about, or not in use, as out of view. */
static uint32_t unseen(uint32_t views, uint32_t model, const float (*points)[4], int count) {
    uint32_t out = 0;
    for (uint32_t v = 0; v < 4; v++) {
        uint32_t view = VIEWS + v * VIEW_SIZE;
        float world[16], m[16];
        int sides = 0x3f;
        if (!(views >> v & 1u) || !(MEM_R32(view + VIEW_FLAGS) & 1u)) {
            out |= 1u << v;
            continue;
        }
        for (uint32_t i = 0; i < 16; i++) world[i] = rdf(view + VIEW_MATRIX + i * 4u);
        if (model)
            for (uint32_t c = 0; c < 4; c++)
                for (uint32_t r = 0; r < 4; r++) {
                    m[c * 4 + r] = 0;
                    for (uint32_t j = 0; j < 4; j++)
                        m[c * 4 + r] += world[j * 4 + r] * rdf(model + (c * 4u + j) * 4u);
                }
        else
            memcpy(m, world, sizeof(m));
        for (int i = 0; i < count && sides; i++) sides &= beyond(m, points[i]);
        if (sides) out |= 1u << v;
    }
    return out;
}

void f_088ac938(CpuState *s) {
    float corners[8][4];
    if (mga2_wide_factor() >= 1.0f) {
        f_088ac938_game(s);
        return;
    }
    for (uint32_t i = 0; i < 8; i++) {
        for (uint32_t j = 0; j < 3; j++)
            corners[i][j] = rdf((i >> j & 1u ? s->r[5] : s->r[6]) + j * 4u);
        corners[i][3] = 1.0f;
    }
    uint32_t out = unseen(s->r[7], s->r[4], corners, 8);
    s->r[2] = out == 0xfu ? 0xffffffffu : out;
}

void f_088ac824(CpuState *s) {
    float point[1][4];
    if (mga2_wide_factor() >= 1.0f) {
        f_088ac824_game(s);
        return;
    }
    for (uint32_t j = 0; j < 4; j++) point[0][j] = rdf(s->r[4] + j * 4u);
    s->r[2] = unseen(s->r[5] ? s->r[5] : 1u, 0, point, 1);
}

#define NAME_WIDTH 32.0f
#define NAME_LAYOUT 0x40u
#define LAYOUT_LIST 0xa0u           /* what draws it; the size of the picture is second */
#define LIST_SIZE 0x0cu
#define CUT_RIGHT 0x08a7e470u       /* flat pictures are cut at these */
#define CUT_LEFT 0x08a7e474u
#define NAMES 64

static uint32_t s_names[NAMES];     /* where the lists of the characters' numbers give the size */
static int s_next_name;

static int is_name(uint32_t command) {
    for (int i = 0; i < NAMES; i++)
        if (s_names[i] == command) return 1;
    return 0;
}

static int in_memory(uint32_t address) {
    return address >= 0x08800000u && address < 0x09fff000u && !(address & 3u);
}

static void note_name(uint32_t name) {
    uint32_t at = in_memory(name) ? MEM_R32(name + NAME_LAYOUT) : 0;
    at = in_memory(at) ? MEM_R32(at + LAYOUT_LIST) : 0;
    if (!in_memory(at) || is_name(at + LIST_SIZE)) return;
    s_names[s_next_name] = at + LIST_SIZE;
    s_next_name = (s_next_name + 1) % NAMES;
}

/* The size of the picture for the flat things that follow. Those beside characters may be
 * drawn beside the old picture; others are not, as some wait there to slide in. */
void f_088b6a14(CpuState *s) {
    uint32_t command = s->r[4];
    f_088b6a14_game(s);
    if (mga2_wide_factor() >= 1.0f || !is_name(command)) return;
    if (rdf(command + 4u) != 0.0f || rdf(command + 12u) != 480.0f) return;
    wrf(CUT_LEFT, 240.0f - 240.0f / mga2_wide_factor());
    wrf(CUT_RIGHT, 240.0f + 240.0f / mga2_wide_factor());
}

/* Whether a character's face and numbers fit at a place on the screen. Places are tried around
 * the character, and a corner is used when none fits. */
void f_0886f158(CpuState *s) {
    uint32_t place = s->r[4], x = MEM_R32(place);
    float factor = mga2_wide_factor(), at = rdf(place), left = 240.0f - 240.0f / factor;
    if (factor < 1.0f) note_name(s->r[21]);
    if (factor < 1.0f && at >= left && at + NAME_WIDTH <= 480.0f - left)
        MEM_W32(place, 0x43000000u);    /* 128: in the picture, so only y decides */
    f_0886f158_game(s);
    MEM_W32(place, x);
}

#define LABEL_MOVED 0x08873944u     /* where a label asks for its place, and goes on */
#define LABEL_MADE 0x08873accu
#define LABEL_WIDTH 96.0f

static uint32_t s_label;            /* the label that asked last, or 0 */
static float s_label_x;             /* where it belongs */

void f_0881242c(CpuState *s) {
    float point[1][4];
    uint32_t out = s->r[4], from = s->r[31], owner = s->r[16];
    for (uint32_t j = 0; j < 3; j++) point[0][j] = rdf(s->r[5] + j * 4u);
    point[0][3] = 1.0f;
    f_0881242c_game(s);
    if (mga2_wide_factor() >= 1.0f) return;
    if (!s->r[2]) s->r[2] = !(unseen(1u, 0, point, 1) & 1u);
    if (from == LABEL_MOVED || from == LABEL_MADE) {
        s_label = owner + 0x40u;
        s_label_x = rdf(out) + rdf(owner + 0x330u);
    }
}

/* The place a label is given, unless the game had to move it to keep it in the old picture. */
static uint32_t label_x(uint32_t label, uint32_t x) {
    float left = 240.0f - 240.0f / mga2_wide_factor(), right = 480.0f - left - LABEL_WIDTH;
    if (mga2_wide_factor() >= 1.0f || label != s_label) return x;
    s_label = 0;
    if (s_label_x >= 0.0f && s_label_x + LABEL_WIDTH <= 480.0f) return x;
    return (uint32_t)(int32_t)(s_label_x < left ? left : s_label_x > right ? right : s_label_x);
}

void f_088738ec(CpuState *s) {
    s->r[5] = label_x(s->r[4], s->r[5]);
    f_088738ec_game(s);
}

void f_08873114(CpuState *s) {
    s->r[7] = label_x(s->r[4], s->r[7]);
    f_08873114_game(s);
}

/* The matrix, from the box to the picture, is in the vector registers: every fourth number
 * from 112 makes x. The answer is 2 for a box out of view. Only that answer is asked for
 * again, with x drawn in as the picture is; the others also say what has to be clipped. */
void f_088b3724(CpuState *s) {
    uint32_t r[4];
    float x[4];
    memcpy(r, &s->r[4], sizeof(r));
    f_088b3724_game(s);
    if (mga2_wide_factor() >= 1.0f || s->r[2] != 2u) return;
    memcpy(&s->r[4], r, sizeof(r));
    for (int i = 0; i < 4; i++) {
        x[i] = s->v[112 + i * 4];
        s->v[112 + i * 4] = x[i] * mga2_wide_factor();
    }
    f_088b3724_game(s);
    for (int i = 0; i < 4; i++) s->v[112 + i * 4] = x[i];
}
