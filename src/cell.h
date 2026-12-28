#ifndef RK_CELL_H
#define RK_CELL_H

#include <stdbool.h>
#include <stdint.h>

/* How much the battery still holds. The gauge tells the percentage and the current; what flowed while the percentage moved
 * by a good part gives the whole. No guess is made before that. */
#define CELL_NEW_MAH 1450 /* of a new Disc, as FiiO gives it */
#define CELL_SPAN 20      /* the least that has to flow in or out in one go, in percent */

/* From the last visits; 0 when nothing was measured yet. */
void cell_start(int mah);
/* microamps: into the battery above 0, out of it below. Call every few seconds, also while the screen is dark. */
void cell_feed(uint64_t now, int percent, long microamps);
/* The last whole measurement, or 0. */
int cell_mah(void);
/* Percent seen so far of the measurement under way. */
int cell_span(void);
/* What is left of a new battery, 1 to 100. */
int cell_health(int mah);

#endif
