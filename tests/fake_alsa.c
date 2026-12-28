/* Bluetooth headphones that take sound as fast as it plays. Built as a library, like the firmware's libasound. */
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

int fake_alsa_ran_dry, fake_alsa_prepared; /* a stream that ran dry takes nothing until it is prepared again */
int fake_alsa_gone, fake_alsa_late, fake_alsa_open, fake_alsa_opens;
long long fake_alsa_frames;
int fake_alsa_peak;
char fake_alsa_name[100];
static unsigned int rate, wait;
static long long sent;
static double began;
static double clock_s(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static long long left(void) { long long n = sent - (long long)((clock_s() - began) * rate); return n < 0 ? 0 : n; }

int snd_pcm_open(void **pcm, const char *name, int stream, int mode)
{
    if (stream || mode || fake_alsa_open) abort();
    if (fake_alsa_gone) return -ENODEV;
    if (fake_alsa_late > 0) { --fake_alsa_late; return -EBUSY; }
    strncpy(fake_alsa_name, name, 99); fake_alsa_open = 1; ++fake_alsa_opens; *pcm = &sent; return 0;
}
int snd_pcm_set_params(void *pcm, int format, int access, unsigned int channels, unsigned int r, int resample, unsigned int us)
{
    if (pcm != &sent || format != 10 || access != 3 || channels != 2 || !resample) abort();
    rate = r; wait = (unsigned int)((long long)r * us / 1000000); sent = 0; began = clock_s(); return 0;
}
long snd_pcm_writei(void *pcm, const void *data, unsigned long n)
{
    if (pcm != &sent || !fake_alsa_open) abort();
    if (fake_alsa_gone) return -ENODEV;
    if (fake_alsa_ran_dry) return -EPIPE;
    if (!left()) { sent = 0; began = clock_s(); }
    while (left() + (long long)n > wait) usleep(1000);
    const int32_t *in = data;
    for (unsigned long i = 0; i < n * 2; ++i) if (abs(in[i] / 65536) > fake_alsa_peak) fake_alsa_peak = abs(in[i] / 65536);
    sent += (long long)n; fake_alsa_frames += (long long)n;
    return (long)n;
}
int snd_pcm_delay(void *pcm, long *n) { if (pcm != &sent) abort(); *n = (long)left(); return fake_alsa_gone ? -ENODEV : 0; }
int snd_pcm_prepare(void *pcm) { if (pcm != &sent || !fake_alsa_open) abort(); if (fake_alsa_gone) return -ENODEV; fake_alsa_ran_dry = 0; ++fake_alsa_prepared; sent = 0; return 0; }
int snd_pcm_drop(void *pcm) { if (pcm != &sent) abort(); sent = 0; return 0; }
int snd_pcm_close(void *pcm) { if (pcm != &sent || !fake_alsa_open) abort(); fake_alsa_open = 0; return 0; }
