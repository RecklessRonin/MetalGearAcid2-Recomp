/* The map as the game draws it: whose turn it is, its squares and where they are on the screen.
 * Shared by menu_pointer.c and map_pointer.c. Game memory is only read. */
#ifndef MGA2_MAP_VIEW_H
#define MGA2_MAP_VIEW_H

#include <math.h>
#include <stdint.h>
#include <string.h>

extern uint8_t *g_mem;              /* guest 0x08000000 */

#define USER_BASE 0x08800000u
#define USER_END 0x0a000000u

#define PAD_HELD 0x08a9ae6cu        /* halfword: buttons as the game last read them */

/* A character's turn. The camera points at the object of whoever is acting. */
#define CAMERA 0x08a5be00u
#define CAMERA_TURN 0x40u
#define CAMERA_ANGLE 0xa0u          /* halfword: a whole turn is 16 bits */
#define CAMERA_FIXED 0x250u         /* either of the low bits: the D-pad ignores the angle */
#define TURN_UPDATE 0x088df560u     /* at +0x14 */
#define TURN_CHARACTER 0x58u
#define TURN_STATE 0x134u           /* halfword; +8 points back at the turn */
#define TURN_HAND_CURSOR 0x1bcu     /* byte */
#define TURN_SLOT_COLUMN 0x1beu     /* bytes: the equipment slot being chosen */
#define TURN_SLOT_ROW 0x1bfu
#define TURN_TILES 0x1d0u           /* pointers to the squares in reach */
#define TURN_COUNTING 0x1dcu        /* which of the next two counts now */
#define TURN_MOVES_LEFT 0x1e1u      /* byte */
#define TURN_CRAWLS_LEFT 0x1e2u     /* byte: how many squares that is on hands and knees */
#define TURN_TILE_COUNT 0x1e3u      /* byte */
#define TURN_TILE 0x1e8u
#define TURN_PAD_DIRECTION 0x218u   /* bytes: map direction of left, right, up, down */
#define TURN_PAD_ACTION 0x21cu      /* bytes: what each does; 0x40 set when unavailable */
#define TURN_BUTTON_ACTION 0x220u   /* bytes: the same for Circle, Cross, Triangle and Square */
#define CHARACTERS 0x44u            /* in what CAMERA points at: everybody on the map */
#define CHARACTER_NEXT 0x40u
#define CHARACTER_SIDE 0x60u        /* byte */
#define CHARACTER_TILE 0xaecu
#define TURN_TARGETS 0x230u         /* 0x38 bytes each; what it is at +0x30 */
#define TURN_TARGET_COUNT 0x5b0u    /* byte */
#define TURN_TARGET_AT 0x5b1u       /* byte: the one aimed at */
#define TURN_STEP 0x5b4u            /* halfword: 0 while a target is being chosen */
#define TURN_FLAGS 0x5bcu
#define TURN_PICKED 0x5b2u          /* byte: cards picked to throw away */
#define TURN_VIEW 0x5fcu            /* the state's own data: column and row in the equipment */
#define TURN_ASKING 0x608u          /* "REMOVE OK?" is showing */
#define TURN_HAND_LIST 0x630u       /* handle */
#define PAD_STEP 0u
#define PAD_FACE 1u                 /* on all four while turning on the spot */
#define PAD_LADDER_UP 7u
#define PAD_LADDER_DOWN 8u
#define PAD_LEAN 2u                 /* a wall to flatten against */
#define PAD_LEAVE_WALL 3u           /* while flattened against a wall */
#define BUTTON_TURN 11u              /* on the spot, or done with it */
#define BUTTON_CRAWL 12u
#define BUTTON_STAND 13u
#define BUTTON_STRIKE 14u           /* whoever is beside them */
#define BUTTON_KNOCK 15u
#define FLAG_CONFIRMING 8u          /* "OK?" is showing */
#define STATE_HAND 2
#define STATE_SLOT 5                /* choosing where to equip a card */
#define STATE_STEP 6                /* between two squares of a walk */
#define STATE_MENU 7
#define STATE_TARGET 9
#define STATE_DISCARD 11            /* picking two cards to throw away */
#define STATE_TARGET_BLOCK 12
#define STATE_USE 13                /* "Use OK?", with all it reaches marked */
#define STATE_TARGET_BY_HAND 14
#define STATE_LOOK 17               /* looking round the map */
#define STATE_PICK_ANOTHER 18
#define STATE_MOVE 21
#define STATE_EQUIPMENT 23          /* looking at the equipment, and throwing it away */

#define CHARACTER_POSITION 0x870u   /* floats, at the feet */
#define CHARACTER_WALKING 0x310u    /* halfword, until a step has finished */

/* What can be aimed at: a character, or a thing with a position of its own */
#define OBJECT_KIND 4u              /* halfword: 0 for a character */
#define OBJECT_CHARACTER 0x10u
#define OBJECT_HEIGHT 0x44u
#define OBJECT_POSITION 0x60u

#define VIEW_MATRIX 0x08a7e6c0u
#define PROJECTION_MATRIX 0x08ab3880u

/* The map: 16-byte squares with signed x, height and z, a nibble at +4 for how much higher each
 * corner is ((0,0), (1,0), (0,1), (1,1)), and at +0xe the game's own count of steps from the
 * character, or -1. */
#define MAP_COUNT 0x08a99ee0u       /* halfword */
#define MAP_TILES 0x08a99ee8u
#define TILE_CORNERS 4u
#define TILE_LOW 0xcu               /* byte, bit 0: only crawling, as under a cover */
#define TILE_STEPS 0xeu
#define TILE_SIZE 2000.0f
#define HEIGHT_SIZE 1000.0f

#define CAMERA_LOOK_X 0x240u        /* floats: the place in the middle of the picture */
#define CAMERA_LOOK_Z 0x248u

#define BUTTON_START 0x0008u
#define BUTTON_UP 0x0010u
#define BUTTON_RIGHT 0x0020u
#define BUTTON_DOWN 0x0040u
#define BUTTON_LEFT 0x0080u
#define BUTTON_TRIANGLE 0x1000u
#define BUTTON_CIRCLE 0x2000u
#define BUTTON_CROSS 0x4000u
#define BUTTON_SQUARE 0x8000u

#define MAX_TILES 127
#define MAX_MAP 1024

typedef struct {
    float left, top, right, bottom;
} Row;

static inline int readable(uint32_t address, uint32_t size) {
    return address >= USER_BASE && address <= USER_END - size;
}

static inline uint32_t rd(uint32_t address) {
    uint32_t value;
    if (!readable(address, 4) || (address & 3u)) return 0;
    memcpy(&value, g_mem + (address - 0x08000000u), sizeof(value));
    return value;
}

static inline int rd8(uint32_t address) {
    return readable(address, 1) ? g_mem[address - 0x08000000u] : 0;
}

static inline int rd16(uint32_t address) {
    int16_t value;
    if (!readable(address, 2) || (address & 1u)) return 0;
    memcpy(&value, g_mem + (address - 0x08000000u), sizeof(value));
    return value;
}

static inline float fixed(uint32_t pair, int high) {
    return (float)(int16_t)(high ? pair >> 16 : pair) / 16.0f;
}

static inline float rdf(uint32_t address) {
    uint32_t bits = rd(address);
    float value;
    memcpy(&value, &bits, 4);
    return value;
}

static inline void read_matrix(uint32_t address, float m[16]) {
    memcpy(m, g_mem + (address - 0x08000000u), 16 * sizeof(float));
}

typedef struct {
    int x, y, z;
} Square;

static inline Square square_of(uint32_t tile) {
    Square square = {
        (int8_t)rd8(tile), (int8_t)rd8(tile + 1u), (int8_t)rd8(tile + 2u)};
    return square;
}

/* Reachable squares, as the game worked them out for the card in use. */
static inline int read_tiles(uint32_t turn, uint32_t tiles[MAX_TILES]) {
    int count = rd8(turn + TURN_TILE_COUNT);
    uint32_t list = rd(turn + TURN_TILES);
    if (count > MAX_TILES || !list) return 0;
    for (int i = 0; i < count; i++)
        if (!(tiles[i] = rd(list + (uint32_t)i * 4u))) return 0;
    return count;
}

typedef struct {
    float view[16], projection[16];
} Camera;

typedef struct {
    float x, y, depth;
} Point;

static inline void read_camera(Camera *camera) {
    read_matrix(VIEW_MATRIX, camera->view);
    read_matrix(PROJECTION_MATRIX, camera->projection);
}

static inline int project(const Camera *camera, float x, float height, float z, Point *out) {
    float p[4] = {x * TILE_SIZE, height * HEIGHT_SIZE, z * TILE_SIZE, 1.0f}, eye[4], clip[4];
    for (int i = 0; i < 4; i++) {
        eye[i] = 0;
        for (int j = 0; j < 4; j++) eye[i] += p[j] * camera->view[j * 4 + i];
    }
    for (int i = 0; i < 4; i++) {
        clip[i] = 0;
        for (int j = 0; j < 4; j++) clip[i] += eye[j] * camera->projection[j * 4 + i];
    }
    if (!(clip[3] > 1.0f)) return 0;
    out->x = 240.0f + 240.0f * clip[0] / clip[3];
    out->y = 136.0f - 136.0f * clip[1] / clip[3];
    out->depth = clip[3];
    return 1;
}

static inline int inside(const Point q[4], float x, float y) {
    int left = 0, right = 0;
    for (int c = 0; c < 4; c++) {
        const Point *a = &q[c], *b = &q[(c + 1) & 3];
        if ((b->x - a->x) * (y - a->y) - (b->y - a->y) * (x - a->x) < 0) left = 1;
        else right = 1;
    }
    return !left || !right;
}

/* Corners in order round the square. */
static const int s_corner_x[4] = {0, 1, 1, 0}, s_corner_z[4] = {0, 0, 1, 1};

/* The top of a square: its mean depth if it is under the pointer, or 0. */
static inline float top_at(const Camera *camera, uint32_t tile, float x, float y) {
    Square square = square_of(tile);
    int raised = rd16(tile + TILE_CORNERS);
    Point q[4];
    for (int c = 0; c < 4; c++) {
        int corner = raised >> ((s_corner_x[c] + 2 * s_corner_z[c]) * 4) & 15;
        if (!project(camera, (float)(square.x + s_corner_x[c]), (float)(square.y + corner),
                     (float)(square.z + s_corner_z[c]), &q[c]))
            return 0;
    }
    return inside(q, x, y) ? (q[0].depth + q[1].depth + q[2].depth + q[3].depth) / 4 : 0;
}

/* The highest square at (x, z) that is lower than height, or 0. */
static inline uint32_t square_below(uint32_t map, int count, int x, int z, int height) {
    uint32_t found = 0;
    for (int i = 0; i < count; i++) {
        uint32_t tile = map + (uint32_t)i * 16u;
        Square square = square_of(tile);
        if (square.x == x && square.z == z && square.y < height &&
            (!found || square.y > square_of(found).y))
            found = tile;
    }
    return found;
}

/* Is something nearer than depth in the way: another square's top, or the side of a block? */
static inline int hidden(const Camera *camera, uint32_t map, int count, int roof, float depth,
                  float x, float y) {
    static const int side_x[4] = {0, 1, 0, -1}, side_z[4] = {-1, 0, 1, 0};
    for (int i = 0; i < count; i++) {
        uint32_t tile = map + (uint32_t)i * 16u;
        Square square = square_of(tile);
        if (square.y >= roof) continue;
        float top = top_at(camera, tile, x, y);
        if (top > 0 && top < depth) return 1;
        /* With another square underneath it is a bridge, open at the sides. */
        if (square_below(map, count, square.x, square.z, square.y)) continue;
        for (int c = 0; c < 4; c++) {
            uint32_t beside = square_below(map, count, square.x + side_x[c],
                                           square.z + side_z[c], square.y);
            if (!beside) continue;
            Point q[4];
            float sum = 0;
            int visible = 1;
            for (int k = 0; k < 4 && visible; k++) {
                int at = (c + (k == 1 || k == 2)) & 3;
                int height = k < 2 ? square.y : square_of(beside).y;
                visible = project(camera, (float)(square.x + s_corner_x[at]), (float)height,
                                  (float)(square.z + s_corner_z[at]), &q[k]);
                if (visible) sum += q[k].depth;
            }
            if (visible && sum / 4 < depth && inside(q, x, y)) return 1;
        }
    }
    return 0;
}

/* The square the character is on. The game keeps a pointer to it only while they move. */
static inline Square character_square(uint32_t turn) {
    uint32_t tile = rd(turn + TURN_TILE), feet = rd(turn + TURN_CHARACTER) + CHARACTER_POSITION;
    if (tile) return square_of(tile);
    Square square = {(int)floorf(rdf(feet) / TILE_SIZE), (int)lroundf(rdf(feet + 4u) / HEIGHT_SIZE),
                     (int)floorf(rdf(feet + 8u) / TILE_SIZE)};
    return square;
}

/* The game does not draw a roof over the character, but it is on the map. */
static inline int roof_over(uint32_t turn, uint32_t map, int count) {
    Square here = character_square(turn);
    int roof = 128;
    for (int i = 0; map && count <= MAX_MAP && i < count; i++) {
        Square square = square_of(map + (uint32_t)i * 16u);
        if (square.x == here.x && square.z == here.z && square.y > here.y && square.y < roof)
            roof = square.y;
    }
    return roof;
}

/* Any square of the map under the pointer, or 0. */
static inline uint32_t place_at(uint32_t turn, float x, float y) {
    uint32_t found = 0, map = rd(MAP_TILES);
    int count = rd16(MAP_COUNT);
    if (!map || count > MAX_MAP) return 0;
    int roof = roof_over(turn, map, count);
    float nearest = 0;
    Camera camera;
    read_camera(&camera);
    for (int i = 0; i < count; i++) {
        uint32_t tile = map + (uint32_t)i * 16u;
        float depth = square_of(tile).y < roof ? top_at(&camera, tile, x, y) : 0;
        if (depth > 0 && (!found || depth < nearest)) {
            found = tile;
            nearest = depth;
        }
    }
    return found;
}

/* Which of these squares is seen under the pointer, or 0. */
static inline uint32_t tile_among(uint32_t turn, const uint32_t *tiles, int count, float x, float y) {
    uint32_t found = 0, map = rd(MAP_TILES);
    int map_count = rd16(MAP_COUNT);
    float nearest = 0;
    Camera camera;
    read_camera(&camera);
    for (int i = 0; i < count; i++) {
        float depth = top_at(&camera, tiles[i], x, y);
        if (depth > 0 && (!found || depth < nearest)) {
            found = tiles[i];
            nearest = depth;
        }
    }
    int roof = roof_over(turn, map, map_count);
    if (found && map && map_count <= MAX_MAP &&
        hidden(&camera, map, map_count, roof, nearest, x, y))
        return 0;
    return found;
}

/* The reachable square seen under the pointer, or 0. */
static inline uint32_t tile_at(uint32_t turn, float x, float y) {
    uint32_t tiles[MAX_TILES];
    int count = read_tiles(turn, tiles);
    return tile_among(turn, tiles, count, x, y);
}

/* Where something standing on the map is on the screen, and how far away; 0 if out of view. */
static inline float body_area(const Camera *camera, float x, float height, float z, float tall,
                       Row *area) {
    Point feet, head;
    if (!project(camera, x, height, z, &feet) || !project(camera, x, height + tall, z, &head))
        return 0;
    float half = 500.0f * 240.0f * fabsf(camera->projection[0]) / feet.depth;
    area->left = feet.x - half;
    area->right = feet.x + half;
    area->top = head.y < feet.y - half ? head.y : feet.y - half;
    area->bottom = (head.y > feet.y ? head.y : feet.y) + half;
    return feet.depth;
}

/* Is the pointer on the character, whose own square may be out of sight behind a block? */
static inline int on_character(uint32_t turn, float x, float y) {
    Camera camera;
    Row area;
    Square square = square_of(rd(turn + TURN_TILE));
    read_camera(&camera);
    return body_area(&camera, (float)square.x + 0.5f, (float)square.y, (float)square.z + 0.5f,
                     1.8f, &area) > 0 &&
           x >= area.left && x < area.right && y >= area.top && y < area.bottom;
}

static inline int steps_to(uint32_t tile) {
    return (int16_t)rd16(tile + TILE_STEPS);
}

#endif
