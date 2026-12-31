#include "remote.h"

#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/eventfd.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "bt.h"
#include "guard.h"
#include "util.h"

/* The Disc has no library for the message bus that an app could count on, and little of it is needed: say who one is, tell BlueZ
 * about the player, and read the few calls that come. So that is written out here, after the D-Bus specification. Everything
 * runs in one thread that never waits for an answer: it sleeps until bytes arrive, something changes, or a time is up. */
_Static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "numbers go out as they are in memory");

#define ME "/rimakata"
#define PLAYER "org.mpris.MediaPlayer2.Player"
#define PROPERTIES "org.freedesktop.DBus.Properties"
#define TRIES 3 /* for each time Bluetooth is switched on */

const char *remote_bus;
int remote_link_ms = 5000, remote_again_ms = 10000;

/* Shared with whoever calls. */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_t thread;
static int bell = -1; /* rung when something changed */
static bool running, ends;
static void (*tell)(void);
static struct situation {
    bool on, playing;
    char address[18];
    unsigned int times; /* that it was switched on: off and on again may go by between two looks */
} want;
static remote_press presses[8];
static int press_count;

/* What the thread knows. */
typedef enum { NOTHING, WHO_IT_IS, HELLO, NEW_PLAYER, WAY, NEW_WAY } question;
static struct {
    int fd;
    uint8_t in[8192]; /* what arrived and isn't read yet. BlueZ's calls take about 200 bytes. */
    size_t have;
    uint32_t serial;
    question asked;    /* one at a time */
    uint32_t asked_in; /* the serial of that question */
    uint64_t until;    /* its answer is waited for */
    bool there;        /* BlueZ knows the player */
    bool told;         /* what it knows last */
    unsigned int times;
    int tries;
    uint64_t next_try;
    char way_to[18];   /* the headphones whose buttons were or will be looked for */
    uint64_t look_at;  /* 0: done */
} my;

/* ---- writing ---- */

typedef struct {
    uint8_t at[1000];
    size_t n; /* more than there is room for: it isn't sent */
} letter;

static void put(letter *l, const void *bytes, size_t n)
{
    if (l->n + n <= sizeof(l->at))
        memcpy(l->at + l->n, bytes, n);
    l->n += n;
}

static void put_even(letter *l, size_t to)
{
    while (l->n % to)
        put(l, "", 1);
}

static void put_number(letter *l, uint32_t v)
{
    put_even(l, 4);
    put(l, &v, 4);
}

static void put_text(letter *l, const char *s)
{
    put_number(l, (uint32_t)strlen(s));
    put(l, s, strlen(s) + 1);
}

static void put_kind(letter *l, const char *kind)
{
    uint8_t n = (uint8_t)strlen(kind);
    put(l, &n, 1);
    put(l, kind, (size_t)n + 1);
}

typedef enum { CALL = 1, ANSWER, REFUSAL, SIGNAL } letter_type;
typedef enum { PATH = 1, INTERFACE, MEMBER, ERROR, ANSWERS, TO, FROM, KINDS } field;

static void put_field(letter *l, field code, const char *kind, const char *s)
{
    if (!s)
        return;
    uint8_t c = (uint8_t)code;
    put_even(l, 8);
    put(l, &c, 1);
    put_kind(l, kind);
    if (*kind == 'g')
        put_kind(l, s);
    else
        put_text(l, s);
}

static void leave(void)
{
    if (my.fd >= 0)
        close(my.fd);
    my.fd = -1;
    my.have = 0;
    my.asked = NOTHING;
    my.there = false;
    my.look_at = 0;
    my.way_to[0] = '\0';
}

/* It goes on without the buttons, and perhaps with them a little later. */
static void lost(const char *why, const char *more)
{
    guard_soon("headphone buttons: %s%s%.80s", why, *more ? " " : "", more);
    leave();
    my.next_try = now_ms() + (uint64_t)remote_again_ms;
}

/* The bus takes far more at once than is ever sent here. When it doesn't, it hangs. */
static bool send_all(const void *bytes, size_t n)
{
    if (my.fd < 0)
        return false;
    if (send(my.fd, bytes, n, MSG_NOSIGNAL | MSG_DONTWAIT) == (ssize_t)n)
        return true;
    lost("the bus takes nothing", "");
    return false;
}

typedef struct {
    letter_type type;
    const char *to, *path, *interface, *member, *error, *kinds;
    uint32_t answers;
} head;

static bool post(const head *h, const letter *body)
{
    letter l = {.n = 0};
    size_t body_n = body ? body->n : 0;
    const uint8_t first[] = {'l', (uint8_t)h->type, 0, 1};
    put(&l, first, 4);
    put_number(&l, (uint32_t)body_n);
    put_number(&l, ++my.serial);
    put_number(&l, 0); /* the length of the fields, see below */
    put_field(&l, PATH, "o", h->path);
    put_field(&l, INTERFACE, "s", h->interface);
    put_field(&l, MEMBER, "s", h->member);
    put_field(&l, ERROR, "s", h->error);
    if (h->answers) {
        const uint8_t code = ANSWERS;
        put_even(&l, 8);
        put(&l, &code, 1);
        put_kind(&l, "u");
        put_number(&l, h->answers);
    }
    put_field(&l, TO, "s", h->to);
    put_field(&l, KINDS, "g", h->kinds);
    uint32_t fields = (uint32_t)l.n - 16;
    memcpy(l.at + 12, &fields, 4);
    put_even(&l, 8);
    if (body_n)
        put(&l, body->at, body_n <= sizeof(body->at) ? body_n : 0);
    return l.n <= sizeof(l.at) && body_n <= sizeof(l.at) && send_all(l.at, l.n);
}

static void ask(question what, const head *h, const letter *body)
{
    my.asked = what;
    my.until = now_ms() + (uint64_t)remote_again_ms / 2;
    if (h && post(h, body))
        my.asked_in = my.serial;
}

/* ---- what BlueZ is told ---- */

static void put_flag(letter *l, const char *name)
{
    put_even(l, 8);
    put_text(l, name);
    put_kind(l, "b");
    put_number(l, 1);
}

/* The state, and at first also what the player can do: a table of names and values. */
static void put_player(letter *l, bool playing, bool all)
{
    static const char *const can[] = {"CanPlay", "CanPause", "CanGoNext", "CanGoPrevious", "CanControl"};
    put_number(l, 0);
    size_t length_at = l->n - 4;
    put_even(l, 8);
    size_t from = l->n;
    put_text(l, "PlaybackStatus");
    put_kind(l, "s");
    put_text(l, playing ? "Playing" : "Paused");
    for (int i = 0; all && i < (int)ARRAY_LEN(can); ++i)
        put_flag(l, can[i]);
    uint32_t length = (uint32_t)(l->n - from);
    memcpy(l->at + length_at, &length, 4);
}

static void tell_state(bool playing)
{
    letter body = {.n = 0};
    put_text(&body, PLAYER);
    put_player(&body, playing, false);
    put_number(&body, 0); /* nothing else is out of date */
    my.told = playing;
    post(&(head){.type = SIGNAL, .path = ME, .interface = PROPERTIES, .member = "PropertiesChanged", .kinds = "sa{sv}as"}, &body);
}

static void ask_new_player(bool playing)
{
    letter body = {.n = 0};
    put_text(&body, ME);
    put_player(&body, playing, true);
    my.told = playing;
    ask(NEW_PLAYER, &(head){.type = CALL, .to = "org.bluez", .path = "/org/bluez/hci0", .interface = "org.bluez.Media1", .member = "RegisterPlayer", .kinds = "oa{sv}"}, &body);
}

/* The sound and the buttons are two connections. Phones open both, but part of BlueZ that does so isn't started here (see bt.sh).
 * Many headphones open the second one themselves, so they get some time first. */
static void ask_way(question what)
{
    char path[60];
    snprintf(path, sizeof(path), "/org/bluez/hci0/dev_%s", my.way_to);
    for (char *c = path + 20; *c; ++c)
        *c = *c == ':' ? '_' : *c >= 'a' ? (char)(*c - 'a' + 'A') : *c;
    letter body = {.n = 0};
    if (what == WAY) {
        put_text(&body, "org.bluez.MediaControl1");
        put_text(&body, "Connected");
        ask(what, &(head){.type = CALL, .to = "org.bluez", .path = path, .interface = PROPERTIES, .member = "Get", .kinds = "ss"}, &body);
    } else {
        put_text(&body, "0000110e-0000-1000-8000-00805f9b34fb"); /* A/V remote control */
        ask(what, &(head){.type = CALL, .to = "org.bluez", .path = path, .interface = "org.bluez.Device1", .member = "ConnectProfile", .kinds = "s"}, &body);
    }
}

/* ---- reading ---- */

typedef struct {
    const uint8_t *at;
    size_t n, size;
    bool bad; /* it isn't what it should be: everything from here on is empty */
} reader;

static void get_even(reader *r, size_t to)
{
    r->n = (r->n + to - 1) / to * to;
}

static const uint8_t *get(reader *r, size_t n)
{
    static const uint8_t none[8];
    if (r->bad || r->n > r->size || n > r->size - r->n) {
        r->bad = true;
        return none;
    }
    r->n += n;
    return r->at + r->n - n;
}

static uint32_t get_number(reader *r)
{
    uint32_t v;
    get_even(r, 4);
    memcpy(&v, get(r, 4), 4);
    return v;
}

/* n letters and the zero after them. */
static const char *get_letters(reader *r, uint32_t n)
{
    const char *s = n < r->size ? (const char *)get(r, (size_t)n + 1) : "";
    r->bad |= n >= r->size || (!r->bad && strnlen(s, (size_t)n + 1) != n);
    return r->bad ? "" : s;
}

static const char *get_text(reader *r)
{
    uint32_t n = get_number(r);
    return get_letters(r, n);
}

static const char *get_kind(reader *r)
{
    uint8_t n = *get(r, 1);
    return get_letters(r, n);
}

static void arrived(remote_press p)
{
    pthread_mutex_lock(&lock);
    if (want.on && press_count < (int)ARRAY_LEN(presses))
        presses[press_count++] = p;
    pthread_mutex_unlock(&lock);
    tell();
}

static void called(const head *h, uint32_t serial, bool wants_answer)
{
    static const struct {
        const char *name;
        remote_press press;
    } all[] = {{"Play", REMOTE_PLAY}, {"Pause", REMOTE_PAUSE}, {"Stop", REMOTE_PAUSE}, {"PlayPause", REMOTE_TOGGLE}, {"Next", REMOTE_NEXT}, {"Previous", REMOTE_PREVIOUS}};
    remote_press p = REMOTE_NOTHING;
    for (int i = 0; i < (int)ARRAY_LEN(all); ++i)
        if (!strcmp(h->path, ME) && !strcmp(h->interface, PLAYER) && !strcmp(h->member, all[i].name))
            p = all[i].press;
    if (p != REMOTE_NOTHING && my.there)
        arrived(p);
    if (!wants_answer)
        return;
    if (p != REMOTE_NOTHING)
        post(&(head){.type = ANSWER, .to = h->to, .answers = serial}, NULL);
    else
        post(&(head){.type = REFUSAL, .to = h->to, .answers = serial, .error = "org.freedesktop.DBus.Error.UnknownMethod"}, NULL);
}

static void answered(bool fine, const char *error, const char *kinds, reader *body)
{
    question what = my.asked;
    my.asked = NOTHING;
    switch (what) {
    case HELLO:
        if (fine)
            ask_new_player(my.told);
        else
            lost("not let in,", error);
        break;
    case NEW_PLAYER:
        my.there = fine;
        if (fine)
            guard_soon("headphone buttons: BlueZ knows the player");
        else
            lost("no player,", error);
        break;
    case WAY: {
        bool linked = fine && !strcmp(kinds, "v") && !strcmp(get_kind(body), "b") && get_number(body) == 1 && !body->bad;
        guard_soon("headphone buttons: %s%.80s", !fine ? "these headphones have none, " : linked ? "connected" : "not connected, asking", error);
        if (fine && !linked)
            ask_way(NEW_WAY);
        break;
    }
    case NEW_WAY:
        guard_soon("headphone buttons: %s%.80s", fine ? "connected now" : "no connection, ", error);
        break;
    default:
        break;
    }
}

/* One message, complete: 16 bytes, the fields up to a multiple of 8, the body. False when it makes no sense. */
static bool read_letter(const uint8_t *at, size_t fields, size_t body_at, size_t end)
{
    reader r = {at, 16, 16 + fields, false}, body = {at, body_at, end, false};
    head h = {.type = at[1], .to = "", .path = "", .interface = "", .member = "", .error = "", .kinds = ""};
    uint32_t serial;
    memcpy(&serial, at + 8, 4);
    while (!r.bad && r.n < r.size) {
        get_even(&r, 8);
        uint8_t code = *get(&r, 1);
        const char *kind = get_kind(&r), *s = "";
        uint32_t v = 0;
        if (!strcmp(kind, "s") || !strcmp(kind, "o"))
            s = get_text(&r);
        else if (!strcmp(kind, "g"))
            s = get_kind(&r);
        else if (!strcmp(kind, "u"))
            v = get_number(&r);
        else
            r.bad = true;
        switch (code) {
        case PATH: h.path = s; break;
        case INTERFACE: h.interface = s; break;
        case MEMBER: h.member = s; break;
        case ERROR: h.error = s; break;
        case ANSWERS: h.answers = v; break;
        case FROM: h.to = s; break; /* an answer goes back there */
        case KINDS: h.kinds = s; break;
        default: break;
        }
    }
    if (r.bad || !serial)
        return false;
    if (h.type == CALL)
        called(&h, serial, !(at[2] & 1));
    else if ((h.type == ANSWER || h.type == REFUSAL) && my.asked > WHO_IT_IS && h.answers == my.asked_in)
        answered(h.type == ANSWER, h.error, h.kinds, &body);
    return true; /* signals, and answers that come too late, are of no interest */
}

/* Takes what is complete from what arrived. */
static void read_all(void)
{
    size_t from = 0;
    while (my.fd >= 0) {
        const uint8_t *at = my.in + from;
        size_t have = my.have - from;
        if (my.asked == WHO_IT_IS) { /* rows of text, until it lets one in */
            const uint8_t *end = memmem(at, have, "\r\n", 2);
            if (!end)
                break;
            if (have < 3 || memcmp(at, "OK ", 3)) {
                lost("not let in", "");
                return;
            }
            from += (size_t)(end - at) + 2;
            if (send_all("BEGIN\r\n", 7))
                ask(HELLO, &(head){.type = CALL, .to = "org.freedesktop.DBus", .path = "/org/freedesktop/DBus", .interface = "org.freedesktop.DBus", .member = "Hello"}, NULL);
            continue;
        }
        if (have < 16)
            break;
        uint32_t body, fields;
        memcpy(&body, at + 4, 4);
        memcpy(&fields, at + 12, 4);
        if (at[0] != 'l' || at[3] != 1 || body > sizeof(my.in) || fields > sizeof(my.in) || (16 + (size_t)fields + 7) / 8 * 8 + body > sizeof(my.in)) {
            lost("the bus makes no sense", "");
            return;
        }
        size_t body_at = (16 + (size_t)fields + 7) / 8 * 8;
        if (have < body_at + body)
            break;
        if (!read_letter(at, fields, body_at, body_at + body)) {
            lost("the bus makes no sense", "");
            return;
        }
        from += body_at + body;
    }
    if (my.fd < 0)
        return;
    memmove(my.in, my.in + from, my.have - from);
    my.have -= from;
}

static void receive(void)
{
    ssize_t n = recv(my.fd, my.in + my.have, sizeof(my.in) - my.have, MSG_DONTWAIT);
    if (n < 0 && (errno == EAGAIN || errno == EINTR))
        return;
    if (n <= 0) {
        lost("the bus is gone", "");
        return;
    }
    my.have += (size_t)n;
    read_all();
}

/* ---- one thing after the other ---- */

static void come(void)
{
    const char *const places[] = {remote_bus, "/var/run/dbus/system_bus_socket", "/run/dbus/system_bus_socket"};
    my.fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    int problem = errno;
    bool in = false;
    for (int i = 0; my.fd >= 0 && !in && i < (remote_bus ? 1 : (int)ARRAY_LEN(places)); ++i) {
        struct sockaddr_un a = {.sun_family = AF_UNIX};
        if (!places[i])
            continue;
        snprintf(a.sun_path, sizeof(a.sun_path), "%s", places[i]);
        in = connect(my.fd, (struct sockaddr *)&a, sizeof(a)) == 0;
        problem = errno;
    }
    if (!in) {
        lost("no bus,", strerror(problem));
        return;
    }
    /* A zero, and the user's number as text in hexadecimal digits. The bus checks it with the kernel. */
    char id[12], who[60] = "";
    size_t n = 0;
    snprintf(id, sizeof(id), "%u", (unsigned int)geteuid());
    n += 1 + (size_t)snprintf(who + 1, sizeof(who) - 1, "AUTH EXTERNAL ");
    for (const char *c = id; *c; ++c)
        n += (size_t)snprintf(who + n, sizeof(who) - n, "%02x", *c);
    n += (size_t)snprintf(who + n, sizeof(who) - n, "\r\n");
    ask(WHO_IT_IS, NULL, NULL);
    send_all(who, n);
}

/* Does what is due, and says for how many ms nothing else is: -1 for ever. */
static int go_on(const struct situation *w)
{
    uint64_t now = now_ms();
    if (!w->on || w->times != my.times) {
        leave();
        my.times = w->times;
        my.tries = 0;
        my.next_try = 0;
    }
    if (!w->on)
        return -1;
    if (my.fd < 0) {
        if (my.tries >= TRIES)
            return -1;
        if (now < my.next_try)
            return (int)(my.next_try - now);
        ++my.tries;
        my.told = w->playing;
        come();
        return my.fd < 0 ? 0 : remote_again_ms / 2;
    }
    if (my.asked != NOTHING && now >= my.until) {
        if (!my.there) {
            lost("no answer", "");
            return 0;
        }
        guard_soon("headphone buttons: no answer about the connection");
        my.asked = NOTHING;
    }
    if (my.there && w->playing != my.told)
        tell_state(w->playing);
    if (strcmp(w->address, my.way_to)) {
        snprintf(my.way_to, sizeof(my.way_to), "%s", w->address);
        my.look_at = *w->address ? now + (uint64_t)remote_link_ms : 0;
    }
    if (my.there && my.look_at && now >= my.look_at && my.asked == NOTHING) {
        my.look_at = 0;
        ask_way(WAY);
    }
    if (my.fd < 0)
        return 0;
    uint64_t next = my.asked != NOTHING ? my.until : my.there && my.look_at ? my.look_at : 0;
    return !next ? -1 : next <= now ? 0 : (int)(next - now);
}

static void *work(void *unused)
{
    prctl(PR_SET_NAME, "buttons");
    for (;;) {
        pthread_mutex_lock(&lock);
        struct situation w = want;
        bool over = ends;
        pthread_mutex_unlock(&lock);
        if (over)
            break;
        int wait = go_on(&w);
        struct pollfd p[] = {{.fd = bell, .events = POLLIN}, {.fd = my.fd, .events = POLLIN}};
        if (poll(p, 2, wait) <= 0)
            continue;
        uint64_t rung;
        if (p[0].revents && read(bell, &rung, sizeof(rung)) < 0)
            continue;
        if (p[1].revents && my.fd >= 0)
            receive();
    }
    leave();
    return unused;
}

void remote_start(void (*pressed)(void))
{
    tell = pressed;
    memset(&want, 0, sizeof(want));
    memset(&my, 0, sizeof(my));
    my.fd = -1;
    press_count = 0;
    ends = false;
}

void remote_stop(void)
{
    pthread_mutex_lock(&lock);
    bool was = running;
    ends = true;
    running = false;
    pthread_mutex_unlock(&lock);
    if (was) {
        eventfd_write(bell, 1);
        pthread_join(thread, NULL);
        close(bell);
        bell = -1;
    }
}

void remote_tell(bool on, const char *address, bool playing)
{
    if (!bt_is_address(address))
        address = "";
    pthread_mutex_lock(&lock);
    bool news = on != want.on || playing != want.playing || strcmp(address, want.address);
    want.times += on && !want.on;
    want.on = on;
    want.playing = playing;
    snprintf(want.address, sizeof(want.address), "%s", address);
    if (!on)
        press_count = 0;
    if (news && on && !running && !ends && (bell = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK)) >= 0) {
        running = pthread_create(&thread, NULL, work, NULL) == 0;
        if (!running) {
            close(bell);
            bell = -1;
        }
    } else if (news && running)
        eventfd_write(bell, 1);
    pthread_mutex_unlock(&lock);
}

remote_press remote_take(void)
{
    remote_press p = REMOTE_NOTHING;
    pthread_mutex_lock(&lock);
    if (press_count) {
        p = presses[0];
        memmove(presses, presses + 1, (size_t)--press_count * sizeof(presses[0]));
    }
    pthread_mutex_unlock(&lock);
    return p;
}
