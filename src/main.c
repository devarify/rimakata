#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <link.h>
#include <malloc.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <lvgl/lvgl.h>

#include "decoder.h"
#include "disc_hw.h"
#include "fbdev.h"
#include "guard.h"
#include "stock.h"
#include "ui.h"
#include "util.h"

#define SIZE 360

static volatile sig_atomic_t stop;
static lv_color_t pixels[SIZE * SIZE];
static int touch_fd = -1;
static struct {
    int x, y;
    bool down;
} touch;

static void on_signal(int number)
{
    (void)number;
    stop = 1;
}

static int open_touch(void)
{
    glob_t found = {0};
    int fd = -1;
    if (glob("/dev/input/event*", 0, NULL, &found) == 0)
        for (size_t i = 0; i < found.gl_pathc && fd < 0; ++i) {
            char name[64] = "";
            fd = open(found.gl_pathv[i], O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            if (fd >= 0 && (ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name) < 0 || strcmp(name, "cst816t"))) {
                close(fd);
                fd = -1;
            }
        }
    globfree(&found);
    return fd;
}

/* Reads up to the next complete report, so a quick tap is never lost between two frames. */
static bool read_report(void)
{
    struct input_event e;
    while (read(touch_fd, &e, sizeof(e)) == sizeof(e)) {
        if (e.type == EV_ABS && (e.code == ABS_X || e.code == ABS_MT_POSITION_X))
            touch.x = e.value;
        else if (e.type == EV_ABS && (e.code == ABS_Y || e.code == ABS_MT_POSITION_Y))
            touch.y = e.value;
        else if (e.type == EV_ABS && e.code == ABS_MT_TRACKING_ID)
            touch.down = e.value >= 0;
        else if (e.type == EV_KEY && e.code == BTN_TOUCH)
            touch.down = e.value != 0;
        else if (e.type == EV_SYN && e.code == SYN_REPORT)
            return true;
        else if (e.type == EV_SYN && e.code == SYN_DROPPED)
            touch.down = false;
    }
    return false;
}

static int clamp(int v)
{
    return v < 0 ? 0 : v >= SIZE ? SIZE - 1 : v;
}

static void read_touch(lv_indev_drv_t *driver, lv_indev_data_t *data)
{
    (void)driver;
    bool more = read_report();
    int x = clamp(touch.x), y = clamp(touch.y);
    /* The panel is mounted upside down; LVGL turns these points together with the picture. */
    bool pass = ui_touch(touch.down, SIZE - 1 - x, SIZE - 1 - y);
    data->point.x = (lv_coord_t)x;
    data->point.y = (lv_coord_t)y;
    data->state = touch.down && pass ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    data->continue_reading = more;
}

static void read_keys(int *fd)
{
    for (int i = 0; *fd >= 0 && i < 32; ++i) {
        unsigned int code;
        int value, result = disc_hw_keys_read(*fd, &code, &value);
        if (result == 1)
            ui_key(code, value);
        else {
            if (result != -EAGAIN && result != -EINTR) {
                note("Keys: %s", strerror(-result));
                close(*fd);
                *fd = -1;
            }
            return;
        }
    }
}

static void loop(void)
{
    int keys = disc_hw_keys_open();
    uint64_t before = now_ms();
    while (!stop && !ui_done() && fbdev_is_ready()) {
        read_keys(&keys);
        uint64_t now = now_ms();
        lv_tick_inc((uint32_t)(now - before));
        before = now;
        int wait = ui_step();
        lv_timer_handler();
        if (ui_busy())
            wait = 8;
        struct pollfd fds[] = {{.fd = ui_wake_fd(), .events = POLLIN}, {.fd = touch_fd, .events = POLLIN}, {.fd = keys, .events = POLLIN}};
        poll(fds, 3, wait);
    }
    if (keys >= 0)
        close(keys);
}

/* The program lives on the card: hold its pages in memory, so pulling the card out doesn't crash it. */
static int keep_in_memory(struct dl_phdr_info *info, size_t size, void *folder)
{
    (void)size;
    if (info->dlpi_name[0] && strncmp(info->dlpi_name, folder, strlen(folder)))
        return 0;
    for (int i = 0; i < info->dlpi_phnum; ++i)
        if (info->dlpi_phdr[i].p_type == PT_LOAD)
            mlock((void *)(info->dlpi_addr + info->dlpi_phdr[i].p_vaddr), info->dlpi_phdr[i].p_memsz);
    return 0;
}

static void app_folder(char *out, size_t size)
{
    char exe[600];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    exe[n > 0 ? n : 0] = '\0';
    path_dir(out, size, n > 0 ? exe : "./x");
}

/* If memory ever runs out in spite of all care, the system shall end Rimakata and not something the Disc needs to stay up. */
static void step_back(void)
{
    int fd = open("/proc/self/oom_score_adj", O_WRONLY | O_CLOEXEC);
    if (fd >= 0) {
        if (write(fd, "900", 3) != 3)
            note("oom_score_adj: %s", strerror(errno));
        close(fd);
    }
    mallopt(M_MMAP_THRESHOLD, 128 << 10); /* large blocks go back to the system at once */
    mallopt(M_ARENA_MAX, 2);
}

int main(void)
{
    step_back();
    guard_signals();
    char app[600];
    app_folder(app, sizeof(app));
    struct sigaction action = {.sa_handler = on_signal};
    sigaction(SIGTERM, &action, NULL);
    sigaction(SIGINT, &action, NULL);
    sigaction(SIGHUP, &action, NULL);
    signal(SIGPIPE, SIG_IGN);
    setenv("RES_OPTIONS", "timeout:3 attempts:2", 1);

    const char *mode = getenv("FIIO_APP_AUDIO_MODE");
    if (mode && !strcmp(mode, "managed"))
        fprintf(stderr, "Tap app.json again: the player still thinks it owns the sound\n");

    struct fb_var_screeninfo original;
    int fb = open("/dev/fb0", O_RDWR | O_CLOEXEC);
    if (fb < 0 || ioctl(fb, FBIOGET_VSCREENINFO, &original) < 0 || original.xres != SIZE || original.yres != SIZE ||
        original.bits_per_pixel != 32 || original.yres_virtual < 2 * SIZE) {
        fprintf(stderr, "This needs the 360 x 360 screen of the Snowsky Disc\n");
        return 1;
    }
    touch_fd = open_touch();
    if (touch_fd < 0) {
        fprintf(stderr, "Touch screen not found\n");
        return 1;
    }
    lv_init();
    fbdev_init();
    int result = 1;
    if (fbdev_is_ready() && decoder_load()) {
        static lv_disp_draw_buf_t buffer;
        static lv_disp_drv_t display;
        static lv_indev_drv_t pointer;
        lv_disp_draw_buf_init(&buffer, pixels, NULL, SIZE * SIZE);
        lv_disp_drv_init(&display);
        display.draw_buf = &buffer;
        display.flush_cb = fbdev_flush;
        display.hor_res = display.ver_res = SIZE;
        display.rotated = LV_DISP_ROT_180;
        display.sw_rotate = 1;
        lv_disp_drv_register(&display);
        lv_indev_drv_init(&pointer);
        pointer.type = LV_INDEV_TYPE_POINTER;
        pointer.read_cb = read_touch;
        lv_indev_drv_register(&pointer);

        static const http_server server = {"lrclib.net", "443", "/api", NULL}, spare = {"api.lrcmux.dev", "443", "/compat/lrclib/api", NULL};
        ui_options options = {.music = "/tmp/sdcard", .data = "/usr/data/rimakata", .app = app,
                              .cjk_font = "/usr/project/config/fonts/SourceHanSans-Regular.ttc", .server = &server, .spare = &spare, .stock_songs = STOCK_SONGS, .stock_settings = STOCK_SETTINGS, .stock_wifi = STOCK_WIFI};
        ui_start(&options);
        dl_iterate_phdr(keep_in_memory, app);
        loop();
        ui_stop();
        decoder_unload();
        result = fbdev_is_ready() ? 0 : 1;
    }
    fbdev_exit();
    ioctl(fb, FBIOPAN_DISPLAY, &original);
    close(fb);
    close(touch_fd);
    return result;
}
