/* Lyrics search against a local HTTPS server, with pretend Wi-Fi tools. argv: folder, port, ca.pem */
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "check.h"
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

static void names(void)
{
    const char *same[][2] = {{"Yellow", "yellow"}, {"D\xC3\xA9j\xC3\xA0 Vu", "deja vu"}, {"Song (feat. Someone)", "Song"}, {"Song - 2011 Remaster", "SONG"},
                             {"Song - Remastered 2009", "Song"}, {"Don\xE2\x80\x99t Stop", "Dont Stop"}, {"A & B", "A and B"}, {"\xE5\xA4\x9C\xE6\x9B\xB2", "\xE5\xA4\x9C\xE6\x9B\xB2"}, {"???", "???"}, {"Artist feat. X", "Artist"}};
    const char *other[][2] = {{"Song", "Song (Live)"}, {"Song", "Song (Acoustic)"}, {"Song", "Song 2"}, {"", ""}, {"Song", ""}, {"\xE5\xA4\x9C", "\xE6\x9B\xB2"}, {"???", "!!!"}, {"Song - Live at X", "Song"}};
    for (size_t i = 0; i < ARRAY_LEN(same); ++i) CHECK(lyrics_same(same[i][0], same[i][1]), "%s | %s", same[i][0], same[i][1]);
    for (size_t i = 0; i < ARRAY_LEN(other); ++i) CHECK(!lyrics_same(other[i][0], other[i][1]), "%s | %s", other[i][0], other[i][1]);
}
static void answers(void)
{
    struct { const char *text; int status; const char *body; } t[] = {
        {"HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nabXX", 200, "ab"}, {"HTTP/1.1 200 OK\r\n\r\nabc", 200, "abc"},
        {"HTTP/1.1 200 OK\r\ntransfer-encoding: chunked\r\n\r\n3\r\nabc\r\n2;x=1\r\nde\r\n0\r\n\r\n", 200, "abcde"},
        {"HTTP/1.1 200 OK\r\nContent-Length: 9\r\n\r\nab", -1, 0}, {"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nFFFFFFFFFFFFFFFFFF\r\nab", -1, 0},
        {"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nab", -1, 0}, {"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n", -1, 0},
        {"HTTP/1.1 200 OK", -1, 0}, {"SSH-2.0\r\n\r\n", -1, 0}, {"HTTP/1.1 999 x\r\n\r\n", -1, 0}, {"\r\n\r\n", -1, 0}};
    for (size_t i = 0; i < ARRAY_LEN(t); ++i) {
        char *d = strdup(t[i].text), *b = NULL;
        CHECK(http_parse(d, strlen(d), &b) == t[i].status && (!t[i].body || !strcmp(b, t[i].body)), "%zu", i);
        free(d);
    }
    srand(5);
    for (int i = 0; i < 30000; ++i) {
        char *d = strdup(t[2].text), *b;
        size_t n = strlen(d);
        for (int k = 0; k < 3; ++k) { size_t p = 15 + (size_t)rand() % (n - 15); d[p] = (char)(rand() % 255 + 1); }
        d[(size_t)rand() % n] = d[0] ? d[1] : 'x';
        http_parse(d, strlen(d), &b);
        free(d);
    }
    char e[20] = "q=";
    CHECK(http_encode(e, sizeof(e), "a b&\xC3") && !strcmp(e, "q=a%20b%26%C3"));
    CHECK(!http_encode(e, sizeof(e), "terlalu panjang"));
    char key[65]; /* IEEE 802.11i test vector */
    CHECK(http_wifi_key("password", (const unsigned char *)"IEEE", 4, key) && !strcmp(key, "f42c6fc52df0ebef9ebb4b90b38a5f902e83fe1b135a70e23aed762e9710a12e"));
}

int main(int argc, char **argv)
{
    if (argc < 4) return 2;
    root = argv[1];
    char *ca = read_file(argv[3], 100000, NULL);
    http_server server = {"localhost", argv[2], ca};
    if (!true || !ca) return 2;
    store_init(at("data"));
    wifi_init("src/wifi.sh", at("disc.conf"));
    names();
    lyrics_start(NULL, &server);
    answers();
    int n;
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

    /* A slow answer for an old song never lands on a new one, and quitting is quick. */
    lyrics_song slow = make("Lambat", "Band", "Album", 210000);
    lyrics_request(&slow, 1, true, false);
    usleep(2500000);
    uint64_t t0 = now_ms();
    CHECK(ask1(b, true, false, &n) == LYR_READY && n == 2 && now_ms() - t0 < 1500, "%d ms", (int)(now_ms() - t0));
    lyrics_request(&slow, 1, true, false);
    usleep(2500000);
    t0 = now_ms();
    lyrics_stop();
    CHECK(now_ms() - t0 < 3000 && !flag("radio"), "%d ms", (int)(now_ms() - t0));

    /* An unknown certificate or the wrong name gets nothing. */
    http_server stranger = {"localhost", argv[2], NULL}, wrong = {"127.0.0.1", argv[2], ca};
    atomic_bool stop = false;
    char *body;
    http_init();
    CHECK(http_get(&stranger, "/api/get", &body, &stop) == -1 && !body);
    CHECK(http_get(&wrong, "/api/get", &body, &stop) == -1 && !body);
    http_server dead = {"localhost", "1", ca};
    CHECK(http_get(&dead, "/", &body, &stop) == -1);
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
    /* The Disc's networks can be left out. */
    wifi_use_disc(false); CHECK(wifi_from_disc() == 0 && wifi_has_saved()); unlink(at("dipakai.conf")); CHECK(wifi_up(&stop) == WIFI_OK); wifi_down();
    all = read_file(at("dipakai.conf"), 9999, NULL); CHECK(all && !strstr(all, "sandi } rumah") && strstr(all, "4b616e746f72")); free(all); wifi_use_disc(true); CHECK(wifi_from_disc() == 3);
    char *kept = read_file(at("disc.conf"), 9999, NULL); CHECK(kept && strstr(kept, "disabled=1") && !strstr(kept, "4b616e")); free(kept); /* only read */
    srand(4); for (int i = 0; i < 300; ++i) { char junk[200]; for (int k = 0; k < 199; ++k) junk[k] = "ssid=\"\\xP{}\n\tnetwork"[rand() % 21]; junk[199] = 0; put("disc.conf", junk); wifi_from_disc(); }
    free(ca);
    return CHECK_DONE("lirik dan jaringan");
}
