#ifndef MGA2_HUD_PARTS_H
#define MGA2_HUD_PARTS_H

enum {
    HUD_LABELS = 1,     /* beside characters */
    HUD_ALERT = 2,      /* the alert meter */
    HUD_STATUS = 4,     /* the panel at the top left */
    HUD_DIAL = 8,       /* the camera's dial, with its letters and backing */
    HUD_BUTTONS = 16    /* the D-pad and buttons on screen, with the count of moves */
};

/* Hides these parts, as asked in the graphics settings. Call once per picture. Only what is
 * drawn changes. */
void mga2_hud_parts_step(unsigned hide);

#endif
