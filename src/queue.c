#include "queue.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "util.h"

typedef queue_item item;

static item *items;
static int count, at;
static bool shuffled, arranged;
static unsigned int changes;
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
    arranged = false;
    ++changes;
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
    arranged = false;
    ++changes;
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
    ++changes;
    return true;
}

bool queue_added(void) { return count && items[at].added; }

void queue_drop_added(void)
{
    int kept = at + 1;
    for (int i = at + 1; i < count; ++i)
        if (!items[i].added)
            items[kept++] = items[i];
    changes += kept != count;
    count = count ? kept : 0;
}

/* ---- by hand ---- */

/* Without shuffle the order on the page is the only one there is. */
static void touched(void)
{
    for (int i = 0; !shuffled && i < count; ++i)
        items[i].home = i;
    arranged = true;
    ++changes;
}

bool queue_move(int from, int to)
{
    if (from < 0 || from >= count || to < 0 || to >= count || from == to)
        return false;
    item it = items[from];
    if (from < to)
        memmove(items + from, items + from + 1, sizeof(*items) * (size_t)(to - from));
    else
        memmove(items + to + 1, items + to, sizeof(*items) * (size_t)(from - to));
    it.added = false;
    items[to] = it;
    at = at == from ? to : at + (from > at && to <= at) - (from < at && to >= at);
    touched();
    return true;
}

bool queue_remove(int place, item *gone)
{
    if (place < 0 || place >= count || place == at)
        return false;
    *gone = items[place];
    memmove(items + place, items + place + 1, sizeof(*items) * (size_t)(--count - place));
    at -= place < at;
    touched();
    return true;
}

static bool put(int place, item it)
{
    item *more = realloc(items, sizeof(*items) * (size_t)(count + 1));
    if (!more)
        return false;
    items = more;
    for (int i = 0; i < count; ++i) /* no two of them have the same home */
        items[i].home += items[i].home >= it.home;
    memmove(items + place + 1, items + place, sizeof(*items) * (size_t)(count - place));
    items[place] = it;
    at += count && place <= at;
    ++count;
    touched();
    return true;
}

bool queue_put_back(int place, item it)
{
    return place >= 0 && place <= count && put(place, it);
}

bool queue_insert(int track)
{
    return queue_insert_all(&track, 1);
}

bool queue_insert_all(const int *tracks, int n)
{
    item *more = n > 0 ? realloc(items, sizeof(*items) * (size_t)(count + n)) : NULL;
    if (!more)
        return false;
    items = more;
    int place = count ? at + 1 : 0, home = count ? items[at].home + 1 : 0;
    for (int i = 0; i < count; ++i) /* no two of them have the same home */
        items[i].home += items[i].home >= home ? n : 0;
    memmove(items + place + n, items + place, sizeof(*items) * (size_t)(count - place));
    for (int i = 0; i < n; ++i)
        items[place + i] = (item){tracks[i], home + i, false};
    count += n;
    touched();
    return true;
}

bool queue_arranged(void) { return arranged; }
unsigned int queue_changes(void) { return changes; }
queue_item queue_get(int place) { return place >= 0 && place < count ? items[place] : (item){-1, 0, false}; }

bool queue_restore(const item *list, int n, int home)
{
    int now = -1;
    for (int i = 0; i < n; ++i)
        if (list[i].home == home)
            now = i;
    item *fresh = now >= 0 ? malloc(sizeof(*fresh) * (size_t)n) : NULL;
    if (!fresh)
        return false;
    memcpy(fresh, list, sizeof(*fresh) * (size_t)n);
    free(items);
    items = fresh;
    count = n;
    at = now;
    order.count = 0;
    arranged = true;
    ++changes;
    return true;
}

/* ---- in a file ---- */

bool queue_write(const char *path, const library *lib)
{
    char *data = NULL;
    size_t length = 0;
    FILE *f = open_memstream(&data, &length);
    if (!f)
        return false;
    for (int i = 0; i < count; ++i)
        if (items[i].track >= 0 && items[i].track < lib->track_count)
            fprintf(f, "%016llx %d %d\n", (unsigned long long)hash_text(lib->tracks[items[i].track].path), items[i].home, items[i].added);
    bool ok = fclose(f) == 0 && write_file(path, data, length);
    free(data);
    return ok;
}

typedef struct {
    uint64_t name;
    int track;
} known;

static int compare_known(const void *a, const void *b)
{
    uint64_t x = ((const known *)a)->name, y = ((const known *)b)->name;
    return (x > y) - (x < y);
}

bool queue_read(const char *path, const library *lib, int home)
{
    int n = lib ? lib->track_count : 0, found = 0, room = 0;
    char *data = n ? read_file(path, 4 << 20, NULL) : NULL, *next = NULL;
    known *all = data ? malloc(sizeof(*all) * (size_t)n) : NULL;
    item *list = NULL;
    for (int i = 0; all && i < n; ++i)
        all[i] = (known){hash_text(lib->tracks[i].path), i};
    if (all)
        qsort(all, (size_t)n, sizeof(*all), compare_known);
    for (char *row = all ? strtok_r(data, "\n", &next) : NULL; row; row = strtok_r(NULL, "\n", &next)) {
        unsigned long long name;
        int place, by_itself;
        if (sscanf(row, "%llx %d %d", &name, &place, &by_itself) != 3 || place < 0 || place > 1000000)
            continue;
        const known *k = bsearch(&(known){.name = name}, all, (size_t)n, sizeof(*all), compare_known);
        if (!k)
            continue;
        if (found == room) {
            item *more = realloc(list, sizeof(*list) * (size_t)(room += 256));
            if (!more)
                break;
            list = more;
        }
        list[found++] = (item){k->track, place, by_itself != 0};
    }
    bool ok = found && queue_restore(list, found, home);
    free(list);
    free(all);
    free(data);
    return ok;
}

void queue_set_shuffle(bool on)
{
    if (on == shuffled)
        return;
    shuffled = on;
    order.count = 0;
    ++changes;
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
    ++changes;
    at = next < kept ? next : 0;
    if (!kept)
        queue_clear();
    return now;
}
