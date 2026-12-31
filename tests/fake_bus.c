#include "fake_bus.h"
#include "remote.h"

#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

fake_bus bus;
/* No test ever reaches the bus of this computer: until one has its own, there is none. */
__attribute__((constructor)) static void nowhere(void) { remote_bus = "/tidak/ada/bus"; }
#define RULE(x) do { if (!(x)) { fflush(stdout); fprintf(stderr, "D-Bus rule broken: %s (%s:%d)\n", #x, __func__, __LINE__); abort(); } } while (0)
#define ME ":1.7" /* the name of whoever comes */

static int ear = -1, line = -1;
static pthread_t thread;
static atomic_bool ends;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER; /* for the line and the player's path */
static char player[100];
static uint32_t ours;

/* ---- reading, by the book ---- */

typedef struct { const unsigned char *at; size_t n, size; } book;
static void gap(book *b, size_t to) { while (b->n % to) { RULE(b->n < b->size); RULE(b->at[b->n] == 0); ++b->n; } }
static uint32_t u32(book *b) { gap(b, 4); RULE(b->n + 4 <= b->size); const unsigned char *p = b->at + b->n; b->n += 4; return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static const char *letters(book *b, uint32_t n) { RULE(n < b->size && b->n + n + 1 <= b->size); const char *s = (const char *)b->at + b->n; RULE(strnlen(s, n + 1) == n); b->n += n + 1; return s; }
static const char *text(book *b) { uint32_t n = u32(b); return letters(b, n); }
static const char *kinds(book *b) { RULE(b->n < b->size); uint32_t n = b->at[b->n++]; return letters(b, n); }
static bool truth(book *b) { uint32_t v = u32(b); RULE(v < 2); return v; }

/* What a player says about itself: a{sv}. */
static void properties(book *b, bool all)
{
    uint32_t n = u32(b); gap(b, 8); size_t end = b->n + n; int can = 0, status = 0; RULE(end <= b->size);
    while (b->n < end) {
        gap(b, 8); const char *key = text(b), *kind = kinds(b);
        if (!strcmp(key, "PlaybackStatus")) { RULE(!strcmp(kind, "s")); const char *s = text(b); RULE(!strcmp(s, "Playing") || !strcmp(s, "Paused") || !strcmp(s, "Stopped")); pthread_mutex_lock(&lock); snprintf(bus.status, sizeof(bus.status), "%s", s); pthread_mutex_unlock(&lock); bus.told++; ++status; }
        else if (!strcmp(key, "CanPlay") || !strcmp(key, "CanPause") || !strcmp(key, "CanGoNext") || !strcmp(key, "CanGoPrevious") || !strcmp(key, "CanControl")) { RULE(!strcmp(kind, "b")); RULE(truth(b)); ++can; }
        else RULE(!"a property nobody has agreed to"); /* a title, for example: that would leave the Disc */
    }
    RULE(b->n == end); RULE(status == 1); RULE(can == (all ? 5 : 0));
}

/* ---- writing ---- */

typedef struct { unsigned char at[1200]; size_t n; } sheet;
static void bytes(sheet *s, const void *p, size_t n) { RULE(s->n + n <= sizeof(s->at)); memcpy(s->at + s->n, p, n); s->n += n; }
static void to(sheet *s, size_t step) { while (s->n % step) bytes(s, "", 1); }
static void w32(sheet *s, uint32_t v) { to(s, 4); unsigned char b[] = {(unsigned char)v, (unsigned char)(v >> 8), (unsigned char)(v >> 16), (unsigned char)(v >> 24)}; bytes(s, b, 4); }
static void wtext(sheet *s, const char *t) { w32(s, (uint32_t)strlen(t)); bytes(s, t, strlen(t) + 1); }
static void wkinds(sheet *s, const char *t) { unsigned char n = (unsigned char)strlen(t); bytes(s, &n, 1); bytes(s, t, (size_t)n + 1); }
static void wfield(sheet *s, unsigned char code, const char *kind, const char *t, uint32_t v) { to(s, 8); bytes(s, &code, 1); wkinds(s, kind); if (*kind == 'u') w32(s, v); else if (*kind == 'g') wkinds(s, t); else wtext(s, t); }
/* type 1 call, 2 answer, 3 error, 4 signal */
static size_t letter(unsigned char *out, size_t size, int type, bool answer, uint32_t to_serial, const char *path, const char *interface, const char *member, const char *error, const char *from, const char *kind, const sheet *body)
{
    sheet s = {.n = 0}; unsigned char first[] = {'l', (unsigned char)type, answer ? 0 : 1, 1}; bytes(&s, first, 4); w32(&s, body ? (uint32_t)body->n : 0); w32(&s, ++ours); w32(&s, 0);
    /* In the order libdbus has them: that isn't the order of their numbers. */
    if (path) wfield(&s, 1, "o", path, 0); if (interface) wfield(&s, 2, "s", interface, 0); if (member) wfield(&s, 3, "s", member, 0); if (error) wfield(&s, 4, "s", error, 0);
    wfield(&s, 6, "s", ME, 0); if (to_serial) wfield(&s, 5, "u", NULL, to_serial); if (kind) wfield(&s, 8, "g", kind, 0); wfield(&s, 7, "s", from, 0);
    uint32_t n = (uint32_t)s.n - 16; s.at[12] = (unsigned char)n; s.at[13] = (unsigned char)(n >> 8); to(&s, 8); if (body) bytes(&s, body->at, body->n); RULE(s.n <= size); memcpy(out, s.at, s.n); return s.n;
}
static void say(int type, uint32_t to_serial, const char *path, const char *interface, const char *member, const char *error, const char *from, const char *kind, const sheet *body)
{
    unsigned char out[1200]; size_t n = letter(out, sizeof(out), type, type == 1, to_serial, path, interface, member, error, from, kind, body); if (send(line, out, n, MSG_NOSIGNAL) < 0) return;
}
static void refuse(uint32_t serial, const char *name, const char *from) { sheet b = {.n = 0}; wtext(&b, "Not now"); say(3, serial, NULL, NULL, NULL, name, from, "s", &b); }

/* ---- what it is asked ---- */

static bool known; /* it has said hello */
static uint32_t last_serial;

static void handle(const unsigned char *in, size_t size, size_t fields, size_t from)
{
    book head = {in, 16, 16 + fields}, body = {in + from, 0, size - from}; int type = in[1], flags = in[2]; uint32_t serial = (uint32_t)in[8] | (uint32_t)in[9] << 8 | (uint32_t)in[10] << 16 | (uint32_t)in[11] << 24, answers = 0;
    const char *path = "", *interface = "", *member = "", *dest = "", *kind = "", *error = "";
    while (head.n < head.size) { gap(&head, 8); RULE(head.n < head.size); int code = head.at[head.n++]; const char *k = kinds(&head);
        if (code == 1) { RULE(!strcmp(k, "o")); path = text(&head); RULE(*path == '/'); } else if (code == 8) { RULE(!strcmp(k, "g")); kind = kinds(&head); } else if (code == 5) { RULE(!strcmp(k, "u")); answers = u32(&head); }
        else { RULE(!strcmp(k, "s")); const char *s = text(&head); if (code == 2) interface = s; else if (code == 3) member = s; else if (code == 4) error = s; else if (code == 6) dest = s; else RULE(!"a field that only the bus itself may fill in"); } }
    for (size_t i = 16 + fields; i < from; ++i) RULE(!in[i]);
    RULE(type >= 1 && type <= 4 && in[3] == 1 && serial > last_serial); last_serial = serial; RULE((body.size > 0) == (*kind != 0));
    if (type == 2 || type == 3) { RULE(answers); RULE(type == 2 || strchr(error, '.')); type == 2 ? bus.answers++ : bus.errors++; return; }
    RULE(*path && *member && *interface);
    if (!known) { RULE(type == 1 && !strcmp(member, "Hello") && !strcmp(dest, "org.freedesktop.DBus") && !strcmp(path, "/org/freedesktop/DBus") && !strcmp(interface, "org.freedesktop.DBus")); known = true; sheet b = {.n = 0}; wtext(&b, ME); say(2, serial, NULL, NULL, NULL, NULL, "org.freedesktop.DBus", "s", &b); say(4, 0, "/org/freedesktop/DBus", "org.freedesktop.DBus", "NameAcquired", NULL, "org.freedesktop.DBus", "s", &b); return; }
    if (type == 4) {
        RULE(!strcmp(member, "PropertiesChanged") && !strcmp(interface, "org.freedesktop.DBus.Properties") && !strcmp(kind, "sa{sv}as") && bus.players == 1 && !strcmp(path, player)); RULE(!strcmp(text(&body), "org.mpris.MediaPlayer2.Player")); properties(&body, false); RULE(u32(&body) == 0 && body.n == body.size); return;
    }
    RULE(!strcmp(dest, "org.bluez") && !(flags & 1));
    if (!strcmp(member, "RegisterPlayer")) {
        RULE(!strcmp(path, "/org/bluez/hci0") && !strcmp(interface, "org.bluez.Media1") && !strcmp(kind, "oa{sv}") && !bus.players); pthread_mutex_lock(&lock); snprintf(player, sizeof(player), "%s", text(&body)); pthread_mutex_unlock(&lock); RULE(*player == '/'); properties(&body, true); RULE(body.n == body.size);
        if (bus.refuses > 0) { bus.refuses--; refuse(serial, "org.bluez.Error.NotSupported", ":1.2"); return; }
        bus.players = 1; say(2, serial, NULL, NULL, NULL, NULL, ":1.2", NULL, NULL); return;
    }
    RULE(!strncmp(path, "/org/bluez/hci0/dev_", 20) && strlen(path) == 37); pthread_mutex_lock(&lock); snprintf(bus.way_of, sizeof(bus.way_of), "%s", path); pthread_mutex_unlock(&lock);
    if (!strcmp(member, "Get")) {
        RULE(!strcmp(interface, "org.freedesktop.DBus.Properties") && !strcmp(kind, "ss")); RULE(!strcmp(text(&body), "org.bluez.MediaControl1")); RULE(!strcmp(text(&body), "Connected") && body.n == body.size); bus.way_looked++;
        if (bus.way < 0) { refuse(serial, "org.freedesktop.DBus.Error.InvalidArgs", ":1.2"); return; }
        sheet b = {.n = 0}; wkinds(&b, "b"); w32(&b, (uint32_t)bus.way); say(2, serial, NULL, NULL, NULL, NULL, ":1.2", "v", &b); return;
    }
    RULE(!strcmp(member, "ConnectProfile") && !strcmp(interface, "org.bluez.Device1") && !strcmp(kind, "s")); RULE(!strcmp(text(&body), "0000110e-0000-1000-8000-00805f9b34fb") && body.n == body.size); bus.way_asked++;
    if (bus.way_fails) { refuse(serial, "org.bluez.Error.Failed", ":1.2"); return; }
    bus.way = 1; say(2, serial, NULL, NULL, NULL, NULL, ":1.2", NULL, NULL);
}

static void hang_up(void) { pthread_mutex_lock(&lock); if (line >= 0) close(line); line = -1; player[0] = '\0'; bus.players = 0; pthread_mutex_unlock(&lock); }

static void *serve(void *unused)
{
    static unsigned char in[70000]; size_t have = 0; int step = 0; /* 0: who is it; 1: it is let in; 2: letters */
    while (!ends) {
        struct pollfd p[] = {{.fd = ear, .events = POLLIN}, {.fd = line, .events = POLLIN}}; if (poll(p, 2, 20) <= 0) continue;
        if (p[0].revents && line < 0) { int fd = accept(ear, NULL, NULL); if (fd >= 0) { pthread_mutex_lock(&lock); line = fd; pthread_mutex_unlock(&lock); bus.visits++; have = 0; step = 0; known = false; last_serial = 0; } continue; }
        if (!p[1].revents || line < 0) { if (p[0].revents) usleep(5000); continue; }
        ssize_t n = recv(line, in + have, sizeof(in) - have, MSG_DONTWAIT); if (n <= 0) { if (n < 0 && errno == EAGAIN) continue; hang_up(); continue; }
        have += (size_t)n; if (bus.silent) { have = 0; continue; }
        for (;;) {
            if (step < 2) {
                char *end = memmem(in, have, "\r\n", 2); if (!end) break; *end = '\0'; size_t used = (size_t)(end + 2 - (char *)in);
                if (!step) { char want[60] = "", id[20]; snprintf(id, sizeof(id), "%d", (int)geteuid()); for (char *c = id; *c; ++c) sprintf(want + strlen(want), "%02x", *c); RULE(in[0] == 0 && !strncmp((char *)in + 1, "AUTH EXTERNAL ", 14) && !strcmp((char *)in + 15, want)); if (send(line, "OK 0123456789abcdef0123456789abcdef\r\n", 37, MSG_NOSIGNAL) < 0) break; }
                else RULE(!strcmp((char *)in, "BEGIN"));
                ++step; memmove(in, in + used, have - used); have -= used; continue;
            }
            if (have < 16) break;
            RULE(in[0] == 'l'); size_t body = (size_t)in[4] | (size_t)in[5] << 8 | (size_t)in[6] << 16, fields = (size_t)in[12] | (size_t)in[13] << 8 | (size_t)in[14] << 16, from = (16 + fields + 7) / 8 * 8; RULE(!in[7] && !in[15] && from + body < sizeof(in)); if (have < from + body) break;
            handle(in, from + body, fields, from); if (line < 0) break; memmove(in, in + from + body, have - from - body); have -= from + body;
        }
    }
    hang_up(); return unused;
}

void fake_bus_start(const char *path)
{
    memset(&bus, 0, sizeof(bus)); bus.way = 1; struct sockaddr_un a = {.sun_family = AF_UNIX}; RULE(strlen(path) < sizeof(a.sun_path)); strcpy(a.sun_path, path); unlink(path);
    ear = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0); RULE(ear >= 0 && bind(ear, (struct sockaddr *)&a, sizeof(a)) == 0 && listen(ear, 4) == 0); ends = false; RULE(pthread_create(&thread, NULL, serve, NULL) == 0);
}
void fake_bus_stop(void) { ends = true; pthread_join(thread, NULL); close(ear); ear = -1; }

size_t fake_bus_write(unsigned char *out, size_t size, const char *interface, const char *name, bool answer) { pthread_mutex_lock(&lock); char path[100]; snprintf(path, sizeof(path), "%s", *player ? player : "/x"); pthread_mutex_unlock(&lock); return letter(out, size, 1, answer, 0, path, interface, name, NULL, ":1.2", NULL, NULL); }
bool fake_bus_call(const char *interface, const char *name, bool answer, int pieces)
{
    unsigned char out[1200]; size_t n = fake_bus_write(out, sizeof(out), interface, name, answer); if (!bus.players) return false;
    for (size_t from = 0, step = n / (size_t)(pieces < 1 ? 1 : pieces) + 1; from < n; from += step) { size_t k = n - from < step ? n - from : step; if (send(line, out + from, k, MSG_NOSIGNAL) < 0) return false; if (pieces > 1) usleep(500); }
    return true;
}
bool fake_bus_press(const char *name) { return fake_bus_call("org.mpris.MediaPlayer2.Player", name, false, 1); }
void fake_bus_send(const void *p, size_t n) { if (line >= 0 && send(line, p, n, MSG_NOSIGNAL) < 0) return; }
void fake_bus_drop(void) { pthread_mutex_lock(&lock); if (line >= 0) shutdown(line, SHUT_RDWR); pthread_mutex_unlock(&lock); }
