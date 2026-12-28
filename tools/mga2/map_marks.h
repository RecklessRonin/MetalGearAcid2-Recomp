#ifndef MGA2_MAP_MARKS_H
#define MGA2_MAP_MARKS_H

#ifdef __cplusplus
extern "C" {
#endif

/* What the player with a mouse or keyboard sees on the map: the square or wall a click would act
 * on, the box a right click opens, and a line about the keys. Drawn with ui.h over the picture;
 * map_pointer.c decides what there is to show. Returns whether anything was drawn. */
int mga2_map_marks(void);

/* "Remember last action": go on crawling or standing until told otherwise. */
int mga2_map_remember(void);
void mga2_map_set_remember(int on);

#ifdef __cplusplus
}
#endif

#endif
