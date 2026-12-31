/* The buttons on Bluetooth headphones: src/remote.c with a pretend message bus (fake_bus.c), which minds the rules.
 * test_remote <address> <bus>: says what arrives until its input ends, for tests/bus.py with the real dbus-daemon. */
#include <dirent.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#include "check.h"
#include "fake_bus.h"
#include "remote.h"
#include "util.h"

#define WAIT(x, ms) ({ uint64_t end_ = now_ms() + (ms); while (!(x) && now_ms() < end_) usleep(1000); (bool)(x); })
#define HEADPHONES "AA:BB:CC:DD:EE:0F"
static char folder[] = "/tmp/rimakata-bus-XXXXXX", place[60];
static atomic_int calls;
static void pressed(void) { ++calls; }

static int entries(const char *of) { DIR *d = opendir(of); int n = 0; while (d && readdir(d)) ++n; if (d) closedir(d); return n; }
static bool heard(const char *status) { return !strcmp(bus.status, status); }
/* The next press, or nothing within that time. */
static remote_press next(int ms) { remote_press p; uint64_t end = now_ms() + ms; while ((p = remote_take()) == REMOTE_NOTHING && now_ms() < end) usleep(1000); return p; }
static void begin(void) { fake_bus_start(place); remote_start(pressed); calls = 0; }
static void end(void) { uint64_t t = now_ms(); remote_stop(); CHECK(now_ms() - t < 200, "%d ms", (int)(now_ms() - t)); fake_bus_stop(); }

static void *nothing(void *id) { *(long *)id = syscall(SYS_gettid); return NULL; }
/* Without Bluetooth there is nothing at all: no thread, no visit. */
static void test_nobody(void)
{
    /* ThreadSanitizer adds one of its own at the first, and keeps it. Who waits for a thread is told a moment before the system takes it off its list. */
    pthread_t first; long id = 0; char entry[60]; pthread_create(&first, NULL, nothing, &id); pthread_join(first, NULL); snprintf(entry, sizeof(entry), "/proc/self/task/%ld", id); CHECK(WAIT(access(entry, F_OK), 1000));
    int threads = entries("/proc/self/task"), files = entries("/proc/self/fd"); remote_start(pressed); remote_tell(false, "", false); remote_tell(false, "", true); usleep(50000);
    CHECK(entries("/proc/self/task") == threads && entries("/proc/self/fd") == files); CHECK(remote_take() == REMOTE_NOTHING); remote_stop();
    begin(); remote_tell(false, "", true); usleep(50000); CHECK(!bus.visits); remote_tell(true, "", true); CHECK(WAIT(bus.players == 1, 1000)); remote_tell(false, "", true); CHECK(WAIT(!bus.players, 500)); CHECK(bus.visits == 1); end();
    CHECK(WAIT(entries("/proc/self/task") == threads && entries("/proc/self/fd") == files, 1000), "%d %d", entries("/proc/self/task") - threads, entries("/proc/self/fd") - files);
}

/* The headphones get to know whether something plays, once for each change. */
static void test_status(void)
{
    begin(); remote_tell(true, "", false); CHECK(WAIT(bus.players == 1, 1000)); CHECK(heard("Paused")); CHECK(bus.told == 1);
    for (int i = 0; i < 50; ++i) { remote_tell(true, "", true); usleep(500); } CHECK(WAIT(heard("Playing"), 500)); usleep(30000); CHECK(bus.told == 2, "%d", bus.told);
    remote_tell(true, "", false); CHECK(WAIT(heard("Paused"), 500)); CHECK(bus.told == 3); CHECK(bus.visits == 1); end();
    /* It already plays when Bluetooth comes. */
    begin(); remote_tell(true, HEADPHONES, true); CHECK(WAIT(bus.players == 1, 1000)); CHECK(heard("Playing")); CHECK(bus.told == 1); end();
}

static void test_presses(void)
{
    static const struct { const char *name; remote_press is; } all[] = {{"Play", REMOTE_PLAY}, {"Pause", REMOTE_PAUSE}, {"PlayPause", REMOTE_TOGGLE}, {"Stop", REMOTE_PAUSE}, {"Next", REMOTE_NEXT}, {"Previous", REMOTE_PREVIOUS}};
    begin(); CHECK(!fake_bus_press("Play")); remote_tell(true, HEADPHONES, true); CHECK(WAIT(bus.players == 1, 1000));
    for (int i = 0; i < (int)ARRAY_LEN(all); ++i) { calls = 0; CHECK(fake_bus_press(all[i].name)); remote_press p = next(500); CHECK(p == all[i].is, "%s: %d", all[i].name, p); CHECK(WAIT(calls, 500) && calls == 1, "%s: %d", all[i].name, calls); /* it is there first, and then the bell is rung */ CHECK(remote_take() == REMOTE_NOTHING); }
    /* Several at once stay in their order. A press nobody can use any more isn't kept for later. */
    fake_bus_press("Next"); fake_bus_press("Next"); fake_bus_press("Pause"); fake_bus_press("Previous"); CHECK(next(500) == REMOTE_NEXT); CHECK(next(500) == REMOTE_NEXT); CHECK(next(500) == REMOTE_PAUSE); CHECK(next(500) == REMOTE_PREVIOUS); CHECK(next(30) == REMOTE_NOTHING);
    for (int i = 0; i < 500; ++i) fake_bus_press("Next"); usleep(100000); int n = 0; while (remote_take() != REMOTE_NOTHING) ++n; CHECK(n >= 4 && n <= 16, "%d", n);
    calls = 0; fake_bus_press("Next"); CHECK(WAIT(calls, 500)); remote_tell(false, "", false); CHECK(remote_take() == REMOTE_NOTHING); CHECK(!bus.answers && !bus.errors); end();
}

/* What wants an answer gets one, and what isn't known does nothing. */
static void test_calls(void)
{
    begin(); remote_tell(true, "", true); CHECK(WAIT(bus.players == 1, 1000)); const char *mine = "org.mpris.MediaPlayer2.Player";
    CHECK(fake_bus_call(mine, "Next", true, 1)); CHECK(next(500) == REMOTE_NEXT); CHECK(WAIT(bus.answers == 1, 500)); CHECK(!bus.errors);
    CHECK(fake_bus_call(mine, "Raise", true, 1)); CHECK(WAIT(bus.errors == 1, 500)); CHECK(fake_bus_call(mine, "Raise", false, 1)); CHECK(fake_bus_call("org.freedesktop.DBus.Peer", "Next", true, 1)); CHECK(WAIT(bus.errors == 2, 500)); CHECK(fake_bus_call("org.freedesktop.DBus.Introspectable", "Introspect", true, 1)); CHECK(WAIT(bus.errors == 3, 500));
    CHECK(remote_take() == REMOTE_NOTHING); CHECK(bus.answers == 1); CHECK(bus.visits == 1);
    /* In pieces, and two in one. */
    for (int pieces = 2; pieces < 200; pieces += pieces) { CHECK(fake_bus_call(mine, "Previous", false, pieces)); CHECK(next(1000) == REMOTE_PREVIOUS, "in %d", pieces); }
    unsigned char two[1200]; size_t n = fake_bus_write(two, sizeof(two), mine, "Play", false); n += fake_bus_write(two + n, sizeof(two) - n, mine, "Pause", false); fake_bus_send(two, n); CHECK(next(500) == REMOTE_PLAY); CHECK(next(500) == REMOTE_PAUSE); CHECK(bus.visits == 1); end();
}

/* A while after the sound is there, the way for the buttons is looked for, and asked for when it is missing. Only once. */
static void test_way(void)
{
    const char *path = "/org/bluez/hci0/dev_AA_BB_CC_DD_EE_0F";
    begin(); bus.way = 0; remote_tell(true, "", true); CHECK(WAIT(bus.players == 1, 1000)); usleep(2000 * remote_link_ms); CHECK(!bus.way_looked);
    uint64_t t = now_ms(); remote_tell(true, HEADPHONES, true); CHECK(WAIT(bus.way_asked, 1000)); CHECK((int)(now_ms() - t) >= remote_link_ms - 2, "%d ms", (int)(now_ms() - t)); CHECK(bus.way_looked == 1); CHECK(!strcmp(bus.way_of, path), "%s", bus.way_of);
    for (int i = 0; i < 5; ++i) { remote_tell(true, HEADPHONES, i % 2); usleep(1000 * remote_link_ms); } CHECK(bus.way_looked == 1 && bus.way_asked == 1, "%d %d", bus.way_looked, bus.way_asked);
    /* They go and come back, now with the buttons; then others, in small letters; then some that have no buttons. */
    remote_tell(true, "", true); usleep(20000); remote_tell(true, HEADPHONES, true); CHECK(WAIT(bus.way_looked == 2, 1000)); usleep(30000); CHECK(bus.way_asked == 1);
    bus.way = -1; remote_tell(true, "01:02:03:0a:0b:0c", true); CHECK(WAIT(bus.way_looked == 3, 1000)); CHECK(!strcmp(bus.way_of, "/org/bluez/hci0/dev_01_02_03_0A_0B_0C"), "%s", bus.way_of); usleep(30000); CHECK(bus.way_asked == 1);
    /* Gone before it was time. */
    remote_tell(true, HEADPHONES, true); usleep(300 * remote_link_ms); remote_tell(true, "", true); usleep(2000 * remote_link_ms); CHECK(bus.way_looked == 3);
    /* Nothing that isn't an address ends up in a path. */
    remote_tell(true, "../../x", true); remote_tell(true, "AA:BB:CC:DD:EE:0F/service", true); usleep(2000 * remote_link_ms); CHECK(bus.way_looked == 3); CHECK(bus.visits == 1); end();
    /* It doesn't come about: the presses that arrive anyway still count, and nobody asks again. */
    begin(); bus.way = 0; bus.way_fails = true; remote_tell(true, HEADPHONES, true); CHECK(WAIT(bus.way_asked, 1000)); usleep(3000 * remote_link_ms); CHECK(bus.way_asked == 1); fake_bus_press("Next"); CHECK(next(500) == REMOTE_NEXT); CHECK(bus.visits == 1); end();
}

/* Three times, then not until Bluetooth is switched on anew. */
static void test_refused(void)
{
    begin(); bus.refuses = 1; remote_tell(true, "", true); CHECK(WAIT(bus.visits == 1, 500)); CHECK(!WAIT(bus.players, remote_again_ms / 2)); CHECK(WAIT(bus.players, 2 * remote_again_ms)); CHECK(bus.visits == 2, "%d", bus.visits); end();
    begin(); bus.refuses = 99; remote_tell(true, "", true); CHECK(WAIT(bus.visits == 3, 4 * remote_again_ms)); usleep(3000 * remote_again_ms); CHECK(bus.visits == 3, "%d", bus.visits); CHECK(!fake_bus_press("Play"));
    remote_tell(true, "", false); remote_tell(true, HEADPHONES, false); usleep(50000); CHECK(bus.visits == 3); bus.refuses = 0; remote_tell(false, "", false); usleep(20000); remote_tell(true, "", false); CHECK(WAIT(bus.players, 500)); CHECK(bus.visits == 4); end();
}

/* A bus that says nothing, one that goes away, and none at all. */
static void test_gone(void)
{
    begin(); bus.silent = true; remote_tell(true, "", true); CHECK(WAIT(bus.visits == 3, 6 * remote_again_ms)); usleep(1000 * remote_again_ms); CHECK(bus.visits == 3); CHECK(!bus.players); end();
    begin(); bus.silent = true; remote_tell(true, "", true); CHECK(WAIT(bus.visits == 1, 500)); usleep(10000); end(); /* closed in the middle of it */
    begin(); remote_tell(true, "", true); CHECK(WAIT(bus.players, 500)); fake_bus_drop(); CHECK(WAIT(!bus.players, 500)); remote_tell(true, "", false); CHECK(WAIT(bus.players, 3 * remote_again_ms)); CHECK(bus.visits == 2); CHECK(heard("Paused")); fake_bus_press("Play"); CHECK(next(500) == REMOTE_PLAY); end();
    remote_bus = "/tmp/there/is/no/bus"; remote_start(pressed); remote_tell(true, HEADPHONES, true); struct timespec a, b; clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &a); usleep(4000 * remote_again_ms); clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &b);
    long us = (b.tv_sec - a.tv_sec) * 1000000 + (b.tv_nsec - a.tv_nsec) / 1000; CHECK(us < 20000, "%ld us", us); CHECK(remote_take() == REMOTE_NOTHING); remote_stop(); remote_bus = place;
}

/* Once everything is told it sleeps until something happens. */
static void test_rest(void)
{
    begin(); remote_tell(true, HEADPHONES, true); CHECK(WAIT(bus.way_looked, 1000)); usleep(20000); char name[60]; long before = 0, after = 0; int found = 0; DIR *d = opendir("/proc/self/task");
    for (int pass = 0; pass < 2; ++pass) { rewinddir(d); for (struct dirent *e; (e = readdir(d));) { char row[100] = "", what[40]; long n; snprintf(name, sizeof(name), "/proc/self/task/%.20s/comm", e->d_name); FILE *f = fopen(name, "r"); if (!f) continue; bool it = fgets(row, sizeof(row), f) && !strcmp(row, "buttons\n"); fclose(f); if (!it) continue; ++found;
        snprintf(name, sizeof(name), "/proc/self/task/%.20s/status", e->d_name); f = fopen(name, "r"); while (f && fgets(row, sizeof(row), f)) if (sscanf(row, "%39s %ld", what, &n) == 2 && !strcmp(what, "voluntary_ctxt_switches:")) *(pass ? &after : &before) = n; if (f) fclose(f); } if (!pass) usleep(300000); }
    closedir(d); CHECK(found == 2, "%d", found); CHECK(after - before <= 1, "%ld", after - before); end();
}

/* Nonsense never does any harm: it leaves, and comes back. */
static void test_nonsense(void)
{
    int link = remote_link_ms, again = remote_again_ms; remote_link_ms = 5; remote_again_ms = 60; unsigned int seed = 4711; const char *mine = "org.mpris.MediaPlayer2.Player"; unsigned char m[1200]; int visits = 0, taken = 0;
    fake_bus_start(place); remote_start(pressed);
    for (int round = 0; round < 400; ++round) {
        remote_tell(false, "", false); WAIT(!bus.players, 500); remote_tell(true, HEADPHONES, round % 2); if (!WAIT(bus.players, 1000)) { CHECK(!"it came back", "round %d", round); break; }
        for (int i = 0; i < 40 && bus.players; ++i) {
            size_t n = fake_bus_write(m, sizeof(m), mine, i % 3 ? "Next" : "PlayPause", i % 2);
            switch (rand_r(&seed) % 5) { case 0: n = (size_t)rand_r(&seed) % 600; for (size_t k = 0; k < n; ++k) m[k] = (unsigned char)rand_r(&seed); break; case 1: n = (size_t)rand_r(&seed) % n; break; case 2: m[4 + rand_r(&seed) % 12] = (unsigned char)rand_r(&seed); break;
                default: for (int k = 1 + rand_r(&seed) % 3; k; --k) m[(size_t)rand_r(&seed) % n] = (unsigned char)rand_r(&seed); }
            fake_bus_send(m, n); if (!(i % 8)) usleep(300); while (remote_take() != REMOTE_NOTHING) ++taken;
        }
    }
    visits = bus.visits; CHECK(visits >= 400, "%d", visits); CHECK(taken > 0); remote_tell(false, "", false); WAIT(!bus.players, 500); while (remote_take() != REMOTE_NOTHING) {}
    remote_tell(true, "", true); CHECK(WAIT(bus.players, 1000)); fake_bus_press("Pause"); CHECK(next(500) == REMOTE_PAUSE); remote_link_ms = link; remote_again_ms = again; end();
}

/* Switched on and off as fast as it goes, from one thread, while presses come in on the other. */
static void test_hurry(void)
{
    begin(); unsigned int seed = 12; for (int i = 0; i < 400; ++i) { remote_tell(rand_r(&seed) % 4, rand_r(&seed) % 2 ? HEADPHONES : "", rand_r(&seed) % 2); if (rand_r(&seed) % 2) usleep(rand_r(&seed) % 2000); fake_bus_press("Next"); remote_take(); }
    remote_tell(false, "", false); CHECK(WAIT(!bus.players, 3000)); remote_tell(true, HEADPHONES, true); CHECK(WAIT(bus.players, 3000)); CHECK(heard("Playing")); while (remote_take() != REMOTE_NOTHING) {} fake_bus_press("Previous"); CHECK(next(500) == REMOTE_PREVIOUS); end();
    for (int i = 0; i < 30; ++i) { begin(); remote_tell(true, HEADPHONES, true); usleep(rand_r(&seed) % 3000); end(); }
}

/* For the real bus. */
static int follow(const char *address, const char *where)
{
    static const char *const names[] = {"-", "play", "pause", "toggle", "next", "previous"}; bool playing = false; struct pollfd in = {.fd = 0, .events = POLLIN}; setvbuf(stdout, NULL, _IOLBF, 0);
    remote_bus = where; remote_link_ms = 300; remote_start(pressed); remote_tell(true, address, false);
    while (!poll(&in, 1, 5)) { remote_press p; while ((p = remote_take()) != REMOTE_NOTHING) { printf("%s\n", names[p]); playing = p == REMOTE_PLAY || (p != REMOTE_PAUSE && playing); remote_tell(true, address, playing); } }
    remote_stop(); return 0;
}

int main(int argc, char **argv)
{
    if (argc > 2) return follow(argv[1], argv[2]);
    if (!mkdtemp(folder)) return 2;
    snprintf(place, sizeof(place), "%s/bus", folder); remote_bus = place; remote_link_ms = 60; remote_again_ms = 300;
    test_nobody(); test_status(); test_presses(); test_calls(); test_way(); test_refused(); test_gone(); test_rest(); test_nonsense(); test_hurry();
    unlink(place); rmdir(folder); return CHECK_DONE("tombol headphone");
}
