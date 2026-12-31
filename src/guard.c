#include "guard.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "util.h"

#define MOST_BYTES (128 << 10)

static char mark[700], path[700], last[700], broken[700], still_on[700];
static atomic_int fd = -1;
static atomic_bool opened = true; /* or tried to: before a visit there is nothing to open */
static long written;
static char waits[6000]; /* steps that are not on the card yet */
static size_t waiting;
static char recent[GUARD_LAST]; /* the last ones, written down or not */
static size_t recent_size;
static bool marked, hurry, quit, goes_on;
static atomic_bool careful; /* the visit before broke off, and the first minute of this one isn't over */
static uint64_t began;
static pthread_t thread;
static bool running;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER, file_lock = PTHREAD_MUTEX_INITIALIZER; /* file_lock is taken first */
static pthread_cond_t wake;

/* After this long a visit counts as good. */
static uint64_t good_after(void)
{
#ifdef RK_TEST
    if (getenv("RIMAKATA_GOOD_MS"))
        return strtoul(getenv("RIMAKATA_GOOD_MS"), NULL, 10);
#endif
    return 60000;
}

static size_t compose(char *row, size_t size, const char *format, va_list list)
{
    int n = snprintf(row, size, "%6.1f  %3.0f MB  ", (double)(now_ms() - began) / 1000, memory_free() / 1048576);
    int more = vsnprintf(row + n, size - (size_t)n - 1, format, list);
    n += more < 0 ? 0 : more < (int)size - n - 1 ? more : (int)size - n - 2;
    row[n++] = '\n';
    return (size_t)n;
}

/* The steps of the visit before stay, under a name that says how it ended: whoever looks for them has often opened the app
 * again meanwhile. After "closed" comes one row at most, for what only went wrong then. */
static void keep_last(void)
{
    char end[400];
    const char *closed = NULL;
    int old = open(path, O_RDONLY | O_CLOEXEC), rows = 0;
    if (old < 0)
        return;
    off_t size = lseek(old, 0, SEEK_END), most = sizeof(end) - 1;
    ssize_t n = pread(old, end, (size_t)most, size > most ? size - most : 0);
    close(old);
    if (n <= 0) /* that must not take the place of one that says something */
        return;
    end[n] = '\0';
    for (const char *p = end; (p = strstr(p, "closed\n")); ++p)
        closed = p + 7;
    for (const char *p = closed; p && *p; ++p)
        rows += *p == '\n';
    rename(path, closed && rows < 2 ? last : broken);
}

/* What waited goes first, so the order stays right. Needs file_lock, and leaves `lock` free while the card works. */
static void to_card(const char *row, size_t n)
{
    char late[sizeof(waits)];
    if (!opened) { /* the first time after the card was put in, this alone can take a second */
        if (!goes_on)
            keep_last();
        fd = open(path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC | (goes_on ? 0 : O_TRUNC), 0644);
        opened = true;
    }
    pthread_mutex_lock(&lock);
    size_t before = waiting;
    memcpy(late, waits, before);
    waiting = 0;
    pthread_mutex_unlock(&lock);
    if (fd < 0 || written >= MOST_BYTES)
        return;
    if (before && write(fd, late, before) > 0)
        written += (long)before;
    if (n && write(fd, row, n) > 0)
        written += (long)n;
    fdatasync(fd);
}

/* The oldest rows make room, always whole ones. */
static void keep_recent(const char *row, size_t n)
{
    pthread_mutex_lock(&lock);
    size_t over = recent_size + n > sizeof(recent) ? recent_size + n - sizeof(recent) : 0, gone = 0;
    while (gone < over)
        gone = (size_t)((const char *)memchr(recent + gone, '\n', recent_size - gone) - recent) + 1;
    memmove(recent, recent + gone, recent_size - gone);
    memcpy(recent + recent_size - gone, row, n);
    recent_size += n - gone;
    pthread_mutex_unlock(&lock);
}

void guard_last(char out[GUARD_LAST + 1])
{
    pthread_mutex_lock(&lock);
    memcpy(out, recent, recent_size);
    out[recent_size] = '\0';
    pthread_mutex_unlock(&lock);
}

/* Leaves a row for the thread below. False when there is no thread. */
static bool leave(const char *row, size_t n, bool urgent)
{
    pthread_mutex_lock(&lock);
    bool there = running;
    if (there && waiting + n <= sizeof(waits)) {
        memcpy(waits + waiting, row, n);
        waiting += n;
        hurry |= urgent;
        pthread_cond_signal(&wake);
    }
    pthread_mutex_unlock(&lock);
    return there;
}

void guard_step(const char *format, ...)
{
    char row[300];
    va_list list;
    va_start(list, format);
    size_t n = compose(row, sizeof(row), format, list);
    va_end(list);
    keep_recent(row, n);
    if (!careful && leave(row, n, true))
        return;
    pthread_mutex_lock(&file_lock);
    to_card(row, n);
    pthread_mutex_unlock(&file_lock);
}

void guard_soon(const char *format, ...)
{
    char row[300];
    va_list list;
    va_start(list, format);
    size_t n = compose(row, sizeof(row), format, list);
    va_end(list);
    keep_recent(row, n);
    leave(row, n, false);
}

/* Puts the steps on the card, and in the first minute the free memory too. Afterwards it only wakes for new steps. */
static void *run(void *unused)
{
    (void)unused;
    double before = 0;
    pthread_mutex_lock(&lock);
    while (!quit) {
        if (!marked && !waiting) {
            pthread_cond_wait(&wake, &lock);
            continue;
        }
        struct timespec until;
        clock_gettime(CLOCK_MONOTONIC, &until);
        until.tv_sec += 2;
        bool quiet = false;
        while (!quit && !hurry && !quiet)
            quiet = pthread_cond_timedwait(&wake, &lock, &until) == ETIMEDOUT;
        if (quit)
            break;
        hurry = false;
        bool good = quiet && marked && now_ms() - began >= good_after();
        double free_now = quiet && marked ? memory_free() : before;
        bool changed = free_now > before + (3 << 20) || free_now < before - (3 << 20);
        if (good) {
            careful = marked = false;
            unlink(mark);
        }
        bool late = waiting > 0;
        pthread_mutex_unlock(&lock);
        if (changed || good)
            guard_step("%s", good ? "one minute went well" : "memory");
        else if (late) {
            pthread_mutex_lock(&file_lock);
            to_card(NULL, 0);
            pthread_mutex_unlock(&file_lock);
        }
        if (changed)
            before = free_now;
        pthread_mutex_lock(&lock);
    }
    pthread_mutex_unlock(&lock);
    return NULL;
}

void guard_goes_on(void)
{
    goes_on = true;
}

bool guard_start(const char *data, const char *app)
{
    began = now_ms();
    snprintf(mark, sizeof(mark), "%s/belum-selesai", data);
    snprintf(path, sizeof(path), "%s/jejak.txt", app);
    snprintf(last, sizeof(last), "%s/jejak-lalu.txt", app);
    snprintf(broken, sizeof(broken), "%s/jejak-restart.txt", app);
    snprintf(still_on, sizeof(still_on), "%s/jejak-menyala.txt", app);
    bool broke = file_exists(mark);
    if (broke)
        rename(path, broken);
    marked = write_file(mark, "1\n", 2);
    careful = broke;
    written = 0;
    waiting = recent_size = 0;
    quit = hurry = opened = false;
    pthread_condattr_t how;
    pthread_condattr_init(&how);
    pthread_condattr_setclock(&how, CLOCK_MONOTONIC);
    pthread_cond_init(&wake, &how);
    pthread_condattr_destroy(&how);
    pthread_mutex_lock(&lock);
    running = pthread_create(&thread, NULL, run, NULL) == 0;
    pthread_mutex_unlock(&lock);
    guard_step("Rimakata " RK_VERSION "%s", broke ? ", careful: the last visit broke off" : "");
    return broke;
}

void guard_stop(void)
{
    if (running) {
        pthread_mutex_lock(&lock);
        quit = true;
        pthread_cond_signal(&wake);
        pthread_mutex_unlock(&lock);
        pthread_join(thread, NULL);
        pthread_mutex_lock(&lock);
        running = false;
        pthread_mutex_unlock(&lock);
    }
    written = 0;          /* also at the end of one that has told too much */
    guard_step("closed"); /* without the thread this waits, and what is left goes first */
    unlink(mark);
    careful = marked = goes_on = false;
    pthread_mutex_lock(&file_lock);
    if (fd >= 0)
        close(fd);
    fd = -1;
    pthread_mutex_unlock(&file_lock);
}

static bool add(const char *format, va_list list)
{
    char row[300];
    size_t n = compose(row, sizeof(row), format, list);
    int file = open(path, O_WRONLY | O_APPEND | O_CLOEXEC);
    if (file < 0)
        return false;
    if (write(file, row, n) > 0)
        fsync(file);
    close(file);
    return true;
}

void guard_after(const char *format, ...)
{
    va_list list;
    va_start(list, format);
    add(format, list);
    va_end(list);
}

void guard_still_on(const char *format, ...)
{
    va_list list;
    va_start(list, format);
    if (add(format, list))
        rename(path, still_on);
    va_end(list);
}

/* Only what is allowed inside a signal handler. */
static void on_crash(int number, siginfo_t *info, void *context)
{
    (void)context;
    char row[80] = "crash: signal ";
    size_t n = strlen(row);
    row[n++] = (char)('0' + number / 10);
    row[n++] = (char)('0' + number % 10);
    memcpy(row + n, " at ", 4);
    n += 4;
    for (int i = (int)sizeof(void *) * 8 - 4; i >= 0; i -= 4)
        row[n++] = "0123456789abcdef"[(uintptr_t)info->si_addr >> i & 15];
    row[n++] = '\n';
    for (int i = 0; i < 100 && !opened; ++i) /* the other thread is only just at it */
        poll(NULL, 0, 10);
    size_t left = waiting;
    waiting = 0; /* the other thread may come by while the card is busy with this */
    if (fd >= 0 && (!left || write(fd, waits, left) > 0) && write(fd, row, n) > 0)
        fsync(fd);
    raise(number); /* the usual end comes next, as this handler is gone by now */
}

void guard_signals(void)
{
    struct sigaction action = {.sa_sigaction = on_crash, .sa_flags = (int)(SA_SIGINFO | SA_RESETHAND)};
    static const int numbers[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT};
    for (size_t i = 0; i < ARRAY_LEN(numbers); ++i)
        sigaction(numbers[i], &action, NULL);
}
