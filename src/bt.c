#include "bt.h"

#include <ctype.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "guard.h"
#include "util.h"

static pthread_t thread;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static void (*tell)(void);
static char script[600];
static bool running;
static atomic_bool quit, interrupt;
static bt_status now;
static struct {
    bool on, scan, drop;
    char address[18];
} want;

bool bt_is_address(const char *s)
{
    for (int i = 0; i < 17; ++i)
        if (i % 3 == 2 ? s[i] != ':' : !isxdigit((unsigned char)s[i]))
            return false;
    return s[17] == '\0';
}

static int run(const char *command, const char *argument, char *out, size_t size, int limit_ms)
{
    return run_script(script, command, argument, out, size, limit_ms, &interrupt);
}

/* Cleaning up is never cut short. */
static void turn_off(void)
{
    char out[200];
    run_script(script, "off", "", out, sizeof(out), 25000, NULL);
}

static void show(bt_state state, bt_problem problem, const char *linked)
{
    pthread_mutex_lock(&lock);
    now.state = state;
    now.problem = problem;
    if (linked)
        snprintf(now.linked, sizeof(now.linked), "%s", linked);
    pthread_mutex_unlock(&lock);
    tell();
}

/* Rows of "address, tab, paired or -, tab, name". */
static void list(const char *command, int limit_ms)
{
    static char out[8000];
    static bt_status fresh;
    if (run(command, "", out, sizeof(out), limit_ms) != 0)
        return;
    fresh.count = 0;
    char *next = NULL;
    for (char *row = strtok_r(out, "\n", &next); row && fresh.count < (int)ARRAY_LEN(fresh.list); row = strtok_r(NULL, "\n", &next)) {
        char *paired = strchr(row, '\t'), *name = paired ? strchr(paired + 1, '\t') : NULL;
        if (!name)
            continue;
        *paired++ = *name++ = '\0';
        if (!bt_is_address(row))
            continue;
        bt_device *d = &fresh.list[fresh.count++];
        snprintf(d->address, sizeof(d->address), "%s", row);
        text_clean(d->name, sizeof(d->name), *name ? name : row);
        d->paired = !strncmp(paired, "paired", 6);
    }
    pthread_mutex_lock(&lock);
    now.count = fresh.count;
    memcpy(now.list, fresh.list, sizeof(now.list));
    pthread_mutex_unlock(&lock);
}

static void *work(void *unused)
{
    (void)unused;
    char out[200], linked[18] = "", address[18] = "";
    bool on = false;
    for (;;) {
        pthread_mutex_lock(&lock);
        while (!quit && want.on == on && !(on && (want.scan || want.drop || want.address[0])))
            pthread_cond_wait(&wake, &lock);
        bool turn = want.on != on, scan = false, drop = false;
        address[0] = '\0';
        if (!turn) {
            scan = want.scan;
            drop = want.drop;
            memcpy(address, want.address, sizeof(address));
            want.scan = want.drop = false;
            want.address[0] = '\0';
        }
        interrupt = quit;
        pthread_mutex_unlock(&lock);
        if (quit)
            break;
        if (turn && on) {
            on = false;
            linked[0] = '\0';
            show(BT_OFF, BT_FINE, "");
            turn_off();
        } else if (turn) {
            show(BT_STARTING, BT_FINE, "");
            int code = run("on", "", out, sizeof(out), 60000);
            on = code == 0;
            guard_soon("bluetooth: on %d, %.120s", code, on ? "" : out);
            if (on)
                list("list", 8000);
            else {
                turn_off();
                pthread_mutex_lock(&lock);
                bool still = want.on;
                want.on = false;
                pthread_mutex_unlock(&lock);
                if (still)
                    note("Bluetooth start: code %d, %.120s", code, out);
            }
            show(on ? BT_READY : BT_OFF, on || interrupt ? BT_FINE : BT_NO_START, "");
        } else if (drop) {
            if (linked[0])
                run("disconnect", linked, out, sizeof(out), 10000);
            linked[0] = '\0';
            show(BT_READY, BT_FINE, "");
        } else if (address[0]) {
            if (linked[0] && strcasecmp(linked, address))
                run("disconnect", linked, out, sizeof(out), 10000);
            linked[0] = '\0';
            show(BT_CONNECTING, BT_FINE, address);
            int code = run("connect", address, out, sizeof(out), 110000);
            bool given_up = interrupt;
            for (char *c = out; *c; ++c)
                *c = *c == '\n' ? ' ' : *c;
            guard_soon("bluetooth: connect %d, %.120s", code, out);
            if (code == 0)
                snprintf(linked, sizeof(linked), "%s", address);
            else if (!given_up)
                note("Bluetooth connect: code %d, %.120s", code, out);
            if (!given_up)
                list("list", 8000);
            show(code == 0 ? BT_CONNECTED : BT_READY, code == 0 || given_up ? BT_FINE : BT_NO_LINK, linked);
        } else if (scan) {
            show(BT_SCANNING, BT_FINE, NULL);
            list("scan", 25000);
            show(linked[0] ? BT_CONNECTED : BT_READY, BT_FINE, NULL);
        }
    }
    if (on)
        turn_off();
    return NULL;
}

bool bt_start(const char *path, void (*changed)(void))
{
    snprintf(script, sizeof(script), "%s", path);
    tell = changed;
    memset(&now, 0, sizeof(now));
    memset(&want, 0, sizeof(want));
    quit = interrupt = false;
    return running = pthread_create(&thread, NULL, work, NULL) == 0;
}

void bt_stop(void)
{
    if (!running)
        return;
    pthread_mutex_lock(&lock);
    quit = interrupt = true;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
    pthread_join(thread, NULL);
    running = false;
}

void bt_get(bt_status *out)
{
    pthread_mutex_lock(&lock);
    *out = now;
    pthread_mutex_unlock(&lock);
}

void bt_turn(bool on)
{
    pthread_mutex_lock(&lock);
    if (want.on && !on) /* don't wait for a search or a connection nobody wants any more */
        interrupt = true;
    want.on = on;
    if (!on)
        want.address[0] = '\0';
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
}

void bt_scan(void)
{
    pthread_mutex_lock(&lock);
    want.scan = true;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
}

void bt_connect(const char *address)
{
    if (!bt_is_address(address))
        return;
    pthread_mutex_lock(&lock);
    snprintf(want.address, sizeof(want.address), "%s", address);
    want.drop = false;
    if (now.state == BT_SCANNING)
        interrupt = true;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
}

void bt_disconnect(void)
{
    pthread_mutex_lock(&lock);
    want.drop = true;
    want.address[0] = '\0';
    if (now.state == BT_CONNECTING)
        interrupt = true;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
}
