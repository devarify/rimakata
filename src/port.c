#include "port.h"

#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include "guard.h"
#include "util.h"

/* Exactly the requests the firmware's own supervisor sends for apps, and no others. Nothing here ever switches the
 * 5 V output on: that is the Disc's own USB Audio mode, and Rimakata only leaves it alone. */
#define PLUG_SINK 0x20004e26ul
#define CHARGE_OFF 0x20004928ul
#define CHARGE_ON 0x20004929ul
#define METER_ON 0x2000410bul
#define METER_OFF 0x20004116ul
#define METER_USB 500 /* above this there is power on the cable */
#define PROTECT_AT 80

static int send_request(int fd, unsigned long what)
{
    return ioctl(fd, what, 0);
}

static long fetch(int fd, void *data, size_t size)
{
    return read(fd, data, size);
}

port_ways port = {"/sys/class/usb_role/13500000.otg_new-role-switch/role", "/proc/asound", "/dev/sgm41513", "/dev/aw35615",
                  "/dev/jz_adc_aux_1", "/sys/class/power_supply/cw221X-bat/capacity", "/sys/class/power_supply/cw221X-bat/status", NULL, send_request, fetch, 1000, 5000};

static bool ours, feeds, protects, running;
static atomic_bool stop, charging_now;
static pthread_t thread;
static int wake_fd = -1;
static struct {
    int charger, plug, meter;
    bool on;
    int repeat; /* "on" is said three times, as the firmware does */
} at = {-1, -1, -1, false, 0};

/* The system's own small files don't tell their size beforehand. */
static size_t peek(const char *path, char *out, size_t size)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    size_t used = 0;
    for (ssize_t n; fd >= 0 && used < size - 1 && (n = read(fd, out + used, size - 1 - used)) > 0;)
        used += (size_t)n;
    if (fd >= 0)
        close(fd);
    out[used] = '\0';
    return used;
}

/* The firmware's supervisor is the parent: mq_player --app <file> <audio> <power> <long press>. */
static bool look_after(void)
{
    char path[40], line[600];
    snprintf(path, sizeof(path), "/proc/%d/cmdline", (int)getppid());
    const char *end = line + peek(port.parent ? port.parent : path, line, sizeof(line));
    int after = -1;
    for (const char *p = line; p < end; p += strlen(p) + 1) {
        if (after >= 0 && ++after == 3)
            return !strcmp(p, "n");
        if (after < 0 && !strcmp(p, "--app"))
            after = 0;
    }
    return false;
}

static bool ask(int fd, unsigned long what)
{
    return port.request(fd, what) >= 0;
}

static void close_all(void)
{
    if (at.meter >= 0) {
        ask(at.meter, METER_OFF);
        close(at.meter);
    }
    if (at.plug >= 0)
        close(at.plug);
    if (at.charger >= 0)
        close(at.charger);
    at.charger = at.plug = at.meter = -1;
    at.on = charging_now = false;
    at.repeat = 0;
}

static bool open_all(void)
{
    at.charger = open(port.charger, O_RDWR | O_CLOEXEC);
    at.plug = open(port.plug, O_RDWR | O_CLOEXEC);
    at.meter = open(port.meter, O_RDWR | O_CLOEXEC);
    return at.charger >= 0 && at.plug >= 0 && at.meter >= 0 && ask(at.meter, METER_ON) && ask(at.plug, PLUG_SINK) && ask(at.charger, CHARGE_OFF);
}

/* 1 when the cable brings power, 0 when not, -1 when it can't be told. */
static int powered(void)
{
    unsigned char plugged = 0;
    int32_t level = 0;
    if (port.fetch(at.plug, &plugged, 1) != 1 || plugged > 1)
        return -1;
    if (!plugged)
        return 0;
    if (port.fetch(at.meter, &level, sizeof(level)) != (long)sizeof(level) || level < 0)
        return -1;
    return level > METER_USB;
}

int port_battery(bool *charging)
{
    char s[20], *end;
    if (charging) {
        peek(port.status, s, sizeof(s));
        *charging = charging_now || !strncmp(s, "Charging", 8);
    }
    peek(port.battery, s, sizeof(s));
    long percent = strtol(s, &end, 10);
    return end != s && percent >= 0 && percent <= 100 ? (int)percent : -1;
}

static bool full_enough(void)
{
    int percent = port_battery(NULL);
    return percent < 0 || percent >= PROTECT_AT;
}

static bool look(void)
{
    int power = powered();
    if (power < 0)
        return false;
    if (!power || (protects && full_enough())) {
        if (at.on && !ask(at.charger, CHARGE_OFF))
            return false;
        if (at.on)
            guard_soon("port: charging off, %s", power ? "80 %" : "no cable");
        at.on = charging_now = false;
        at.repeat = 0;
        return true;
    }
    if (!at.on)
        guard_soon("port: charging on");
    if (!at.on || at.repeat > 0) {
        at.repeat = at.on ? at.repeat - 1 : 2;
        at.on = true;
        return charging_now = ask(at.charger, CHARGE_ON);
    }
    return true;
}

static void rest(int ms)
{
    struct pollfd p = {.fd = wake_fd, .events = POLLIN};
    if (!stop)
        poll(&p, 1, ms);
}

static void *charge(void *unused)
{
    bool told = false;
    while (!stop) {
        bool good = (at.charger >= 0 || open_all()) && look();
        if (!good) {
            if (at.charger >= 0)
                ask(at.charger, CHARGE_OFF);
            close_all();
            if (!told)
                guard_soon("port: the charger didn't answer, trying again");
            told = true;
        }
        rest(good ? port.pace_ms : port.retry_ms);
    }
    close_all(); /* the Disc's player takes over charging as it is, like after any app */
    return unused;
}

void port_start(bool protect)
{
    char role[20];
    peek(port.role, role, sizeof(role));
    role[strcspn(role, "\n")] = '\0';
    ours = look_after();
    feeds = !strcmp(role, "host");
    protects = protect;
    guard_step("port: %s, looked after by %s", *role ? role : "unknown", ours ? "Rimakata" : "the Disc");
    stop = false;
    if (!ours || feeds)
        return;
    wake_fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    running = wake_fd >= 0 && pthread_create(&thread, NULL, charge, NULL) == 0;
}

void port_stop(void)
{
    if (running) {
        struct timespec until;
        uint64_t one = 1;
        stop = true;
        if (write(wake_fd, &one, sizeof(one)) < 0)
            note("port: no wake");
        clock_gettime(CLOCK_REALTIME, &until);
        until.tv_sec += 2;
        if (pthread_timedjoin_np(thread, NULL, &until)) { /* a driver that hangs must not keep Rimakata open */
            guard_step("port: the charger doesn't answer");
            running = false;
            return;
        }
    }
    if (wake_fd >= 0)
        close(wake_fd);
    wake_fd = -1;
    running = false;
}

bool port_ours(void)
{
    return ours;
}

bool port_feeds(void)
{
    return feeds;
}

/* " 1 [PD6            ]: USB-Audio - AKLIAM PD6" */
int port_dac(char *name, size_t size)
{
    char path[200], all[2000], *rest_of = NULL;
    int found = -1;
    snprintf(path, sizeof(path), "%s/cards", port.sound);
    peek(path, all, sizeof(all));
    for (char *row = strtok_r(all, "\n", &rest_of); row && found < 0; row = strtok_r(NULL, "\n", &rest_of)) {
        char *kind = strstr(row, "]: USB-Audio"), *title = kind ? strstr(kind, " - ") : NULL;
        int card = atoi(row);
        if (!kind || card < 1)
            continue;
        snprintf(path, sizeof(path), "%s/card%d/pcm0p", port.sound, card);
        if (access(path, F_OK)) /* a microphone or the like */
            continue;
        found = card;
        if (name)
            text_clean(name, size, title && title[3] ? title + 3 : "USB DAC");
    }
    return found;
}
