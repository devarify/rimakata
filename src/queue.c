#include "queue.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    int track, home; /* home: its place without shuffle */
    bool added;      /* by itself, after the songs that were chosen */
} item;

static item *items;
static int count, at;
static bool shuffled;
static repeat_mode repeat;
static queue_order order;

static int compare_home(const void *a, const void *b)
{
    return ((const item *)a)->home - ((const item *)b)->home;
}

void queue_clear(void)
{
    free(items);
    items = NULL;
    count = at = 0;
    order.count = 0;
}

/* The current song stays first, the rest follows in any order: the same one for the same number. */
static void mix(unsigned int seed)
{
    order = (queue_order){seed, at, count};
    if (count < 2)
        return;
    item now = items[at];
    items[at] = items[0];
    items[0] = now;
    at = 0;
    for (int i = count - 1; i > 1; --i) {
        unsigned int x = seed += 0x9E3779B9; /* the well-known splitmix32 */
        x = (x ^ x >> 16) * 0x21F0AAAD;
        x = (x ^ x >> 15) * 0x735A2D97;
        x ^= x >> 15;
        int k = 1 + (int)(x % (unsigned int)i);
        item t = items[i];
        items[i] = items[k];
        items[k] = t;
    }
}

bool queue_set(const int *tracks, int n, int start)
{
    item *fresh = n > 0 ? malloc(sizeof(*fresh) * (size_t)n) : NULL;
    if (!fresh)
        return false;
    for (int i = 0; i < n; ++i)
        fresh[i] = (item){tracks[i], i, false};
    free(items);
    items = fresh;
    count = n;
    at = start < 0 || start >= n ? 0 : start;
    order.count = 0;
    if (shuffled)
        mix((unsigned int)rand());
    return true;
}

static void stand_at(int home)
{
    for (int i = 0; i < count; ++i)
        if (items[i].home == home)
            at = i;
}

bool queue_set_again(const int *tracks, int n, int now, queue_order how)
{
    bool same = shuffled && how.count == n && how.first >= 0 && how.first < n && now >= 0 && now < n;
    if (!queue_set(tracks, n, same ? how.first : now))
        return false;
    if (same) {
        qsort(items, (size_t)count, sizeof(*items), compare_home);
        at = how.first;
        mix(how.seed);
        stand_at(now);
    }
    return true;
}

queue_order queue_mixed(void) { return order.count ? order : (queue_order){0}; }
int queue_home(void) { return count ? items[at].home : 0; }
int queue_count(void) { return count; }
int queue_at(void) { return at; }
int queue_track(int place) { return place >= 0 && place < count ? items[place].track : -1; }
int queue_current(void) { return queue_track(at); }
bool queue_shuffle(void) { return shuffled; }
void queue_set_repeat(repeat_mode mode) { repeat = mode; }
repeat_mode queue_repeat(void) { return repeat; }

bool queue_jump(int place)
{
    if (place < 0 || place >= count)
        return false;
    at = place;
    return true;
}

int queue_step(int by, bool ended)
{
    if (!count)
        return -1;
    if (ended && repeat == REPEAT_ONE)
        return queue_current();
    int to = at + by;
    if (ended && repeat == REPEAT_OFF && to >= count)
        return -1;
    at = (to % count + count) % count; /* asked for by hand it goes round */
    return queue_current();
}

int queue_peek(int ahead)
{
    if (!count)
        return -1;
    return items[((at + ahead) % count + count) % count].track;
}

int queue_next(void)
{
    if (!count || repeat == REPEAT_ONE)
        return queue_current();
    return at + 1 < count ? items[at + 1].track : repeat == REPEAT_ALL ? items[0].track : -1;
}

bool queue_append(int track)
{
    item *more = realloc(items, sizeof(*items) * (size_t)(count + 1));
    if (!more)
        return false;
    items = more;
    int home = 0;
    for (int i = 0; i < count; ++i) /* there are gaps when songs left the card */
        home = items[i].home >= home ? items[i].home + 1 : home;
    items[count++] = (item){track, home, true};
    return true;
}

bool queue_added(void) { return count && items[at].added; }

void queue_drop_added(void)
{
    int kept = at + 1;
    for (int i = at + 1; i < count; ++i)
        if (!items[i].added)
            items[kept++] = items[i];
    count = count ? kept : 0;
}

bool queue_insert(int track)
{
    item *more = realloc(items, sizeof(*items) * (size_t)(count + 1));
    if (!more)
        return false;
    items = more;
    int home = count ? items[at].home + 1 : 0, place = count ? at + 1 : 0;
    for (int i = 0; i < count; ++i)
        items[i].home += items[i].home >= home;
    memmove(items + place + 1, items + place, sizeof(*items) * (size_t)(count - place));
    items[place] = (item){track, home, false};
    ++count;
    return true;
}

void queue_set_shuffle(bool on)
{
    if (on == shuffled)
        return;
    shuffled = on;
    order.count = 0;
    if (on) {
        mix((unsigned int)rand());
        return;
    }
    if (!count)
        return;
    int home = items[at].home;
    qsort(items, (size_t)count, sizeof(*items), compare_home);
    stand_at(home);
}

int queue_renumber(const int *fresh, int n)
{
    int kept = 0, now = -1, next = 0;
    for (int i = 0; i < count; ++i) {
        int t = items[i].track >= 0 && items[i].track < n ? fresh[items[i].track] : -1;
        if (i == at)
            next = kept;
        if (t < 0)
            continue;
        if (i == at)
            now = t;
        items[kept] = items[i];
        items[kept++].track = t;
    }
    count = kept;
    at = next < kept ? next : 0;
    if (!kept)
        queue_clear();
    return now;
}
