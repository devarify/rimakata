#include "update.h"

#include <dirent.h>
#include <fcntl.h>
#include <mbedtls/base64.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "clock.h"
#include "guard.h"
#include "lyrics.h"
#include "util.h"

#define MOST_FILES 24
#define MOST_LIST 4096
#define MOST_BYTES (16 << 20) /* of one file */
#define DAY_S 86400
#define PROGRAM "rimakata"    /* goes last: while it is still the old one, the update can be made once more */

extern const char rk_update_key[]; /* PEM. The other half never leaves the computer where releases are made. */
#ifdef RK_TEST
const char *test_update_key;
#define KEY (test_update_key ? test_update_key : rk_update_key)
atomic_int test_think_ms = 30000;
#define THINK_MS test_think_ms
#else
#define KEY rk_update_key
#define THINK_MS 30000 /* the Wi-Fi stays on for who has just been told about a newer version */
#endif

typedef struct {
    char name[40];
    unsigned char hash[32];
    int size;
    bool wanted; /* the card has another one, or none */
} item;

static struct {
    char folder[600];
    http_server from[2];
    void (*changed)(void);
} set;

/* Only the network thread touches these. */
static item items[MOST_FILES];
static int item_count;
static char tells[MOST_LIST]; /* what is new, as the list says it */
static char on_card[16] = RK_VERSION; /* this one, or a newer one that was put there and is not open yet */

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static update_status shown;
static char shown_news[MOST_LIST];
static unsigned int wish; /* counts what was asked for: what an older one has to say counts no more */
static struct {
    bool fresh;       /* nobody has fetched this answer yet */
    char version[16];
    int64_t known;    /* when that was, in seconds since 1970 */
} heard;
static int before, under_way; /* bytes of the files that are done, and of the one that is being fetched */
static atomic_int arrived;    /* of that one, with what the server says around it */

static void tell(unsigned int mine, update_state state, const char *version, int size)
{
    pthread_mutex_lock(&lock);
    bool news = mine == wish;
    if (news) {
        shown.state = state;
        if (version) {
            snprintf(shown.version, sizeof(shown.version), "%s", version);
            snprintf(shown_news, sizeof(shown_news), "%s", state == UPDATE_THERE ? tells : "");
            shown.size = size;
        }
    }
    pthread_mutex_unlock(&lock);
    if (news && set.changed)
        set.changed();
}

static unsigned int newest_wish(void)
{
    pthread_mutex_lock(&lock);
    unsigned int mine = wish;
    pthread_mutex_unlock(&lock);
    return mine;
}

/* ---- the list of a release ---- */

/* The last row holds the signature of all rows above it. */
static bool genuine(const char *text, const char *mark, const char *end)
{
    unsigned char signature[100], hash[32];
    size_t length = 0;
    const char *code = mark + 6;
    mbedtls_pk_context key;
    mbedtls_pk_init(&key);
    bool ok = end > code && end[-1] == '\n' && strchr(code, '\n') == end - 1 &&
              mbedtls_base64_decode(signature, sizeof(signature), &length, (const unsigned char *)code, (size_t)(end - 1 - code)) == 0 && length &&
              mbedtls_sha256((const unsigned char *)text, (size_t)(mark - text), hash, 0) == 0 &&
              mbedtls_pk_parse_public_key(&key, (const unsigned char *)KEY, strlen(KEY) + 1) == 0 &&
              mbedtls_pk_verify(&key, MBEDTLS_MD_SHA256, hash, sizeof(hash), signature, length) == 0;
    mbedtls_pk_free(&key);
    return ok;
}

static bool read_item(const char *row, item *it)
{
    int end = 0;
    if (strspn(row, "0123456789abcdef") != 64 || sscanf(row + 64, " %9d %39[A-Za-z0-9._-]%n", &it->size, it->name, &end) != 2 || row[64 + end] ||
        it->name[0] == '.' || it->size < 0 || it->size > MOST_BYTES)
        return false;
    for (int i = 0; i < 32; ++i) {
        unsigned int byte;
        sscanf(row + i * 2, "%2x", &byte);
        it->hash[i] = (unsigned char)byte;
    }
    return true;
}

static bool read_list(char *text, size_t length, char version[16])
{
    char *mark = strlen(text) == length ? strstr(text, "\ntanda ") : NULL;
    if (!mark || !genuine(text, ++mark, text + length))
        return false;
    *mark = '\0';
    int end = 0;
    if (sscanf(text, "Rimakata %15[0-9.]%n", version, &end) != 1 || text[end] != '\n' || !newer_version(version, "0.0.0"))
        return false;
    item_count = 0;
    size_t told = 0;
    tells[0] = '\0';
    for (char *row = text + end + 1, *next; *row; row = next + 1) {
        next = strchr(row, '\n');
        *next = '\0';
        if (row[0] == '#' && row[1] == '+' && told + strlen(row) < sizeof(tells))
            told += (size_t)snprintf(tells + told, sizeof(tells) - told, "%s\n", row + 2);
        if (*row == '#') /* or something that only a later version knows */
            continue;
        if (item_count == MOST_FILES || !read_item(row, &items[item_count]))
            return false;
        ++item_count;
    }
    return item_count > 0;
}

/* ---- the card ---- */

static bool matches(const item *it, const char *data, size_t length)
{
    unsigned char hash[32];
    return length == (size_t)it->size && mbedtls_sha256((const unsigned char *)data, length, hash, 0) == 0 && !memcmp(hash, it->hash, sizeof(hash));
}

static const char *path_of(char *out, size_t size, const char *name, const char *end)
{
    snprintf(out, size, "%s/%s%s", set.folder, name, end);
    return out;
}

static bool have(const item *it)
{
    char path[700];
    size_t length = 0;
    char *data = read_file(path_of(path, sizeof(path), it->name, ""), (size_t)it->size, &length);
    bool same = data && matches(it, data, length);
    free(data);
    return same;
}

/* What an update left behind that didn't come to its end. */
static void clear_away(void)
{
    DIR *d = opendir(set.folder);
    for (struct dirent *e; d && (e = readdir(d));) {
        const char *end = strstr(e->d_name, FRESH);
        char path[900];
        if (end && (!strcmp(end, FRESH) || !strcmp(end, FRESH ".tmp")))
            unlink(path_of(path, sizeof(path), e->d_name, ""));
    }
    if (d)
        closedir(d);
}

static bool put_in_place(void)
{
    char from[700], to[700];
    for (int last = 0; last < 2; ++last)
        for (int i = 0; i < item_count; ++i) {
            bool program = !strcmp(items[i].name, PROGRAM);
            if (items[i].wanted && program == last && !replace_on_card(path_of(from, sizeof(from), items[i].name, FRESH), path_of(to, sizeof(to), items[i].name, "")))
                return false;
        }
    return true;
}

/* ---- on the network thread ---- */

static update_state without(wifi_result network)
{
    return network == WIFI_NO_NETWORK ? UPDATE_NO_NETWORK : UPDATE_NO_WIFI;
}

static void trace(update_state state, const char *version, int size)
{
    if (state == UPDATE_THERE)
        guard_soon("update: %s is there, %d bytes to fetch", version, size);
    else if (state == UPDATE_DONE)
        guard_soon("update: %s is on the card", version);
    else
        guard_soon("update: %s", state == UPDATE_NEWEST ? "this is the newest" : state == UPDATE_REFUSED ? "refused, not what was published" : state == UPDATE_NO_ANSWER ? "no answer" : state == UPDATE_NO_CARD ? "the card can't be written" : "no connection");
}

/* Asks for the list of the latest release, until one of the two places has a genuine one. */
static update_state ask(char version[16], atomic_bool *stop)
{
    update_state state = UPDATE_NO_ANSWER;
    for (int i = 0; i < 2 && (state == UPDATE_NO_ANSWER || state == UPDATE_REFUSED) && set.from[i].host && !*stop; ++i) {
        char *text;
        size_t length;
        if (http_fetch(&set.from[i], "/terbaru", MOST_LIST, &text, &length, NULL, stop) == 200)
            state = !read_list(text, length, version) ? UPDATE_REFUSED : newer_version(version, RK_VERSION) && !newer_version(on_card, version) ? UPDATE_THERE : UPDATE_NEWEST;
        free(text);
    }
    if (!*stop && (state == UPDATE_THERE || state == UPDATE_NEWEST)) {
        int64_t now = clock_now();
        pthread_mutex_lock(&lock);
        heard.fresh = true;
        heard.known = now;
        snprintf(heard.version, sizeof(heard.version), "%s", state == UPDATE_THERE ? version : "");
        pthread_mutex_unlock(&lock);
    }
    return state;
}

static int look(wifi_result network, atomic_bool *stop)
{
    unsigned int mine = newest_wish();
    char version[16] = "";
    int size = 0;
    clear_away();
    update_state state = network == WIFI_OK ? ask(version, stop) : without(network);
    for (int i = 0; state == UPDATE_THERE && i < item_count && !*stop; ++i) {
        items[i].wanted = !have(&items[i]);
        size += items[i].wanted ? items[i].size : 0;
    }
    if (*stop)
        return 0;
    trace(state, version, size);
    tell(mine, state, version, size);
    return state == UPDATE_THERE ? THINK_MS : 0;
}

static bool known_today(void)
{
    int64_t now = clock_now();
    pthread_mutex_lock(&lock);
    int64_t known = heard.known;
    pthread_mutex_unlock(&lock);
    return known && now >= known && now - known < DAY_S;
}

/* By now the clock is more likely to be right than when this was asked for. */
static int peek(wifi_result network, atomic_bool *stop)
{
    char version[16] = "";
    update_state now = update_get().state;
    if (network != WIFI_OK || now == UPDATE_THERE || now == UPDATE_LOADING || known_today()) /* what somebody is looking at stays as it is */
        return 0;
    update_state state = ask(version, stop);
    if (*stop || (state != UPDATE_THERE && state != UPDATE_NEWEST))
        return 0;
    guard_soon("update: %s", state == UPDATE_THERE ? "a newer version was heard of" : "this is the newest");
    if (set.changed)
        set.changed();
    return 0;
}

/* Where files have rights of their own, the new one gets those of the one it replaces: it may be a program. */
static bool keep(const item *it, const char *data, size_t length)
{
    char path[700], old[700];
    struct stat was;
    if (!write_file(path_of(path, sizeof(path), it->name, FRESH), data, length))
        return false;
    if (stat(path_of(old, sizeof(old), it->name, ""), &was) == 0)
        chmod(path, was.st_mode & 0777);
    return true;
}

/* From the second place too: right after a release the first one can still have the files of the one before. */
static update_state fetch(const item *it, atomic_bool *stop)
{
    char name[80];
    snprintf(name, sizeof(name), "/apps/rimakata/%s", it->name);
    pthread_mutex_lock(&lock);
    before += under_way;
    under_way = it->size;
    arrived = 0;
    pthread_mutex_unlock(&lock);
    update_state state = UPDATE_NO_ANSWER;
    for (int i = 0; i < 2 && (state == UPDATE_NO_ANSWER || state == UPDATE_REFUSED) && set.from[i].host && !*stop; ++i) {
        char *data;
        size_t length;
        arrived = 0;
        if (http_fetch(&set.from[i], name, (size_t)it->size + 1024, &data, &length, &arrived, stop) == 200)
            state = !matches(it, data, length) ? UPDATE_REFUSED : keep(it, data, length) ? UPDATE_DONE : UPDATE_NO_CARD;
        free(data);
    }
    return state;
}

static int load(wifi_result network, atomic_bool *stop)
{
    unsigned int mine = newest_wish();
    char version[16];
    pthread_mutex_lock(&lock);
    snprintf(version, sizeof(version), "%s", shown.version);
    pthread_mutex_unlock(&lock);
    update_state state = network == WIFI_OK ? UPDATE_DONE : without(network);
    for (int i = 0; i < item_count && state == UPDATE_DONE && !*stop; ++i)
        if (items[i].wanted)
            state = fetch(&items[i], stop);
    if (state == UPDATE_DONE && !*stop) {
        if (put_in_place())
            snprintf(on_card, sizeof(on_card), "%s", version);
        else
            state = UPDATE_NO_CARD;
    }
    if (state != UPDATE_DONE || *stop)
        clear_away();
    if (*stop)
        return 0;
    trace(state, version, 0);
    tell(mine, state, NULL, 0);
    return 0;
}

/* ---- for the screen ---- */

void update_start(const char *folder, const http_server *first, const http_server *second, void (*changed)(void))
{
    snprintf(set.folder, sizeof(set.folder), "%s", folder);
    set.from[0] = first ? *first : (http_server){0};
    set.from[1] = second ? *second : (http_server){0};
    set.changed = changed;
    pthread_mutex_lock(&lock);
    ++wish;
    memset(&shown, 0, sizeof(shown));
    memset(&heard, 0, sizeof(heard));
    pthread_mutex_unlock(&lock);
}

static void begin(update_state state)
{
    pthread_mutex_lock(&lock);
    ++wish;
    shown.state = state;
    before = under_way = arrived = 0;
    pthread_mutex_unlock(&lock);
}

void update_look(void)
{
    begin(UPDATE_LOOKING);
    lyrics_errand(look);
}

void update_load(void)
{
    if (update_get().state != UPDATE_THERE)
        return;
    begin(UPDATE_LOADING);
    lyrics_errand(load);
}

void update_forget(void)
{
    if (update_get().state == UPDATE_IDLE)
        return;
    begin(UPDATE_IDLE);
    lyrics_errand(NULL);
}

void update_peek(peek_how how, int64_t known)
{
    pthread_mutex_lock(&lock);
    if (known > heard.known)
        heard.known = known;
    pthread_mutex_unlock(&lock);
    if (how == PEEK_NOT || !known_today())
        lyrics_along(how == PEEK_NOT ? NULL : peek, how == PEEK_NOW);
}

bool update_heard(char version[16])
{
    pthread_mutex_lock(&lock);
    bool fresh = heard.fresh;
    heard.fresh = false;
    if (fresh)
        snprintf(version, 16, "%s", heard.version);
    pthread_mutex_unlock(&lock);
    return fresh;
}

bool update_busy(void)
{
    update_state s = update_get().state;
    return s == UPDATE_LOOKING || s == UPDATE_LOADING;
}

void update_news(char *out, size_t size)
{
    pthread_mutex_lock(&lock);
    snprintf(out, size, "%s", shown.state == UPDATE_THERE ? shown_news : "");
    pthread_mutex_unlock(&lock);
}

update_status update_get(void)
{
    pthread_mutex_lock(&lock);
    update_status s = shown;
    int part = arrived, got = before + (part < under_way ? part : under_way);
    pthread_mutex_unlock(&lock);
    s.percent = s.state == UPDATE_DONE || got >= s.size ? 100 : (int)((long long)got * 100 / s.size);
    return s;
}
