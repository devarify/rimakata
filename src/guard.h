#ifndef RK_GUARD_H
#define RK_GUARD_H

#include <stdbool.h>
#include <stddef.h>

/* When the whole Disc restarts, everything in memory is lost. So the steps of each visit go to the card right away
 * (jejak.txt), and a mark in the data folder tells the next visit that this one never ended well. The card can take
 * seconds, so nobody waits for it, except in the visit after one that broke off: there each step is on the card before
 * the next thing happens. */

/* True when the last visit broke off in its first minute: start with as little as possible.
 * The steps of the visit before are kept: as jejak-lalu.txt when it was closed, and as jejak-restart.txt when it broke off,
 * whenever that was. */
bool guard_start(const char *data, const char *app);
/* Before that: a newer version takes over from the one that fetched it, so the steps go on in the same file. */
void guard_goes_on(void);
/* One step, on its way to the card at once. Ignored before guard_start and after guard_stop. */
void guard_step(const char *format, ...) __attribute__((format(printf, 1, 2)));
/* One step that isn't urgent, for things that happen all the time. Written down within two seconds. */
void guard_soon(const char *format, ...) __attribute__((format(printf, 1, 2)));
/* The last steps of this visit, in whole rows, also when the card is slow or its file is full. */
#define GUARD_LAST 6000
void guard_last(char out[GUARD_LAST + 1]);
/* A clean end. */
void guard_stop(void);
/* After that: one more step, for what only went wrong then. */
void guard_after(const char *format, ...) __attribute__((format(printf, 1, 2)));
/* The same, when the Disc was to be switched off and is still on. The steps are kept as jejak-menyala.txt, so the next visit
 * doesn't write over them. */
void guard_still_on(const char *format, ...) __attribute__((format(printf, 1, 2)));
/* Notes which signal ended the program. Only the real app does this; the tests have their own way. */
void guard_signals(void);

#endif
