#ifndef RK_USAGE_H
#define RK_USAGE_H

#include <stdint.h>

/* What music takes from the battery while the screen is dark, for each way the sound can go: something to hold against the Disc's
 * own player. It is worked out from the current, so it shows within minutes, and not only when the percentage has moved. */
#define USAGE_WAYS 3    /* the socket, Bluetooth, USB */
#define USAGE_LEAST 10  /* minutes; before that nothing is told */
#define USAGE_MOST 120  /* minutes; what was longer ago counts less and less */

typedef struct {
    int microamps, minutes; /* on average, over so long */
} usage;

/* As it was at the last visit. */
void usage_start(const usage was[USAGE_WAYS]);
/* Call every few seconds, also while the screen is dark. way: -1 while no music plays, or the screen is lit. microamps: as cell_feed. */
void usage_feed(uint64_t now, int way, long microamps);
usage usage_of(int way);
/* In an hour, in tenths of a percent of what the battery holds, and how many hours a full one lasts. 0: not known yet. */
int usage_tenths(int way);
int usage_hours(int way);

#endif
