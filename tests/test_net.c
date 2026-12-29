/* Lyrics search against a local HTTPS server, with pretend Wi-Fi tools. argv: folder, port, ca.pem */
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "check.h"
#include "clock.h"
#include "guard.h"
#include "lyrics.h"
#include "store.h"
#include "fake_song.h"
#include "util.h"

static const char *root;
static char *at(const char *name) { static char p[4][500]; static int i; i = (i + 1) % 4; snprintf(p[i], 500, "%s/%s", root, name); return p[i]; }
static void put(const char *name, const char *text) { if (!write_file(at(name), text, strlen(text))) exit(2); }
static bool flag(const char *name) { return file_exists(at(name)); }
static lyrics_song make(const char *title, const char *artist, const char *album, int ms)
{
    lyrics_song s = {.duration_ms = ms};
    snprintf(s.path, sizeof(s.path), "%s/musik/%s.flac", root, title);
    snprintf(s.title, sizeof(s.title), "%s", title);
    snprintf(s.artist, sizeof(s.artist), "%s", artist);
    snprintf(s.album, sizeof(s.album), "%s", album);
    return s;
}
static lyrics_state wait_done(lrc **l, int ms)
{
    lyrics_state s = LYR_SEARCHING;
    for (uint64_t end = now_ms() + (uint64_t)ms; now_ms() < end; usleep(5000))
        if ((s = lyrics_get(NULL)) != LYR_SEARCHING && s != LYR_CONNECTING) break;
    return lyrics_get(l);
}
static lyrics_state ask1(lyrics_song s, bool online, bool again, int *lines)
{
    lrc *l = NULL;
    lyrics_request(&s, 1, online, again);
    lyrics_state r = wait_done(&l, 25000);
    *lines = l ? l->count : 0;
    lrc_free(l);
    return r;
}
/* The same, for what comes without times: how many lines of words there are, 0 when they have times. */
static lyrics_state ask_words(const char *title, bool online, bool again, int *lines, char first[40])
{
    lyrics_song s = make(title, "Band", "Album", 210000);
    lrc *l = NULL;
    lyrics_request(&s, 1, online, again);
    lyrics_state r = wait_done(&l, 25000);
    *lines = l && l->plain ? l->count : 0;
    if (first) snprintf(first, 40, "%s", l ? l->lines[0].text : "");
    lrc_free(l);
    return r;
}
static const char *note_of(const char *title, const char *kind)
{
    static char p[600];
    snprintf(p, sizeof(p), "data/lirik/%016llx.%s", (unsigned long long)hash_text(make(title, "", "", 0).path), kind);
    return p;
}
extern atomic_bool test_clock_lost;
static int rows(const char *name) { char *t = read_file(at(name), 1000000, NULL); int n = 0; for (char *p = t; p && *p; ++p) n += *p == '\n'; free(t); return n; }

static void names(void)
{
    const char *same[][2] = {{"Yellow", "yellow"}, {"D\xC3\xA9j\xC3\xA0 Vu", "deja vu"}, {"Song (feat. Someone)", "Song"}, {"Song - 2011 Remaster", "SONG"},
                             {"Song - Remastered 2009", "Song"}, {"Don\xE2\x80\x99t Stop", "Dont Stop"}, {"A & B", "A and B"}, {"\xE5\xA4\x9C\xE6\x9B\xB2", "\xE5\xA4\x9C\xE6\x9B\xB2"}, {"???", "???"}, {"Artist feat. X", "Artist"}, {"Ten 2 Five", "Ten2Five"}, {"Esokkan Masih Ada", "Esok Kan Masih Ada"}};
    const char *other[][2] = {{"Song", "Song (Live)"}, {"Song", "Song (Acoustic)"}, {"Song", "Song 2"}, {"", ""}, {"Song", ""}, {"\xE5\xA4\x9C", "\xE6\x9B\xB2"}, {"???", "!!!"}, {"Song - Live at X", "Song"}, {" ", " "}, {"Song", "Songs"}, {"Song 1", "Song 11"}};
    for (size_t i = 0; i < ARRAY_LEN(same); ++i) CHECK(lyrics_same(same[i][0], same[i][1]), "%s | %s", same[i][0], same[i][1]);
    for (size_t i = 0; i < ARRAY_LEN(other); ++i) CHECK(!lyrics_same(other[i][0], other[i][1]), "%s | %s", other[i][0], other[i][1]);
}
static void answers(void)
{
    int rest;
    size_t size;
    struct { const char *text; int status; const char *body; } t[] = {
        {"HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nabXX", 200, "ab"}, {"HTTP/1.1 200 OK\r\n\r\nabc", 200, "abc"},
        {"HTTP/1.1 200 OK\r\ntransfer-encoding: chunked\r\n\r\n3\r\nabc\r\n2;x=1\r\nde\r\n0\r\n\r\n", 200, "abcde"},
        {"HTTP/1.1 200 OK\r\nContent-Length: 9\r\n\r\nab", -1, 0}, {"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nFFFFFFFFFFFFFFFFFF\r\nab", -1, 0},
        {"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nab", -1, 0}, {"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n", -1, 0},
        {"HTTP/1.1 200 OK", -1, 0}, {"SSH-2.0\r\n\r\n", -1, 0}, {"HTTP/1.1 999 x\r\n\r\n", -1, 0}, {"\r\n\r\n", -1, 0}};
    for (size_t i = 0; i < ARRAY_LEN(t); ++i) {
        char *d = strdup(t[i].text), *b = NULL;
        CHECK(http_parse(d, strlen(d), &b, &size, &rest) == t[i].status && (!t[i].body || (!strcmp(b, t[i].body) && size == strlen(t[i].body))) && rest == 0, "%zu", i);
        free(d);
    }
    struct { const char *value; int seconds; } waits[] = {{"30", 30}, {" 5 ", 5}, {"0", 0}, {"-4", 0}, {"99999999999999999999", 86400}, {"Wed, 21 Oct 2015 07:28:00 GMT", 0}, {"", 0}, {"abc", 0}};
    for (size_t i = 0; i < ARRAY_LEN(waits); ++i) {
        char d[200], *b; snprintf(d, sizeof(d), "HTTP/1.1 429 Too Many Requests\r\nretry-after:%s\r\nContent-Length: 2\r\n\r\n{}", waits[i].value);
        CHECK(http_parse(d, strlen(d), &b, &size, &rest) == 429 && rest == waits[i].seconds && !strcmp(b, "{}"), "'%s' %d", waits[i].value, rest);
    }
    srand(5);
    for (int i = 0; i < 30000; ++i) {
        char *d = strdup(t[2].text), *b;
        size_t n = strlen(d);
        for (int k = 0; k < 3; ++k) { size_t p = 15 + (size_t)rand() % (n - 15); d[p] = (char)(rand() % 255 + 1); }
        d[(size_t)rand() % n] = d[0] ? d[1] : 'x';
        http_parse(d, strlen(d), &b, &size, &rest);
        free(d);
    }
    char e[20] = "q=";
    CHECK(http_encode(e, sizeof(e), "a b&\xC3") && !strcmp(e, "q=a%20b%26%C3"));
    CHECK(!http_encode(e, sizeof(e), "terlalu panjang"));
    char key[65]; /* IEEE 802.11i test vector */
    CHECK(http_wifi_key("password", (const unsigned char *)"IEEE", 4, key) && !strcmp(key, "f42c6fc52df0ebef9ebb4b90b38a5f902e83fe1b135a70e23aed762e9710a12e"));
}

/* ---- the words of many songs at once ---- */

static int many_from, odd = -1; /* odd: a song that lies where nothing can be put beside it, and so does the next one */
static http_server many_server, many_spare;
static void many(int i, lyrics_song *s) { char title[30]; snprintf(title, sizeof(title), "Massal %d", many_from + i); *s = make(title, "Band", "Album", 210000); if (i == odd) snprintf(s->path, sizeof(s->path), "%s/%0250d.flac", at("musik"), 7); if (odd >= 0 && i == odd + 1) snprintf(s->path, sizeof(s->path), "%s", at("musik/hilang/x.flac")); }
static void many_last_twice(int i, lyrics_song *s) { if (i == 10) *s = make("Ada", "X", "Y", 200000); else many(i == 11 ? 0 : i, s); }
static fetch_status wait_over(int ms)
{
    fetch_status s = lyrics_fetched();
    for (uint64_t end = now_ms() + (uint64_t)ms; now_ms() < end && (s = lyrics_fetched()).busy; usleep(5000)) {}
    return s;
}
static atomic_int heard; /* what was last told about */
static void hears(void) { heard = (int)lyrics_fetched().state; }
static fetch_status fetch(int from, int count) { many_from = from; CHECK(lyrics_fetch(count, many)); fetch_status s = wait_over(30000); usleep(60000); CHECK(heard == (int)s.state, "terdengar %d, sebenarnya %d", heard, (int)s.state); return s; }
static bool radio_off(void) { for (int i = 0; i < 400 && flag("radio"); ++i) usleep(5000); return !flag("radio"); }
#define TOLD(s) "keadaan %d, jumlah %d, ada %d, dicari %d dari %d, dapat %d, kosong %d", (int)(s).state, (s).count, (s).had, (s).done, (s).wanted, (s).found, (s).missing
static void test_many(void)
{
    int n; lrc *l = NULL; lyrics_song played = make("Baru", "Band", "Album", 210000); fetch_status s = lyrics_fetched(); CHECK(s.state == FETCH_OFF && !s.busy && !lyrics_fetch(0, many));
    /* What is there is left alone, what isn't is looked for once, over one connection, and then the radio is off. */
    CHECK(radio_off()); unlink(at("ups")); many_from = 0; CHECK(lyrics_fetch(12, many_last_twice)); s = lyrics_fetched(); CHECK(s.busy && s.count == 12); s = wait_over(30000);
    CHECK(s.state == FETCH_OVER && s.count == 12 && s.had == 2 && s.found == 8 && s.missing == 2 && s.done == s.wanted, TOLD(s)); CHECK(flag("musik/Massal 0.lrc") && flag("musik/Massal 8.lrc") && !flag("musik/Massal 4.lrc") && !flag("musik/Massal 6.lrc") && flag(note_of("Massal 6", "txt")));
    char *ups = read_file(at("ups"), 100, NULL); CHECK(ups && strlen(ups) == 1 && radio_off(), "%s", ups ? ups : "-"); free(ups);
    /* Once more: there is nothing to do, so the radio doesn't even go on. */
    int before = rows("utama.txt"); unlink(at("ups")); s = fetch(0, 10); CHECK(s.state == FETCH_OVER && s.had == 8 && s.missing == 2 && !s.found && !s.wanted && rows("utama.txt") == before && !flag("ups"), TOLD(s));
    /* The song that plays goes first, and what was begun is still finished. The page of the networks being closed ends nothing either. */
    put("pelan.txt", "0.25"); many_from = 20; CHECK(lyrics_fetch(10, many)); for (int i = 0; i < 2000 && lyrics_fetched().found < 2; ++i) usleep(5000); unlink(at("musik/Baru.lrc"));
    uint64_t t0 = now_ms(); lyrics_request(&played, 1, true, true); CHECK(wait_done(&l, 9000) == LYR_READY && l && now_ms() - t0 < 1500 && lyrics_fetched().busy, "%d ms", (int)(now_ms() - t0)); lrc_free(l), l = NULL; lyrics_rest();
    s = wait_over(30000); CHECK(s.state == FETCH_OVER && s.found == 8 && s.missing == 2, TOLD(s)); CHECK(radio_off());
    /* Somebody who skips from song to song keeps it waiting, no more. */
    many_from = 40; CHECK(lyrics_fetch(5, many)); for (int i = 0; i < 25; ++i) { lyrics_request(&played, 1, false, false); usleep(100000); } s = wait_over(30000); CHECK(s.state == FETCH_OVER && s.found == 4 && s.missing == 1, TOLD(s)); unlink(at("pelan.txt"));
    /* Called off: what came stays, and nothing more is asked for. */
    put("pelan.txt", "0.2"); many_from = 60; CHECK(lyrics_fetch(30, many)); for (int i = 0; i < 2000 && lyrics_fetched().found < 3; ++i) usleep(5000); lyrics_fetch_stop(); s = lyrics_fetched(); CHECK(s.state == FETCH_OFF && !s.busy); CHECK(radio_off()); before = rows("utama.txt"); usleep(600000); CHECK(rows("utama.txt") == before && flag("musik/Massal 60.lrc") && !flag("musik/Massal 88.lrc")); unlink(at("pelan.txt")); CHECK(!lyrics_fetch_again());
    /* No connection: it says so, and goes on from there when asked to. */
    put("salah", "1"); s = fetch(100, 6); CHECK(s.state == FETCH_WIFI_FAILED && !s.found && !s.busy, TOLD(s)); CHECK(radio_off()); unlink(at("salah")); CHECK(lyrics_fetch_again() && lyrics_fetched().busy); s = wait_over(30000); CHECK(s.state == FETCH_OVER && s.found == 5 && s.missing == 1, TOLD(s));
    /* A server in trouble isn't asked for all the others too, and nothing is written down as missing. */
    put("mogok.txt", "1"); before = rows("utama.txt"); s = fetch(120, 40); CHECK(s.state == FETCH_SERVER && !s.missing && rows("utama.txt") - before <= 6, TOLD(s)); CHECK(radio_off()); unlink(at("mogok.txt")); CHECK(ask1(make("Massal 120", "Band", "Album", 210000), false, false, &n) == LYR_WAITING); CHECK(lyrics_fetch_again()); s = wait_over(60000); CHECK(s.state == FETCH_OVER && s.found == 32 && s.missing == 8, TOLD(s));
    /* A card that takes nothing: it stops, and doesn't fill the Disc's own memory instead. */
    CHECK(chmod(at("musik"), 0555) == 0); s = fetch(315, 4); CHECK(s.state == FETCH_CARD && !s.found, TOLD(s)); CHECK(chmod(at("musik"), 0755) == 0 && !flag(note_of("Massal 315", "lrc"))); CHECK(lyrics_fetch_again()); s = wait_over(30000); CHECK(s.state == FETCH_OVER && s.found == 4, TOLD(s));
    /* A server that asks to be left alone for a moment is, and then it goes on by itself. When it is for long, somebody is told. */
    put("sibuk.txt", "2"); t0 = now_ms(); s = fetch(200, 4); CHECK(s.state == FETCH_OVER && s.found == 4 && now_ms() - t0 > 1900, TOLD(s)); put("sibuk.txt", "900"); t0 = now_ms(); s = fetch(210, 4); CHECK(s.state == FETCH_SERVER && now_ms() - t0 < 6000, TOLD(s));
}

static void test_many_trouble(void)
{
    int before; char *ups; uint64_t t0; fetch_status s;
    /* One song that never gets an answer doesn't stand in the way of the others, and is asked for once more at the end. */
    put("macet.txt", "Massal 502"); before = rows("utama.txt"); s = fetch(500, 12); CHECK(s.state == FETCH_SERVER && s.found + s.missing == 11 && flag("musik/Massal 511.lrc"), TOLD(s)); CHECK(radio_off()); before = rows("utama.txt"); CHECK(lyrics_fetch_again()); s = wait_over(30000); CHECK(s.state == FETCH_SERVER && s.found + s.missing == 11 && rows("utama.txt") - before <= 3, TOLD(s)); unlink(at("macet.txt")); CHECK(lyrics_fetch_again()); s = wait_over(30000); CHECK(s.state == FETCH_OVER && s.found + s.missing == 12, TOLD(s));
    /* No answers may mean a connection that is only there by name: once it is made anew. */
    CHECK(radio_off()); unlink(at("ups")); put("mogok.txt", "1"); s = fetch(520, 9); CHECK(s.state == FETCH_SERVER); ups = read_file(at("ups"), 100, NULL); CHECK(ups && strlen(ups) == 2, "%s", ups ? ups : "-"); free(ups); unlink(at("mogok.txt"));
    /* With the second source: the first one that asks for a moment gets it, and one that asks for long doesn't end what the other can do. */
    lyrics_use_spare(true); put("lengkap.txt", "1"); put("sibuk.txt", "2"); t0 = now_ms(); s = fetch(540, 8); CHECK(s.state == FETCH_OVER && s.found == 8 && now_ms() - t0 > 1900, TOLD(s)); put("sibuk.txt", "900"); s = fetch(560, 8); CHECK(s.state == FETCH_OVER && s.found == 8, TOLD(s)); unlink(at("lengkap.txt")); before = rows("cadangan.txt"); s = fetch(580, 20); CHECK(s.state == FETCH_SERVER && !s.found && rows("cadangan.txt") - before <= 6, TOLD(s)); lyrics_use_spare(false); lyrics_stop(); lyrics_start(hears, &many_server, &many_spare);
    /* A name that is too long for a second one beside it, and a folder that is gone: that isn't the card's fault, and the others get theirs. */
    s = fetch(600, 7); CHECK(s.state == FETCH_OVER, TOLD(s)); odd = 2; many_from = 620; CHECK(lyrics_fetch(8, many)); s = wait_over(30000); CHECK(s.state == FETCH_OVER && s.done == 8 && flag("musik/Massal 625.lrc") && flag("musik/Massal 620.lrc"), TOLD(s)); odd = -1;
}

int main(int argc, char **argv)
{
    if (argc < 4) return 2;
    root = argv[1];
    char *ca = read_file(argv[3], 100000, NULL);
    http_server server = {"localhost", argv[2], "/api", ca}, spare = {"localhost", argv[2], "/cadangan/api", ca};
    if (!true || !ca) return 2;
    store_init(at("data")); mkdir(at("app"), 0755); static char trace_data[600], trace_app[600]; snprintf(trace_data, 600, "%s", at("data")); snprintf(trace_app, 600, "%s", at("app")); CHECK(!guard_start(trace_data, trace_app));
    wifi_init("src/wifi.sh", at("disc.conf"));
    if (argc > 4) { /* only the words of many songs */
        wifi_init(at("wifi.sh"), ""); CHECK(wifi_save("52756d6168", "rahasia123")); many_server = server; many_spare = spare; lyrics_start(hears, &server, &spare); put("musik/Ada.lrc", "[00:01.00]samping\n[00:02.00]b"); if (!strcmp(argv[4], "banyak2")) { test_many_trouble(); lyrics_stop(); guard_stop(); free(ca); return CHECK_DONE("lirik banyak lagu, yang gagal"); } test_many();
        many_from = 400; CHECK(lyrics_fetch(50, many)); usleep(300000); uint64_t t0 = now_ms(); lyrics_stop(); CHECK(now_ms() - t0 < 2000 && !flag("radio")); lyrics_start(NULL, &server, &spare); CHECK(lyrics_fetched().state == FETCH_OFF && !lyrics_fetch_again()); lyrics_stop();
        guard_stop(); char *trace = read_file(at("app/jejak.txt"), 1 << 18, NULL); CHECK(trace && strstr(trace, "lyrics: all done, ") && !strstr(trace, "Massal") && !strstr(trace, "Band")); free(trace); free(ca); return CHECK_DONE("lirik banyak lagu");
    }
    names();
    lyrics_start(NULL, &server, &spare);
    answers();
    int n;
    char w[40];
    lrc *l = NULL;

    /* Without the Wi-Fi: every local source, in order, and never the radio. */
    lyrics_song a = make("Ada", "X", "Y", 200000);
    if (!fake_song(at("musik/Ada.flac"), "FAKE\nms=200000\nlyrics=[00:01.00]tanam|[00:02.00]b|[00:03.00]c\n")) exit(2);
    CHECK(ask1(a, false, false, &n) == LYR_READY && n == 3);
    put("musik/Ada.lrc", "[00:01.00]samping\n[00:02.00]b");
    CHECK(ask1(a, false, false, &n) == LYR_READY && n == 2);
    put("musik/pilihan.lrc", "[00:01.00]pilihan");
    put("musik/bukan.lrc", "beli kabel");
    CHECK(!lyrics_choose(a.path, at("musik/bukan.lrc")) && !lyrics_choose(a.path, "/tidak/ada"));
    CHECK((l = lyrics_choose(a.path, at("musik/pilihan.lrc"))) && l->count == 1);
    lrc_free(l);
    CHECK(ask1(a, false, false, &n) == LYR_READY && n == 1);
    unlink(at("musik/pilihan.lrc")); /* a chosen file that is gone falls back */
    CHECK(ask1(a, true, false, &n) == LYR_READY && n == 2 && !flag("radio"));
    /* Words without times: those in the song or beside it come at once, but anything with times is better. */
    if (!fake_song(at("musik/Dalam.flac"), "FAKE\nms=210000\nlyrics=kata dalam|dua|tiga\n")) exit(2);
    CHECK(ask_words("Dalam", false, false, &n, w) == LYR_WAITING && n == 3 && !strcmp(w, "kata dalam"), "%d %s", n, w);
    CHECK(ask_words("Dalam", true, false, &n, w) == LYR_OFFLINE && n == 3 && !flag("radio"));
    put("musik/Dalam.lrc", "kata samping\ndua\ntiga\nempat"); CHECK(ask_words("Dalam", false, false, &n, w) == LYR_WAITING && n == 4 && !strcmp(w, "kata samping"));
    if (!fake_song(at("musik/Dalam.flac"), "FAKE\nms=210000\nlyrics=[00:01.00]berwaktu|[00:02.00]b\n")) exit(2);
    CHECK(ask_words("Dalam", false, false, &n, w) == LYR_READY && n == 0 && !strcmp(w, "berwaktu")); unlink(at("musik/Dalam.lrc"));
    lyrics_song b = make("Baru", "Band", "Album", 210000);
    CHECK(ask1(b, false, false, &n) == LYR_WAITING);
    CHECK(ask1(b, true, false, &n) == LYR_OFFLINE && !flag("radio"));

    /* Networks. */
    lyrics_scan();
    wifi_net nets[8]; int count = 0;
    for (int i = 0; i < 2000 && lyrics_scan_result(nets, 8, &count) == SCAN_BUSY; ++i) usleep(5000);
    CHECK(lyrics_scan_result(nets, 8, &count) == SCAN_DONE && count == 4, "%d", count);
    CHECK(!strcmp(nets[0].name, "Rumah") && nets[0].signal == -40 && !nets[0].open && nets[0].usable);
    CHECK(!strcmp(nets[1].name, "Caf\xC3\xA9") && nets[1].open && !nets[3].usable);
    CHECK(!lyrics_join(nets[0].hex, "pendek") && !lyrics_join("", "12345678"));
    put("salah", "1"); /* the pretend router refuses */
    CHECK(lyrics_join(nets[0].hex, "rahasia123"));
    CHECK(ask1(b, true, true, &n) == LYR_WIFI_FAILED && !flag("radio"));
    CHECK(ask1(b, true, false, &n) == LYR_OFFLINE); /* rests before trying by itself again */
    unlink(at("salah"));
    char *conf = read_file(at("data/wifi.conf"), 9999, NULL);
    struct stat st;
    CHECK(conf && !strstr(conf, "rahasia123") && strstr(conf, "psk=") && stat(at("data/wifi.conf"), &st) == 0 && (st.st_mode & 077) == 0);
    free(conf);

    /* Online. */
    CHECK(ask1(b, true, true, &n) == LYR_READY && n == 2 && flag("musik/Baru.lrc"));
    usleep(700000);
    CHECK(!flag("radio")); /* off again as soon as the answer is in */
    lyrics_song batch[4] = {make("Cari", "Band", "Album", 210000), make("Lanjut", "Band", "Album", 210000), make("Ragu", "Band", "Album", 210000), make("Potong", "Band", "Album", 210000)};
    unlink(at("ups"));
    lyrics_request(batch, 4, true, false);
    CHECK(wait_done(&l, 15000) == LYR_READY && l && l->count == 3 && !strcmp(l->lines[0].text, "tepat"));
    lrc_free(l), l = NULL;
    for (int i = 0; i < 1500 && !flag("musik/Potong.lrc"); ++i) usleep(5000);
    CHECK(flag("musik/Lanjut.lrc") && flag("musik/Potong.lrc") && !flag("musik/Ragu.lrc"));
    char *ups = read_file(at("ups"), 100, NULL);
    CHECK(ups && strlen(ups) == 1, "%s", ups ? ups : "-"); /* four songs, one connection */
    free(ups);
    CHECK(ask1(make("Ragu", "Band", "Album", 210000), true, false, &n) == LYR_NOT_FOUND);
    CHECK(ask1(make("Polos", "Band", "Album", 210000), true, false, &n) == LYR_NOT_FOUND);
    CHECK(ask1(make("Baru2", "", "", 210000), true, false, &n) == LYR_NOT_FOUND);
    CHECK(ask1(make("Band - Baru", "", "", 210000), true, false, &n) == LYR_READY && n == 2);
    CHECK(ask1(make("Tanpa Lama", "Band", "Album", 0), true, false, &n) == LYR_NOT_FOUND);
    const char *trouble[] = {"Rusak", "Lima", "Putus", "Kosong", "Aneh"};
    for (size_t i = 0; i < ARRAY_LEN(trouble); ++i)
        CHECK(ask1(make(trouble[i], "Band", "Album", 210000), true, false, &n) == LYR_SERVER, "%s", trouble[i]);
    put("musik/Punya.lrc", "catatan pribadi"); /* an existing file is never overwritten */
    CHECK(ask1(make("Punya", "Band", "Album", 210000), true, false, &n) == LYR_READY && n == 2);
    char *own = read_file(at("musik/Punya.lrc"), 100, NULL);
    CHECK(own && !strcmp(own, "catatan pribadi"));
    free(own);

    /* Words without times from the internet, when there is nothing better. They are kept out of the music folder. */
    CHECK(ask_words("Kata", true, false, &n, w) == LYR_READY && n == 6 && !strcmp(w, "[Chorus]"), "%d %s", n, w);
    CHECK(!flag("musik/Kata.lrc") && flag(note_of("Kata", "txt")) && flag(note_of("Kata", "kosong")));
    CHECK(ask_words("Kata", false, false, &n, w) == LYR_READY && n == 6);
    CHECK(ask_words("Versi Lain", true, false, &n, w) == LYR_READY && n == 3 && !strcmp(w, "versi yang")); char *near_one = read_file(at(note_of("Versi Lain", "txt")), 500, NULL); CHECK(near_one && strstr(near_one, "paling")); free(near_one);
    CHECK(ask_words("Terlalu Lain", true, false, &n, w) == LYR_NOT_FOUND && n == 0 && !*w && !flag(note_of("Terlalu Lain", "txt")));
    CHECK(ask_words("Sunyi", true, false, &n, w) == LYR_INSTRUMENTAL && n == 0 && !*w); CHECK(ask_words("Sunyi", false, false, &n, w) == LYR_INSTRUMENTAL && !*w);
    CHECK(ask_words("Hampir Sunyi", true, false, &n, w) == LYR_READY && n == 6);
    CHECK(ask_words("Nol", true, false, &n, w) == LYR_READY && n == 6 && !flag("musik/Nol.lrc"));
    CHECK(ask1(make("Dua3 Empat", "Band", "Album", 210000), true, false, &n) == LYR_READY && n == 2);
    /* A song of more than an hour, times without words, and answers that are far too big. */
    CHECK(ask1(make("Sangat Panjang", "Band", "Album", 5000000), true, false, &n) == LYR_READY && n == 2); CHECK(ask1(make("Panjang Tanpa Lirik", "Band", "Album", 5000000), true, false, &n) == LYR_NOT_FOUND);
    CHECK(ask_words("Hampa", true, false, &n, w) == LYR_READY && n == 6 && !flag("musik/Hampa.lrc")); CHECK(ask1(make("Banyak", "Band", "Album", 210000), true, false, &n) == LYR_SERVER);
    CHECK(ask1(make("Raksasa", "Band", "Album", 210000), true, false, &n) == LYR_NOT_FOUND && !flag("musik/Raksasa.lrc") && !flag(note_of("Raksasa", "txt")));
    /* Without a clock the days can't be counted. Then it is how often the song begins that decides when to look again. */
    test_clock_lost = true; CHECK(ask1(make("Hilang", "Band", "Album", 210000), true, false, &n) == LYR_NOT_FOUND); for (int i = 0; i < 10; ++i) CHECK(ask1(make("Hilang", "Band", "Album", 210000), false, false, &n) == LYR_NOT_FOUND, "%d", i);
    CHECK(ask1(make("Hilang", "Band", "Album", 210000), false, false, &n) == LYR_WAITING); test_clock_lost = false;
    /* The words in the song stay when the internet has only words too. */
    if (!fake_song(at("musik/Kata.flac"), "FAKE\nms=210000\nlyrics=milik sendiri|dua|tiga\n")) exit(2); unlink(at(note_of("Kata", "kosong"))); unlink(at(note_of("Kata", "txt")));
    CHECK(ask_words("Kata", true, false, &n, w) == LYR_NOT_FOUND && n == 3 && !strcmp(w, "milik sendiri") && !flag(note_of("Kata", "txt")));
    CHECK(ask_words("Kata", false, false, &n, w) == LYR_READY && n == 3); /* not looked for again so soon */
    /* A file chosen by hand is the last word, with times or without, until better ones are asked for. */
    put("musik/pilihanku.lrc", "satu\ndua\ntiga\nempat"); CHECK((l = lyrics_choose(make("Lanjut", "", "", 0).path, at("musik/pilihanku.lrc"))) && l->plain && l->count == 4); lrc_free(l), l = NULL;
    int before = rows("utama.txt"); CHECK(ask_words("Lanjut", true, false, &n, w) == LYR_READY && n == 4 && rows("utama.txt") == before);
    CHECK(ask1(make("Lanjut", "Band", "Album", 210000), true, true, &n) == LYR_READY && n == 2 && rows("utama.txt") > before); CHECK(ask1(make("Lanjut", "Band", "Album", 210000), false, false, &n) == LYR_READY && n == 2);
    /* A note from before 1.4.0 doesn't tell who was asked: look once more. */
    put(note_of("Baru3", "kosong"), ""); CHECK(ask1(make("Baru3", "Band", "Album", 210000), false, false, &n) == LYR_WAITING);
    /* A server that wants to be left alone is left alone, also when the listener insists. */
    put("tunggu.txt", "2"); CHECK(ask1(make("Sibuk", "Band", "Album", 210000), true, false, &n) == LYR_SERVER); before = rows("utama.txt"); uint64_t t0 = now_ms();
    unlink(at("musik/Lanjut.lrc")); unlink(at(note_of("Lanjut", "lrc"))); CHECK(ask1(make("Lanjut", "Band", "Album", 210000), true, true, &n) == LYR_SERVER && rows("utama.txt") == before && now_ms() - t0 < 1900, "%d", (int)(now_ms() - t0));
    unlink(at("ups")); CHECK(ask1(make("Baru4", "Band", "Album", 210000), true, false, &n) == LYR_SERVER && !flag("ups")); /* nor does the radio go on for it */
    while (now_ms() - t0 < 2300) usleep(20000);
    CHECK(ask1(make("Lanjut", "Band", "Album", 210000), true, false, &n) == LYR_READY && n == 2);

    /* The second source: nothing goes there until it is allowed. */
    CHECK(ask1(make("Hanya Cadangan", "Band", "Album", 210000), true, false, &n) == LYR_NOT_FOUND && !flag("cadangan.txt"));
    CHECK(ask1(make("Hanya Cadangan", "Band", "Album", 210000), false, false, &n) == LYR_NOT_FOUND);
    lyrics_use_spare(true);
    CHECK(ask1(make("Hanya Cadangan", "Band", "Album", 210000), false, false, &n) == LYR_WAITING); /* now it is worth looking again */
    CHECK(ask1(make("Hanya Cadangan", "Band", "Album", 210000), true, false, &n) == LYR_READY && n == 3 && flag("musik/Hanya Cadangan.lrc"));
    char *asked = read_file(at("cadangan.txt"), 1000, NULL); CHECK(asked && !strcmp(asked, "/cadangan/api/get Band|Hanya Cadangan|Album|210\n"), "%s", asked ? asked : "-"); free(asked);
    unlink(at("musik/Lanjut.lrc")); before = rows("cadangan.txt"); CHECK(ask1(make("Lanjut", "Band", "Album", 210000), true, false, &n) == LYR_READY && rows("cadangan.txt") == before); /* the first one had it */
    unlink(at(note_of("Sunyi", "kosong"))); CHECK(ask_words("Sunyi", true, false, &n, w) == LYR_INSTRUMENTAL && rows("cadangan.txt") == before);
    /* Each source is remembered by itself: what the first one doesn't have, it isn't asked for again. Who insists gets a whole new search. */
    lyrics_use_spare(false); before = rows("utama.txt"); CHECK(ask1(make("Berdua", "Band", "Album", 210000), true, false, &n) == LYR_NOT_FOUND && rows("utama.txt") == before + 2);
    lyrics_use_spare(true); int second = rows("cadangan.txt"); CHECK(ask1(make("Berdua", "Band", "Album", 210000), true, false, &n) == LYR_NOT_FOUND && rows("utama.txt") == before + 2 && rows("cadangan.txt") == second + 1);
    CHECK(ask1(make("Berdua", "Band", "Album", 210000), false, false, &n) == LYR_NOT_FOUND); CHECK(ask1(make("Berdua", "Band", "Album", 210000), true, true, &n) == LYR_NOT_FOUND && rows("utama.txt") == before + 4 && rows("cadangan.txt") == second + 2);
    CHECK(ask_words("Kepanjangan", true, false, &n, w) == LYR_READY && n == 6 && !flag("musik/Kepanjangan.lrc")); /* times past the end: of another version, only the words are good */
    CHECK(ask_words("Salah Lagu", true, false, &n, w) == LYR_NOT_FOUND && !*w); CHECK(ask_words("Salah Lagu", false, false, &n, w) == LYR_NOT_FOUND);
    CHECK(ask1(make("Lima", "Band", "Album", 210000), true, false, &n) == LYR_READY && n == 2); CHECK(ask1(make("Rusak", "Band", "Album", 210000), true, false, &n) == LYR_READY && n == 2); /* the first one is in trouble */
    CHECK(ask1(make("Aneh", "Band", "Album", 210000), true, false, &n) == LYR_SERVER); CHECK(ask1(make("Aneh", "Band", "Album", 210000), false, false, &n) == LYR_WAITING);
    CHECK(ask1(make("Tanpa Nama", "", "Album", 210000), true, false, &n) == LYR_NOT_FOUND); CHECK(ask1(make("Tanpa Nama", "", "Album", 210000), false, false, &n) == LYR_NOT_FOUND); /* no reason to turn the radio on each time */
    CHECK(ask1(make("Ditolak", "Band", "Album", 210000), true, false, &n) == LYR_NOT_FOUND); CHECK(ask1(make("Ditolak", "Band", "Album", 210000), false, false, &n) == LYR_WAITING); /* it hasn't answered yet */
    before = rows("utama.txt"); unlink(at("ups")); CHECK(ask1(make("Ditolak", "Band", "Album", 210000), true, false, &n) == LYR_NOT_FOUND && rows("utama.txt") == before && !flag("ups")); /* there is nobody left to ask now */
    unlink(at("musik/Hanya Cadangan.lrc")); before = rows("cadangan.txt"); CHECK(ask1(make("Hanya Cadangan", "Band", "Album", 210000), true, false, &n) == LYR_NOT_FOUND && rows("cadangan.txt") == before); /* left alone for an hour */
    lyrics_use_spare(false); before = rows("cadangan.txt"); CHECK(ask1(make("Ditolak", "Band", "Album", 210000), true, true, &n) == LYR_NOT_FOUND && rows("cadangan.txt") == before);

    /* Words that are there already are shown while better ones are still looked for. */
    put("jawab.txt", "polos"); put("pelan.txt", "0.7"); lyrics_song early = make("Ragu", "Band", "Album", 210000); t0 = now_ms(); lyrics_request(&early, 1, true, true);
    for (l = NULL; !l && now_ms() - t0 < 8000; usleep(5000)) lyrics_get(&l);
    CHECK(l && l->plain && l->count > 10 && lyrics_get(NULL) == LYR_SEARCHING, "%d", (int)lyrics_get(NULL)); lrc_free(l), l = NULL;
    CHECK(wait_done(&l, 8000) == LYR_READY && l && l->plain); lrc_free(l), l = NULL; unlink(at("jawab.txt")); unlink(at("pelan.txt"));

    /* Looking for networks ends a search. That is then still to be done, and doesn't go on "searching" for ever. */
    lyrics_song slow = make("Lambat", "Band", "Album", 210000);
    lyrics_request(&slow, 1, true, false); usleep(1500000); CHECK(lyrics_get(NULL) == LYR_SEARCHING); lyrics_scan();
    for (t0 = now_ms(); lyrics_get(NULL) != LYR_WAITING && now_ms() - t0 < 2000; usleep(5000)) {}
    CHECK(lyrics_get(NULL) == LYR_WAITING, "%d", (int)lyrics_get(NULL)); lyrics_rest();

    /* A no that comes before a search has begun holds for that one too. */
    before = rows("utama.txt"); for (int i = 0; i < 12; ++i) { char name[20]; snprintf(name, 20, "Batal %d", i); lyrics_song no = make(name, "Band", "Album", 210000); lyrics_request(&no, 1, true, false); lyrics_rest(); usleep(i % 3 ? 1000 : 60000); }
    usleep(1500000); CHECK(rows("utama.txt") == before && !flag("radio") && lyrics_get(NULL) == LYR_WAITING, "%d permintaan, %d", rows("utama.txt") - before, (int)lyrics_get(NULL));

    /* A slow answer for an old song never lands on a new one, and quitting is quick. */
    lyrics_request(&slow, 1, true, false);
    usleep(2500000);
    t0 = now_ms();
    CHECK(ask1(b, true, false, &n) == LYR_READY && n == 2 && now_ms() - t0 < 1500, "%d ms", (int)(now_ms() - t0));
    lyrics_request(&slow, 1, true, false);
    usleep(2500000);
    t0 = now_ms();
    lyrics_stop();
    CHECK(now_ms() - t0 < 3000 && !flag("radio"), "%d ms", (int)(now_ms() - t0));

    /* An unknown certificate or the wrong name gets nothing. */
    http_server stranger = {"localhost", argv[2], "/api", NULL}, wrong = {"127.0.0.1", argv[2], "/api", ca};
    int rest;
    atomic_bool stop = false;
    char *body;
    http_init();
    CHECK(http_get(&stranger, "/get", &body, &rest, &stop) == -1 && !body);
    CHECK(http_get(&wrong, "/get", &body, &rest, &stop) == -1 && !body);
    http_server dead = {"localhost", "1", "", ca};
    CHECK(http_get(&dead, "/", &body, &rest, &stop) == -1);
    /* What time it is, from who has proved who it is and from nobody else. */
    test_clock_lost = true; clock_start(at("data/jam")); put("jam.txt", "Thu, 01 Jan 2032 10:00:00 GMT"); CHECK(http_get(&stranger, "/get", &body, &rest, &stop) == -1 && http_get(&wrong, "/get", &body, &rest, &stop) == -1 && clock_now() == 0);
    CHECK(http_get(&server, "/get?track_name=Tidak&duration=9", &body, &rest, &stop) == 404 && clock_now() - 1956564000 >= 0 && clock_now() - 1956564000 <= 1, "%lld", (long long)clock_now()); free(body);
    put("jam.txt", "entah"); CHECK(http_get(&server, "/get?track_name=Baru&duration=210", &body, &rest, &stop) == 200 && clock_now() - 1956564000 >= 0 && clock_now() - 1956564000 <= 3); free(body); unlink(at("jam.txt"));
    CHECK(http_get(&server, "/get?track_name=Baru&duration=210", &body, &rest, &stop) == 200 && llabs((long long)time(NULL) - (long long)clock_now()) <= 1); free(body); test_clock_lost = false;
    http_free();
    put("wifi.txt", "\xEF\xBB\xBFKantor 5G\r\nsandi rahasia\r\n");
    CHECK(wifi_import(at("wifi.txt")) && !wifi_import("/tidak/ada"));
    put("wifi.txt", "Kantor\r\n123\r\n");
    CHECK(!wifi_import(at("wifi.txt")));
    put("data/wifi-semua.conf", "sisa versi lama"); wifi_init("src/wifi.sh", at("disc.conf")); CHECK(!flag("data/wifi-semua.conf"));
    for (int i = 0; i < 20; ++i) { char h[5]; sprintf(h, "%04x", 0x4100 + i); CHECK(wifi_save(h, "12345678")); }
    CHECK(wifi_has_saved());
    put("data/wifi.conf", "network={\n\tssid=zz\n\tssid=abc\n");
    CHECK(!wifi_has_saved());
    /* Networks that the Disc knows already. */
    unlink(at("data/wifi.conf")); store_init(at("data"));
    CHECK(!wifi_has_saved() && wifi_from_disc() == 0);
    put("disc.conf", "ctrl_interface=/var/run/x\nupdate_config=1\ncountry=ID\n\nnetwork={\n\tssid=\"Rumah\"\n\tpsk=\"sandi } rumah\"\n\tdisabled=1\n}\nnetwork={\n\tssid=436166c3a9\n\tkey_mgmt=NONE\n}\nnetwork={\n\tssid=P\"A\\\\B\"\n\tpsk=\"terpotong");
    CHECK(wifi_from_disc() == 3 && wifi_has_saved(), "%d", wifi_from_disc());
    CHECK(wifi_save("4b616e746f72", "12345678"));
    unlink(at("salah")); unlink(at("dipakai.conf"));
    CHECK(wifi_up(&stop) == WIFI_OK);
    char *all = read_file(at("dipakai.conf"), 9999, NULL), *entry = all;
    int entries = 0, ends = 0;
    while (entry && (entry = strstr(entry, "network={"))) ++entries, ++entry;
    for (char *row = all; row && (row = strstr(row, "\n}")); ++row) ++ends;
    CHECK(all && entries == 4 && ends == 4 && strstr(all, "sandi } rumah") && strstr(all, "country=ID") && !strstr(all, "disabled") && !strstr(all, "/var/run/x") && strstr(all, "4b616e746f72"), "%d %d\n%s", entries, ends, all ? all : "-");
    free(all);
    /* The passwords are not left behind: not in the lasting memory, and in /tmp only while they are needed. */
    CHECK(!flag("data/wifi-semua.conf")); char ram[60]; snprintf(ram, 60, "/tmp/rimakata-wifi/semua-%d.conf", (int)getpid()); CHECK(access(ram, F_OK) != 0);
    char *from = read_file(at("dari"), 200, NULL); CHECK(from && !strncmp(from, ram, strlen(ram)), "%s", from ? from : "-"); free(from);
    struct stat box; CHECK(stat("/tmp/rimakata-wifi", &box) == 0 && (box.st_mode & 0777) == 0700, "%o", box.st_mode & 0777);
    static wifi_net seen[8]; int found = wifi_scan(seen, 8, &stop);
    CHECK(found == 4 && seen[0].saved && seen[0].disc && !strcmp(seen[0].name, "Rumah"), "%d", found);
    for (int i = 0; i < found; ++i) CHECK(seen[i].disc == (strcmp(seen[i].name, "Kantor") != 0), "%s", seen[i].name);
    wifi_down(); CHECK(!flag("radio"));
    /* Why it doesn't work: nothing let it in, or that gave it no address. A scan that nobody waits for any more is no failure. */
    put("salah", "1"); CHECK(wifi_up(&stop) == WIFI_FAILED); unlink(at("salah")); wifi_down(); put("tanpa-alamat", "1"); CHECK(wifi_up(&stop) == WIFI_FAILED); unlink(at("tanpa-alamat")); wifi_down();
    stop = true; CHECK(wifi_scan(seen, 8, &stop) < 0); stop = false; wifi_down();
    /* The Disc's networks can be left out. */
    wifi_use_disc(false); CHECK(wifi_from_disc() == 0 && wifi_has_saved()); unlink(at("dipakai.conf")); CHECK(wifi_up(&stop) == WIFI_OK); wifi_down();
    all = read_file(at("dipakai.conf"), 9999, NULL); CHECK(all && !strstr(all, "sandi } rumah") && strstr(all, "4b616e746f72")); free(all); wifi_use_disc(true); CHECK(wifi_from_disc() == 3);
    char *kept = read_file(at("disc.conf"), 9999, NULL); CHECK(kept && strstr(kept, "disabled=1") && !strstr(kept, "4b616e")); free(kept); /* only read */
    srand(4); for (int i = 0; i < 300; ++i) { char junk[200]; for (int k = 0; k < 199; ++k) junk[k] = "ssid=\"\\xP{}\n\tnetwork"[rand() % 21]; junk[199] = 0; put("disc.conf", junk); wifi_from_disc(); }
    free(ca);
    /* The trace tells how long it all took and what came of it, but no name of a network or a song. */
    guard_stop(); char *trace = read_file(at("app/jejak.txt"), 1 << 18, NULL); CHECK(trace != NULL); if (!trace) return 1;
    static const char *const told[] = {"wifi: 4 networks in ", "wifi: on in ", "wifi: no connection after ", "ms, 8 networks near, SCANNING", "ms, joined but no address", "wifi: looking called off after ", "wifi: off", "lyrics: found after ", "lyrics: not there, after ", "lyrics: no answer, after ", "lyrics: instrumental, after "}, *const never[] = {"wifi: no list", "Rumah", "Kantor", "Caf", "Band", "Baru", "Lanjut", "rahasia", "tepat", "localhost"};
    for (size_t i = 0; i < ARRAY_LEN(told); ++i) CHECK(strstr(trace, told[i]), "tidak ada: %s", told[i]); for (size_t i = 0; i < ARRAY_LEN(never); ++i) CHECK(!strstr(trace, never[i]), "ada: %s", never[i]);
    free(trace); return CHECK_DONE("lirik dan jaringan");
}
