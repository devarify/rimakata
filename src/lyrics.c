#include "lyrics.h"

#include <cJSON.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "decoder.h"
#include "store.h"
#include "util.h"

#define MAX_SONGS 8
#define MAX_LRC 1000000
#define NOT_FOUND_S (14 * 86400)
#define REST_MS 300000 /* after a failed connection, wait before trying by itself again */

static pthread_t thread;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static bool running;
static void (*notify)(void);
static http_server api;

static struct {
    bool search, scan, join, rest, online, again;
    lyrics_song songs[MAX_SONGS];
    int count;
    char hex[65], password[64];
} ask;
static atomic_bool quit, interrupt;

static unsigned int serial;
static lyrics_state state = LYR_WAITING;
static lrc *found;
static scan_state scanned;
static wifi_net nets[32];
static int net_count;
static uint64_t retry_at;

/* ---- names ---- */

static uint32_t next_char(const unsigned char **p)
{
    const unsigned char *s = *p;
    uint32_t c = *s++;
    int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (more)
        c &= 0x3Fu >> more;
    while (more-- && (*s & 0xC0) == 0x80)
        c = c << 6 | (*s++ & 0x3F);
    *p = s;
    return c;
}

/* Base letters for U+00C0..U+017F; '*' stays as it is. */
static const char base[] =
    "aaaaaaaceeeeiiiidnooooo*ouuuuytsaaaaaaaceeeeiiiidnooooo*ouuuuyty"
    "aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiiiiijjkkklllllll"
    "lllnnnnnnnnnoooooooorrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs";

static bool skip_part(const char *words)
{
    static const char *const noise[] = {"feat", "ft", "featuring", "with", "remaster", "remastered", "prod"};
    while (*words == ' ')
        ++words;
    if (strstr(words, "remaster"))
        return true;
    for (size_t i = 0; i < ARRAY_LEN(noise); ++i) {
        size_t n = strlen(noise[i]);
        if (!strncmp(words, noise[i], n) && (words[n] == ' ' || words[n] == '.' || !words[n]))
            return true;
    }
    return false;
}

/* Lower case, no accents or punctuation, without "(feat. ...)" and "- 2011 Remaster".
 * "(Live)" and the like stay: that is another recording. */
static void simplify(char *out, size_t size, const char *in)
{
    char flat[600];
    size_t n = 0;
    const unsigned char *p = (const unsigned char *)in;
    while (*p && n + 5 < sizeof(flat)) {
        const unsigned char *from = p;
        uint32_t c = next_char(&p);
        if (c < 0x80)
            flat[n++] = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c);
        else if (c >= 0xC0 && c < 0x180 && base[c - 0xC0] != '*')
            flat[n++] = base[c - 0xC0];
        else if (c == 0xD7 || c == 0xF7 || (c >= 0x2000 && c < 0x2070))
            flat[n++] = c == 0x2013 || c == 0x2014 ? '-' : c == 0x2018 || c == 0x2019 ? '\'' : ' ';
        else if (c == 0xFF08 || c == 0xFF09)
            flat[n++] = c == 0xFF08 ? '(' : ')';
        else {
            memcpy(flat + n, from, (size_t)(p - from));
            n += (size_t)(p - from);
        }
    }
    flat[n] = '\0';
    for (char *open = flat; (open = strpbrk(open, "([")); ++open) {
        char *close = strchr(open, *open == '(' ? ')' : ']');
        if (!close)
            break;
        *close = '\0';
        bool skip = skip_part(open + 1);
        *close = ' ';
        if (skip)
            memset(open, ' ', (size_t)(close - open));
    }
    for (char *dash = flat; (dash = strstr(dash, " - ")); dash += 3)
        if (skip_part(dash + 3)) {
            *dash = '\0';
            break;
        }
    for (char *f = flat; (f = strstr(f, " f")); f += 2)
        if (!strncmp(f + 1, "feat. ", 6) || !strncmp(f + 1, "feat ", 5) || !strncmp(f + 1, "ft. ", 4)) {
            *f = '\0';
            break;
        }
    size_t used = 0;
    bool gap = false;
    for (char *c = flat; *c && used + 5 < size; ++c) {
        if (*c == '\'' || *c == '.')
            continue;
        if (*c == '&') {
            if (used)
                out[used++] = ' ';
            memcpy(out + used, "and", 3);
            used += 3;
            gap = true;
        } else if ((unsigned char)*c >= 0x80 || (*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9')) {
            if (gap && used)
                out[used++] = ' ';
            gap = false;
            out[used++] = *c;
        } else
            gap = true;
    }
    out[used] = '\0';
    if (!used) /* a name of only signs, like "???" */
        snprintf(out, size, "%s", in);
}

bool lyrics_same(const char *a, const char *b)
{
    char x[600], y[600];
    simplify(x, sizeof(x), a);
    simplify(y, sizeof(y), b);
    return *x && !strcmp(x, y);
}

/* ---- lyrics on the card ---- */

static lrc *load_lrc(const char *path)
{
    size_t length;
    char *data = read_file(path, MAX_LRC, &length);
    lrc *l = data ? lrc_parse(data, length) : NULL;
    free(data);
    return l;
}

static void note_path(char *out, size_t size, const char *song, const char *kind)
{
    char name[60];
    snprintf(name, sizeof(name), "lirik/%016llx.%s", (unsigned long long)hash_text(song), kind);
    store_path(name, out, size);
}

static lrc *on_card(const char *song)
{
    char note[700], path[1100], stem[1024];
    lrc *l = NULL;
    note_path(note, sizeof(note), song, "pilih");
    char *choice = read_file(note, 1023, NULL);
    if (choice)
        l = load_lrc(choice);
    free(choice);
    path_stem(stem, sizeof(stem), song);
    snprintf(path, sizeof(path), "%s.lrc", stem);
    if (!l)
        l = load_lrc(path);
    snprintf(path, sizeof(path), "%s.LRC", stem);
    if (!l)
        l = load_lrc(path);
    note_path(note, sizeof(note), song, "lrc");
    if (!l)
        l = load_lrc(note);
    track_info info;
    if (!l && decoder_info(song, &info, true) && info.lyrics) {
        l = lrc_parse(info.lyrics, strlen(info.lyrics));
        free(info.lyrics);
    }
    return l;
}

lrc *lyrics_choose(const char *song, const char *file)
{
    lrc *l = load_lrc(file);
    if (l) {
        char note[700];
        note_path(note, sizeof(note), song, "pilih");
        write_file(note, file, strlen(file));
    }
    return l;
}

static void keep(const char *song, const char *text)
{
    char stem[1024], path[1100];
    path_stem(stem, sizeof(stem), song);
    snprintf(path, sizeof(path), "%s.lrc", stem);
    if (!file_exists(path) && write_file(path, text, strlen(text)))
        return;
    note_path(path, sizeof(path), song, "lrc");
    write_file(path, text, strlen(text));
}

static bool known_missing(const char *song)
{
    char note[700];
    struct stat st;
    note_path(note, sizeof(note), song, "kosong");
    return stat(note, &st) == 0 && time(NULL) - st.st_mtime < NOT_FOUND_S;
}

/* ---- LRCLIB ---- */

static const char *text_of(const cJSON *item, const char *name)
{
    const char *s = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(item, name));
    return s ? s : "";
}

/* Title, artist and length must all agree. A doubtful match is no match. */
static bool fits(const cJSON *item, const lyrics_song *s)
{
    const cJSON *length = cJSON_GetObjectItemCaseSensitive(item, "duration");
    if (!cJSON_IsNumber(length) || !lyrics_same(text_of(item, "trackName"), s->title) ||
        !lyrics_same(text_of(item, "artistName"), s->artist))
        return false;
    double off = length->valuedouble * 1000 - s->duration_ms;
    /* Whole seconds on either side add up to one second of rounding. */
    return off >= -2999 && off <= 2999;
}

static lrc *pick(const cJSON *list, const lyrics_song *s, char **text)
{
    lrc *best = NULL;
    const cJSON *item;
    cJSON_ArrayForEach(item, list)
    {
        bool album = lyrics_same(text_of(item, "albumName"), s->album);
        if (!fits(item, s) || (best && !album))
            continue;
        const char *synced = text_of(item, "syncedLyrics");
        lrc *l = lrc_parse(synced, strlen(synced));
        if (!l)
            continue;
        lrc_free(best);
        free(*text);
        best = l;
        *text = text_dup(synced);
        if (album)
            break;
    }
    return best;
}

/* An answer that is not JSON (a hotel login page, a cut-off reply) counts as a server problem. */
static lyrics_state query(const char *path, bool list, const lyrics_song *s, lrc **out)
{
    char *body, *text = NULL;
    int status = http_get(&api, path, &body, &interrupt);
    if (status == 404) {
        free(body);
        return LYR_NOT_FOUND;
    }
    cJSON *json = status == 200 ? cJSON_Parse(body) : NULL;
    free(body);
    if (!json || (list ? !cJSON_IsArray(json) : !cJSON_IsObject(json))) {
        cJSON_Delete(json);
        return LYR_SERVER;
    }
    if (list)
        *out = pick(json, s, &text);
    else {
        cJSON *one = cJSON_CreateArray();
        cJSON_AddItemToArray(one, json);
        json = one;
        *out = pick(json, s, &text);
    }
    cJSON_Delete(json);
    if (*out)
        keep(s->path, text);
    free(text);
    return *out ? LYR_READY : LYR_NOT_FOUND;
}

static lyrics_state online(const lyrics_song *given, lrc **out)
{
    lyrics_song s = *given;
    char *dash = strstr(s.title, " - ");
    if (!s.artist[0] && dash) { /* "Artist - Title.mp3" without tags */
        *dash = '\0';
        snprintf(s.artist, sizeof(s.artist), "%s", s.title);
        memmove(s.title, dash + 3, strlen(dash + 3) + 1);
    }
    if (!s.artist[0] || !s.title[0] || s.duration_ms < 1000)
        return LYR_NOT_FOUND;
    char path[2400] = "/api/get?artist_name=";
    bool ok = http_encode(path, sizeof(path), s.artist);
    strcat(path, ok ? "&track_name=" : "");
    ok = ok && http_encode(path, sizeof(path) - 60, s.title);
    lyrics_state result = LYR_NOT_FOUND;
    if (ok && s.album[0]) {
        size_t n = strlen(path);
        strcat(path, "&album_name=");
        if (http_encode(path, sizeof(path) - 40, s.album)) {
            sprintf(path + strlen(path), "&duration=%d", (int)((s.duration_ms + 500) / 1000));
            result = query(path, false, &s, out);
        }
        path[n] = '\0';
    }
    if (ok && result == LYR_NOT_FOUND) {
        memmove(path + 11, path + 8, strlen(path + 8) + 1);
        memcpy(path, "/api/search", 11);
        result = query(path, true, &s, out);
    }
    return result;
}

/* ---- the network thread ---- */

static bool publish(unsigned int mine, lyrics_state value, lrc *l)
{
    pthread_mutex_lock(&lock);
    bool current = mine == serial;
    if (current) {
        lrc_free(found);
        found = l;
        state = value;
    } else
        lrc_free(l);
    pthread_mutex_unlock(&lock);
    if (current && notify)
        notify();
    return current;
}

static void search(const lyrics_song *songs, int count, unsigned int mine, bool allowed, bool again, bool *connected)
{
    for (int i = 0; i < count; ++i) {
        lrc *l = on_card(songs[i].path);
        if (l || known_missing(songs[i].path)) {
            if (i == 0 && (l || !again)) {
                publish(mine, l ? LYR_READY : LYR_NOT_FOUND, l);
                if (!*connected)
                    return; /* the others are not worth turning the radio on for */
                continue;
            }
            lrc_free(l);
            if (i)
                continue;
        }
        if (!allowed) {
            publish(mine, LYR_WAITING, NULL);
            return;
        }
        if (!*connected) {
            if (!wifi_has_saved() || (!again && now_ms() < retry_at)) {
                publish(mine, LYR_OFFLINE, NULL);
                return;
            }
            publish(mine, LYR_CONNECTING, NULL);
            *connected = wifi_up(&interrupt) == WIFI_OK;
            if (!*connected) {
                if (!interrupt) {
                    retry_at = now_ms() + REST_MS;
                    wifi_down();
                }
                publish(mine, LYR_WIFI_FAILED, NULL);
                return;
            }
            retry_at = 0;
        }
        if (i == 0)
            publish(mine, LYR_SEARCHING, NULL);
        l = NULL;
        lyrics_state result = online(&songs[i], &l);
        if (interrupt) {
            lrc_free(l);
            return;
        }
        char note[700];
        note_path(note, sizeof(note), songs[i].path, "kosong");
        if (result == LYR_NOT_FOUND)
            write_file(note, "", 0);
        else if (result == LYR_READY)
            unlink(note);
        if (i == 0)
            publish(mine, result, l);
        else
            lrc_free(l);
        if (result == LYR_SERVER)
            return;
    }
}

static void *run(void *unused)
{
    (void)unused;
    static lyrics_song songs[MAX_SONGS];
    bool connected = false;
    pthread_mutex_lock(&lock);
    while (!quit) {
        if (!ask.search && !ask.scan && !ask.join && !ask.rest) {
            pthread_cond_wait(&wake, &lock);
            continue;
        }
        interrupt = false;
        if (ask.join) {
            ask.join = false;
            retry_at = 0;
            if (connected) {
                pthread_mutex_unlock(&lock);
                wifi_down();
                connected = false;
                pthread_mutex_lock(&lock);
            }
        } else if (ask.scan) {
            ask.scan = false;
            pthread_mutex_unlock(&lock);
            static wifi_net fresh[32];
            int n = wifi_scan(fresh, 32, &interrupt);
            pthread_mutex_lock(&lock);
            if (!ask.scan) {
                scanned = n < 0 ? SCAN_FAILED : SCAN_DONE;
                net_count = n < 0 ? 0 : n;
                memcpy(nets, fresh, sizeof(nets));
            }
            pthread_mutex_unlock(&lock);
            if (notify)
                notify();
            pthread_mutex_lock(&lock);
        } else if (ask.search) {
            ask.search = false;
            ask.rest = false;
            int count = ask.count;
            bool allowed = ask.online, again = ask.again;
            unsigned int mine = serial;
            memcpy(songs, ask.songs, sizeof(songs[0]) * (size_t)count);
            pthread_mutex_unlock(&lock);
            search(songs, count, mine, allowed, again, &connected);
            pthread_mutex_lock(&lock);
            /* The songs ahead are done, so the radio can go off until something new comes up. */
            if (!ask.search && !ask.scan && !ask.join && scanned != SCAN_BUSY)
                ask.rest = true;
        } else {
            ask.rest = false;
            pthread_mutex_unlock(&lock);
            wifi_down();
            connected = false;
            pthread_mutex_lock(&lock);
        }
    }
    pthread_mutex_unlock(&lock);
    wifi_down();
    return NULL;
}

bool lyrics_start(void (*changed)(void), const http_server *server)
{
    notify = changed;
    api = *server;
    quit = interrupt = false;
    retry_at = 0;
    memset(&ask, 0, sizeof(ask));
    scanned = SCAN_NONE;
    state = LYR_WAITING;
    if (!http_init())
        fprintf(stderr, "TLS could not start; online lyrics are off\n");
    running = pthread_create(&thread, NULL, run, NULL) == 0;
    return running;
}

void lyrics_stop(void)
{
    if (!running)
        return;
    pthread_mutex_lock(&lock);
    quit = interrupt = true;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
    pthread_join(thread, NULL);
    running = false;
    http_free();
    lrc_free(found);
    found = NULL;
}

unsigned int lyrics_request(const lyrics_song *songs, int count, bool allowed, bool again)
{
    pthread_mutex_lock(&lock);
    ask.count = count > MAX_SONGS ? MAX_SONGS : count;
    memcpy(ask.songs, songs, sizeof(*songs) * (size_t)ask.count);
    ask.online = allowed;
    ask.again = again;
    ask.search = true;
    interrupt = true;
    lrc_free(found);
    found = NULL;
    state = LYR_SEARCHING;
    unsigned int mine = ++serial;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
    return mine;
}

lyrics_state lyrics_get(lrc **out)
{
    pthread_mutex_lock(&lock);
    lyrics_state s = state;
    if (out) {
        *out = found;
        found = NULL;
    }
    pthread_mutex_unlock(&lock);
    return s;
}

void lyrics_scan(void)
{
    pthread_mutex_lock(&lock);
    ask.scan = true;
    ask.rest = false;
    scanned = SCAN_BUSY;
    interrupt = true;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
}

scan_state lyrics_scan_result(wifi_net *list, int max, int *count)
{
    pthread_mutex_lock(&lock);
    scan_state s = scanned;
    *count = net_count < max ? net_count : max;
    memcpy(list, nets, sizeof(*list) * (size_t)*count);
    pthread_mutex_unlock(&lock);
    return s;
}

bool lyrics_join(const char *hex, const char *password)
{
    if (password && !wifi_save(hex, password))
        return false;
    pthread_mutex_lock(&lock);
    ask.join = true;
    interrupt = true;
    scanned = SCAN_NONE;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
    return true;
}

void lyrics_rest(void)
{
    pthread_mutex_lock(&lock);
    ask.rest = true;
    ask.scan = false;
    interrupt = true;
    scanned = SCAN_NONE;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
}
