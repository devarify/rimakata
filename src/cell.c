#include "cell.h"

#include <stdlib.h>

#include "guard.h"

#define LONGEST_GAP_MS 60000 /* nobody knows what happened in between */
#define LEAST_UA 15000       /* below this it neither fills nor empties */
#define ONE_PERCENT (CELL_NEW_MAH * 3.6e9 / 100) /* of a new battery, counted like flowed */

static struct {
    int from, last;  /* percent: where the count began (-1: not yet), and as last seen */
    int way;         /* 1 fills, -1 empties */
    long current;
    uint64_t at;
    double flowed;   /* microamps times milliseconds, always positive */
    double stepped;  /* what had flowed when the percentage moved last */
    int mah, span;   /* the result, and how much of the battery it is made of */
} cell = {.from = -1, .last = -1};

static void again(void)
{
    cell.from = -1;
    cell.flowed = 0;
    cell.span = 0;
}

void cell_start(int mah)
{
    again();
    cell.last = -1;
    cell.way = 0;
    cell.at = 0;
    cell.mah = mah;
}

void cell_feed(uint64_t now, int percent, long microamps)
{
    int way = microamps > LEAST_UA ? 1 : microamps < -LEAST_UA ? -1 : 0;
    if (percent < 0 || !way || way != cell.way || now - cell.at > LONGEST_GAP_MS || (percent - cell.last) * way < 0)
        again();
    else if (cell.from >= 0)
        cell.flowed += (labs(microamps) + labs(cell.current)) / 2.0 * (double)(now - cell.at);
    /* Counted from step to step: right after one, the percentage is the most exact. */
    if (percent >= 0 && way && way == cell.way && percent != cell.last && cell.last >= 0) {
        double due = (cell.flowed - cell.stepped) / ONE_PERCENT;
        if (cell.from >= 0 && (abs(percent - cell.last) > due + 1.6 || due > 4))
            again(); /* the gauge put itself right, or had stood still: what it says doesn't come from what flowed */
        if (cell.from < 0)
            cell.from = percent;
        cell.stepped = cell.flowed;
        cell.span = abs(percent - cell.from);
        if (cell.span >= CELL_SPAN) {
            double mah = cell.flowed / 3.6e9 * 100 / cell.span;
            if (mah >= CELL_NEW_MAH * 0.2 && mah <= CELL_NEW_MAH * 1.3) { /* else the gauge counts in another way than thought */
                if (cell.span % 10 == 0)
                    guard_soon("battery: holds %d mAh, from %d %% to %d %%", (int)mah, cell.from, percent);
                cell.mah = (int)(mah + 0.5);
            }
        }
    }
    cell.last = percent;
    cell.way = way;
    cell.current = microamps;
    cell.at = now;
}

int cell_mah(void)
{
    return cell.mah;
}

int cell_span(void)
{
    return cell.span;
}

int cell_health(int mah)
{
    int percent = (mah * 100 + CELL_NEW_MAH / 2) / CELL_NEW_MAH;
    return percent > 100 ? 100 : percent < 1 ? 1 : percent;
}
