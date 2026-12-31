#ifndef RK_SEARCH_H
#define RK_SEARCH_H

#include "library.h"

/* The songs whose title, artist or album have all these words, best first; caller frees. A word may be only the beginning
 * of one, accents and signs don't matter, and spaces may be left out: "sheilaon7" is "Sheila On 7". When nothing has them,
 * the names that come closest are meant, for fingers are wider than keys: "semja" is "Senja".
 * by, if it isn't NULL: the title, artist or album that the first of them was found by. */
int *search_songs(const library *lib, const char *what, int *count, const char **by);
/* The same without what only comes close, which takes some twenty times as long: for each letter that is typed. */
int *search_exactly(const library *lib, const char *what, int *count, const char **by);
/* Then what comes close, but only for a moment, so whoever types isn't kept waiting: false when there is more to look at. Then call
 * it again with the same words; with others it begins anew. */
bool search_closer(const library *lib, const char *what, int *count, const char **by);
extern int search_step_ms; /* that moment; for tests, 0 is one song */
/* The names are kept ready for the next letter that is typed. Call this when that is over, or the library changes. */
void search_forget(void);

#endif
