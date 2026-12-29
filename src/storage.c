#include "storage.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/vfs.h>

#include "guard.h"
#include "util.h"

#define IN_MEMORY 0x01021994 /* tmpfs: without a card, that is where its empty folder lies */

static struct {
    char path[STORAGE_PLACES][600];
    void (*changed)(void);
} set;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static storage_space seen[STORAGE_PLACES];
static pthread_t thread;
static bool started; /* the thread is still to be joined */
static atomic_bool busy, news;

static storage_space ask(const char *path)
{
    struct statfs s;
    storage_space space = {.asked = true};
    if (statfs(path, &s) == 0 && s.f_type != IN_MEMORY) {
        uint64_t block = (uint64_t)(s.f_frsize ? s.f_frsize : s.f_bsize);
        space.total = (uint64_t)s.f_blocks * block;
        space.left = (uint64_t)s.f_bavail * block;
    }
    return space;
}

static void *look(void *unused)
{
    (void)unused;
    storage_space now[STORAGE_PLACES];
    int took[STORAGE_PLACES];
    memset(now, 0, sizeof(now)); /* also what lies between the members: they are compared as a whole */
    for (int i = 0; i < STORAGE_PLACES; ++i) {
        uint64_t from = now_ms();
        storage_space space = ask(set.path[i]);
        now[i].asked = space.asked;
        now[i].total = space.total;
        now[i].left = space.left;
        took[i] = (int)(now_ms() - from);
    }
    pthread_mutex_lock(&lock);
    bool other = memcmp(seen, now, sizeof(seen)) != 0, another = !seen[0].asked || seen[0].total != now[0].total || seen[1].total != now[1].total;
    memcpy(seen, now, sizeof(seen));
    pthread_mutex_unlock(&lock);
    if (another) /* what is written meanwhile, like this row, is no news */
        guard_soon("storage: card %d of %d MB left, %d ms; inside %d of %d MB, %d ms", (int)(now[0].left / 1000000), (int)(now[0].total / 1000000), took[0], (int)(now[1].left / 1000000),
                   (int)(now[1].total / 1000000), took[1]);
    busy = false;
    if (other) {
        news = true;
        set.changed();
    }
    return NULL;
}

void storage_start(const char *card, const char *inner, void (*changed)(void))
{
    snprintf(set.path[STORAGE_CARD], sizeof(set.path[0]), "%s", card);
    snprintf(set.path[STORAGE_INNER], sizeof(set.path[0]), "%s", inner);
    set.changed = changed;
    memset(seen, 0, sizeof(seen));
    news = false;
}

void storage_look(void)
{
    if (busy)
        return;
    storage_stop();
    busy = true;
    started = pthread_create(&thread, NULL, look, NULL) == 0;
    if (!started)
        busy = false;
}

bool storage_news(void)
{
    return atomic_exchange(&news, false);
}

storage_space storage_get(storage_place which)
{
    pthread_mutex_lock(&lock);
    storage_space space = seen[which];
    pthread_mutex_unlock(&lock);
    return space;
}

void storage_stop(void)
{
    if (started)
        pthread_join(thread, NULL);
    started = false;
}
