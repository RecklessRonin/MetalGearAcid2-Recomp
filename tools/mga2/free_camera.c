#include "free_camera.h"

#include "recomp.h"

#include "input_config.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#define LIST_VIEW 0x08a79560u
#define CAMERA_UPDATE 0x088134c0u
#define CAMERA_ANGLE 0xa0u          /* 16 bits for a whole turn */
/* How far it is from what it looks at, in the units of the map. The word after it is the lowest it
 * looks down at; walls in the way raise it. The game has three of them. */
#define VIEW_MAP 0x1f8u             /* choosing a square, a target or an entry of the menu */
#define VIEW_CARDS 0x200u           /* near, while the cards are up */
#define VIEW_AROUND 0x228u          /* far, while looking around the map */
#define VIEWS 3
/* Looking around has a view of its own, which gets its distance and pitch once for a map. */
#define LOOK_VIEW 0xaa0u
#define LOOK_PITCH 0x30u            /* 16 bits */
#define LOOK_DISTANCE 0x38u
#define CAMERA_FLAGS 0x300u
#define CAMERA_HOLD 0x22u           /* 0x20 alone while it shows everybody a card reaches */
#define CAMERA_HELD 0x20u
/* What the picture is made from: the view in use, and a copy of where it is and what it looks at. */
#define SCENE 0x08a4e100u
#define SCENE_VIEW 0x08u
#define SCENE_PLACE 0x20u
#define SCENE_AT 0x30u
#define CAMERA_VIEWS 0x1000u        /* the map camera's own views are in its task */
#define ZOOM_STEP 1.12f             /* for each notch of the wheel */
#define ZOOM_NEAR 0.4f
#define ZOOM_FAR 1.7f
#define TILT_PER_PIXEL 55.0f        /* the height of the picture is a little under a right angle */
#define PITCH_LOW 0x0e00            /* 20 degrees */
#define PITCH_HIGH 0x3c00           /* 84 */
#define STOP 0x2000                 /* what L and R turn by */
#define PER_PIXEL 75.0f             /* the width of the picture is a little over half a turn */
#define PER_POLL 330.0f             /* stick all the way: about 110 degrees a second */

static struct {
    uint32_t camera;
    uint16_t own;                   /* one of the game's stops */
    uint16_t set;                   /* what was last put there */
    float rest;                     /* less than one unit, kept for the next poll */
    int free;
} s_view;

static uint32_t rd(uint32_t address) {
    uint32_t value;
    if (address < 0x08800000u || address > 0x09fffffcu || (address & 3u)) return 0;
    memcpy(&value, g_mem + (address - 0x08000000u), sizeof(value));
    return value;
}

uint32_t mga2_map_camera_task(void) {
    const uint32_t list = LIST_VIEW;
    uint32_t task = rd(list);
    for (int i = 0; i < 128 && task && task != list; i++) {
        if (rd(task + 4u) == CAMERA_UPDATE && rd(task + 0x18u) << 4 >> 4 == task >> 4)
            return task;
        task = rd(task);
    }
    return 0;
}

static const uint16_t s_views[VIEWS] = {VIEW_MAP, VIEW_CARDS, VIEW_AROUND};
static struct {
    uint32_t camera;
    struct {
        int own_distance, own_pitch;    /* the game's */
        int distance, pitch;            /* what was last put there */
    } view[VIEWS];
    float zoom, zoom_to, tilt;          /* the same for all of them */
} s_height = {.zoom = 1, .zoom_to = 1};

static int rd_int(uint32_t address) { return (int)rd(address); }

static void put_int(uint32_t address, int value) {
    memcpy(g_mem + (address - 0x08000000u), &value, sizeof(value));
}

static int known_view(int i) {
    return s_height.view[i].own_distance >= 1000 && s_height.view[i].own_distance <= 60000 &&
           s_height.view[i].own_pitch >= 0 && s_height.view[i].own_pitch <= 0x4000;
}

/* The view of whoever is being aimed at. It starts as the game has it each time: those are chosen
 * to show both, and with the zoom of the map added it could begin behind a wall. */
static struct {
    int on;
    float zoom, zoom_to;
} s_aim = {0, 1, 1};

static float within(float zoom) {
    return zoom < ZOOM_NEAR ? ZOOM_NEAR : zoom > ZOOM_FAR ? ZOOM_FAR : zoom;
}

void mga2_camera_aim(int on) {
    s_aim.on = on;
    if (!on) s_aim.zoom = s_aim.zoom_to = 1;
}

/* Whether the picture is made with a camera that is not the map's, or the map's is held in a
 * place that its distances have no part in. */
static int other_view(void) {
    uint32_t view = rd(SCENE + SCENE_VIEW), camera = view ? mga2_map_camera_task() : 0;
    return camera && (view < camera || view - camera >= CAMERA_VIEWS ||
                      (rd(camera + CAMERA_FLAGS) & CAMERA_HOLD) == CAMERA_HELD);
}

/* The view for looking around, shown or not: it keeps what it has from one time to the next. */
static void look_from(uint32_t camera, int distance, int pitch) {
    uint32_t view = camera + LOOK_VIEW;
    uint16_t low = (uint16_t)pitch;
    int now = rd_int(view + LOOK_DISTANCE);
    if (now < 1000 || now > 100000) return;     /* not that view */
    put_int(view + LOOK_DISTANCE, distance);
    memcpy(g_mem + (view + LOOK_PITCH - 0x08000000u), &low, sizeof(low));
}

void mga2_camera_height(float drag, int wheel, int on) {
    if (s_aim.on) {
        if (wheel && other_view()) {
            s_aim.zoom_to = within(s_aim.zoom_to * powf(ZOOM_STEP, (float)-wheel));
            wheel = 0;
        }
        s_aim.zoom += (s_aim.zoom_to - s_aim.zoom) * 0.2f;
        if (fabsf(s_aim.zoom_to - s_aim.zoom) < 0.002f) s_aim.zoom = s_aim.zoom_to;
    }
    if (wheel) s_height.zoom_to *= powf(ZOOM_STEP, (float)-wheel);
    s_height.zoom_to = within(s_height.zoom_to);
    s_height.tilt += drag * TILT_PER_PIXEL;
    int still = s_height.zoom_to == 1 && s_height.zoom == 1 && s_height.tilt == 0;
    if (still && !s_height.camera) return;
    uint32_t camera = mga2_map_camera_task();
    if (!camera || camera > 0x09ff0000u) {
        s_height.camera = 0;
        return;
    }
    for (int i = 0; i < VIEWS; i++) {
        int distance = rd_int(camera + s_views[i]), pitch = rd_int(camera + s_views[i] + 4u);
        if (camera != s_height.camera || distance != s_height.view[i].distance)
            s_height.view[i].own_distance = distance;
        if (camera != s_height.camera || pitch != s_height.view[i].pitch)
            s_height.view[i].own_pitch = pitch;
        s_height.view[i].distance = distance;
        s_height.view[i].pitch = pitch;
    }
    s_height.camera = camera;
    if (!known_view(0)) {
        s_height.camera = 0;        /* not the numbers this knows */
        return;
    }
    s_height.zoom += (s_height.zoom_to - s_height.zoom) * 0.2f;
    if (fabsf(s_height.zoom_to - s_height.zoom) < 0.002f) s_height.zoom = s_height.zoom_to;
    /* Kept within what can be shown, so a drag back works at once. */
    float low = (float)(PITCH_LOW - s_height.view[0].own_pitch);
    float high = (float)(PITCH_HIGH - s_height.view[0].own_pitch);
    if (s_height.tilt < low && s_height.tilt < 0) s_height.tilt = low < 0 ? low : 0;
    if (s_height.tilt > high && s_height.tilt > 0) s_height.tilt = high > 0 ? high : 0;
    for (int i = 0; i < VIEWS; i++) {
        if (!known_view(i)) continue;
        int distance = s_height.view[i].own_distance, pitch = s_height.view[i].own_pitch;
        if (on) {
            int tilted = pitch + (int)s_height.tilt;
            if (tilted < PITCH_LOW) tilted = pitch < PITCH_LOW ? pitch : PITCH_LOW;
            if (tilted > PITCH_HIGH) tilted = pitch > PITCH_HIGH ? pitch : PITCH_HIGH;
            pitch = tilted;
            distance = (int)((float)distance * s_height.zoom);
        }
        s_height.view[i].distance = distance;
        s_height.view[i].pitch = pitch;
        put_int(camera + s_views[i], distance);
        put_int(camera + s_views[i] + 4u, pitch);
        if (s_views[i] == VIEW_AROUND) look_from(camera, distance, pitch);
    }
    if (still) s_height.camera = 0;
}

void mga2_free_camera(float drag) {
    float stick = sr_input_right_stick_x();
    if (!s_view.free && drag == 0 && stick == 0) return;
    uint32_t camera = mga2_map_camera_task();
    if (!camera || camera > 0x09ff0000u) {
        s_view.free = 0;
        return;
    }
    uint8_t *place = g_mem + (camera + CAMERA_ANGLE - 0x08000000u);
    uint16_t angle;
    memcpy(&angle, place, sizeof(angle));
    if (camera != s_view.camera) s_view.free = 0;
    if (s_view.free && angle != s_view.set) {
        /* L or R: on to the next stop that way. Anything else is the game's own choice. */
        int turned = (int16_t)(angle - s_view.set);
        if (turned == STOP || turned == -STOP) {
            int past = (uint16_t)(s_view.set - s_view.own) % STOP;
            angle = (uint16_t)(s_view.set - past + (turned > 0 ? STOP : past ? 0 : -STOP));
            memcpy(place, &angle, sizeof(angle));
        }
        s_view.free = 0;
    }
    if (drag == 0 && stick == 0) return;
    if (!s_view.free) {
        s_view.camera = camera;
        s_view.own = angle;
        s_view.rest = 0;
        s_view.free = 1;
    }
    float turn = drag * PER_PIXEL + stick * PER_POLL + s_view.rest;
    int whole = (int)floorf(turn);
    s_view.rest = turn - (float)whole;
    s_view.set = (uint16_t)(angle + whole);
    memcpy(place, &s_view.set, sizeof(s_view.set));
}

void f_0880bc88_game(CpuState *s);
/* The game's routine that makes the matrices of a scene. It gets the place moved for this picture
 * only, so nothing of the game's is changed. */
void f_0880bc88(CpuState *s) {
    uint32_t scene = s->r[4];
    if (scene != SCENE || s_aim.zoom == 1 || !other_view()) {
        f_0880bc88_game(s);
        return;
    }
    float place[3], at[3], moved[3];
    uint8_t *where = g_mem + (scene + SCENE_PLACE - 0x08000000u);
    memcpy(place, where, sizeof(place));
    memcpy(at, g_mem + (scene + SCENE_AT - 0x08000000u), sizeof(at));
    for (int i = 0; i < 3; i++) moved[i] = at[i] + (place[i] - at[i]) * s_aim.zoom;
    memcpy(where, moved, sizeof(moved));
    f_0880bc88_game(s);
    memcpy(where, place, sizeof(place));
}
