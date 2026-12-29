#ifndef RK_ROLL_H
#define RK_ROLL_H

#include "draw.h"

/* A list that only holds the rows in sight, so twenty thousand songs open as fast as ten. One at a time. */
typedef struct {
    char title[300], sub[300], right[60];
    const char *symbol;   /* an icon in place of the picture */
    const char *art_path; /* a song of the album whose cover belongs here */
    uint64_t art;         /* 0: no picture */
    bool round;           /* people get a round picture */
    bool on, off;         /* playing now; can't be chosen */
    bool more;            /* has a menu of its own, behind the dots or a long press */
} roll_row;

typedef struct {
    int count, head; /* head: space above the first row, in pixels */
    void (*describe)(int i, roll_row *row);
    action tap, more;
    /* Rows can be put in another order: by the sign on the right they are taken along, and what is tapped on the left is given
     * to take. from is the row that was taken, to the place where it was put down. May be NULL. */
    void (*move)(int from, int to);
    action take;
    const char *(*name)(int i); /* for the letters while dragging along the edge; may be NULL */
} roll_spec;

#define ROW_HEIGHT 62

/* Returns the scrolling part, so a page can put its own things in the head. */
lv_obj_t *roll_create(lv_obj_t *page, const roll_spec *spec, int scroll);
void roll_close(void);
bool roll_open(void);
int roll_scroll(void);
/* Puts this row in the middle. */
void roll_show(int i);
/* Fills all rows again: another song plays now, for example. */
void roll_update(void);
/* Asks for the covers in sight, `first` before them, and shows what is there. */
void roll_pictures(const cover_job *first);
/* True while the finger is on the letters or takes a row along: then it is no swipe. */
bool roll_letters(void);

#endif
