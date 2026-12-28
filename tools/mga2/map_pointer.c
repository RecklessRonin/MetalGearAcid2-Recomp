/* What the mouse does on the map: walking, turning on the spot and looking round.
 * Like menu_pointer.c this only presses the game's own buttons, so what a step costs and what
 * the enemies see stay the game's. */
#include "map_pointer.h"

#include "map_marks.h"
#include "map_view.h"

#include <stdlib.h>

#define LOOK_NEAR 700.0f            /* one tap of the D-pad goes further than this */
#define LOOK_COAST 1000.0f          /* how far the view drifts on after a button is let go */
#define LOOK_STILL 6                /* polls without moving: the view has stopped */
#define LOOK_STUCK 40               /* polls: the edge of the map */

#define WALL_HEIGHT 3.0f
#define WALL_POLLS 45               /* between two tries to leave it */
#define WALL_TRIES 6
#define WALK_TIMEOUT 90
#define WALK_SETTLE 8               /* the game updates its list of squares after a step */
#define WALK_NO_WAY 30
#define WALK_REFUSED 30             /* polls of holding a direction the game does not take */
#define POSTURE_TIMEOUT 150
#define STRIKE_POLLS 60

enum { AS_THEY_ARE, RUNNING, CRAWLING };
#define PRESS_POLLS 3
#define GAP_POLLS 2
#define UNREAD_POLLS 40             /* longest wait for the game to read the pad */

static struct {
    uint32_t turn;
    int kind;                       /* the last mode: moving, facing or looking */
    uint32_t walk;                  /* square to walk to */
    uint32_t press;                 /* button held down now */
    uint32_t last;                  /* button released last */
    int polls;                      /* left of the press, or of the gap when press is 0 */
    int unread;                     /* polls spent waiting for the game to notice */
    uint32_t path[MAX_TILES];       /* the squares of the walk */
    int length;
    int sent;                       /* steps the game has taken on */
    uint32_t start;                 /* square the path leaves from */
    int steps_left;                 /* at the last time the way was worked out */
    int settled;
    int left_wall;
    int waited;
    int tries;
    int posture;                    /* wanted for the walk: 0 as they are, or one of these */
    int changing;                   /* polls since the button for that */
    int changed;                    /* and no step since */
    int stand;                      /* get up at the end */
    int lean;                       /* 1 + the way to the wall to lean on at the end */
    int strike;                     /* 1 + the way to somebody to hit */
    int turning, faced;             /* the buttons for that have been pressed */
    uint32_t box_tile;              /* where the box asks about */
    MapMarks marks;
    uint32_t look;                  /* square to bring to the middle of the picture */
    uint32_t look_held;             /* D-pad buttons held down for that */
    float look_x, look_z;           /* where the view was */
    int look_still, look_tries;
} s_map;

static const uint32_t s_pad[4] = {BUTTON_LEFT, BUTTON_RIGHT, BUTTON_UP, BUTTON_DOWN};

static const int s_step_x[4] = {0, 1, 0, -1}, s_step_z[4] = {1, 0, -1, 0};

/* The D-pad button that goes this way on the map, or 0. */
static uint32_t pad_for(uint32_t turn, int direction, uint32_t *action) {
    for (uint32_t i = 0; i < 4; i++) {
        if (rd8(turn + TURN_PAD_DIRECTION + i) != direction) continue;
        if (action) *action = (uint32_t)rd8(turn + TURN_PAD_ACTION + i);
        return s_pad[i];
    }
    return 0;
}

static int is_step(uint32_t action) {
    return action == PAD_STEP || action == PAD_LADDER_UP || action == PAD_LADDER_DOWN;
}

/* Which way one square lies from another beside it, or -1. */
static int way_to(Square from, Square to) {
    for (int i = 0; i < 4; i++)
        if (to.x == from.x + s_step_x[i] && to.z == from.z + s_step_z[i]) return i;
    return -1;
}

/* A shortest walk to a square: the squares on the way, the goal last. Returns how many, or 0.
 * Works back from the goal along the game's own step counts, so its rules about walls, ledges
 * and ladders apply. */
static int find_path(uint32_t turn, uint32_t goal, uint32_t path[MAX_TILES]) {
    uint32_t tiles[MAX_TILES];
    int queue[MAX_TILES], next[MAX_TILES], on_way[MAX_TILES], head = 0, tail = 0;
    int count = read_tiles(turn, tiles), start = -1;
    Square here = square_of(rd(turn + TURN_TILE));
    for (int i = 0; i < count; i++) {
        on_way[i] = tiles[i] == goal;
        next[i] = -1;
        if (on_way[i]) queue[tail++] = i;
    }
    if (!tail || steps_to(goal) <= 0 || steps_to(goal) > rd8(rd(turn + TURN_COUNTING))) return 0;
    while (head < tail) {
        int at = queue[head++], before = 0;
        Square a = square_of(tiles[at]);
        for (int pass = 0; pass < 2; pass++) {  /* the square before is the furthest nearer one */
            for (int i = 0; i < count; i++) {
                Square b = square_of(tiles[i]);
                int steps = steps_to(tiles[i]);
                if (abs(a.x - b.x) + abs(a.z - b.z) != 1 || steps <= 0 ||
                    steps >= steps_to(tiles[at]))
                    continue;
                if (!pass) {
                    if (steps > before) before = steps;
                } else if (steps == before && !on_way[i]) {
                    on_way[i] = 1;
                    next[i] = at;
                    queue[tail++] = i;
                }
            }
        }
    }
    for (int i = 0; i < count; i++) {
        uint32_t action = 0;
        int way = on_way[i] ? way_to(here, square_of(tiles[i])) : -1;
        if (way < 0 || !pad_for(turn, way, &action) || !is_step(action)) continue;
        /* a further square on the way would be across a wall */
        if (start < 0 || steps_to(tiles[i]) < steps_to(tiles[start])) start = i;
    }
    for (int i = 0; start >= 0 && i < count; i++)
        if (on_way[i] && steps_to(tiles[i]) < steps_to(tiles[start]) &&
            way_to(here, square_of(tiles[i])) >= 0)
            return 0;
    int length = 0;
    for (int i = start; i >= 0 && length < MAX_TILES; i = next[i]) path[length++] = tiles[i];
    return length;
}

/* Turning on the spot: the button that faces the way the pointer is, or the one that is done
 * turning when it is on the character. */
static uint32_t face_towards(uint32_t turn, float x, float y) {
    static const float step_x[4] = {0, 1, 0, -1}, step_z[4] = {1, 0, -1, 0};
    Square here = square_of(rd(turn + TURN_TILE));
    Camera camera;
    Point from, to;
    uint32_t button = 0;
    float best = 0;
    if (on_character(turn, x, y)) return BUTTON_TRIANGLE;
    read_camera(&camera);
    float centre_x = (float)here.x + 0.5f, centre_z = (float)here.z + 0.5f;
    if (!project(&camera, centre_x, (float)here.y, centre_z, &from)) return 0;
    for (uint32_t i = 0; i < 4; i++) {
        int direction = rd8(turn + TURN_PAD_DIRECTION + i);
        if (direction > 3 || !project(&camera, centre_x + step_x[direction] * 0.5f, (float)here.y,
                                      centre_z + step_z[direction] * 0.5f, &to))
            continue;
        float dx = to.x - from.x, dy = to.y - from.y;
        float length = sqrtf(dx * dx + dy * dy);
        float along = length > 0 ? (dx * (x - from.x) + dy * (y - from.y)) / length : 0;
        if (along > best) {
            best = along;
            button = s_pad[i];
        }
    }
    return button;
}

/* Are they on hands and knees? */
static int crawling(uint32_t turn) {
    return rd(turn + TURN_COUNTING) == turn + TURN_CRAWLS_LEFT;
}

static void stop(void) {
    s_map.walk = 0;
    s_map.length = s_map.sent = 0;
    s_map.steps_left = 0;
    s_map.settled = 0;
    s_map.left_wall = 0;
    s_map.waited = 0;
    s_map.tries = 0;
    s_map.posture = AS_THEY_ARE;
    s_map.changing = s_map.changed = 0;
    s_map.stand = 0;
    s_map.lean = 0;
    s_map.strike = s_map.turning = s_map.faced = 0;
    s_map.look = 0;
    s_map.look_held = 0;
}

static uint32_t begin_press(uint32_t button) {
    s_map.press = button;
    s_map.polls = PRESS_POLLS;
    s_map.unread = UNREAD_POLLS;
    s_map.waited = 0;
    return button;
}

static int button_action(uint32_t turn, uint32_t button) {
    static const uint32_t buttons[4] = {BUTTON_CIRCLE, BUTTON_CROSS, BUTTON_TRIANGLE, BUTTON_SQUARE};
    for (uint32_t i = 0; i < 4; i++)
        if (buttons[i] == button) return rd8(turn + TURN_BUTTON_ACTION + i);
    return 0;
}

static int can_change(uint32_t turn) {
    int action = button_action(turn, BUTTON_SQUARE);
    return action == BUTTON_CRAWL || action == BUTTON_STAND;
}

/* At the end of a walk: lean on the wall that was clicked, or get up. */
static uint32_t arrived(const MapPoll *poll) {
    uint32_t turn = poll->turn, action = 0, button = 0;
    /* the game does not look at the pad at once */
    if ((!poll->ready || s_map.settled++ < WALK_SETTLE) && ++s_map.waited < WALK_TIMEOUT) return 0;
    if (s_map.lean) {
        button = pad_for(turn, s_map.lean - 1, &action);
        if (action != PAD_LEAN) button = 0;
    } else if (s_map.stand && button_action(turn, BUTTON_SQUARE) == BUTTON_STAND) {
        button = BUTTON_SQUARE;
    }
    stop();
    return button ? begin_press(button) : 0;
}

/* Walk along the path. The game goes straight on to the next square while a direction is held, and
 * counts them as being on a square as soon as the step there begins. So the next step's button
 * goes down while one is still being walked, and for the last there is none to hold: every square
 * costs a move. */
static uint32_t walk(const MapPoll *poll) {
    uint32_t turn = poll->turn, tile = rd(turn + TURN_TILE), action = 0;
    int waiting = rd16(turn + TURN_STATE) == STATE_MOVE, sent = tile == s_map.start ? 0 : -1;
    for (int i = 0; i < s_map.length; i++)
        if (s_map.path[i] == tile) sent = i + 1;
    if (s_map.length && sent >= 0) {
        if (sent != s_map.sent || !waiting) s_map.waited = 0;
        if (!waiting) s_map.settled = 0;
        s_map.sent = sent;
        if (sent == s_map.length) return waiting ? arrived(poll) : 0;
        uint32_t button = pad_for(turn, way_to(square_of(tile), square_of(s_map.path[sent])),
                                  &action);
        if (!waiting) return button;    /* ready for when the game next looks */
        if (button && is_step(action)) {
            if (++s_map.waited <= WALK_REFUSED) return button;
            s_map.length = 0;           /* a ladder wants a fresh press */
            s_map.waited = 0;
            if (++s_map.tries > 3) stop();
            return 0;
        }
    }
    /* Not started yet, or not where the path said: work it out from here. */
    s_map.length = s_map.sent = 0;
    if (!poll->ready || ++s_map.settled < (s_map.tries ? WALK_SETTLE : 1)) return 0;
    if (tile == s_map.walk) return arrived(poll);
    for (uint32_t i = 0; i < 4; i++) {
        if (rd8(turn + TURN_PAD_ACTION + i) != PAD_LEAVE_WALL) continue;
        /* it takes no notice until a knock is over */
        if (s_map.left_wall && s_map.settled < WALL_POLLS) return 0;
        if (s_map.left_wall++ > WALL_TRIES) {
            stop();
            return 0;
        }
        s_map.tries = 1;
        s_map.settled = 0;
        return begin_press(s_pad[i]);
    }
    if (s_map.posture && crawling(turn) != (s_map.posture == CRAWLING)) {
        if (s_map.changing) {
            if (++s_map.changing > POSTURE_TIMEOUT) stop();
            return 0;
        }
        if (!can_change(turn)) {
            if (s_map.settled > WALK_NO_WAY) stop();
            return 0;
        }
        s_map.changing = s_map.tries = 1;
        s_map.settled = 0;
        return begin_press(BUTTON_SQUARE);
    }
    if (s_map.changing) s_map.changed = 1;
    s_map.changing = 0;
    s_map.posture = AS_THEY_ARE;
    int steps = steps_to(s_map.walk);
    if (!s_map.steps_left || steps < s_map.steps_left)
        s_map.length = find_path(turn, s_map.walk, s_map.path);
    if (!s_map.length) {
        s_map.tries = 1;            /* the game updates its list of squares after a step */
        if (s_map.settled <= WALK_NO_WAY) return 0;
        int back = s_map.changed && can_change(turn);
        stop();                     /* not that way after all: as they were */
        return back ? begin_press(BUTTON_SQUARE) : 0;
    }
    s_map.changed = 0;
    s_map.steps_left = steps;
    s_map.start = tile;
    return 0;
}

/* Bring a square to the middle by holding the D-pad, which moves the view along the screen. */
static uint32_t look_round(void) {
    uint32_t camera = rd(CAMERA), held = s_map.look_held, next = 0;
    float x = rdf(camera + CAMERA_LOOK_X), z = rdf(camera + CAMERA_LOOK_Z);
    float angle = (float)((int)rd16(camera + CAMERA_ANGLE) - 0x8000) * (6.2831853f / 65536.0f);
    Square square = square_of(s_map.look);
    float dx = ((float)square.x + 0.5f) * TILE_SIZE - x;
    float dz = ((float)square.z + 0.5f) * TILE_SIZE - z;
    float right = dx * cosf(angle) - dz * sinf(angle);
    float up = -dx * sinf(angle) - dz * cosf(angle);
    if (x == s_map.look_x && z == s_map.look_z) s_map.look_still++;
    else s_map.look_still = 0;
    s_map.look_x = x;
    s_map.look_z = z;
    if (held) {
        if (held & BUTTON_RIGHT && right > LOOK_COAST) next |= BUTTON_RIGHT;
        if (held & BUTTON_LEFT && right < -LOOK_COAST) next |= BUTTON_LEFT;
        if (held & BUTTON_UP && up > LOOK_COAST) next |= BUTTON_UP;
        if (held & BUTTON_DOWN && up < -LOOK_COAST) next |= BUTTON_DOWN;
        /* a tap has to last long enough to be seen */
        if (!next && s_map.waited < PRESS_POLLS) next = held;
        s_map.waited++;
        if (s_map.look_still > LOOK_STUCK) next = 0;
        if (!next) s_map.look_still = 0;
        return s_map.look_held = next;
    }
    if (s_map.look_still < LOOK_STILL) return 0;
    if (right > LOOK_NEAR) next |= BUTTON_RIGHT;
    if (right < -LOOK_NEAR) next |= BUTTON_LEFT;
    if (up > LOOK_NEAR) next |= BUTTON_UP;
    if (up < -LOOK_NEAR) next |= BUTTON_DOWN;
    if (!next || s_map.look_tries++ > 2) {
        stop();
        return 0;
    }
    s_map.waited = 0;
    s_map.look_still = 0;
    return s_map.look_held = next;
}

static void corner(float at[3], float x, float height, float z) {
    at[0] = x;
    at[1] = height;
    at[2] = z;
}

static void mark_square(MapMarks *marks, uint32_t tile) {
    Square square = square_of(tile);
    int raised = rd16(tile + TILE_CORNERS);
    for (int c = 0; c < 4; c++)
        corner(marks->at[c], (float)(square.x + s_corner_x[c]),
               (float)(square.y + (raised >> ((s_corner_x[c] + 2 * s_corner_z[c]) * 4) & 15)),
               (float)(square.z + s_corner_z[c]));
    marks->mark = MARK_SQUARE;
}

typedef struct {
    uint32_t floor;                 /* the square in front of it */
    int way;                        /* from there to the wall */
    float at[4][3];
} Wall;

/* The wall they stand at, if the pointer is on it or beyond it. The game keeps no square for most
 * walls, but says where they can lean. */
static int wall_here(const Camera *camera, uint32_t turn, float x, float y, Wall *wall) {
    uint32_t here = rd(turn + TURN_TILE);
    Square square = square_of(here);
    int knock = button_action(turn, BUTTON_SQUARE) == BUTTON_KNOCK;
    for (uint32_t i = 0; i < 4; i++) {
        int way = rd8(turn + TURN_PAD_DIRECTION + i), action = rd8(turn + TURN_PAD_ACTION + i);
        if (way > 3 || (action != PAD_LEAN && !(knock && action == PAD_LEAVE_WALL))) continue;
        if (action == PAD_LEAVE_WALL) way = (way + 2) & 3;
        float edge[2][2], floor = (float)square.y;
        edge[0][0] = (float)(square.x + (way == 1));
        edge[0][1] = (float)(square.z + (way == 0));
        edge[1][0] = edge[0][0] + (float)(way == 0 || way == 2);
        edge[1][1] = edge[0][1] + (float)(way == 1 || way == 3);
        /* up it, and the square beyond it at its foot and at its top */
        static const float low[3] = {0, 0, WALL_HEIGHT}, high[3] = {WALL_HEIGHT, 0, WALL_HEIGHT};
        for (int part = 0; part < 3; part++) {
            Point q[4];
            float out = part ? 1.0f : 0.0f;
            int visible = 1;
            for (int k = 0; k < 4 && visible; k++) {
                const float *at = edge[k == 1 || k == 2];
                float beyond = k > 1 ? out : 0;
                visible = project(camera, at[0] + beyond * (float)s_step_x[way],
                                  floor + (k > 1 ? high : low)[part],
                                  at[1] + beyond * (float)s_step_z[way], &q[k]);
            }
            if (!visible || !inside(q, x, y)) continue;
            wall->floor = here;
            wall->way = way;
            for (int k = 0; k < 4; k++) {   /* drawn leaning back, to be seen from above too */
                const float *at = edge[k == 1 || k == 2];
                float back = k > 1 ? 0.4f : 0;
                corner(wall->at[k], at[0] + back * (float)s_step_x[way],
                       floor + (k > 1 ? 1.5f : 0), at[1] + back * (float)s_step_z[way]);
            }
            return 1;
        }
    }
    return 0;
}

/* The side of a block seen under the pointer, with a square in front of it. */
static int wall_at(uint32_t turn, float x, float y, Wall *wall) {
    uint32_t map = rd(MAP_TILES);
    int count = rd16(MAP_COUNT);
    float nearest = 0;
    Camera camera;
    if (!map || count > MAX_MAP) return 0;
    read_camera(&camera);
    if (wall_here(&camera, turn, x, y, wall)) return 1;
    int roof = roof_over(turn, map, count);
    wall->floor = 0;
    for (int i = 0; i < count; i++) {
        uint32_t tile = map + (uint32_t)i * 16u;
        Square square = square_of(tile);
        if (square.y >= roof) continue;
        float top = top_at(&camera, tile, x, y);
        if (top > 0 && (!nearest || top < nearest)) {
            nearest = top;
            wall->floor = 0;
        }
        if (square_below(map, count, square.x, square.z, square.y)) continue;
        for (int way = 0; way < 4; way++) {
            uint32_t beside = square_below(map, count, square.x - s_step_x[way],
                                           square.z - s_step_z[way], square.y);
            if (!beside) continue;
            Square before = square_of(beside);
            float at[4][3], sum = 0;
            /* the edge between the two squares, then up it */
            float left_x = (float)(square.x + (way == 3));
            float left_z = (float)(square.z + (way == 2));
            int along_x = way == 0 || way == 2;
            corner(at[0], left_x, (float)before.y, left_z);
            corner(at[1], left_x + (float)along_x, (float)before.y, left_z + (float)!along_x);
            corner(at[2], at[1][0], (float)square.y, at[1][2]);
            corner(at[3], at[0][0], (float)square.y, at[0][2]);
            Point q[4];
            int visible = 1;
            for (int k = 0; k < 4 && visible; k++) {
                visible = project(&camera, at[k][0], at[k][1], at[k][2], &q[k]);
                if (visible) sum += q[k].depth;
            }
            if (!visible || !inside(q, x, y) || (nearest && sum / 4 >= nearest)) continue;
            nearest = sum / 4;
            wall->floor = square.y - before.y > 1 ? beside : 0;
            wall->way = way;
            memcpy(wall->at, at, sizeof(at));
        }
    }
    return wall->floor != 0;
}

/* Which way whoever is beside them stands, if the pointer is on that one, or -1. Whether they can
 * be hit is the game's to say, once they are faced: this follows its own test as far as it goes. */
static int enemy_at(uint32_t turn, float x, float y, uint32_t *tile) {
    uint32_t self = rd(turn + TURN_CHARACTER), other = rd(rd(CAMERA) + CHARACTERS);
    Square here = square_of(rd(turn + TURN_TILE));
    Camera camera;
    read_camera(&camera);
    for (int i = 0; other && i < 64; i++, other = rd(other + CHARACTER_NEXT)) {
        uint32_t at = rd(other + CHARACTER_TILE);
        Row area;
        if (other == self || !at || rd8(other + CHARACTER_SIDE) == rd8(self + CHARACTER_SIDE) ||
            (rd(other + 0x858u) & 0x40d80u) || (rd(other + 0x85cu) & 0x400u) ||
            (rd(other + 0x68u) & 0x2000000u))
            continue;
        Square square = square_of(at);
        int way = way_to(here, square);
        uint32_t action = 0;
        if (way < 0 || abs(square.y - here.y) > 1 || !pad_for(turn, way, &action) ||
            is_step(action))
            continue;
        if (body_area(&camera, (float)square.x + 0.5f, (float)square.y, (float)square.z + 0.5f,
                      1.8f, &area) > 0 &&
            x >= area.left && x < area.right && y >= area.top && y < area.bottom) {
            if (tile) *tile = at;
            return way;
        }
    }
    return -1;
}

/* Hitting somebody: turn on the spot, face them, and then Circle is the blow. If the game does not
 * offer it, as through a door, they go back to moving. */
static uint32_t strike(const MapPoll *poll) {
    uint32_t turn = poll->turn | poll->facing;
    if (++s_map.waited > STRIKE_POLLS) {
        stop();
        return poll->facing ? begin_press(BUTTON_TRIANGLE) : 0;
    }
    if (poll->turn) {
        if (s_map.turning || !poll->ready ||
            button_action(turn, BUTTON_TRIANGLE) != BUTTON_TURN)
            return 0;
        s_map.turning = 1;
        return begin_press(BUTTON_TRIANGLE);
    }
    if (!s_map.faced) {
        if (s_map.waited < WALK_SETTLE) return 0;
        s_map.faced = 1;
        return begin_press(pad_for(turn, s_map.strike - 1, NULL));
    }
    if (s_map.waited < WALK_SETTLE || button_action(turn, BUTTON_CIRCLE) != BUTTON_STRIKE) return 0;
    stop();
    return begin_press(BUTTON_CIRCLE);
}

static int is_reachable(uint32_t turn, uint32_t tile) {
    uint32_t tiles[MAX_TILES];
    int count = read_tiles(turn, tiles);
    for (int i = 0; i < count; i++)
        if (tiles[i] == tile) return 1;
    return 0;
}

static int is_low(uint32_t tile) { return rd8(tile + TILE_LOW) & 1; }

/* A square under the pointer that takes crawling to get to: under a cover, or beyond one. The game
 * lists those only once they crawl, and draws the cover over them, so its top counts as well.
 * steps is how far that is. */
static uint32_t crawl_to_at(uint32_t turn, float x, float y, int *steps) {
    static uint8_t far[MAX_MAP];        /* 1 + steps */
    static int queue[MAX_MAP];
    uint32_t map = rd(MAP_TILES), goal = place_at(turn, x, y), under = 0;
    int count = rd16(MAP_COUNT), head = 0, tail = 0;
    if (!goal || !map || count > MAX_MAP) return 0;
    Square top = square_of(goal);
    Camera camera;
    read_camera(&camera);
    if (hidden(&camera, map, count, roof_over(turn, map, count), top_at(&camera, goal, x, y), x, y))
        return 0;
    if (!is_low(goal)) under = square_below(map, count, top.x, top.z, top.y);
    if (under && is_low(under)) goal = under;
    if (is_reachable(turn, goal)) {     /* crawling already */
        *steps = steps_to(goal);
        return is_low(goal) ? goal : 0;
    }
    if (crawling(turn)) return 0;
    memset(far, 0, sizeof(far));
    uint32_t tiles[MAX_TILES];
    int reached = read_tiles(turn, tiles);
    for (int s = 0; s < MAX_TILES; s++)     /* the nearest first */
        for (int i = 0; i < reached; i++) {
            uint32_t at = (tiles[i] - map) / 16u;
            if (at < (uint32_t)count && steps_to(tiles[i]) == s && !far[at]) {
                far[at] = (uint8_t)(1 + s);
                queue[tail++] = (int)at;
            }
        }
    /* from there on through low squares, and past them */
    for (int pass = 0; pass < MAX_TILES && head < tail; pass++) {
        int least = 255;
        for (int i = 0; i < tail; i++)
            if (queue[i] >= 0 && far[queue[i]] < least) least = far[queue[i]];
        for (int i = 0, end = tail; i < end; i++) {
            if (queue[i] < 0 || far[queue[i]] != least) continue;
            uint32_t from = map + (uint32_t)queue[i] * 16u;
            int beyond = is_low(from) || !is_reachable(turn, from);
            queue[i] = -1;
            head++;
            for (int k = 0; k < count && least < 254; k++) {
                uint32_t to = map + (uint32_t)k * 16u;
                if (far[k] || !(beyond || is_low(to)) || square_of(to).y != square_of(from).y ||
                    way_to(square_of(from), square_of(to)) < 0)
                    continue;
                far[k] = (uint8_t)(least + 1);
                queue[tail++] = k;
            }
        }
    }
    *steps = far[(goal - map) / 16u] - 1;
    return *steps > 0 ? goal : 0;
}

static void open_box(const MapPoll *poll, uint32_t tile, int steps, int low) {
    MapMarks *marks = &s_map.marks;
    s_map.box_tile = tile;
    marks->box = 1;
    marks->far = steps > rd8(poll->turn + TURN_CRAWLS_LEFT);
    marks->low = low;
    marks->box_x = poll->x + BOX_WIDTH > 476 ? 476 - BOX_WIDTH : poll->x;
    marks->box_y = poll->y + BOX_ROW * BOX_ROWS > 268 ? 268 - BOX_ROW * BOX_ROWS : poll->y;
    mark_square(marks, tile);
}

static void go_to(uint32_t tile, int posture, int stand, int lean) {
    uint32_t turn = s_map.turn;
    /* no getting up under a cover: crawl out, then stand */
    if (posture == RUNNING && crawling(turn) &&
        button_action(turn, BUTTON_SQUARE) != BUTTON_STAND) {
        posture = AS_THEY_ARE;
        stand = 1;
    }
    stop();
    s_map.walk = tile;
    s_map.posture = posture;
    s_map.stand = stand;
    s_map.lean = lean;
}

static void click(const MapPoll *poll) {
    float x = poll->x, y = poll->y;
    if (poll->look) {
        stop();
        s_map.look = place_at(poll->look, x, y);
        s_map.look_still = LOOK_STILL;
        s_map.look_tries = 0;
        return;
    }
    int enemy = s_map.walk || s_map.strike ? -1 : enemy_at(poll->turn | poll->facing, x, y, NULL);
    if (enemy >= 0) {
        stop();
        s_map.strike = 1 + enemy;
        return;
    }
    if (poll->facing) {
        uint32_t button = face_towards(poll->facing, x, y);
        if (button) begin_press(button);
        return;
    }
    uint32_t turn = poll->turn, here = rd(turn + TURN_TILE), tile = tile_at(turn, x, y);
    int posture = mga2_map_remember() ? AS_THEY_ARE : RUNNING, steps = 0;
    Wall wall;
    if (!tile && on_character(turn, x, y)) tile = here;
    if (tile && tile == here && !s_map.walk) {
        begin_press(BUTTON_CIRCLE);     /* where they stand: finish the move */
    } else if (tile) {
        go_to(tile, posture, 0, 0);
    } else if ((tile = crawl_to_at(turn, x, y, &steps)) != 0) {
        if (steps > rd8(turn + TURN_CRAWLS_LEFT)) open_box(poll, tile, steps, 1);
        else go_to(tile, CRAWLING, !mga2_map_remember(), 0);
    } else if (wall_at(turn, x, y, &wall)) {
        uint32_t action = 0, button = pad_for(turn, wall.way, &action);
        if (wall.floor != here) {
            if (is_reachable(turn, wall.floor)) go_to(wall.floor, posture, 0, 1 + wall.way);
        } else if (button_action(turn, BUTTON_SQUARE) == BUTTON_KNOCK) {
            begin_press(BUTTON_SQUARE);
        } else if (action == PAD_LEAN) {
            begin_press(button);
        }
    }
}

/* The right button on a square asks how to get there. */
static int right_click(const MapPoll *poll) {
    MapMarks *marks = &s_map.marks;
    if (marks->box || s_map.walk) {
        marks->box = 0;
        stop();
        return 1;
    }
    uint32_t tile = poll->turn ? tile_at(poll->turn, poll->x, poll->y) : 0;
    uint32_t here = rd(poll->turn + TURN_TILE);
    if (poll->turn && (tile == here || (!tile && on_character(poll->turn, poll->x, poll->y)))) {
        if (button_action(poll->turn, BUTTON_TRIANGLE) == BUTTON_TURN) begin_press(BUTTON_TRIANGLE);
        return 1;                       /* on them: turn on the spot */
    }
    int low = !tile || is_low(tile), steps = tile ? steps_to(tile) : 0;
    if (!tile && poll->turn) tile = crawl_to_at(poll->turn, poll->x, poll->y, &steps);
    if (!tile) return 0;
    open_box(poll, tile, steps, low);
    return 1;
}

static int box_row(const MapPoll *poll) {
    const MapMarks *marks = &s_map.marks;
    float x = poll->x - marks->box_x, y = poll->y - marks->box_y;
    return x >= 0 && x < BOX_WIDTH && y >= 0 && y < BOX_ROW * BOX_ROWS ? (int)(y / BOX_ROW) : -1;
}

static void click_box(const MapPoll *poll) {
    int row = box_row(poll);
    if (row == BOX_REMEMBER) {
        mga2_map_set_remember(!mga2_map_remember());
        return;
    }
    s_map.marks.box = 0;
    if ((row == BOX_CRAWL && s_map.marks.far) || (row == BOX_RUN && s_map.marks.low)) return;
    if (row == BOX_CRAWL) go_to(s_map.box_tile, CRAWLING, !mga2_map_remember(), 0);
    if (row == BOX_RUN) go_to(s_map.box_tile, RUNNING, 0, 0);
}

/* What the pointer is on, or where they are going. */
static void update_marks(const MapPoll *poll, int kind) {
    MapMarks *marks = &s_map.marks;
    uint32_t turn = poll->turn;
    Wall wall;
    marks->mode = kind;
    marks->going = 0;
    marks->knock = turn && button_action(turn, BUTTON_SQUARE) == BUTTON_KNOCK;
    marks->crawling = turn && crawling(turn);
    marks->posture = turn && can_change(turn);
    marks->turn = turn && button_action(turn, BUTTON_TRIANGLE) == BUTTON_TURN;
    if (marks->box) {
        marks->over = box_row(poll);
        return;
    }
    marks->mark = MARK_NONE;
    if (s_map.walk) {
        mark_square(marks, s_map.walk);
        marks->going = 1;
        return;
    }
    if (!poll->pointing || !(turn | poll->facing) || !poll->ready) return;
    uint32_t enemy = 0;
    if (!s_map.strike && enemy_at(turn | poll->facing, poll->x, poll->y, &enemy) >= 0) {
        mark_square(marks, enemy);
        marks->mark = MARK_ENEMY;
        return;
    }
    if (!turn || s_map.strike) return;
    uint32_t tile = tile_at(turn, poll->x, poll->y);
    if (tile) {
        if (tile != rd(turn + TURN_TILE)) mark_square(marks, tile);
        return;
    }
    int steps = 0;
    if (on_character(turn, poll->x, poll->y)) return;
    if ((tile = crawl_to_at(turn, poll->x, poll->y, &steps)) != 0) {
        mark_square(marks, tile);
        return;
    }
    if (!wall_at(turn, poll->x, poll->y, &wall)) return;
    uint32_t action = 0;
    pad_for(turn, wall.way, &action);
    if (wall.floor == rd(turn + TURN_TILE) ? action == PAD_LEAN || marks->knock
                                           : is_reachable(turn, wall.floor)) {
        memcpy(marks->at, wall.at, sizeof(marks->at));
        marks->mark = MARK_WALL;
    }
}

const MapMarks *mga2_map_marks_now(void) { return &s_map.marks; }

int mga2_map_pointer(const MapPoll *poll, uint32_t *buttons) {
    uint32_t turn = poll->turn | poll->facing | poll->look;
    int kind = poll->turn ? MAP_MOVE : poll->facing ? MAP_FACE : poll->look ? MAP_LOOK : 0;
    *buttons = 0;
    if (turn != s_map.turn || kind != s_map.kind) {
        /* turning on the spot, and each turn there, looks like moving for a moment */
        if (s_map.strike && turn == s_map.turn) s_map.waited = 0;
        else stop();
        s_map.marks.box = 0;
        s_map.turn = turn;
        s_map.kind = kind;
    }
    if (poll->other) {
        stop();
        s_map.marks.box = 0;
        update_marks(poll, kind);
        s_map.press = 0;
        s_map.polls = GAP_POLLS;
        return 0;
    }
    int taken = poll->right && turn && right_click(poll);
    if (poll->right && !taken) stop();
    if (poll->clicked && turn && !s_map.press) {
        if (s_map.marks.box) click_box(poll);
        else click(poll);
    }
    update_marks(poll, kind);
    /* The game skips reading the pad for a few frames now and then, so hold a button until it
     * has seen it, and leave it up until it has seen that. */
    uint32_t held = (uint32_t)rd16(PAD_HELD);
    if (s_map.press) {
        if (s_map.polls > 0) s_map.polls--;
        if (s_map.polls > 0 || (!(held & s_map.press) && s_map.unread-- > 0)) {
            *buttons = s_map.press;
            return 1;
        }
        s_map.last = s_map.press;
        s_map.press = 0;
        s_map.polls = GAP_POLLS;
        s_map.unread = UNREAD_POLLS;
        return 1;
    }
    if (s_map.last) {
        if (s_map.polls > 0) {
            s_map.polls--;
            return 1;
        }
        if ((held & s_map.last) && s_map.unread-- > 0) return 1;
        s_map.last = 0;
    }
    if (s_map.walk) *buttons = walk(poll);
    else if (s_map.strike) *buttons = strike(poll);
    else if (s_map.look) *buttons = look_round();
    else return taken || s_map.marks.box;
    return 1;
}
