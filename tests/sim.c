/* The whole app on a pretend Disc. argv: part, folder, port, ca.pem. Pictures go to folder/shots. */
#include <math.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <lvgl/lvgl.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include "audio_out.h"
#include "check.h"
#include "decoder.h"
#include "fake_hw.h"
#include "player.h"
#include "ui.h"
#include "util.h"

extern atomic_ullong time_skip;
static const char *root;
static uint32_t screen_now[360 * 360];
static lv_color_t buffer[360 * 360];
static long flushed;
static struct { int x, y; bool down; } hand;
static char *ca;
static http_server server;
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
{
    (void)d;
    bool pass = ui_touch(hand.down, hand.x, hand.y);
    data->point.x = (lv_coord_t)hand.x; data->point.y = (lv_coord_t)hand.y;
    data->state = hand.down && pass ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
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
static void press(int x, int y) { hand.x = x; hand.y = y; hand.down = true; run(45); }
static void lift_hand(void) { hand.down = false; run(60); }
static void tap(int x, int y) { press(x, y); lift_hand(); }
static void drag(int x0, int y0, int x1, int y1)
{
    press(x0, y0);
    for (int i = 1; i <= 5; ++i) { hand.x = x0 + (x1 - x0) * i / 5; hand.y = y0 + (y1 - y0) * i / 5; run(18); }
    lift_hand();
}
static void left(void) { drag(240, 150, 110, 155); }
static void right(void) { drag(110, 150, 240, 155); }
static void up(void) { drag(180, 230, 180, 90); }
static void down(void) { drag(180, 90, 180, 230); }
static void ring(double part, int radius) { double a = part * 2 * M_PI; tap((int)lround(179.5 + sin(a) * radius), (int)lround(179.5 - cos(a) * radius)); }
static void arc(double a, double b)
{
    for (int i = 0; i <= 8; ++i) { double t = (a + (b - a) * i / 8) * 2 * M_PI; press((int)lround(179.5 + sin(t) * 168), (int)lround(179.5 - cos(t) * 168)); }
    lift_hand();
}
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
static bool wait_for(const char *s, int ms)
{
    for (uint64_t end = now_ms() + (uint64_t)ms; now_ms() < end; run(20)) if (sees(s)) return true;
    printf("  tidak muncul: %s\n", s);
    return false;
}
static lv_obj_t *label_of(lv_obj_t *o, const char *s)
{
    if (lv_obj_check_type(o, &lv_label_class) && (!strcmp(lv_label_get_text(o), s) || (strlen(lv_label_get_text(o)) > 16 && !strncmp(lv_label_get_text(o), s, 14)))) return o;
    lv_obj_t *r = NULL;
    for (uint32_t i = 0; !r && i < lv_obj_get_child_cnt(o); ++i) r = label_of(lv_obj_get_child(o, (int32_t)i), s);
    return r;
}
static bool tap_text(const char *s)
{
    lv_obj_t *l = label_of(lv_scr_act(), s);
    if (!l) { printf("  tidak ada tombol: %s\n", s); return false; }
    lv_obj_scroll_to_view_recursive(l, LV_ANIM_OFF);
    run(30);
    lv_area_t a; lv_obj_get_coords(l, &a);
    tap((a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2);
    return true;
}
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
static void hold(int code, int ms) { ui_key((unsigned)code, 1); run(ms); ui_key((unsigned)code, 0); run(60); }

static void open_app(void)
{
    static char data[600], app[600], music[600];
    snprintf(data, 600, "%s/data", root); snprintf(app, 600, "%s/app", root); snprintf(music, 600, "%s/musik", root);
    ui_options o = {.music = music, .data = data, .app = app, .cjk_font = cjk, .server = &server};
    ui_start(&o);
    run(80);
}
static void close_app(void) { ui_stop(); CHECK(hw.dac_powered == 0); }
static void language(const char *l) { char s[60]; snprintf(s, sizeof(s), "bahasa=%s\nvolume=40\n", l); put("data/terakhir", s); }
static void to_song(const char *album, const char *title)
{
    for (int i = 0; i < 8 && !sees(album); ++i) left();
    if (!sees(album)) { printf("  album tidak ada: %s\n", album); return; }
    tap(150, 308); run(60); if (!tap_text(title)) shot("99-bingung"); run(150);
}

/* Every screen, one picture each. */
static void part_shots(void)
{
    language("id"); open_app();
    CHECK(wait_for("lagu", 4000));
    for (int i = 0; i < 8 && !sees("Kota Selepas Hujan"); ++i) left();
    run(900); shot("01-koleksi");
    CHECK(sees("3 lagu") && sees("Senja Utara"));
    tap(180, 140); run(200); CHECK(sees("Lampu Jalan")); player_seek(72000); run(400); shot("02-putar");
    tap(180, 110); shot("03-jeda"); CHECK(player_get().state == PLAYER_PAUSED); tap(180, 110); run(100);
    up(); CHECK(wait_for("Malam ini milik kita", 1500)); shot("04-lirik");
    player_seek(91000); run(200); shot("05-lirik-panjang"); player_seek(120000); run(200); shot("06-lirik-sangat-panjang");
    player_seek(101000); run(200); shot("07-jeda-lirik"); player_seek(152000); run(200); shot("08-lirik-cjk");
    player_seek(60000); run(200); tap(180, 300); run(80); tap(288, 162); CHECK(sees("+0,5")); shot("09-geser-waktu"); tap(180, 264); run(100);
    down(); run(80); down(); run(80); CHECK(sees("3 lagu")); tap(150, 308); shot("10-daftar-lagu"); tap(180, 48); run(50);
    left(); run(500); shot("11-koleksi-2"); left(); run(500); shot("12-koleksi-3"); left(); run(500); shot("13-koleksi-4");
    tap(242, 308); shot("14-pengaturan"); tap_text("Bahasa"); shot("15-bahasa"); tap_text("繁體中文"); shot("16-hant"); tap_text("語言"); tap_text("Indonesia"); run(50);
    tap_text("Cek perangkat"); ui_key(251, 1); ui_key(251, 0); run(400); CHECK(sees("251 / 0")); shot("17-cek"); tap(180, 288); run(60);
    CHECK(sees("Tersimpan di kartu TF") && file_exists(at("app/laporan.txt"))); tap(180, 48); run(50); tap(180, 48); run(50);
    to_song("Musim Kemarau", "Tengah Hari"); run(300); shot("18-putar-terang"); up(); CHECK(wait_for("Tidak ada Wi-Fi", 2000)); shot("19-tanpa-wifi");
    CHECK(tap_text("Buka file .lrc")); run(50); shot("20-file");
    tap(180, 48); run(50); tap_text("Sambungkan Wi-Fi"); run(50); shot("21-mencari-wifi"); CHECK(wait_for("Rumah", 3000)); shot("22-wifi");
    tap_text("Rumah"); run(50); tap(60, 100); tap(100, 100); shot("23-papan-ketik"); tap(180, 336);
    run(50); tap(180, 48); run(50); down(); run(50); down(); run(50);
    to_song("叶惠美", "Judul Yang Sangat Panjang Sekali Sampai Tidak Muat Di Layar Bulat"); player_seek(4000000); run(200); shot("24-panjang");
    ring(0.4, 170); press(180 + 170, 180); run(100); shot("25-geser-posisi"); lift_hand();
    ui_key(251, 1); ui_key(251, 0); run(50); shot("26-volume");
    close_app();
}

/* Playing, gestures, keys and coming back. */
static void part_play(void)
{
    language("id"); open_app(); wait_for("lagu", 4000);
    to_song("Kota Selepas Hujan", "Lampu Jalan");
    CHECK(player_get().state == PLAYER_PLAYING);
    ring(0.5, 170); CHECK(near(pos(), 114000, 1500), "%d", pos());
    ring(0.002, 170); CHECK(pos() < 3000, "%d", pos());
    arc(0.01, 0.25); CHECK(near(pos(), 57000, 2500), "%d", pos()); /* along the ring */
    int p = pos(); drag(350, 180, 60, 185); run(100); CHECK(sees("Lantai Dua") && pos() < 1500); /* across the middle: next song */
    drag(20, 180, 300, 180); run(100); CHECK(sees("Lampu Jalan"));
    p = pos(); press(345, 180); run(30); hand.x = 355; hand.y = 5; run(60); lift_hand(); CHECK(near(pos(), p, 700), "%d %d", pos(), p); /* let go outside: no jump */
    tap(65, 150); run(80); CHECK(!sees("Lampu Jalan")); tap(295, 150); run(80); CHECK(sees("Lampu Jalan")); /* wraps both ways */
    press(180, 110); hand.x = 200; hand.y = 175; run(40); lift_hand(); run(50); CHECK(player_get().state != PLAYER_PAUSED); /* slid down: a swipe, not a pause */
    if (!sees("Lampu Jalan")) { tap(180, 140); run(80); }
    CHECK(sees("Lampu Jalan"));
    up(); CHECK(sees("Geser waktu")); left(); run(150); CHECK(!sees("Lampu Jalan") && !sees("Koleksi")); right(); CHECK(wait_for("Geser waktu", 1500)); /* stays on the lyrics */
    down(); run(50); CHECK(sees("Lampu Jalan")); player_seek(30000); run(300);
    down(); run(50); CHECK(sees("3 lagu")); p = pos(); tap(180, 140); run(150); CHECK(pos() >= p, "tidak mulai ulang"); /* same album: not from the start */
    down(); run(50); tap(150, 308); run(50); tap_text("Lampu Jalan"); run(80); CHECK(pos() >= p);
    ui_key(251, 1); run(30); ui_key(251, 0); CHECK(sees("45")); ui_key(252, 1); run(30); ui_key(252, 0); run(30); CHECK(sees("40"));
    for (int i = 0; i < 5; ++i) { ui_key(251, 1); run(620); ui_key(263, 1); run(30); ui_key(251, 0); run(60); ui_key(252, 1); run(620); ui_key(262, 1); run(30); ui_key(252, 0); run(60); CHECK(sees("Lampu Jalan"), "tekan tahan dihitung dua kali"); }
    /* Keys: a short press is volume, holding changes the song, the dark screen stays dark. */
    int loud = hw.percent_left; ui_key(251, 1); ui_key(251, 0); run(40); CHECK(hw.percent_left < loud && sees("45"));
    ui_key(252, 1); run(100); ui_key(252, 0); run(40); CHECK(hw.percent_left == loud && sees("40"));
    hold(252, 750); CHECK(sees("Lantai Dua") && hw.percent_left == loud); run(300);
    hold(251, 750); CHECK(sees("Lampu Jalan") && hw.percent_left == loud);
    run(300); ui_key(252, 1); run(50); ui_key(262, 1); ui_key(252, 0); run(300); CHECK(sees("Lantai Dua") && hw.percent_left == loud); /* a hold the firmware reports by itself */
    run(500); hold(251, 750); CHECK(sees("Lampu Jalan"));
    ui_key(250, 1); ui_key(250, 0); CHECK(wait_for("Lampu Jalan", 100)); run(150); CHECK(player_get().state == PLAYER_PAUSED); ui_key(250, 1); ui_key(250, 0); run(150); CHECK(player_get().state == PLAYER_PLAYING);
    for (int i = 0; i < 30; ++i) { ui_key(251, 1); ui_key(251, 0); } run(30); CHECK(sees("100") && hw.percent_left == 0);
    for (int i = 0; i < 30; ++i) { ui_key(252, 1); ui_key(252, 0); } run(30); CHECK(hw.percent_left == 255);
    for (int i = 0; i < 8; ++i) { ui_key(251, 1); ui_key(251, 0); } ui_key(999, 1); ui_key(253, 1); ui_key(251, 2); run(30);
    /* A song ends by itself: the next one starts. */
    down(); run(50); to_song("Garis Pantai", "Karang"); CHECK(wait_for("Mercusuar", 3000));
    CHECK(player_get().state == PLAYER_PLAYING || player_get().state == PLAYER_OPENING);
    /* A broken song is explained, and there is a way on. */
    down(); run(50); to_song("Zrusak", "rusak"); CHECK(wait_for("Lagu ini tidak bisa diputar", 1500)); shot("30-rusak");
    tap(180, 30); run(50); CHECK(sees("Zrusak")); tap(180, 140); CHECK(wait_for("Lagu ini tidak bisa diputar", 1500)); CHECK(tap_text("Lagu berikutnya")); run(150); CHECK(player_get().state == PLAYER_PLAYING);
    /* Sound trouble. */
    hw.write_fails = hw.dac_open_fails = 100000; CHECK(wait_for("Suara belum siap", 2500)); shot("31-suara"); hw.write_fails = hw.dac_open_fails = 0; p = pos();
    CHECK(tap_text("Coba lagi")); run(300); CHECK(player_get().state == PLAYER_PLAYING && !sees("Suara belum siap") && pos() >= p - 500);
    close_app();
}

/* Close and open again: same song, same second, same screen. */
static void part_resume(void)
{
    language("id"); open_app(); wait_for("lagu", 4000);
    to_song("Kota Selepas Hujan", "Lampu Jalan"); up(); run(100);
    tap(180, 300); run(50); tap(72, 162); tap(72, 162); tap(72, 162); CHECK(sees("−1,5")); tap(180, 264); run(50); CHECK(sees("Geser waktu"));
    player_seek(59000); run(400);
    for (int i = 0; i < 6; ++i) {
        int32_t p = pos(); close_app(); open_app(); run(120);
        CHECK(near(pos(), p, 450), "%d lalu %d", p, pos());
        CHECK(sees("Pulanglah pelan-pelan") && sees("Geser waktu") && player_get().state == PLAYER_PLAYING, "ke-%d", i);
    }
    tap(180, 300); run(50); CHECK(sees("−1,5")); for (int i = 0; i < 40; ++i) tap(288, 162); CHECK(sees("+10,0")); shot("32-geser-mentok");
    close_app(); open_app(); run(100); tap(180, 300); run(50); CHECK(sees("+10,0")); tap(180, 264); run(50); /* closed without pressing Done: still kept */
    down(); run(50); tap(180, 110); run(200); int32_t p = pos(); close_app(); open_app(); run(300);
    CHECK(player_get().state == PLAYER_PAUSED && near(pos(), p, 5) && sees("Lampu Jalan")); tap(180, 110); run(200); CHECK(player_get().state == PLAYER_PLAYING);
    /* The song was deleted meanwhile. */
    close_app(); rename(at("musik/Senja/01 Lampu Jalan.flac"), at("simpan.flac")); open_app(); run(600); shot("33-lagu-hilang");
    CHECK(!sees("Lampu Jalan") || sees("tidak bisa")); close_app(); rename(at("simpan.flac"), at("musik/Senja/01 Lampu Jalan.flac"));
    /* Damaged settings never stop the app. */
    const char *bad[] = {"", "lagu=/x\nposisi=abc", "\xFF\xFE\x01\x02", "lagu=/tidak/ada.flac\nposisi=999999999\nputar=1\nlirik=1\nvolume=-3\nbahasa=xx"};
    for (size_t i = 0; i < ARRAY_LEN(bad); ++i) { put("data/terakhir", bad[i]); put("data/koleksi", i % 2 ? "rimakata-index 2\n/a\t1" : bad[i]); open_app(); run(500); CHECK(sees("songs") || sees("song"), "%zu", i); close_app(); }
}

/* No songs, no card, a card that comes back, a card that is gone while playing. */
static void part_card(void)
{
    language("id"); CHECK(rename(at("musik"), at("musik-lepas")) == 0);
    open_app(); CHECK(wait_for("Belum ada lagu", 2000)); shot("34-kosong"); left(); up(); down(); tap(180, 110); ring(0.3, 170); ui_key(250, 1); ui_key(252, 1); run(700); CHECK(sees("Belum ada lagu"));
    CHECK(tap_text("Keluar")); CHECK(ui_done()); close_app();
    rename(at("musik-lepas"), at("musik")); open_app(); wait_for("lagu", 4000); to_song("Garis Pantai", "Pasang"); player_seek(61000); run(300); close_app();
    /* Opened without the card: the library is remembered, and says what is wrong. */
    rename(at("musik"), at("musik-lepas")); open_app(); CHECK(wait_for("Kartu TF terlepas", 2500)); CHECK(sees("1:01")); shot("35-kartu");
    rename(at("musik-lepas"), at("musik")); for (int i = 0; i < 40 && sees("Kartu TF"); ++i) run(100); run(300); CHECK(sees("Pasang")); CHECK(player_get().state == PLAYER_PLAYING && near(pos(), 61500, 1500), "%d", pos());
    close_app();
}

/* Lyrics from the internet, by hand and with trouble on the way. */
static void part_net(void)
{
    language("id"); open_app(); wait_for("lagu", 4000);
    to_song("Album", "Baru"); CHECK(!file_exists(at("radio"))); up(); CHECK(wait_for("Tidak ada Wi-Fi", 1500));
    CHECK(tap_text("Sambungkan Wi-Fi") && wait_for("Rumah", 3000)); tap_text("Rumah"); run(50); CHECK(sees("Sandi Wi-Fi"));
    tap(240, 294); run(40); CHECK(sees("Sandi 8 sampai 63 huruf")); /* too short */
    for (int i = 0; i < 9; ++i) tap(60, 100); CHECK(sees("aaaaaaaaa")); tap(300, 240); CHECK(sees("aaaaaaaa") && !sees("aaaaaaaaa")); tap(100, 294); run(40); tap(60, 100); CHECK(sees("aaaaaaaa1"));
    put("salah", "1"); tap(240, 294); CHECK(wait_for("Menyambungkan", 1000)); shot("36-menyambung"); CHECK(wait_for("Wi-Fi gagal tersambung", 3000)); shot("37-gagal"); unlink(at("salah"));
    CHECK(tap_text("Pilih Wi-Fi") && wait_for("Tersimpan", 3000)); tap_text("Rumah"); run(50); CHECK(sees("Sandi Wi-Fi")); /* a wrong password can be typed again */
    for (int i = 0; i < 8; ++i) tap(100, 100); tap(240, 294); CHECK(wait_for("satu", 6000)); shot("38-lirik-online"); CHECK(sees("Geser waktu"));
    CHECK(file_exists(at("musik/Band/01 Baru.lrc")));
    for (int i = 0; i < 100 && file_exists(at("radio")); ++i) run(50); CHECK(!file_exists(at("radio"))); /* the radio rests */
    left(); CHECK(wait_for("Lirik tidak ditemukan", 5000)); shot("39-tidak-ada"); left(); CHECK(wait_for("Lirik belum bisa dimuat", 6000)); shot("40-server");
    CHECK(tap_text("Buka file .lrc") && sees("catatan.lrc")); tap_text("catatan.lrc"); run(50); CHECK(sees("File ini tidak bisa dipakai")); CHECK(tap_text("Pilih file lain")); run(40); tap_text("cadangan.lrc"); run(100); CHECK(sees("Geser waktu") && sees("Matahari"));
    right(); run(50); right(); run(50); left(); run(50); left(); CHECK(wait_for("Matahari", 2000)); /* remembered; old searches don't land here */
    /* The dark screen doesn't turn the radio on for each new song. */
    close_app(); put("wifi-siap", "1"); unlink(at("musik/Band/01 Baru.lrc")); put("data/terakhir", ""); language("id"); open_app(); wait_for("lagu", 4000); to_song("Album", "Lima"); ui_key(259, 1); ui_key(259, 0); run(50); CHECK(hw.screen == 0);
    run(1200); CHECK(!file_exists(at("radio"))); close_app();
}

/* The light, and how little work is done while nobody looks. */
static void part_power(void)
{
    language("id"); open_app(); wait_for("lagu", 4000); to_song("Kota Selepas Hujan", "Lampu Jalan"); run(1000);
    loops = 0; flushed = 0; run(5000); printf("  layar menyala: %.1f putaran/dtk, %.2f layar/dtk\n", loops / 5.0, flushed / 5.0 / 129600);
    CHECK(loops < 60 && flushed < 129600);
    later(16); CHECK(hw.screen == 15, "%d", hw.screen); tap(180, 20); CHECK(hw.screen == 60); /* dim: the touch counts */
    later(16); later(10); CHECK(hw.screen == 0 && hw.touch == 1);
    loops = 0; flushed = 0; run(5000); printf("  layar mati: %.1f putaran/dtk\n", loops / 5.0); CHECK(loops < 12 && flushed == 0);
    int p = pos(); tap(65, 150); run(50); CHECK(hw.screen == 60 && pos() >= p && sees("Lampu Jalan")); /* the first touch only wakes */
    tap(180, 110); run(150); CHECK(player_get().state == PLAYER_PAUSED); later(9); CHECK(hw.screen == 15); later(7); CHECK(hw.screen == 0);
    later(61); CHECK(hw.touch == 0); ui_key(259, 1); ui_key(259, 0); run(50); CHECK(hw.screen == 60 && hw.touch == 1);
    later(25); run(50); CHECK(hw.dac_powered == 0 || (run(1200), hw.dac_powered == 0)); ui_key(259, 1); ui_key(259, 0); run(50); if (hw.screen == 0) { ui_key(259, 1); ui_key(259, 0); run(50); }
    tap(180, 110); run(300); CHECK(player_get().state == PLAYER_PLAYING && hw.dac_powered);
    up(); run(100); CHECK(sees("Geser waktu")); later(21); CHECK(hw.screen == 15); later(200); CHECK(hw.screen > 0); later(90); CHECK(hw.screen == 0); /* lyrics stay on for longer */
    /* Volume and song keys work in the dark without waking the screen. */
    int loud = hw.percent_left; ui_key(251, 1); ui_key(251, 0); run(50); CHECK(hw.screen == 0 && hw.percent_left < loud); p = pos(); hold(252, 700); CHECK(hw.screen == 0 && pos() < p);
    ui_key(259, 1); ui_key(259, 0); run(100); CHECK(hw.screen == 60 && !sees("Lampu Jalan")); ui_key(259, 1); ui_key(259, 0); run(50); CHECK(hw.screen == 0 && hw.touch == 0);
    /* A broken file in the dark doesn't stop the music. */
    ui_key(259, 1); ui_key(259, 0); run(50); down(); run(50); down(); run(50); to_song("Zrusak", "rusak"); wait_for("Lagu ini", 1000); ui_key(259, 1); ui_key(259, 0); run(50);
    hold(251, 700); run(200); hold(252, 700); run(400); CHECK(player_get().state == PLAYER_PLAYING, "%d", player_get().state);
    close_app(); CHECK(hw.screen == 60 && hw.touch == 1);
}

/* A cat on the screen. The sanitizers and SDK rules do the checking. argv[5]: seed */
static void part_wild(int seed)
{
    language(seed % 2 ? "zh-Hant" : "id"); put("wifi-siap", "1"); open_app(); wait_for(seed % 2 ? "首歌" : "lagu", 4000); srand((unsigned)seed);
    static const int codes[] = {250, 251, 252, 259, 262, 263, 268, 0, 7000};
    uint64_t end = now_ms() + 38000; int reopened = 0; unsigned long long skipped = time_skip;
    while (now_ms() - (time_skip - skipped) < end) {
        switch (rand() % 16) {
        case 0: ui_key((unsigned)codes[rand() % 9], rand() % 3); break;
        case 1: later(rand() % 40); break;
        case 2: drag(rand() % 360, rand() % 360, rand() % 360, rand() % 360); break;
        case 3: left(); break;
        case 4: down(); break;
        case 5: up(); break;
        case 6: player_seek(rand() % 200000); break;
        case 7: if (rand() % 6 == 0) { close_app(); open_app(); ++reopened; } break;
        case 8: hw.write_fails = rand() % 3; break;
        case 9: hold(codes[1 + rand() % 2], 650); break;
        case 10: tap(180, 300); break;
        case 11: tap(242, 308); break;
        default: tap(rand() % 360, rand() % 360);
        }
        if (ui_done()) { close_app(); open_app(); ++reopened; }
        if (hw.screen == 0 && rand() % 2) { ui_key(259, 1); ui_key(259, 0); }
    }
    printf("  dibuka ulang %d kali\n", reopened);
    close_app();
    /* After all that it still simply plays. */
    hw.write_fails = 0; language("id"); open_app(); if (hw.screen == 0) ui_key(259, 1); wait_for("lagu", 4000); to_song("Kota Selepas Hujan", "Lampu Jalan"); run(300); CHECK(player_get().state == PLAYER_PLAYING); close_app();
}

int main(int argc, char **argv)
{
    if (argc < 5) return 2;
    const char *part = argv[1]; root = argv[2]; ca = read_file(argv[4], 100000, NULL);
    server = (http_server){"localhost", argv[3], ca};
    if (!ca || !decoder_init()) return 2;
    lv_init();
    static lv_disp_draw_buf_t b; static lv_disp_drv_t d; static lv_indev_drv_t i;
    lv_disp_draw_buf_init(&b, buffer, NULL, 360 * 360);
    lv_disp_drv_init(&d); d.draw_buf = &b; d.flush_cb = flush; d.hor_res = d.ver_res = 360; lv_disp_drv_register(&d);
    lv_indev_drv_init(&i); i.type = LV_INDEV_TYPE_POINTER; i.read_cb = read_hand; lv_indev_drv_register(&i);
    if (!strcmp(part, "shots")) part_shots();
    else if (!strcmp(part, "play")) part_play();
    else if (!strcmp(part, "resume")) part_resume();
    else if (!strcmp(part, "card")) part_card();
    else if (!strcmp(part, "net")) part_net();
    else if (!strcmp(part, "power")) part_power();
    else part_wild(argc > 5 ? atoi(argv[5]) : 1);
    decoder_shutdown(); free(ca);
    char n[60]; snprintf(n, sizeof(n), "layar %s", part);
    return CHECK_DONE(n);
}
