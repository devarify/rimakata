/* The real release at GitHub, fetched by a released version's own code onto a pretend card: tools/periksa.sh github copies this into that version's tree and builds it there.
   argv: folder (port and ca.pem are not used); GH_LAMA and GH_BARU name the folders to begin with and to compare with, GH_VERSI the version expected. */
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "check.h"
#include "fake_hw.h"
#include "guard.h"
#include "lyrics.h"
#include "store.h"
#include "update.h"
#include "util.h"
static const char *root;
static char *at(const char *name) { static char p[8][500]; static int i; i = (i + 1) % 8; snprintf(p[i], 500, "%s/%s", root, name); return p[i]; }
static void changed(void) {}
static update_state wait_for(int ms) { for (uint64_t end = now_ms() + (uint64_t)ms;; usleep(2000)) { update_status s = update_get(); if ((s.state != UPDATE_LOOKING && s.state != UPDATE_LOADING) || now_ms() > end) return s.state; } }
static int sh(const char *what) { char c[2000]; snprintf(c, sizeof(c), what, root, root, root, root); return system(c); }
int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    root = argv[1]; const http_server none = {"localhost", "1", "", NULL};
    const http_server files = {.host = "raw.githubusercontent.com", .port = "443", .base = "/devarify/rimakata/main/dist", .accept = "*/*"}, api = {.host = "api.github.com", .port = "443", .base = "/repos/devarify/rimakata/contents/dist", .accept = "application/vnd.github.raw+json"};
    store_init(at("data")); mkdir(at("app"), 0755); static char d[600], a[600], folder[600]; snprintf(d, 600, "%s", at("data")); snprintf(a, 600, "%s", at("app")); snprintf(folder, 600, "%s", at("kartu")); guard_start(d, a);
    wifi_init("src/wifi.sh", at("disc.conf")); CHECK(wifi_save("52756d6168", "rahasia123")); lyrics_start(NULL, &none, NULL);
    for (int way = 0; way < 2; ++way) {
        sh("rm -rf '%s/kartu' && cp -r \"$GH_LAMA\" '%s/kartu'"); update_start(folder, way ? &none : &files, way ? &api : NULL, changed);
        uint64_t t = now_ms(); update_look(); update_state s = wait_for(40000); update_status u = update_get(); printf("%s: RK %s, keadaan %d, versi %s, %d byte, %d ms\n", way ? "api.github.com" : "raw.githubusercontent.com", RK_VERSION, (int)s, u.version, u.size, (int)(now_ms() - t));
        if (!strcmp(RK_VERSION, getenv("GH_VERSI"))) { CHECK(s == UPDATE_NEWEST); continue; }
        CHECK(s == UPDATE_THERE && !strcmp(u.version, getenv("GH_VERSI")), "%d %s", (int)s, u.version); if (s != UPDATE_THERE) continue;
        t = now_ms(); update_load(); s = wait_for(90000); printf("  terpasang: keadaan %d, %d ms\n", (int)s, (int)(now_ms() - t)); CHECK(s == UPDATE_DONE, "%d", (int)s);
        CHECK(sh("diff -r \"$GH_BARU\" '%s/kartu' && ls '%s/kartu'") == 0); CHECK(fake_card_settled());
    }
    update_forget(); lyrics_stop(); guard_stop(); return CHECK_DONE("GitHub yang sesungguhnya");
}
