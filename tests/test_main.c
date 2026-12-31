/* The real main() on a pretend screen: what it shows first, whether touch and keys arrive, and that it ends politely.
 * argv: part, folder, port, ca.pem, as for sim. */
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <link.h>
#include <math.h>
#include <signal.h>
#include <poll.h>
#include <pthread.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <lvgl/lvgl.h>

#include "check.h"
#include "decoder.h"
#include "fake_hw.h"
#include "fbdev.h"
#include "icons.h"
#include "ui.h"
#include "update.h"
#include "util.h"

static const char *root;
static bool blind; /* no decoder in this firmware */
static bool sleeper; /* nobody uses it, so the Disc is switched off */
static enum { OBEYS, REFUSES, NOT_THERE, HANGS, KILLED, CALLED_BACK, STUCK, STUCK_FOR_GOOD } system_way; /* what comes of it. The last three: it is ended from outside meanwhile, and something in the app takes too long, or never ends */
static int offs, synced, waited, alarms;
static bool updates, stays, newer; /* an update is fetched and opened; and the system doesn't open it; and this is the version that was opened */
static int pan_from, pan_to = -1;  /* where the picture of the Disc's own player lies, and where the screen is left */
static http_server releases;
extern const char *test_update_key;
extern atomic_ullong time_skip;
static uint32_t picture[360 * 360];
static int pictures, pans, touch_pipe[2] = {-1, -1};
static bool ready, page_shown;
bool roll_open(void); int roll_scroll(void); /* its header has a "picture" of its own */
static bool paced; /* a panel that shows sixty pictures a second, and a finger with a time of its own */
static atomic_int held, held_early;

/* As in sim.c: how many marks of the opening screen shine, -1 when it isn't there. */
static int marks(void)
{
    int on = 0;
    for (int i = 0; i < 60; ++i) {
        double a = i * M_PI / 30; uint32_t c = picture[(int)lround(180 - cos(a) * 161) * 360 + (int)lround(180 + sin(a) * 161)] & 0xFFFFFF;
        if (c == 0xFF86A5) ++on; else if (c != 0x6E3A4D) return -1;
    }
    return on;
}

/* ---- how smoothly it moves ---- */
static struct { double at; int place; } shown[20000]; static atomic_int shown_count, turns, idle_after; static bool just_shown;
static double clock_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6; }
static void until(double ms) { struct timespec t = {(time_t)(ms / 1e3), 0}; t.tv_nsec = (long)((ms - (double)t.tv_sec * 1e3) * 1e6); clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, NULL); }
static void on_panel(bool last, unsigned pixels) /* drawing a whole picture takes five milliseconds, and then the panel is waited for */
{
    double from = clock_ms(), cost = pixels * 5 / 129600.; while (clock_ms() - from < cost) ;
    if (!last) return;
    double turn = (floor(clock_ms() * 60 / 1e3) + 1) * 1e3 / 60; until(turn); just_shown = true; int n = shown_count; if (n < 20000) { shown[n].at = turn; shown[n].place = roll_open() ? roll_scroll() : 0; shown_count = n + 1; }
}
static int pretend_poll(struct pollfd *fds, nfds_t n, int wait) { if (just_shown && wait > 0) ++idle_after; just_shown = false; return poll(fds, n, wait); }

void fbdev_init(void) { ready = true; }
void fbdev_exit(void) { ready = false; }
bool fbdev_is_ready(void) { return ready; }
/* The panel is mounted upside down. */
void fbdev_flush(lv_disp_drv_t *d, const lv_area_t *a, lv_color_t *c)
{
    if (hw.screen == 0) CHECK(!"digambar saat layar mati");
    if (paced) on_panel(lv_disp_flush_is_last(d), lv_area_get_size(a));
    for (int y = a->y1; y <= a->y2; ++y) for (int x = a->x1; x <= a->x2; ++x) picture[(359 - y) * 360 + 359 - x] = lv_color_to32(*c++);
    if (lv_disp_flush_is_last(d)) { if (!pictures++) CHECK(marks() > 0, "gambar pertama bukan logo"); page_shown = marks() < 0; }
    lv_disp_flush_ready(d);
}

static int pretend_open(const char *path, int flags, ...)
{
    if (!strcmp(path, "/dev/fb0")) return open("/dev/null", O_RDWR | O_CLOEXEC);
    if (!strcmp(path, "sentuh")) return pipe2(touch_pipe, O_NONBLOCK | O_CLOEXEC) ? -1 : touch_pipe[0];
    return open(path, flags);
}
static int pretend_ioctl(int fd, unsigned long request, ...)
{
    (void)fd; va_list l; va_start(l, request); void *p = va_arg(l, void *); va_end(l);
    if (request == FBIOGET_VSCREENINFO) { struct fb_var_screeninfo *v = p; memset(v, 0, sizeof(*v)); v->xres = v->yres = 360; v->bits_per_pixel = 32; v->yres_virtual = 720; v->yoffset = (unsigned)pan_from; }
    else if (request == FBIOPAN_DISPLAY) { ++pans; pan_to = (int)((struct fb_var_screeninfo *)p)->yoffset; }
    else strcpy(p, "cst816t");
    return 0;
}
static int pretend_glob(const char *pattern, int flags, int (*on_error)(const char *, int), glob_t *g) { static char *one[] = {"sentuh"}; (void)pattern; (void)flags; (void)on_error; g->gl_pathc = 1; g->gl_pathv = one; return 0; }
static int pretend_mlock(const void *p, size_t n) { (void)p; (void)n; ++held; if (!page_shown) ++held_early; return 0; }
static int pretend_access(const char *p, int mode) { return strcmp(p, "/sbin/poweroff") ? access(p, mode) : 0; }
static uid_t pretend_euid(void) { return 0; }
static void pretend_sync(void) { ++synced; }
static int opened; /* the new version, or an attempt at it */
/* Everything is closed by then, but nothing on the screen has changed: the page that says what goes on is still there, and lit. */
static int pretend_execv(const char *path, char *const argv[])
{
    char p[700], n[12]; ++opened; snprintf(p, sizeof(p), "%s/app/rimakata", root); CHECK(!strcmp(path, p) && !strcmp(argv[0], p) && !strcmp(argv[1], "lanjut") && !strcmp(argv[2], "360") && !strcmp(argv[3], "1234567/1800000") && !argv[4], "%s %s %s", path, argv[1], argv[2]);
    CHECK(!ready && !pans && hw.screen == 60 && hw.touch == 1 && !hw.dac_powered, "siap %d, digeser %d kali, layar %d, DAC %d", ready, pans, hw.screen, hw.dac_powered);
    CHECK(alarm(0) == 0, "alarmnya ikut ke versi baru, dan di sana tidak ada yang menunggunya");
    int full = 0; for (int i = 3; i < 58; ++i) { double a = i * M_PI / 30; full += (picture[(int)lround(180 - cos(a) * 161) * 360 + (int)lround(180 + sin(a) * 161)] & 0xFFFFFF) == 0xFF86A5; } if (full != 55 && getenv("SHOTS")) { char f[900]; snprintf(f, sizeof(f), "%s/main-membuka.ppm", getenv("SHOTS")); FILE *o = fopen(f, "wb"); if (o) { fprintf(o, "P6 360 360 255\n"); for (int i = 0; i < 360 * 360; ++i) { fputc(picture[i] >> 16 & 255, o); fputc(picture[i] >> 8 & 255, o); fputc(picture[i] & 255, o); } fclose(o); } }
    CHECK(full == 55 && marks() < 0, "%d garis menyala", full);
    snprintf(p, sizeof(p), "%s/app/jejak.txt", root); char *s = read_file(p, 1 << 18, NULL); CHECK(s && strstr(s, "update: opening the new version") && !strcmp(s + strlen(s) - 7, "closed\n"), "%s", s ? s : "tanpa jejak"); free(s);
    if (stays) { errno = EACCES; return -1; }
    snprintf(p, sizeof(p), "%s/salah-di-anak", root); int c = snprintf(n, sizeof(n), "%d", checks_bad); write_file(p, n, (size_t)c); fflush(stdout);
    return execv(path, argv);
}
/* By then everything is closed, as in the example of the makers, and it is still dark. */
static int pretend_spawn(pid_t *pid, const char *path, const posix_spawn_file_actions_t *a, const posix_spawnattr_t *b, char *const argv[], char *const env[])
{
    (void)a; (void)b; ++offs; *pid = 1; CHECK(!strcmp(path, "/sbin/poweroff") && !strcmp(argv[0], "poweroff") && !argv[1] && env);
    if (system_way == NOT_THERE) return ENOENT;
    CHECK(hw.screen == 0 && !ready && synced == 1 && !hw.dac_powered, "layar %d, siap %d, sync %d, DAC %d", hw.screen, ready, synced, hw.dac_powered);
    char p[700]; snprintf(p, sizeof(p), "%s/app/jejak.txt", root); char *s = read_file(p, 1 << 18, NULL); CHECK(s && strstr(s, "the Disc is switched off") && !strcmp(s + strlen(s) - 7, "closed\n"), "%s", s ? s : "tanpa jejak"); free(s); return 0;
}
static pid_t pretend_waitpid(pid_t p, int *status, int options) /* one that never ends would keep the app waiting for ever */
{
    static bool gone; CHECK(options == WNOHANG, "menunggu tanpa batas"); if (gone) { errno = ECHILD; return -1; }
    if (system_way == HANGS) return 0;
    gone = true; *status = system_way == REFUSES ? 256 : system_way == KILLED ? SIGTERM : 0; return p;
}
static unsigned pretend_alarm(unsigned s) { if (!s) return alarm(0); CHECK(s == 90 || s == 60, "%u", s); ++alarms; return alarm(system_way >= STUCK ? 2 : 60); }
static int pretend_execve(const char *path, char *const argv[], char *const env[]) /* from the signal handler, in a process that shares its memory */
{
    if (!strcmp(path, "/sbin/poweroff") && !strcmp(argv[0], "poweroff") && !argv[1] && env) { int fd = open("paksa", O_WRONLY | O_CREAT, 0600); if (fd >= 0) close(fd); }
    _exit(0);
}
static ui_nap pretend_nap_left(void) { return (ui_nap){1234567, 1800000}; }
static void pretend_ui_stop(void) { if (system_way == CALLED_BACK) raise(SIGTERM); ui_stop(); }
static void pretend_unload(void) /* the last thing before the screen is given back */
{
    for (int i = 0; system_way >= STUCK && i < 200 && (system_way == STUCK_FOR_GOOD || !file_exists("paksa")); ++i) usleep(50000);
    decoder_unload();
}
static unsigned pretend_sleep(unsigned s) { CHECK(hw.screen == 0 && !ready, "layar menyala selagi menunggu"); waited += (int)s; return 0; }
static void tell(int type, int code, int value) { struct input_event e = {.type = (uint16_t)type, .code = (uint16_t)code, .value = value}; struct timespec t; clock_gettime(CLOCK_REALTIME, &t); e.input_event_sec = t.tv_sec; e.input_event_usec = t.tv_nsec / 1000; CHECK(write(touch_pipe[1], &e, sizeof(e)) == sizeof(e)); }
/* The kernel only tells what has changed, and a touch panel that sleeps tells nothing: not even that the finger has gone. */
static void finger(int x, int y, int down)
{
    static int was;
    if (!hw.touch) return;
    tell(EV_ABS, ABS_X, 359 - x); tell(EV_ABS, ABS_Y, 359 - y); if (down != was) tell(EV_KEY, BTN_TOUCH, was = down); tell(EV_SYN, SYN_REPORT, 0);
}
/* Returns how late the finger itself was at most, in ms: on a busy computer it falters, and then it did move more slowly. */
static int stroke(int from, int to, int steps) { double t = clock_ms(), late = 0; for (int i = 0; i <= steps; ++i) { finger(180, from + (to - from) * i / steps, 1); until(t += 10); if (clock_ms() - t > late) late = clock_ms() - t; } finger(180, to, 0); return (int)late; }
static int gone; /* how far the last one went that tell_pace told of */
static double tell_pace(const char *what, double from, double to)
{
    int n = 0, a = 0, b = 0; double last = 0, gap = 0, first = 0; for (int i = 0; i < shown_count; ++i) if (shown[i].at >= from && shown[i].at <= to && (!n || shown[i].place != b)) { if (!n++) first = shown[i].at, a = shown[i].place; else if (shown[i].at - last > gap) gap = shown[i].at - last; last = shown[i].at; b = shown[i].place; }
    double each = n > 1 ? (n - 1) * 1000 / (last - first) : 0; printf("  %-7s %3d gambar dalam %4.0f ms = %4.1f/detik, jeda terpanjang %2.0f ms, sejauh %d\n", what, n, last - first, each, gap, b - a); gone = n ? b - a : 0; return each;
}
static void *person(void *unused)
{
    usleep(1500000); finger(120, 170, 0); usleep(300000); finger(251, 240, 1); usleep(60000); finger(251, 240, 0); usleep(1200000); double all = 0;
    for (int r = 0; r < 2; ++r) { double a = clock_ms(); stroke(280, 80, 60); tell_pace("seret", a + 100, clock_ms()); usleep(1200000); a = clock_ms(); stroke(r ? 90 : 280, r ? 280 : 90, 10); double b = clock_ms(); usleep(1500000); all += tell_pace("lempar", b, a + 1500) / 2; CHECK(r ? gone < -200 && gone > -900 : gone > 200 && gone < 900, "%d piksel", gone); }
    /* Slower goes less far, and a finger that has come to rest before it goes leaves the list where it is. */
    { for (int k = 0; k < 5; ++k) { double a = clock_ms(); int late = stroke(220, 160, 10); usleep(900000); tell_pace("pelan", a + 100, clock_ms()); if (late < 10) break; printf("  jari tiruannya sendiri terlambat %d ms: diulang\n", late); if (k < 4) { stroke(160, 220, 10); usleep(900000); } } CHECK(gone > 20 && gone < 200, "%d piksel", gone); }
    { double t = clock_ms(); for (int i = 0; i <= 10; ++i) { finger(180, 280 - 19 * i, 1); until(t += 10); } usleep(150000); double b = clock_ms(); finger(180, 90, 0); usleep(600000); tell_pace("ditahan", b, clock_ms()); CHECK(gone == 0, "%d piksel", gone); }
    usleep(1000000); int was = turns; usleep(1500000); printf("  diam: %d putaran; tidur sesudah gambar %d kali dari %d\n", turns - was, (int)idle_after, (int)shown_count); CHECK(turns - was <= 3); CHECK(shown_count > 60 && idle_after < 3, "%d kali", (int)idle_after); CHECK(all > 40, "%.1f gambar per detik", all); raise(SIGTERM); return unused;
}
static void pretend_welcome(const ui_options *o)
{
    static char p[6][600]; static const char *const names[] = {"musik", "data", "app", "stok/song.db", "stok/sysconfig.db", "stok/wpa.conf"};
    for (int i = 0; i < 6; ++i) snprintf(p[i], sizeof(p[i]), "%s/%s", root, names[i]);
    CHECK(o->server && o->spare && o->music && o->data && o->cjk_font && strcmp(o->server->host, o->spare->host) && o->can_switch_off);
    CHECK(o->translate && !strcmp(o->translate->host, "api.mymemory.translated.net") && !o->translate->extra_root);
    CHECK(!strcmp(o->update->host, "raw.githubusercontent.com") && !strcmp(o->update->base, "/devarify/rimakata/main/dist") && !strcmp(o->update_again->host, "api.github.com") && !strcmp(o->update_again->base, "/repos/devarify/rimakata/contents/dist") && !o->update->extra_root && !o->update_again->extra_root);
    ui_options mine = {.music = p[0], .data = p[1], .app = p[2], .stock_songs = p[3], .stock_settings = p[4], .stock_wifi = p[5], .cjk_font = "/mnt/c/Windows/Fonts/msyh.ttc", .server = o->server, .spare = o->spare, .translate = o->translate, .update = &releases, .can_switch_off = o->can_switch_off, .nap = o->nap};
    ui_welcome(&mine);
    /* Someone taps on the logo, where "Album" is going to be, and then leaves the finger there until the first page has come. */
    finger(120, 170, 1); finger(120, 170, 0); finger(120, 170, 1);
}

static lv_obj_t *label_of(lv_obj_t *o, const char *s)
{
    if (lv_obj_check_type(o, &lv_label_class) && !strcmp(lv_label_get_text(o), s)) return o;
    lv_obj_t *r = NULL; for (uint32_t i = 0; !r && i < lv_obj_get_child_cnt(o); ++i) r = label_of(lv_obj_get_child(o, (int32_t)i), s);
    return r;
}
static void words_of(lv_obj_t *o, char *to, size_t size)
{
    lv_area_t a; lv_obj_get_coords(o, &a); size_t n = strlen(to); if (lv_obj_check_type(o, &lv_label_class) && n + 60 < size) snprintf(to + n, size - n, "[%.30s %d,%d]", lv_label_get_text(o), (a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2);
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(o); ++i) words_of(lv_obj_get_child(o, (int32_t)i), to, size);
}
static bool at_home(void) { return label_of(lv_scr_act(), IC_SETTINGS) && label_of(lv_scr_act(), "Album") && label_of(lv_scr_act(), "Artis"); }
/* A card that takes its time: the first page is there before the songs are. */
static pthread_t the_screen; static void card_waits(void) { if (!pthread_equal(pthread_self(), the_screen)) usleep(100000); }
/* A page that was led to. The first one, with or without songs, has no way back. */
static bool led_on(void) { return label_of(lv_scr_act(), IC_CHEVRON_LEFT) || label_of(lv_scr_act(), IC_EXPAND_MORE); }
/* Goes to these words as a person does: strokes upwards until they are in reach, and a tap when the list has come to rest. True when that is done. */
static bool reach(const char *s)
{
    static int down, x, y, stroke, was; lv_obj_t *l = label_of(lv_scr_act(), s); lv_area_t a;
    if (down) { finger(x, y, 0); down = 0; return true; }
    if (stroke) { finger(180, 270 - 30 * stroke, stroke < 6); stroke = (stroke + 1) % 7; return false; }
    if (!l && !label_of(lv_scr_act(), "Pengaturan")) return false; /* its page isn't there yet */
    if (!l) { finger(180, 270, 1); stroke = 1; return false; } /* rows are made when they come into view */
    lv_obj_get_coords(l, &a); x = (a.x1 + a.x2) / 2; y = (a.y1 + a.y2) / 2; if (y != was) { was = y; return false; }
    if (y > (at_home() ? 0 : 60) && y < 290) { finger(x, y, down = 1); return false; }
    finger(180, 270, 1); stroke = 1; return false;
}
/* What a person does, a little after each other. Runs where the app itself does its work. */
static int pretend_step(void)
{
    static int at; static uint64_t next; static lv_area_t a;
    int wait = ui_step(); uint64_t now = now_ms();
    if (paced) { static pthread_t t; if (!turns++) pthread_create(&t, NULL, person, NULL); return wait; }
    if (!next) { next = now + 500; return wait; }
    if (now < next) return wait < 20 ? wait : 20;
    next = now + 250;
    if (newer) { /* it says once what is new, and goes on as always */
        switch (at++) {
        case 0: finger(120, 170, 0); CHECK(label_of(lv_scr_act(), "Yang baru") && label_of(lv_scr_act(), "Rimakata " RK_VERSION " terpasang") && !ui_done()); break;
        case 1: CHECK(label_of(lv_scr_act(), "Yang baru") != NULL, "jari yang diangkat sesudah logo menutupnya"); finger(180, 25, 1); break;
        case 2: finger(180, 25, 0); break;
        case 3: CHECK(at_home() && !ui_done()); CHECK(label_of(lv_scr_act(), IC_BEDTIME) && label_of(lv_scr_act(), "21"), "timer tidurnya hilang"); break;
        default: raise(SIGTERM);
        }
        return 1;
    }
    if (updates) {
        static const char *const way[] = {IC_SETTINGS, "Tentang Rimakata", "Cek pembaruan", "Perbarui"}; static bool up, back;
        static uint64_t end; next = now + 40; if (!end) end = now + 25000;
        if (now > end) { char seen[1500] = ""; words_of(lv_scr_act(), seen, sizeof(seen)); CHECK(!"tidak sampai ke versi baru", "langkah %d dari 4, di layar: %s", at, seen); raise(SIGTERM); }
        else if (!up) { finger(120, 170, 0); up = true; next = now + 200; }
        else if (!at && (back || label_of(lv_scr_act(), "Yang baru"))) { finger(180, 25, back = !back); next = now + 200; } /* it was itself an update a moment ago */
        else if (at < 4 && (at < 3 || label_of(lv_scr_act(), way[3])) && reach(way[at])) { ++at; next = now + 150; }
        return 1;
    }
    /* The finger of pretend_welcome still lies there. It isn't felt before it has been lifted, so the songs come in all the same, however long a busy computer reads the card. */
    static uint64_t by; if (!by) by = now + 15000;
    if (!at && !at_home() && !led_on() && now < by) { next = now + 20; return 1; }
    if (sleeper) { if (!at++) { finger(120, 170, 0); CHECK(at_home() && !ui_done()); } else if (at == 3) time_skip += 601000; else CHECK(at < 12, "masih menyala"); if (at >= 12) raise(SIGTERM); return 1; }
    switch (at++) {
    case 0: CHECK(page_shown && marks() < 0); CHECK(at_home(), "%s", led_on() ? "ketukan di atas logo membuka sesuatu" : "jari dari waktu logo menahan lagunya"); finger(120, 170, 0); break;
    case 1: { CHECK(at_home(), "jari yang diangkat sesudah logo membuka sesuatu"); lv_obj_t *gear = label_of(lv_scr_act(), IC_SETTINGS); if (gear) lv_obj_get_coords(gear, &a);
        finger((a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2, 1); break; }
    case 2: finger((a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2, 0); break;
    case 3: CHECK(label_of(lv_scr_act(), "Pengaturan") != NULL, "ketukan tidak sampai"); fake_key(259, 1); fake_key(259, 0); break;
    case 4: CHECK(hw.screen == 0 && hw.touch == 0, "tombol daya tidak sampai"); fake_key(265, 1); fake_key(265, 0); break;
    case 5: CHECK(hw.screen == 60 && hw.touch == 1 && label_of(lv_scr_act(), IC_LOCK) && !label_of(lv_scr_act(), "Pengaturan"), "layar kunci tidak ada"); finger(180, 330, 1); break;
    /* The thumb lies on the glass while the key is pressed, and goes in the dark. The first stroke after that opens the lock all the same. */
    case 6: fake_key(259, 1); fake_key(259, 0); break;
    case 7: CHECK(hw.screen == 0); finger(180, 330, 0); break;
    case 8: CHECK(hw.screen == 0 && hw.touch == 0, "%d %d", hw.screen, hw.touch); fake_key(265, 1); fake_key(265, 0); break;
    case 9: CHECK(hw.screen == 60 && hw.touch == 1); finger(180, 300, 1); break;
    case 10: finger(180, 240, 1); finger(180, 190, 1); finger(180, 150, 1); break;
    case 11: finger(180, 150, 0); break;
    /* A touch in the very moment of the key: it is still in the queue when the screen goes dark, and doesn't light it again. */
    case 12: CHECK(label_of(lv_scr_act(), "Pengaturan") != NULL, "sapuan pertama tidak membuka kunci"); finger(100, 100, 1); ui_key(259, 1); ui_key(259, 0); break;
    case 13: CHECK(hw.screen == 0, "sentuhan bersama tombol daya menyalakan layar lagi"); raise(SIGTERM); break;
    }
    return 1;
}

#define main rimakata
#define open pretend_open
#define ioctl pretend_ioctl
#define glob(a, b, c, d) pretend_glob(a, b, c, d)
#define globfree(g) ((void)(g))
#define mlock pretend_mlock
#define poll pretend_poll
#define ui_welcome pretend_welcome
#define ui_step pretend_step
#define access pretend_access
#define geteuid pretend_euid
#define sync pretend_sync
#define posix_spawn pretend_spawn
#define waitpid pretend_waitpid
#define sleep pretend_sleep
#define alarm pretend_alarm
#define execve pretend_execve
#define ui_stop pretend_ui_stop
#define ui_nap_left pretend_nap_left
#define decoder_unload pretend_unload
#define execv pretend_execv
#include "../src/main.c"
#undef main
#undef access
#undef waitpid
#undef poll

/* A system that doesn't switch off when it is asked to, each time in a process of its own. However it goes: the light comes back, the Disc's own player is there again, and the reason is on the card. */
static int alone(void (*what)(void)) { fflush(stdout); pid_t p = fork(); if (!p) { what(); fflush(stdout); _exit(checks_bad ? 3 : 0); } int status = -1; waitpid(p, &status, 0); return WIFEXITED(status) ? WEXITSTATUS(status) : -1; }
static void stubborn(void)
{
    static const char *const why[] = {NULL, "poweroff ended with 1", "No such file or directory", "it is still on", "it is still on", NULL, "it is still on"};
    int r = rimakata(1, (char *[]){"rimakata", NULL}), left = system_way == HANGS || system_way == KILLED || system_way == STUCK ? 30 : 0; CHECK(r == 0 && pans == 1 && !ready && hw.screen == 60 && hw.touch == 1, "%d %d %d", r, hw.screen, hw.touch);
    CHECK(offs == (system_way != CALLED_BACK) && waited >= left && waited <= left + 1, "diminta %d kali, menunggu %d detik", offs, waited); CHECK(alarms == (system_way == STUCK ? 2 : 1));
    char p[700]; snprintf(p, sizeof(p), "%s/app/jejak%s.txt", root, system_way < CALLED_BACK || system_way == STUCK ? "-menyala" : ""); char *s = read_file(p, 1 << 18, NULL), *end = s ? strstr(s, "closed\n") : NULL; CHECK(end != NULL);
    if (end && system_way != CALLED_BACK) CHECK(strstr(end, "the Disc was not switched off: ") && strstr(end, why[system_way]), "%s", end); else if (end && system_way == CALLED_BACK) CHECK(!end[7], "%s", end); free(s);
}
static int part_stubborn(void)
{
    static const char *const names[] = {"", "ditolak", "tidak ada", "macet", "terputus", "dipanggil kembali", "aplikasi lama", "aplikasi macet"}; char p[700]; snprintf(p, sizeof(p), "%s/data", root); if (chdir(root)) return 2;
    for (int i = REFUSES; i <= STUCK_FOR_GOOD; ++i) { system_way = i; unlink("paksa"); int end = alone(stubborn); CHECK(end == (i == STUCK_FOR_GOOD), "%s: %d", names[i], end); CHECK(file_exists("paksa") == (i >= STUCK), "%s", names[i]); }
    return CHECK_DONE("bandel");
}
#undef execv

/* The whole way of an update: the old version lies in the app's folder as on the card, fetches the new one, and that runs in its
 * place. Here the new one is a script that writes down what it was given. Each version is a process of its own. */
static char *place(const char *name) { static char p[8][700]; static int i; i = (i + 1) % 8; snprintf(p[i], 700, "%s/%s", root, name); return p[i]; }
static int one_version(const char *how)
{
    if (!strcmp(how, "baru")) { /* it isn't as old as the process it was started in */
        newer = true; usleep(1500000); int r = rimakata(4, (char *[]){"rimakata", "lanjut", "360", "1234567/1800000", NULL}); CHECK(r == 0 && !ready && pans == 1 && pan_to == 360, "%d, digeser %d kali sampai %d", r, pans, pan_to);
        char *s = read_file(place("app/jejak.txt"), 1 << 18, NULL), *before = s ? strstr(s, "update: opening the new version") : NULL, *row = before ? strstr(before, "opened: logo after ") : NULL; int logo = -1; CHECK(before, "jejak versi sebelumnya hilang"); /* what the old version did can still be read, above */ CHECK(row && sscanf(row, "opened: logo after %d ms", &logo) == 1 && logo >= 0 && logo < 1400 && strstr(row, "started by the version before"), "%d", logo); free(s);
        return checks_bad ? 3 : 0;
    }
    stays = !strcmp(how, "tetap"); system_way = !strcmp(how, "macet") ? STUCK_FOR_GOOD : OBEYS; updates = true; pan_from = 360; int r = rimakata(1, (char *[]){"rimakata", NULL});
    CHECK(r == 0 && opened == 1 && stays, "kembali %d, dibuka %d kali", r, opened); CHECK(!ready && pans == 1 && pan_to == 360 && hw.screen == 60);
    char *s = read_file(place("app/jejak.txt"), 1 << 18, NULL), *end = s ? strstr(s, "closed\n") : NULL; CHECK(end && strstr(end, "the new version was not opened: Permission denied\n"), "%s", end ? end : "tanpa jejak"); free(s); return checks_bad ? 3 : 0;
}
static int start(char **argv, char *how) /* from the card, as a new process, with a file of its own */
{
    char c[2000]; snprintf(c, sizeof(c), "cp '%s/lama' '%s/app/sementara' && mv '%s/app/sementara' '%s/app/rimakata'", root, root, root, root); if (system(c)) return -1; fflush(stdout);
    pid_t p = fork(); if (!p) { char *self = place("app/rimakata"); execv(self, (char *[]){self, "lagi", argv[2], argv[3], argv[4], how, NULL}); _exit(9); } int status = -1; waitpid(p, &status, 0); return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}
static int part_update(int argc, char **argv)
{
    test_update_key = read_file(place("kunci.pub"), 10000, NULL); releases = (http_server){"localhost", argv[3], "/rilis", read_file(argv[4], 100000, NULL), "*/*"}; if (argc > 5) return one_version(argv[5]);
    for (int fd = 3; fd < 1024; ++fd) close(fd); /* what the shell has left open isn't the app's */
    char c[3000]; snprintf(c, sizeof(c), "mkdir -p '%s/dist/apps/rimakata' && printf '#!/bin/sh\\necho \"$@\" > %s/diberi\\nexec > %s/terbuka\\nls -l /proc/$$/fd\\nexit 7\\n' > '%s/dist/apps/rimakata/rimakata' && cp /proc/$PPID/exe '%s/lama' && python3 -I tools/buat_terbaru.py 99.1.0 '%s/kunci.pem' '%s/kunci.pub' '%s/dist' > /dev/null", root, root, root, root, root, root, root, root);
    if (system(c) || !write_file(place("app/wifi.txt"), "Rumah\nrahasia123\n", 17)) return 2;
    int end = start(argv, "lama"); CHECK(end == 7, "berakhir dengan %d", end); char *s = read_file(place("diberi"), 100, NULL); CHECK(s && !strcmp(s, "lanjut 360 1234567/1800000\n"), "%s", s ? s : "tidak dibuka"); free(s); s = read_file(place("salah-di-anak"), 10, NULL); CHECK(s && !strcmp(s, "0"), "%s", s ? s : "?"); free(s);
    s = read_file(place("terbuka"), 10000, NULL); CHECK(s != NULL); /* nothing of the old version is still open: no screen, no touch, no sound, no network */
    for (char *next, *row = s ? strtok_r(s, "\n", &next) : NULL; row; row = strtok_r(NULL, "\n", &next)) { char *to = strstr(row, " -> "); int fd = 0; if (to) { char *n = to; while (n > row && n[-1] != ' ') --n; fd = atoi(n); } CHECK(!to || fd < 3 || strstr(to, "app/rimakata") || strstr(to, "/fd"), "%s", row); } free(s);
    /* Something in the old version doesn't end: nobody is left in front of a page that says that the new one is being opened. */
    end = start(argv, "macet"); CHECK(end == 1, "berakhir dengan %d", end);
    CHECK(write_file(place("data/versi"), "0.9.0\n", 6)); CHECK(start(argv, "tetap") == 0); CHECK(write_file(place("data/versi"), "0.9.0\n", 6)); CHECK(start(argv, "baru") == 0);
    return CHECK_DONE("lagi");
}

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    root = argv[2]; hw.screen = 60; hw.touch = 1; char p[700]; snprintf(p, sizeof(p), "%s/data/terakhir", root); if (!write_file(p, "bahasa=id\nvolume-dac=40\n", 25)) return 2;
    if (!strcmp(argv[1], "buta")) { blind = true; setenv("RIMAKATA_DECODER", "/tidak/ada.so", 1); }
    if (!strcmp(argv[1], "utama")) { the_screen = pthread_self(); hw.on_folder = card_waits; }
    bool stubborn_one = !strcmp(argv[1], "bandel"); if (!strcmp(argv[1], "mati") || !strcmp(argv[1], "tolak") || stubborn_one) { sleeper = true; system_way = argv[1][0] == 't' ? REFUSES : OBEYS; char c[1500]; snprintf(c, sizeof(c), "python3 -I tests/make_stock.py '%s/stok' '%s/musik' POWER_SAVE=600", root, root); if (system(c)) return 2; }
    if (stubborn_one) return part_stubborn();
    if (!strcmp(argv[1], "lagi")) return part_update(argc, argv);
    paced = !strcmp(argv[1], "laju");
    int result = rimakata(1, (char *[]){"rimakata", NULL});
    if (paced) { CHECK(result == 0); return CHECK_DONE("laju"); }
    if (sleeper) { /* the pretend system never ends it: after a while that is a failure as well, and then it leaves as always, with the light on */
        CHECK(result == 0 && offs == 1 && pans == 1 && !ready, "hasil %d, %d kali", result, offs); CHECK(system_way == REFUSES ? waited <= 1 : waited >= 10 && waited <= 60, "%d detik", waited); CHECK(hw.screen == 60 && hw.touch == 1, "%d %d", hw.screen, hw.touch);
        return CHECK_DONE(argv[1]);
    }
    CHECK(!offs);
    if (blind) { /* it can't play anything, so it leaves at once: as politely as always, and with the reason in the trace */
        CHECK(result == 1 && !ready && pans == 1 && pictures > 0, "hasil %d", result); snprintf(p, sizeof(p), "%s/data/belum-selesai", root); CHECK(!file_exists(p), "dikira terputus");
        snprintf(p, sizeof(p), "%s/app/jejak.txt", root); char *s = read_file(p, 1 << 18, NULL); CHECK(s && strstr(s, "Rimakata ") && strstr(s, "no decoder") && !strcmp(s + strlen(s) - 7, "closed\n"), "%s", s ? s : "tanpa jejak"); free(s);
        return CHECK_DONE("buta");
    }
    CHECK(result == 0 && !ready && pans == 1, "hasil %d", result); CHECK(pictures > 3 && held > 0 && !held_early, "%d gambar, %d bagian ditahan, %d sebelum halaman pertama", pictures, (int)held, (int)held_early);
    snprintf(p, sizeof(p), "%s/app/jejak.txt", root); char *s = read_file(p, 1 << 18, NULL), *row = s ? strstr(s, "opened: logo after ") : NULL; int logo = -1, decoder = -1, first = -1;
    CHECK(row && sscanf(row, "opened: logo after %d ms, decoder %d, first page %d", &logo, &decoder, &first) == 3 && logo > 0 && decoder >= logo && first >= decoder && first < 20000, "%d %d %d", logo, decoder, first);
    CHECK(s && !strcmp(s + strlen(s) - 7, "closed\n")); printf("  %.150s", row ? row : "tanpa baris\n"); free(s);
    return CHECK_DONE("utama");
}
