#include "fake_hw.h"

#include <asoundlib.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "disc_hw.h"

fake_hw hw = {.screen = 60, .touch = 1};
#define RULE(x) do { if (!(x)) { fprintf(stderr, "SDK rule broken: %s (%s)\n", #x, __func__); abort(); } } while (0)

struct disc_hw_audio { unsigned int rate; int powered, muted; };
struct pcm { int usb; struct pcm_config c; unsigned int size; int running, ready, dead; long long written, played; double since; };
static struct disc_hw_audio dac;
static struct pcm *the_pcm;
static int dac_open;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static double clock_s(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }

void fake_reset(void)
{
    int *heard = hw.heard; long long room = hw.heard_room;
    memset(&hw, 0, sizeof(hw));
    hw.screen = 60; hw.touch = 1; hw.heard = heard; hw.heard_room = room;
}

int disc_hw_audio_open(disc_hw_audio **a, unsigned int rate)
{
    RULE(!dac_open && !the_pcm);
    if (hw.dac_open_fails > 0) { --hw.dac_open_fails; return -EIO; }
    dac = (struct disc_hw_audio){.rate = rate, .powered = 1, .muted = 1};
    dac_open = 1; hw.dac_opens++; hw.dac_powered = 1; *a = &dac;
    return 0;
}
void disc_hw_audio_close(disc_hw_audio *a) { if (!a) return; RULE(dac_open && !the_pcm); dac_open = 0; hw.dac_powered = 0; }
int disc_hw_audio_set_rate(disc_hw_audio *a, unsigned int r) { RULE(!the_pcm); if (!a->powered) return -EHOSTDOWN; a->rate = r; return 0; }
int disc_hw_audio_set_attenuation(disc_hw_audio *a, unsigned int l, unsigned int r)
{ RULE(l <= 255 && r <= 255); if (!a->powered) return -EHOSTDOWN; hw.percent_left = (int)l; hw.percent_right = (int)r; return 0; }
int disc_hw_audio_set_filter(disc_hw_audio *a, disc_hw_dac_filter f) { (void)a; hw.filter = (int)f; return 0; }
int disc_hw_audio_set_dre(disc_hw_audio *a, int e) { (void)a; hw.dre = e; return 0; }
int disc_hw_audio_set_mute(disc_hw_audio *a, int m) { if (!a->powered) return -EHOSTDOWN; a->muted = m; return 0; }
int disc_hw_audio_set_power(disc_hw_audio *a, int p) { RULE(!the_pcm); if (p && !a->powered) a->muted = 1; a->powered = p; hw.dac_powered = p; return 0; }

int disc_hw_backlight_get(unsigned int *p) { *p = (unsigned int)hw.screen; return 0; }
int disc_hw_backlight_set(unsigned int p) { RULE(hw.screen > 0); hw.screen = (int)p; hw.screen_changes++; return 0; }
int disc_hw_screen_set(unsigned int p) { hw.screen = (int)p; hw.screen_changes++; return 0; }
int disc_hw_touch_set_awake(int a) { hw.touch = a; return 0; }
int disc_hw_battery_current_raw(int *c) { *c = -120; return 0; }
int disc_hw_battery_voltage_uv(int *v) { *v = 3900000; return 0; }
int disc_hw_battery_temperature_decic(int *t) { *t = 301; return 0; }

static int key_pipe[2] = {-1, -1};
int disc_hw_keys_open(void) { if (pipe(key_pipe)) return -errno; fcntl(key_pipe[0], F_SETFL, O_NONBLOCK); return key_pipe[0]; }
int disc_hw_keys_read(int fd, unsigned int *code, int *value)
{ int k[2]; ssize_t n = read(fd, k, sizeof(k)); if (n < 0) return -errno; if (n != sizeof(k)) return -ENODEV; *code = (unsigned int)k[0]; *value = k[1]; return 1; }
void fake_key(int code, int value) { int k[2] = {code, value}; if (write(key_pipe[1], k, sizeof(k)) < 0) abort(); }
disc_hw_key disc_hw_key_from_code(unsigned int code)
{ static const unsigned char t[] = {2, 4, 3, 0, 0, 0, 0, 0, 0, 1, 0, 0, 3, 4, 1, 1, 4, 3, 2, 2}; return code - 250 < 20 ? t[code - 250] : 0; }

static void advance(struct pcm *p)
{
    if (!p->running) return;
    double rate = p->c.rate * (hw.speed ? hw.speed : 1);
    long long due = (long long)((clock_s() - p->since) * rate);
    if (due > p->written - p->played) { due = p->written - p->played; if (p->written) { p->running = 0; hw.underruns++; } }
    if (due > 0) { p->played += due; p->since += (double)due / rate; if (!p->dead) hw.frames += due; else hw.silent += due; }
}
/* What was heard is stored at write time and trimmed on stop. */
static long long heard_at;
struct pcm *pcm_open(unsigned int card, unsigned int dev, unsigned int flags, const struct pcm_config *c)
{
    int bytes = c->format == PCM_FORMAT_S32_LE ? 4 : c->format == PCM_FORMAT_S24_3LE ? 3 : c->format == PCM_FORMAT_S16_LE ? 2 : 0;
    RULE(!the_pcm && flags == PCM_OUT && c->channels == 2 && bytes);
    RULE(card ? (int)card == hw.usb_card && dev == 0 && !(dac_open && dac.powered) : dev == 3 && bytes == 4 && dac_open && dac.powered && dac.rate == c->rate);
    struct pcm *p = calloc(1, sizeof(*p));
    if (card) {
        p->usb = bytes; p->c = *c; p->size = c->period_size * c->period_count;
        p->ready = !hw.usb_gone && bytes <= hw.usb_most_bytes && (int)c->rate <= hw.usb_most_rate && p->size * bytes * 2 <= 1 << 20;
        hw.usb_format = bytes; the_pcm = p; heard_at = hw.frames;
        if (p->ready) hw.pcm_opens++;
        return p;
    }
    p->c = *c; p->size = c->period_size * c->period_count; p->ready = 1;
    if (hw.pcm_open_fails > 0) { --hw.pcm_open_fails; p->ready = 0; }
    if (hw.max_period && (int)c->period_size > hw.max_period) p->ready = 0;
    if (hw.only_rate && hw.only_rate != (int)c->rate) p->ready = 0;
    the_pcm = p; hw.pcm_opens++; heard_at = hw.frames;
    return p;
}
int pcm_close(struct pcm *p) { RULE(p == the_pcm); pthread_mutex_lock(&lock); advance(p); the_pcm = NULL; pthread_mutex_unlock(&lock); free(p); return 0; }
int pcm_is_ready(const struct pcm *p) { return p->ready; }
unsigned int pcm_get_buffer_size(const struct pcm *p) { return p->size; }
const char *pcm_get_error(const struct pcm *p) { (void)p; return "pretend failure"; }
int pcm_writei(struct pcm *p, const void *data, unsigned int n)
{
    RULE(p == the_pcm && p->ready);
    if (hw.write_fails > 0) { --hw.write_fails; return -EIO; }
    if (p->usb && hw.usb_gone) return -ENODEV;
    if (!p->usb && dac.muted) p->dead = 1;
    if (hw.runaway) { p->written += n; p->played += n; return p->written == n ? 0 : (int)n; }
    int first = p->written == 0;
    const int *in = data; const unsigned char *raw = data;
    for (unsigned int done = 0; done < n;) {
        advance(p);
        long long room = p->size - (p->written - p->played);
        if (room <= 0) { usleep(1000); continue; }
        unsigned int k = n - done < room ? n - done : (unsigned int)room;
        for (unsigned int i = 0; i < k; ++i, ++heard_at)
            if (!p->dead && heard_at < hw.heard_room) {
                unsigned int v = (unsigned int)in[p->usb ? 0 : (done + i) * 2];
                if (p->usb) { v = 0; for (int k = 0; k < p->usb; ++k) v |= (unsigned int)raw[(done + i) * 2 * p->usb + k] << (32 - p->usb * 8 + k * 8); }
                hw.heard[heard_at] = (int)v;
            }
        p->written += k; done += k;
        if (!p->running && p->written - p->played >= p->c.start_threshold) { p->running = 1; p->since = clock_s(); }
    }
    return first ? 0 : (int)n;
}
/* Seen on a real Disc: after a stop the same PCM takes everything without an error, but nothing is heard. */
int pcm_stop(struct pcm *p) { RULE(p == the_pcm); advance(p); p->dead = 1; p->running = 0; p->written = p->played = 0; heard_at = hw.frames; return 0; }
/* As the kernel does it: what was passed on already stays so, and a stream that ran dry gives nothing. */
long fake_take_back(struct pcm *p, unsigned long n)
{
    RULE(p == the_pcm && p->ready && p->usb && n);
    if (hw.keeps_all) return -EINVAL;
    advance(p);
    if (!p->running) return -EPIPE;
    if ((long long)n > p->written - p->played) n = (unsigned long)(p->written - p->played);
    if (hw.edge) { long long from = p->written - (long long)n, to = from + ((hw.edge - 6 - from % hw.edge) + hw.edge) % hw.edge; if (to < p->written) n = (unsigned long)(p->written - to); }
    p->written -= (long long)n; heard_at -= (long long)n; hw.taken_back++;
    return (long)n;
}
int pcm_get_file_descriptor(const struct pcm *p) { (void)p; return -1; }
long pcm_get_delay(struct pcm *p) { advance(p); if (hw.no_delay) return -1; return (long)(p->written - p->played); }
