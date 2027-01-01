/* Lyrics search against a local HTTPS server, with pretend Wi-Fi tools. argv: folder, port, ca.pem */
#include <signal.h>
#include <sys/wait.h>
#include <mbedtls/x509_crt.h>
#include <pthread.h>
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
#include "translate.h"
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

/* ---- translations ---- */

static http_server translator;
extern atomic_int test_settle_ms;
extern atomic_bool test_clock_lost;
/* A line each, two seconds apart. */
static lrc *sung(const char *rows)
{
    static char s[60000]; int n = 0, at = 1; char *copy = text_dup(rows);
    for (char *p = strtok(copy, "|"); p; p = strtok(NULL, "|"), at += 2) n += snprintf(s + n, sizeof(s) - (size_t)n, "[%02d:%02d.00]%s\n", at / 60, at % 60, p);
    free(copy); lrc *l = lrc_parse(s, (size_t)n); if (!l) exit(2); return l;
}
/* How the fetching for the words on the page ended, or how it stands with them when there was none. */
static translate_state wait_translated(int ms) { for (uint64_t end = now_ms() + (uint64_t)ms; now_ms() < end && translate_get() == TRANSLATE_BUSY; usleep(5000)) {} translate_state s = translate_get(), told = s == TRANSLATE_BUSY ? s : translate_ended(); return told ? told : s; }
static translate_state translated(lrc *l, language to) { translate_song(l, to); translate_fetch(); translate_state s = wait_translated(20000); translate_give(l); return s; }
static bool means(const lrc *l, int i, const char *text) { const char *a = l->lines[i].also; return text ? a && !strcmp(a, text) : !a; }
#define MEANS(l, i, text) CHECK(means(l, i, text), "baris %d: %s", i, (l)->lines[i].also ? (l)->lines[i].also : "-")
static void afresh(const http_server *server, const http_server *second) { lyrics_stop(); translate_stop(); lyrics_start(NULL, server, second); translate_start(&translator, NULL); }
static char *sent(void) { return read_file(at("kirim.txt"), 1 << 20, NULL); }
/* How often the Wi-Fi was switched on. */
static bool near(int a, int b, int by) { return abs(a - b) <= by; }
static int ups(void) { char *s = read_file(at("ups"), 1000, NULL); int n = s ? (int)strlen(s) : 0; free(s); return n; }
/* Until so many more were asked for. */
static bool asks(int all, int ms) { for (uint64_t end = now_ms() + (uint64_t)ms; now_ms() < end; usleep(5000)) if (rows("kirim.txt") >= all) return true; return false; }
/* However often somebody taps for it, there is nothing to be had, and nobody looks for it. */
static void in_vain(int before) { int on = ups(); for (int i = 0; i < 10; ++i) { CHECK(!translate_fetch()); usleep(20000); } CHECK(translate_get() == TRANSLATE_USED_UP && rows("kirim.txt") == before && ups() == on, "%d, %d lalu %d, Wi-Fi %d kali", (int)translate_get(), before, rows("kirim.txt"), ups() - on); }
/* The time between the latest requests, as the server saw them. */
static void between(long long *gap, int count) { char *s = read_file(at("kapan.txt"), 1 << 20, NULL); int k = rows("kapan.txt") - count - 1; long long last = -1; for (char *p = s, *end; p && *p; p = end + (*end == '\n'), --k) { long long t = strtoll(p, &end, 10); if (end == p) break; if (k < 0) *gap++ = t - last; last = t; } free(s); }
static void day_says(int letters, int days_ago) { char s[60]; lyrics_stop(); /* or the last answer would still be counted into it */ snprintf(s, sizeof(s), "%lld %d\n", (long long)(time(NULL) / 86400 - days_ago + 1) * 86400, letters); put("data/jatah", s); }
/* What is kept of the share: until when it holds, as seconds from now. */
static long long share_holds(void) { char *s = read_file(at("data/jatah"), 100, NULL); long long t = s ? atoll(s) - (long long)time(NULL) : -1; free(s); return t; }
static void share_says(int seconds, int letters) { char s[60]; lyrics_stop(); snprintf(s, sizeof(s), "%lld %d\n", (long long)time(NULL) + seconds, letters); put("data/jatah", s); }
#define HILLS "The lamp is on the hill|And you are on your way|♪|Stay with me|The lamp is on the hill|I'll wait for the \"rain\" & the snow"

static void test_translate(const http_server *server, const http_server *second)
{
    /* Nothing is sent before it may be, and then each line once: neither the ones that come again nor signs without words. */
    lrc *l = sung(HILLS); translate_song(l, LANG_ID); usleep(300000); CHECK(translate_get() == TRANSLATE_IDLE && !flag("kirim.txt") && !flag("ups") && !translate_give(l) && translate_left() == 100);
    CHECK(translate_fetch() && translate_get() == TRANSLATE_BUSY); CHECK(wait_translated(9000) == TRANSLATE_DONE, "%d", (int)translate_get()); CHECK(translate_ended() == TRANSLATE_IDLE); /* that is told once */ CHECK(translate_give(l) && !translate_give(l));
    MEANS(l, 0, "Arti: The lamp is on the hill"); MEANS(l, 1, "Arti: And you are on your way"); MEANS(l, 2, NULL); MEANS(l, 3, NULL); /* the same as the line itself */ MEANS(l, 4, "Arti: The lamp is on the hill"); MEANS(l, 5, "Arti: I'll wait for the \"rain\" & the snow");
    char *s = sent(); CHECK(rows("kirim.txt") == 1 && s && strstr(s, "[\"/terjemah/get\", \"Autodetect|id\", 96, \"The lamp is on the hill\\nAnd you are on your way\\nStay with me\\nI'll wait for the \\\"rain\\\" & the snow\", [\"langpair\", \"q\"]]"), "%s", s ? s : "-"); free(s);
    s = read_file(at("ups"), 100, NULL); CHECK(s && strlen(s) == 1 && radio_off()); free(s); CHECK(translate_left() == 98, "%d", translate_left());
    /* Opened again, on another day even without a network, it is there at once. In another language it isn't. */
    lrc_free(l); afresh(server, second); unlink(at("ups")); l = sung(HILLS); translate_song(l, LANG_ID); CHECK(translate_get() == TRANSLATE_DONE && translate_give(l)); MEANS(l, 1, "Arti: And you are on your way"); MEANS(l, 3, NULL); CHECK(!translate_fetch() && translate_ended() == TRANSLATE_IDLE); usleep(200000); CHECK(rows("kirim.txt") == 1 && !flag("ups") && translate_get() == TRANSLATE_DONE);
    lrc_free(l); l = sung(HILLS); CHECK(translated(l, LANG_HANT) == TRANSLATE_DONE); MEANS(l, 1, "Arti: And you are on your way"); s = sent(); CHECK(rows("kirim.txt") == 2 && s && strstr(s, "Autodetect|zh-TW")); free(s); lrc_free(l);
    l = sung("夜の街に雨が降る|君の声が聞こえる|朝が来るまで"); CHECK(translated(l, LANG_HANS) == TRANSLATE_DONE); MEANS(l, 1, "Arti: 君の声が聞こえる"); { char far[9000] = ""; for (int i = 0; i < 14; ++i) sprintf(far + strlen(far), "%s夜の街に雨が降る朝が来るまで%d", i ? "|" : "", i); lrc *m = sung(far); CHECK(translated(m, LANG_ID) == TRANSLATE_DONE); MEANS(m, 13, "Arti: 夜の街に雨が降る朝が来るまで13"); lrc_free(m); } s = sent(); CHECK(s && strstr(s, "Autodetect|zh-CN") && strstr(s, "夜の街に雨が降る\\n君の声が聞こえる\\n朝が来るまで")); free(s); lrc_free(l);
    /* A song that is in that language already costs nothing. */
    int before = rows("kirim.txt"); CHECK(radio_off()); unlink(at("ups")); static const struct { language to; const char *words; } own[] = {{LANG_ID, "Aku menunggu di bawah hujan|Kau tak akan datang lagi|Dan malam ini untuk kita|Yang tersisa hanya sunyi"}, {LANG_EN, HILLS}, {LANG_HANS, "夜里的城市下着雨|我听见你的声音|直到早晨"}, {LANG_HANT, "夜裡的城市下著雨|我聽見你的聲音|直到早晨"}};
    for (size_t i = 0; i < ARRAY_LEN(own); ++i) { l = sung(own[i].words); CHECK(translated(l, own[i].to) == TRANSLATE_OWN && !translate_give(l), "%zu", i); MEANS(l, 0, NULL); lrc_free(l); } usleep(200000); CHECK(rows("kirim.txt") == before && !flag("ups"));
    l = sung("♪|...|1, 2, 3"); CHECK(translated(l, LANG_ID) == TRANSLATE_NONE && rows("kirim.txt") == before); lrc_free(l);
    /* The service finds out that it is, and that is remembered; */
    put("terjemah.txt", "sama"); char many_rows[9000] = ""; for (int i = 0; i < 40; ++i) sprintf(many_rows + strlen(many_rows), "%sbaleni maneh lagune nomer %d", i ? "|" : "", i); l = sung(many_rows); CHECK(translated(l, LANG_ID) == TRANSLATE_OWN); int times_said = rows("kirim.txt") - before; CHECK(times_said >= 2 && times_said <= 3, "%d", times_said); MEANS(l, 0, NULL); afresh(server, second); unlink(at("terjemah.txt")); CHECK(translated(l, LANG_ID) == TRANSLATE_OWN && rows("kirim.txt") == before + times_said); lrc_free(l);
    /* but only for the lines it said it of: a song in two languages still gets the rest. */
    put("terjemah.txt", "sama-sebagian"); *many_rows = 0; for (int i = 0; i < 40; ++i) sprintf(many_rows + strlen(many_rows), i < 20 ? "%sbaleni maneh tembange nomer %d" : "%sThe star is over number %d", i ? "|" : "", i); l = sung(many_rows); CHECK(translated(l, LANG_ID) == TRANSLATE_DONE); MEANS(l, 0, NULL); MEANS(l, 39, "Arti: The star is over number 39"); before = rows("kirim.txt"); afresh(server, second); unlink(at("terjemah.txt")); CHECK(translated(l, LANG_ID) == TRANSLATE_DONE && rows("kirim.txt") == before); MEANS(l, 39, "Arti: The star is over number 39"); lrc_free(l); before = rows("kirim.txt");
    /* A long song goes in pieces that the service accepts, without cutting a line. Called off in the middle, it goes on there. */
    *many_rows = 0; for (int i = 0; i < 60; ++i) sprintf(many_rows + strlen(many_rows), "%sThe %dth star is über the water", i ? "|" : "", i + 100); l = sung(many_rows); put("pelan.txt", "0.3"); translate_song(l, LANG_ID); CHECK(translate_fetch() && asks(before + 2, 9000)); translate_leave(); CHECK(translate_get() == TRANSLATE_IDLE && radio_off()); usleep(400000);
    CHECK(translate_get() == TRANSLATE_IDLE && rows("kirim.txt") == before + 2 && translate_give(l), "%d", rows("kirim.txt") - before); MEANS(l, 0, "Arti: The 100th star is über the water"); MEANS(l, 20, "Arti: The 120th star is über the water"); MEANS(l, 59, NULL); unlink(at("pelan.txt"));
    afresh(server, second); CHECK(translated(l, LANG_ID) == TRANSLATE_DONE); MEANS(l, 0, "Arti: The 100th star is über the water"); MEANS(l, 59, "Arti: The 159th star is über the water"); int pieces = rows("kirim.txt") - before; CHECK(pieces >= 4 && pieces <= 6, "%d", pieces); s = sent(); int most = 0, times = 0; for (char *p = s; p && (p = strstr(p, "\"Autodetect|id\", ")); ++p) { int n = atoi(p + 17); most = n > most ? n : most; } for (char *p = s; p && (p = strstr(p, "The 115th")); ++p) ++times; CHECK(most <= 500 && most > 400 && times == 1, "%d byte, %d kali", most, times); free(s); lrc_free(l);
    /* What comes back is only text: signs are written out, nothing breaks the page, and an empty line is no translation. */
    put("terjemah.txt", "aneh"); l = sung("The first one of the four|And the second is for you|The third is all I have|And this is the last of them"); CHECK(translated(l, LANG_ID) == TRANSLATE_DONE); MEANS(l, 0, "Don't \"go\" &lt; x"); CHECK(l->lines[1].also && strlen(l->lines[1].also) <= 400); MEANS(l, 2, NULL); MEANS(l, 3, "Arti: And this is the last of them"); lrc_free(l);
    /* An answer with fewer lines could stand beside the wrong ones, so it isn't used, nor asked for again. */
    put("terjemah.txt", "kurang"); before = rows("kirim.txt"); l = sung("The moon is on the river|And the boat is on its way"); CHECK(translated(l, LANG_ID) == TRANSLATE_NONE); MEANS(l, 0, NULL); unlink(at("terjemah.txt")); CHECK(!translate_fetch()); usleep(200000); afresh(server, second); CHECK(translated(l, LANG_ID) == TRANSLATE_NONE && rows("kirim.txt") == before + 1); lrc_free(l);
    /* What was kept is damaged: as if there were nothing. */
    l = sung("The road is all we have|And the night is in the car"); CHECK(translated(l, LANG_ID) == TRANSLATE_DONE); lrc_free(l); lyrics_stop(); /* it may still be writing it down */ before = rows("kirim.txt"); char order[700]; snprintf(order, sizeof(order), "for f in '%s'/data/terjemah/*; do head -c 30 \"$f\" > \"$f.x\"; mv \"$f.x\" \"$f\"; done", root); CHECK(system(order) == 0); afresh(server, second); l = sung("The road is all we have|And the night is in the car"); CHECK(translated(l, LANG_ID) == TRANSLATE_DONE && rows("kirim.txt") == before + 1); MEANS(l, 1, "Arti: And the night is in the car"); lrc_free(l);
    /* Bytes in there that are no letters are never drawn. */
    lyrics_stop(); snprintf(order, sizeof(order), "LC_ALL=C sed -i 's/Arti: And the night/Arti: \\xff\\xfe night/' '%s'/data/terjemah/*", root); CHECK(system(order) == 0); before = rows("kirim.txt"); afresh(server, second); l = sung("The road is all we have|And the night is in the car"); CHECK(translated(l, LANG_ID) == TRANSLATE_DONE && rows("kirim.txt") == before); MEANS(l, 1, "Arti: ?? night is in the car"); lrc_free(l);
}

static void test_translate_share(const http_server *server, const http_server *second)
{
    int before; lrc *l; static const char *const words = "The kettle is on the stove|And the door is open for you";
    /* The day's share is used up, in whatever way that is said. It isn't shown as words, and nobody is asked any more today, whatever song it is. */
    static const char *const full[] = {"habis", "habis-200", "habis-kata", "habis-rinci"}; for (size_t i = 0; i < ARRAY_LEN(full); ++i) {
        day_says(0, 0); afresh(server, second); before = rows("kirim.txt"); put("terjemah.txt", full[i]); l = sung(words); CHECK(translated(l, LANG_ID) == TRANSLATE_USED_UP && rows("kirim.txt") == before + 1 && translate_left() == 0, "%s: %d", full[i], (int)translate_get()); MEANS(l, 0, NULL); unlink(at("terjemah.txt")); CHECK(radio_off()); unlink(at("ups")); CHECK(share_holds() > 33100 && share_holds() <= 33125, "%s: %lld", full[i], share_holds());
        lrc *other = sung("Another song is on the air|And the band is on the run"); CHECK(translated(other, LANG_ID) == TRANSLATE_USED_UP); afresh(server, second); CHECK(translated(other, LANG_ID) == TRANSLATE_USED_UP && rows("kirim.txt") == before + 1 && !flag("ups"), "%s", full[i]); in_vain(before + 1); CHECK(!flag("ups") && translate_renews() > 33100 && translate_renews() <= 33125 && !translate_unsure(), "%d", translate_renews()); lrc_free(other); lrc_free(l); }
    /* It says itself when there is a new one, and that needn't be at midnight. Until then nobody asks; and from then on it works, also while the app is open. */
    share_says(7200, 5000); afresh(server, second); before = rows("kirim.txt"); l = sung("The share is used until tonight|And the rest is for the morning"); CHECK(translated(l, LANG_ID) == TRANSLATE_USED_UP && rows("kirim.txt") == before && near(translate_renews(), 7200, 60)); share_says(-5, 5000); afresh(server, second); CHECK(translate_left() == 100 && translated(l, LANG_ID) == TRANSLATE_DONE); lrc_free(l);
    share_says(200000, 5000); afresh(server, second); CHECK(translate_left() == 100, "%d", translate_left()); /* no share holds that long: the clock was wrong */
    day_says(0, 0); afresh(server, second); put("terjemah.txt", "habis-sebentar"); l = sung("The wait is only for a moment|And the song is not yet over"); CHECK(translated(l, LANG_ID) == TRANSLATE_USED_UP && translate_left() == 0); unlink(at("terjemah.txt")); before = rows("kirim.txt"); CHECK(translate_renews() >= 1 && translate_renews() <= 3, "%d", translate_renews()); in_vain(before);
    for (uint64_t end = now_ms() + 6000; now_ms() < end && translate_get() == TRANSLATE_USED_UP; usleep(5000)) {} CHECK(translate_get() == TRANSLATE_IDLE && rows("kirim.txt") == before && translate_fetch() && wait_translated(6000) == TRANSLATE_DONE && rows("kirim.txt") == before + 1 && translate_left() == 98, "%d", translate_left()); lrc_free(l);
    /* The next day there is a new one. */
    day_says(5000, 1); afresh(server, second); l = sung(words); CHECK(translate_left() == 100 && translated(l, LANG_ID) == TRANSLATE_DONE); MEANS(l, 0, "Arti: The kettle is on the stove"); lrc_free(l);
    /* It is counted here too, so the service needn't say no. What was translated before still comes. */
    day_says(4960, 0); afresh(server, second); before = rows("kirim.txt"); CHECK(translate_left() == 0); l = sung("The wind is in the wires tonight, and there it is all day long|And the wires are in the wind"); CHECK(translated(l, LANG_ID) == TRANSLATE_USED_UP && rows("kirim.txt") == before); lrc_free(l); l = sung(words); CHECK(translated(l, LANG_ID) == TRANSLATE_DONE); lrc_free(l);
    l = sung("The sea|is the sea"); CHECK(translated(l, LANG_ID) == TRANSLATE_DONE && rows("kirim.txt") == before + 1); lrc_free(l); static const char *const junk[] = {"", "x", "-5 -5", "99999999999999999999 7", "20000"}; for (size_t i = 0; i < ARRAY_LEN(junk); ++i) { day_says(0, 0); put("data/jatah", junk[i]); afresh(server, second); CHECK(translate_left() == 100, "%s: %d", junk[i], translate_left()); } day_says(0, 0);
    /* What is left is used, down to the last line that fits. */
    day_says(4700, 0); afresh(server, second); before = rows("kirim.txt"); { char far[3000] = ""; for (int i = 0; i < 40; ++i) sprintf(far + strlen(far), "%sThe %dth of them is in the rain", i ? "|" : "", i + 10); l = sung(far); } CHECK(translated(l, LANG_ID) == TRANSLATE_USED_UP && translate_left() == 0 && rows("kirim.txt") == before + 1, "sisa %d", translate_left()); MEANS(l, 0, "Arti: The 10th of them is in the rain"); MEANS(l, 8, "Arti: The 18th of them is in the rain"); MEANS(l, 9, NULL); lrc_free(l);
    /* Without a clock the share of an earlier day can't stand in the way; it is known again from the first answer on. */
    test_clock_lost = true; day_says(5000, 0); clock_start(at("data/jam-uji")); afresh(server, second); before = rows("kirim.txt"); l = sung("The clock is on the wall|And the time is in the sand"); CHECK(!clock_now() && translate_left() < 0 && !translate_renews()); translate_song(l, LANG_ID); CHECK(translate_get() == TRANSLATE_IDLE && translate_unsure()); CHECK(translated(l, LANG_ID) == TRANSLATE_DONE && rows("kirim.txt") == before + 1); CHECK(clock_now() && translate_left() == 0 && !translate_unsure(), "%d", translate_left()); lrc_free(l);
    /* When it is still used up, one request finds that out, and no more than one, however often somebody taps for it, for whatever song. */
    day_says(5000, 0); put("terjemah.txt", "habis"); clock_start(at("data/jam-uji2")); afresh(server, second); CHECK(!clock_now() && radio_off()); unlink(at("ups")); before = rows("kirim.txt"); l = sung("The clock has come to a stop|And the day is out of sight"); CHECK(translated(l, LANG_ID) == TRANSLATE_USED_UP && rows("kirim.txt") == before + 1 && radio_off()); in_vain(before + 1); lrc_free(l); l = sung("The other one is just the same|And it is on the other side"); CHECK(translated(l, LANG_ID) == TRANSLATE_USED_UP); in_vain(before + 1); CHECK(ups() == 1 && translate_left() == 0 && translate_renews() > 33100 && !translate_unsure(), "%d kali, sisa %d", ups(), translate_left()); lrc_free(l); unlink(at("terjemah.txt"));
    /* Some of it was left, or nothing was ever sent: that is no reason to doubt. */
    for (int i = 0; i < 2; ++i) { day_says(i ? 0 : 2500, 0); char name[40]; snprintf(name, sizeof(name), "data/jam-uji%d", i + 3); clock_start(at(name)); afresh(server, second); l = sung("The rest of it is in the drawer|And the drawer is in the hall"); translate_song(l, LANG_ID); CHECK(!clock_now() && !translate_unsure() && (i ? translate_left() == 100 : translate_left() < 0), "%d: %d", i, translate_left()); lrc_free(l); }
    test_clock_lost = false; day_says(0, 0);
}

static void test_translate_trouble(const http_server *server, const http_server *second)
{
    int before; lrc *l, *m;
    /* Trouble: that is told once, nothing is shown or written down, nobody asks again by himself, and the next tap works. */
    static const char *const bad[] = {"mogok", "hotel", "hampa", "angka", "tolak", "padat"}; for (size_t i = 0; i < ARRAY_LEN(bad); ++i) { char t[100]; snprintf(t, sizeof(t), "The %s is in the garden|And the gate is on the latch", bad[i]); l = sung(t); put("terjemah.txt", bad[i]); afresh(server, second); before = rows("kirim.txt"); int left = translate_left(); CHECK(translated(l, LANG_ID) == TRANSLATE_SERVER, "%s: %d", bad[i], (int)translate_get()); CHECK(translate_left() == left, "%s: %d lalu %d", bad[i], left, translate_left()); MEANS(l, 0, NULL); usleep(200000); CHECK(translate_get() == TRANSLATE_IDLE && translate_ended() == TRANSLATE_IDLE && rows("kirim.txt") == before + 1, "%s", bad[i]);
        unlink(at("terjemah.txt")); CHECK(translated(l, LANG_ID) == TRANSLATE_DONE && rows("kirim.txt") == before + 2, "%s", bad[i]); lrc_free(l); }
    put("salah", "1"); CHECK(radio_off()); unlink(at("ups")); l = sung("The line is not so good|And the voice is in the hall"); before = rows("kirim.txt"); CHECK(translated(l, LANG_ID) == TRANSLATE_OFFLINE); CHECK(radio_off()); usleep(300000); CHECK(ups() == 1 && rows("kirim.txt") == before && translate_get() == TRANSLATE_IDLE && translate_ended() == TRANSLATE_IDLE, "%d", ups());
    CHECK(translated(l, LANG_ID) == TRANSLATE_OFFLINE && ups() == 2, "%d", ups()); /* tapped again it tries again, at once */ unlink(at("salah")); CHECK(translated(l, LANG_ID) == TRANSLATE_DONE && rows("kirim.txt") == before + 1); lrc_free(l);
    /* Who goes to another song and comes back while it still connects doesn't begin another one, and is told how it ended. */
    put("lama", "0.6"); put("salah", "1"); CHECK(radio_off()); unlink(at("ups")); l = sung("The look is only a short one|And the page is gone again"); m = sung("The other page is in between|And it is not for long"); translate_song(l, LANG_ID); CHECK(translate_fetch()); usleep(250000); translate_song(m, LANG_ID); CHECK(translate_get() == TRANSLATE_IDLE); usleep(50000); translate_song(l, LANG_ID); CHECK(translate_get() == TRANSLATE_BUSY && wait_translated(4000) == TRANSLATE_OFFLINE && ups() == 1, "%d", ups());
    /* What ended for another song is said to nobody, and that one can be tapped for again. */
    CHECK(radio_off()); unlink(at("ups")); translate_song(l, LANG_ID); CHECK(translate_fetch()); usleep(100000); translate_song(m, LANG_ID); usleep(1200000); CHECK(translate_get() == TRANSLATE_IDLE && translate_ended() == TRANSLATE_IDLE && ups() == 1); translate_song(l, LANG_ID); CHECK(translate_get() == TRANSLATE_IDLE && translate_ended() == TRANSLATE_IDLE);
    /* Without a network there is none for the others in the line either: they all end, and the one on the page is told. */
    CHECK(radio_off()); unlink(at("ups")); translate_song(l, LANG_ID); CHECK(translate_fetch()); translate_song(m, LANG_ID); CHECK(translate_fetch() && wait_translated(4000) == TRANSLATE_OFFLINE); translate_song(l, LANG_ID); CHECK(translate_get() == TRANSLATE_IDLE); usleep(500000); CHECK(ups() == 1 && radio_off(), "%d", ups()); unlink(at("salah")); unlink(at("lama"));
    /* The same when the service is of no use, or has no more for today. */
    static const char *const ends[] = {"mogok", "habis"}; for (int i = 0; i < 2; ++i) { day_says(0, 0); put("terjemah.txt", ends[i]); afresh(server, second); put("pelan.txt", "0.3"); before = rows("kirim.txt"); translate_song(l, LANG_ID); CHECK(translate_fetch()); translate_song(m, LANG_ID); CHECK(translate_fetch() && wait_translated(4000) == (i ? TRANSLATE_USED_UP : TRANSLATE_SERVER) && radio_off() && rows("kirim.txt") == before + 1, "%s: %d", ends[i], rows("kirim.txt") - before); unlink(at("pelan.txt")); } lrc_free(l); lrc_free(m); unlink(at("terjemah.txt")); day_says(0, 0); afresh(server, second);
    /* So many different lines are no song. */
    { static char s[60000]; int k = 0; for (int i = 0; i < 1100; ++i) k += snprintf(s + k, sizeof(s) - (size_t)k, "[%02d:%02d.00]The %d is on the list\n", i / 60, i % 60, i); l = lrc_parse(s, (size_t)k); CHECK(l && l->count == 1100); before = rows("kirim.txt"); if (l) CHECK(translated(l, LANG_ID) == TRANSLATE_NONE && rows("kirim.txt") == before); lrc_free(l); }
}

static atomic_int idly;
/* Something that can wait, and that takes its time. */
static int idle_job(wifi_result network, atomic_bool *stop)
{
    (void)network;
    ++idly;
    for (int i = 0; i < 500 && !*stop; ++i) usleep(5000);
    return 0;
}

/* That there is a network for the lyrics is of no interest here, only that somebody waits for it. */
static void there_is_one(void) {}
/* The numbers of the lines of these songs in what was sent: in which order they came. */
static int sent_at(const char *words) { char *s = sent(), *p = s ? strstr(s, words) : NULL; int n = p ? 0 : -1; for (char *c = s; p && c < p; ++c) n += *c == '\n'; free(s); return n; }

static void test_translate_order(void)
{
    int before, n; lrc *l, *m, *k; char *s;
    /* The lyrics of a song go first, and then it goes on by itself. When they are new, the same connection does for both. */
    put("pelan.txt", "0.4"); l = sung("The slow one is on the way|And the fast one is in the lead"); translate_song(l, LANG_ID); before = rows("kirim.txt"); CHECK(translate_fetch() && asks(before + 1, 5000)); unlink(at("musik/Baru.lrc")); uint64_t t0 = now_ms(); CHECK(ask1(make("Baru", "Band", "Album", 210000), true, true, &n) == LYR_READY && now_ms() - t0 < 1500, "%d ms", (int)(now_ms() - t0)); CHECK(wait_translated(9000) == TRANSLATE_DONE); lrc_free(l); unlink(at("pelan.txt"));
    lyrics_expect(there_is_one); CHECK(radio_off()); unlink(at("ups")); unlink(at("musik/Baru.lrc")); CHECK(ask1(make("Baru", "Band", "Album", 210000), true, true, &n) == LYR_READY); usleep(400000); CHECK(flag("radio")); l = sung("The one connection is for both|And that is all there is to it"); CHECK(translated(l, LANG_ID) == TRANSLATE_DONE); s = read_file(at("ups"), 100, NULL); CHECK(s && strlen(s) == 1, "%s", s ? s : "-"); free(s); CHECK(radio_off()); lrc_free(l);
    unlink(at("musik/Baru.lrc")); CHECK(ask1(make("Baru", "Band", "Album", 210000), true, true, &n) == LYR_READY); t0 = now_ms(); while (flag("radio") && now_ms() - t0 < 9000) usleep(5000); CHECK(!flag("radio") && now_ms() - t0 < 6000, "%d ms", (int)(now_ms() - t0)); lyrics_expect(NULL);
    /* It doesn't wait for the lyrics of the songs ahead either, and those come all the same. */
    CHECK(radio_off()); put("pelan.txt", "0.6"); unlink(at("musik/Baru.lrc")); lyrics_song five[5] = {make("Baru", "Band", "Album", 210000)}; for (int i = 1; i < 5; ++i) { char t[30]; snprintf(t, sizeof(t), "Massal %d", 764 + i); five[i] = make(t, "Band", "Album", 210000); }
    lyrics_request(five, 5, true, true); for (int i = 0; i < 1000 && !flag("musik/Baru.lrc"); ++i) usleep(5000); l = sung("The next ones are in the queue|And this one is on the page"); t0 = now_ms(); CHECK(translated(l, LANG_ID) == TRANSLATE_DONE && now_ms() - t0 < 2500, "%d ms", (int)(now_ms() - t0)); lrc_free(l); for (int i = 0; i < 1600 && !flag("musik/Massal 768.lrc"); ++i) usleep(5000); CHECK(flag("musik/Massal 765.lrc") && flag("musik/Massal 768.lrc") && radio_off());
    /* Neither do the words of many songs keep it waiting, */
    many_from = 700; put("pelan.txt", "0.2"); CHECK(lyrics_fetch(30, many)); for (int i = 0; i < 2000 && lyrics_fetched().found < 2; ++i) usleep(5000); l = sung("The many are in the queue|And the one is at the door"); t0 = now_ms(); CHECK(translated(l, LANG_ID) == TRANSLATE_DONE && now_ms() - t0 < 4000 && lyrics_fetched().busy, "%d ms", (int)(now_ms() - t0)); CHECK(wait_over(30000).state == FETCH_OVER); lrc_free(l); unlink(at("pelan.txt"));
    /* also not while the server of the lyrics wants to be left alone. */
    put("sibuk.txt", "9"); many_from = 740; CHECK(lyrics_fetch(3, many)); for (int i = 0; i < 1000 && flag("sibuk.txt"); ++i) usleep(5000); usleep(100000); l = sung("The queue is at rest|And the one is at the door again"); t0 = now_ms(); CHECK(translated(l, LANG_ID) == TRANSLATE_DONE && now_ms() - t0 < 2500 && lyrics_fetched().busy, "%d ms", (int)(now_ms() - t0)); lrc_free(l); lyrics_fetch_stop();
    /* Who only goes from song to song sends nothing, and the Wi-Fi stays off. */
    CHECK(radio_off()); unlink(at("ups")); before = rows("kirim.txt"); for (int i = 0; i < 4; ++i) { char t[90]; snprintf(t, sizeof(t), "The song is number %d|And it is over soon", i); l = sung(t); translate_song(l, LANG_ID); usleep(200000); CHECK(translate_get() == TRANSLATE_IDLE); lrc_free(l); } CHECK(rows("kirim.txt") == before && !flag("ups"));
    /* Songs that were tapped for one after the other: all of them come, in that order, over one connection, with a pause between two requests, though the page shows none of them any more. */
    put("pelan.txt", "0.2"); lrc *three[3]; for (int i = 0; i < 3; ++i) { char t[90]; snprintf(t, sizeof(t), "The %d. is in the line now|And it is not the last of them", i + 1); three[i] = sung(t); translate_song(three[i], LANG_ID); CHECK(translate_fetch() && translate_get() == TRANSLATE_BUSY); usleep(50000); }
    translate_song(NULL, LANG_ID); CHECK(translate_get() == TRANSLATE_IDLE && !translate_fetch() && asks(before + 3, 9000) && radio_off() && ups() == 1, "%d, %d kali", rows("kirim.txt") - before, ups()); CHECK(sent_at("The 1. is") == before && sent_at("The 2. is") == before + 1 && sent_at("The 3. is") == before + 2); { long long gap[2] = {0}; between(gap, 2); CHECK(gap[0] >= 590 && gap[1] >= 590, "%lld %lld", gap[0], gap[1]); }
    for (int i = 0; i < 3; ++i) { translate_song(three[i], LANG_ID); CHECK(translate_get() == TRANSLATE_DONE && translate_ended() == TRANSLATE_IDLE && translate_give(three[i])); char t[90]; snprintf(t, sizeof(t), "Arti: The %d. is in the line now", i + 1); MEANS(three[i], 0, t); lrc_free(three[i]); }
    /* One of them not after all: the others still come. Then none of them. */
    before = rows("kirim.txt"); for (int i = 0; i < 3; ++i) { char t[90]; snprintf(t, sizeof(t), "The %d. is on the list again|And one of them is off", i + 4); three[i] = sung(t); translate_song(three[i], LANG_ID); CHECK(translate_fetch()); } translate_song(three[1], LANG_ID); translate_leave(); CHECK(translate_get() == TRANSLATE_IDLE && asks(before + 2, 9000) && radio_off()); usleep(300000); CHECK(rows("kirim.txt") == before + 2 && sent_at("The 5. is") < 0 && sent_at("The 6. is") == before + 1);
    put("pelan.txt", "0.4"); before = rows("kirim.txt"); translate_song(three[1], LANG_ID); CHECK(translate_fetch()); k = sung("The last one is not to be|And that is how it is"); translate_song(k, LANG_ID); CHECK(translate_fetch() && asks(before + 1, 5000)); translate_drop(); CHECK(translate_get() == TRANSLATE_IDLE && radio_off()); usleep(600000); CHECK(rows("kirim.txt") == before + 1); translate_song(three[1], LANG_ID); CHECK(translate_get() == TRANSLATE_DONE); /* what came of it stays */ translate_song(k, LANG_ID); CHECK(translate_get() == TRANSLATE_IDLE); for (int i = 0; i < 3; ++i) lrc_free(three[i]); lrc_free(k);
    /* Another song meanwhile: what comes for the first one is not put beside the second. */
    put("pelan.txt", "0.3"); l = sung("The first song is on the list|And it is about to end"); translate_song(l, LANG_ID); before = rows("kirim.txt"); CHECK(translate_fetch() && asks(before + 1, 5000)); lrc_free(l); l = sung("The second is in its place|And the first is in the past"); translate_song(l, LANG_ID); usleep(600000); CHECK(translate_get() == TRANSLATE_IDLE && !translate_give(l)); CHECK(translated(l, LANG_ID) == TRANSLATE_DONE); MEANS(l, 0, "Arti: The second is in its place"); MEANS(l, 1, "Arti: And the first is in the past"); lrc_free(l);
    /* What can wait goes after it. */
    CHECK(radio_off()); l = sung("The letter came on time|And the parcel is on the road"); translate_song(l, LANG_ID); lyrics_along(idle_job, true); for (int i = 0; i < 400 && !idly; ++i) usleep(5000); n = idly; CHECK(n == 1 && translate_fetch() && wait_translated(2200) == TRANSLATE_DONE); lrc_free(l); for (int i = 0; i < 400 && idly == n; ++i) usleep(5000); CHECK(idly == n + 1, "%d", idly); lyrics_along(NULL, false);
    /* Something more urgent breaks it off before the answer is there: it was sent all the same, so it is counted. Not wanted any more, it isn't sent again; wanted, it is, and the rest comes. */
    for (int i = 0; i < 2; ++i) { put("pelan.txt", "0.6"); l = sung(i ? "The other letters are on their way|And the song is not over yet" : "The letters are on their way|And the song is over too soon"); int left = translate_left(); translate_song(l, LANG_ID); before = rows("kirim.txt"); CHECK(translate_fetch() && asks(before + 1, 5000)); if (!i) translate_leave(); lyrics_song another = make("Punya", "Band", "Album", 210000); lyrics_request(&another, 1, false, false); usleep(300000); CHECK(translate_left() < left, "%d lalu %d", left, translate_left()); if (i) CHECK(wait_translated(9000) == TRANSLATE_DONE); else usleep(800000); CHECK(rows("kirim.txt") == before + 1 + i, "%d: %d", i, rows("kirim.txt") - before); lrc_free(l); }
    /* The next song begins while the Wi-Fi still connects: that is taken up again, and it comes. */
    put("lama", "0.8"); CHECK(radio_off()); unlink(at("pelan.txt")); l = sung("The first is still on its way|And the next one is on the air"); translate_song(l, LANG_ID); before = rows("kirim.txt"); CHECK(translate_fetch()); for (int i = 0; i < 3; ++i) { usleep(250000); lyrics_song next = make("Punya", "Band", "Album", 210000); lyrics_request(&next, 1, false, false); } CHECK(rows("kirim.txt") == before && translate_get() == TRANSLATE_BUSY); CHECK(wait_translated(9000) == TRANSLATE_DONE && rows("kirim.txt") == before + 1, "%d", rows("kirim.txt") - before); lrc_free(l); unlink(at("lama"));
    /* The same song again while its answer is on the way: that answer does for it, also when it repeats its lines in another way now. */
    put("pelan.txt", "0.3"); l = sung("The same is on the page again|And the answer is on the way"); m = sung("The same is on the page again|And the answer is on the way|And the answer is on the way|♪|The same is on the page again"); translate_song(l, LANG_ID); before = rows("kirim.txt"); CHECK(translate_fetch() && asks(before + 1, 5000)); translate_song(NULL, LANG_ID); translate_song(m, LANG_ID); CHECK(wait_translated(9000) == TRANSLATE_DONE && translate_give(m)); usleep(200000); CHECK(rows("kirim.txt") == before + 1, "%d", rows("kirim.txt") - before); MEANS(m, 1, "Arti: And the answer is on the way"); MEANS(m, 2, "Arti: And the answer is on the way"); MEANS(m, 3, NULL); MEANS(m, 4, "Arti: The same is on the page again"); lrc_free(l); lrc_free(m);
    /* Stopped, and wanted again before the answer came: that one does. */
    l = sung("The stop is only for a moment|And the start is right behind it"); translate_song(l, LANG_ID); before = rows("kirim.txt"); CHECK(translate_fetch() && asks(before + 1, 5000)); translate_leave(); CHECK(translate_get() == TRANSLATE_IDLE && translate_fetch() && translate_get() == TRANSLATE_BUSY && wait_translated(5000) == TRANSLATE_DONE); usleep(500000); CHECK(rows("kirim.txt") == before + 1, "%d", rows("kirim.txt") - before); lrc_free(l);
    /* Somebody looks for networks meanwhile: that goes first, and the rest follows. */
    l = sung("The net is out of sight|And the search is on for you"); translate_song(l, LANG_ID); before = rows("kirim.txt"); CHECK(translate_fetch() && asks(before + 1, 5000)); lyrics_scan(); wifi_net nets[8]; int near_by = 0; for (int i = 0; i < 2000 && lyrics_scan_result(nets, 8, &near_by) == SCAN_BUSY; ++i) usleep(5000); CHECK(lyrics_scan_result(nets, 8, &near_by) != SCAN_BUSY); CHECK(wait_translated(9000) == TRANSLATE_DONE && translate_give(l) && radio_off()); lrc_free(l);
    /* It ends at once with the app, however many still wait. */
    for (int i = 0; i < 3; ++i) { char t[90]; snprintf(t, sizeof(t), "The end is near the %d. end|And the end is at the end", i); l = sung(t); translate_song(l, LANG_ID); CHECK(translate_fetch()); lrc_free(l); } usleep(500000); t0 = now_ms(); lyrics_stop(); translate_stop(); CHECK(now_ms() - t0 < 1500 && !flag("radio"), "%d ms", (int)(now_ms() - t0)); unlink(at("pelan.txt"));
}

/* Another song: the page has other words, and looking for its own ones breaks off what is under way. */
static void skip(void) { translate_song(NULL, LANG_ID); lyrics_song next = make("Punya", "Band", "Album", 210000); lyrics_request(&next, 1, false, false); }
static char *many_lines(const char *how, int count) { static char s[9000]; *s = 0; for (int i = 0; i < count; ++i) { if (i) strcat(s, "|"); sprintf(s + strlen(s), how, 10 + i); } return s; }

/* What is broken off after it was sent counts for the day, though nothing comes of it. */
static void test_translate_calm(const http_server *server, const http_server *second)
{
    int before; lrc *l; long long gap[4] = {0};
    /* Somebody taps for one song and then looks through the others, as fast as an answer comes. Nothing is sent until that is over, and then each line once. */
    test_settle_ms = 2000; l = sung(many_lines("The wind is at the window of room %d again", 23)); put("pelan.txt", "1"); before = rows("kirim.txt"); translate_song(l, LANG_ID); CHECK(translate_fetch()); for (int i = 0; i < 6; ++i) { usleep(900000); skip(); }
    CHECK(rows("kirim.txt") == before && translate_left() == 100, "%d kali, sisa %d", rows("kirim.txt") - before, translate_left()); translate_song(l, LANG_ID); CHECK(translate_get() == TRANSLATE_BUSY && wait_translated(15000) == TRANSLATE_DONE && translate_give(l)); MEANS(l, 0, "Arti: The wind is at the window of room 10 again"); MEANS(l, 22, "Arti: The wind is at the window of room 32 again"); CHECK(rows("kirim.txt") - before == 3 && translate_left() == 80 /* 986 of 5000 */, "%d kali, sisa %d", rows("kirim.txt") - before, translate_left()); lrc_free(l);
    /* Broken off all the same, the next one waits twice as long, and twice as long again, until an answer comes. */
    test_settle_ms = 400; put("pelan.txt", "0.6"); l = sung(many_lines("The door is at the end of hall number %d here", 14)); before = rows("kirim.txt"); translate_song(l, LANG_ID); CHECK(translate_fetch()); for (int i = 1; i < 3; ++i) { CHECK(asks(before + i, 6000), "%d", i); skip(); } CHECK(asks(before + 4, 9000)); skip(); CHECK(asks(before + 5, 6000));
    between(gap, 4); CHECK(gap[0] >= 800 && gap[1] >= 1600 && gap[2] < 1600 && gap[3] >= 800 && gap[3] < 2600, "%lld %lld %lld %lld", gap[0], gap[1], gap[2], gap[3]); translate_song(l, LANG_ID); CHECK(wait_translated(6000) == TRANSLATE_DONE && translate_give(l) && rows("kirim.txt") == before + 5); MEANS(l, 13, "Arti: The door is at the end of hall number 23 here"); lrc_free(l);
    /* Broken off, and then not wanted any more: the next tap waits once, not once more when the Wi-Fi is there. */
    test_settle_ms = 1500; CHECK(radio_off()); l = sung("The road is long and the night is short|And the morning is not far"); before = rows("kirim.txt"); translate_song(l, LANG_ID); CHECK(translate_fetch()); usleep(700000); put("pelan.txt", "0.8"); lyrics_song next = make("Lama Dicari", "Band", "Album", 210000); lyrics_request(&next, 1, true, true); usleep(300000); translate_drop(); CHECK(radio_off()); put("pelan.txt", "0"); put("lama", "1.2"); translate_song(l, LANG_ID); CHECK(translate_fetch()); { uint64_t t0 = now_ms(); CHECK(asks(before + 1, 6000)); int took = (int)(now_ms() - t0); CHECK(took >= 1450 && took < 2400, "%d ms", took); } CHECK(wait_translated(4000) == TRANSLATE_DONE); unlink(at("lama")); lrc_free(l);
    /* What was broken off took the last of the share: that is known here, without the Wi-Fi. */
    test_settle_ms = 100; day_says(4700, 0); afresh(server, second); CHECK(radio_off()); unlink(at("ups")); put("pelan.txt", "1"); l = sung(many_lines("The %dth of them is in the cold", 40)); before = rows("kirim.txt"); translate_song(l, LANG_ID); CHECK(translate_fetch() && asks(before + 1, 5000)); lyrics_reconnect(); CHECK(wait_translated(6000) == TRANSLATE_USED_UP && radio_off()); usleep(300000); CHECK(rows("kirim.txt") == before + 1 && ups() == 1 && translate_left() == 0, "%d kali, Wi-Fi %d kali", rows("kirim.txt") - before, ups()); lrc_free(l);
    /* Nobody knows what day it is, and the last share that is known of was used up: one tap asks once, also when another song breaks that off. The next tap gets the answer. */
    test_settle_ms = 300; test_clock_lost = true; day_says(5000, 0); put("terjemah.txt", "habis"); put("pelan.txt", "0.8"); clock_start(at("data/jam-uji6")); afresh(server, second); CHECK(!clock_now() && radio_off()); l = sung("The clock has come to a stop|And the day is out of sight"); before = rows("kirim.txt"); translate_song(l, LANG_ID); CHECK(translate_unsure() && translate_fetch() && asks(before + 1, 5000)); skip(); usleep(300000); translate_song(l, LANG_ID);
    CHECK(wait_translated(3000) == TRANSLATE_IDLE && translate_unsure() && radio_off()); usleep(1200000); CHECK(rows("kirim.txt") == before + 1, "%d kali", rows("kirim.txt") - before);
    /* Two were tapped for, and the second is on the page when that happens: it is told that nothing came, once, and neither is asked for again by itself. */
    lrc *m = sung("The other clock is out of order|And the hour is not to be had"); before = rows("kirim.txt"); CHECK(translate_fetch()); translate_song(m, LANG_ID); CHECK(translate_fetch() && asks(before + 1, 5000)); lyrics_reconnect(); CHECK(wait_translated(3000) == TRANSLATE_SERVER && translate_ended() == TRANSLATE_IDLE && translate_get() == TRANSLATE_IDLE); translate_song(l, LANG_ID); CHECK(translate_get() == TRANSLATE_IDLE && translate_ended() == TRANSLATE_IDLE); usleep(1200000); CHECK(rows("kirim.txt") == before + 1 && radio_off(), "%d kali", rows("kirim.txt") - before); lrc_free(m);
    before = rows("kirim.txt"); CHECK(translated(l, LANG_ID) == TRANSLATE_USED_UP && rows("kirim.txt") == before + 1 && clock_now() && translate_left() == 0); lrc_free(l); unlink(at("terjemah.txt")); unlink(at("pelan.txt")); test_clock_lost = false;
}

/* What was asked of the pretend wpa_supplicant and udhcpc since this was called the last time. */
static const char *work(void)
{
    static char said[700]; char *all = read_file(at("wifi-kerja"), 600, NULL); snprintf(said, sizeof(said), "%s", all ? all : "-"); free(all); unlink(at("wifi-kerja"));
    for (char *c = said; *c; ++c) if (*c == '\n') *c = c[1] ? ',' : '\0';
    return said;
}
#define WORK(is) do { const char *w_ = work(); CHECK(!strcmp(w_, is), "%s", w_); } while (0)
static int in_file(const char *file, const char *what) { char *all = read_file(at(file), 9999, NULL); int n = 0; for (char *p = all; p && (p = strstr(p, what)); ++p) ++n; free(all); return all ? n : -1; }
/* No file with passwords in it is left in /tmp: neither the whole one nor the one for the known channel. */
static bool tidied(void) { char p[90]; for (int i = 0; i < 3; ++i) { snprintf(p, sizeof(p), "/tmp/rimakata-wifi/semua-%d.conf%s", (int)getpid(), (const char *const[]){"", ".dekat", ".semua"}[i]); if (access(p, F_OK) == 0) return false; } return true; }
static wifi_result joins(void) { static atomic_bool never; wifi_result r = wifi_up(&never); CHECK(tidied()); wifi_down(); CHECK(!flag("antena")); return r; }
static void *calls_off(void *stop) { usleep(600000); *(atomic_bool *)stop = true; return NULL; }
static void *calls_off_late(void *stop) { char p[700]; snprintf(p, sizeof(p), "%s/ip", root); for (int i = 0; i < 400 && !file_exists(p); ++i) usleep(10000); usleep(300000); *(atomic_bool *)stop = true; return NULL; } /* when there is an address already */
#define DISC_KNOWS "ctrl_interface=/var/run/x\ncountry=ID\n\nnetwork={\n\tssid=\"Rumah\"\n\tpsk=\"sandi } rumah\"\n}\nnetwork={\n\tssid=436166c3a9\n\tkey_mgmt=NONE\n}\n"

/* From the second time on it looks first where the network was found the last time. */
static void wifi_near(void)
{
    enum { HOME, OFFICE }; static const char *const near[] = {"2437 \"Rumah\"", "5180 4b616e746f72"}; char *s; static char out[500];
    unlink(at("data/wifi.conf")); put("disc.conf", DISC_KNOWS); wifi_init("src/wifi.sh", at("disc.conf")); CHECK(wifi_save("4b616e746f72", "12345678") && !flag("data/wifi-dekat"));
    /* The first time: everywhere, and only once. What it joined is remembered without its name. */
    put("saluran", near[HOME]); work(); CHECK(joins() == WIFI_OK); WORK("mulai semua,alamat"); s = read_file(at("data/wifi-dekat"), 100, NULL); CHECK(s && strstr(s, " 2437 0\n") && !strstr(s, "Rumah") && !strstr(s, "52756d6168"), "%s", s ? s : "-"); free(s);
    /* The second time: that one, on its channel, and nothing else. */
    struct stat was, is; CHECK(stat(at("data/wifi-dekat"), &was) == 0); CHECK(joins() == WIFI_OK); WORK("mulai 2437,alamat");
    CHECK(in_file("dipakai.conf", "network={") == 1 && in_file("dipakai.conf", "\tpsk=\"sandi } rumah\"\n") == 1 && in_file("dipakai.conf", "country=ID\n") == 1 && in_file("dipakai.conf", "ctrl_interface=/tmp/rimakata-wifi/ctrl\n") == 1 && in_file("dipakai.conf", "4b616e746f72") == 0);
    CHECK(stat(at("data/wifi-dekat"), &is) == 0 && is.st_ino == was.st_ino); /* nothing new, so nothing is written */
    /* The first look just misses it: it looks there again, and doesn't wait for the next one by itself. */
    put("luput", "1"); CHECK(joins() == WIFI_OK); WORK("mulai 2437,lagi 2437,alamat");
    /* The router has changed its channel: everywhere after all, and from then on there. */
    put("saluran", "2462 \"Rumah\""); CHECK(joins() == WIFI_OK); s = (char *)work(); CHECK(!strncmp(s, "mulai 2437,", 11) && strstr(s, ",ulang semua,alamat") && !strstr(s, "semua,ulang"), "%s", s); CHECK(in_file("data/wifi-dekat", " 2462 0\n") == 1); CHECK(joins() == WIFI_OK); WORK("mulai 2462,alamat");
    /* Somewhere else, with another network. */
    put("saluran", near[OFFICE]); CHECK(joins() == WIFI_OK); CHECK(strstr(work(), "ulang semua,alamat")); CHECK(in_file("data/wifi-dekat", " 5180 0\n") == 1); CHECK(joins() == WIFI_OK); WORK("mulai 5180,alamat"); CHECK(in_file("dipakai.conf", "4b616e746f72") == 1 && in_file("dipakai.conf", "Rumah") == 0);
    /* Nothing lets it in: said as before, and where it was is still known. */
    put("salah", "1"); CHECK(joins() == WIFI_FAILED); unlink(at("salah")); CHECK(strstr(work(), "ulang semua")); CHECK(joins() == WIFI_OK); WORK("mulai 5180,alamat");
    /* It joins there but gets no address, or hears it badly, as with a second router of the same name in another room: then it looks for a better one. */
    put("tanpa-alamat", "dekat"); CHECK(joins() == WIFI_OK); WORK("mulai 5180,alamat,ulang semua,alamat"); unlink(at("tanpa-alamat"));
    put("sinyal", "-82"); CHECK(joins() == WIFI_OK); WORK("mulai 5180,ulang semua,alamat"); CHECK(!flag("data/wifi-dekat")); CHECK(joins() == WIFI_OK); WORK("mulai semua,alamat"); CHECK(!flag("data/wifi-dekat")); /* badly everywhere: no place to go first */
    static const char *const unclear[] = {"FAIL", "0", "-9999"}; for (int i = 0; i < 3; ++i) { put("sinyal", unclear[i]); CHECK(joins() == WIFI_OK); WORK(i ? "mulai 5180,alamat" : "mulai semua,alamat"); } unlink(at("sinyal")); /* not every driver can tell */
    /* Forgotten, or saved with another password: forgotten with it. */
    wifi_forget("4b616e746f72"); CHECK(!flag("data/wifi-dekat")); CHECK(wifi_save("4b616e746f72", "12345678") && joins() == WIFI_OK); WORK("mulai semua,alamat"); CHECK(flag("data/wifi-dekat")); wifi_forget("52756d6168"); CHECK(flag("data/wifi-dekat")); CHECK(wifi_save("4b616e746f72", "sandi baru") && !flag("data/wifi-dekat"));
    /* One of the Disc's, and those are left out from now on. */
    put("saluran", near[HOME]); CHECK(joins() == WIFI_OK && flag("data/wifi-dekat")); work(); wifi_use_disc(false); put("saluran", near[OFFICE]); CHECK(joins() == WIFI_OK); WORK("mulai semua,alamat"); CHECK(in_file("dipakai.conf", "Rumah") == 0 && in_file("data/wifi-dekat", " 5180 0\n") == 1); wifi_use_disc(true);
    /* The same name twice, with two passwords: both are tried, as everywhere. */
    CHECK(wifi_save("52756d6168", "sandi lain")); put("saluran", "2437"); CHECK(joins() == WIFI_OK); work(); CHECK(joins() == WIFI_OK); WORK("mulai 2437,alamat"); CHECK(in_file("dipakai.conf", "network={") == 2 && in_file("dipakai.conf", "scan_freq=2437\n") == 2 && in_file("dipakai.conf", "4b616e746f72") == 0); wifi_forget("52756d6168");
    /* What is no such note is none. */
    put("saluran", near[HOME]); CHECK(joins() == WIFI_OK); s = read_file(at("data/wifi-dekat"), 100, NULL); CHECK(s && strlen(s) < 40); char odd[13][120]; snprintf(odd[0], 120, "%s", ""); snprintf(odd[1], 120, "entah"); snprintf(odd[2], 120, "1 2437 0\n"); int hash = s ? (int)strcspn(s, " ") : 0;
    static const char *const after[] = {" 99999 0\n", " -2437 0\n", "", " 2437x 0\n", " 2437 0\n\tpsk=\"lain\"\n}\n", " 2437\n", " 2437 11\n", " 2437 -1\n", " 2437 00\n", " 2437 0"}; for (int i = 0; i < 10; ++i) snprintf(odd[3 + i], 120, "%.*s%s", hash, s ? s : "", after[i]); free(s);
    work(); for (int i = 0; i < 13; ++i) { put("data/wifi-dekat", odd[i]); CHECK(joins() == WIFI_OK); WORK("mulai semua,alamat"); CHECK(in_file("data/wifi-dekat", " 2437 0\n") == 1, "%d", i); }
    /* It is on already, for the list of networks: then it reads the file anew, once, and that is the one for the known channel. */
    static wifi_net seen[8]; static atomic_bool never, soon; CHECK(wifi_scan(seen, 8, &never) == 4); CHECK(joins() == WIFI_OK); WORK("mulai semua,cari,ulang 2437,alamat"); CHECK(in_file("dipakai.conf", "network={") == 1);
    /* A wpa_supplicant that can't read such a file. */
    put("tolak-dekat", "1"); CHECK(joins() == WIFI_OK); WORK("mulai 2437,mulai semua,alamat"); unlink(at("tolak-dekat"));
    /* Nobody waits for it any more. */
    put("salah", "1"); pthread_t t; if (pthread_create(&t, NULL, calls_off, &soon)) exit(2); uint64_t from = now_ms(); CHECK(wifi_up(&soon) == WIFI_FAILED && now_ms() - from < 2500 && tidied(), "%d ms", (int)(now_ms() - from)); pthread_join(t, NULL); wifi_down(); CHECK(!flag("radio")); unlink(at("salah")); CHECK(in_file("data/wifi-dekat", " 2437 1\n") == 1); work(); /* 1: it couldn't read that file */
    /* A sleep that knows only whole seconds, with usleep and without. */
    put("detik-utuh", "1"); CHECK(joins() == WIFI_OK); WORK("mulai 2437,alamat"); put("usleep-saja", "1"); CHECK(joins() == WIFI_OK); CHECK(strstr(work(), "usleep")); unlink(at("usleep-saja")); unlink(at("detik-utuh"));
    /* As 1.6.0 and all up to 1.12.4 call it, while they bring this version in. And nothing that names a network comes out. */
    put("lama.conf", "ctrl_interface=/tmp/rimakata-wifi/ctrl\nupdate_config=0\n" "network={\n\tssid=\"Rumah\"\n\tpsk=\"sandi } rumah\"\n}\n"); work(); CHECK(run_script("src/wifi.sh", "up", at("lama.conf"), out, sizeof(out), 45000, NULL) == 0); WORK("mulai semua,alamat"); CHECK(!strstr(out, "Rumah") && !strstr(out, "00:11") && !strstr(out, "sandi"), "%s", out);
    CHECK(in_file("lama.conf", "sandi } rumah") == 1 && !flag("lama.conf.semua")); CHECK(run_script("src/wifi.sh", "up", at("lama.conf"), out, sizeof(out), 45000, NULL) == 0); WORK("-"); CHECK(run_script("src/wifi.sh", "down", at("lama.conf"), out, sizeof(out), 8000, NULL) == 0 && !flag("radio"));
    /* Why it can't be on is told too. */
    work(); put("rusak-sama-sekali", "1"); CHECK(joins() == WIFI_FAILED); WORK("mulai 2437,mulai semua"); unlink(at("rusak-sama-sekali")); put("orang-lain", "1"); CHECK(joins() == WIFI_FAILED); unlink(at("orang-lain")); WORK("-"); CHECK(joins() == WIFI_OK);
}

/* Looking there first is only worth it while it helps. It follows what was picked by hand, and it ends where nobody answers and where it only takes longer. */
static void wifi_first_where(const http_server *server)
{
    enum { MISSED = 1 }; static const char *const missed = "mulai 2437,lagi 2437,lagi 2437,ulang semua,alamat"; static atomic_bool never, off = true, soon[8]; char *body, *s; int rest, n; pthread_t t; wifi_net nets[8];
    http_server nobody = *server; nobody.port = "1"; /* nothing listens there */
    put("disc.conf", DISC_KNOWS); unlink(at("data/wifi.conf")); unlink(at("data/wifi-dekat")); wifi_init("src/wifi.sh", at("disc.conf")); CHECK(http_init() && wifi_save("4b616e746f72", "12345678"));
    /* Two of them are near, and the stronger one is joined. The other one, picked by hand, goes first from then on. */
    put("saluran", "2437 \"Rumah\"\n5180 4b616e746f72"); work(); CHECK(joins() == WIFI_OK); WORK("mulai semua,alamat"); CHECK(in_file("data/wifi-dekat", " 2437 0\n") == 1);
    wifi_first("4b616e746f72", 5180); for (int i = 0; i < 2; ++i) { CHECK(joins() == WIFI_OK); WORK("mulai 5180,alamat"); CHECK(in_file("dipakai.conf", "4b616e746f72") == 1 && in_file("dipakai.conf", "Rumah") == 0); }
    /* Nobody knows where the picked one is, or it isn't there any more, or a new one was saved: everywhere. */
    wifi_first("4b616e746f72", 0); CHECK(!flag("data/wifi-dekat")); CHECK(joins() == WIFI_OK); WORK("mulai semua,alamat");
    wifi_first("436166c3a9", 5200); CHECK(joins() == WIFI_OK); WORK("mulai 5200,lagi 5200,lagi 5200,ulang semua,alamat"); CHECK(in_file("data/wifi-dekat", " 2437 0\n") == 1);
    put("tanpa-frekuensi", "1"); wifi_first("4b616e746f72", 5200); CHECK(joins() == WIFI_OK); WORK("mulai 5200,lagi 5200,lagi 5200,ulang semua,alamat"); CHECK(!flag("data/wifi-dekat")); unlink(at("tanpa-frekuensi")); CHECK(joins() == WIFI_OK); WORK("mulai semua,alamat"); /* it can't tell where it is now, only that it wasn't there */
    CHECK(flag("data/wifi-dekat") && mkdir(at("data/wifi-dekat.tmp"), 0700) == 0); wifi_first("4b616e746f72", 5180); CHECK(!flag("data/wifi-dekat")); rmdir(at("data/wifi-dekat.tmp")); CHECK(joins() == WIFI_OK); WORK("mulai semua,alamat"); /* there is no room for the new note: then the old one doesn't send it elsewhere */
    CHECK(wifi_save("52756d61683235", "") && !flag("data/wifi-dekat")); wifi_forget("52756d61683235"); CHECK(joins() == WIFI_OK); WORK("mulai semua,alamat");
    /* It lets us in, but nobody answers from there: perhaps another one has the better way out. An answer, also after a failure, and a question that was called off say nothing of the kind. */
    CHECK(wifi_up(&never) == WIFI_OK && http_get(&nobody, "/x", &body, &rest, &never) < 0); wifi_down(); CHECK(!flag("data/wifi-dekat")); work();
    CHECK(wifi_up(&never) == WIFI_OK && http_get(&nobody, "/x", &body, &rest, &never) < 0 && http_get(server, "/get?track_name=Baru&duration=210", &body, &rest, &never) > 0); free(body); wifi_down(); CHECK(flag("data/wifi-dekat")); WORK("mulai semua,alamat");
    CHECK(wifi_up(&never) == WIFI_OK && http_get(&nobody, "/x", &body, &rest, &off) < 0); wifi_down(); CHECK(flag("data/wifi-dekat")); WORK("mulai 2437,alamat");
    /* Somebody was reached from there, so the way out is open, whoever stays silent after that. The next connection speaks for itself. */
    CHECK(wifi_up(&never) == WIFI_OK && http_get(server, "/get?track_name=Baru&duration=210", &body, &rest, &never) > 0); free(body); CHECK(http_get(&nobody, "/x", &body, &rest, &never) < 0); wifi_down(); CHECK(flag("data/wifi-dekat")); WORK("mulai 2437,alamat");
    CHECK(wifi_up(&never) == WIFI_OK && http_get(server, "/get?track_name=Putus&duration=210", &body, &rest, &never) == HTTP_UNHEARD); wifi_down(); CHECK(flag("data/wifi-dekat")); WORK("mulai 2437,alamat");
    CHECK(wifi_up(&never) == WIFI_OK && http_get(&nobody, "/x", &body, &rest, &never) < 0); wifi_down(); CHECK(!flag("data/wifi-dekat")); CHECK(joins() == WIFI_OK && flag("data/wifi-dekat")); work();
    /* Some routers take their time with the address. They are given that where the network was known to be as well, so nothing begins anew. */
    put("alamat-lambat", "7 5"); CHECK(joins() == WIFI_OK); WORK("mulai 2437,alamat"); unlink(at("alamat-lambat"));
    /* Found, and it is being let in: that is waited for a little longer, but not for ever. */
    put("lambat", "25 4WAY_HANDSHAKE"); CHECK(joins() == WIFI_OK); WORK("mulai 2437,alamat"); put("lambat", "9999 ASSOCIATING"); CHECK(joins() == WIFI_FAILED); WORK("mulai 2437,ulang semua"); CHECK(in_file("data/wifi-dekat", " 2437 0\n") == 1);
    /* Where it always takes longer, it is left out after two times, and tried again after eight more. */
    put("lambat", "25 SCANNING"); for (int i = 0; i < 6; ++i) {
        static const struct { const char *before, *work, *then; } turn[] = {{" 2437 0\n", NULL, " 2437 1\n"}, {NULL, NULL, " 2437 2\n"}, {NULL, "mulai semua,alamat", " 2437 3\n"}, {" 2437 9\n", "mulai semua,alamat", " 2437 10\n"}, {NULL, NULL, " 2437 2\n"}, {" 2437 10\n", "mulai 2437,alamat", " 2437 0\n"}};
        if (i == 5) unlink(at("lambat"));
        if (turn[i].before) { s = read_file(at("data/wifi-dekat"), 100, NULL); char row[120]; snprintf(row, sizeof(row), "%.*s%s", s ? (int)strcspn(s, " ") : 0, s ? s : "", turn[i].before); free(s); put("data/wifi-dekat", row); }
        CHECK(joins() == WIFI_OK); WORK(turn[i].work ? turn[i].work : missed); CHECK(in_file("data/wifi-dekat", turn[i].then) == 1, "%d", i); }
    /* One time among the others isn't held against it. */
    put("lambat", "25 SCANNING"); CHECK(joins() == WIFI_OK); WORK(missed); CHECK(in_file("data/wifi-dekat", " 2437 1\n") == MISSED); unlink(at("lambat")); CHECK(joins() == WIFI_OK); WORK("mulai 2437,alamat"); CHECK(in_file("data/wifi-dekat", " 2437 0\n") == 1);
    /* Some versions of wpa_supplicant number the networks on when they read the file again. Its place in the list tells which one it is. */
    put("nomor-lanjut", "1"); put("saluran", "2462 \"Rumah\""); CHECK(joins() == WIFI_OK); work(); CHECK(in_file("data/wifi-dekat", " 2462 0\n") == 1); CHECK(joins() == WIFI_OK); WORK("mulai 2462,alamat"); unlink(at("nomor-lanjut"));
    /* No address there, and none anywhere. */
    put("tanpa-alamat", "semua"); CHECK(joins() == WIFI_FAILED); WORK("mulai 2462,alamat,ulang semua,alamat"); CHECK(!flag("data/wifi-dekat")); unlink(at("tanpa-alamat"));
    /* Called off, it takes a moment to end. What comes next waits for that, and doesn't take it for somebody else's. */
    put("lama-mati", "0.6"); put("salah", "1"); put("cari-lama", "1.5"); for (int i = 0; i < 2; ++i) { if (pthread_create(&t, NULL, calls_off, &soon[i])) exit(2); CHECK(i ? wifi_scan(nets, 8, &soon[i]) < 0 : wifi_up(&soon[i]) == WIFI_FAILED); pthread_join(t, NULL); CHECK(tidied()); if (!i) unlink(at("salah")); work(); CHECK(wifi_up(&never) == WIFI_OK, "%d", i); WORK("mulai semua,alamat"); wifi_down(); unlink(at("data/wifi-dekat")); } unlink(at("lama-mati")); unlink(at("cari-lama"));
    /* Called off while the radio is only just being switched on: it doesn't stay on for nobody. But somebody else's isn't switched off. */
    put("antena-lama", "1.5"); for (int i = 2; i < 5; ++i) { if (pthread_create(&t, NULL, calls_off, &soon[i])) exit(2); CHECK(i == 2 ? wifi_up(&soon[i]) == WIFI_FAILED : wifi_scan(nets, 8, &soon[i]) < 0); pthread_join(t, NULL); CHECK(flag("antena") && tidied()); if (i == 4) put("orang-lain", "1"); wifi_down(); CHECK(flag("antena") == (i == 4), "%d", i); } unlink(at("orang-lain")); unlink(at("antena-lama")); CHECK(joins() == WIFI_OK); unlink(at("data/wifi-dekat"));
    /* Connected, and somebody opens the list and leaves it again at once: that ends the look, and not the connection. */
    CHECK(wifi_up(&never) == WIFI_OK); work(); put("cari-lama", "1.5"); if (pthread_create(&t, NULL, calls_off, &soon[5])) exit(2); CHECK(wifi_scan(nets, 8, &soon[5]) < 0); pthread_join(t, NULL); unlink(at("cari-lama")); CHECK(wifi_scan(nets, 8, &never) == 4 && flag("ip")); WORK("cari,cari"); wifi_down(); CHECK(!flag("antena")); unlink(at("data/wifi-dekat"));
    /* Called off at its very end, with what was on for the list: the network that is picked now isn't passed over because there is an address already. */
    put("saluran", "2462 \"Rumah\"\n5180 4b616e746f72"); CHECK(wifi_scan(nets, 8, &never) == 4); put("akhir-lama", "3"); if (pthread_create(&t, NULL, calls_off_late, &soon[6])) exit(2); CHECK(wifi_up(&soon[6]) == WIFI_FAILED); pthread_join(t, NULL); unlink(at("akhir-lama")); CHECK(flag("ip")); work();
    wifi_first("4b616e746f72", 5180); CHECK(wifi_up(&never) == WIFI_OK); s = (char *)work(); CHECK(strstr(s, "5180,alamat"), "%s", s); CHECK(in_file("dipakai.conf", "4b616e746f72") == 1 && in_file("dipakai.conf", "Rumah") == 0); wifi_down(); unlink(at("data/wifi-dekat"));
    /* The number of an earlier one is left behind, and somebody else has it by now: that one isn't ended, also when this is called off before there is a new number. */
    pid_t other = fork(); if (!other) { pause(); _exit(0); } char number[20]; snprintf(number, sizeof(number), "%d\n", (int)other); CHECK(write_file("/tmp/rimakata-wifi/pid", number, strlen(number))); put("antena-lama", "1.5"); if (pthread_create(&t, NULL, calls_off, &soon[7])) exit(2); CHECK(wifi_up(&soon[7]) == WIFI_FAILED); pthread_join(t, NULL); wifi_down(); unlink(at("antena-lama")); usleep(50000);
    CHECK(waitpid(other, NULL, WNOHANG) == 0 && !flag("antena")); kill(other, SIGKILL); waitpid(other, NULL, 0); CHECK(joins() == WIFI_OK); unlink(at("data/wifi-dekat"));
    /* The same from the page with the networks: the one that is tapped there, and not the stronger one. Right after the list, and later as well. */
    CHECK(wifi_save("415c42", "12345678")); put("saluran", "2412 \"Rumah\"\n5180 415c42"); CHECK(joins() == WIFI_OK && in_file("data/wifi-dekat", " 2412 0\n") == 1); http_free(); lyrics_start(NULL, server, server); lyrics_scan(); for (int i = 0; i < 2000 && lyrics_scan_result(nets, 8, &n) == SCAN_BUSY; ++i) usleep(5000);
    int which = -1; for (int i = 0; i < n; ++i) if (!strcmp(nets[i].hex, "415c42")) which = i; CHECK(which >= 0 && nets[which].saved && nets[which].mhz == 5180); work(); CHECK(lyrics_join("415c42", NULL)); lyrics_rest(); CHECK(ask1(make("Baru", "Band", "Album", 210000), true, true, &n) == LYR_READY);
    for (int i = 0; i < 400 && flag("radio"); ++i) usleep(5000); const char *w = work(); CHECK(strlen(w) == 17 && !strcmp(w + 6, "5180,alamat"), "%s", w); CHECK(in_file("dipakai.conf", "415c42") == 1 && in_file("dipakai.conf", "Rumah") == 0 && in_file("data/wifi-dekat", " 5180 0\n") == 1);
    CHECK(ask1(make("Lanjut", "Band", "Album", 210000), true, true, &n) == LYR_READY); for (int i = 0; i < 400 && flag("radio"); ++i) usleep(5000); WORK("mulai 5180,alamat"); lyrics_stop();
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
    if (argc > 4 && !strncmp(argv[4], "wifi", 4)) {
        int second = argv[4][4] == '2'; if (second) wifi_first_where(&server); else wifi_near(); guard_stop(); char *s = read_file(at("app/jejak.txt"), 1 << 18, NULL); CHECK(s != NULL); if (!s) return 1;
        static const char *const told[] = {"wifi: on in ", " ms: radio ", ", joined ", ", address ", ", signal -55", ", where it was", ", not where it was", "wifi: called off after "}, *const own[2][3] = {{", signal -82", ", wpa_supplicant stopped by itself", ", another program has it"}, {"wifi: looking called off after ", ", joined but no address", "wifi: 4 networks in "}}, *const never[] = {"Rumah", "Kantor", "4b616e", "52756d", "415c", "sandi", "00:11"};
        for (size_t i = 0; i < ARRAY_LEN(told); ++i) CHECK(strstr(s, told[i]), "tidak ada: %s", told[i]); for (size_t i = 0; i < 3; ++i) CHECK(strstr(s, own[second][i]), "tidak ada: %s", own[second][i]); for (size_t i = 0; i < ARRAY_LEN(never); ++i) CHECK(!strstr(s, never[i]), "ada: %s", never[i]);
        free(s); free(ca); return CHECK_DONE(argv[4]);
    }
    if (argc > 4 && !strncmp(argv[4], "terjemah", 8)) {
        wifi_init(at("wifi.sh"), ""); CHECK(wifi_save("52756d6168", "rahasia123")); many_server = server; many_spare = spare; translator = (http_server){"localhost", argv[2], "/terjemah", ca}; lyrics_start(NULL, &server, &spare); translate_start(&translator, NULL);
        test_settle_ms = 50; switch (argv[4][8]) { case '5': test_translate_calm(&server, &spare); break; case 0: test_translate(&server, &spare); break; case '2': test_translate_share(&server, &spare); break; case '3': test_translate_trouble(&server, &spare); break; default: test_translate_order(); }
        lyrics_stop(); translate_stop(); guard_stop(); free(ca); char *s = read_file(at("app/jejak.txt"), 1 << 18, NULL); CHECK(s && strstr(s, "translation: ") && !strstr(s, "kettle") && !strstr(s, "Arti") && !strstr(s, "The ")); free(s); /* no words of a song are in the trace */
        return CHECK_DONE(argv[4]);
    }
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
    { extern const char rk_roots[]; extern const size_t rk_roots_size; mbedtls_x509_crt all; mbedtls_x509_crt_init(&all); CHECK(mbedtls_x509_crt_parse(&all, (const unsigned char *)rk_roots, rk_roots_size) == 0); /* who stands behind the services: LRCLIB, GitHub, MyMemory */
      static const char *const behind[] = {"CN=ISRG Root X1", "CN=GTS Root R4", "CN=USERTrust ECC Certification Authority", "CN=DigiCert Global Root G2", "CN=Amazon Root CA 1", "CN=Starfield Services Root Certificate Authority - G2"}; for (size_t i = 0; i < ARRAY_LEN(behind); ++i) { bool there = false; for (const mbedtls_x509_crt *c = &all; c; c = c->next) { char name[300] = ""; mbedtls_x509_dn_gets(name, sizeof(name), &c->subject); there = there || strstr(name, behind[i]); } CHECK(there, "%s", behind[i]); } mbedtls_x509_crt_free(&all); }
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
    unlink(at("salah")); unlink(at("dipakai.conf")); unlink(at("data/wifi-dekat")); /* looked for everywhere, as the first time */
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
    static const char *const told[] = {"wifi: 4 networks in ", "wifi: on in ", "wifi: no connection after ", "ms, 8 networks near, SCANNING", "ms, joined but no address", "wifi: looking called off after ", "wifi: off", "lyrics: found after ", "lyrics: not there, after ", "lyrics: no answer, after ", "lyrics: instrumental, after "}, *const never[] = {"wifi: no list", "Rumah", "Kantor", "4b616e", "52756d", "sandi", "Caf", "Band", "Baru", "Lanjut", "rahasia", "tepat", "localhost"};
    for (size_t i = 0; i < ARRAY_LEN(told); ++i) CHECK(strstr(trace, told[i]), "tidak ada: %s", told[i]); for (size_t i = 0; i < ARRAY_LEN(never); ++i) CHECK(!strstr(trace, never[i]), "ada: %s", never[i]);
    free(trace); return CHECK_DONE("lirik dan jaringan");
}
