#ifndef RK_GUARD_H
#define RK_GUARD_H

#include <stdbool.h>

/* When the whole Disc restarts, everything in memory is lost. So the steps of each visit go to the card right away
 * (jejak.txt), and a mark in the data folder tells the next visit that this one never ended well. */

/* True when the last visit broke off in its first minute: start with as little as possible.
 * Its steps are kept as jejak-restart.txt. */
bool guard_start(const char *data, const char *app);
/* One step, on the card before this returns. Ignored before guard_start and after guard_stop. */
void guard_step(const char *format, ...) __attribute__((format(printf, 1, 2)));
/* One step that may still be lost: for things that happen while the finger moves. Written down within two seconds. */
void guard_soon(const char *format, ...) __attribute__((format(printf, 1, 2)));
/* A clean end. */
void guard_stop(void);
/* Notes which signal ended the program. Only the real app does this; the tests have their own way. */
void guard_signals(void);

#endif
