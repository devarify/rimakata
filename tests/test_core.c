/* lrc, util, store and library, with damaged input on purpose. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include "cell.h"
#include "check.h"
#include "eq.h"
#include "fake_song.h"
#include "library.h"
#include "lists.h"
#include "lrc.h"
#include "queue.h"
#include "search.h"
#include "stock.h"
#include "store.h"
#include "tags.h"
#include "text.h"
#include "util.h"

static lrc *parse(const char *t) { return lrc_parse(t, strlen(t)); }
static lrc *words(const char *t) { return lrc_words(t, strlen(t)); }

static void test_lrc(void)
{
    lrc *l = parse("[ti:x]\n[00:01.50]satu\r\n[00:03.5]dua\r[00:02]tengah\n[01:00.123]akhir");
    CHECK(l && l->count == 4);
    CHECK(l->lines[0].at_ms == 1500 && !strcmp(l->lines[0].text, "satu"));
    CHECK(l->lines[1].at_ms == 2000 && l->lines[2].at_ms == 3500 && l->lines[3].at_ms == 60123);
    CHECK(lrc_index(l, 0) == -1 && lrc_index(l, 1499) == -1 && lrc_index(l, 1500) == 0 && lrc_index(l, 999999) == 3);
    lrc_free(l);
    l = parse("[00:05.00][00:01.00] reff \n[offset:+500]\n[00:09:50]x <00:09.60>kata <3");
    CHECK(l && l->count == 3 && l->lines[0].at_ms == 500 && l->lines[1].at_ms == 4500 && !strcmp(l->lines[0].text, "reff"));
    CHECK(l && l->lines[2].at_ms == 9000 && !strcmp(l->lines[2].text, "x kata <3"));
    lrc_free(l);
    l = parse("\xEF\xBB\xBF[00:01.00]\xE4\xBD\xA0\xE5\xA5\xBD\n[00:02.00]rusak \xFF\xC3");
    CHECK(l && !strcmp(l->lines[0].text, "\xE4\xBD\xA0\xE5\xA5\xBD") && !strcmp(l->lines[1].text, "rusak ??"));
    lrc_free(l);
    static const char u16[] = "\xFF\xFE[\0" "0\0" "0\0:\0" "0\0" "1\0]\0A\0\xE9\0";
    l = lrc_parse(u16, sizeof(u16) - 1);
    CHECK(l && l->count == 1 && !strcmp(l->lines[0].text, "A\xC3\xA9"));
    lrc_free(l);
    l = parse("[00:01.00]\n[00:02.00]b"); /* an empty line is an instrumental break */
    CHECK(l && l->count == 2 && !l->lines[0].text[0]);
    lrc_free(l);
    const char *none[] = {"", "tanpa waktu", "[", "[00", "[00:", "[00:99.00]x", "[ab:cd]x", "[00:01.00", "[-1:00]x", "\xFF\xFE", "\xFF\xFE[", "[offset:99999999999999999999]"};
    for (size_t i = 0; i < ARRAY_LEN(none); ++i)
        CHECK(!parse(none[i]), "'%s'", none[i]);
    CHECK(!lrc_parse(NULL, 5) && lrc_index(NULL, 5) == -1);
    /* Random damage must never crash; the sanitizers watch. */
    const char seed[] = "[00:01.50]satu <00:02.00>dua\n[offset:-300]\n[00:03.00][00:04.00]tiga\xE4\xBD\xA0\n";
    srand(7);
    for (int i = 0; i < 40000; ++i) {
        size_t n = (size_t)rand() % sizeof(seed);
        char *b = malloc(n + 1); /* exact size, so over-reads show */
        memcpy(b, seed, n);
        for (int k = 0; k < 4 && n; ++k)
            b[(size_t)rand() % n] = (char)rand();
        l = lrc_parse(b, n);
        for (int k = 1; l && k < l->count; ++k)
            if (l->lines[k - 1].at_ms > l->lines[k].at_ms) abort();
        lrc_free(l);
        free(b);
    }
    char *big = malloc(6000 * 12 + 1), *p = big;
    for (int i = 0; i < 6000; ++i)
        p += sprintf(p, "[%02d:%02d.00]x\n", i / 60, i % 60);
    l = parse(big);
    CHECK(l && l->count == 5000);
    lrc_free(l);
    free(big);
}

/* Words without times: to be read, and only when they can be a song's words. */
static void test_words(void)
{
    lrc *l = words("[ar:Band]\r\n[by: x]\r\n\r\nsatu\r\n  dua  \r\n\r\n\r\n[Chorus]\r\ntiga?\r\n[Verse 2: Ani]\r\n\r\n");
    CHECK(l && l->plain && l->count == 6, "%d", l ? l->count : -1); /* one empty line between verses, none at the ends */
    const char *is[] = {"satu", "dua", "", "[Chorus]", "tiga?", "[Verse 2: Ani]"};
    for (int i = 0; l && i < l->count; ++i) CHECK(!strcmp(l->lines[i].text, is[i]) && l->lines[i].at_ms == 0, "%d '%s'", i, l->lines[i].text);
    CHECK(lrc_index(l, 0) == -1 && lrc_index(l, 99999) == -1);
    lrc *same = words("satu\ndua\n\n[Chorus]\ntiga?\n[Verse 2: Ani]"), *other = words("satu\ndua\n\n[Chorus]\ntiga!\n[Verse 2: Ani]");
    CHECK(lrc_equal(l, same) && !lrc_equal(l, other) && !lrc_equal(l, NULL) && !lrc_equal(NULL, NULL)); lrc_free(l); lrc_free(same); lrc_free(other);
    l = words("satu\rdua\rtiga"); CHECK(l && l->count == 3); lrc_free(l);
    /* Every line at the same time is no timing at all; two lines can be a coincidence. */
    l = parse("[00:00.00]satu\n[00:00.00]dua\n[00:00.00]tiga"); CHECK(l && l->plain && l->count == 3 && !strcmp(l->lines[2].text, "tiga") && lrc_index(l, 5000) == -1); lrc_free(l);
    l = parse("[00:01.00]satu\n[00:01.00]dua"); CHECK(l && !l->plain); lrc_free(l);
    l = parse("[00:01.00]satu\n[00:01.00]dua\n[00:02.00]tiga"); CHECK(l && !l->plain && lrc_index(l, 1500) == 1); lrc_free(l);
    const char *none[] = {"", "\n\n\n", "www.contoh.com", "beli kabel, kartu TF, baterai", "satu\ndua", "[ar:Band]\n[ti:Judul]\n[al:Album]\n[by:Seseorang]", "\xFF\xFE\x01", "\x01\x02\n\x03\n\x04\n\x05"};
    for (size_t i = 0; i < ARRAY_LEN(none); ++i) CHECK(!words(none[i]), "'%s'", none[i]);
    CHECK(!lrc_words(NULL, 5));
    /* Another alphabet's bytes come out as rows of question marks: that is of no use. A stray one is. */
    CHECK(!words("\xC4\xE3\xBA\xC3\xCA\xC0\xBD\xE7\n\xC4\xE3\xBA\xC3\xCA\xC0\xBD\xE7\n\xC4\xE3\xBA\xC3\xCA\xC0\xBD\xE7"));
    l = words("caf\xE9 di sudut jalan yang basah\nmalam ini milik kita berdua saja\npulanglah pelan-pelan"); CHECK(l && l->count == 3 && strchr(l->lines[0].text, '?')); lrc_free(l);
    /* A whole page without line ends is cut between words, and letters stay whole when there are no spaces. */
    char page[2400]; size_t n = 0; for (int i = 0; n < 2000; ++i) n += (size_t)sprintf(page + n, "kata%d ", i);
    l = words(page); size_t all = 0; for (int i = 0; l && i < l->count; ++i) { all += strlen(l->lines[i].text) + 1; CHECK(!strncmp(l->lines[i].text, "kata", 4) && strlen(l->lines[i].text) < 400); } CHECK(l && l->count >= 5 && all == n, "%d %zu %zu", l ? l->count : -1, all, n); lrc_free(l);
    for (n = 0; n < 1998; n += 3) memcpy(page + n, "\xE4\xBD\xA0", 4);
    l = words(page); all = 0; for (int i = 0; l && i < l->count; ++i) { all += strlen(l->lines[i].text); CHECK(strlen(l->lines[i].text) % 3 == 0 && !strchr(l->lines[i].text, '?')); } CHECK(l && all == n, "%zu %zu", all, n); lrc_free(l);
    /* Random damage must never crash; the sanitizers watch. */
    const char seed[] = "[ar:x]\r\nsatu dua\n\ntiga\xE4\xBD\xA0\r[Chorus]\nempat lima enam tujuh\n\n\ndelapan\n[by:";
    srand(9);
    for (int i = 0; i < 40000; ++i) {
        size_t m = (size_t)rand() % sizeof(seed); char *b = malloc(m + 1); memcpy(b, seed, m);
        for (int k = 0; k < 4 && m; ++k) b[(size_t)rand() % m] = (char)rand();
        l = lrc_words(b, m); if (l && (!l->plain || l->count < 1 || !*l->lines[0].text || !*l->lines[l->count - 1].text)) abort(); lrc_free(l); free(b);
    }
    for (int i = 0; i < 300; ++i) { size_t m = 300 + (size_t)rand() % 9000; char *b = malloc(m); for (size_t k = 0; k < m; ++k) b[k] = (char)(rand() % (i % 3 ? 256 : 128) | (i % 5 ? 0 : 0x80)); lrc_free(lrc_words(b, m)); free(b); }
    char *big = malloc(6000 * 3 + 1), *p = big; for (int i = 0; i < 6000; ++i) p += sprintf(p, "x\n%s", i % 2 ? "\n" : ""); l = words(big); CHECK(l && l->count > 4990 && l->count <= 5000, "%d", l ? l->count : -1); lrc_free(l); free(big);
}

static void test_text(void)
{
    char out[6];
    text_clean(out, sizeof(out), "  a\tb\xE4\xBD\xA0");
    CHECK(!strcmp(out, "a b"), "'%s'", out); /* never cuts a character in half */
    text_clean(out, sizeof(out), NULL);
    CHECK(!out[0]);
    char s[20];
    path_stem(s, sizeof(s), "/a.b/lagu");
    CHECK(!strcmp(s, "/a.b/lagu"));
    path_stem(s, sizeof(s), "/a/.x");
    CHECK(!strcmp(s, "/a/.x"));
    CHECK(library_is_audio("a.FLAC") && !library_is_audio("._a.flac") && !library_is_audio("a.dsf") && !library_is_audio("flac"));
}

static void put(const char *dir, const char *name, const char *text)
{
    char p[600];
    snprintf(p, sizeof(p), "%s/%s", dir, name);
    CHECK(!strncmp(text, "FAKE", 4) ? fake_song(p, text) : write_file(p, text, strlen(text)));
}

static void test_language(void)
{
    CHECK(text_system(0) == LANG_HANS && text_system(1) == LANG_HANT && text_system(2) == LANG_EN);
    for (int i = 3; i < 10; ++i) CHECK(text_system(i) == LANG_EN, "%d", i); /* languages that are not here yet */
    CHECK(text_system(100) == -1 && text_system(-1) == -1);
    for (int l = 0; l < LANG_COUNT; ++l) { /* no language misses a word */
        text_set((language)l);
        for (int i = 0; i < M_SEARCHING; ++i) CHECK(text(i) && text(i)[0], "%d %d", l, i);
    }
    text_set(LANG_ID);
}

/* Rimakata's own presets: each does something, and none is ever louder than the song. */
static void test_presets(int from, int to)
{
    eq_curve c;
    static int32_t out[48000 * 2];
    static const unsigned int rates[] = {44100, 48000, 96000, 192000};
    for (int p = from; p <= to; ++p) for (int k = 0; k < 4; ++k) {
        double low = 9, high = 0;
        CHECK(eq_preset(p, &c)); eq_set(&c); eq_rate(rates[k]);
        for (double hz = 25; hz < 19000; hz *= 1.19) { /* a tone of each height, after it settled */
            double most = 0; int n = (int)rates[k] / 5; n = n > 48000 ? 48000 : n;
            for (int i = 0; i < n; ++i) out[i * 2] = out[i * 2 + 1] = (int32_t)(sin(2 * M_PI * hz * i / rates[k]) * 1e9);
            eq_reset(); eq_run(out, (unsigned int)n); for (int i = n / 2; i < n; ++i) most = fmax(most, fabs((double)out[i * 2]) / 1e9);
            low = fmin(low, most); high = fmax(high, most);
        }
        CHECK(high < 1.012 && high > 0.7 && low < 0.8, "preset %d, %u Hz: %.3f sampai %.3f", p, rates[k], low, high);
    }
    eq_set(NULL);
}

static void test_equalizer(void)
{
    eq_curve c = {.preamp = -3, .count = 3, .bands = {{1000, 6, 0.7}, {100, 0, 0.7}, {40000, 6, 0.7}}};
    static int32_t in[48000 * 2], out[48000 * 2];
    double want[2] = {pow(10, 3 / 20.0), pow(10, -3 / 20.0)}; /* in the middle of the band, and far below it */
    for (int k = 0; k < 2; ++k) {
        double hz = k ? 20 : 1000, a = 0, b = 0;
        for (int i = 0; i < 48000; ++i) in[i * 2] = in[i * 2 + 1] = (int32_t)(sin(2 * M_PI * hz * i / 48000) * 500e6);
        memcpy(out, in, sizeof(in));
        eq_set(&c); eq_rate(48000);
        for (int i = 0; i < 48000; i += 480) eq_run(out + i * 2, 480);
        for (int i = 24000; i < 48000; ++i) a = fmax(a, fabs((double)in[i * 2])), b = fmax(b, fabs((double)out[i * 2 + 1]));
        CHECK(fabs(b / a - want[k]) < 0.02, "%g Hz: %g, seharusnya %g", hz, b / a, want[k]);
    }
    for (int i = 0; i < 96000; ++i) in[i] = i / 48 % 2 ? INT32_MAX : INT32_MIN; /* too loud never wraps round */
    memcpy(out, in, sizeof(in)); c.preamp = 12; eq_set(&c); eq_rate(48000); eq_run(out, 48000);
    int wrong = 0; for (int i = 4800; i < 96000; ++i) wrong += (in[i] > 0) != (out[i] > 0) && i / 48 % 2 == (i - 6) / 48 % 2;
    CHECK(!wrong, "%d", wrong);
    memcpy(out, in, sizeof(in)); eq_set(NULL); eq_rate(48000); eq_run(out, 48000);
    CHECK(!memcmp(in, out, sizeof(in)));
    c = (eq_curve){.count = 2, .bands = {{100, 0, 1}, {0, 5, 0}}}; eq_set(&c); eq_rate(44100); eq_run(out, 48000);
    CHECK(!memcmp(in, out, sizeof(in))); /* flat or senseless: untouched */
    CHECK(!eq_preset(0, &c) && !eq_preset(11, &c) && !eq_preset(-1, &c));
    /* Another curve in the middle of a song: no jump between two samples that the song doesn't have itself. */
    eq_set(NULL); eq_rate(48000); double step = 0, own = 2 * M_PI * 200 / 48000 * 1e9;
    for (int i = 0; i < 48000; ++i) out[i * 2] = out[i * 2 + 1] = (int32_t)(sin(2 * M_PI * 200 * i / 48000) * 1e9);
    for (int i = 0, p = 0; i < 48000; i += 480) { if (i % 4800 == 0) { if (p) eq_preset(p, &c); eq_set(p ? &c : NULL); p = (p + 3) % 11; } eq_run(out + i * 2, 480); }
    for (int i = 1; i < 48000; ++i) step = fmax(step, fabs((double)out[i * 2] - out[i * 2 - 2]));
    CHECK(step < own * 1.25, "loncatan %.0f, lagunya sendiri %.0f", step, own);
    eq_set(NULL);
}

static bool holds(const char *path, const char *what)
{
    char *data = read_file(path, 100000, NULL);
    bool ok = data && strstr(data, what);
    free(data);
    return ok;
}

/* The databases of the Disc's own player, as far as their shape is known. */
static void test_stock(const char *root)
{
    char d[300], m[300], cmd[1200], a[400], b[400], c[500], s[2000];
    snprintf(d, sizeof(d), "%s/disc", root), make_dirs(d);
    snprintf(m, sizeof(m), "%s/m", root);
    snprintf(a, sizeof(a), "%s/sysconfig.db", d);
    snprintf(b, sizeof(b), "%s/song.db", d);
    snprintf(cmd, sizeof(cmd), "python3 -I tests/make_stock.py '%s' '%s'", d, m);
    CHECK(system(cmd) == 0);
    CHECK(stock_load(a) && stock_number("EQ_TYPE", -1) == 11 && stock_number("BALANCE_VOL", 0) == 0x104);
    CHECK(stock_number("TIDAK_ADA", 7) == 7 && stock_number("WIFI_NAME", 5) == 5 && stock_number("TYPE", 9) == 9);
    stock_describe(s, sizeof(s));
    CHECK(strstr(s, "EQ_TYPE=11") && !strstr(s, "rahasia") && !strstr(s, "WIFI"), "%s", s);
    stock_describe(s, 10);
    CHECK(strlen(s) < 10);
    static eq_curve all[21];
    stock_curves("/tidak/ada", all); for (int i = 0; i < 21; ++i) CHECK(!all[i].count);
    stock_curves(b, all); eq_curve e = all[11];
    CHECK(e.preamp == -3 && e.count == 10 && e.bands[5].hz == 1000 && e.bands[5].gain == 6 && fabs(e.bands[5].q - 0.7) < 1e-9);
    e = all[12]; CHECK(!all[1].count && !all[13].count && !all[20].count);
    CHECK(e.count == 1 && e.preamp == 0 && e.bands[0].gain <= 24 && e.bands[0].q >= 0.1); /* damaged: what is left of it is harmless */
    snprintf(c, sizeof(c), "%s/dari", d);
    stock_export(b, c);
    snprintf(cmd, sizeof(cmd), "%s/Disukai.m3u8", c); CHECK(holds(cmd, "Senja/02 Lantai Dua.flac\n"));
    snprintf(cmd, sizeof(cmd), "%s/Perjalanan.m3u8", c); CHECK(holds(cmd, "Teduh/01 Pasang.flac\n") && holds(cmd, "02 Debu"));
    snprintf(cmd, sizeof(cmd), "%s/jahat.m3u8", d); CHECK(!file_exists(cmd)); /* a name can't lead out of the folder */
    snprintf(cmd, sizeof(cmd), "python3 -I -c \"import sqlite3; d = sqlite3.connect('%s'); d.execute('DELETE FROM PLAYLIST_INFO WHERE ID = 1'); d.commit()\"", b);
    CHECK(system(cmd) == 0);
    stock_export(b, c);
    snprintf(cmd, sizeof(cmd), "%s/Perjalanan.m3u8", c); CHECK(!file_exists(cmd));
    write_file(a, "rusak", 5); write_file(b, "rusak", 5);
    CHECK(!stock_load(a) && stock_number("EQ_TYPE", 3) == 3); stock_curves(b, all); CHECK(!all[11].count);
    CHECK(!stock_load("/tidak/ada") && !stock_load(""));
    stock_export(b, c);
    stock_export("/tidak/ada", c);
}

static void test_queue(void)
{
    int t[6] = {10, 11, 12, 13, 14, 15};
    queue_clear();
    queue_set_repeat(REPEAT_OFF);
    CHECK(queue_step(1, false) == -1 && queue_current() == -1 && queue_peek(1) == -1 && !queue_jump(0) && !queue_set(t, 0, 0));
    CHECK(queue_insert(5) && queue_current() == 5 && queue_step(1, true) == -1);
    CHECK(queue_set(t, 6, 4) && queue_current() == 14 && queue_step(1, true) == 15 && queue_step(1, true) == -1 && queue_current() == 15);
    CHECK(queue_step(1, false) == 10 && queue_step(-1, false) == 15); /* by hand it goes round */
    queue_set_repeat(REPEAT_ALL); CHECK(queue_step(1, true) == 10);
    queue_set_repeat(REPEAT_ONE); CHECK(queue_step(1, true) == 10 && queue_step(1, false) == 11);
    queue_set_repeat(REPEAT_OFF);
    CHECK(queue_insert(99) && queue_peek(1) == 99 && queue_count() == 7);
    for (int round = 0; round < 50; ++round) { /* shuffled: the current song goes on, every song comes once, and back in order after */
        CHECK(queue_set(t, 6, round % 6));
        queue_set_shuffle(true);
        CHECK(queue_current() == 10 + round % 6);
        int seen = 1 << (queue_current() - 10);
        while (queue_step(1, true) >= 0) { CHECK(!(seen & 1 << (queue_current() - 10))); seen |= 1 << (queue_current() - 10); }
        CHECK(seen == 63);
        int now = queue_current();
        queue_set_shuffle(false);
        CHECK(queue_current() == now && queue_at() == now - 10 && queue_track(0) == 10 && queue_track(5) == 15);
    }
    /* What comes next is told without going there. */
    queue_set(t, 6, 4); CHECK(queue_next() == 15 && queue_current() == 14); queue_step(1, true); CHECK(queue_next() == -1); queue_set_repeat(REPEAT_ALL); CHECK(queue_next() == 10); queue_set_repeat(REPEAT_ONE); CHECK(queue_next() == 15); queue_set_repeat(REPEAT_OFF);
    CHECK(queue_append(77) && queue_next() == 77 && queue_count() == 7 && queue_step(1, true) == 77 && queue_next() == -1);
    queue_set_shuffle(true); CHECK(queue_append(78)); queue_set_shuffle(false); CHECK(queue_track(6) == 77 && queue_track(7) == 78 && queue_current() == 77);
    queue_clear(); CHECK(queue_next() == -1 && queue_append(5) && queue_current() == 5 && queue_next() == -1); queue_clear();
    int fresh[16]; for (int i = 0; i < 16; ++i) fresh[i] = i % 2 ? -1 : i / 2; /* half of the songs left the card */
    queue_set(t, 6, 2); CHECK(queue_renumber(fresh, 16) == 6 && queue_count() == 3 && queue_current() == 6);
    queue_set(t, 6, 5); CHECK(queue_renumber(fresh, 16) == -1);
    if (queue_count()) CHECK(queue_at() < queue_count() && queue_current() >= 0);
    queue_set(t, 6, 0); CHECK(queue_renumber(fresh, 0) == -1 && queue_count() == 0 && queue_current() == -1);
    /* Two of them left the card, then others were added: each has a place of its own. Only the added ones that didn't play yet can be dropped. */
    int some[200]; for (int i = 0; i < 200; ++i) some[i] = i < 10 ? -1 : i == 10 ? 0 : i < 13 ? -1 : i < 16 ? i - 12 : i;
    queue_set(t, 6, 5); CHECK(queue_renumber(some, 200) == 3 && queue_count() == 4 && queue_append(100) && queue_append(101) && queue_append(102) && !queue_added());
    queue_set_shuffle(true); queue_set_shuffle(false); CHECK(queue_current() == 3 && queue_at() == 3 && queue_track(0) == 0 && queue_track(4) == 100 && queue_track(6) == 102, "%d di %d", queue_current(), queue_at());
    CHECK(queue_step(1, true) == 100 && queue_added()); for (int i = 0; i < 200; ++i) some[i] = i; CHECK(queue_renumber(some, 200) == 100 && queue_added()); CHECK(queue_insert(50)); queue_drop_added(); CHECK(queue_count() == 6 && queue_current() == 100 && queue_next() == 50 && queue_step(1, true) == 50 && !queue_added() && queue_next() == -1);
    queue_drop_added(); CHECK(queue_count() == 6 && queue_at() == 5); queue_clear(); queue_drop_added(); CHECK(queue_count() == 0 && !queue_added() && queue_current() == -1);
    queue_clear();
}

static track named(char *title, char *artist, char *album) { return (track){.path = "", .title = title, .artist = artist, .album = album, .album_artist = "", .genre = ""}; }
/* The songs found, as their numbers in a row; "-" for none. */
static const char *found(const library *lib, const char *what)
{
    static char s[4][200]; static int k; k = (k + 1) % 4; int n, *t = search_songs(lib, what, &n); strcpy(s[k], n ? "" : "-");
    CHECK((n > 0) == (t != NULL)); for (int i = 0; i < n && i < 40; ++i) sprintf(s[k] + strlen(s[k]), "%s%d", i ? " " : "", t[i]); free(t); return s[k];
}
#define FOUND(what, want) do { const char *f = found(&lib, what); CHECK(!strcmp(f, want), "%s: %s, seharusnya %s", what, f, want); } while (0)
static void test_search(void)
{
    track t[] = {named("Dan", "Sheila On 7", "Kisah Klasik"), named("Sephia", "Sheila On 7", "Kisah Klasik"), named("Halo", "Beyonc\u00e9", "I Am... Sasha Fierce"), named("Don\u2019t Stop Me Now", "Queen", "Jazz"),
                 named("T.N.T.", "AC/DC", "High Voltage"), named("Klasik", "Kahitna", "Cerita"), named("???", "Tanpa", ""), named("", "", ""), named("\u5468\u6770\u4f26", "\u5468", "\u53f6"), named("Cerita Cinta (feat. Raisa)", "Kahitna & Teman", "Cerita"),
                 named("Ho\u0302m Nay", "S\u01a1n Tu\u0300ng", "Ti\u1ebfng Vi\u1ec7t"), named("Hopp\u00edpolla", "Sigur Ro\u0301s", "")}; /* accents as one letter, or as a sign after it */
    library lib = {.track_count = (int)ARRAY_LEN(t), .tracks = t};
    FOUND("sheila", "0 1"); FOUND("sheilaon7", "0 1"); FOUND("SHEILA on 7", "0 1"); FOUND("on sheila", "0 1"); FOUND("dan", "0"); FOUND("dan 7", "0"); FOUND("beyonce", "2"); FOUND("dont stop", "3"); FOUND("don't", "3");
    FOUND("acdc", "4"); FOUND("ac dc", "4"); FOUND("tnt", "4"); FOUND("raisa", "9"); FOUND("kahitna and", "9"); FOUND("kahitna &", "9"); FOUND("iam", "2");
    FOUND("klasik", "5 0 1"); /* a title before an album */ FOUND("cerita", "9 5"); FOUND("erita", "9 5"); /* also in the middle of a word */ FOUND("\u5468", "8"); FOUND("???", "6");
    FOUND("", "-"); FOUND("   ", "-"); FOUND("zzz", "-"); FOUND("sheila zzz", "-"); FOUND("ros", "11"); FOUND("r\u00f3s", "11"); FOUND("hoppi", "11"); FOUND("hom nay", "10"); FOUND("son tung", "10"); FOUND("tieng viet", "10");
    char flat[60]; text_plain(flat, sizeof(flat), "Ti\u1ebfng Vi\u1ec7t \u01a0n \u0218i \u00d8l A\u0301e\u0302 \u30ac"); CHECK(!strcmp(flat, "tieng viet on si ol ae \u30ac"), "%s", flat); FOUND("dan dan dan dan dan dan dan dan dan dan dan dan dan", "0"); FOUND("\xff\xfe\xc3", "-");
    char much[3000]; memset(much, 'a', sizeof(much) - 1); much[sizeof(much) - 1] = '\0'; FOUND(much, "-");
    search_forget(); FOUND("sephia", "1"); library none = {0}; int n = 5; search_forget(); CHECK(!search_songs(&none, "a", &n) && !n); n = 5; CHECK(!search_songs(NULL, "a", &n) && !n); search_forget(); search_forget();
    /* Any bytes can be typed, or stand in a tag. */
    srand(11); for (int round = 0; round < 300; ++round) { char s[6][3][50], q[50]; track odd[6]; for (int i = 0; i < 18; ++i) { int k = 0, to = rand() % 49; for (; k < to; ++k) s[i / 3][i % 3][k] = (char)(1 + rand() % 255); s[i / 3][i % 3][k] = 0; }
        for (int i = 0; i < 6; ++i) odd[i] = named(s[i][0], s[i][1], s[i][2]);
        library l = {.track_count = 6, .tracks = odd}; for (int i = 0; i < 6; ++i) { int k = 0, to = rand() % 9, at = rand() % 20; for (; k < to; ++k) q[k] = rand() % 2 && s[i][0][0] ? s[i][0][(size_t)(at + k) % strlen(s[i][0])] : (char)(1 + rand() % 255); q[k] = 0; int *f = search_songs(&l, q, &n); CHECK(n >= 0 && n <= 6 && (f || !n)); for (int k2 = 0; k2 < n; ++k2) CHECK(f[k2] >= 0 && f[k2] < 6); free(f); } search_forget(); }
    /* Twenty thousand songs, and each letter is answered at once. */
    enum { MANY = 20000 }; track *all = calloc(MANY, sizeof(*all)); static char titles[MANY][30]; for (int i = 0; i < MANY; ++i) { snprintf(titles[i], 30, "Lagu nomor %d", i); all[i] = named(titles[i], "Seorang Penyanyi", "Album Panjang"); }
    library big = {.track_count = MANY, .tracks = all}; free(search_songs(&big, "l", &n)); CHECK(n == MANY); uint64_t from = now_ms(); free(search_songs(&big, "nomor 19999", &n)); CHECK(n == 1 && now_ms() - from < 400, "%d, %d ms", n, (int)(now_ms() - from)); search_forget(); free(all);
}

static int group_size(const groups *g, const char *name)
{
    for (int i = 0; i < g->count; ++i) if (!strcmp(g->list[i].name, name)) return g->list[i].count;
    return -1;
}

static void test_lists(const char *root)
{
    char m[300], p[500], f[400], disc[400], seen[400];
    snprintf(m, sizeof(m), "%s/daftar", root), make_dirs(m);
    put(m, "1.flac", "FAKE\nms=9000\ntitle=satu\nartist=Ana feat. Budi\nalbum=S\ngenre=Pop; Rock\ntrack=1\n");
    put(m, "2.flac", "FAKE\nms=9000\ntitle=Dua\nartist=ana\nalbum=S\ngenre=pop\ntrack=2\n");
    put(m, "3.flac", "FAKE\nms=9000\ntitle=The Tiga\nartist=Simon & Garfunkel\nalbum=S\ntrack=3\n");
    put(m, "Punyaku.m3u", "\xEF\xBB\xBF#EXTM3U\r\n#EXTINF:9,x\r\n1.flac\r\n.\\3.flac\r\nhilang.flac\r\n\r\n");
    atomic_bool stop = false;
    library *l = library_scan(m, NULL, NULL, &stop);
    CHECK(l && l->track_count == 3 && l->list_count == 1);
    groups g = library_groups(l, BY_ARTIST);
    CHECK(group_size(&g, "Ana") + group_size(&g, "ana") == 1 && group_size(&g, "Simon & Garfunkel") == 1, "%d kelompok", g.count);
    groups_free(&g);
    g = library_groups(l, BY_GENRE);
    CHECK(g.count == 3 && (group_size(&g, "Pop") == 2 || group_size(&g, "pop") == 2) && group_size(&g, "Rock") == 1 && !g.list[2].name[0]);
    groups_free(&g);
    int *t = library_by_title(l);
    CHECK(t && !strcmp(l->tracks[t[0]].title, "Dua") && !strcmp(l->tracks[t[1]].title, "satu") && !strcmp(l->tracks[t[2]].title, "The Tiga"));
    free(t);
    char letter[8];
    library_letter("The Tiga", letter); CHECK(!strcmp(letter, "T")); library_letter("99", letter); CHECK(!strcmp(letter, "#")); library_letter("", letter); library_letter("\xE5\xA4\x9C", letter); CHECK(!strcmp(letter, "\xE5\xA4\x9C"));

    snprintf(f, sizeof(f), "%s/milik", root), make_dirs(f);
    snprintf(disc, sizeof(disc), "%s/dari", root), make_dirs(disc);
    snprintf(seen, sizeof(seen), "%s/sudah", root);
    const char *one = l->tracks[0].path, *two = l->tracks[1].path;
    snprintf(p, sizeof(p), "%s\n/tidak/ada.flac\n", two); put(disc, "Disukai.m3u8", p); put(disc, "Jalan.m3u8", p);
    lists_init(f, m, disc, seen);
    lists_refresh(l);
    int n, *k;
    CHECK(likes_has(two) && !likes_has(one)); k = likes_tracks(l, &n); CHECK(n == 1 && k[0] == 1); free(k);
    int mine = lists_find("Punyaku"), theirs = lists_find("Jalan");
    CHECK(lists_count() == 2 && mine >= 0 && theirs >= 0 && lists_from_disc(theirs) && !lists_from_disc(mine) && lists_size(mine) == 2 && lists_size(theirs) == 1);
    CHECK(!lists_add(mine, one) && !lists_delete(mine) && !lists_add(theirs, one) && !lists_delete(theirs) && !lists_remove(theirs, l, 0));
    CHECK(likes_toggle(one) && !likes_toggle(two) && likes_has(one) && !likes_has(two));
    lists_refresh(l); CHECK(!likes_has(two)); lists_free();
    lists_init(f, m, disc, seen); lists_refresh(l); CHECK(likes_has(one) && !likes_has(two)); /* unliked here: it doesn't come back */
    int a = lists_create(" Pagi/Sore: ?. "); CHECK(a >= 0 && !strchr(lists_name(a), '/') && lists_ours(a), "'%s'", lists_name(a));
    int b = lists_create(""), c = lists_create("jalan"), d = lists_create("Disukai"), e = lists_create("../../etc");
    CHECK(b >= 0 && c >= 0 && d >= 0 && e >= 0 && lists_count() == 7);
    a = lists_find("Playlist 1"); CHECK(a >= 0 && lists_add(a, one) && lists_add(a, two) && lists_add(a, one)); k = lists_tracks(a, l, &n); CHECK(n == 3 && k[0] == 0 && k[1] == 1 && k[2] == 0); free(k);
    CHECK(lists_remove(a, l, 0) && !lists_remove(a, l, 5) && !lists_remove(a, l, -1)); k = lists_tracks(a, l, &n); CHECK(n == 2 && k[0] == 1); free(k);
    lists_free(); lists_init(f, m, disc, seen); lists_refresh(l); a = lists_find("Playlist 1"); CHECK(lists_size(a) == 2 && lists_delete(a) && lists_find("Playlist 1") < 0 && lists_count() == 6);
    CHECK(!lists_tracks(-1, l, &n) && !lists_tracks(99, l, &n) && !lists_delete(99) && lists_create("x") >= 0);
    lists_free();
    lists_init("/proc/tidak", m, "/tidak/ada", "/proc/tidak/sudah"); lists_refresh(l); CHECK(lists_create("y") < 0 && !likes_toggle(one) && !likes_has(one)); lists_free();
    srand(9); /* damaged lists */
    for (int i = 0; i < 60; ++i) { char junk[300]; for (int q = 0; q < 300; ++q) junk[q] = (char)(rand() % 4 ? rand() : '\n'); snprintf(p, sizeof(p), "%s/acak.m3u8", f); write_file(p, junk, 300); lists_init(f, m, disc, seen); lists_refresh(l); lists_free(); }
    /* The library changes under the queue. */
    snprintf(p, sizeof(p), "%s/1.flac", m), unlink(p);
    library *fresh = library_scan(m, l, NULL, &stop);
    int *map = library_renumber(l, fresh); CHECK(map && map[0] == -1 && map[1] == 0 && map[2] == 1); free(map);
    library_free(l); library_free(fresh);
}

/* Broken songs must never crash the scan; the sanitizers watch. argv[1]: folder with one sample per format. */
static void test_tags(const char *root, const char *samples)
{
    static const char *const files[] = {"a.flac", "b.mp3", "c.mp3", "d.m4a", "e.ogg", "f.opus", "g.wav", "h.aiff", "i.aac", "j.ape", "k.mp3"};
    char p[600];
    track_info t;
    snprintf(p, sizeof(p), "%s/acak", root);
    srand(5);
    for (size_t i = 0; samples && i < ARRAY_LEN(files); ++i) {
        char path[600];
        snprintf(path, sizeof(path), "%s/%s", samples, files[i]);
        CHECK(tags_read(path, &t) && !strcmp(t.title, "J\xC3\xBA" "dul \xE5\xA4\x9C") && !strcmp(t.artist, "Artis") && !strcmp(t.album, "Album X") && t.track == 3,
              "%s: '%s' '%s' '%s' %d", files[i], t.title, t.artist, t.album, t.track);
        if (files[i][0] != 'j')
            CHECK(t.rate == (files[i][0] == 'f' ? 48000 : 44100) && t.channels == 2 && abs(t.duration_ms - 3000) < 130, "%s: %d %d %d", files[i], t.rate, t.channels, t.duration_ms);
        size_t length;
        tags_place art;
        static const struct { const char *codec; int bits; bool lossless; int least, most; } sound[] = {
            {"FLAC", 16, true, 1, 1411}, {"MP3", 0, false, 32, 320}, {"MP3", 0, false, 8, 320}, {"AAC", 0, false, 2, 320}, {"Vorbis", 0, false, 5, 500}, {"Opus", 0, false, 4, 500},
            {"WAV", 8, true, 705, 706}, {"AIFF", 8, true, 705, 706}, {"AAC", 0, false, 2, 320}, {"APE", 16, true, 0, 1411}, {"MP3", 0, false, 8, 320}};
        printf("  %-7s %-7s %2d bit %4d kbps%s %d Hz\n", files[i], t.codec, t.bits, t.kbit, t.varies ? " VBR" : "", t.rate);
        CHECK(!strcmp(t.codec, sound[i].codec) && t.lossless == sound[i].lossless && (t.bits == sound[i].bits || files[i][0] == 'j') && t.kbit >= sound[i].least && t.kbit <= sound[i].most && t.bytes > 1000, "%s: %s %d %d", files[i], t.codec, t.bits, t.kbit);
        char *words = tags_lyrics(path);
        bool found = tags_picture(path, 1 << 20, &art);
        if (strchr("abcdejk", files[i][0])) CHECK(words && !strncmp(words, "[00:01.00]", 10), "%s: %s", files[i], words ? words : "-");
        if (strchr("abcdjk", files[i][0])) {
            char start[4] = ""; FILE *f = fopen(path, "rb");
            if (found && art.data) memcpy(start, art.data, 4); else if (found && fseek(f, (long)art.at, SEEK_SET) == 0) CHECK(fread(start, 1, 4, f) == 4);
            fclose(f); CHECK(found && art.length > 60 && !memcmp(start, "\x89PNG", 4), "%s: %zu", files[i], art.length);
        }
        free(words); free(art.data);
        CHECK(!tags_picture(path, 20, &art) && !art.data);
        char *data = read_file(path, 4 << 20, &length);
        for (int k = 0; data && k < 250; ++k) {
            size_t cut = k % 3 ? length : (size_t)rand() % length, zone = cut < 3000 ? cut : 3000;
            char *b = malloc(cut + 1);
            memcpy(b, data, cut);
            for (int d = rand() % 12; d >= 0 && zone; --d)
                b[(k % 5 ? 0 : cut - zone) + (size_t)rand() % zone] = (char)(rand() % 2 ? 255 : rand());
            FILE *f = fopen(p, "wb");
            if (!f || fwrite(b, 1, cut, f) != cut) exit(2);
            fclose(f); free(b);
            tags_read(p, &t); free(tags_lyrics(p)); if (tags_picture(p, 1 << 20, &art)) CHECK(art.length <= 1 << 20 && (art.data || art.at + (int64_t)art.length <= (int64_t)cut)); free(art.data);
        }
        free(data);
    }
    CHECK(!tags_read("/tidak/ada", &t) && !tags_read("/tmp", &t) && !tags_lyrics("/tidak/ada"));
}

static void test_store(const char *root)
{
    char dir[300];
    snprintf(dir, sizeof(dir), "%s/simpan", root);
    store_init(dir);
    saved_state s = store_load();
    CHECK(!s.path[0] && s.volume == 40 && s.far_volume == 50 && s.usb_volume == 25 && s.ears == 3 && s.color == 0 && s.eq == -1 && !s.playing);
    strcpy(s.path, "/m/a = b.flac");
    s.position_ms = 61000, s.playing = true, s.on_lyrics = true, s.volume = 0, s.far_volume = 35, s.usb_volume = 100, s.ears = 1, s.color = 5, s.eq = 7;
    strcpy(s.lang, "zh-Hans"), strcpy(s.bluetooth, "AA:BB:CC:DD:EE:FF"), strcpy(s.source_name, "Nama = aneh"), s.shuffle = true, s.repeat = 2, s.source = 3;
    store_save(&s);
    store_set_shift("/m/a = b.flac", -1500);
    store_set_shift("/m/c", 99999);
    store_set_shift("/m/d", 0);
    store_init(dir);
    saved_state t = store_load();
    CHECK(!strcmp(t.path, s.path) && t.position_ms == 61000 && t.playing && t.on_lyrics && t.volume == 0 && t.far_volume == 35 && t.usb_volume == 100 && t.ears == 1 && t.color == 5 && t.eq == 7 && !strcmp(t.lang, "zh-Hans") && !strcmp(t.bluetooth, s.bluetooth) && !strcmp(t.source_name, s.source_name) && t.shuffle && t.repeat == 2 && t.source == 3);
    CHECK(store_shift("/m/a = b.flac") == -1500 && store_shift("/m/c") == 10000 && store_shift("/m/d") == 0);
    store_set_shift("/m/c", 0);
    store_init(dir);
    CHECK(store_shift("/m/c") == 0);
    for (int i = 0; i < 2005; ++i) {
        char name[30];
        sprintf(name, "/n/%d", i);
        if (i > 1995) store_set_shift(name, 500); /* file writes are slow, only the end matters */
    }
    CHECK(store_shift("/n/2004") == 500);
    const char *bad[] = {"", "\n\n==\n=", "lagu=tidak/mutlak\nposisi=-5\nvolume=900\nputar=ya", "posisi=99999999999999999999", "bahasa=xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"};
    for (size_t i = 0; i < ARRAY_LEN(bad); ++i) {
        put(dir, "terakhir", bad[i]);
        s = store_load();
        CHECK(!s.path[0] && s.position_ms == 0 && s.volume == 40 && !s.playing && !s.lang[0], "%zu", i);
    }
    put(dir, "geser", "zzz\n123\n1 50000\n\n");
    store_init(dir);
    CHECK(store_shift("/m/a = b.flac") == 0);
    store_init("/proc/tidak/bisa"); /* read-only place: keeps working in memory */
    s.volume = 55;
    store_save(&s);
    store_set_shift("x", 500);
    CHECK(store_shift("x") == 500 && store_load().volume == 40);
}

static void test_library(const char *root)
{
    char m[300], p[400];
    snprintf(m, sizeof(m), "%s/musik", root);
    snprintf(p, sizeof(p), "%s/B", m), make_dirs(p);
    snprintf(p, sizeof(p), "%s/apps/x", m), make_dirs(p);
    snprintf(p, sizeof(p), "%s/Kosong", m), make_dirs(p);
    put(m, "b2.flac", "FAKE\nms=200000\ntitle=Dua\ngenre=Jazz\nalbum=Alpha\nartist=X\ntrack=2/9\n");
    put(m, "b1.flac", "FAKE\nms=200000\ntitle=Satu\nalbum=alpha\nartist=X\ntrack=1\n");
    put(m, "B/z.mp3", "FAKE\nms=9000\n");
    put(m, "B/rusak.mp3", "ini bukan lagu");
    put(m, "B/nol.wav", "");
    put(m, "apps/x/bunyi.wav", "FAKE\nms=9000\n");
    put(m, "._b1.flac", "x");
    put(m, "catatan.txt", "x");
    put(m, "tab\there.flac", "FAKE\nms=9000\n");
    snprintf(p, sizeof(p), "%s/putar", m);
    CHECK(symlink(m, p) == 0); /* a loop must not hang the scan */
    atomic_int found = 0;
    atomic_bool stop = false;
    library *l = library_scan(m, NULL, &found, &stop);
    CHECK(l && l->track_count == 5 && l->album_count == 2 && found == 5, "%d lagu %d album", l->track_count, l->album_count);
    CHECK(!strcmp(l->tracks[0].title, "Satu") && l->tracks[1].track == 2 && l->albums[0].count == 2);
    CHECK(!strcmp(l->tracks[2].album, "B") && !strcmp(l->tracks[4].title, "z") && l->tracks[4].duration_ms == 9000);
    char index[400];
    snprintf(index, sizeof(index), "%s/indeks", root);
    CHECK(library_save(l, index));
    library *k = library_load(index);
    CHECK(k && k->track_count == 5 && k->album_count == 2 && !strcmp(k->tracks[1].title, "Dua") && !strcmp(k->tracks[1].genre, "Jazz") && k->tracks[4].duration_ms == 9000);
    CHECK(library_find(k, l->tracks[3].path) == 3 && library_find(k, "/x") == -1 && library_find(NULL, "/x") == -1);
    snprintf(p, sizeof(p), "%s/b2.flac", m), unlink(p);
    library *n = library_scan(m, k, NULL, &stop);
    CHECK(n && n->track_count == 4 && !strcmp(n->tracks[0].title, "Satu"));
    library_free(n);
    stop = true;
    n = library_scan(m, k, NULL, &stop);
    CHECK(n && n->track_count == 0);
    library_free(n);
    stop = false;
    n = library_scan("/tidak/ada", NULL, NULL, &stop);
    CHECK(n && n->track_count == 0 && n->album_count == 0);
    library_free(n);
    size_t len;
    char *data = read_file(index, 1 << 20, &len);
    srand(3);
    for (int i = 0; i < 300; ++i) { /* damaged index */
        size_t cut = (size_t)rand() % len;
        char *b = malloc(cut + 1);
        memcpy(b, data, cut);
        for (int d = 0; d < 5 && cut > 20; ++d)
            b[17 + (size_t)rand() % (cut - 17)] = (char)(rand() % 3 ? '\t' : rand());
        write_file(index, b, cut);
        free(b);
        library_free(library_load(index));
    }
    free(data);
    library_free(l);
    library_free(k);
}

/* The gauge of a battery that holds this much, seen every five seconds while this flows. Returns how long that took. */
static uint64_t flow(uint64_t t, int *percent, int to, double mah, long ua)
{
    double part = 0;
    for (; *percent != to; t += 5000) {
        cell_feed(t, *percent, ua);
        part += labs(ua) / 1000.0 * 5 / 3600 / mah * 100;
        if (part >= 1) {
            part -= 1;
            *percent += ua > 0 ? 1 : -1;
        }
    }
    return t;
}

/* How long ago a process began: tells how much of the wait for the first page was before our time. */
static void test_age(void)
{
    pid_t p = fork(); if (!p) { usleep(900000); _exit(0); }
    usleep(500000); long age = process_age_ms(p); CHECK(age >= 450 && age < 800, "%ld ms", age);
    kill(p, SIGKILL); waitpid(p, NULL, 0); CHECK(process_age_ms(p) == -1 && process_age_ms(0) == -1); CHECK(process_age_ms(1) > 1000);
}

static void test_cell(void)
{
    int p = 6;
    cell_start(0);
    uint64_t t = flow(1000, &p, 18, 1450, 1366000);
    CHECK(cell_mah() == 0 && cell_span() > 8 && cell_span() < 12); /* too little to tell anything */
    t = flow(t, &p, 45, 1450, 1366000);
    CHECK(abs(cell_mah() - 1450) < 40 && cell_health(cell_mah()) >= 98, "%d", cell_mah());
    t = flow(t, &p, 20, 1015, -136000); /* the other way, and worn */
    CHECK(abs(cell_mah() - 1015) < 30 && cell_health(cell_mah()) >= 68 && cell_health(cell_mah()) <= 72, "%d", cell_mah());
    /* Broken off by a pause of the system, by the plug, or by a gauge that jumps: nothing is made up. */
    int before = cell_mah();
    t = flow(t, &p, 35, 1450, 1366000);
    t = flow(t + 600000, &p, 50, 1450, 1366000);
    CHECK(cell_mah() == before);
    cell_feed(t, 50, 0); cell_feed(t + 5000, -1, 1366000); cell_feed(t + 10000, 30, 1366000);
    CHECK(cell_mah() == before && cell_span() == 0);
    p = 30;
    t = flow(t + 15000, &p, 70, 200, 1366000); /* no battery of the Disc holds that little: then the gauge means something else */
    CHECK(cell_mah() == before);
    /* The gauge puts itself right all at once, or stands still for long: that is not what flowed. The count begins again after it. */
    for (int kind = 0; kind < 6; ++kind) {
        static const int jump[] = {5, 12, 2, 3, 0, 0}; int up = kind % 2 ? -1 : 1; cell_start(0); p = up > 0 ? 10 : 90; t = flow(1000, &p, p + up * 10, 1450, up * 1366000L);
        p += up * jump[kind]; if (!jump[kind]) for (int i = 0; i < 60; ++i, t += 5000) cell_feed(t, p, up * 1366000L); /* five minutes without a step */
        t = flow(t, &p, p + up * 12, 1450, up * 1366000L); CHECK(cell_mah() == 0, "macam %d: %d", kind, cell_mah());
        t = flow(t, &p, p + up * 12, 1450, up * 1366000L); CHECK(abs(cell_mah() - 1450) < 60, "macam %d: %d", kind, cell_mah());
    }
    /* One that tells only every second percent is as good as any other. */
    cell_start(0); for (int i = 0; i < 40 * 8; ++i) cell_feed(1000 + (uint64_t)i * 5000, 20 + i / 16 * 2, 1366000); CHECK(abs(cell_mah() - 1518) < 60, "%d", cell_mah());
    CHECK(cell_health(1600) == 100 && cell_health(1) == 1 && cell_health(725) == 50);
    cell_start(1300);
    CHECK(cell_mah() == 1300 && cell_span() == 0);
}

int main(int argc, char **argv)
{
    char root[] = "/tmp/rimakata-uji-XXXXXX";
    if (!mkdtemp(root))
        return 2;
    const char *part = argc > 2 ? argv[2] : ""; /* the presets take long as emulated MIPS code, so they can run by themselves */
    int from = 1, to = 10;
    if (sscanf(part, "%d-%d", &from, &to) == 2) {
        test_presets(from, to);
        rmdir(root);
        return CHECK_DONE("preset");
    }
    test_lrc();
    test_words();
    test_text();
    test_language();
    test_tags(root, argc > 1 ? argv[1] : NULL);
    test_store(root);
    test_library(root);
    test_equalizer();
    test_cell();
    test_age();
    if (!*part)
        test_presets(from, to);
    test_stock(root);
    test_queue();
    test_search();
    test_lists(root);
    char cmd[100];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", root);
    if (system(cmd)) return 2;
    return CHECK_DONE("inti");
}
