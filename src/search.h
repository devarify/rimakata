#ifndef RK_SEARCH_H
#define RK_SEARCH_H

#include "library.h"

/* The songs whose title, artist or album have all these words, best first; caller frees. A word may be only the beginning
 * of one, accents and signs don't matter, and spaces may be left out: "sheilaon7" is "Sheila On 7". */
int *search_songs(const library *lib, const char *what, int *count);
/* The names are kept ready for the next letter that is typed. Call this when that is over, or the library changes. */
void search_forget(void);

#endif
