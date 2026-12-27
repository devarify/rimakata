/* lrc, util, store and library, with damaged input on purpose. */
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "check.h"
#include "decoder.h"
#include "library.h"
#include "lrc.h"
#include "store.h"
#include "util.h"

static lrc *parse(const char *t) { return lrc_parse(t, strlen(t)); }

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
    CHECK(write_file(p, text, strlen(text)));
}

static void test_store(const char *root)
{
    char dir[300];
    snprintf(dir, sizeof(dir), "%s/simpan", root);
    store_init(dir);
    saved_state s = store_load();
    CHECK(!s.path[0] && s.volume == 40 && !s.playing);
    strcpy(s.path, "/m/a = b.flac");
    s.position_ms = 61000, s.playing = true, s.on_lyrics = true, s.volume = 0, s.seek_unit = 2;
    strcpy(s.lang, "zh-Hans");
    store_save(&s);
    store_set_shift("/m/a = b.flac", -1500);
    store_set_shift("/m/c", 99999);
    store_set_shift("/m/d", 0);
    store_init(dir);
    saved_state t = store_load();
    CHECK(!strcmp(t.path, s.path) && t.position_ms == 61000 && t.playing && t.on_lyrics && t.volume == 0 && t.seek_unit == 2 && !strcmp(t.lang, "zh-Hans"));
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
    const char *bad[] = {"", "\n\n==\n=", "lagu=tidak/mutlak\nposisi=-5\nvolume=900\nlompat=77\nputar=ya", "posisi=99999999999999999999", "bahasa=xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"};
    for (size_t i = 0; i < ARRAY_LEN(bad); ++i) {
        put(dir, "terakhir", bad[i]);
        s = store_load();
        CHECK(!s.path[0] && s.position_ms == 0 && s.volume == 40 && s.seek_unit == 0 && !s.playing && !s.lang[0], "%zu", i);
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
    put(m, "b2.flac", "FAKE\nms=200000\ntitle=Dua\nalbum=Alpha\nartist=X\ntrack=2/9\n");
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
    CHECK(k && k->track_count == 5 && k->album_count == 2 && !strcmp(k->tracks[1].title, "Dua") && k->tracks[4].duration_ms == 9000);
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

int main(void)
{
    char root[] = "/tmp/rimakata-uji-XXXXXX";
    if (!mkdtemp(root) || !decoder_init())
        return 2;
    test_lrc();
    test_text();
    test_store(root);
    test_library(root);
    decoder_shutdown();
    char cmd[100];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", root);
    if (system(cmd)) return 2;
    return CHECK_DONE("inti");
}
