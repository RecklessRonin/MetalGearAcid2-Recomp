#ifndef MGA2_MAP_POINTER_H
#define MGA2_MAP_POINTER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The map's share of one poll of the pointer. At most one of the first three is set. */
typedef struct {
    uint32_t turn;                  /* choosing a square to walk to */
    uint32_t facing;                /* turning on the spot */
    uint32_t look;                  /* looking round the map */
    int ready;                      /* the game takes a step now */
    int clicked;                    /* the left button, on none of the menu's own spots */
    int right;                      /* the right button, let go without a drag */
    int other;                      /* something else takes over: a key, a controller, a menu */
    int pointing;                   /* the mouse is what the player uses */
    float x, y;
} MapPoll;

enum { MAP_MOVE = 1, MAP_FACE, MAP_LOOK };
enum { MARK_NONE, MARK_SQUARE, MARK_WALL, MARK_ENEMY };
enum { BOX_CRAWL, BOX_RUN, BOX_REMEMBER, BOX_ROWS };
#define BOX_WIDTH 132.0f
#define BOX_ROW 15.0f

/* What to show on the map for it, drawn by map_marks.c. */
typedef struct {
    int mode;                       /* one of the first list, or 0 when not on the map */
    int mark;                       /* what a click would act on */
    int going;                      /* already on the way there */
    float at[4][3];                 /* its corners in squares, heights and squares */
    int box, over;                  /* the box to choose crawling from, and its row pointed at */
    float box_x, box_y;
    int far;                        /* too far to crawl */
    int low;                        /* no way there but crawling */
    int knock, posture, crawling, turn;   /* what can be done from here, and how they are */
} MapMarks;
const MapMarks *mga2_map_marks_now(void);

/* Called by the menu pointer once per poll. Returns whether the map took this poll, and which
 * buttons it holds down now. */
int mga2_map_pointer(const MapPoll *poll, uint32_t *buttons);

#ifdef __cplusplus
}
#endif

#endif
