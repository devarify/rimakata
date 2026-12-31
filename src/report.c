#include "report.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/utsname.h>

#include "audio_out.h"
#include "disc_hw.h"
#include "guard.h"
#include "player.h"
#include "port.h"
#include "stock.h"
#include "text.h"
#include "util.h"
#include "wifi.h"

#define COMMAND_MS 4000 /* the slowest takes less than one second */

static struct {
    uint32_t at;
    unsigned int code;
    int value;
} keys[40];
static int key_count;

void report_key(unsigned int code, int value)
{
    keys[key_count % 40].at = (uint32_t)now_ms();
    keys[key_count % 40].code = code;
    keys[key_count++ % 40].value = value;
}

void report_text(char *out, size_t size, const report_facts *f)
{
    int volts = 0, warm = 0;
    disc_hw_battery_voltage_uv(&volts);
    disc_hw_battery_temperature_decic(&warm);
    char key[60] = "-";
    if (key_count)
        snprintf(key, sizeof(key), "%u / %d", keys[(key_count - 1) % 40].code, keys[(key_count - 1) % 40].value);
    snprintf(out, size, "Key %s\nTouch %d, %d\nSongs %d   Audio %u\n%d.%02d V   %d °C\nRimakata %s", key, f->touch_x, f->touch_y, f->songs,
             ao_buffer(), volts / 1000000, volts % 1000000 / 10000, warm / 10, RK_VERSION);
}

static void copy_stream(FILE *out, const char *title, FILE *in, size_t most)
{
    char data[8000];
    size_t n = in ? fread(data, 1, most < sizeof(data) - 1 ? most : sizeof(data) - 1, in) : 0;
    data[n] = '\0';
    fprintf(out, "\n[%s]\n%s\n", title, n ? data : "-");
}

static void copy_file(FILE *out, const char *title, const char *path)
{
    FILE *in = fopen(path, "re");
    copy_stream(out, title, in, 1500);
    if (in)
        fclose(in);
}

static struct {
    pthread_t thread;
    bool runs, saved;
    atomic_bool stop, over;
    char *head, path[700]; /* what only the app itself knows was written when it was asked for */
} job;

static void copy_command(FILE *out, const char *title, const char *command)
{
    static char said[8000];
    if (job.stop)
        return;
    run_script("-c", command, "sh", said, sizeof(said), COMMAND_MS, &job.stop);
    fprintf(out, "\n[%s]\n%s\n", title, *said ? said : "-");
}

static char *own_words(const report_facts *f)
{
    char s[300], *data = NULL;
    size_t length = 0;
    FILE *out = open_memstream(&data, &length);
    if (!out)
        return NULL;
    report_text(s, sizeof(s), f);
    fprintf(out, "Rimakata\n\n%s\n\n[keys: ms code value]\n", s);
    for (int i = key_count > 40 ? key_count - 40 : 0; i < key_count; ++i)
        fprintf(out, "%u %u %d\n", keys[i % 40].at, keys[i % 40].code, keys[i % 40].value);
    fprintf(out, "\n[settings of the Disc]\n%s\nlanguage: %s\n", f->settings, f->system_language < 0 ? "-" : lang_tags[f->system_language]);
    player_status p = player_get();
    fprintf(out, "\n[song]\n%s\nstate %d at %d of %d ms\n", f->song, p.state, (int)p.position_ms, (int)p.duration_ms);
    char *seen = notes();
    fprintf(out, "\n[notes: s what]\n%s", seen ? seen : "");
    free(seen);
    fprintf(out, "\n[library]\n%d songs, %d albums\n", f->songs, f->albums);
    char dac[60] = "none";
    port_dac(dac, sizeof(dac));
    fprintf(out, "\n[port]\nlooked after by %s, %s, DAC: %s\n", port_ours() ? "Rimakata" : "the Disc", port_feeds() ? "feeds" : "charges", dac);
    if (fclose(out)) {
        free(data);
        return NULL;
    }
    return data;
}

static void *ask_all(void *unused)
{
    (void)unused;
    char *data = NULL;
    size_t length = 0;
    FILE *out = open_memstream(&data, &length);
    if (!out) {
        job.over = true;
        return NULL;
    }
    fprintf(out, "%s\n[Wi-Fi]\nnetworks known to the Disc: %d\n\n[files]\n", job.head, wifi_from_disc());
    static const char *const files[] = {"/usr/share/udhcpc/default.script", "/usr/project/config/fonts/SourceHanSans-Regular.ttc",
                                        "/usr/lib/libfiio_decoder.so", STOCK_SONGS, STOCK_SETTINGS, STOCK_WIFI, "/usr/project/bluetoothd", "/usr/lib/libasound.so.2",
                                        "/etc/alsa/conf.d/20-bluealsa.conf", "/lib/firmware/bt_bcm/BCM4343A1_001.002.009.1026.1055.hcd"};
    for (size_t i = 0; i < ARRAY_LEN(files); ++i)
        fprintf(out, "%s: %s\n", files[i], file_exists(files[i]) ? "yes" : "no");
    struct utsname u;
    if (uname(&u) == 0)
        fprintf(out, "\n[system]\n%s %s %s\n", u.sysname, u.release, u.machine);
    copy_file(out, "os-release", "/etc/os-release");
    /* Only how the tables are built, never what is in them: enough to check that its favourites and playlists are read right. */
    copy_command(out, "tables of the Disc's song list", "sqlite3 -readonly /usr/data/fiio/db/song.db .schema 2>/dev/null");
    copy_command(out, "tables of the Disc's settings", "sqlite3 -readonly /usr/data/fiio/db/sysconfig.db .schema 2>/dev/null");
    copy_command(out, "the Disc's own lock screen, without the picture's place", "sqlite3 -readonly /usr/data/fiio/db/theme.db 'SELECT POS_ID, TYPE, ALPHA, LOCK_TIME, LOCK_DATE, LOCK_BATTERY, LOCK_ID3, FRONT_COLOR, IS_SYSTEM, USE, length(PATH) FROM CUSTOM_THEME' 2>/dev/null");
    copy_command(out, "clock", "date '+%Y-%m-%d %H:%M %Z %z'; ls -l /etc/localtime /etc/TZ 2>/dev/null");
    copy_command(out, "equalizer presets that can be read", "sqlite3 -readonly " STOCK_SONGS " 'SELECT STYLE_PRESET, MASTER_GAIN, length(PARAMS_JSON) FROM PEQ' 2>/dev/null");
    copy_command(out, "Bluetooth programs", "for p in bluealsa bluetoothctl brcm_patchram_plus hciconfig; do echo $p: $(command -v $p); done; bluealsa --version 2>/dev/null | head -n 1; bluealsa --help 2>&1 | grep -i alive; bluetoothctl --version 2>&1 | head -n 1; cat /sys/class/rfkill/rfkill*/name 2>/dev/null");
    /* Whether the sound could leave through USB-C, to another player that acts as a DAC. Only looked at. */
    copy_command(out, "USB", "for f in /sys/class/usb_role/*/role /sys/class/typec/port*/*_role /sys/class/typec/port*/port_type /sys/class/udc/*/state "
                             "/sys/bus/usb/devices/*/product /sys/class/power_supply/*/online /sys/class/power_supply/*/capacity /sys/class/power_supply/*/status /proc/asound/cards /proc/asound/pcm /proc/asound/card[1-9]/stream0; do "
                             "[ -r $f ] && echo \"$f: $(cat $f 2>/dev/null)\"; done; "
                             "ls -l /sys/class/usb_role/*/role /sys/class/typec/port*/power_role 2>/dev/null; echo drivers: $(ls /sys/bus/usb/drivers 2>/dev/null); "
                             "echo gadgets: $(ls /sys/kernel/config/usb_gadget 2>/dev/null); zcat /proc/config.gz 2>/dev/null | grep -E 'SND_USB|USB_DWC2|TYPEC|ROLE_SWITCH'");
    copy_command(out, "battery", "cd /sys/class/power_supply/cw221X-bat 2>/dev/null && for f in capacity status health cycle_count technology current_now voltage_now temp; do echo $f: $(cat $f 2>/dev/null); done; cat uevent");
    copy_command(out, "Bluetooth sound", "bluealsa-cli -v list-pcms 2>/dev/null | sed 's/dev_[0-9A-Fa-f_]*/dev/g'");
    /* Which mode the Disc runs in shows in what it started. */
    copy_command(out, "programs", "ps w 2>/dev/null | grep -v ' \\[' | cut -c1-110 | head -60 | sed -E 's/([0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}/(address)/g'");
    copy_file(out, "memory", "/proc/meminfo");
    /* What led here. The trace itself is written over by the visits that follow, and this is often read only after some of them. */
    static char steps[GUARD_LAST + 1];
    guard_last(steps);
    fprintf(out, "\n[the last steps]\n%s", steps);
    bool whole = fclose(out) == 0;
    job.saved = whole && !job.stop && write_file(job.path, data, length);
    free(data);
    job.over = true;
    return NULL;
}

static void finish(void)
{
    pthread_join(job.thread, NULL);
    free(job.head);
    job.head = NULL;
    job.runs = false;
}

bool report_begin(const report_facts *f)
{
    if (job.runs && job.over) /* nobody asked how it went: the screen was dark */
        finish();
    if (job.runs)
        return false;
    job.stop = job.over = job.saved = false;
    snprintf(job.path, sizeof(job.path), "%s/laporan.txt", f->app);
    job.head = own_words(f);
    guard_step("report");
    job.runs = job.head && pthread_create(&job.thread, NULL, ask_all, NULL) == 0;
    if (!job.runs)
        free(job.head);
    return job.runs;
}

report_state report_poll(void)
{
    if (!job.runs)
        return REPORT_NONE;
    if (!job.over)
        return REPORT_BUSY;
    finish();
    return job.saved ? REPORT_SAVED : REPORT_FAILED;
}

void report_stop(void)
{
    job.stop = true;
    if (job.runs)
        finish();
}
