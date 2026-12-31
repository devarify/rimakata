#include "usage.h"

#include <stdbool.h>

#include "cell.h"
#include "guard.h"
#include "util.h"

#define LONGEST_GAP_MS 60000 /* nobody knows what happened in between */
#define LEAST_UA 15000       /* below this the battery isn't what feeds it */
#define MINUTE_MS 60000.0

static struct {
    double taken, ms; /* microamps times milliseconds, and in how many */
    double visit;     /* ms of this visit */
    double told;      /* of those, when it was written down last */
} ways[USAGE_WAYS];
static int last_way = -1;
static long last_current;
static uint64_t last_at;

static bool is_way(int way)
{
    return way >= 0 && way < USAGE_WAYS;
}

void usage_start(const usage was[USAGE_WAYS])
{
    last_way = -1;
    for (int i = 0; i < USAGE_WAYS; ++i) {
        ways[i].ms = was[i].minutes * MINUTE_MS;
        ways[i].taken = was[i].microamps * ways[i].ms;
        ways[i].visit = ways[i].told = 0;
    }
}

/* After the first minutes of a visit, and then every hour. */
static void tell(int way)
{
    static const char *const names[USAGE_WAYS] = {"the socket", "Bluetooth", "USB"};
    double due = ways[way].told ? ways[way].told + 60 * MINUTE_MS : USAGE_LEAST * MINUTE_MS;
    if (ways[way].visit < due)
        return;
    int tenths = usage_tenths(way);
    if (tenths)
        guard_soon("battery: music through %s takes %d mA, %d.%d %% an hour, in the dark", names[way], (usage_of(way).microamps + 500) / 1000, tenths / 10, tenths % 10);
    ways[way].told = ways[way].visit;
}

void usage_feed(uint64_t now, int way, long microamps)
{
    bool counts = is_way(way) && microamps < -LEAST_UA;
    if (counts && way == last_way && now > last_at && now - last_at <= LONGEST_GAP_MS) {
        double ms = (double)(now - last_at);
        ways[way].taken -= (double)(microamps + last_current) / 2 * ms;
        ways[way].ms += ms;
        ways[way].visit += ms;
        if (ways[way].ms > USAGE_MOST * MINUTE_MS) {
            ways[way].taken *= USAGE_MOST * MINUTE_MS / ways[way].ms;
            ways[way].ms = USAGE_MOST * MINUTE_MS;
        }
        tell(way);
    }
    last_way = counts ? way : -1;
    last_current = microamps;
    last_at = now;
}

usage usage_of(int way)
{
    if (!is_way(way) || ways[way].ms < MINUTE_MS)
        return (usage){0, 0};
    return (usage){(int)(ways[way].taken / ways[way].ms + 0.5), (int)(ways[way].ms / MINUTE_MS + 0.001)};
}

int usage_tenths(int way)
{
    usage u = usage_of(way);
    double holds = (cell_mah() ? cell_mah() : CELL_NEW_MAH) * 1000.0;
    return u.minutes < USAGE_LEAST ? 0 : (int)(u.microamps / holds * 1000 + 0.5);
}

int usage_hours(int way)
{
    int tenths = usage_tenths(way);
    return tenths ? (1000 + tenths / 2) / tenths : 0;
}
