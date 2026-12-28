/* The wide picture: its factor, which pictures get it, flat points and what the game leaves out. */
#include "ultrawide.h"

#include "graphics_config.h"
#include "recomp.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint8_t *g_mem, g_scratchpad[0x4000];
int g_sr_gpu_vram_read_watch, g_sr_gpu_vram_write_watch;
static int failures, original_calls;
static CpuState cpu;
static SrGraphicsConfig config;

const SrGraphicsConfig *sr_graphics_config_get(void) { return &config; }
void sr_oor(uint32_t a, uint32_t v, int store) { (void)a; (void)v; (void)store; }
void sr_gpu_vram_read(uint32_t a, uint32_t n) { (void)a; (void)n; }
void sr_gpu_vram_prepare_read(uint32_t a, uint32_t n) { (void)a; (void)n; }
void sr_gpu_vram_prepare_write(uint32_t a, uint32_t n) { (void)a; (void)n; }
void sr_gpu_vram_dirty(uint32_t a, uint32_t n) { (void)a; (void)n; }

void f_0881242c_game(CpuState *s) { original_calls++; s->r[2] = 0; }
void f_088738ec_game(CpuState *s) { (void)s; }
void f_088b6a14_game(CpuState *s) { (void)s; }
/* the game's own rule, for x */
void f_0886f158_game(CpuState *s) {
    float x;
    memcpy(&x, g_mem + (s->r[4] - 0x08000000u), 4);
    s->r[2] = x >= 0 && x + 32 <= 480;
}
void f_08873114_game(CpuState *s) { (void)s; }
void f_088ac824_game(CpuState *s) { original_calls++; s->r[2] = 77; }
void f_088ac938_game(CpuState *s) { original_calls++; s->r[2] = 77; }
/* a box that is one point, at x 1 of the matrix: 2 when it is beside the picture */
void f_088b3724_game(CpuState *s) {
    original_calls++;
    s->r[2] = s->r[4] != 5 || fabsf(s->v[112] + s->v[124]) > s->v[127] ? 2 : 0;
    s->r[4] = 0;
}
void f_0881242c(CpuState *s);
void f_0886f158(CpuState *s);
void f_088738ec(CpuState *s);
void f_08873114(CpuState *s);
void f_088ac824(CpuState *s);
void f_088ac938(CpuState *s);
void f_088b3724(CpuState *s);
void f_088b6a14(CpuState *s);

static void wr(uint32_t a, uint32_t v) { memcpy(g_mem + (a - 0x08000000u), &v, 4); }
static void wrf(uint32_t a, float v) { memcpy(g_mem + (a - 0x08000000u), &v, 4); }

static void check(const char *what, double got, double expected) {
    if (fabs(got - expected) < 0.01) return;
    fprintf(stderr, "FAIL: %s: got %g, expected %g\n", what, got, expected);
    failures++;
}

typedef struct { float x, y; } P;

#define VIEW 0x08ab3800u
#define MODEL 0x08900000u
#define LOW 0x08900100u
#define HIGH 0x08900110u
#define OUT 0x08900120u
#define PLACE 0x08900130u
#define LABEL 0x08901000u
#define LIST 0x08903000u

/* A box one across whose middle is at x, seen with w = 1. */
static uint32_t box(float x) {
    for (uint32_t i = 0; i < 3; i++) {
        wrf(LOW + i * 4, (i ? 0 : x) - 0.05f);
        wrf(HIGH + i * 4, (i ? 0 : x) + 0.05f);
    }
    cpu.r[4] = MODEL; cpu.r[5] = LOW; cpu.r[6] = HIGH; cpu.r[7] = 1;
    f_088ac938(&cpu);
    return cpu.r[2];
}

static uint32_t point(float x) {
    wrf(OUT, x); wrf(OUT + 4, 0); wrf(OUT + 8, 0); wrf(OUT + 12, 1);
    cpu.r[4] = OUT; cpu.r[5] = 1;
    f_088ac824(&cpu);
    return cpu.r[2];
}

/* Where a label ends up that belongs at x and was put at 384 or 0 by the game. */
static int label(float x) {
    wrf(PLACE, x); wrf(LABEL + 0x330, 0);
    cpu.r[4] = PLACE; cpu.r[5] = OUT; cpu.r[16] = LABEL; cpu.r[31] = 0x08873944u;
    f_0881242c(&cpu);
    cpu.r[31] = 0;
    cpu.r[4] = LABEL + 0x40; cpu.r[5] = x < 0 ? 0 : x > 384 ? 384 : (uint32_t)x;
    f_088738ec(&cpu);
    return (int)cpu.r[5];
}

static float word(uint32_t a) {
    float value;
    memcpy(&value, g_mem + (a - 0x08000000u), 4);
    return value;
}

static uint32_t fits(float x) {
    cpu.r[21] = LABEL;
    wrf(PLACE, x);
    cpu.r[4] = PLACE;
    f_0886f158(&cpu);
    return cpu.r[2];
}

static uint32_t part(float x) {
    cpu.v[112] = 0.5f; cpu.v[124] = x - 0.5f; cpu.v[127] = 1;
    cpu.r[4] = 5;
    f_088b3724(&cpu);
    return cpu.r[2];
}

int main(void) {
    int whole;
    const float shape = 480.0f / 272.0f, k21 = shape / (3440.0f / 1440.0f);
    g_mem = (uint8_t *)calloc(1, 0x02000000u);
    if (!g_mem) return 2;

    /* the factor */
    config.ultrawide = 1;
    mga2_wide_window(1920, 1080);
    check("16:9", mga2_wide_factor(), 1);
    mga2_wide_window(1280, 800);
    check("16:10", mga2_wide_factor(), 1);
    mga2_wide_window(0, 0);
    check("no window", mga2_wide_factor(), 1);
    mga2_wide_window(5120, 1440);
    check("32:9", mga2_wide_factor(), shape / (32.0f / 9.0f));
    mga2_wide_window(9000, 1000);
    check("no wider than 32:9", mga2_wide_factor(), shape / (32.0f / 9.0f));
    config.ultrawide = 0;
    mga2_wide_window(3440, 1440);
    check("switched off", mga2_wide_factor(), 1);
    config.ultrawide = 1;
    mga2_wide_window(3440, 1440);
    check("21:9", mga2_wide_factor(), k21);

    /* which pictures: two of them in turn, the first scene is only known of afterwards */
    mga2_wide_shown(0x04000000u); mga2_wide_done();
    mga2_wide_shown(0x04088000u); mga2_wide_done();
    check("menu", mga2_wide_draw(0x04000000u, 0, 0, &whole), 1);
    check("scene starts", mga2_wide_draw(0x04000000u, 1, 0, &whole), 1);
    mga2_wide_shown(0x04000000u);
    check("first shown as before", mga2_wide_shown_factor(), 1);
    mga2_wide_done();
    check("next is wide", mga2_wide_draw(0x44088000u, 0, 0, &whole), k21);
    mga2_wide_draw(0x04088000u, 1, 0, &whole);
    /* a copy for an effect, and back again */
    check("copy is made as it is", mga2_wide_draw(0x04110000u, 0, 0x04088100u, &whole), 1);
    check("copy is whole", whole, 1);
    check("put back", mga2_wide_draw(0x04088000u, 0, 0x04110000u, &whole), k21);
    check("put back whole", whole, 1);
    mga2_wide_draw(0x04088000u, 0, 0x08900000u, &whole);
    check("a picture of its own", whole, 0);
    mga2_wide_shown(0x04088000u);
    check("shown wide", mga2_wide_shown_factor(), k21);
    check("fills the window", mga2_wide_width(3440, 1440), 3440);
    check("our menu over it", mga2_wide_draw(0x04088000u, 0, 0, &whole), k21);
    mga2_wide_done();
    mga2_wide_shown(0x04088000u);
    check("shown again", mga2_wide_shown_factor(), k21);
    mga2_wide_done();
    check("still a scene", mga2_wide_draw(0x04000000u, 0, 0, &whole), k21);
    mga2_wide_film(0x04088000u);
    mga2_wide_shown(0x04088000u);
    check("film", mga2_wide_shown_factor(), 1);
    mga2_wide_done();

    /* flat points */
    P sprite[4] = {{0, 0}, {480, 272}, {100, 10}, {200, 20}};
    mga2_wide_points(&sprite[0].x, &sprite[0].y, sizeof(P), 4, 6, 0, 0, 0.5f);
    check("shade, left", sprite[0].x, 0);
    check("shade, right", sprite[1].x, 480);
    check("panel, left", sprite[2].x, 170);
    check("panel, right", sprite[3].x, 220);
    check("down is kept", sprite[3].y, 20);
    P picture[2] = {{0, 0}, {480, 272}};
    mga2_wide_points(&picture[0].x, &picture[0].y, sizeof(P), 2, 6, 1, 0, 0.5f);
    check("picture keeps its shape", picture[0].x, 120);
    P strips[4] = {{0, 0}, {240, 272}, {240, 0}, {480, 272}};
    mga2_wide_points(&strips[0].x, &strips[0].y, sizeof(P), 4, 6, 0, 0, 0.5f);
    check("strips cover everything", strips[1].x, 240);
    check("strips, right", strips[3].x, 480);
    P clear[4] = {{0, 0}, {64, 272}, {64, 0}, {480, 100}};
    mga2_wide_points(&clear[0].x, &clear[0].y, sizeof(P), 4, 6, 0, 1, 0.5f);
    check("clearing", clear[1].x, 64);
    P edge[2] = {{0, 0}, {90, 20}};
    mga2_wide_points(&edge[0].x, &edge[0].y, sizeof(P), 2, 6, 0, 0, 0.5f);
    check("at one edge only", edge[0].x, 120);

    /* what is left out: a view that keeps the world as it is */
    for (uint32_t i = 0; i < 16; i += 5) {
        wrf(VIEW + 0xc0 + i * 4, 1);
        wrf(MODEL + i * 4, 1);
    }
    wr(VIEW + 0x1cc, 1);
    float edge_at = 1 / k21;
    check("box in the middle", box(0) & 1, 0);
    check("box in the gained part", box(1.2f) & 1, 0);
    check("box on the left", box(-1.2f) & 1, 0);
    check("box across the new edge", box(edge_at) & 1, 0);
    check("box beyond", box(edge_at + 0.1f), 0xffffffffu);
    check("point gained", point(1.2f), 0xe);
    check("point beyond", point(-edge_at - 0.1f), 0xf);
    wrf(OUT, 1.2f);
    cpu.r[5] = OUT;
    f_0881242c(&cpu);
    check("label gained", cpu.r[2], 1);
    wrf(OUT, -edge_at - 0.1f);
    f_0881242c(&cpu);
    check("label beyond", cpu.r[2], 0);
    check("numbers in the picture", fits(100), 1);
    check("numbers gained", fits(-40), 1);
    float kept;
    memcpy(&kept, g_mem + (PLACE - 0x08000000u), 4);
    check("their place is kept", kept, -40);
    check("numbers gained on the right", fits(470), 1);
    check("numbers beyond", fits(240 + 240 * edge_at - 20), 0);
    check("numbers beyond, left", fits(230 - 240 * edge_at), 0);
    /* what is drawn beside a character is not cut, what belongs to others is */
    wr(LABEL + 0x40, 0x08902000u); wr(0x08902000u + 0xa0, LIST);
    for (uint32_t i = 0; i < 2; i++) {
        wrf(LIST + 0x10 + i * 0x100, 0);
        wrf(LIST + 0x18 + i * 0x100, 480);
    }
    fits(100);
    wrf(0x08a7e470u, 480); wrf(0x08a7e474u, 0);
    cpu.r[4] = LIST + 0x10c;
    f_088b6a14(&cpu);
    check("others are cut as before", word(0x08a7e474u), 0);
    cpu.r[4] = LIST + 0xc;
    f_088b6a14(&cpu);
    check("numbers are not cut, left", word(0x08a7e474u), 240 - 240 * edge_at);
    check("numbers are not cut, right", word(0x08a7e470u), 240 + 240 * edge_at);
    check("name in the picture", label(100), 100);
    check("name gained", label(420), 420);
    check("name gained on the left", label(-20), -20);
    check("name kept in, left", label(-900), (int)(240 - 240 * edge_at));
    check("name kept in, right", label(900), (int)(240 + 240 * edge_at - 96));
    cpu.r[4] = LABEL + 0x40; cpu.r[5] = 384;
    f_088738ec(&cpu);
    check("another name", cpu.r[5], 384);
    original_calls = 0;
    check("part in the middle", part(0), 0);
    check("asked once", original_calls, 1);
    check("part gained", part(1.2f), 0);
    check("part gained on the left", part(-1.2f), 0);
    check("the matrix is put back", cpu.v[112], 0.5);
    check("all of it", cpu.v[124], -1.7);
    check("part beyond", part(edge_at + 0.1f), 2);
    original_calls = 0;
    mga2_wide_window(1920, 1080);
    check("the game's own at 16:9", box(0), 77);
    check("the game's own point", point(0), 77);
    check("the game's own numbers", fits(-40), 0);
    check("the game's own name", label(420), 384);
    original_calls -= 1;
    check("the game's own part", part(1.2f), 2);
    check("calls", original_calls, 3);

    if (!failures) puts("ultrawide: ok");
    return failures != 0;
}
