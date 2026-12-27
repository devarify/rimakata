#include "guard.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "util.h"

#define MOST_BYTES (128 << 10)

static char mark[700];
static int fd = -1;
static long written;
static char waits[2000]; /* steps that are not on the card yet */
static size_t waiting;
static bool marked, quit;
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

/* What waited goes first, so the order stays right. Needs file_lock, and leaves `lock` free while the card works. */
static void to_card(const char *row, size_t n)
{
    char late[sizeof(waits)];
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

void guard_step(const char *format, ...)
{
    char row[300];
    va_list list;
    va_start(list, format);
    size_t n = compose(row, sizeof(row), format, list);
    va_end(list);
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
    pthread_mutex_lock(&lock);
    if (running && waiting + n <= sizeof(waits)) {
        memcpy(waits + waiting, row, n);
        waiting += n;
        pthread_cond_signal(&wake);
    }
    pthread_mutex_unlock(&lock);
}

/* Puts late steps on the card, and in the first minute the free memory too. Afterwards it only wakes for new steps. */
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
        while (!quit && pthread_cond_timedwait(&wake, &lock, &until) != ETIMEDOUT)
            ;
        if (quit)
            break;
        bool good = marked && now_ms() - began >= good_after();
        double free_now = memory_free();
        bool changed = marked && (free_now > before + (3 << 20) || free_now < before - (3 << 20));
        if (good) {
            marked = false;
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

bool guard_start(const char *data, const char *app)
{
    char path[700], old[700];
    snprintf(mark, sizeof(mark), "%s/belum-selesai", data);
    snprintf(path, sizeof(path), "%s/jejak.txt", app);
    snprintf(old, sizeof(old), "%s/jejak-restart.txt", app);
    bool careful = file_exists(mark);
    if (careful)
        rename(path, old);
    marked = write_file(mark, "1\n", 2);
    began = now_ms();
    written = 0;
    waiting = 0;
    quit = false;
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND | O_CLOEXEC, 0644);
    guard_step("Rimakata " RK_VERSION "%s", careful ? ", careful: the last visit broke off" : "");
    pthread_condattr_t how;
    pthread_condattr_init(&how);
    pthread_condattr_setclock(&how, CLOCK_MONOTONIC);
    pthread_cond_init(&wake, &how);
    pthread_condattr_destroy(&how);
    pthread_mutex_lock(&lock);
    running = pthread_create(&thread, NULL, run, NULL) == 0;
    pthread_mutex_unlock(&lock);
    return careful;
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
    guard_step("closed");
    unlink(mark);
    marked = false;
    pthread_mutex_lock(&file_lock);
    if (fd >= 0)
        close(fd);
    fd = -1;
    pthread_mutex_unlock(&file_lock);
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
    if (fd >= 0 && write(fd, row, n) > 0)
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
