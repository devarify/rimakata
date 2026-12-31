/* The update of the app itself: a release made by tools/buat_terbaru.py on a local HTTPS server, a pretend card, and the network
 * thread with pretend Wi-Fi tools. argv: folder, port, ca.pem */
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "check.h"
#include "clock.h"
#include "fake_hw.h"
#include "guard.h"
#include "lyrics.h"
#include "store.h"
#include "update.h"
#include "util.h"

extern const char *test_update_key;
extern atomic_int test_idle_ms, test_think_ms;
extern atomic_bool test_clock_lost;

static const char *root;
static char *at(const char *name) { static char p[8][500]; static int i; i = (i + 1) % 8; snprintf(p[i], 500, "%s/%s", root, name); return p[i]; }
static void put(const char *name, const char *text) { if (!write_file(at(name), text, strlen(text))) exit(2); }
static bool flag(const char *name) { return file_exists(at(name)); }
static bool says(const char *file, const char *what) { char *t = read_file(at(file), 1 << 22, NULL); bool yes = t && strstr(t, what); free(t); return yes; }
static int rows(const char *name) { char *t = read_file(at(name), 1000000, NULL); int n = 0; for (char *p = t; p && *p; ++p) n += *p == '\n'; free(t); return n; }
static void sh(const char *format, ...) { char c[2000]; va_list a; va_start(a, format); vsnprintf(c, sizeof(c), format, a); va_end(a); if (system(c)) { printf("gagal: %s\n", c); exit(2); } }

static const char *const NAMES[] = {"LISENSI.txt", "app.json", "bt.sh", "icon.png", "libdisc_hw.so.1", "rimakata", "wifi.sh"};
enum { BIG = 2100000 };
/* The app as it is on the card: every file says "lama", and one of them stays the same in the release. */
static void card(void)
{
    sh("chmod -R u+w '%s/kartu' 2>/dev/null; rm -rf '%s/kartu'; mkdir -p '%s/kartu/sampul'", root, root, root);
    for (size_t i = 0; i < ARRAY_LEN(NAMES); ++i) { char n[80], t[80]; snprintf(n, 80, "kartu/%s", NAMES[i]); snprintf(t, 80, "%s %s\n", i ? "lama" : "sama", NAMES[i]); put(n, t); }
    put("kartu/jejak.txt", "punya pengguna\n"); put("kartu/playlist.m3u8", "punya pengguna\n"); sh("chmod 755 '%s/kartu/rimakata' '%s/kartu/wifi.sh'", root, root);
}
/* `how` changes the release before it is signed: extra shell commands in the folder dist. */
static void release(const char *version, const char *how)
{
    sh("rm -rf '%s/dist'; mkdir -p '%s/dist/apps/rimakata'", root, root);
    for (size_t i = 0; i < ARRAY_LEN(NAMES); ++i) { char n[80], t[80]; snprintf(n, 80, "dist/apps/rimakata/%s", NAMES[i]); snprintf(t, 80, "%s %s\n", i ? "baru" : "sama", NAMES[i]); put(n, t); }
    sh("head -c %d /dev/urandom >> '%s/dist/apps/rimakata/rimakata'", BIG, root);
    if (how) sh("cd '%s/dist' && { %s; }", root, how);
    sh("python3 -I tools/buat_terbaru.py '%s' '%s/kunci.pem' '%s/kunci.pub' '%s/dist' > /dev/null", version, root, root, root);
}
static bool installed(const char *name) { char c[1200]; snprintf(c, sizeof(c), "cmp -s '%s/kartu/%s' '%s/dist/apps/rimakata/%s'", root, name, root, name); return system(c) == 0; }
/* The card as it was: each old file is there, nothing is left lying around, and nobody touched what isn't ours. */
static bool untouched(void)
{
    bool ok = says("kartu/jejak.txt", "punya pengguna") && says("kartu/playlist.m3u8", "punya pengguna");
    for (size_t i = 1; i < ARRAY_LEN(NAMES); ++i) { char n[80], t[80]; snprintf(n, 80, "kartu/%s", NAMES[i]); snprintf(t, 80, "lama %s\n", NAMES[i]); ok &= says(n, t); }
    int count = 0; DIR *d = opendir(at("kartu")); for (struct dirent *e; d && (e = readdir(d));) count += e->d_name[0] != '.'; if (d) closedir(d);
    return ok && count == (int)ARRAY_LEN(NAMES) + 3;
}
static int highest, steps; static bool backwards;
static update_state wait_for(int ms)
{
    update_status s; highest = steps = 0; backwards = false;
    for (uint64_t end = now_ms() + (uint64_t)ms;; usleep(2000)) {
        s = update_get();
        if (s.state == UPDATE_LOADING) { backwards |= s.percent < highest; steps += s.percent > highest; highest = s.percent > highest ? s.percent : highest; }
        if ((s.state != UPDATE_LOOKING && s.state != UPDATE_LOADING) || now_ms() > end) return s.state;
    }
}
static update_state look(void) { update_look(); return wait_for(15000); }
static update_state load(void) { update_load(); return wait_for(30000); }
static int ups(void) { size_t n = 0; free(read_file(at("ups"), 1000, &n)); return (int)n; } /* how often the Wi-Fi connected */
static bool radio_off(void) { for (int i = 0; i < 300 && flag("radio"); ++i) usleep(10000); return !flag("radio"); }
static atomic_int told; static void changed(void) { ++told; }
static bool rung(void) { for (int i = 0; i < 300 && !told; ++i) usleep(10000); return told > 0; } /* what is new is written first, then this */
static bool heard(char *version) { for (int i = 0; i < 300; ++i) { if (update_heard(version)) return true; usleep(10000); } return false; }

/* The part "kabar": told of a newer one without having looked. */
#define ANEW() do { lyrics_stop(); lyrics_start(NULL, lyr, NULL); update_start(folder, one, two, changed); } while (0)
static void quietly(const char *folder, const http_server *lyr, const http_server *one, const http_server *two)
{
    /* Quietly, for who wanted to be told: update_get says nothing about it. First only along with something else that needs the Wi-Fi. */
    char v[16] = "x"; uint64_t t0; lyrics_start(NULL, lyr, NULL); update_start(folder, one, two, changed); card(); release("99.3.0", NULL); unlink(at("rilis.txt")); unlink(at("ups")); CHECK(!update_heard(v)); update_peek(PEEK_ALONG, 0); usleep(400000); CHECK(!flag("radio") && !flag("rilis.txt") && !update_heard(v));
    lyrics_song c = {.duration_ms = 210000, .title = "Lanjut", .artist = "Band", .album = "Album"}; snprintf(c.path, sizeof(c.path), "%s/musik/Lanjut.flac", root); told = 0; lyrics_request(&c, 1, true, false); CHECK(heard(v) && !strcmp(v, "99.3.0") && rung() && !update_heard(v), "%s", v);
    CHECK(lyrics_get(NULL) == LYR_READY && radio_off() && ups() == 1 && rows("rilis.txt") == 1 && update_get().state == UPDATE_IDLE && !update_busy() && untouched(), "%d kali tersambung", ups());
    /* Once is enough: the next song's search brings nothing along. */
    strcpy(c.title, "Punya"); snprintf(c.path, sizeof(c.path), "%s/musik/Punya.flac", root); lyrics_request(&c, 1, true, false); for (int i = 0; i < 1000 && lyrics_get(NULL) != LYR_READY; ++i) usleep(5000); CHECK(radio_off() && rows("rilis.txt") == 1 && !update_heard(v));
    /* Not twice in a day, unless the clock says something impossible. It is known when somebody looked, too. */
    update_forget(); ANEW(); long long today = (long long)time(NULL); update_peek(PEEK_NOW, today - 80000); CHECK(!heard(v) && rows("rilis.txt") == 1 && radio_off()); ANEW(); update_peek(PEEK_NOW, today - 86500); CHECK(heard(v) && !strcmp(v, "99.3.0") && rows("rilis.txt") == 2 && radio_off());
    update_peek(PEEK_NOW, today - 86500); CHECK(!heard(v) && rows("rilis.txt") == 2); ANEW(); update_peek(PEEK_NOW, today + 90000); CHECK(heard(v) && rows("rilis.txt") == 3); ANEW(); CHECK(look() == UPDATE_THERE && update_heard(v) && !strcmp(v, "99.3.0")); update_peek(PEEK_NOW, 0); CHECK(!heard(v) && rows("rilis.txt") == 4);
    /* What was found and waits for an answer isn't changed under it. */
    ANEW(); update_peek(PEEK_ALONG, 0); CHECK(look() == UPDATE_THERE && update_heard(v)); CHECK(load() == UPDATE_DONE && installed("rimakata") && rows("rilis.txt") > 4 && radio_off()); update_forget();
    /* There is none, it isn't genuine, nobody answers, no network: only the first is an answer. */
    card(); release(RK_VERSION, NULL); ANEW(); strcpy(v, "x"); update_peek(PEEK_NOW, 0); CHECK(heard(v) && !*v, "%s", v); release("99.4.0", NULL); sh("sed -i 's/99.4.0/99.9.0/' '%s/dist/terbaru'", root); ANEW(); update_peek(PEEK_NOW, 0); CHECK(!heard(v)); release("99.4.0", NULL); put("ulah.txt", "mati:rilis mati:rilis2"); ANEW(); update_peek(PEEK_NOW, 0); CHECK(!heard(v)); unlink(at("ulah.txt")); put("salah", "1"); ANEW(); update_peek(PEEK_NOW, 0); CHECK(!heard(v) && radio_off()); unlink(at("salah")); CHECK(update_get().state == UPDATE_IDLE);
    /* A song that wants its words doesn't wait for it, and it asks again after that one. Whoever looks himself comes first as well. */
    ANEW(); put("ulah.txt", "macet:terbaru"); unlink(at("rilis.txt")); update_peek(PEEK_NOW, 0); for (int i = 0; i < 1000 && !flag("rilis.txt"); ++i) usleep(5000); strcpy(c.title, "Baru"); sh("rm -f '%s'/data/lirik/*", root); snprintf(c.path, sizeof(c.path), "%s/musik/Baru.flac", root); t0 = now_ms(); lyrics_request(&c, 1, true, false); for (int i = 0; i < 1000 && lyrics_get(NULL) != LYR_READY; ++i) usleep(5000); CHECK(lyrics_get(NULL) == LYR_READY && now_ms() - t0 < 2500, "%d ms", (int)(now_ms() - t0)); unlink(at("ulah.txt")); update_peek(PEEK_NOW, 0); CHECK(heard(v) && !strcmp(v, "99.4.0"), "%s", v);
    ANEW(); put("ulah.txt", "macet:terbaru"); unlink(at("rilis.txt")); update_peek(PEEK_NOW, 0); for (int i = 0; i < 1000 && !flag("rilis.txt"); ++i) usleep(5000); unlink(at("ulah.txt")); t0 = now_ms(); CHECK(look() == UPDATE_THERE && now_ms() - t0 < 2500, "%d ms", (int)(now_ms() - t0)); update_forget();
    /* Nobody wants it any more: what waits and what is under way ends. Closing the app doesn't wait for it either. */
    ANEW(); unlink(at("rilis.txt")); update_peek(PEEK_ALONG, 0); update_peek(PEEK_NOT, 0); lyrics_request(&c, 1, true, true); usleep(700000); CHECK(radio_off() && !flag("rilis.txt")); put("ulah.txt", "macet:terbaru"); update_peek(PEEK_NOW, 0); for (int i = 0; i < 1000 && !flag("rilis.txt"); ++i) usleep(5000); t0 = now_ms(); update_peek(PEEK_NOT, 0); CHECK(radio_off() && now_ms() - t0 < 2000 && !update_heard(v), "%d ms", (int)(now_ms() - t0));
    ANEW(); unlink(at("rilis.txt")); update_peek(PEEK_NOW, 0); for (int i = 0; i < 1000 && !flag("rilis.txt"); ++i) usleep(5000); t0 = now_ms(); lyrics_stop(); CHECK(now_ms() - t0 < 2000 && !flag("radio")); unlink(at("ulah.txt"));
}

int main(int argc, char **argv)
{
    if (argc < 4) return 2;
    root = argv[1]; char *ca = read_file(argv[3], 100000, NULL); char *key = read_file(at("kunci.pub"), 10000, NULL); if (!ca || !key) return 2;
    test_update_key = key;
    http_server lyr = {"localhost", argv[2], "/api", ca}, one = {"localhost", argv[2], "/rilis", ca, "*/*"}, two = {"localhost", argv[2], "/rilis2", ca, "application/vnd.github.raw+json"}, dead = {"localhost", "1", "", ca};
    store_init(at("data")); mkdir(at("app"), 0755); static char trace_data[600], trace_app[600]; snprintf(trace_data, 600, "%s", at("data")); snprintf(trace_app, 600, "%s", at("app")); guard_start(trace_data, trace_app);
    static char folder[600], simple[600]; snprintf(folder, 600, "%s", at("kartu")); snprintf(simple, 600, "%s", at("wifi.sh")); bool quiet = argc > 4; wifi_init(quiet ? simple : "src/wifi.sh", at("disc.conf"));
    if (quiet) { CHECK(wifi_save("52756d6168", "rahasia123")); quietly(folder, &lyr, &one, &two); } else {
    static const struct { const char *a, *b; bool newer; } order[] = {{"1.6.1", "1.6.0", true}, {"1.6.0", "1.6.0", false}, {"1.5.9", "1.6.0", false}, {"1.10.0", "1.9.9", true}, {"2.0.0", "1.99.99", true}, {"1.9.9", "1.10.0", false},
        {"", "1.6.0", false}, {"1.7", "1.6.0", false}, {"1.7.0x", "1.6.0", false}, {"-1.7.0", "1.6.0", false}, {"1.7.0.1", "1.6.0", false}, {"99999999999.0.0", "1.6.0", false}, {" 1.7.0", "1.6.0", false}};
    for (size_t i = 0; i < ARRAY_LEN(order); ++i) CHECK(newer_version(order[i].a, order[i].b) == order[i].newer, "%s sesudah %s", order[i].a, order[i].b);

    card(); release("99.1.0", NULL); lyrics_start(NULL, &lyr, NULL); update_start(folder, &one, &two, changed);
    CHECK(update_get().state == UPDATE_IDLE && !flag("rilis.txt") && !flag("radio")); /* nothing goes online by itself */
    /* No network: said at once, and the radio stays off. Then one that doesn't let us in. */
    CHECK(look() == UPDATE_NO_NETWORK && !flag("radio") && !flag("ups"));
    CHECK(wifi_save("52756d6168", "rahasia123")); put("salah", "1"); CHECK(look() == UPDATE_NO_WIFI && radio_off()); unlink(at("salah")); CHECK(!flag("rilis.txt"));

    /* There is a newer one. Looking changes nothing on the card. The radio stays on for a while, for who wants it now. */
    told = 0; unlink(at("ups")); CHECK(look() == UPDATE_THERE); update_status s = update_get(); CHECK(!strcmp(s.version, "99.1.0") && s.size > BIG && s.size < BIG + 200 && rung(), "%s %d", s.version, s.size);
    CHECK(untouched() && rows("rilis.txt") == 1 && says("rilis.txt", "rilis terbaru") && flag("radio"));
    { static char n[4097]; sh("grep '^#+' '%s/dist/terbaru' | cut -c3- > '%s/kabar.txt'", root, root); char *want = read_file(at("kabar.txt"), 9999, NULL); update_news(n, sizeof(n)); CHECK(want && strlen(want) > 500 && !strcmp(n, want), "%zu byte", strlen(n)); /* what is new comes with it, word for word */
      update_news(n, 20); CHECK(strlen(n) == 19 && want && !strncmp(n, want, 19)); free(want); }
    char agent[80]; snprintf(agent, 80, "Rimakata/%s\n", RK_VERSION); CHECK(says("rilis-agen.txt", agent) && rows("rilis-agen.txt") == 1);
    test_think_ms = 600; CHECK(look() == UPDATE_THERE && flag("radio") && radio_off() && update_get().state == UPDATE_THERE); test_think_ms = 30000; /* but not for ever */
    CHECK(look() == UPDATE_THERE && flag("radio")); uint64_t t0 = now_ms(); update_forget(); CHECK(radio_off() && now_ms() - t0 < 2000 && update_get().state == UPDATE_IDLE); /* nor for who went away */
    { char n[50] = "x"; update_news(n, sizeof(n)); CHECK(!*n, "%s", n); }
    /* Loading: only what differs is asked for, over the same connection, and the percents only go up. */
    unlink(at("rilis.txt")); unlink(at("ups")); CHECK(look() == UPDATE_THERE);
    CHECK(load() == UPDATE_DONE && !backwards && steps > 5 && highest >= 90 && highest <= 100, "%d langkah, sampai %d%%", steps, highest);
    for (size_t i = 0; i < ARRAY_LEN(NAMES); ++i) CHECK(installed(NAMES[i]), "%s", NAMES[i]);
    CHECK(rows("rilis.txt") == 7 && !says("rilis.txt", "LISENSI") && says("kartu/jejak.txt", "punya pengguna") && says("kartu/playlist.m3u8", "punya pengguna") && radio_off() && ups() == 1, "%d kali tersambung", ups());
    CHECK(access(at("kartu/rimakata"), X_OK) == 0 && access(at("kartu/wifi.sh"), X_OK) == 0 && access(at("kartu/app.json"), X_OK) != 0, "tidak bisa dijalankan"); /* where files have such rights, as on some other card */
    { char c[600]; snprintf(c, sizeof(c), "ls '%s/kartu' | grep -qE 'baru|tmp'", root); CHECK(system(c) != 0); } CHECK(fake_card_settled(), "belum tersimpan saat dibilang selesai");
    update_forget(); CHECK(update_get().state == UPDATE_IDLE);
    /* It is on the card, but this is still the old program: looking again finds the new one, with nothing left to fetch. */
    CHECK(look() == UPDATE_THERE && update_get().size == 0); CHECK(load() == UPDATE_DONE && says("rilis.txt", "rilis terbaru"));
    /* And one that is older than that doesn't take its place, though it is newer than this program. */
    release("99.0.9", NULL); CHECK(look() == UPDATE_NEWEST, "%d %s", (int)update_get().state, update_get().version); update_load(); usleep(50000); CHECK(update_get().state == UPDATE_NEWEST && !installed("rimakata"));

    /* A row that only a later version knows is no reason to refuse the rest. */
    card(); release("99.1.0", NULL); sh("cd '%s' && { sed '/^tanda/d' dist/terbaru; echo '# sesuatu yang baru'; } > t && printf 'tanda %%s\n' \"$(openssl dgst -sha256 -sign kunci.pem t | base64 -w0)\" > u && cat t u > dist/terbaru", root); CHECK(look() == UPDATE_THERE && load() == UPDATE_DONE && installed("rimakata"));
    { char n[50] = "x"; card(); release("99.1.0", "true"); sh("cd '%s' && sed '/^tanda/d;/^#/d' dist/terbaru > t && printf 'tanda %%s\n' \"$(openssl dgst -sha256 -sign kunci.pem t | base64 -w0)\" > u && cat t u > dist/terbaru", root); CHECK(look() == UPDATE_THERE); update_news(n, sizeof(n)); CHECK(!*n, "%s", n); } /* a release that says nothing about it */
    /* The same version, or an older one, is no update. */
    card(); release(RK_VERSION, NULL); CHECK(look() == UPDATE_NEWEST); { char n[50] = "x"; update_news(n, sizeof(n)); CHECK(!*n, "%s", n); } release("0.9.0", NULL); CHECK(look() == UPDATE_NEWEST); update_load(); usleep(100000); CHECK(update_get().state == UPDATE_NEWEST && untouched());

    /* A list that isn't ours, or not any more. */
    static const struct { const char *what, *how; } bad[] = {
        {"versi diubah", "sed -i 's/99.2.0/99.3.0/' terbaru"}, {"sidik jari diubah", "sed -i '3s/^./x/' terbaru"}, {"ukuran diubah", "sed -i '4s/ [0-9]* / 12 /' terbaru"}, {"tanpa tanda tangan", "sed -i '/^tanda/d' terbaru"},
        {"tanda tangan rusak", "sed -i 's/^tanda ..../tanda AAAA/' terbaru"}, {"tanda tangan kosong", "sed -i 's/^tanda .*/tanda /' terbaru"}, {"baris ditambah sesudahnya", "echo tambahan >> terbaru"}, {"baris disisipkan", "sed -i '2i 00 1 jahat' terbaru"},
        {"kosong", ": > terbaru"}, {"halaman web", "echo '<html>masuk dulu</html>' > terbaru"}, {"terpotong", "head -c 300 terbaru > t && mv t terbaru"}, {"NUL", "printf 'Rimakata 99.2.0\\n\\0\\n' > terbaru"},
    };
    for (size_t i = 0; i < ARRAY_LEN(bad); ++i) { release("99.2.0", NULL); sh("cd '%s/dist' && { %s; }", root, bad[i].how); CHECK(look() == UPDATE_REFUSED, "%s: %d", bad[i].what, (int)update_get().state); update_load(); usleep(50000); CHECK(update_get().state == UPDATE_REFUSED && untouched(), "%s", bad[i].what); }
    release("99.2.0", NULL); sh("head -c 200000 /dev/zero | tr '\\0' a > '%s/dist/terbaru'", root); CHECK(look() == UPDATE_NO_ANSWER && untouched()); /* no list is that long */
    release("99.2.0", NULL); sh("openssl ecparam -name prime256v1 -genkey -noout -out '%s/lain.pem' 2>/dev/null && openssl ec -in '%s/lain.pem' -pubout -out '%s/lain.pub' 2>/dev/null && rm '%s/dist/terbaru' && python3 -I tools/buat_terbaru.py 99.2.0 '%s/lain.pem' '%s/lain.pub' '%s/dist' > /dev/null", root, root, root, root, root, root, root);
    CHECK(look() == UPDATE_REFUSED && untouched()); /* signed, but by somebody else */
    /* Names that would leave the folder aren't used, whoever signed them. */
    static const char *const names[] = {"../data/terakhir", "/etc/passwd", "a/b", ".", "..", ".sembunyi", "", "nama dengan spasi", "namayangterlalupanjangsekaliuntuksebuahfilerilis"};
    for (size_t i = 0; i < ARRAY_LEN(names); ++i) {
        release("99.2.0", NULL); sh("cd '%s' && printf 'Rimakata 99.2.0\\n%064d 5 %%s\\n' '%s' > t && printf 'tanda %%s\\n' \"$(openssl dgst -sha256 -sign kunci.pem t | base64 -w0)\" > u && cat t u > dist/terbaru", root, 0, names[i]);
        CHECK(look() == UPDATE_REFUSED && untouched(), "%s", names[i]);
    }

    /* A file that isn't the one on the list. Nothing of the release may stay then, not even the files that were right. */
    static const struct { const char *what, *how, *ulah; update_state end; } broken[] = {
        {"satu huruf lain", "sed -i 's/^baru/bAru/' apps/rimakata/bt.sh", "", UPDATE_REFUSED}, {"program diubah", "printf x | dd of=apps/rimakata/rimakata bs=1 seek=1000000 conv=notrunc 2>/dev/null", "", UPDATE_REFUSED},
        {"lebih pendek", "truncate -s 1000000 apps/rimakata/rimakata", "", UPDATE_REFUSED}, {"lebih panjang", "echo tambahan >> apps/rimakata/rimakata", "", UPDATE_REFUSED},
        {"file tidak ada", "rm apps/rimakata/wifi.sh", "", UPDATE_NO_ANSWER}, {"putus di tengah", ":", "putus:rimakata", UPDATE_NO_ANSWER}, {"server rusak", ":", "rusak:rimakata", UPDATE_NO_ANSWER},
    };
    for (size_t i = 0; i < ARRAY_LEN(broken); ++i) {
        card(); release("99.2.0", NULL); put("ulah.txt", ""); CHECK(look() == UPDATE_THERE); put("ulah.txt", broken[i].ulah); sh("cd '%s/dist' && { %s; }", root, broken[i].how);
        CHECK(load() == broken[i].end, "%s: %d", broken[i].what, (int)update_get().state); CHECK(untouched(), "%s", broken[i].what); CHECK(radio_off());
    }
    unlink(at("ulah.txt"));
    /* A server that says nothing more is given up. One that is only slow isn't. */
    card(); release("99.2.0", NULL); test_idle_ms = 700; CHECK(look() == UPDATE_THERE); put("ulah.txt", "macet:rimakata"); t0 = now_ms(); CHECK(load() == UPDATE_NO_ANSWER && untouched() && now_ms() - t0 < 6000, "%d ms", (int)(now_ms() - t0));
    put("ulah.txt", "pelan:rimakata"); CHECK(look() == UPDATE_THERE && load() == UPDATE_DONE && installed("rimakata")); test_idle_ms = 15000;
    /* The first place doesn't answer: the second one does, and what the one lacks the other has. */
    card(); put("ulah.txt", "mati:rilis"); CHECK(look() == UPDATE_THERE && says("rilis.txt", "rilis2 terbaru")); CHECK(load() == UPDATE_DONE && installed("rimakata") && installed("wifi.sh"));
    card(); put("ulah.txt", ""); CHECK(look() == UPDATE_THERE); put("ulah.txt", "mati:rilis"); CHECK(load() == UPDATE_DONE && installed("rimakata"));
    card(); put("ulah.txt", "mati:rilis butir:rimakata"); CHECK(look() == UPDATE_THERE && load() == UPDATE_DONE && installed("rimakata"), "%d", (int)update_get().state); /* it may send as small pieces as it likes */
    put("ulah.txt", "mati:rilis mati:rilis2"); CHECK(look() == UPDATE_NO_ANSWER); unlink(at("ulah.txt"));
    update_forget(); update_start(folder, &dead, &two, changed); card(); CHECK(look() == UPDATE_THERE && load() == UPDATE_DONE && installed("rimakata")); /* it can't even be reached */
    update_forget(); update_start(folder, &dead, NULL, changed); CHECK(look() == UPDATE_NO_ANSWER); update_forget(); update_start(folder, &one, &two, changed);
    /* What this very folder would publish, looked at with the key that the app has inside. It isn't newer than this one, but it is genuine; and with one digit more it isn't. */
    if (file_exists("dist/terbaru")) {
        test_update_key = NULL; sh("rm -rf '%s/dist' && cp -r dist '%s/dist'", root, root); CHECK(look() == UPDATE_NEWEST, "dist/terbaru: %d", (int)update_get().state); sh("sed -i '1s/ / 9/' '%s/dist/terbaru'", root); CHECK(look() == UPDATE_REFUSED); test_update_key = key; release("99.2.0", NULL);
    }
    /* The Disc forgets the date. */
    test_clock_lost = true; card(); CHECK(look() == UPDATE_THERE && load() == UPDATE_DONE); test_clock_lost = false;

    /* A card that can't be written. */
    card(); CHECK(look() == UPDATE_THERE); sh("chmod a-w '%s/kartu'", root); CHECK(load() == UPDATE_NO_CARD); sh("chmod u+w '%s/kartu'", root); CHECK(untouched());
    /* The card is gone in the very last moment: it isn't said that all is well. */
    for (int i = 1; i <= 2; ++i) { card(); CHECK(look() == UPDATE_THERE); hw.card_fails = i; CHECK(load() == UPDATE_NO_CARD, "%d: %d", i, (int)update_get().state); hw.card_fails = 0; fake_card_settled(); }
    /* One file that can't be put in place, here because a folder has its name: the old ones are all still there. */
    card(); CHECK(look() == UPDATE_THERE); sh("cd '%s/kartu' && rm bt.sh && mkdir -p bt.sh/isi", root); CHECK(load() == UPDATE_NO_CARD && says("kartu/rimakata", "lama rimakata") && !flag("kartu/rimakata.baru") && !flag("kartu/wifi.sh.baru"));
    /* The power went in the middle of the last time: what is left over is cleared away, and only what is missing is fetched. */
    card(); sh("cd '%s' && cp dist/apps/rimakata/bt.sh kartu/bt.sh && echo sisa > kartu/rimakata.baru && echo sisa > kartu/wifi.sh.baru.tmp", root); lyrics_stop(); lyrics_start(NULL, &lyr, NULL); update_start(folder, &one, &two, changed);
    CHECK(update_get().state == UPDATE_IDLE); unlink(at("rilis.txt")); CHECK(look() == UPDATE_THERE && !flag("kartu/rimakata.baru") && !flag("kartu/wifi.sh.baru.tmp") && load() == UPDATE_DONE && installed("rimakata") && installed("bt.sh") && !says("rilis.txt", "bt.sh"));

    /* Changing one's mind: it ends at once and leaves nothing, and the next time it works. */
    card(); put("ulah.txt", "pelan:rimakata"); CHECK(look() == UPDATE_THERE); update_load(); for (int i = 0; i < 3000 && update_get().percent < 10; ++i) usleep(2000);
    CHECK(update_get().state == UPDATE_LOADING); t0 = now_ms(); update_forget(); CHECK(update_get().state == UPDATE_IDLE); CHECK(radio_off() && now_ms() - t0 < 2500, "%d ms", (int)(now_ms() - t0)); CHECK(untouched() && update_get().state == UPDATE_IDLE);
    unlink(at("ulah.txt")); CHECK(look() == UPDATE_THERE && load() == UPDATE_DONE);
    /* A song that wants its lyrics meanwhile waits for its turn, and gets them. It doesn't end the update. */
    card(); put("ulah.txt", "pelan:rimakata"); CHECK(look() == UPDATE_THERE); update_load(); while (update_get().state == UPDATE_LOADING && update_get().percent < 5) usleep(2000);
    lyrics_song b = {.duration_ms = 210000, .title = "Baru", .artist = "Band", .album = "Album"}; snprintf(b.path, sizeof(b.path), "%s/musik/Baru.flac", root); lyrics_request(&b, 1, true, false);
    CHECK(wait_for(30000) == UPDATE_DONE && installed("rimakata")); for (int i = 0; i < 3000 && lyrics_get(NULL) != LYR_READY; ++i) usleep(5000); CHECK(lyrics_get(NULL) == LYR_READY && radio_off());
    /* And the other way round: a search under way doesn't keep the one who looks for an update waiting. */
    lyrics_song slow = b; strcpy(slow.title, "Lambat"); snprintf(slow.path, sizeof(slow.path), "%s/musik/Lambat.flac", root); lyrics_request(&slow, 1, true, false); usleep(1500000); t0 = now_ms(); unlink(at("ulah.txt")); card(); CHECK(look() == UPDATE_THERE && now_ms() - t0 < 4000, "%d ms", (int)(now_ms() - t0));
    /* Closing the app in the middle of it is quick, and the card stays as it was. */
    put("ulah.txt", "pelan:rimakata"); update_load(); for (int i = 0; i < 3000 && update_get().percent < 10; ++i) usleep(2000);
    t0 = now_ms(); lyrics_stop(); CHECK(now_ms() - t0 < 3000 && !flag("radio") && untouched(), "%d ms", (int)(now_ms() - t0));

    /* A file that no version before had. */
    lyrics_start(NULL, &lyr, NULL); update_start(folder, &one, &two, changed); unlink(at("ulah.txt")); card(); unlink(at("kartu/wifi.sh")); CHECK(look() == UPDATE_THERE && load() == UPDATE_DONE && installed("wifi.sh") && installed("rimakata")); CHECK(fake_card_settled()); lyrics_stop();
    /* A server says what time it is when it begins to answer, and a big file takes a while from there. */
    test_clock_lost = true; clock_start(at("data/jam")); put("jam.txt", "Thu, 01 Jan 2032 10:00:00 GMT"); put("ulah.txt", "pelan:rimakata"); atomic_bool stop = false; char *big; size_t size; CHECK(http_init()); t0 = now_ms();
    CHECK(http_fetch(&one, "/apps/rimakata/rimakata", BIG + 100, &big, &size, NULL, &stop) == 200); long long took = (long long)(now_ms() - t0) / 1000, now = clock_now() - 1956564000; CHECK(took >= 3 && now >= took - 1 && now <= took + 1, "%lld sesudah %lld", now, took); free(big); http_free(); test_clock_lost = false; unlink(at("jam.txt"));

    }

    guard_stop(); char *trace = read_file(at("app/jejak.txt"), 1 << 18, NULL); CHECK(trace != NULL); if (!trace) return 1;
    static const char *const tells[] = {"update: 99.1.0 is there, ", "update: 99.1.0 is on the card", "update: this is the newest", "update: refused", "update: no answer", "update: the card can't be written"}, *const soft[] = {"update: a newer version was heard of", "update: this is the newest"}, *const never[] = {"Rumah", "rahasia", "localhost"};
    for (size_t i = 0; i < (quiet ? ARRAY_LEN(soft) : ARRAY_LEN(tells)); ++i) CHECK(strstr(trace, quiet ? soft[i] : tells[i]), "tidak ada: %s", quiet ? soft[i] : tells[i]); for (size_t i = 0; i < ARRAY_LEN(never); ++i) CHECK(!strstr(trace, never[i]), "ada: %s", never[i]);
    free(trace); free(ca); return CHECK_DONE(quiet ? "kabar pembaruan" : "pembaruan");
}
