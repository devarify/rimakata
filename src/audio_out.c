#include "audio_out.h"

#include <asoundlib.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include "disc_hw.h"

static disc_hw_audio *dac;
static struct pcm *pcm;
static unsigned int dac_rate, pcm_rate, buffer_frames;
static bool asleep;
static int volume = 40;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

/* DAC attenuation code, larger is quieter. 0% is silent; the steps follow the SDK example. */
static unsigned int attenuation(int percent)
{
    static const unsigned char steps[] = {255, 92, 88, 84, 80, 76, 72, 54, 36, 18, 0};
    if (percent <= 0)
        return 255;
    if (percent >= 100)
        return 0;
    if (percent < 10)
        return 92 + (unsigned int)(10 - percent) * 3;
    unsigned int low = steps[percent / 10], high = steps[percent / 10 + 1];
    return low - (low - high) * (unsigned int)(percent % 10) / 10;
}

static int apply_volume(void)
{
    unsigned int code = attenuation(volume);
    return disc_hw_audio_set_attenuation(dac, code, code);
}

void ao_set_volume(int percent)
{
    pthread_mutex_lock(&lock);
    volume = percent;
    if (dac && !asleep)
        apply_volume();
    pthread_mutex_unlock(&lock);
}

static void close_pcm(void)
{
    if (pcm)
        pcm_close(pcm);
    pcm = NULL;
    pcm_rate = 0;
}

static bool prepare_dac(unsigned int rate)
{
    int result = 0;
    if (!dac) {
        result = disc_hw_audio_open(&dac, rate);
        if (result) {
            dac = NULL;
            fprintf(stderr, "DAC open at %u Hz: %s\n", rate, strerror(-result));
            return false;
        }
        dac_rate = rate;
        asleep = false;
    }
    if (asleep) {
        result = disc_hw_audio_set_power(dac, 1);
        asleep = result != 0;
    }
    if (!result && dac_rate != rate) {
        result = disc_hw_audio_set_rate(dac, rate);
        dac_rate = result ? 0 : rate;
    }
    if (!result)
        result = apply_volume();
    if (!result)
        result = disc_hw_audio_set_mute(dac, 0);
    if (!result)
        return true;
    fprintf(stderr, "DAC setup at %u Hz: %s\n", rate, strerror(-result));
    disc_hw_audio_close(dac);
    dac = NULL;
    return false;
}

static bool open_pcm(unsigned int rate)
{
    /* Long periods let the CPU sleep; shorter ones are for drivers with a small buffer. */
    static const unsigned int per_second[] = {10, 20, 50};
    for (unsigned int i = 0; i < 3; ++i) {
        struct pcm_config config = {
            .channels = 2,
            .rate = rate,
            .period_size = rate / per_second[i],
            .period_count = 4,
            .format = PCM_FORMAT_S32_LE,
            .start_threshold = rate / per_second[i],
        };
        pcm = pcm_open(DISC_HW_PCM_CARD, DISC_HW_PCM_DEVICE, PCM_OUT, &config);
        if (pcm && pcm_is_ready(pcm)) {
            pcm_rate = rate;
            buffer_frames = pcm_get_buffer_size(pcm);
            return true;
        }
        fprintf(stderr, "PCM at %u Hz, period %u: %s\n", rate, config.period_size,
                pcm ? pcm_get_error(pcm) : "out of memory");
        close_pcm();
    }
    return false;
}

bool ao_open(unsigned int rate)
{
    pthread_mutex_lock(&lock);
    bool ok = pcm && pcm_rate == rate && !asleep;
    if (!ok) {
        close_pcm();
        /* A failed session is closed and built again once, as the SDK asks. */
        ok = prepare_dac(rate) || prepare_dac(rate);
    }
    pthread_mutex_unlock(&lock);
    return ok && (pcm || open_pcm(rate));
}

bool ao_write(const int32_t *frames, unsigned int count)
{
    while (pcm && count) {
        int n = pcm_writei(pcm, frames, count);
        if (n < 0) {
            fprintf(stderr, "PCM write: %s\n", pcm_get_error(pcm));
            return false;
        }
        /* tinyalsa 1.1.1 returns 0 when the first blocking write took everything. */
        if (n == 0)
            return true;
        if ((unsigned int)n > count)
            return false;
        frames += n * 2;
        count -= (unsigned int)n;
    }
    return pcm != NULL;
}

unsigned int ao_delay(void)
{
    if (!pcm)
        return 0;
    long delay = pcm_get_delay(pcm);
    return delay <= 0 ? 0 : delay > (long)buffer_frames ? buffer_frames : (unsigned int)delay;
}

unsigned int ao_buffer(void)
{
    return pcm ? buffer_frames : 0;
}

void ao_stop(void)
{
    if (pcm)
        pcm_stop(pcm);
}

void ao_sleep(void)
{
    pthread_mutex_lock(&lock);
    close_pcm();
    if (dac && !asleep)
        asleep = disc_hw_audio_set_power(dac, 0) == 0;
    pthread_mutex_unlock(&lock);
}

void ao_close(void)
{
    pthread_mutex_lock(&lock);
    close_pcm();
    if (dac)
        disc_hw_audio_close(dac);
    dac = NULL;
    asleep = false;
    pthread_mutex_unlock(&lock);
}
