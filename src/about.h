#ifndef RK_ABOUT_H
#define RK_ABOUT_H

#include <stdbool.h>

#include "draw.h"

/* The page about the app, drawn like its logo. Here a newer version is looked for and fetched, but only when somebody asks:
 * the marks around the page run while something is looked for, and fill up with what has arrived. */
void about_show(lv_obj_t *page, action pick_wifi, action tell_news);
/* Keeps the marks going; *next gets less when that has to be soon. False when there is something else to say: then the page
 * is to be shown anew. */
bool about_refresh(int *next);

/* The page says that the new version is opened. */
bool about_opens(void);

#endif
