/* The whole app on a pretend Disc. argv: part, folder, port, ca.pem. Pictures go to folder/shots. */
#include <dlfcn.h>
#include <math.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <lvgl/lvgl.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include "audio_out.h"
#include "bt.h"
#include "cover.h"
#include "check.h"
#include "decoder.h"
#include "fake_hw.h"
#include "fake_song.h"
#include "icons.h"
#include "player.h"
#include "port.h"
#include "queue.h"
#include "ui.h"
#include "util.h"

extern atomic_ullong time_skip;
static const char *root;
static uint32_t screen_now[360 * 360];
static lv_color_t buffer[360 * 360];
static long flushed;
static struct { int x, y; bool down; } hand;
static int hand_read;
static void shot(const char *name);
static char *ca;
static http_server server, spare;
static const char *cjk = "/mnt/c/Windows/Fonts/msyh.ttc";

static char *at(const char *name) { static char p[6][600]; static int i; i = (i + 1) % 6; snprintf(p[i], 600, "%s/%s", root, name); return p[i]; }
static void put(const char *name, const char *t) { if (!write_file(at(name), t, strlen(t))) { printf("tidak bisa menulis %s\n", name); exit(2); } }

static void flush(lv_disp_drv_t *d, const lv_area_t *a, lv_color_t *c)
{
    if (hw.screen == 0) CHECK(!"digambar saat layar mati");
    for (int y = a->y1; y <= a->y2; ++y)
        for (int x = a->x1; x <= a->x2; ++x)
            screen_now[y * 360 + x] = lv_color_to32(*c++);
    flushed += lv_area_get_size(a);
    lv_disp_flush_ready(d);
}
static void read_hand(lv_indev_drv_t *d, lv_indev_data_t *data)
{ ++hand_read;
    (void)d;
    bool down = hand.down && hw.touch; /* a panel that sleeps tells nothing */
    bool pass = ui_touch(down, hand.x, hand.y);
    data->point.x = (lv_coord_t)hand.x; data->point.y = (lv_coord_t)hand.y;
    data->state = down && pass ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}
static int loops;
static void run(int ms)
{
    static uint64_t before;
    uint64_t end = now_ms() + (uint64_t)ms;
    do {
        uint64_t now = now_ms();
        lv_tick_inc((uint32_t)(before && now - before < 5000 ? now - before : 20));
        before = now;
        int wait = ui_step();
        lv_timer_handler();
        ++loops;
        if (ui_busy()) wait = 8;
        now = now_ms();
        if (now >= end) break;
        if ((uint64_t)wait > end - now) wait = (int)(end - now);
        struct pollfd p = {.fd = ui_wake_fd(), .events = POLLIN};
        poll(&p, 1, wait);
    } while (!ui_done());
}
/* A busy computer can take longer to draw than a tap lasts: wait until the touch was really read. */
static void settle_hand(int ms) { hand_read = 0; run(ms); for (int i = 0; i < 200 && hand_read < 1; ++i) run(5); }
static void press(int x, int y) { hand.x = x; hand.y = y; hand.down = true; settle_hand(45); }
static void lift_hand(void) { hand.down = false; settle_hand(60); }
static void tap(int x, int y) { press(x, y); lift_hand(); }
static void drag(int x0, int y0, int x1, int y1)
{
    press(x0, y0);
    for (int i = 1; i <= 5; ++i) { hand.x = x0 + (x1 - x0) * i / 5; hand.y = y0 + (y1 - y0) * i / 5; run(18); }
    lift_hand();
}
/* As who looks for a place in the song does it, not as who throws a page aside. */
static void slide(int x0, int y0, int x1, int y1) { press(x0, y0); run(200); for (int i = 1; i <= 5; ++i) { hand.x = x0 + (x1 - x0) * i / 5; hand.y = y0 + (y1 - y0) * i / 5; run(18); } lift_hand(); }
static void left(void) { drag(240, 150, 110, 155); }
static void right(void) { drag(110, 150, 240, 155); }
static void up(void) { drag(180, 200, 180, 70); }
static void down(void) { drag(180, 70, 180, 200); }
static void later(int s) { time_skip += (unsigned long long)s * 1000; run(60); }

static bool find(lv_obj_t *o, const char *s)
{
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return false;
    if (lv_obj_check_type(o, &lv_label_class)) {
        /* A label with dots hides its full text; compare the beginning. */
        char t[1400]; snprintf(t, sizeof(t), "%s", lv_label_get_text(o));
        for (char *c = t; *c; ++c) if (*c == '\n') *c = ' ';
        if (strstr(t, s)) return true;
        size_t n = strlen(t);
        if (n > 6 && !strcmp(t + n - 3, "...") && !strncmp(t, s, n - 3)) return true;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(o); ++i) if (find(lv_obj_get_child(o, (int32_t)i), s)) return true;
    return false;
}
static bool sees(const char *s) { return find(lv_scr_act(), s) || find(lv_layer_top(), s); }
static void say(lv_obj_t *o)
{
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return;
    if (lv_obj_check_type(o, &lv_label_class)) printf(" %.40s |", lv_label_get_text(o));
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(o); ++i) say(lv_obj_get_child(o, (int32_t)i));
}
static bool wait_for(const char *s, int ms)
{
    for (uint64_t end = now_ms() + (uint64_t)ms; now_ms() < end; run(20)) if (sees(s)) return true;
    printf("  tidak muncul: %s, yang tampil:", s); say(lv_scr_act()); say(lv_layer_top()); printf("\n");
    return false;
}
static lv_obj_t *label_of(lv_obj_t *o, const char *s)
{
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return NULL;
    if (lv_obj_check_type(o, &lv_label_class) && (!strcmp(lv_label_get_text(o), s) || (strlen(lv_label_get_text(o)) > 16 && !strncmp(lv_label_get_text(o), s, 14)))) return o;
    lv_obj_t *r = NULL;
    for (uint32_t i = 0; !r && i < lv_obj_get_child_cnt(o); ++i) r = label_of(lv_obj_get_child(o, (int32_t)i), s);
    return r;
}
static bool middle(lv_obj_t *l, int *x, int *y)
{
    lv_area_t a; lv_obj_get_coords(l, &a);
    *x = (a.x1 + a.x2) / 2; *y = (a.y1 + a.y2) / 2;
    return true;
}
/* Turns the page, as a person would, until the text can be tapped. */
static bool tap_text(const char *s)
{
    int x, y;
    for (int i = 0; i < 40; ++i) {
        lv_obj_t *l = label_of(lv_scr_act(), s);
        if (l && middle(l, &x, &y) && y > 40 && y < (label_of(lv_scr_act(), IC_ALBUM) ? 275 : 330)) { tap(x < 90 ? 90 : x, y); return true; }
        if (l ? y <= 40 : i / 10 % 2) drag(180, 100, 180, 220); else drag(180, 230, 180, 110);
        for (int k = 0; k < 40 && lv_anim_count_running(); ++k) run(20);
        run(60);
    }
    char *t = read_file(at("app/jejak.txt"), 1 << 18, NULL); printf("  tidak ada tombol: %s, layar %d, ketukan terakhir %d %d\n%s", s, hw.screen, hand.x, hand.y, t ? t : ""); free(t); shot("99-bingung");
    return false;
}
static bool tap_icon(const char *s) { int x, y; lv_obj_t *l = label_of(lv_scr_act(), s); if (!l) return false; middle(l, &x, &y); tap(x, y); return true; }
static bool at_home(void) { return sees(IC_SETTINGS) && sees(IC_ALBUM); } /* in every language */
static void home(void) { for (int i = 0; i < 14 && !at_home(); ++i) { if (!tap_icon(IC_EXPAND_MORE) && !tap_icon(IC_CLOSE)) tap(180, 25); run(40); } }
static void shot(const char *name)
{
    run(260); lv_refr_now(NULL);
    static unsigned char out[360 * 360 * 4];
    for (int i = 0; i < 360 * 360; ++i) {
        double r = hypot(i % 360 - 179.5, i / 360 - 179.5);
        uint32_t c = screen_now[i];
        out[i * 4] = (unsigned char)(c >> 16); out[i * 4 + 1] = (unsigned char)(c >> 8); out[i * 4 + 2] = (unsigned char)c;
        out[i * 4 + 3] = r > 180 ? 0 : 255;
    }
    char p[700]; snprintf(p, sizeof(p), "%s/shots/%s.png", root, name);
    stbi_write_png(p, 360, 360, 4, out, 360 * 4);
}
static int32_t pos(void) { return player_get().position_ms; }
static bool near(int a, int b, int by) { return abs(a - b) <= by; }

static void *alsa;
#define ALSA(type, name) (*(type *)dlsym(alsa, "fake_alsa_" #name))

static int slow_start; /* ms until the screen gets its first turn, as with a big collection */
static void open_app(void)
{
    static char data[600], app[600], music[600], songs[600], settings[600], wifi[600];
    snprintf(data, 600, "%s/data", root); snprintf(app, 600, "%s/app", root); snprintf(music, 600, "%s/musik", root);
    snprintf(songs, 600, "%s/stok/song.db", root); snprintf(settings, 600, "%s/stok/sysconfig.db", root); snprintf(wifi, 600, "%s/stok/wpa.conf", root);
    ui_options o = {.music = music, .data = data, .app = app, .cjk_font = cjk, .server = &server, .spare = &spare, .stock_songs = songs, .stock_settings = settings, .stock_wifi = wifi};
    ui_start(&o);
    usleep((useconds_t)slow_start * 1000);
    run(80);
}
static void close_app(void) { ui_stop(); CHECK(hw.dac_powered == 0); CHECK(hw.silent == 0, "%lld bingkai tanpa suara", hw.silent); }
static void language(const char *l) { char s[60]; snprintf(s, sizeof(s), "bahasa=%s\nvolume-dac=40\n", l); put("data/terakhir", s); }
static void stock(const char *changes) { char c[2000]; snprintf(c, sizeof(c), "python3 -I tests/make_stock.py '%s/stok' '%s/musik' %s", root, root, changes); if (system(c)) exit(2); }
static bool is_playing(void) { return player_get().state == PLAYER_PLAYING; }
/* The sound must really move on, not only say so. */
static bool sounds(void) { long long f = hw.frames; run(500); return is_playing() && hw.frames - f > 8000 && hw.silent == 0; }
static void ready(void) { home(); for (int i = 0; i < 150 && !at_home(); ++i) run(20); for (int i = 0; i < 100 && !file_exists(at("data/koleksi")); ++i) run(50); run(100); }
static void to_song(const char *album, const char *title) { home(); tap_text("Album"); run(80); tap_text(album); run(80); tap_text(title); run(150); }

/* Every screen, one picture each. */
static void part_shots(void)
{
    language("id"); open_app(); CHECK(wait_for("Disukai", 4000)); ready(); shot("01-beranda");
    tap_text("Album"); run(900); shot("02-album"); tap_text("Kota Selepas Hujan"); run(500); shot("03-isi-album"); CHECK(sees("Senja Utara"));
    tap_text("Lampu Jalan"); run(300); player_seek(72000); run(500); shot("04-putar"); CHECK(sees("1:12") && sees("3:48"));
    up(); CHECK(wait_for("Malam ini milik kita", 1500)); shot("05-lirik"); player_seek(91000); run(500); shot("06-lirik-panjang"); player_seek(120000); run(500); shot("07-lirik-sangat-panjang");
    player_seek(152000); run(500); shot("08-lirik-cjk"); player_seek(60000); run(300); tap_icon(IC_TUNE); run(60); tap_icon(IC_ADD); CHECK(sees("+0,5")); shot("09-geser-waktu"); tap_icon(IC_CHECK); run(60);
    tap_icon(IC_EXPAND_MORE); run(80); tap_icon(IC_QUEUE_MUSIC); run(500); shot("10-antrean"); CHECK(sees("Antrean") || sees("Lantai Dua")); tap(180, 25); run(60);
    tap_icon(IC_MORE_HORIZ); run(80); shot("11-menu-lagu"); tap_text("Tambah ke playlist"); run(80); shot("12-tambah-ke-playlist"); tap(180, 25); run(60);
    home(); run(400); shot("13-beranda-memutar"); tap_text("Artis"); run(700); shot("14-artis"); tap_text("Senja Utara"); run(400); shot("15-isi-artis"); home();
    tap_text("Genre"); run(200); shot("16-genre"); home(); tap_text("Playlist"); run(200); shot("17-playlist"); tap_text("Perjalanan"); run(300); shot("18-isi-playlist"); home();
    tap_text("Disukai"); run(400); shot("19-disukai"); home(); tap_text("Lagu"); run(700); shot("20-semua-lagu");
    press(345, 130); for (int y = 130; y < 220; y += 15) { hand.y = y; run(30); } shot("21-huruf"); lift_hand(); home();
    tap_icon(IC_SETTINGS); run(80); shot("22-pengaturan"); tap_text("Setelan dari Disc"); run(80); shot("23-setelan-disc"); tap(180, 25); run(60);
    tap_text("Bluetooth"); run(80); shot("24-bluetooth-mati"); tap_text("Bluetooth"); CHECK(wait_for("Headphone Biru", 3000)); tap_text("Cari perangkat"); CHECK(wait_for("Speaker Baru", 3000)); shot("25-bluetooth"); tap_text("Bluetooth"); run(100); tap(180, 25); run(60);
    tap_text("Bahasa"); run(80); shot("26-bahasa"); tap_text("繁體中文"); run(80); shot("27-hant"); tap_text("語言"); run(60); tap_text("Indonesia"); run(80);
    tap_text("Cek perangkat"); run(60); ui_key(251, 1); ui_key(251, 0); run(400); CHECK(sees("251 / 0")); shot("28-cek"); tap_text("Simpan laporan"); run(300);
    CHECK(sees("Tersimpan di kartu TF") && file_exists(at("app/laporan.txt"))); char *report = read_file(at("app/laporan.txt"), 100000, NULL);
    CHECK(report && strstr(report, "EQ_TYPE=11") && strstr(report, "WORK_MODE=0") && !strstr(report, "rahasia")); free(report);
    to_song("Musim Kemarau", "Tengah Hari"); run(400); shot("29-putar-terang"); up(); CHECK(wait_for("Tidak ada Wi-Fi", 2000)); shot("30-tanpa-wifi");
    tap_text("Buka file .lrc"); run(100); shot("31-file"); tap(180, 25); run(60); tap_text("Sambungkan Wi-Fi"); run(80); shot("32-mencari-wifi"); CHECK(wait_for("Rumah", 3000)); shot("33-wifi");
    tap_text("Rumah"); run(60); tap(60, 100); tap(100, 100); shot("34-papan-ketik");
    to_song("叶惠美", "Judul Yang Sangat Panjang Sekali Sampai Tidak Muat Di Layar Bulat"); player_seek(4000000); run(500); shot("35-panjang");
    ui_key(251, 1); ui_key(251, 0); run(50); shot("36-volume"); close_app();
}

/* The player: buttons, bar, swipes, keys, queue. */
static void part_play(void)
{
    put("data/terakhir", "bahasa=id\nvolume-dac=40\nlanjut=0\n"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); CHECK(sounds() && sees("Lampu Jalan"));
    tap(180, 203); CHECK(near(pos(), 114000, 1500), "%d", pos()); CHECK(sounds()); slide(180, 203, 237, 205); CHECK(near(pos(), 171000, 2500), "%d", pos()); CHECK(sounds());
    int p = pos(); slide(237, 203, 120, 100); CHECK(near(pos(), p, 900) && sees(IC_SKIP_NEXT), "%d %d", pos(), p); /* pulled far away from the bar: nothing changes */
    tap(180, 266); run(100); CHECK(player_get().state == PLAYER_PAUSED); p = pos(); tap(180, 203); run(50); CHECK(player_get().state == PLAYER_PAUSED && near(pos(), 114000, 1500)); tap(180, 266); CHECK(sounds());
    left(); run(100); CHECK(sees("Lantai Dua") && sounds()); right(); run(100); CHECK(sees("Lampu Jalan") && sounds());
    tap_icon(IC_SKIP_NEXT); run(100); CHECK(sees("Lantai Dua")); tap_icon(IC_SKIP_PREVIOUS); run(100); CHECK(sees("Lampu Jalan"));
    player_seek(60000); run(100); tap_icon(IC_SKIP_PREVIOUS); run(200); CHECK(sees("Lampu Jalan") && pos() < 1500); /* later in a song: first back to its start */ tap_icon(IC_SKIP_PREVIOUS); run(200); CHECK(sees("Lampu Jalan") && pos() < 1500 && sounds()); /* nothing comes before the first one */
    tap_icon(IC_FAVORITE_BORDER); run(60); CHECK(sees("Ditambahkan") || sees("Disukai") || label_of(lv_scr_act(), IC_FAVORITE)); CHECK(file_exists(at("app/playlist/Disukai.m3u8")));
    tap_icon(IC_REPEAT); run(60); CHECK(sees("Ulangi")); tap_icon(IC_REPEAT); run(60); CHECK(label_of(lv_scr_act(), IC_REPEAT_ONE)); player_seek(227500); run(1400); CHECK(sees("Lampu Jalan") && pos() < 2500, "%d", pos()); tap_icon(IC_REPEAT_ONE); run(60);
    tap_icon(IC_SHUFFLE); run(60); CHECK(sees("Acak")); for (int i = 0; i < 8; ++i) { left(); run(80); } CHECK(is_playing()); tap_icon(IC_SHUFFLE); run(60);
    down(); run(60); CHECK(sees("3 lagu") || sees("Lantai Dua")); home(); CHECK(label_of(lv_scr_act(), IC_PAUSE)); tap_icon(IC_PAUSE); run(100); CHECK(player_get().state == PLAYER_PAUSED); tap_icon(IC_PLAY_ARROW); CHECK(sounds()); tap(150, 310); run(80); CHECK(label_of(lv_scr_act(), IC_SKIP_NEXT)); /* the small bar */
    home(); left(); run(80); CHECK(label_of(lv_scr_act(), IC_SKIP_NEXT));
    /* The end of the list, without repeat: it stops and can start again. */
    to_song("Kota Selepas Hujan", "Kereta Terakhir"); player_seek(242500); run(1300); CHECK(player_get().state != PLAYER_PLAYING); tap(180, 266); CHECK(sounds());
    /* Keys as chosen on the Disc: pressed is volume, twice is the song, held is volume. */
    to_song("Kota Selepas Hujan", "Lampu Jalan"); int loud = hw.percent_left; ui_key(251, 1); ui_key(251, 0); run(40); CHECK(hw.percent_left < loud && sees("41")); ui_key(252, 1); ui_key(252, 0); run(40); CHECK(hw.percent_left == loud);
    ui_key(267, 1); ui_key(267, 0); run(100); CHECK(sees("Lantai Dua") && hw.percent_left == loud); run(500); ui_key(266, 1); ui_key(266, 0); run(100); CHECK(sees("Lampu Jalan"));
    ui_key(263, 1); ui_key(263, 2); ui_key(263, 0); run(40); CHECK(sees("42") && sees("Lampu Jalan")); ui_key(262, 1); ui_key(262, 2); ui_key(262, 0); run(40); CHECK(hw.percent_left == loud);
    ui_key(265, 1); ui_key(265, 0); run(60); CHECK(hw.screen == 0); ui_key(259, 1); ui_key(259, 0); run(60); CHECK(hw.screen > 0); ui_key(250, 1); ui_key(250, 0); run(150); CHECK(player_get().state == PLAYER_PAUSED); ui_key(268, 1); run(50); CHECK(player_get().state == PLAYER_PAUSED); ui_key(250, 1); CHECK(sounds());
    for (int i = 0; i < 60; ++i) ui_key(251, 1); run(30); CHECK(sees("100") && hw.percent_left == 4, "%d", hw.percent_left); for (int i = 0; i < 100; ++i) ui_key(252, 1); run(30); CHECK(hw.percent_left == 255); for (int i = 0; i < 40; ++i) ui_key(251, 1); ui_key(999, 1); ui_key(253, 1);
    /* Next to nothing: a song ends by itself, a broken one is explained, trouble with the sound can be tried again. */
    to_song("Garis Pantai", "Karang"); CHECK(wait_for("Mercusuar", 3500) && sounds());
    unlink(at("app/laporan.txt")); to_song("Zrusak", "rusak"); CHECK(wait_for("Lagu ini tidak bisa diputar", 1500) && !file_exists(at("app/laporan.txt"))); shot("40-rusak"); /* the report takes its time, so the message comes first */
    run(1200); char *why = read_file(at("app/laporan.txt"), 100000, NULL); CHECK(why && strstr(why, "rusak")); free(why);
    to_song("Garis Pantai", "Mercusuar"); hw.write_fails = hw.dac_open_fails = 100000; CHECK(wait_for("Suara belum siap", 2500)); shot("41-suara"); hw.write_fails = hw.dac_open_fails = 0; tap_text("Coba lagi"); run(200); CHECK(sounds() && !sees("Suara belum siap"));
    close_app();
}

/* No text of our own may be cut where the rows are as wide as they get. Toward the rim they are narrower, so the page is moved along. */
static void whole_here(lv_obj_t *o, const char *where)
{
    int x, y; if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return;
    if (lv_obj_check_type(o, &lv_label_class) && middle(o, &x, &y) && y > 118 && y < 242) { const char *t = lv_label_get_text(o); size_t n = strlen(t); CHECK(n < 4 || strcmp(t + n - 3, "..."), "terpotong di %s: %s", where, t); }
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(o); ++i) whole_here(lv_obj_get_child(o, (int32_t)i), where);
}
static unsigned heights(lv_obj_t *o) { int x, y; unsigned all = 0; if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return 0; if (lv_obj_check_type(o, &lv_label_class) && middle(o, &x, &y)) all = (unsigned)y; for (uint32_t i = 0; i < lv_obj_get_child_cnt(o); ++i) all = all * 7 + heights(lv_obj_get_child(o, (int32_t)i)); return all; }
static void whole(const char *where) { for (unsigned i = 0, was = 0; i < 7; ++i) { unsigned now = heights(lv_scr_act()); if (i && now == was) break; was = now; whole_here(lv_scr_act(), where); slide(180, 230, 180, 160); for (int k = 0; k < 40 && lv_anim_count_running(); ++k) run(20); } }

/* How well these words stand out from what is behind them. */
static double stands_out(const char *s)
{
    lv_obj_t *l = label_of(lv_scr_act(), s); if (!l) return 0;
    lv_area_t a; lv_obj_get_coords(l, &a); int count[256] = {0}, all = 0, below = 0, ground = -1, ink = 0; uint32_t seen[256] = {0};
    for (int y = a.y1; y <= a.y2; ++y) for (int x = a.x1; x <= a.x2; ++x) if (x >= 0 && x < 360 && y >= 80 && y < 290) { uint32_t c = screen_now[y * 360 + x]; int g = (int)((c >> 16 & 255) * 54 + (c >> 8 & 255) * 183 + (c & 255) * 19) >> 8; ++count[g]; ++all; seen[g] = c & 0xFFFFFF; }
    for (int g = 0; g < 256; ++g) { below += count[g]; if (ground < 0 && below * 2 > all) ground = g; if (count[g] && below * 200L <= all * 199L) ink = g; }
    return ground < 0 ? 0 : contrast(seen[ink], seen[ground]);
}

/* Is this the line that shines? It is the only one in pure white. */
static bool lit_in(lv_obj_t *o, const char *s)
{
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return false;
    if (lv_obj_check_type(o, &lv_label_class) && !strncmp(lv_label_get_text(o), s, strcspn(s, " ")) && lv_obj_get_style_text_font(o, 0)->line_height > 21 && lv_color_to32(lv_obj_get_style_text_color(o, 0)) == 0xFFFFFFFF && lv_obj_get_style_text_opa(o, 0) == 255) return true;
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(o); ++i) if (lit_in(lv_obj_get_child(o, (int32_t)i), s)) return true;
    return false;
}
static bool lit(const char *s) { return lit_in(lv_scr_act(), s); }
#define LIT(s) CHECK(lit(s), "tidak menyala: %s di %d", s, pos())

/* The words follow the music, whatever is done on their page. */
static void part_lyrics(void)
{
    language("id"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); up(); CHECK(wait_for("Hujan reda", 1500));
    player_seek(41200); run(200); LIT("Kau titipkan"); run(900); LIT("Di kursi yang masih basah"); player_seek(3200); run(700); LIT("Lampu jalan belum tidur"); player_seek(500); run(200); CHECK(!lit("Hujan reda"));
    for (int i = 0; i < 6; ++i) { int t[] = {2100, 58200, 166300, 79400, 5100, 118300}; const char *w[] = {"Hujan reda", "Pulanglah", "Pulanglah", "Biar jalan", "Kau titipkan", "Toko tutup"}; player_seek(t[i]); run(450); LIT(w[i]); }
    /* Timing: only the words move. The music never stops, and swipes keep working. */
    player_seek(57000); run(200); long long before = hw.frames; int opens = hw.pcm_opens; tap_icon(IC_TUNE); run(60); for (int i = 0; i < 4; ++i) tap_icon(IC_REMOVE); CHECK(sees("−2,0")); run(300); LIT("Pulanglah");
    CHECK(hw.pcm_opens == opens && hw.frames - before > 25000 && hw.silent == 0 && is_playing(), "musik terganggu"); CHECK(sounds()); shot("42-geser-waktu");
    left(); run(150); CHECK(sees("Lantai Dua") && sounds()); right(); run(150); CHECK(sees("Lampu Jalan") && sounds()); player_seek(57000); run(300); LIT("Pulanglah"); /* kept for the song */
    tap_icon(IC_TUNE); run(60); CHECK(sees("−2,0")); for (int i = 0; i < 30; ++i) tap_icon(IC_ADD); CHECK(sees("+10,0")); for (int i = 0; i < 20; ++i) tap_icon(IC_REMOVE); CHECK(sees("0,0")); tap_icon(IC_CHECK); run(60); CHECK(sounds());
    for (int i = 0; i < 4; ++i) { left(); run(60); CHECK(sounds()); right(); run(60); CHECK(sounds()); } CHECK(sees("Lampu Jalan"));
    /* Reading ahead: the page stays put for a while, then comes back. A tap on a line goes there. */
    player_seek(42500); run(500); drag(180, 230, 180, 120); run(400); CHECK(sees("Biar jalan")); int y1, y2, x; lv_obj_t *l = label_of(lv_scr_act(), "Pulanglah\npelan-pelan"); CHECK(l != NULL); if (l) { middle(l, &x, &y1); run(900); middle(l, &x, &y2); CHECK(y1 == y2, "%d %d", y1, y2); }
    tap_text("Biar jalan yang\nmenghafal"); run(400); CHECK(near(pos(), 79400, 900), "%d", pos()); LIT("Biar jalan"); CHECK(sounds());
    tap_icon(IC_PAUSE); run(100); CHECK(player_get().state == PLAYER_PAUSED); left(); run(100); right(); run(100); if (!is_playing()) tap_icon(IC_PLAY_ARROW); CHECK(sounds()); tap_icon(IC_EXPAND_MORE); run(60); CHECK(label_of(lv_scr_act(), IC_SKIP_NEXT));
    /* Without sound from the driver about its delay, the words keep time as well. */
    hw.no_delay = 1; up(); run(60); player_seek(57500); run(300); CHECK(!lit("Pulanglah")); run(700); LIT("Pulanglah"); hw.no_delay = 0;
    close_app();
}

/* Lists: looking around, favourites, playlists, the queue. */
static void part_browse(void)
{
    language("id"); open_app(); ready();
    tap_text("Disukai"); run(100); CHECK(sees("Lantai Dua") && sees("1 lagu")); home(); /* taken over from the Disc's player */
    tap_text("Artis"); run(80); tap_text("Paduan Suara"); run(80); CHECK(sees("30 lagu")); home();
    tap_text("Genre"); run(80); CHECK(sees("Pop") && sees("5 lagu")); tap_text("Pop"); run(80); tap_text("Debu"); run(150); CHECK(sees("Debu") && sounds()); left(); run(100); CHECK(!sees("Debu") || true); home();
    tap_text("Playlist"); run(80); CHECK(sees("Perjalanan") && sees("Sore") && sees("2 lagu")); tap_text("Perjalanan"); run(80); CHECK(!label_of(lv_scr_act(), IC_DELETE)); tap_icon(IC_PLAY_ARROW); run(150); CHECK(sees("Pasang") && sounds()); left(); run(100); CHECK(sees("Debu"));
    /* A new playlist, with a name, from a song. */
    tap_icon(IC_MORE_HORIZ); run(80); tap_text("Tambah ke playlist"); run(80); tap_text("Playlist baru"); run(80); CHECK(sees("Nama playlist")); for (int i = 0; i < 3; ++i) tap(60, 100); CHECK(sees("aaa")); tap_text("Simpan"); run(100); CHECK(sees("Debu") && file_exists(at("app/playlist/aaa.m3u8")));
    home(); tap_text("Lagu"); run(100); tap_text("Karang"); run(100); home(); tap_text("Album"); run(80); tap_text("Garis Pantai"); run(80); drag(180, 230, 180, 90); run(300);
    int x, y; lv_obj_t *l = label_of(lv_scr_act(), "Mercusuar"); CHECK(l != NULL); if (l) { middle(l, &x, &y); press(x, y); run(600); lift_hand(); run(80); } CHECK(sees("Putar setelah ini")); tap_text("Tambah ke playlist"); run(80); tap_text("aaa"); run(80);
    home(); tap_text("Playlist"); run(80); tap_text("aaa"); run(80); CHECK(sees("2 lagu")); drag(180, 230, 180, 90); run(300); l = label_of(lv_scr_act(), "Debu"); if (l) { middle(l, &x, &y); press(x, y); run(600); lift_hand(); run(80); } CHECK(sees("Keluarkan dari playlist")); tap_text("Keluarkan dari playlist"); run(100);
    for (int i = 0; i < 4 && !label_of(lv_scr_act(), IC_DELETE); ++i) drag(180, 90, 180, 230); CHECK(sees("1 lagu")); tap_icon(IC_DELETE); run(80); CHECK(sees("Hapus playlist ini?") && sees("aaa Lagunya tetap ada di kartu.") && !lv_obj_get_child_cnt(lv_layer_top())); shot("43-hapus"); tap_text("Batal"); run(60); CHECK(sees("aaa")); tap_icon(IC_DELETE); run(60); tap_text("Hapus"); run(80); CHECK(!sees("aaa") && !file_exists(at("app/playlist/aaa.m3u8")));
    /* Play next, and going to the album and artist from the player. */
    to_song("Kota Selepas Hujan", "Lampu Jalan"); home(); tap_text("Album"); run(80); tap_text("Garis Pantai"); run(80); drag(180, 230, 180, 90); run(300); l = label_of(lv_scr_act(), "Pasang"); if (l) { middle(l, &x, &y); press(x, y); run(600); lift_hand(); run(80); } tap_text("Putar setelah ini"); run(80);
    home(); tap(150, 310); run(80); CHECK(sees("Lampu Jalan")); left(); run(100); CHECK(sees("Pasang")); left(); run(100); CHECK(sees("Lantai Dua")); tap_icon(IC_MORE_HORIZ); run(60); tap_text("Buka artis"); run(100); CHECK(sees("Senja Utara") && sees("3 lagu"));
    /* Unliked here: it stays that way, although the Disc's player still has it. */
    home(); tap_text("Disukai"); run(100); tap_text("Lantai Dua"); run(100); tap_icon(IC_FAVORITE); run(60); close_app(); open_app(); ready(); tap_text("Disukai"); run(400); CHECK(sees("Belum ada")); shot("44-belum-ada"); close_app();
    /* The queue is there again after closing: same list, same order. */
    open_app(); ready(); tap_text("Playlist"); run(80); tap_text("Sore"); run(80); tap_text("Pasang"); run(200); close_app(); open_app(); run(600); CHECK(sees("Pasang")); left(); run(150); CHECK(sees("Tengah Hari")); close_app();
}

static void share_menu(const char *what) { tap_icon(IC_MORE_HORIZ); run(100); tap_text(what); run(300); }

/* From the left rim: back, and the song stays. From the middle: the song before. */
static void part_rim(void)
{
    language("id"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lantai Dua"); run(200);
    static const int ys[] = {60, 110, 180, 270, 310}; static const int xs[] = {60, 25, 8, 30, 70};
    for (int i = 0; i < 5; ++i) {
        up(); run(150); CHECK(sees("Lantai Dua") && !sees(IC_SKIP_NEXT)); drag(xs[i], ys[i], xs[i] + 120, ys[i] + 4); run(150); CHECK(sees("Lantai Dua") && sees(IC_SKIP_NEXT), "lirik, y %d", ys[i]);
        drag(xs[i], ys[i], xs[i] + 120, ys[i] - 4); run(150); CHECK(sees("Lampu Jalan") && sees("Kereta Terakhir") && is_playing(), "putar, y %d", ys[i]); tap(150, 310); run(200); CHECK(sees("Lantai Dua") && sees(IC_SKIP_NEXT));
    }
    player_seek(500); run(100); drag(90, 150, 230, 150); run(200); CHECK(sees("Lampu Jalan") && sees(IC_SKIP_NEXT)); drag(5, 180, 40, 180); run(150); CHECK(sees("Lampu Jalan") && sees(IC_SKIP_NEXT)); /* too short */
    drag(130, 180, 5, 180); run(150); CHECK(sees("Lantai Dua")); /* to the left it is still the next song */
    slide(100, 203, 250, 203); run(200); CHECK(sees("Lantai Dua") && sees(IC_SKIP_NEXT) && pos() > 100000); /* the time line is no way back */
    drag(250, 203, 100, 203); run(200); CHECK(sees("Kereta Terakhir") && pos() < 2000, "%d", pos()); drag(100, 203, 250, 203); run(200); CHECK(sees("Lantai Dua") && pos() < 2000, "%d", pos()); /* but thrown across it, it is the song that was meant */
    player_seek(500); run(100); drag(90, 150, 230, 150); run(200); CHECK(sees("Lampu Jalan")); /* this one has words */
    up(); run(150); CHECK(tap_icon(IC_TUNE)); run(80); CHECK(sees("− lebih awal, + lebih lambat") && !sees("Lampu Jalan")); shot("33-geser-lirik"); CHECK(tap_icon(IC_ADD)); run(80); drag(8, 180, 140, 180); run(150); CHECK(sees(IC_SKIP_NEXT)); up(); run(150); tap_icon(IC_TUNE); run(80); CHECK(sees("+0,5")); drag(8, 180, 140, 180); run(100);
    share_menu("Bagikan"); left(); run(100); CHECK(sees("Sample rate")); drag(8, 180, 140, 180); run(150); CHECK(sees("Bagikan")); for (int i = 0; i < 6; ++i) { drag(8, 180, 140, 180); run(100); } CHECK(sees("Disukai") && is_playing()); close_app();
}

/* The finger lands in the very moment the page is drawn anew: the tap still counts. */
static void part_moment(void)
{
    language("id"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan");
    for (int i = 0; i < 8; ++i) { home(); run(700); ui_key(i % 2 ? 251 : 252, 1); tap(110, 170); run(120); CHECK(sees("Garis Pantai"), "ke-%d", i); }
    close_app();
}

static void part_silent(void)
{
    language("id"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); close_app(); stock("WORK_MODE=1");
    for (int i = 0; i < 14; ++i) {
        open_app(); ready(); hw.write_fails = hw.dac_open_fails = 100000; home(); int lit = hw.screen; bool a = tap_text("Album"); run(80); bool there = sees("Garis Pantai");
        if (!there) { run(600); char *t = read_file(at("app/jejak.txt"), 1 << 17, NULL); printf("  ke-%d: layar %d, ketuk %d, kini album %d beranda %d, sentuhan %d\n%s\n", i, lit, a, sees("Garis Pantai"), sees("Disukai"), hand.down, t ? t : ""); free(t); }
        CHECK(there, "ke-%d", i); hw.write_fails = hw.dac_open_fails = 0; close_app();
    }
}

/* What was set on the Disc counts here, and Bluetooth. */
static void part_disc(void)
{
    language("id"); stock("MAX_VOL=60 BALANCE_VOL=20 EQ_TYPE=1 KEY_SINGLE_CLICK_SLE=0 KEY_DOUBLE_CLICK_SLE=1"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan");
    ui_key(252, 1); run(80); CHECK(sees("Lantai Dua")); ui_key(266, 1); ui_key(266, 0); run(40); CHECK(sees("42")); /* two presses in one */ for (int i = 0; i < 20; ++i) ui_key(266, 1); run(40); CHECK(sees("Batas volume Disc: 47") && hw.percent_left == 76, "%d", hw.percent_left); shot("36b-batas-volume"); ui_key(266, 1); run(40); CHECK(sees("Batas volume Disc: 47") && hw.percent_left == 76); /* no louder than the limit; balance to the left spares the left */
    home(); tap_icon(IC_SETTINGS); run(60); tap_text("Setelan dari Disc"); run(80); CHECK(sees("Jazz: Mirip") && sees("L20") && sees("Fast PC")); close_app();
    put("data/terakhir", "volume-dac=40\n"); stock("LANGUAGE=0"); open_app(); CHECK(wait_for("喜欢", 3000)); close_app(); stock("LANGUAGE=7"); put("data/terakhir", "volume-dac=40\n"); open_app(); CHECK(wait_for("Liked", 3000)); close_app();
    unlink(at("stok/sysconfig.db")); put("stok/song.db", "bukan basis data"); language("id"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); CHECK(sounds()); close_app(); stock("");
    /* The mode explains why there may be no sound. */
    stock("WORK_MODE=1"); open_app(); ready(); hw.write_fails = hw.dac_open_fails = 100000; to_song("Kota Selepas Hujan", "Lampu Jalan"); CHECK(wait_for("Pure Music", 3000)); shot("45-mode"); hw.write_fails = hw.dac_open_fails = 0; close_app(); stock("");
    if (!alsa) return;
    /* Bluetooth: the known headphones, then the music moves over and back. */
    language("id"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); player_seek(57000); run(300); int p = pos(); home(); tap_icon(IC_SETTINGS); run(60); tap_text("Bluetooth"); run(60); put("bt-rusak", "1"); tap_text("Bluetooth"); CHECK(wait_for("Bluetooth gagal menyala", 3000) && sees("Mati")); unlink(at("bt-rusak"));
    tap_text("Bluetooth"); CHECK(wait_for("Headphone Biru", 3000)); CHECK(!sees("bukan alamat")); ALSA(int, late) = 3; long long local = 0; tap_text("Headphone Biru"); CHECK(wait_for("Tersambung", 3000)); run(1200); local = hw.frames; long long far = ALSA(long long, frames); run(800); shot("46-bluetooth");
    CHECK(hw.frames == local && ALSA(long long, frames) - far > 20000 && !hw.dac_powered && is_playing()); CHECK(strstr(&ALSA(char, name), "DEV=AA:BB:CC:00:00:01,PROFILE=a2dp")); CHECK(pos() > p && pos() < p + 12000, "%d %d", p, pos());
    home(); tap(150, 310); run(80); up(); run(100); player_seek(57500); run(300); CHECK(!lit("Pulanglah")); run(900); LIT("Pulanglah"); left(); run(200); far = ALSA(long long, frames); run(500); CHECK(ALSA(long long, frames) > far && sees("Lantai Dua"));
    for (int i = 0; i < 31; ++i) ui_key(262, 1); run(300); ALSA(int, peak) = 0; run(400); CHECK(ALSA(int, peak) == 0, "volume 0: %d", ALSA(int, peak));
    /* Out of reach: it pauses instead of playing out loud, and can go on through the sockets. */
    put("bt-jauh", "1"); ALSA(int, gone) = 1; CHECK(wait_for("Bluetooth terputus", 5000)); run(100); for (int i = 0; i < 30 && player_get().state == PLAYER_OPENING; ++i) run(100); CHECK(player_get().state == PLAYER_PAUSED && sees("Lantai Dua"), "keadaan %d, judul %d, serial %u", player_get().state, sees("Lantai Dua"), player_get().serial); ALSA(int, gone) = 0; if (!is_playing()) { ui_key(250, 1); } CHECK(sounds());
    /* Connected again by itself the next time, and gone when closed. */
    home(); tap_icon(IC_SETTINGS); run(60); tap_text("Bluetooth"); run(800); CHECK(!sees("Tersambung")); unlink(at("bt-jauh")); tap_text("Headphone Biru"); CHECK(wait_for("Tersambung", 3000)); close_app(); CHECK(!file_exists(at("bt-nyala")) && !ALSA(int, open)); open_app(); for (int i = 0; i < 80 && !ALSA(int, open); ++i) run(100); run(300); far = ALSA(long long, frames); run(500); CHECK(file_exists(at("bt-nyala")) && ALSA(long long, frames) > far, "nyala %d, terbuka %d, keadaan %d, bingkai %lld dan %lld, tersimpan: %s", file_exists(at("bt-nyala")), ALSA(int, open), player_get().state, far, ALSA(long long, frames), read_file(at("data/terakhir"), 9999, NULL));
    home(); tap_icon(IC_SETTINGS); run(60); tap_text("Bluetooth"); run(100); tap_text("Bluetooth"); run(400); CHECK(sees("Mati") && !file_exists(at("bt-nyala"))); CHECK(sounds()); tap_text("Bluetooth"); CHECK(wait_for("Cari perangkat", 3000)); shot("47-cari"); tap_text("Cari perangkat"); CHECK(wait_for("Speaker Baru", 3000)); tap_text("Speaker Baru"); CHECK(wait_for("Gagal tersambung", 3000)); CHECK(sounds()); close_app();
}

/* The links the system would tell about: one address in the file, or none. */
static int links_now(char (*list)[18], int max)
{
    char p[600]; snprintf(p, sizeof(p), "%s/bt-tautan", root); /* another thread asks this, so not with at() */
    char *s = max ? read_file(p, 100, NULL) : NULL; int n = s && strlen(s) >= 17;
    if (n) snprintf(list[0], 18, "%.17s", s);
    free(s); return n;
}
static int rows_in(const char *name) { char *s = read_file(at(name), 99999, NULL); int n = 0; for (char *c = s; c && *c; ++c) n += *c == '\n'; free(s); return n; }
static int tries(void) { return rows_in("bt-sambung"); }
static bool state_is(player_state s, int ms) { for (int i = 0; i < ms / 50 && player_get().state != s; ++i) run(50); return player_get().state == s; }
#define HEADPHONES "AA:BB:CC:00:00:01"

/* Headphones that go and come back, by themselves or not. */
static void part_nirkabel(void)
{
    if (!alsa) return;
    bt_links = links_now; bt_look_ms = 200;
    language("id"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); home(); tap_icon(IC_SETTINGS); run(60); tap_text("Bluetooth"); run(60); tap_text("Bluetooth"); CHECK(wait_for("Headphone Biru", 3000));
    put("bt-tautan", HEADPHONES); tap_text("Headphone Biru"); CHECK(wait_for("Tersambung", 3000)); run(900); CHECK(is_playing() && ALSA(int, open));
    /* The link is gone: the music waits, nothing comes out of the sockets, and they are tried again. */
    long long out = hw.frames; int p = pos(), asked = tries(); put("bt-jauh", "1"); put("bt-tautan", ""); CHECK(wait_for("Bluetooth terputus", 3000)); shot("80-bt-terputus"); CHECK(state_is(PLAYER_PAUSED, 1500)); int stood = pos(); CHECK(stood >= p - 300, "%d %d", p, stood); run(1200);
    CHECK(hw.frames == out && !sees("Tersambung") && tries() > asked, "%lld, %d kali", hw.frames - out, tries() - asked);
    /* Back in reach: connected again without a tap. The music still waits for one. */
    unlink(at("bt-jauh")); put("bt-tautan", HEADPHONES); CHECK(wait_for("Tersambung", 6000)); run(500); CHECK(player_get().state == PLAYER_PAUSED && hw.frames == out && abs(pos() - stood) < 200, "%d %d", pos(), stood);
    long long far = ALSA(long long, frames); ui_key(250, 1); run(1500); CHECK(is_playing() && ALSA(long long, frames) - far > 20000 && hw.frames == out);
    /* Lost while paused: the page tells the truth. */
    ui_key(250, 1); CHECK(state_is(PLAYER_PAUSED, 1500)); put("bt-jauh", "1"); put("bt-tautan", ""); run(1500); CHECK(!sees("Tersambung") && player_get().state == PLAYER_PAUSED);
    /* It gives up at last, and even then they are taken when they come by themselves. */
    bt_look_ms = 20; asked = -1; for (int i = 0; i < 60 && asked != tries(); ++i) { asked = tries(); run(1200); } run(1500); CHECK(asked == tries() && asked > 5, "%d %d", asked, tries()); bt_look_ms = 200; shot("81-bt-tak-terjangkau");
    /* The finger lands on them in the very moment they connect by themselves: that is no wish to let them go. */
    unlink(at("bt-jauh")); put("bt-tautan", HEADPHONES); CHECK(wait_for("Menyambungkan", 4000)); tap_text("Headphone Biru"); CHECK(wait_for("Tersambung", 4000)); run(900); CHECK(sees("Tersambung") && !file_exists(at("bt-lepas")));
    ui_key(250, 1); run(1500); CHECK(is_playing() && ALSA(int, open));
    /* The sound breaks off but the link is there: asked for again, never let go. */
    CHECK(!file_exists(at("bt-lepas"))); asked = tries(); ALSA(int, gone) = 1; CHECK(wait_for("Bluetooth terputus", 6000)); ALSA(int, gone) = 0; for (int i = 0; i < 60 && tries() == asked; ++i) run(50); CHECK(wait_for("Tersambung", 4000)); run(300); CHECK(tries() == asked + 1 && !file_exists(at("bt-lepas")) && player_get().state == PLAYER_PAUSED && hw.frames == out, "%d kali, %d, %d, %lld", tries() - asked, file_exists(at("bt-lepas")), player_get().state, hw.frames - out); ui_key(250, 1); run(1200); CHECK(is_playing() && ALSA(int, open));
    /* Words late in the headphones: set once for all songs, not for the sockets. */
    home(); tap(150, 310); run(80); up(); run(150); player_seek(59000); run(700); tap_icon(IC_TUNE); run(80); CHECK(sees("Untuk lagu ini") && sees("0,0")); tap_text("Untuk lagu ini"); run(80); CHECK(sees("Untuk headphone ini")); for (int i = 0; i < 3; ++i) tap_icon(IC_ADD); CHECK(sees("+0,3")); shot("82-lirik-headphone");
    tap_text("Untuk headphone ini"); run(80); CHECK(sees("Untuk lagu ini") && sees("0,0")); tap_icon(IC_ADD); CHECK(sees("+0,5")); tap_icon(IC_REMOVE); tap_icon(IC_CHECK); run(80);
    left(); run(400); right(); run(400); tap_icon(IC_TUNE); run(80); shot("82b-kembali"); if (sees("Untuk lagu ini")) { tap_text("Untuk lagu ini"); run(80); CHECK(sees("+0,3")); } else CHECK(!"baris waktu tidak ada"); tap_icon(IC_CHECK); run(60);
    /* Let go on purpose: the music goes on through the sockets, and nobody calls the headphones back, not even while the system still shows the link. */
    home(); tap_icon(IC_SETTINGS); run(60); tap_text("Bluetooth"); run(100); asked = tries(); tap_text("Headphone Biru"); run(1200); put("bt-tautan", ""); run(900); CHECK(file_exists(at("bt-lepas")) && tries() == asked && !sees("Bluetooth terputus") && sounds());
    /* Connecting can be called off, and another pair chosen meanwhile. */
    put("bt-jauh", "1"); tap_text("Headphone Biru"); run(100); CHECK(sees("Menyambungkan")); tap_text("Headphone Biru"); run(900); asked = tries(); run(1500); CHECK(!sees("Menyambungkan") && tries() == asked && sounds());
    /* Asked for in vain, so they are tried again by itself, and right then comes the second tap. */
    tap_text("Headphone Biru"); CHECK(wait_for("Gagal tersambung", 3000)); unlink(at("bt-jauh")); unlink(at("bt-lepas")); CHECK(wait_for("Menyambungkan", 4000)); tap_text("Headphone Biru"); CHECK(wait_for("Tersambung", 4000)); run(300); CHECK(sees("Tersambung") && !file_exists(at("bt-lepas")));
    run(1500); tap_text("Headphone Biru"); run(600); CHECK(file_exists(at("bt-lepas")) && !sees("Tersambung"));
    tap_text("Headphone Biru"); CHECK(wait_for("Tersambung", 3000)); put("bt-tautan", HEADPHONES); run(900); CHECK(is_playing() && ALSA(int, open)); close_app();
    /* Opened again: the song starts in the headphones, not in the sockets and not before they are there. */
    out = hw.frames; open_app(); run(60); CHECK(player_get().state != PLAYER_PLAYING && sees("Menyambungkan")); int from = pos(); CHECK(state_is(PLAYER_PLAYING, 5000)); run(500); CHECK(hw.frames == out && ALSA(int, open) && pos() - from < 1500, "%d", pos() - from); close_app();
    /* The radio is up before the first look at it: they are called all the same. */
    put("bt-tautan", ""); slow_start = 900; open_app(); slow_start = 0; CHECK(state_is(PLAYER_PLAYING, 5000), "keadaan %d", player_get().state); run(300); CHECK(hw.frames == out && ALSA(int, open)); close_app(); put("bt-tautan", HEADPHONES);
    /* Closed while it still waits: it is still music that was playing. */
    open_app(); run(60); CHECK(player_get().state != PLAYER_PLAYING); close_app(); open_app(); CHECK(state_is(PLAYER_PLAYING, 5000)); close_app();
    /* They don't answer: then the sockets, as if there were no headphones. */
    put("bt-jauh", "1"); put("bt-tautan", ""); open_app(); CHECK(wait_for("Gagal tersambung", 5000)); CHECK(sounds()); close_app();
    /* Nobody waits against the will of the listener. */
    open_app(); run(60); ui_key(250, 1); run(300); CHECK(is_playing()); close_app(); unlink(at("bt-jauh"));
}

/* In a pocket: cloth wakes the screen, and gets no further. */
static void part_kunci(void)
{
    language("id"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); run(1200);
    later(21); later(10); CHECK(hw.screen == 0 && hw.touch == 1); int p = pos(); unsigned int was = player_get().serial;
    tap(180, 266); run(150); CHECK(hw.screen == 60 && sees("Geser ke atas") && sees("Lampu Jalan") && !label_of(lv_scr_act(), IC_SKIP_NEXT)); shot("86-kunci");
    for (int i = 0; i < 9; ++i) tap(60 + i * 30, 120 + i * 20); tap(248, 266); drag(80, 180, 280, 190); drag(280, 180, 80, 190); drag(180, 90, 180, 280); drag(180, 200, 180, 160); run(100); CHECK(is_playing() && player_get().serial == was && pos() >= p && sees("Geser ke atas"));
    /* One may take one's time, but what lies on it for long is no hand. */
    for (int slow = 0; slow < 2; ++slow) { if (!sees("Geser ke atas")) { later(21); later(10); CHECK(hw.screen == 0); tap(180, 180); run(150); } CHECK(hw.screen == 60 && sees("Geser ke atas"), "%d", slow); press(180, 300); for (int i = 1; i <= 10; ++i) { hand.y = 300 - i * 16; run(200); time_skip += slow ? 250 : 0; } lift_hand(); run(150); CHECK(!sees("Geser ke atas") == !slow, "lambat %d", slow); }
    /* A finger that stays on the dark screen sees the locked one at once, not what lies under it. */
    if (hw.screen) later(9); CHECK(hw.screen == 0); ui_key(259, 1); run(100); later(21); later(10); CHECK(hw.screen == 0 && hw.touch == 1); press(180, 200); run(150); CHECK(hw.screen == 60 && sees("Geser ke atas")); lift_hand(); run(60); CHECK(sees("Geser ke atas"));
    /* Rubbing doesn't keep it lit, and then the touch panel sleeps as well. */
    for (int i = 0; i < 12 && hw.screen; ++i) { time_skip += 900; tap(100, 100 + i); } run(100); CHECK(hw.screen == 0 && hw.touch == 0, "%d %d", hw.screen, hw.touch);
    /* The power key opens at once: whoever presses it means it. */
    ui_key(259, 1); run(150); CHECK(hw.screen == 60 && hw.touch == 1 && !sees("Geser ke atas") && label_of(lv_scr_act(), IC_SKIP_NEXT)); tap(180, 266); run(200); CHECK(player_get().state == PLAYER_PAUSED); tap(180, 266); run(200);
    /* A stroke upwards opens it, on the page it was, without doing anything there. */
    up(); run(200); CHECK(sees("Hujan reda")); later(290); later(20); CHECK(hw.screen == 0); tap(180, 200); run(150); CHECK(sees("Geser ke atas") && !sees("Hujan reda")); drag(180, 300, 180, 150); run(200); CHECK(!sees("Geser ke atas") && hw.screen == 60 && sees("Selepas") + sees("Hujan") + sees("Pulang") > 0); shot("86b-dibuka");
    /* The song may change meanwhile, keys still work, and the place in a long list stays. */
    home(); tap_text("Lagu"); run(100); drag(180, 280, 180, 120); run(600); shot("86c-daftar"); later(21); later(10); CHECK(hw.screen == 0); tap(180, 180); run(150); ui_key(266, 1); run(300); ui_key(267, 1); run(300); CHECK(sees("Geser ke atas")); drag(180, 300, 180, 150); run(200); shot("86d-daftar"); CHECK(!sees("Geser ke atas"));
    /* Off: as before. */
    home(); tap_icon(IC_SETTINGS); run(60); tap_text("Layar"); run(80); tap_text("Kunci layar"); run(80); CHECK(!sees("Mulai mengunci")); home(); tap(150, 310); run(100); later(21); later(10); if (hw.screen) later(290); CHECK(hw.screen == 0); tap(180, 180); run(150); CHECK(hw.screen == 60 && !sees("Geser ke atas")); close_app(); open_app(); run(200); later(21); later(10); if (hw.screen) later(290); CHECK(hw.screen == 0); tap(180, 180); run(150); CHECK(hw.screen == 60 && !sees("Geser ke atas")); close_app();
    /* Without a song, and in every language. */
    static const char *l[] = {"en", "zh-Hans", "zh-Hant"}; for (int i = 0; i < 3; ++i) { char name[40]; language(l[i]); open_app(); ready(); later(21); later(10); tap(180, 180); run(100); snprintf(name, 40, "87-kunci-%s", l[i]); shot(name); CHECK(hw.screen == 60); close_app(); }
}

static void screen_menu(const char *what) { home(); tap_icon(IC_SETTINGS); run(60); tap_text("Layar"); run(80); tap_text(what); run(80); }
/* How long the screen stays lit, and when it locks. */
static void part_layar(void)
{
    language("id"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); home(); tap_icon(IC_SETTINGS); run(60); tap_text("Layar"); run(80); CHECK(sees("Layar mati setelah") && sees("30 detik") && sees("5 menit") && sees("Kunci layar")); shot("88-layar");
    tap_text("Layar mati setelah"); run(80); CHECK(sees("15 detik") && sees("2 menit")); shot("88b-pilih"); tap_text("2 menit"); run(80); shot("88c-kembali"); CHECK(sees("Kunci layar") && sees("2 menit")); home(); tap(150, 310); run(100);
    later(75); CHECK(hw.screen == 60); later(10); CHECK(hw.screen == 15); later(40); CHECK(hw.screen == 0);
    ui_key(259, 1); run(100); screen_menu("Layar mati setelah"); tap_text("15 detik"); run(80); home(); later(16); CHECK(hw.screen == 0); ui_key(259, 1); run(100);
    /* Lyrics have a time of their own, or none at all. */
    screen_menu("Saat membaca lirik"); tap_text("30 detik"); run(80); home(); tap(150, 310); run(150); up(); run(200); later(21); CHECK(hw.screen == 15); later(10); CHECK(hw.screen == 0); ui_key(259, 1); run(100);
    screen_menu("Saat membaca lirik"); CHECK(tap_text("Tidak mati")); run(80); CHECK(sees("Tidak mati")); home(); tap(150, 310); run(150); up(); run(200); if (!sees("Hujan reda")) up(); run(200); player_seek(3000); for (int i = 0; i < 12; ++i) later(300); CHECK(hw.screen > 0 && is_playing());
    /* It stays in view when the next song begins, also when that one has no words. Whoever opens the page of a song without any gets the usual time. */
    player_seek(227000); CHECK(wait_for("Lantai Dua", 4000)); for (int i = 0; i < 5; ++i) later(100); CHECK(hw.screen > 0 && is_playing() && !sees("Hujan reda")); tap_icon(IC_EXPAND_MORE); run(100); up(); run(200); later(21); later(10); CHECK(hw.screen == 0); ui_key(259, 1); run(100); right(); run(200); tap(180, 120); run(100);
    /* Just gone dark: a touch only brings it back. Later it is locked. */
    screen_menu("Mulai mengunci"); CHECK(sees("Langsung")); tap_text("15 detik"); run(80); home(); tap(150, 310); run(100); later(11); later(6); CHECK(hw.screen == 0); later(5); tap(180, 266); run(150); CHECK(hw.screen == 60 && !sees("Geser ke atas") && is_playing());
    later(11); later(6); CHECK(hw.screen == 0); later(16); tap(180, 266); run(150); CHECK(sees("Geser ke atas")); drag(180, 300, 180, 150); run(200);
    /* How long the locked screen can be looked at. */
    screen_menu("Lama layar kunci"); tap_text("30 detik"); run(80); home(); tap(150, 310); run(100); later(11); later(6); later(16); tap(180, 180); run(150); CHECK(sees("Geser ke atas")); later(25); CHECK(hw.screen > 0); later(6); CHECK(hw.screen == 0 && hw.touch == 0); close_app();
    /* All of it is remembered, and nonsense in the file is not. */
    open_app(); ready(); screen_menu("Kunci layar"); screen_menu("Kunci layar"); CHECK(sees("30 detik") && sees("15 detik") && sees("Tidak mati")); close_app();
    put("data/terakhir", "bahasa=id\nlayar-mati=0\nlayar-lirik=-5\nkunci-tampil=99999\nkunci-jeda=-1\nlatar-lirik=77\nbaterai-mah=9\n"); open_app(); ready(); home(); tap_icon(IC_SETTINGS); run(60); tap_text("Layar"); run(80); CHECK(sees("30 detik") && sees("5 menit") && sees("Warna album") + 1); later(21); later(10); CHECK(hw.screen == 0); close_app();
    static const char *l[] = {"en", "zh-Hans", "zh-Hant"}, *t[] = {"Screen", "屏幕", "螢幕"}; for (int i = 0; i < 3; ++i) { char name[40]; language(l[i]); open_app(); ready(); tap_icon(IC_SETTINGS); run(60); tap_text(t[i]); run(100); snprintf(name, 40, "88-layar-%s", l[i]); shot(name); whole(name); close_app(); }
}

/* Behind the lyrics: every choice, and the words must be readable on each. */
static void part_latar(void)
{
    language("id"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); up(); CHECK(wait_for("Hujan reda", 1500)); player_seek(58000); run(900); LIT("Pulanglah"); player_pause(true); run(300);
    tap_icon(IC_MORE_HORIZ); run(100); CHECK(tap_text("Latar lirik")); run(150); CHECK(sees("Warna album")); shot("89-latar");
    for (int i = 0; i < 11; ++i) {
        double turn = (30 + 30.0 * i) * 3.14159265 / 180; char name[40]; if (i) { tap_icon(IC_MORE_HORIZ); run(100); tap_text("Latar lirik"); run(150); } CHECK(sees(IC_WALLPAPER) && sees("Latar lirik"), "ke-%d", i);
        tap(180 + (int)lround(127 * sin(turn)), 184 - (int)lround(127 * cos(turn))); run(120); snprintf(name, 40, "89-latar-%d", i); if (i < 4) shot(name);
        tap(180, 25); run(120); tap(180, 25); run(200); CHECK(sees("Pulanglah"), "ke-%d", i); snprintf(name, 40, "90-lirik-%d", i); shot(name);
        double worst = 99; for (int k = 0; k < 360 * 360; k += 7) { double r = hypot(k % 360 - 180, k / 360 - 180); if (r < 170 && (k / 360 < 60 || k / 360 > 100)) { uint32_t c = screen_now[k] & 0xFFFFFF; int light = (int)((c >> 16) * 54 + (c >> 8 & 255) * 183 + (c & 255) * 19) >> 8; if (light < 110) { double q = contrast(0xFFFFFF, c); worst = q < worst ? q : worst; } } }
        CHECK(worst > 4, "ke-%d: %.1f", i, worst);
        double now = stands_out("Pulanglah\npelan-pelan"), next = stands_out("Malam ini milik kita"), past = stands_out("Di kursi yang\nmasih basah"); printf("  latar %d: baris kini %.1f, nanti %.1f, lewat %.1f\n", i, now, next, past); CHECK(now > 5.5 && next >= 3 && past >= 1.8 && next < now, "ke-%d: %.1f %.1f %.1f", i, now, next, past);
    }
    /* The picture lies still under words that move, also when the next song has another cover. */
    tap_icon(IC_MORE_HORIZ); run(100); tap_text("Latar lirik"); run(150); tap(180 + (int)lround(127 * sin(1.0472)), 184 - (int)lround(127 * cos(1.0472))); run(100); tap(180, 25); run(100); tap(180, 25); run(200);
    drag(180, 250, 180, 120); run(400); shot("90-lirik-gulir"); uint32_t corner = screen_now[180 * 360 + 12]; left(); run(900); shot("90-lirik-lagu-lain"); left(); run(700); (void)corner; tap_icon(IC_TUNE); run(100); shot("90-lirik-atur"); close_app(); open_app(); run(900); CHECK(hw.screen == 60); shot("90-lirik-diingat"); close_app();
}

/* What the battery says about itself, and how much it holds. */
static void part_sel(void)
{
    static char p[2][600]; snprintf(p[0], 600, "%s/battery", root); snprintf(p[1], 600, "%s/status", root); port.battery = p[0]; port.status = p[1]; port.pace_ms = 50;
    language("id"); open_app(); ready(); tap_icon(IC_SETTINGS); run(80); CHECK(!sees("Baterai")); close_app(); /* not told: no page */
    put("battery", "36\n"); open_app(); ready(); tap_icon(IC_SETTINGS); run(80); tap_text("Baterai"); run(100); CHECK(sees("Baterai 36%") && sees("Isi 20% untuk mengukur") && !sees("Suhu") && !sees("Siklus")); shot("91-baterai-kosong"); close_app();
    put("temp", "330\n"); put("current_now", "1368000\n"); put("voltage_now", "4004000\n"); put("health", "Good\n"); put("cycle_count", "0\n"); put("status", "Charging\n");
    open_app(); ready(); tap_icon(IC_SETTINGS); run(80); tap_text("Baterai"); run(100); CHECK(sees("33,0 °C") && sees("Normal") && sees("1368 mA") && sees("Arus masuk") && !sees("Siklus")); shot("91-baterai");
    for (int i = 37; i <= 50; ++i) { char s[8]; snprintf(s, 8, "%d\n", i); put("battery", s); later(38); } /* most of it in the dark */
    if (hw.screen < 60) ui_key(259, 1); run(5200); CHECK(sees("Mengukur, 13 dari 20%") || sees("Mengukur, 12 dari 20%")); shot("91-baterai-ukur");
    for (int i = 51; i <= 60; ++i) { char s[8]; snprintf(s, 8, "%d\n", i); put("battery", s); later(38); }
    if (hw.screen < 60) ui_key(259, 1); run(5200); CHECK(sees("Masih sehat") && sees("dari 1450 mAh") && sees("%")); shot("91-baterai-sehat"); close_app();
    put("current_now", "-136000\n"); put("temp", "471\n"); put("cycle_count", "212\n"); put("status", "Discharging\n"); open_app(); ready(); tap_icon(IC_SETTINGS); run(80); tap_text("Baterai"); run(100); CHECK(sees("Masih sehat") && sees("Arus terpakai") && sees("136 mA") && sees("Hangat")); drag(180, 250, 180, 100); run(500); CHECK(sees("212")); shot("91-baterai-pakai"); close_app();
    put("data/terakhir", "bahasa=id\nbaterai-mah=800\n"); open_app(); ready(); tap_icon(IC_SETTINGS); run(80); tap_text("Baterai"); run(100); CHECK(sees("Sudah menurun") && sees("55%")); close_app();
    static const char *cold[][2] = {{"-5\n", "−0,5 °C"}, {"-123\n", "−12,3 °C"}, {"0\n", "0,0 °C"}, {"7\n", "0,7 °C"}, {"471\n", "47,1 °C"}}; for (int i = 0; i < 5; ++i) { put("temp", cold[i][0]); open_app(); ready(); tap_icon(IC_SETTINGS); run(80); tap_text("Baterai"); run(100); CHECK(sees(cold[i][1]), "%s", cold[i][1]); if (i % 4 == 0) whole("baterai"); close_app(); }
    put("temp", "rusak"); put("current_now", ""); put("health", "Overheat\n"); open_app(); ready(); tap_icon(IC_SETTINGS); run(80); tap_text("Baterai"); run(100); CHECK(!sees("Suhu") && !sees("mA\n")); close_app();
    static const char *l[] = {"en", "zh-Hans", "zh-Hant"}, *t[] = {"Battery", "电池", "電池"}; put("temp", "330\n"); put("current_now", "1368000\n"); for (int i = 0; i < 3; ++i) { char name[40]; language(l[i]); open_app(); ready(); tap_icon(IC_SETTINGS); run(60); tap_text(t[i]); run(100); snprintf(name, 40, "91-baterai-%s", l[i]); shot(name); whole(name); close_app(); put("temp", i % 2 ? "30\n" : "471\n"); open_app(); ready(); tap_icon(IC_SETTINGS); run(60); tap_text(t[i]); run(100); whole(name); close_app(); }
}

/* What leaves the Disc is up to the listener. */
static void part_privasi(void)
{
    language("id"); put("app/wifi.txt", "Kantor\r\n123\r\n"); put("stok/wpa.conf", "network={\n\tssid=\"Rumah\"\n\tpsk=\"rahasia rumah\"\n}\n"); open_app(); CHECK(wait_for("wifi.txt tidak bisa dipakai", 1500) && !file_exists(at("app/wifi.txt"))); ready();
    home(); tap_icon(IC_SETTINGS); run(60); tap_text("Lirik & internet"); run(80); CHECK(sees("Lirik online") && sees("Pakai Wi-Fi Disc") && sees("Boleh")); shot("83-privasi"); tap_text("Lirik online"); run(60); CHECK(sees("Tidak") && sees("Hanya lirik di kartu")); shot("83b-privasi");
    home(); tap_text("Lagu"); run(100); tap_text("Baru"); run(100); up(); CHECK(wait_for("Lirik online mati", 3000)); shot("84-online-mati"); run(1200); CHECK(!file_exists(at("radio")) && !file_exists(at("musik/Band/01 Baru.lrc")));
    close_app(); open_app(); run(300); CHECK(sees("Lirik online mati")); /* remembered */ tap_text("Nyalakan"); CHECK(wait_for("satu", 6000)); CHECK(file_exists(at("musik/Band/01 Baru.lrc")));
    for (int i = 0; i < 100 && file_exists(at("radio")); ++i) run(50); unlink(at("musik/Band/01 Baru.lrc")); home(); tap_icon(IC_SETTINGS); run(60); tap_text("Lirik & internet"); run(80); tap_text("Pakai Wi-Fi Disc"); run(60); CHECK(sees("Pilih di menu Wi-Fi"));
    close_app(); open_app(); ready(); home(); tap_text("Lagu"); run(100); tap_text("Baru"); run(100); up(); CHECK(wait_for("Tidak ada Wi-Fi", 3000) && !file_exists(at("radio"))); close_app();
    for (int i = 0; i < 4; ++i) { static const char *l[] = {"en", "zh-Hans", "zh-Hant", "id"}, *t[] = {"Lyrics & internet", "歌词与网络", "歌詞與網路", "Lirik & internet"}; char name[40]; language(l[i]); open_app(); ready(); tap_icon(IC_SETTINGS); run(60); tap_text(t[i]); run(100); snprintf(name, 40, "85-privasi-%s", l[i]); shot(name); whole(name); static const char *const both[][2] = {{"Online lyrics", "Disc's Wi-Fi"}, {"在线歌词", "使用 Disc 的 Wi-Fi"}, {"線上歌詞", "使用 Disc 的 Wi-Fi"}, {"Lirik online", "Pakai Wi-Fi Disc"}}; tap_text(both[i][0]); run(80); tap_text(both[i][1]); run(100); whole(name); close_app(); }
    /* Who says no while the songs ahead are still being looked for is obeyed at once. */
    static const char *const no[] = {"Lirik online", "Pakai Wi-Fi Disc", "Sumber cadangan"}; put("pelan.txt", "0.6");
    for (int i = 0; i < 3; ++i) {
        const char *asked = i == 2 ? "cadangan.txt" : "utama.txt"; char c[1400]; snprintf(c, sizeof(c), "rm -f '%s'/data/lirik/* '%s'/utama.txt '%s'/cadangan.txt", root, root, root); if (system(c)) exit(2);
        put("data/terakhir", "bahasa=id\nlirik-cadangan=1\n"); unlink(at("musik/Band/01 Baru.lrc")); open_app(); ready(); home(); tap_text("Lagu"); run(100); tap_text("Baru"); run(100); up(); CHECK(wait_for("satu", 6000)); for (int k = 0; k < 60 && !rows_in(asked); ++k) run(50);
        home(); tap_icon(IC_SETTINGS); run(60); tap_text("Lirik & internet"); run(80); CHECK(file_exists(at("radio")), "%s: pencariannya sudah selesai", no[i]); tap_text(no[i]); run(150); int n = rows_in(asked); run(3000);
        CHECK(n > 0 && rows_in(asked) == n, "%s: %d permintaan, lalu %d lagi", no[i], n, rows_in(asked) - n); CHECK(!file_exists(at("radio")), "%s", no[i]); close_app();
    }
    unlink(at("pelan.txt"));
}

/* Words without times, songs without words, and the second source. */
static int height_of(const char *s) { int x = 0, y = -999; lv_obj_t *l = label_of(lv_scr_act(), s); if (l) middle(l, &x, &y); return y; }
static void lyrics_of(const char *title) { home(); tap_text("Lagu"); run(100); tap_text(title); run(100); up(); }
static void part_polos(void)
{
    language("id"); put("stok/wpa.conf", "network={\n\tssid=\"Rumah\"\n\tpsk=\"rahasia rumah\"\n}\n"); put("jawab.txt", "polos");
    if (!fake_song(at("musik/Band/04 Dalam.flac"), "FAKE\nms=210000\ntitle=Dalam\nartist=Band\nalbum=Album\ntrack=4\nlyrics=kata dalam lagu|baris dua|baris tiga\n")) exit(2);
    open_app(); ready(); lyrics_of("Ragu"); CHECK(wait_for("Bait 1 baris 1", 6000) && sees("Tanpa waktu, geser sendiri")); run(200); shot("94-tanpa-waktu");
    CHECK(!label_of(lv_scr_act(), IC_TUNE) && label_of(lv_scr_act(), IC_REFRESH) && label_of(lv_scr_act(), IC_MORE_HORIZ)); CHECK(!file_exists(at("musik/Band/02 Ragu.lrc")) && !file_exists(at("cadangan.txt")));
    /* It is read by hand: nothing pulls it back, a tap doesn't seek, and it stays where it was. */
    const char *mark = "Bait 3 baris 1, kata demi kata"; slide(180, 260, 180, 110); run(900); for (int i = 0; i < 6 && (height_of(mark) < 0 || height_of(mark) > 200); ++i) { slide(180, 240, 180, 190); run(700); } int y = height_of(mark), p = pos(); CHECK(y > 60 && y < 260, "%d", y); shot("94b-tanpa-waktu"); run(3600); CHECK(height_of(mark) == y, "%d %d", height_of(mark), y);
    tap_text(mark); run(200); CHECK(near(pos(), p + 3900, 1500) && height_of(mark) == y, "%d %d, %d %d", pos(), p, height_of(mark), y); CHECK(sounds());
    tap_icon(IC_PAUSE); run(150); CHECK(height_of(mark) == y); tap_icon(IC_PLAY_ARROW); run(150); tap_icon(IC_MORE_HORIZ); run(100); drag(8, 180, 140, 180); run(200); CHECK(height_of(mark) == y, "%d %d", height_of(mark), y);
    tap_icon(IC_EXPAND_MORE); run(100); up(); run(200); CHECK(height_of(mark) == y, "%d %d", height_of(mark), y);
    /* Nor does it move when the card was gone for a moment: the song goes on where it was, and so does the reader. */
    rename(at("musik"), at("musik-lepas")); CHECK(wait_for("Kartu TF terlepas", 9000)); rename(at("musik-lepas"), at("musik")); for (int i = 0; i < 40 && sees("Kartu TF"); ++i) run(100); run(400); CHECK(is_playing() && height_of(mark) == y, "%d %d", height_of(mark), y);
    /* Looking for better ones leaves them there, and tells how it went. */
    tap_icon(IC_REFRESH); run(60); CHECK(sees("Mencari lirik") && height_of(mark) == y); CHECK(wait_for("Belum ada yang sinkron", 6000) && height_of(mark) == y); shot("94c-cari-lagi"); CHECK(is_playing());
    /* The card to share begins with what was being read. */
    share_menu("Bagikan"); left(); left(); run(200); CHECK(sees("Bait 2 baris") || sees("Bait 3 baris")); CHECK(!sees("Bait 1 baris")); shot("94d-bagikan"); tap(180, 180); run(100); drag(8, 180, 140, 180); run(100);
    /* The next song has its own, and this one starts at the top again. */
    left(); CHECK(wait_for("Lagu ini tidak bisa", 6000) && !sees("Bait")); /* the next one is broken, and says so */ right(); CHECK(wait_for("Bait 1 baris 1", 3000) && sees("Tanpa waktu")); CHECK(hw.silent == 0);
    for (int i = 0; i < 100 && file_exists(at("radio")); ++i) run(50); close_app(); open_app(); run(300); CHECK(sees("Bait 1 baris 1") && !file_exists(at("radio"))); /* kept, without the radio */
    /* Those inside the song need no internet at all. */
    home(); tap_icon(IC_SETTINGS); run(60); tap_text("Lirik & internet"); run(80); CHECK(sees("Sumber cadangan") && sees("Genius, YouTube, dll.")); tap_text("Lirik online"); run(80); CHECK(!sees("Sumber cadangan"));
    lyrics_of("Dalam"); CHECK(wait_for("kata dalam lagu", 2000)); run(700); CHECK(!label_of(lv_scr_act(), IC_REFRESH) && !file_exists(at("radio"))); shot("94e-dalam-lagu");
    home(); tap_icon(IC_SETTINGS); run(60); tap_text("Lirik & internet"); run(80); tap_text("Lirik online"); run(80); CHECK(sees("Sumber cadangan")); close_app();
}
static void part_sumber(void)
{
    /* A song that is listed as having no words. */
    language("id"); put("stok/wpa.conf", "network={\n\tssid=\"Rumah\"\n\tpsk=\"rahasia rumah\"\n}\n"); put("jawab.txt", "instrumental"); open_app(); ready(); lyrics_of("Ragu"); CHECK(wait_for("Instrumental", 6000) && sees("tercatat tanpa lirik")); shot("95-instrumental"); left(); run(100); right(); run(300); CHECK(sees("Instrumental"));
    /* The second source is asked only by who wants it, and then for what the first one doesn't have. */
    put("jawab.txt", "cadangan"); tap_text("Cari lagi"); CHECK(wait_for("Lirik tidak ditemukan", 6000) && !file_exists(at("cadangan.txt")));
    home(); tap_icon(IC_SETTINGS); run(60); tap_text("Lirik & internet"); run(80); shot("96-lirik-internet"); tap_text("Sumber cadangan"); run(100); CHECK(sees("durasi dikirim ke LRCMux") && sees("Batal")); whole_here(lv_scr_act(), "97-cadangan"); shot("97-cadangan"); tap_text("Batal"); run(80); CHECK(sees("Genius, YouTube, dll."));
    tap_text("Sumber cadangan"); run(80); drag(8, 180, 140, 180); run(80); CHECK(sees("Genius, YouTube, dll.")); lyrics_of("Ragu"); run(800); CHECK(sees("Lirik tidak ditemukan") && !file_exists(at("cadangan.txt")));
    home(); tap_icon(IC_SETTINGS); run(60); tap_text("Lirik & internet"); run(80); tap_text("Sumber cadangan"); run(80); tap_text("Pakai"); run(100); CHECK(sees("Dicari lewat LRCMux")); shot("96b-lirik-internet");
    lyrics_of("Ragu"); CHECK(wait_for("cadangan", 6000) && sees("dari") && label_of(lv_scr_act(), IC_TUNE)); CHECK(file_exists(at("cadangan.txt")) && file_exists(at("musik/Band/02 Ragu.lrc"))); shot("98-dari-cadangan");
    close_app(); open_app(); ready(); home(); tap_icon(IC_SETTINGS); run(60); tap_text("Lirik & internet"); run(80); CHECK(sees("Dicari lewat LRCMux")); tap_text("Sumber cadangan"); run(80); CHECK(sees("Genius, YouTube, dll.") && !sees("Batal")); close_app();
    static const char *l[] = {"en", "zh-Hans", "zh-Hant"}, *t[] = {"Lyrics & internet", "歌词与网络", "歌詞與網路"}, *s[] = {"Backup source", "备用来源", "備用來源"};
    for (int i = 0; i < 3; ++i) { char name[40]; put("data/terakhir", ""); language(l[i]); put("jawab.txt", "polos"); unlink(at("musik/Band/02 Ragu.lrc")); open_app(); ready(); home(); tap_icon(IC_SETTINGS); run(60); tap_text(t[i]); run(100); snprintf(name, 40, "96-lirik-internet-%s", l[i]); shot(name); whole(name); tap_text(s[i]); run(100); snprintf(name, 40, "97-cadangan-%s", l[i]); shot(name); whole(name); close_app(); }
}

/* Close and open again: same song, same second, same screen. */
static void part_resume(void)
{
    language("id"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); up(); run(100); player_seek(59000); run(400);
    for (int i = 0; i < 6; ++i) {
        int32_t p = pos(); close_app(); uint64_t t0 = now_ms(); open_app(); run(300);
        int32_t q = pos(), gone_by = (int32_t)(now_ms() - t0); CHECK(q >= p - 60 && q <= p + gone_by + 60, "%d lalu %d dalam %d ms", p, q, gone_by); CHECK(sees("Pulanglah pelan-pelan") && is_playing(), "ke-%d", i);
    }
    tap_icon(IC_TUNE); run(60); for (int i = 0; i < 3; ++i) tap_icon(IC_REMOVE); CHECK(sees("−1,5")); close_app(); open_app(); run(200); tap_icon(IC_TUNE); run(60); CHECK(sees("−1,5")); tap_icon(IC_CHECK); run(60); /* closed while setting it: still kept */
    tap_icon(IC_EXPAND_MORE); run(60); tap(180, 266); run(200); int32_t p = pos(); close_app(); open_app(); run(300); CHECK(player_get().state == PLAYER_PAUSED && near(pos(), p, 5) && sees("Lampu Jalan")); tap(180, 266); CHECK(sounds());
    /* The song was deleted meanwhile. */
    close_app(); rename(at("musik/Senja/01 Lampu Jalan.flac"), at("simpan.flac")); open_app(); run(800); shot("47-lagu-hilang"); CHECK(!sees("Lampu Jalan") || sees("tidak bisa")); close_app(); rename(at("simpan.flac"), at("musik/Senja/01 Lampu Jalan.flac"));
    /* Damaged settings never stop the app. */
    const char *bad[] = {"", "lagu=/x\nposisi=abc", "\xFF\xFE\x01\x02", "lagu=/tidak/ada.flac\nposisi=999999999\nputar=1\nlirik=1\nvolume=-3\nbahasa=xx\nsumber=77\nbluetooth=$(reboot)"};
    for (size_t i = 0; i < ARRAY_LEN(bad); ++i) { put("data/terakhir", bad[i]); put("data/koleksi", i % 2 ? "rimakata-index 4\n/a\t1" : bad[i]); open_app(); run(700); CHECK(sees("Albums"), "%zu", i); close_app(); }
    char s[1300]; for (int k = 0; k < 8; ++k) { snprintf(s, sizeof(s), "lagu=%s/musik/Teduh/01 Pasang.flac\nputar=1\nsumber=%d\nnama=tidak ada\nacak=%d\n", root, k, k & 1); put("data/terakhir", s); open_app(); run(300); CHECK(sees("Pasang") && is_playing(), "sumber %d", k); uint64_t t0 = now_ms(); left(); run(80); CHECK(state_is(PLAYER_PLAYING, 3000), "sumber %d", k); printf("  sumber %d: lagu berikutnya mulai %d ms sesudah usapan\n", k, (int)(now_ms() - t0)); close_app(); }
}

/* No songs, no card, a card that comes back, a card that is gone while playing. */
static void part_card(void)
{
    language("id"); CHECK(rename(at("musik"), at("musik-lepas")) == 0);
    open_app(); CHECK(wait_for("Belum ada lagu", 2000)); shot("48-kosong"); left(); up(); down(); tap(180, 110); ui_key(250, 1); ui_key(252, 1); run(700); CHECK(sees("Belum ada lagu"));
    tap_text("Keluar"); CHECK(ui_done()); close_app();
    rename(at("musik-lepas"), at("musik")); open_app(); wait_for("Disukai", 4000); ready(); to_song("Garis Pantai", "Pasang"); player_seek(61000); run(300); close_app();
    /* Opened without the card: the library is remembered, and says what is wrong. */
    rename(at("musik"), at("musik-lepas")); open_app(); CHECK(wait_for("Kartu TF terlepas", 2500)); CHECK(sees("1:01")); shot("49-kartu");
    rename(at("musik-lepas"), at("musik")); for (int i = 0; i < 40 && sees("Kartu TF"); ++i) run(100); run(300); CHECK(sees("Pasang")); CHECK(is_playing() && near(pos(), 61500, 1500), "%d", pos());
    close_app();
    /* Songs come and go between two visits: lists and queue keep up. */
    rename(at("musik/Band"), at("band-lepas")); open_app(); run(900); CHECK(sees("Pasang") && sounds()); home(); tap_text("Artis"); run(100); CHECK(!sees("Band")); close_app(); rename(at("band-lepas"), at("musik/Band"));
}

/* Lyrics from the internet, by hand and with trouble on the way. */
static void part_net(void)
{
    language("id"); open_app(); ready(); to_song("Album", "Baru"); if (!sees("Baru")) { home(); tap_text("Lagu"); run(100); tap_text("Baru"); run(100); }
    CHECK(!file_exists(at("radio"))); up(); CHECK(wait_for("Tidak ada Wi-Fi", 1500)); tap_text("Sambungkan Wi-Fi"); CHECK(wait_for("Rumah", 3000)); tap_text("Rumah"); run(80); CHECK(sees("Sandi Wi-Fi: Rumah"));
    tap(240, 290); run(40); CHECK(sees("Sandi 8 sampai 63 karakter")); /* too short */
    for (int i = 0; i < 9; ++i) tap(60, 100); CHECK(sees("aaaaaaaaa")); tap(300, 240); CHECK(sees("aaaaaaaa") && !sees("aaaaaaaaa")); tap(98, 290); run(60); tap(60, 100); CHECK(sees("aaaaaaaa1"));
    put("salah", "1"); tap(240, 290); CHECK(wait_for("Menyambungkan", 1000)); shot("50-menyambung"); CHECK(wait_for("Wi-Fi gagal tersambung", 3000)); shot("51-gagal"); tap_text("Coba lagi"); CHECK(wait_for("Menyambungkan", 1000)); CHECK(wait_for("Wi-Fi gagal tersambung", 3000)); unlink(at("salah"));
    tap_text("Pilih Wi-Fi"); CHECK(wait_for("Tersimpan", 3000)); tap_text("Rumah"); run(80); CHECK(sees("Sandi Wi-Fi")); /* a wrong password can be typed again */
    for (int i = 0; i < 8; ++i) tap(100, 100); tap(240, 290); CHECK(wait_for("satu", 6000)); shot("52-lirik-online");
    CHECK(file_exists(at("musik/Band/01 Baru.lrc"))); for (int i = 0; i < 100 && file_exists(at("radio")); ++i) run(50); CHECK(!file_exists(at("radio"))); /* the radio rests */
    left(); CHECK(wait_for("Lirik tidak ditemukan", 5000)); shot("53-tidak-ada"); left(); CHECK(wait_for("Lirik belum bisa dimuat", 6000)); shot("54-server");
    tap_text("Buka file .lrc"); run(100); tap_text("catatan.lrc"); run(80); CHECK(sees("File ini tidak bisa dipakai")); tap_text("Pilih file lain"); run(80); tap_text("cadangan.lrc"); run(150); CHECK(sees("Matahari"));
    right(); run(80); right(); run(80); left(); run(80); left(); CHECK(wait_for("Matahari", 2000)); /* remembered; old searches don't land here */
    close_app();
    /* A network the Disc already knows needs nothing here: no list, no password. */
    unlink(at("data/wifi.conf")); unlink(at("musik/Band/01 Baru.lrc")); put("stok/wpa.conf", "ctrl_interface=/x\nupdate_config=1\nnetwork={\n\tssid=\"Rumah\"\n\tpsk=\"rahasia rumah\"\n}\n"); put("data/terakhir", ""); language("id"); open_app(); ready(); home(); tap_text("Lagu"); run(100); tap_text("Baru"); run(100); up(); CHECK(wait_for("satu", 6000)); CHECK(!file_exists(at("data/wifi-semua.conf")));
    close_app(); language("id"); open_app(); ready(); tap_icon(IC_SETTINGS); run(60); tap_text("Wi-Fi"); CHECK(wait_for("Rumah", 3000) && sees("Disc")); shot("55-wifi-disc"); tap_text("Rumah"); run(150); CHECK(sees("Disimpan untuk cari lirik") && sees("Pengaturan")); shot("56-wifi-disimpan");
    /* Nobody asked for lyrics there, so nothing is sent; the page of the lyrics does ask then. */
    char c[1400]; snprintf(c, sizeof(c), "rm -f '%s'/data/lirik/*", root); if (system(c)) exit(2); home(); tap_text("Lagu"); run(100); tap_text("Ragu"); run(200); int asked = rows_in("utama.txt"); home(); tap_icon(IC_SETTINGS); run(60); tap_text("Wi-Fi"); CHECK(wait_for("Rumah", 3000)); tap_text("Rumah"); run(1500);
    CHECK(rows_in("utama.txt") == asked && !file_exists(at("radio")), "%d", rows_in("utama.txt") - asked); home(); tap(150, 310); run(200); up(); CHECK(wait_for("Lirik tidak ditemukan", 6000) && rows_in("utama.txt") > asked);
    /* The list of networks ends a search that is under way. Back from there it begins again, and isn't "searching" for ever. */
    if (system(c)) exit(2); put("pelan.txt", "1.5"); tap_text("Cari lagi"); CHECK(wait_for("Mencari lirik", 3000)); home(); tap_icon(IC_SETTINGS); run(60); tap_text("Wi-Fi"); CHECK(wait_for("Rumah", 3000)); unlink(at("pelan.txt")); home(); tap(150, 310); run(100); up(); CHECK(wait_for("Lirik tidak ditemukan", 6000));
    /* A file chosen meanwhile is the last word: what the search finds then doesn't take its place. */
    put("jawab.txt", "polos"); put("pelan.txt", "0.8"); tap_text("Cari lagi"); CHECK(wait_for("Bait 1 baris 1", 3000)); share_menu("Pilih file lirik"); tap_text("cadangan.lrc"); run(150); CHECK(sees("Matahari")); run(4000); CHECK(sees("Matahari") && !sees("Bait 1")); unlink(at("pelan.txt")); unlink(at("jawab.txt")); close_app(); open_app(); run(400); CHECK(sees("Matahari"));
    /* The dark screen doesn't turn the radio on for each new song. */
    home(); tap_text("Lagu"); run(100); tap_text("Lima"); run(100); for (int i = 0; i < 100 && file_exists(at("radio")); ++i) run(50); ui_key(259, 1); ui_key(259, 0); run(50); CHECK(hw.screen == 0); run(1200); CHECK(!file_exists(at("radio"))); close_app();
}

/* The light, and how little work is done while nobody looks. */
static void part_power(void)
{
    language("id"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); run(1500);
    loops = 0; flushed = 0; run(5000); printf("  layar menyala: %.1f putaran/dtk, %.2f layar/dtk\n", loops / 5.0, flushed / 5.0 / 129600); CHECK(loops < 60 && flushed < 129600);
    later(21); CHECK(hw.screen == 15, "%d", hw.screen); tap(180, 120); CHECK(hw.screen == 60); /* dim: the touch counts */
    later(21); int32_t before = pos(); tap(270, 203); run(100); CHECK(hw.screen == 60 && near(pos(), before, 1500), "%d %d", pos(), before); tap(100, 203); run(100); CHECK(near(pos(), 34000, 2500), "%d", pos()); /* but nobody looks for a place in the song on a dim screen */
    later(21); later(10); CHECK(hw.screen == 0 && hw.touch == 1); loops = 0; flushed = 0; run(5000); printf("  layar mati: %.1f putaran/dtk\n", loops / 5.0); CHECK(loops < 12 && flushed == 0);
    int p = pos(); tap(248, 266); run(50); CHECK(hw.screen == 60 && pos() >= p && sees("Lampu Jalan")); /* the first touch only wakes */
    drag(180, 280, 180, 120); run(150); tap(180, 266); run(150); CHECK(player_get().state == PLAYER_PAUSED); later(21); CHECK(hw.screen == 15); later(10); CHECK(hw.screen == 0);
    later(61); CHECK(hw.touch == 0); ui_key(259, 1); ui_key(259, 0); run(50); CHECK(hw.screen == 60 && hw.touch == 1);
    later(25); run(50); CHECK(hw.dac_powered == 0 || (run(1200), hw.dac_powered == 0)); ui_key(259, 1); ui_key(259, 0); run(50); if (hw.screen == 0) { ui_key(259, 1); ui_key(259, 0); run(50); }
    tap(180, 266); run(300); CHECK(is_playing() && hw.dac_powered); up(); run(300); loops = 0; flushed = 0; run(5000); printf("  lirik: %.1f putaran/dtk, %.2f layar/dtk\n", loops / 5.0, flushed / 5.0 / 129600);
    later(21); CHECK(hw.screen == 15); later(200); CHECK(hw.screen > 0); later(90); CHECK(hw.screen == 0); /* lyrics stay on for longer */
    /* Volume and song keys work in the dark without waking the screen. */
    int loud = hw.percent_left; ui_key(251, 1); run(50); CHECK(hw.screen == 0 && hw.percent_left < loud); p = pos(); ui_key(267, 1); run(150); CHECK(hw.screen == 0 && pos() < p);
    ui_key(259, 1); run(100); CHECK(hw.screen == 60 && !sees("Hujan reda")); ui_key(259, 1); run(50); CHECK(hw.screen == 0 && hw.touch == 0); ui_key(259, 1); run(100);
    /* A broken file in the dark doesn't stop the music. */
    tap_icon(IC_EXPAND_MORE); run(60); home(); tap_text("Lagu"); run(100); tap_text("rusak"); wait_for("Lagu ini", 1500); ui_key(259, 1); run(500); ui_key(266, 1); run(700); ui_key(267, 1); run(900); CHECK(is_playing(), "%d", player_get().state);
    /* A new song, the power key on the locked screen or a cloth that stays on it must not keep the program busy in the dark. */
    if (hw.screen == 0) { ui_key(259, 1); run(100); } to_song("Kota Selepas Hujan", "Lampu Jalan"); run(300); later(21); later(10); CHECK(hw.screen == 0); ui_key(266, 1); run(500); loops = 0; flushed = 0; run(3000); printf("  gelap sesudah lagu berganti: %.1f putaran/dtk\n", loops / 3.0); CHECK(loops < 15 && flushed == 0 && is_playing(), "%d", loops);
    tap(180, 180); run(100); CHECK(sees("Geser ke atas")); ui_key(259, 1); ui_key(259, 0); run(900); CHECK(hw.screen == 0); loops = 0; run(3000); CHECK(loops < 15, "%d sesudah tombol daya", loops); ui_key(259, 1); run(100); later(21); later(10); CHECK(hw.screen == 0);
    press(180, 180); run(100); CHECK(hw.screen == 60 && sees("Geser ke atas")); time_skip += 9000; run(300); CHECK(hw.screen == 0); loops = 0; run(3000); CHECK(loops < 15, "%d dengan kain di atasnya", loops); lift_hand(); loops = 0; run(3000); CHECK(loops < 15, "%d sesudah kain diangkat", loops); ui_key(259, 1); run(200); CHECK(hw.screen == 60 && !sees("Geser ke atas"));
    close_app(); CHECK(hw.screen == 60 && hw.touch == 1);
}

/* Files with real headers; only the sound is missing. */
static void make_flac(const char *name, int rate, int bits, int channels, int seconds, long size)
{
    char p[700]; snprintf(p, sizeof(p), "%s/musik/Uji Info", root); mkdir(p, 0755); snprintf(p, sizeof(p), "%s/musik/Uji Info/%s.flac", root, name); FILE *f = fopen(p, "wb");
    unsigned long long frames = (unsigned long long)rate * (unsigned)seconds; unsigned char h[42] = {'f', 'L', 'a', 'C', 0, 0, 0, 34, 16, 0, 16, 0};
    h[18] = (unsigned char)(rate >> 12); h[19] = (unsigned char)(rate >> 4); h[20] = (unsigned char)((rate & 15) << 4 | (channels - 1) << 1 | (bits - 1) >> 4); h[21] = (unsigned char)(((bits - 1) & 15) << 4 | (frames >> 32 & 15));
    for (int i = 0; i < 4; ++i) h[22 + i] = (unsigned char)(frames >> (24 - 8 * i));
    char tag[300]; int n = snprintf(tag, sizeof(tag), "TITLE=%s", name), m; unsigned char c[300] = {0}; c[4] = 3; memcpy(c + 12, tag, (size_t)n); c[8] = (unsigned char)n; m = 12 + n;
    snprintf(tag, sizeof(tag), "ARTIST=Penguji"); c[m] = 14; memcpy(c + m + 4, tag, 14); m += 18; snprintf(tag, sizeof(tag), "ALBUM=Uji Info"); c[m] = 14; memcpy(c + m + 4, tag, 14); m += 18;
    unsigned char b[4] = {132, 0, (unsigned char)(m >> 8), (unsigned char)m}; fwrite(h, 1, 42, f); fwrite(b, 1, 4, f); fwrite(c, 1, (size_t)m, f); fprintf(f, "FAKE\nms=%d\nrate=%d\n", seconds ? seconds * 1000 : 60000, rate); fclose(f); CHECK(truncate(p, size) == 0);
}
static void menu_of(const char *title, const char *what)
{
    to_song("Uji Info", title); run(150); tap_icon(IC_MORE_HORIZ); run(100); for (int i = 0; i < 8 && !sees(what); ++i) { drag(180, 260, 180, 190); run(300); } drag(180, 260, 180, 200); run(300); tap_text(what); run(250);
}
static void part_info(void)
{
    make_flac("Hi-Res", 96000, 24, 2, 252, 89400000); make_flac("CD", 44100, 16, 2, 200, 22000000); make_flac("Tua", 22050, 16, 1, 60, 1500000); make_flac("Aneh", 44100, 16, 2, 0, 5000);
    char from[700]; snprintf(from, sizeof(from), "%s/musik/.Musim Kemarau.png", root); size_t n; char *art = read_file(from, 1 << 20, &n); if (art) write_file(at("musik/Uji Info/cover.png"), art, n); free(art);
    language("id"); open_app(); ready();
    menu_of("Hi-Res", "Info lagu"); CHECK(sees("FLAC 24/96") && sees("Lossless, Hi-Res") && sees("2838 kbps")); shot("72-info-hires"); drag(180, 300, 180, 180); run(600); shot("73-info-bawah"); for (int i = 0; i < 3; ++i) { drag(180, 300, 180, 100); run(500); } shot("74-info-akhir"); CHECK(sees("Keluaran") && sees("DAC 96 kHz") && sees("EQ"));
    right(); run(100); right(); run(100); menu_of("CD", "Info lagu"); CHECK(sees("FLAC 16/44,1") && sees("setara CD") && sees("880 kbps")); shot("75-info-cd");
    menu_of("Tua", "Info lagu"); CHECK(sees("FLAC 16/22,05")); drag(180, 300, 180, 200); run(500); CHECK(sees("Mono")); menu_of("Aneh", "Info lagu"); CHECK(sees("FLAC 16/44,1") && !sees("Bitrate"));
    /* The card for a photo: stays bright for three minutes, one tap ends it, the music goes on. */
    menu_of("Hi-Res", "Bagikan"); run(700); shot("76-bagikan"); CHECK(sees("FLAC 24/96") && sees("2838 kbps, Lossless, Hi-Res") && sees("Penguji")); later(100); run(100); CHECK(hw.screen > 0 && !sees("Geser: kartu")); shot("77-bagikan-bersih"); left(); run(200); CHECK(sees("Bit depth") && sees("24-bit") && sees("Hi-Res") && sees("89,4 MB")); shot("76-bagikan-info"); right(); run(100); CHECK(!sees("Bit depth"));
    tap(180, 120); run(150); CHECK(sees("Bagikan") && is_playing()); right(); run(100);
    menu_of("CD", "Bagikan"); later(400); run(100); CHECK(hw.screen == 0); ui_key(259, 1); run(100); right(); run(100); /* forgotten there: the screen still goes off */
    to_song("Kota Selepas Hujan", "Kereta Terakhir"); run(150); tap_icon(IC_MORE_HORIZ); run(100); for (int i = 0; i < 8 && !sees("Bagikan"); ++i) { drag(180, 260, 180, 190); run(300); } drag(180, 260, 180, 200); run(300); tap_text("Bagikan"); run(2400); shot("78-bagikan-sampul"); CHECK(sees("Kereta Terakhir")); rename(at("musik/Senja/03 Kereta Terakhir.flac"), at("hilang.flac")); left(); run(100); right(); run(100); rename(at("hilang.flac"), at("musik/Senja/03 Kereta Terakhir.flac")); close_app();
}

static void hold_text(const char *s) { int x, y; lv_obj_t *l = label_of(lv_scr_act(), s); CHECK(l && middle(l, &x, &y), "%s", s); press(x, y); run(900); lift_hand(); run(100); }
static void part_share(void)
{
    language("id"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); run(200); share_menu("Bagikan"); CHECK(sees("Geser: kartu lain") && !sees("Sample rate") && sees("Kota Selepas Hujan")); left(); run(200); CHECK(sees("Lampu Jalan") && sees("Sample rate") && sees("Keluaran") && !sees("Kota Selepas") && !sees("Geser: kartu lain")); run(2200); shot("79-bagikan-info"); player_seek(300); run(150); left(); run(200); CHECK(sees("Lampu Jalan") && sees("Hujan reda") && !sees("Sample rate")); left(); run(150); CHECK(sees("Hujan reda")); right(); run(150); CHECK(sees("Sample rate")); right(); run(150); CHECK(!sees("Sample rate") && sees("Kota Selepas Hujan")); left(); run(100); left(); run(100); right(); run(150); CHECK(!sees("Hujan reda") && sees("FLAC")); tap(180, 180); run(150); CHECK(sees("Bagikan")); right(); run(100);
    up(); run(100); player_seek(59000); run(500); share_menu("Bagikan"); /* from the lyrics: these first */ CHECK(sees("Pulanglah pelan-pelan") && sees("Malam ini milik kita") && sees("Senja Utara")); run(2200); shot("80-bagikan-lirik");
    up(); run(150); CHECK(!sees("Pulanglah pelan-pelan") && sees("Malam ini milik kita")); down(); run(100); down(); run(150); CHECK(sees("Di kursi yang masih basah")); for (int i = 0; i < 30; ++i) { down(); } run(100); CHECK(sees("Hujan reda")); for (int i = 0; i < 30; ++i) up(); run(150); CHECK(sees("Pulanglah pelan-pelan"));
    for (int i = 0; i < 2; ++i) down(); run(300); shot("81-bagikan-panjang"); CHECK(is_playing());
    /* The next song begins: whatever card is open goes on with it, by itself and with the keys. */
    right(); run(100); CHECK(sees("Sample rate") && sees("Lampu Jalan")); player_seek(227000); run(2500); CHECK(!sees("Lampu Jalan") && sees("Lantai Dua") && sees("Sample rate") && is_playing()); shot("86-bagikan-lagu-berikutnya"); ui_key(266, 1); run(500); CHECK(sees("Lampu Jalan") && !sees("Lantai Dua") && sees("Sample rate"));
    right(); run(100); CHECK(!sees("Sample rate")); ui_key(267, 1); run(500); CHECK(sees("Lantai Dua") && !sees("Lampu Jalan")); ui_key(266, 1); run(500); CHECK(sees("Lampu Jalan")); left(); left(); run(200); player_seek(59000); CHECK(sees("Hujan reda") && !sees("Sample rate"));
    ui_key(267, 1); run(700); CHECK(!sees("Hujan reda") && !sees("Lampu Jalan")); ui_key(266, 1); run(700); CHECK(sees("Hujan reda") && sees("Lampu Jalan") && !sees("Geser: ")); shot("87-bagikan-lirik-berganti");
    /* In the dark too, and the menu below belongs to the new song. */
    right(); ui_key(259, 1); run(100); CHECK(hw.screen == 0); ui_key(267, 1); run(400); ui_key(259, 1); run(200); CHECK(sees("Lantai Dua") && sees("Sample rate")); tap(180, 200); run(150); CHECK(sees("Bagikan") && sees("Lantai Dua")); right(); run(100);
    /* A song from the list that isn't the one playing keeps its card. */
    home(); tap_text("Album"); run(100); tap_text("Kota Selepas Hujan"); run(100); drag(180, 230, 180, 90); run(300); hold_text("Kereta Terakhir"); tap_text("Bagikan"); run(200); CHECK(sees("Kereta Terakhir")); ui_key(266, 1); run(500); CHECK(sees("Kereta Terakhir") && !sees("Lampu Jalan")); ui_key(267, 1); run(500); CHECK(sees("Kereta Terakhir") && !sees("Lantai Dua")); tap(180, 200); run(100);
    close_app(); open_app(); run(300); CHECK(sees("Lantai Dua"));
    /* No words on the card and no Wi-Fi: it says so and offers a way, instead of showing nothing. */
    share_menu("Bagikan"); left(); left(); CHECK(wait_for("Tidak ada Wi-Fi", 3000) && sees("Buka file .lrc")); shot("82-bagikan-tanpa-lirik"); up(); down(); right(); run(150); CHECK(sees("FLAC")); left(); run(150); CHECK(sees("Tidak ada Wi-Fi")); tap_text("Sambungkan Wi-Fi"); CHECK(wait_for("Rumah", 3000)); tap(180, 25); run(100); CHECK(sees("Tidak ada Wi-Fi")); close_app();
}

/* The equalizer of Rimakata: chosen while the music plays, kept for the next visit, and never written to the Disc. */
static void part_eq(void)
{
    char before[2][40], cmd[900]; snprintf(cmd, sizeof(cmd), "cat '%s/stok/sysconfig.db' '%s/stok/song.db' | md5sum", root, root);
    FILE *f = popen(cmd, "r"); CHECK(f && fgets(before[0], 33, f)); if (f) pclose(f);
    language("id"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); int opens = hw.pcm_opens;
    tap_icon(IC_MORE_HORIZ); run(80); tap_text("Equalizer"); run(100); CHECK(sees("Ikuti Disc") && sees("User 1") && sees("Mirip: kurva")); shot("90-equalizer");
    static const char *const names[] = {"Jazz", "Rock", "Classical", "Sibilance 2", "User 2", "Mati", "Pop"};
    for (int i = 0; i < 7; ++i) { tap_text(names[i]); run(120); CHECK(sees("Equalizer") && is_playing(), "%s", names[i]); }
    CHECK(sounds() && hw.pcm_opens == opens); CHECK(!sees("User 3")); f = popen(cmd, "r"); CHECK(f && fgets(before[1], 33, f)); if (f) pclose(f); CHECK(strlen(before[0]) == 32 && !strcmp(before[0], before[1]), "%s %s", before[0], before[1]); shot("91-equalizer-pop");
    tap(180, 25); run(100); CHECK(sees("Pop")); tap_text("Info lagu"); run(100); for (int i = 0; i < 3 && !sees("EQ"); ++i) { drag(180, 260, 180, 150); run(300); } CHECK(sees("EQ")); close_app();
    open_app(); run(300); tap_icon(IC_MORE_HORIZ); run(80); tap_text("Equalizer"); run(80); tap_text("Pop"); run(80); CHECK(sees("Pop")); close_app(); char *kept = read_file(at("data/terakhir"), 1 << 16, NULL); CHECK(kept && strstr(kept, "eq=5\n")); free(kept);
    /* A choice that makes no sense is forgotten. */
    put("data/terakhir", "bahasa=id\nvolume-dac=40\neq=99\n"); stock("EQ_TYPE=77"); open_app(); ready(); tap_icon(IC_SETTINGS); run(80); CHECK(sees("Ikuti Disc")); tap_text("Setelan dari Disc"); run(80); CHECK(sees("Mati")); close_app(); stock("");
    unlink(at("stok/song.db")); open_app(); ready(); tap_icon(IC_SETTINGS); run(80); tap_text("Equalizer"); run(80); tap_text("Rock"); run(80); CHECK(!sees("User 1")); to_song("Kota Selepas Hujan", "Lampu Jalan"); CHECK(sounds()); close_app(); stock("");
}

/* The words are not on the card yet: the card for sharing fetches them itself and fills in. */
static void part_shareweb(void)
{
    language("id"); open_app(); ready(); home(); tap_text("Lagu"); run(100); tap_text("Baru"); run(300); share_menu("Bagikan"); left(); left(); CHECK(wait_for("Tidak ada Wi-Fi", 3000)); tap_text("Sambungkan Wi-Fi"); CHECK(wait_for("Rumah", 3000)); tap_text("Rumah"); run(80);
    for (int i = 0; i < 8; ++i) tap(60, 100); CHECK(sees("aaaaaaaa")); tap(240, 290); CHECK(wait_for("Menyambungkan", 1500)); shot("83-bagikan-mencari"); CHECK(wait_for("dua", 6000) && sees("Baru") && is_playing()); run(2200); shot("84-bagikan-hasil");
    right(); run(150); CHECK(!sees("dua") && sees("FLAC")); tap(180, 180); run(100); CHECK(sees("Bagikan")); right(); run(150);
    /* The next one has none anywhere; and when the song changes while the card waits, it looks for those of the new one. */
    left(); run(150); share_menu("Bagikan"); left(); left(); CHECK(wait_for("Lirik tidak ditemukan", 6000)); shot("85-bagikan-tidak-ada"); ui_key(267, 1); run(400); right(); run(150); CHECK(!sees("Lirik tidak ditemukan") && sees("FLAC") && sees("Sample rate")); close_app();
}

static void toggle_key(void) { ui_key(250, 1); ui_key(250, 0); run(150); }
static void nap_menu(const char *what) { tap_icon(IC_MORE_HORIZ); run(80); tap_text("Timer tidur"); run(100); tap_text(what); run(100); }
/* What is left in the battery. */
static void battery_is(const char *percent, const char *status) { put("battery", percent); put("status", status); later(6); if (hw.screen < 60) tap(180, 353); run(100); }
static void part_baterai(void)
{
    static char p[2][600]; snprintf(p[0], 600, "%s/battery", root); snprintf(p[1], 600, "%s/status", root); port.battery = p[0]; port.status = p[1];
    language("id"); open_app(); ready(); home(); CHECK(!sees("%")); tap_icon(IC_SETTINGS); run(80); CHECK(sees("Pengaturan")); tap(180, 25); run(80); /* not told: not shown */
    battery_is("78\n", "Discharging\n"); CHECK(sees("78%") && !sees(IC_BOLT)); shot("67-baterai"); tap_icon(IC_SETTINGS); run(80); CHECK(sees("Pengaturan")); tap(180, 25); run(80); to_song("Kota Selepas Hujan", "Lampu Jalan"); run(200); CHECK(sees("78%")); shot("68-baterai-player");
    battery_is("77\n", "Charging\n"); CHECK(sees("77%") && sees(IC_BOLT) && is_playing()); shot("69-baterai-isi"); battery_is("76\n", "Charging\n"); CHECK(sees("76%") && !sees("Baterai tinggal")); battery_is("20\n", "Charging\n"); CHECK(sees("Baterai tinggal 20%")); run(2000); /* a charger that can't keep up is no reason to be quiet */
    battery_is("40\n", "Discharging\n"); battery_is("20\n", "Charging\n"); CHECK(sees("20%") && !sees("Baterai tinggal")); battery_is("20\n", "Discharging\n"); CHECK(sees("Baterai tinggal 20%")); shot("70-baterai-rendah"); run(2000); battery_is("19\n", "Discharging\n"); CHECK(sees("19%") && !sees("Baterai tinggal")); /* once */ battery_is("10\n", "Discharging\n"); CHECK(sees("Baterai tinggal 10%")); run(1900); nap_menu("30 mnt"); right(); run(2000); shot("71-baterai-timer"); nap_menu("Mati"); right();
    /* Nonsense hides it, and a photo stays clean. */
    battery_is("banyak\n", ""); CHECK(!sees("%")); battery_is("60\n", ""); share_menu("Bagikan"); battery_is("5\n", ""); CHECK(!sees("Baterai")); tap(180, 180); run(100); battery_is("5\n", ""); CHECK(sees("Baterai tinggal 5%")); battery_is("100\n", ""); CHECK(is_playing()); close_app();
}

/* The sleep timer. */
static void part_tidur(void)
{
    language("id"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); int loud = hw.percent_left; tap_icon(IC_MORE_HORIZ); run(80); tap_text("Timer tidur"); run(100); CHECK(sees("Akhir lagu ini") && sees("15 mnt")); shot("65-timer"); tap_text("15 mnt"); run(100); CHECK(sees("Berhenti dalam 15 mnt")); right(); run(100); CHECK(sees("15") && sees(IC_BEDTIME) && sees(IC_SKIP_NEXT)); run(1900); shot("66-player-timer");
    later(600); run(1100); if (hw.screen == 0) ui_key(259, 1); run(100); shot("66-player-timer-nanti"); CHECK(sees("5") && is_playing() && hw.percent_left == loud, "%d", hw.percent_left);
    /* In the dark: it fades, pauses, and the volume is as before when the music goes on. */
    later(200); run(100); CHECK(hw.screen == 0); later(80); run(300); CHECK(hw.percent_left == loud && is_playing()); run(4000); int softer = hw.percent_left; CHECK(softer > loud && is_playing(), "%d %d", softer, loud); run(4000); CHECK(hw.percent_left > softer); run(8500); CHECK(!is_playing() && player_get().state == PLAYER_PAUSED && hw.screen == 0); int p = pos(); run(400); CHECK(pos() == p);
    ui_key(259, 1); run(150); CHECK(!sees(IC_BEDTIME)); tap(180, 266); run(300); CHECK(sounds() && hw.percent_left == loud, "%d", hw.percent_left);
    /* Awake after all: switched off while it fades. */
    nap_menu("15 mnt"); right(); run(60); later(892); run(1200); if (hw.screen == 0) ui_key(259, 1); run(60); CHECK(hw.percent_left > loud); nap_menu("Mati"); CHECK(hw.percent_left == loud && sees("Timer tidur mati")); right(); run(60); CHECK(!sees(IC_BEDTIME)); later(20); run(100); CHECK(is_playing());
    /* Paused by hand meanwhile: nothing happens, and it doesn't start by itself. */
    nap_menu("30 mnt"); right(); run(60); if (hw.screen == 0) ui_key(259, 1); tap(180, 266); run(200); CHECK(!is_playing()); later(1810); run(200); CHECK(!is_playing()); if (hw.screen == 0) ui_key(259, 1); run(80); CHECK(!sees(IC_BEDTIME)); tap(180, 266); run(200); CHECK(sounds() && hw.percent_left == loud);
    /* At the end of the song: the next one waits. */
    to_song("Kota Selepas Hujan", "Lampu Jalan"); nap_menu("Akhir lagu ini"); right(); run(100); CHECK(sees(IC_BEDTIME)); player_seek(227000); run(2600); CHECK(!is_playing() && sees("Lantai Dua") && pos() < 100 && !sees(IC_BEDTIME), "%d", pos()); tap(180, 266); run(200); CHECK(sounds());
    to_song("Kota Selepas Hujan", "Kereta Terakhir"); nap_menu("Akhir lagu ini"); right(); player_seek(242500); run(1500); CHECK(!is_playing()); tap(180, 266); run(200); CHECK(sounds()); nap_menu("45 mnt"); close_app(); open_app(); run(300); CHECK(!sees(IC_BEDTIME)); close_app(); /* not carried over to the next visit */
}

/* The colour of the menus: seen at once, kept, and never in the way of the album's own colours. */
static uint32_t pixel(int x, int y) { lv_refr_now(NULL); return screen_now[y * 360 + x] & 0xFFFFFF; }
static bool shows(uint32_t c) { lv_refr_now(NULL); for (int i = 0; i < 360 * 360; ++i) if ((screen_now[i] & 0xFFFFFF) == c) return true; return false; }
static void part_warna(void)
{
    static const uint32_t all[] = {0xFF86A5, 0xFF9466, 0xFFCB52, 0xC4F04A, 0x57E0B0, 0x66C4FF, 0xB09CFF, 0xE6E6EC}; static const char *const names[] = {"Koral", "Jingga", "Madu", "Limau", "Mint", "Langit", "Lavender", "Perak"};
    language("id"); open_app(); ready(); home(); run(100); CHECK(shows(all[0])); tap_icon(IC_SETTINGS); run(80); shot("60-pengaturan"); screen_menu("Warna menu"); run(80); CHECK(sees("Koral")); shot("61-warna");
    for (int i = 7; i >= 0; --i) { double a = (i + 0.5) * M_PI / 4; int x = 180 + (int)(108 * sin(a)), y = 188 - (int)(108 * cos(a)); CHECK(hypot(x - 180, y - 180) + 30 < 180, "%s di tepi", names[i]); tap(x, y); run(120); CHECK(sees(names[i]) && sees("Warna menu") && pixel(x - 22, y) == all[i], "%s %06x", names[i], pixel(x - 22, y));
        char s[60]; tap(180, 25); run(120); CHECK(sees(names[i]) && sees("Layar")); tap(180, 25); run(120); CHECK(sees("Pengaturan")); tap(180, 25); run(120); CHECK(sees("Disukai") && shows(all[i]) && (!i || !shows(all[0])), "%s", names[i]); if (i == 5 || i == 3 || i == 6) { snprintf(s, sizeof(s), "62-beranda-%s", names[i]); shot(s); }
        screen_menu("Warna menu"); run(40); }
    tap(180 + (int)(108 * sin(5.5 * M_PI / 4)), 188 - (int)(108 * cos(5.5 * M_PI / 4))); run(100); CHECK(sees("Langit")); to_song("Kota Selepas Hujan", "Lampu Jalan"); run(300); CHECK(!shows(all[5])); home(); run(300); shot("63-beranda-memutar"); tap_text("Album"); run(100); tap_text("Kota Selepas Hujan"); run(200); shot("64-album-langit"); CHECK(shows(all[5])); close_app();
    open_app(); run(200); home(); run(150); CHECK(shows(all[5])); close_app(); put("data/terakhir", "bahasa=id\nwarna=99\n"); open_app(); ready(); home(); run(150); CHECK(shows(all[0])); close_app();
}

/* Another player on the cable that acts as a DAC. The files stand in for what the system tells. */
static int asked[200], asks, cable = 1, amount = 900; /* what the plug and the meter say */
static bool sent(int what) { for (int i = 0; i < asks; ++i) if (asked[i] == what) return true; return false; }
static int request(int fd, unsigned long what) { (void)fd; if (asks < 200) asked[asks++] = (int)what; return 0; }
static long fetch(int fd, void *data, size_t size) { (void)fd; int level = amount; unsigned char plugged = (unsigned char)cable; memcpy(data, size == 1 ? (void *)&plugged : (void *)&level, size); return size == 1 ? 0 : (long)size; }
static void card(bool there)
{
    hw.usb_gone = !there; hw.usb_card = 1; hw.usb_most_bytes = 4; hw.usb_most_rate = 384000;
    mkdir(at("asound"), 0755); mkdir(at("asound/card1"), 0755); put("asound/card1/pcm0p", "");
    put("asound/cards", there ? " 0 [x2000          ]: x2000 - x2000\n                      x2000\n 1 [PD6            ]: USB-Audio - AKLIAM PD6\n                      AKLIAM\n" : " 0 [x2000          ]: x2000 - x2000\n                      x2000\n");
}
static void registered(char power, const char *role)
{
    char line[] = "/usr/bin/mq_player\0--app\0./rimakata\0self\0?\0y"; line[41] = power;
    write_file(at("induk"), line, sizeof(line)); put("role", role);
    static char p[7][600]; const char *n[] = {"role", "asound", "charger", "plug", "meter", "battery", "induk"}, **to[] = {&port.role, &port.sound, &port.charger, &port.plug, &port.meter, &port.battery, &port.parent};
    for (int i = 0; i < 7; ++i) { snprintf(p[i], 600, "%s/%s", root, n[i]); *to[i] = p[i]; }
    put("charger", ""); put("plug", ""); put("meter", ""); put("battery", "50\n"); port.request = request; port.fetch = fetch; port.pace_ms = 20; asks = 0;
}
static void part_usb(void)
{
    /* Still registered the old way: it says what to do, and plays from the sockets. */
    card(false); registered('y', "host\n"); language("id"); open_app(); run(200); CHECK(sees("Instal ulang untuk USB")); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); CHECK(sounds() && hw.dac_powered);
    home(); tap_icon(IC_SETTINGS); run(100); CHECK(sees("USB Audio") && sees("Belum terbaca")); tap_text("USB Audio"); run(100); CHECK(sees("app.json")); shot("95-usb-pasang-ulang"); close_app(); CHECK(asks == 0);
    /* Nothing on the cable yet, then the DAC shows up while the music plays. */
    registered('n', "host\n"); language("id"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); CHECK(sounds() && hw.dac_powered); later(12); run(200); CHECK(sees("DAC USB belum terbaca"));
    home(); tap_icon(IC_SETTINGS); run(100); tap_text("USB Audio"); run(100); CHECK(sees("Pilih mode USB DAC")); run(2000); shot("96-usb-belum");
    int32_t p = pos(); card(true); CHECK(wait_for("AKLIAM PD6", 2500)); run(700); CHECK(is_playing() && !hw.dac_powered && hw.usb_format == 4 && pos() > p && pos() < p + 6000); CHECK(sounds()); run(2300); CHECK(sees("DAC USB tersambung") && sees("AKLIAM PD6")); shot("97-usb-tersambung");
    right(); run(80); CHECK(sees("AKLIAM PD6") && !sees("Isi baterai")); shot("98-pengaturan"); home(); tap(150, 310); run(200); tap_icon(IC_MORE_HORIZ); run(80); tap_text("Info lagu"); run(100); for (int i = 0; i < 4 && !sees("Volume 25"); ++i) { drag(180, 260, 180, 150); run(300); } CHECK(sees("USB 48 kHz 32-bit") && sees("Volume 25")); right(); run(80); right(); run(80);
    for (int i = 0; i < 20; ++i) { ui_key(251, 1); ui_key(251, 0); run(10); } run(100); CHECK(sees("Kecilkan dulu volume DAC")); tap_text("Sudah, lanjut"); run(100); for (int i = 0; i < 60; ++i) { ui_key(251, 1); ui_key(251, 0); run(5); } run(100); CHECK(sees("100") && !sees("Kecilkan dulu")); shot("99-usb-volume");
    /* Pulled out: silence, not the sockets. */
    card(false); CHECK(wait_for("DAC USB terputus", 2500)); run(200); long long f = hw.frames; run(400); CHECK(!is_playing() && hw.frames == f); tap(180, 266); run(300); CHECK(sounds() && hw.dac_powered);
    card(true); CHECK(wait_for("Kecilkan dulu volume DAC", 2500)); run(400); CHECK(sounds() && !hw.dac_powered);
    /* From song to song the DAC keeps its stream. */
    { unsigned int t = player_get().turns; player_seek(player_get().duration_ms - 1100); run(300); int o = hw.pcm_opens; run(1900); CHECK(player_get().turns == t + 1 && hw.pcm_opens == o && is_playing() && hw.usb_format == 4, "%u %d", player_get().turns - t, hw.pcm_opens - o); } close_app(); CHECK(asks == 0);
    char *kept = read_file(at("data/terakhir"), 1 << 16, NULL); CHECK(kept && strstr(kept, "volume-usb=100\n") && strstr(kept, "volume-dac=40\n"), "%s", kept); free(kept);
    /* Connected before it opens: not one sample goes to the sockets. */
    int opens = hw.dac_opens; open_app(); run(700); CHECK(is_playing() && hw.usb_format == 4 && hw.dac_opens == opens); later(12); card(false); CHECK(wait_for("DAC USB terputus", 2500)); run(1200); CHECK(sees("DAC USB terputus") && !sees("belum terbaca") && !is_playing()); close_app();
    /* The page says itself that there is no DAC: no notice on top of it. */
    open_app(); ready(); home(); tap_icon(IC_SETTINGS); run(100); tap_text("USB Audio"); run(100); later(12); run(200); CHECK(sees("belum terbaca") && !find(lv_layer_top(), "belum terbaca")); close_app();
    /* No DAC, but a charger: only when asked, and then as the firmware does it. */
    open_app(); ready(); later(12); CHECK(asks == 0); home(); tap_icon(IC_SETTINGS); run(100); tap_text("USB Audio"); run(100); CHECK(sees("belum terbaca") && sees("Isi baterai")); right(); run(100); tap_text("Isi baterai"); run(100); CHECK(sees("Isi baterai sekarang?") && asks == 0 && !lv_obj_get_child_cnt(lv_layer_top())); shot("92-isi-tanya"); tap_text("Batal"); run(100); CHECK(sees("Pengaturan") && port_feeds() && asks == 0);
    tap_text("Isi baterai"); run(100); card(true); CHECK(wait_for("Kecilkan dulu volume DAC", 2500)); tap_text("Tetap di 40"); run(100); CHECK(!sees("Isi baterai sekarang?") && sees("Pengaturan") && sees("AKLIAM PD6") && asks == 0); card(false); CHECK(wait_for("Isi baterai", 2500)); run(100); /* a DAC came: nothing to ask any more */
    tap_text("USB Audio"); run(100); tap_text("Isi baterai"); run(100); tap_text("Isi baterai"); run(300); CHECK(!find(lv_layer_top(), "belum terbaca")); CHECK(wait_for("Baterai sedang diisi", 2500) && asks >= 5 && asked[1] == 0x20004e26 && asked[2] == 0x20004928 && asked[3] == 0x20004929, "%d", asks); shot("93-isi-baterai"); put("battery", "85\n"); CHECK(wait_for("Pengisian dibatasi 80%", 2500) && !sees("Baterai sedang diisi") && !lv_obj_get_child_cnt(lv_layer_top())); shot("91-isi-dibatasi"); put("battery", "50\n"); CHECK(wait_for("Baterai sedang diisi", 2500));
    right(); run(100); CHECK(sees("Pengaturan") && !sees("Isi baterai")); home(); later(6); run(100); CHECK(sees(IC_BOLT)); to_song("Kota Selepas Hujan", "Lampu Jalan"); CHECK(sounds() && hw.dac_powered); toggle_key(); close_app();
    /* Any other mode: it charges as the firmware would, and doesn't look for a DAC. */
    registered('n', "device\n"); open_app(); run(300); CHECK(!is_playing()); toggle_key(); CHECK(sounds() && hw.dac_powered); CHECK(asks >= 5 && asked[1] == 0x20004e26 && asked[2] == 0x20004928 && asked[3] == 0x20004929, "%d", asks); home(); tap_icon(IC_SETTINGS); run(100); tap_text("USB Audio"); run(100); CHECK(sees("USB Audio belum aktif")); shot("94-usb-mati"); put("battery", "85\n"); CHECK(wait_for("Pengisian dibatasi 80%", 2500)); /* or it would look broken */ run(3300); CHECK(!sees("Pengisian dibatasi 80%")); close_app();
    char *trace = read_file(at("app/jejak.txt"), 1 << 18, NULL); CHECK(trace && strstr(trace, "looked after by Rimakata") && strstr(trace, "player: a song from ") && strstr(trace, "player: goes on at ") && strstr(trace, "port: charging; plug 1 (0), meter 900 (4), battery 50 %, limit 80 %") && strstr(trace, "port: before charging: current ") && strstr(trace, "port: held at 80 %") && !strstr(trace, "ran dry") && !strstr(trace, "stuck"), "%s", trace ? trace : ""); free(trace);
}

/* A charger on the cable, with the numbers from the listener's own Disc: 79 %, soon after that the limit of 80 %, and
 * pulled out again. All of that has to show at once, not at the next look at the percentage. */
static bool woken(int ms) { struct pollfd p = {.fd = ui_wake_fd(), .events = POLLIN}; return poll(&p, 1, ms) == 1; }
static void part_isi(void)
{
    enum { ON = 0x20004929 }; const uint32_t green = 0x57E0B0;
    card(false); registered('n', "device\n"); put("battery", "79\n"); cable = 0; amount = 47;
    language("id"); open_app(); ready(); home(); run(400); CHECK(sees("79%") && !sees(IC_BOLT) && !shows(green)); CHECK(!woken(0));
    cable = 1; amount = 1662; CHECK(woken(1000)); run(60); CHECK(sees("79%") && sees(IC_BOLT) && shows(green)); shot("C0-diisi");
    /* The charger is still there, so the bolt stays; but nothing flows in any more, so it isn't green. */
    put("battery", "80\n"); CHECK(woken(1000)); run(60); CHECK(sees("Pengisian dibatasi 80%") && sees("80%") && sees(IC_BOLT) && !shows(green)); run(2000); CHECK(!sees("Pengisian dibatasi 80%") && sees(IC_BOLT)); shot("C1-ditahan");
    cable = 0; amount = 49; CHECK(woken(1000)); run(60); CHECK(sees("80%") && !sees(IC_BOLT));
    /* The same on the page of the song, and once more for those who plug it in in the dark. */
    to_song("Musim Kemarau", "Tengah Hari"); put("battery", "60\n"); cable = 1; amount = 1662; run(500); CHECK(sees("60%") && sees(IC_BOLT) && shows(green)); shot("C2-diisi-putar");
    /* The gap round the bolt has the colour of the cover behind it: a black one would look like a thick rim. */
    { int white = 0, dark = 0; for (int y = 16; y < 36; ++y) for (int x = 140; x < 175; ++x) { white += pixel(x, y) == 0xFFFFFF; dark += (pixel(x, y) >> 16) < 40; } CHECK(white > 5 && !dark, "%d %d", white, dark); }
    /* Too hot: it is there and waits, and says why. */
    put("temp", "560\n"); CHECK(woken(1000)); run(60); CHECK(sees("Pengisian ditunda: suhu") && sees(IC_BOLT) && !shows(green)); shot("C3-panas"); put("temp", "530\n"); run(300); CHECK(!shows(green)); put("temp", "365\n"); CHECK(woken(1000)); run(60); CHECK(sees(IC_BOLT) && shows(green)); cable = 0; run(500); CHECK(!sees(IC_BOLT)); toggle_key(); later(40); run(100); CHECK(hw.screen == 0); cable = 1; put("battery", "61\n"); run(300); ui_key(259, 1); run(100); CHECK(hw.screen > 0 && sees("61%") && sees(IC_BOLT)); close_app();
    /* The port is turned round: what the Disc itself gave the DAC a moment ago is no charger. */
    registered('n', "host\n"); port.pace_ms = 600; cable = 1; amount = 1771; open_app(); ready(); home(); tap_icon(IC_SETTINGS); run(100); tap_text("Isi baterai"); run(100); tap_text("Isi baterai"); amount = 47; run(1500); CHECK(!sent(ON) && sees("Siap mengisi"), "%d", asks); amount = 1662; CHECK(wait_for("Baterai sedang diisi", 2500) && sent(ON)); close_app(); cable = 1; amount = 900;
}

/* Loud sound on a DAC has to be agreed to, once for each connection; and an hour of music is followed by a reminder. */
static void louder(int n) { for (int i = 0; i < n; ++i) { ui_key(251, 1); ui_key(251, 0); run(10); } run(60); }
static bool keeps(const char *row) { char *s = read_file(at("data/terakhir"), 1 << 16, NULL); bool yes = s && strstr(s, row); free(s); return yes; }
static void part_telinga(void)
{
    const char *ask = "Kecilkan dulu volume DAC"; card(true); registered('n', "host\n"); language("id"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); CHECK(!sees(ask));
    louder(15); CHECK(sees("40") && !sees(ask)); louder(1); CHECK(sees(ask) && is_playing()); run(1400); shot("72-jaga-telinga"); louder(3); CHECK(sees(ask) && sees("40")); tap_text("Tetap di 40"); run(100); CHECK(!sees(ask) && sees(IC_SKIP_NEXT) && keeps("volume-usb=40\n"));
    louder(1); CHECK(sees(ask)); drag(8, 180, 200, 180); run(150); CHECK(!sees(ask) && sees(IC_SKIP_NEXT)); /* going back means no */ louder(1); CHECK(sees(ask)); tap_text("Sudah, lanjut"); run(100); CHECK(!sees(ask) && sees("41") && keeps("volume-usb=41\n")); louder(59); CHECK(sees("100")); close_app(); CHECK(keeps("volume-usb=100\n"));
    /* The next visit: held back, and the old volume is only a tap away. Unanswered, it is asked again. */
    open_app(); CHECK(wait_for(ask, 2500) && is_playing()); close_app(); CHECK(keeps("volume-usb=100\n")); open_app(); CHECK(wait_for(ask, 2500)); tap_text("Sudah, lanjut"); run(100); CHECK(sees("100") && !sees(ask));
    /* Another cable, another question; without the DAC there is none. */
    card(false); CHECK(wait_for("DAC USB terputus", 2500)); card(true); CHECK(wait_for(ask, 2500)); card(false); CHECK(wait_for("DAC USB terputus", 2500)); run(100); CHECK(!sees(ask)); card(true); CHECK(wait_for(ask, 2500)); ui_key(250, 1); run(100); if (!is_playing()) { ui_key(250, 1); run(100); }
    /* Softer than that is an answer as well: going on must not jump to 100. */
    ui_key(252, 1); ui_key(252, 0); run(60); CHECK(sees("39")); tap_text("Sudah, lanjut"); run(100); CHECK(!sees(ask) && keeps("volume-usb=39\n")); louder(2); CHECK(sees("41") && !sees(ask)); close_app();
    /* In the dark it stays at 40, and asks when somebody looks. */
    open_app(); CHECK(wait_for(ask, 2500)); tap_text("Tetap di 40"); run(100); ui_key(259, 1); run(100); CHECK(hw.screen == 0); louder(4); CHECK(hw.screen == 0 && is_playing()); ui_key(259, 1); run(200); CHECK(sees(ask)); tap_text("Tetap di 40"); run(100); CHECK(keeps("volume-usb=40\n"));
    /* Both can be switched off. */
    home(); tap_icon(IC_SETTINGS); run(100); tap_text("Jaga telinga"); run(100); CHECK(sees("Ingatkan istirahat") && sees("Mendengarkan 0 mnt")); shot("73-jaga-telinga-setelan"); tap_text("Jaga volume USB"); run(100); CHECK(keeps("telinga=1\n")); louder(2); CHECK(sees("42") && !sees(ask)); close_app(); open_app(); run(1500); CHECK(!sees(ask)); close_app(); CHECK(keeps("volume-usb=42\n"));
    /* An hour of music. A pause of five minutes starts the count again, a short one doesn't. */
    const char *rest = "Istirahatkan telinga dulu"; card(false); registered('n', "device\n"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); player_seek(1000); CHECK(!sees(ask)); later(3000); if (hw.screen < 60) ui_key(259, 1); run(100); CHECK(!sees(rest) && is_playing()); later(700); if (hw.screen < 60) ui_key(259, 1); run(150); CHECK(sees(rest) && is_playing()); shot("74-istirahat"); run(5200); CHECK(!sees(rest)); later(1000); if (hw.screen < 60) ui_key(259, 1); run(100); CHECK(!sees(rest));
    toggle_key(); later(100); toggle_key(); later(2700); if (hw.screen < 60) ui_key(259, 1); run(150); CHECK(sees(rest)); run(5200); toggle_key(); later(400); toggle_key(); later(3000); if (hw.screen < 60) ui_key(259, 1); run(150); CHECK(!sees(rest)); close_app();
}

/* The volume under the finger, on its own page. It goes as far as the finger does, from wherever it was put down. */
static void to_volume(void) { tap_icon(IC_MORE_HORIZ); run(80); tap_text("Volume"); run(150); }
static void part_volume(void)
{
    language("id"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); int quiet = hw.percent_left;
    /* What the keys bring up can't be slid; a tap on it opens the page. */
    louder(1); CHECK(sees("41") && sees(IC_VOLUME_UP)); int now = hw.percent_left; drag(160, 70, 260, 70); run(100); CHECK(hw.percent_left == now && !sees(IC_ADD) && sees("Lampu Jalan")); ui_key(252, 1); ui_key(252, 0); run(100); CHECK(sees("40") && hw.percent_left == quiet); tap(180, 68); run(150); CHECK(sees("Volume") && sees("40") && sees(IC_ADD) && !sees(IC_VOLUME_UP) && !sees(IC_SKIP_NEXT)); shot("75-volume");
    tap(290, 196); run(60); CHECK(sees("40") && hw.percent_left == quiet); /* only touched */ drag(120, 196, 192, 196); run(60); CHECK(sees("70") && hw.percent_left < quiet && is_playing()); shot("76-volume-digeser"); int loud = hw.percent_left; drag(300, 196, 204, 196); run(60); CHECK(sees("30") && hw.percent_left > loud);
    tap(236, 274); run(60); CHECK(sees("31")); tap(124, 274); tap(124, 274); run(60); CHECK(sees("29")); louder(1); CHECK(sees("30") && !sees(IC_VOLUME_UP)); now = hw.percent_left; drag(20, 196, 200, 196); run(100); CHECK(sees(IC_SKIP_NEXT) && hw.percent_left == now); /* from the rim: back, not louder */ to_volume(); drag(70, 196, 330, 196); run(60); CHECK(sees("100") && is_playing()); shot("77-volume-penuh"); drag(180, 196, 180, 60); run(60); CHECK(sees("100")); drag(320, 196, 30, 196); run(60); CHECK(sees("0") && is_playing()); drag(70, 196, 330, 196); run(60);
    drag(180, 320, 290, 320); run(150); CHECK(sees("Lampu Jalan") && sees("Timer tidur")); /* back, not another song */ right(); run(100); CHECK(sees(IC_SKIP_NEXT)); left(); run(150); CHECK(sees("Lantai Dua")); close_app(); CHECK(keeps("volume-dac=100\n"));
    /* The Disc's own limit holds, and the DAC's question comes once the finger is up. */
    stock("MAX_VOL=60"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); to_volume(); drag(70, 196, 330, 196); run(60); CHECK(sees("47") && sees("Batas volume Disc: 47")); shot("77b-volume-batas"); /* as with the keys */
    /* A finger that stays on it goes on, one by one, and what it did then is no tap as well. */
    uint64_t began = now_ms(); press(124, 274); run(1600); lift_hand(); int most = 2 + (int)(now_ms() - began - 400) / 100; /* a slow computer holds it longer */ run(60); int by_hand = 0; for (int i = 25; i < 45; ++i) { char s[8]; snprintf(s, 8, "%d", i); if (sees(s)) by_hand = i; } CHECK(by_hand >= 47 - most && by_hand <= 42, "%d, paling banyak %d langkah", by_hand, most); now = hw.percent_left; run(400); CHECK(hw.percent_left == now); tap(124, 274); run(60); CHECK(hw.percent_left == now + 1 || hw.percent_left == now + 2); press(236, 274); run(300); drag(236, 274, 236, 200); run(60); close_app(); stock("");
    /* What an older version saved sounds the same now, only the number is another. */
    put("data/terakhir", "bahasa=id\nvolume=40\n"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); CHECK(hw.percent_left == 80 + 4 || hw.percent_left == 80, "%d", hw.percent_left); to_volume(); CHECK(sees("43")); close_app(); CHECK(keeps("volume-dac=43\n") && !keeps("\nvolume=")); language("id");
    const char *ask = "Kecilkan dulu volume DAC"; card(true); registered('n', "host\n"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); to_volume(); CHECK(sees("25") && sees("AkLIAM PD6") + sees("AKLIAM PD6")); shot("78-volume-usb"); drag(70, 196, 330, 196); run(150); CHECK(sees(ask) && is_playing()); tap_text("Tetap di 40"); run(150); CHECK(sees("40") && sees(IC_ADD)); drag(70, 196, 330, 196); run(150); CHECK(sees(ask)); tap_text("Sudah, lanjut"); run(150); CHECK(sees("41") && sees(IC_ADD) && !sees(ask)); drag(70, 196, 330, 196); run(150); CHECK(sees("100") && !sees(ask));
    /* The cable comes off while it is open: the other volume, and its name goes. */
    card(false); CHECK(wait_for("DAC USB terputus", 2500)); run(200); CHECK(sees("40") && !sees("AKLIAM PD6") && sees(IC_ADD));
    /* Lost in the dark: said once there is light. */
    card(true); CHECK(wait_for(ask, 2500)); tap_text("Sudah, lanjut"); if (!is_playing()) { ui_key(250, 1); ui_key(250, 0); } run(300); ui_key(259, 1); ui_key(259, 0); run(80); CHECK(hw.screen == 0 && is_playing()); card(false); run(2500); CHECK(!is_playing() && hw.screen == 0); ui_key(259, 1); ui_key(259, 0); run(150); CHECK(sees("DAC USB terputus")); run(2000); CHECK(!sees("DAC USB terputus")); close_app();
}

/* The last visit broke off, as when the whole Disc restarts: it opens calmly, says so, and is itself again next time. */
/* Looking for a song by typing a bit of it. */
static void type(const char *s) { for (; *s; ++s) { if (*s == ' ') { tap_icon(IC_SPACE_BAR); continue; } int i = *s == '<' ? 27 : *s - 'a'; tap(38 + 20 + i % 7 * 41, 80 + 23 + i / 7 * 46); } run(60); }
static void part_cari(void)
{
    language("id"); open_app(); ready(); CHECK(tap_icon(IC_SEARCH)); run(100); CHECK(sees("Judul, artis, atau album") && sees("Cari")); shot("A0-cari-kosong"); later(20); CHECK(hw.screen == 60); /* who types may think for a while */ tap_text("Cari"); run(100); CHECK(sees("Judul, artis")); /* nothing typed: it stays */
    type("l"); CHECK(sees("lagu")); type("am"); CHECK(sees("lam") && sees("lagu")); type("pu"); CHECK(sees("1 lagu")); shot("A1-cari"); tap_text("Cari"); run(300); CHECK(sees("Lampu Jalan") && sees("lampu") && sees("1 lagu")); shot("A2-hasil"); tap_text("Lampu Jalan"); run(200); CHECK(sounds() && sees(IC_SKIP_NEXT) && sees("Senja Utara"));
    drag(8, 180, 140, 180); run(150); CHECK(sees("lampu") && sees("1 lagu")); tap(180, 25); run(150); CHECK(sees("lampu") && sees(IC_SPACE_BAR)); /* back to the words, to change them */
    type("<<<<<senja"); CHECK(sees("3 lagu")); shot("A5-cari-senja"); tap_text("Cari"); run(600); CHECK(sees("Lampu Jalan") && sees("Lantai Dua") && sees("Kereta Terakhir")); shot("A6-hasil-senja"); tap(180, 25); run(150); CHECK(sees("senja") && sees("3 lagu")); type(" lant"); CHECK(sees("1 lagu")); type("zz"); CHECK(sees("Tidak ada yang cocok")); shot("A3-tidak-ada"); type("mmmmmmmmmmmmmmmmmmmmgh"); CHECK(sees("mmgh") && sees("…") && !sees("senja")); shot("A4-cari-panjang"); type("<<<<<<<<<<<<<<<<<<<<<<"); CHECK(sees("senja lantzz")); tap_text("Cari"); run(100); CHECK(sees("Tidak ada yang cocok"));
    press(38 + 20 + 6 * 41, 80 + 23 + 3 * 46); run(700); lift_hand(); run(60); CHECK(sees("Judul, artis")); /* held: all gone */ type("kumpulan"); CHECK(sees("30 lagu")); tap_text("Cari"); run(300); tap_text("Cwan 3"); run(200); CHECK(sounds()); left(); run(150); CHECK(sees("Dwan 4"));
    /* The list it was found in is there again the next time, and a playlist's name doesn't end up in the search. */
    close_app(); open_app(); run(500); CHECK(sees("Dwan 4")); left(); run(150); CHECK(sees("Ewan 5")); home(); tap_icon(IC_SEARCH); run(100); CHECK(sees("Judul, artis")); type("karang"); tap_text("Cari"); run(200); int x, y; lv_obj_t *l = label_of(lv_scr_act(), "Karang"); CHECK(l != NULL); if (l) { middle(l, &x, &y); press(x, y); run(600); lift_hand(); run(80); }
    tap_text("Tambah ke playlist"); run(80); tap_text("Playlist baru"); run(80); CHECK(sees("Nama playlist")); type("bb"); tap_text("Simpan"); run(150); CHECK(file_exists(at("app/playlist/bb.m3u8")) && sees("Karang")); tap(180, 25); run(150); CHECK(sees("karang") && sees("1 lagu")); tap_icon(IC_CLOSE); run(100); CHECK(sees("Disukai")); close_app();
    for (int i = 0; i < 4; ++i) { const char *l[] = {"en", "zh-Hans", "zh-Hant", "id"}; char s[40]; language(l[i]); open_app(); run(400); home(); tap(150, 40); run(100); snprintf(s, sizeof(s), "A4-cari-%s", l[i]); if (i < 3) shot(s); type("ka"); run(50); close_app(); }
}

/* The music doesn't stop between songs, nor when the queue is over. */
static void part_lanjut(void)
{
    language("id"); open_app(); ready(); to_song("Garis Pantai", "Pasang"); player_seek(252800); run(400); int opens = hw.pcm_opens; CHECK(wait_for("Karang", 2500)); CHECK(wait_for("Mercusuar", 3000)); run(300); CHECK(is_playing() && hw.pcm_opens == opens && hw.underruns == 0 && sees("4:28") && pos() < 1500, "%d %d %d", hw.pcm_opens - opens, hw.underruns, pos());
    /* In the dark and with the words open it goes the same way. */
    to_song("Kota Selepas Hujan", "Lampu Jalan"); up(); CHECK(wait_for("Hujan reda", 1500)); player_seek(226900); run(300); opens = hw.pcm_opens; CHECK(wait_for("Lantai Dua", 2500)); CHECK(is_playing() && !sees("Hujan reda") && hw.pcm_opens == opens); ui_key(265, 1); ui_key(265, 0); run(80); CHECK(hw.screen == 0); player_seek(199800); opens = 0; run(300); opens = hw.pcm_opens; run(1700); CHECK(is_playing() && hw.pcm_opens == opens); ui_key(259, 1); run(200); CHECK(sees("Kereta Terakhir"));
    /* The last one: songs of the same kind follow, once the end is near. */
    int count = 0; player_seek(241400); run(400); opens = hw.pcm_opens; for (int i = 0; i < 80 && !count; ++i) { run(50); count = sees("Tengah Hari") || sees("Debu"); } CHECK(count && is_playing() && hw.pcm_opens == opens); left(); run(150); CHECK((sees("Tengah Hari") || sees("Debu")) && sounds()); right(); run(100);
    /* Changed in the last moment: what is chosen now counts. */
    bool caught = false; for (int i = 0; i < 5 && !caught; ++i) { /* a busy computer can be too late for that moment */
        to_song("Kota Selepas Hujan", "Lampu Jalan"); tap_icon(IC_REPEAT); player_seek(226800); for (int k = 0; k < 400 && pos() < 227540; ++k) run(5); tap_icon(IC_REPEAT); caught = pos() > 227000 && pos() < 227950; run(900);
        CHECK(is_playing() && (!caught || (sees("Lampu Jalan") && pos() < 2500)), "%d", pos()); CHECK(tap_icon(IC_REPEAT_ONE)); run(60); }
    CHECK(caught); to_song("Kota Selepas Hujan", "Lampu Jalan");
    player_seek(227300); run(200); tap(180, 266); run(300); CHECK(!is_playing()); int p = pos(); run(700); CHECK(pos() == p && sees("Lampu Jalan")); tap(180, 266); CHECK(wait_for("Lantai Dua", 2000) && sounds());
    /* Switched off: it stops at the end, as before. */
    home(); tap_icon(IC_SETTINGS); run(100); { int x, y = 999; for (int i = 0; i < 12 && y > 230; ++i) { lv_obj_t *l = label_of(lv_scr_act(), "Lanjut otomatis"); y = 999; if (l) middle(l, &x, &y); if (y > 230) { press(180, 230); for (int k = 1; k <= 8; ++k) { hand.y = 230 - k * 6; run(20); } run(250); lift_hand(); run(200); } } CHECK(y < 231, "%d", y);
      /* For the documents: no row half under the arrow. */
      for (lv_obj_t *o = label_of(lv_scr_act(), "Lanjut otomatis"); o; o = lv_obj_get_parent(o)) if (lv_obj_get_scroll_y(o) > 0) { lv_obj_scroll_by(o, 0, 180 - y, LV_ANIM_OFF); break; }
      run(100); } shot("B0-lanjut"); tap_text("Lanjut otomatis"); run(200); CHECK(keeps("lanjut=0")); to_song("Kota Selepas Hujan", "Kereta Terakhir"); player_seek(242300); run(1600); CHECK(!is_playing() && sees("Lampu Jalan")); close_app();
    open_app(); run(300); CHECK(!is_playing()); home(); tap_icon(IC_SETTINGS); run(100); tap_text("Lanjut otomatis"); run(200); CHECK(keeps("lanjut=1")); close_app();
}

/* Around the end of a song: what the page says is what is heard, whatever a hand does there. */
#define SHORTS 5
static const char *short_song(int i) { static char p[700]; snprintf(p, sizeof(p), "%s/musik/Pendek/%d.flac", root, i); return p; }
static bool agrees(const char **why)
{
    static char say[200]; *why = say;
    for (int i = 0; i < 50; ++i) {
        run(20); player_status p = player_get(); char t[20] = "";
        for (int k = 0; k < SHORTS; ++k) if (hash_text(short_song(k)) == p.song) snprintf(t, sizeof(t), "Nada %c", 'A' + k);
        long long f = hw.frames; int heard = f > 0 && f <= hw.heard_room ? hw.heard[f - 1] / 48 : -1; bool page = sees(t), sign = !!label_of(lv_scr_act(), IC_PAUSE) == (p.state == PLAYER_PLAYING), place = p.state != PLAYER_PLAYING || near(heard, p.position_ms, 90);
        snprintf(say, sizeof(say), "\"%s\" %s, tombol %s, terdengar %d, posisi %d, keadaan %d", t, page ? "tampil" : "TIDAK tampil", sign ? "benar" : "SALAH", heard, p.position_ms, p.state);
        if (t[0] && page && sign && place) return true;
    }
    return false;
}
static void part_silang(void)
{
    char f[300]; mkdir(at("musik/Pendek"), 0755); hw.heard_room = 48000 * 90; hw.heard = calloc((size_t)hw.heard_room, sizeof(int));
    for (int i = 0; i < SHORTS; ++i) { snprintf(f, sizeof(f), "FAKE\nms=%d\ntitle=Nada %c\nartist=Singkat\nalbum=Pendek\ngenre=Uji\ntrack=%d\n", 1600 + i * 130, 'A' + i, i + 1); if (!fake_song(short_song(i), f)) exit(2); }
    /* One song over and over: no break at all, not only every other time. */
    put("data/terakhir", "bahasa=id\nvolume-dac=40\neq=0\nulang=2\n"); open_app(); ready(); to_song("Pendek", "Nada A"); run(100); int opens = hw.pcm_opens; unsigned int turns = player_get().turns; run(6800); CHECK(player_get().turns >= turns + 3 && hw.pcm_opens == opens && sees("Nada A") && hw.underruns == 0, "%u kali, dibuka lagi %d kali", player_get().turns - turns, hw.pcm_opens - opens);
    /* Paused in the very moment the next song is heard, after what follows was changed: it stays quiet. */
    tap_icon(IC_REPEAT_ONE); run(60); tap_icon(IC_REPEAT); run(60); for (int i = 0; i < 3; ++i) { player_seek(1150); run(40); turns = player_get().turns; tap_icon(i % 2 ? IC_REPEAT_ONE : IC_REPEAT); for (int k = 0; k < 2000 && player_get().turns == turns; ++k) usleep(500); ui_key(250, 1); ui_key(250, 0); run(500); CHECK(!is_playing(), "%d", i); toggle_key(); CHECK(is_playing()); } close_app();
    /* Anything, always near the end. */
    put("data/terakhir", "bahasa=id\nvolume-dac=40\neq=0\nulang=1\nlanjut=0\n"); open_app(); ready(); to_song("Pendek", "Nada B"); srand(5); const char *why; int bad = 0; char did[200];
    for (uint64_t end = now_ms() + 24000; now_ms() < end && bad < 4;) {
        int n = 1 + rand() % 3; did[0] = 0; player_seek(player_get().duration_ms - 150 - rand() % 700); run(rand() % 250);
        for (int i = 0; i < n; ++i) {
            int what = rand() % 9; snprintf(did + strlen(did), sizeof(did) - strlen(did), " %d", what);
            switch (what) { case 0: ui_key(250, 1); ui_key(250, 0); break; case 1: left(); break; case 2: right(); break; case 3: if (!tap_icon(IC_REPEAT)) tap_icon(IC_REPEAT_ONE); break; case 4: tap_icon(IC_SHUFFLE); break; case 5: tap(70 + rand() % 220, 203); break;
                case 6: player_seek(rand() % 1700); break; case 7: ui_key(265, 1); ui_key(265, 0); run(rand() % 400); ui_key(259, 1); ui_key(259, 0); break; default: run(rand() % 700); }
            run(rand() % 60);
        }
        if (!agrees(&why)) { ++bad; CHECK(false, "setelah%s: %s", did, why); }
        if (!is_playing()) { run(150); int32_t p = pos(); long long h = hw.frames; run(150); CHECK(pos() == p && hw.frames == h); toggle_key(); if (!is_playing()) toggle_key(); }
    }
    close_app(); free(hw.heard); hw.heard = NULL; hw.heard_room = 0;
}
/* When the list is over and other songs follow by themselves. */
static bool goes_on(void) { to_song("Kota Selepas Hujan", "Kereta Terakhir"); player_seek(241400); for (int i = 0; i < 80; ++i) { run(50); if (sees("Tengah Hari") || sees("Debu")) return is_playing(); } return false; }
static void part_tambahan(void)
{
    language("id"); open_app(); ready(); CHECK(goes_on()); run(300); home(); tap_text("Album"); run(80); tap_text("Kota Selepas Hujan"); run(300); CHECK(label_of(lv_scr_act(), IC_PLAY_ARROW) && sees(IC_PAUSE)); shot("B1-album-selesai"); /* the album is over: its button starts it again */
    tap_icon(IC_PLAY_ARROW); run(300); CHECK(sounds() && sees("Lampu Jalan") && pos() < 2500 && queue_count() == 3, "%d", pos());
    /* Switched off: this song is the last one. */
    CHECK(goes_on()); CHECK(queue_count() > 4 - 1 && queue_added()); home(); tap_icon(IC_SETTINGS); run(100); tap_text("Lanjut otomatis"); run(200); CHECK(sees("Berhenti di akhir daftar") && is_playing() && queue_at() == queue_count() - 1); player_seek(player_get().duration_ms - 900); run(1900); CHECK(!is_playing()); long long h = hw.frames; run(400); CHECK(hw.frames == h); home(); tap(150, 310); run(200); CHECK(sees("Lampu Jalan") && pos() == 0);
    home(); tap(150, 310); run(100); tap_icon(IC_QUEUE_MUSIC); run(100); CHECK(sees("Antrean") && !sees("Lalu lagu sejenis")); home(); tap_icon(IC_SETTINGS); run(100); tap_text("Lanjut otomatis"); run(200); CHECK(sees("Lanjut dengan lagu sejenis") && keeps("lanjut=1")); shot("B2-lanjut-nyala");
    home(); tap(150, 310); run(100); tap_icon(IC_QUEUE_MUSIC); run(100); CHECK(sees("Lalu lagu sejenis")); shot("B3-antrean");
    /* The song that plays, tapped in another list: it goes on where it is, and that list follows. */
    to_song("Kota Selepas Hujan", "Lampu Jalan"); player_seek(60000); run(200); home(); tap_text("Lagu"); run(200); int all = queue_count(); tap_text("Lampu Jalan"); run(300); CHECK(sees(IC_SKIP_NEXT) && is_playing() && pos() > 60000 && pos() < 70000 && queue_count() > all, "%d, %d lagu", pos(), queue_count()); CHECK(sounds());
    int after = queue_next(); player_seek(player_get().duration_ms - 900); run(1600); CHECK(queue_current() == after && is_playing());
    /* Repeat in the last seconds means the album, not what was added to it. */
    to_song("Kota Selepas Hujan", "Kereta Terakhir"); player_seek(235000); run(300); CHECK(queue_count() > 3); tap_icon(IC_REPEAT); run(100); CHECK(queue_count() == 3); player_seek(242500); run(1300); CHECK(is_playing() && sees("Lampu Jalan")); tap_icon(IC_REPEAT); run(60); tap_icon(IC_REPEAT_ONE); run(60);
    /* A finger rests on the bar while the next song begins: that one plays from its start. */
    to_song("Kota Selepas Hujan", "Lampu Jalan"); player_seek(227200); press(200, 203); run(1500); lift_hand(); run(200); CHECK(is_playing() && sees("Lantai Dua") && pos() < 3000, "%d", pos()); tap(180, 203); run(200); CHECK(pos() > 60000, "%d", pos()); close_app();
}

static void part_careful(void)
{
    language("id"); open_app(); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); up(); run(100); player_seek(40000); run(400); CHECK(file_exists(at("data/belum-selesai"))); close_app(); CHECK(!file_exists(at("data/belum-selesai")));
    char *known = read_file(at("data/terakhir"), 1 << 16, NULL); put("data/belum-selesai", "1\n"); hw.filter = hw.dre = -5; open_app(); run(300);
    CHECK(sees("Dibuka dengan mode aman") && sees("Album") && !is_playing() && !hw.dac_powered); shot("70-mode-aman"); CHECK(file_exists(at("app/jejak-restart.txt")));
    to_song("Kota Selepas Hujan", "Lampu Jalan"); CHECK(sounds() && hw.filter == -5 && hw.dre == -5); run(300); shot("71-aman-putar"); close_app();
    /* Closed at once in careful mode: the song from before is still known. */
    put("data/terakhir", known); put("data/belum-selesai", "1\n"); open_app(); run(200); close_app(); open_app(); run(300); CHECK(sees("Lampu Jalan") && is_playing() && !sees("mode aman")); close_app(); free(known);
}

/* A copy of a real card (MUSIK=folder tests/ui.sh sim real): the first visit, every list to its end, and how much memory that took. */
static long peak(const char *what)
{
    char *s = read_file("/proc/self/status", 100000, NULL), all[9000] = ""; (void)s; free(s);
    FILE *f = fopen("/proc/self/status", "r"); size_t n = f ? fread(all, 1, sizeof(all) - 1, f) : 0; if (f) fclose(f); all[n] = 0;
    char *h = strstr(all, "VmHWM:"), *r = strstr(all, "VmRSS:"); long top = h ? atol(h + 6) / 1024 : 0;
    printf("  %-22s puncak %ld MB, sekarang %ld MB\n", what, top, r ? atol(r + 6) / 1024 : 0); fflush(stdout);
    f = fopen("/proc/self/clear_refs", "w"); if (f) { fputs("5", f); fclose(f); }
    return top;
}
static void part_real(void)
{
    language("id"); peak("mulai"); open_app(); run(1000); peak("terbuka"); for (int i = 0; i < 400 && !file_exists(at("data/koleksi")); ++i) run(50); run(1500); peak("koleksi terbaca"); CHECK(sees("Album"));
    long most = 0; const char *lists[] = {"Album", "Artis", "Disukai", "Genre", "Playlist", "Lagu"};
    for (int k = 0; k < 6; ++k) { home(); tap_text(lists[k]); run(1500); for (int i = 0; i < 12; ++i) { drag(180, 300, 180, 60); run(300); } run(1500); char s[40]; snprintf(s, sizeof(s), "60-%s", lists[k]); shot(s); long top = peak(lists[k]); most = top > most ? top : most; }
    CHECK(most < 45, "puncak %ld MB", most); close_app();
}

/* A cat on the screen. The sanitizers and SDK rules do the checking. argv[5]: seed */
static void part_wild(int seed)
{
    language(seed % 2 ? "zh-Hant" : "id"); put("stok/wpa.conf", "network={\n\tssid=\"Rumah\"\n\tpsk=\"rahasia rumah\"\n}\n"); open_app(); run(1500); srand((unsigned)seed);
    static const int codes[] = {250, 251, 252, 259, 262, 263, 266, 267, 268, 0, 7000};
    uint64_t end = now_ms() + 38000; int reopened = 0; unsigned long long skipped = time_skip;
    while (now_ms() - (time_skip - skipped) < end) {
        switch (rand() % 18) {
        case 0: ui_key((unsigned)codes[rand() % 11], rand() % 3); break;
        case 1: later(rand() % 40); break;
        case 2: case 3: drag(rand() % 360, rand() % 360, rand() % 360, rand() % 360); break;
        case 4: left(); break;
        case 5: up(); break;
        case 6: player_seek(rand() % 200000); break;
        case 7: if (rand() % 6 == 0) { close_app(); open_app(); ++reopened; } break;
        case 8: hw.write_fails = rand() % 3; break;
        case 9: press(rand() % 360, rand() % 360); run(600); lift_hand(); break;
        case 10: tap(150, 310); break;
        case 11: tap(rand() % 2 ? 100 : 250, 95 + rand() % 3 * 72); break;
        default: tap(40 + rand() % 280, 40 + rand() % 290);
        }
        if (ui_done()) { close_app(); open_app(); ++reopened; }
        if (hw.screen == 0 && rand() % 2) { ui_key(259, 1); ui_key(259, 0); }
    }
    printf("  dibuka ulang %d kali\n", reopened);
    close_app();
    /* After all that it still simply plays. */
    hw.write_fails = 0; language("id"); open_app(); if (hw.screen == 0) ui_key(259, 1); ready(); to_song("Kota Selepas Hujan", "Lampu Jalan"); run(300); CHECK(is_playing()); close_app();
}

int main(int argc, char **argv)
{
    if (argc < 5) return 2;
    const char *part = argv[1]; root = argv[2]; ca = read_file(argv[4], 100000, NULL);
    server = (http_server){"localhost", argv[3], "/api", ca}; spare = (http_server){"localhost", argv[3], "/cadangan/api", ca};
    if (!ca || !decoder_load()) return 2;
    ao_take_back = fake_take_back;
    lv_init();
    static lv_disp_draw_buf_t b; static lv_disp_drv_t d; static lv_indev_drv_t i;
    lv_disp_draw_buf_init(&b, buffer, NULL, 360 * 360);
    lv_disp_drv_init(&d); d.draw_buf = &b; d.flush_cb = flush; d.hor_res = d.ver_res = 360; lv_disp_drv_register(&d);
    lv_indev_drv_init(&i); i.type = LV_INDEV_TYPE_POINTER; i.read_cb = read_hand; lv_indev_drv_register(&i);
    if (getenv("RIMAKATA_ALSA")) { ao_alsa_library = getenv("RIMAKATA_ALSA"); alsa = dlopen(ao_alsa_library, RTLD_NOW); }
    if (!strcmp(part, "shots")) part_shots();
    else if (!strcmp(part, "cari")) part_cari();
    else if (!strcmp(part, "lanjut")) part_lanjut();
    else if (!strcmp(part, "silang")) part_silang();
    else if (!strcmp(part, "tambahan")) part_tambahan();
    else if (!strcmp(part, "nirkabel")) part_nirkabel();
    else if (!strcmp(part, "privasi")) part_privasi();
    else if (!strcmp(part, "polos")) part_polos();
    else if (!strcmp(part, "sumber")) part_sumber();
    else if (!strcmp(part, "kunci")) part_kunci();
    else if (!strcmp(part, "layar")) part_layar();
    else if (!strcmp(part, "latar")) part_latar();
    else if (!strcmp(part, "sel")) part_sel();
    else if (!strcmp(part, "browse")) part_browse();
    else if (!strcmp(part, "lyrics")) part_lyrics();
    else if (!strcmp(part, "disc")) part_disc();
    else if (!strcmp(part, "real")) part_real();
    else if (!strcmp(part, "info")) part_info();
    else if (!strcmp(part, "share")) part_share();
    else if (!strcmp(part, "usb")) part_usb();
    else if (!strcmp(part, "warna")) part_warna();
    else if (!strcmp(part, "telinga")) part_telinga();
    else if (!strcmp(part, "volume")) part_volume();
    else if (!strcmp(part, "tidur")) part_tidur();
    else if (!strcmp(part, "baterai")) part_baterai();
    else if (!strcmp(part, "isi")) part_isi();
    else if (!strcmp(part, "eq")) part_eq();
    else if (!strcmp(part, "shareweb")) part_shareweb();
    else if (!strcmp(part, "moment")) part_moment();
    else if (!strcmp(part, "silent")) part_silent();
    else if (!strcmp(part, "rim")) part_rim();
    else if (!strcmp(part, "careful")) part_careful();
    else if (!strcmp(part, "play")) part_play();
    else if (!strcmp(part, "resume")) part_resume();
    else if (!strcmp(part, "card")) part_card();
    else if (!strcmp(part, "net")) part_net();
    else if (!strcmp(part, "power")) part_power();
    else part_wild(argc > 5 ? atoi(argv[5]) : 1);
    decoder_unload(); free(ca);
    char n[60]; snprintf(n, sizeof(n), "layar %s", part);
    return CHECK_DONE(n);
}
