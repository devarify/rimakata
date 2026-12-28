#ifndef RK_LOGO_H
#define RK_LOGO_H

#include "draw.h"

/* What the logo is made of, as in tools/make_logo.py. The opening screen and the page about the app are drawn with it. */
#define LOGO_GROUND 0x3B0D22
#define LOGO_INK 0xFFE9EE
#define LOGO_PINK 0xFF86A5

typedef struct {
    lv_obj_t *sheet;
    int gap;       /* marks left out at the top, to make room for a button: 0 or an odd number */
    int from, lit; /* those that shine, clockwise from the first one after the gap. Past the last one they go on with the first */
} logo_ring;

/* As large as the screen, with the marks around it. The ring has to stay where it is for as long as the sheet is there. */
lv_obj_t *logo_sheet(lv_obj_t *parent, logo_ring *ring);
int logo_marks(const logo_ring *ring);
/* Others shine now. Only what has changed is drawn again. */
void logo_turn(logo_ring *ring, int from, int lit);
/* The three signs in the middle: y is where their middle is, percent how large they are. */
void logo_signs(lv_obj_t *parent, int y, int percent);

#endif
