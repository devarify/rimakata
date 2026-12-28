#include "port.h"

#include <errno.h>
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
#define FLOWS_OUT -5000 /* microamperes; measured on the Disc: about 800 with a cable while nothing is charged, -136000 without one */
#define COLDEST 0 /* tenths of a degree: outside of these the firmware's own charging screen doesn't charge either */
#define HOTTEST 550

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
static atomic_bool stop;
static atomic_int charger_now;
static void (*notify)(void);
static pthread_t thread;
static int wake_fd = -1;
static struct {
    int charger, plug, meter;
    bool on;
    int repeat; /* "on" is said three times, as the firmware does */
    int level;
    /* For the trace: what the drivers answered is not what one expects of them, so it tells more than "it failed". */
    const char *wrong;
    long gave, plug_gave, meter_gave;
    int error, byte, said, looks;
} at = {.charger = -1, .plug = -1, .meter = -1, .said = -1};

enum { NO_PLUG, NO_POWER, ENOUGH, BAD_HEAT, CHARGING };
static const char *const states[] = {"nothing on the plug", "the plug brings no power", "held at 80 %", "too cold or hot to charge", "charging"};
static const charger_state means[] = {CHARGER_NONE, CHARGER_NONE, CHARGER_HELD, CHARGER_WAITS, CHARGER_FILLS};

static void tell(charger_state is)
{
    if (atomic_exchange(&charger_now, (int)is) != (int)is && notify && !stop)
        notify();
}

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
    errno = 0;
    at.gave = port.request(fd, what);
    at.error = errno;
    return at.gave >= 0;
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
    at.on = false;
    at.repeat = 0;
    at.said = -1;
    tell(CHARGER_NONE);
}

static bool open_all(void)
{
    at.charger = open(port.charger, O_RDWR | O_CLOEXEC);
    at.plug = open(port.plug, O_RDWR | O_CLOEXEC);
    at.meter = open(port.meter, O_RDWR | O_CLOEXEC);
    at.error = errno;
    at.wrong = at.charger < 0 ? "no charger" : at.plug < 0 ? "no plug" : at.meter < 0 ? "no meter" : NULL;
    if (!at.wrong)
        at.wrong = !ask(at.meter, METER_ON) ? "meter on refused" : !ask(at.plug, PLUG_SINK) ? "taking power refused" : !ask(at.charger, CHARGE_OFF) ? "charge off refused" : NULL;
    return !at.wrong;
}

/* 1 when the cable brings power, 0 when not, -1 when it can't be told. */
static int powered(void)
{
    /* The driver of the plug fills in the byte and returns 0, not 1: the firmware's own charging screen insists on that.
     * So what counts is that there was no error and something was filled in. */
    unsigned char plugged = 0xFF;
    int32_t level = -1;
    errno = 0;
    at.level = 0;
    at.meter_gave = 0;
    at.plug_gave = port.fetch(at.plug, &plugged, 1);
    at.error = errno;
    at.byte = plugged;
    if (at.plug_gave < 0 || plugged > 1) {
        at.wrong = "the plug can't be read";
        return -1;
    }
    if (!plugged)
        return 0;
    at.meter_gave = port.fetch(at.meter, &level, sizeof(level));
    at.error = errno;
    at.level = level;
    if (at.meter_gave < 0 || level < 0) {
        at.wrong = "the meter can't be read";
        return -1;
    }
    return level > METER_USB;
}

charger_state port_charger(void)
{
    char s[20];
    if (running || charger_now != CHARGER_NONE)
        return (charger_state)charger_now;
    peek(port.status, s, sizeof(s)); /* the firmware looks after it: not every gauge tells */
    return !strncmp(s, "Charging", 8) ? CHARGER_FILLS : CHARGER_NONE;
}

/* Where the firmware looks after the charger, the Disc's gauge has no word for it. But then nothing flows out of the battery.
 * A plain 0 is what a gauge says that doesn't measure. */
bool port_powered(void)
{
    long current;
    if (port_charger() != CHARGER_NONE)
        return true;
    return !running && port_gauge("current_now", &current) && current && current > FLOWS_OUT;
}

int port_battery(void)
{
    char s[20], *end;
    peek(port.battery, s, sizeof(s));
    long percent = strtol(s, &end, 10);
    return end != s && percent >= 0 && percent <= 100 ? (int)percent : -1;
}

static bool full_enough(void)
{
    int percent = port_battery();
    return percent < 0 || percent >= PROTECT_AT;
}

/* What the battery's gauge tells next to how much is left in it. */
void port_gauge_word(const char *name, char *out, size_t size)
{
    char path[300];
    const char *folder = strrchr(port.battery, '/');
    snprintf(path, sizeof(path), "%.*s/%s", folder ? (int)(folder - port.battery) : 0, port.battery, name);
    peek(path, out, size);
    out[strcspn(out, "\n")] = '\0';
}

bool port_gauge(const char *name, long *value)
{
    char s[24], *end;
    port_gauge_word(name, s, sizeof(s));
    *value = strtol(s, &end, 10);
    return end != s;
}

/* A gauge that doesn't tell keeps nobody from charging. It has to cool down a little before it goes on. */
static bool bad_heat(void)
{
    long warm;
    return port_gauge("temp", &warm) && (warm < COLDEST || warm > (at.said == BAD_HEAT ? HOTTEST - 30 : HOTTEST));
}

/* Whether anything really flows into the battery shows here and nowhere else. */
static void tell_gauge(const char *when)
{
    long current = 0, volts = 0, warm = 0;
    port_gauge("current_now", &current);
    port_gauge("voltage_now", &volts);
    port_gauge("temp", &warm);
    guard_soon("port: %s: current %ld, %ld uV, temp %ld, %d %%", when, current, volts, warm, port_battery());
}

static bool look(void)
{
    int power = powered();
    if (power < 0)
        return false;
    int now = !at.byte ? NO_PLUG : !power ? NO_POWER : protects && full_enough() ? ENOUGH : bad_heat() ? BAD_HEAT : CHARGING;
    if (now != CHARGING) {
        if (at.on && !ask(at.charger, CHARGE_OFF)) {
            at.wrong = "charge off refused";
            return false;
        }
        at.on = false;
        at.repeat = 0;
    } else if (!at.on || at.repeat > 0) {
        if (!at.on)
            tell_gauge("before charging");
        at.repeat = at.on ? at.repeat - 1 : 2;
        at.on = true;
        if (!ask(at.charger, CHARGE_ON)) {
            at.wrong = "charge on refused";
            return false;
        }
    }
    if (now != at.said) {
        guard_soon("port: %s; plug %d (%ld), meter %d (%ld), battery %d %%, limit %s", states[now], at.byte, at.plug_gave, at.level, at.meter_gave,
                   port_battery(), protects ? "80 %" : "none");
        at.said = now;
        at.looks = 0;
    }
    if (now == CHARGING && (++at.looks == 4 || at.looks == 15 || at.looks == 600))
        tell_gauge("while charging");
    tell(means[now]);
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
    const char *told = NULL;
    while (!stop) {
        /* The first look comes a moment after opening: until then the plug still has what the Disc itself gave a DAC. */
        bool fresh = at.charger < 0, good = fresh ? open_all() : look();
        if (!good) {
            if (at.wrong != told) /* before anything else is asked: these numbers belong to it */
                guard_soon("port: no charging, %s (%ld, error %d); plug %d (%ld), meter %d (%ld); trying again", at.wrong, at.gave, at.error, at.byte,
                           at.plug_gave, at.level, at.meter_gave);
            told = at.wrong;
            if (at.charger >= 0)
                ask(at.charger, CHARGE_OFF);
            close_all();
        } else if (told && !fresh) {
            guard_soon("port: the charger answers now");
            told = NULL;
        }
        rest(good ? port.pace_ms : port.retry_ms);
    }
    close_all(); /* the Disc's player takes over charging as it is, like after any app */
    return unused;
}

static void start_charging(void)
{
    wake_fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    running = wake_fd >= 0 && pthread_create(&thread, NULL, charge, NULL) == 0;
}

/* The same two requests with which the firmware ends USB Audio for any other app: the plug takes power, the 5 V are off. */
bool port_take_power(void)
{
    if (!ours || !feeds || running)
        return false;
    guard_soon("port: takes power instead of feeding a DAC");
    start_charging();
    feeds = !running;
    return running;
}

void port_start(bool protect, void (*changed)(void))
{
    char role[20];
    peek(port.role, role, sizeof(role));
    role[strcspn(role, "\n")] = '\0';
    ours = look_after();
    feeds = !strcmp(role, "host");
    protects = protect;
    notify = changed;
    guard_step("port: %s, looked after by %s", *role ? role : "unknown", ours ? "Rimakata" : "the Disc");
    stop = false;
    if (ours && !feeds)
        start_charging();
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
