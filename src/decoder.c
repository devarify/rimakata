#define MAKE_NEW_FIIO_DECODER
#include "decoder.h"
#include "fiio_decoder.h"

#include <dlfcn.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "util.h"

static struct {
    void *library;
    __typeof__(wzInitAllFileHandle) *init;
    __typeof__(WzCloseAllFileHandle) *shutdown;
    __typeof__(GetAudioMediaInfo) *info;
    __typeof__(GetAudioMediaInfoSimple) *info_simple;
    __typeof__(AudioCodecOpen) *open;
    __typeof__(AudioCodecRead) *read;
    __typeof__(AudioCodecSeek) *seek;
    __typeof__(AudioCodecClose) *close;
    __typeof__(AudioCodecGetPicBytesNew) *picture;
} api;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static _Atomic seek_unit unit = SEEK_UNKNOWN;

bool decoder_init(void)
{
    const char *path = getenv("RIMAKATA_DECODER");
    void *l = dlopen(path ? path : "/usr/lib/libfiio_decoder.so", RTLD_NOW | RTLD_LOCAL);
    if (!l) {
        fprintf(stderr, "Decoder: %s\n", dlerror());
        return false;
    }
    api.init = dlsym(l, "wzInitAllFileHandle");
    api.shutdown = dlsym(l, "WzCloseAllFileHandle");
    api.info = dlsym(l, "GetAudioMediaInfo");
    api.info_simple = dlsym(l, "GetAudioMediaInfoSimple");
    api.open = dlsym(l, "AudioCodecOpen");
    api.read = dlsym(l, "AudioCodecRead");
    api.seek = dlsym(l, "AudioCodecSeek");
    api.close = dlsym(l, "AudioCodecClose");
    api.picture = dlsym(l, "AudioCodecGetPicBytesNew");
    /* Without the Simple call this is the old library, whose MediaInfo has another layout. */
    if (!api.init || !api.shutdown || !api.info || !api.info_simple || !api.open || !api.read ||
        !api.seek || !api.close) {
        fprintf(stderr, "Decoder: this firmware has an older decoder library\n");
        dlclose(l);
        return false;
    }
    api.library = l;
    api.init();
    return true;
}

void decoder_shutdown(void)
{
    pthread_mutex_lock(&lock);
    if (api.library)
        api.shutdown();
    api.library = NULL;
    pthread_mutex_unlock(&lock);
}

static int number(const char *text)
{
    int n = text ? atoi(text) : 0;
    return n > 0 && n < 10000 ? n : 0;
}

/* Seconds or milliseconds: pick whichever is closer to what size and bit rate suggest. */
static int32_t duration_ms(const struct MediaInfo *m, const char *path)
{
    if (m->duration <= 0)
        return 0;
    struct stat st;
    double bits = m->bitRate > 0 ? m->bitRate : 0;
    if (bits > 0 && bits < 20000)
        bits *= 1000; /* given in kbit/s */
    if (bits > 0 && stat(path, &st) == 0 && st.st_size > 0) {
        double guess = (double)(st.st_size - (m->picSize > 0 && m->picSize < st.st_size ? m->picSize : 0)) * 8 / bits;
        if (guess > 0.5) {
            double as_s = fabs(log(m->duration / guess)), as_ms = fabs(log(m->duration / 1000.0 / guess));
            if (as_s < as_ms && m->duration < 2000000)
                return m->duration * 1000;
            return m->duration;
        }
    }
    return m->duration < 10000 ? m->duration * 1000 : m->duration;
}

bool decoder_info(const char *path, track_info *out, bool with_lyrics)
{
    memset(out, 0, sizeof(*out));
    struct MediaInfo *m = NULL;
    pthread_mutex_lock(&lock);
    int result = api.library ? (with_lyrics ? api.info : api.info_simple)((char *)path, &m) : -1;
    pthread_mutex_unlock(&lock);
    bool ok = result > 0 && m && m->sampleRate > 0 && (m->channels == 1 || m->channels == 2);
    if (ok) {
        text_clean(out->title, TEXT_MAX, m->title);
        text_clean(out->artist, TEXT_MAX, m->artist);
        text_clean(out->album, TEXT_MAX, m->album);
        text_clean(out->album_artist, TEXT_MAX, m->album_artist);
        out->disc = number(m->disc);
        out->track = number(m->track);
        out->rate = m->sampleRate;
        out->channels = m->channels;
        out->duration_ms = duration_ms(m, path);
        if (isfinite(m->replaygain_track_gain) && fabsf(m->replaygain_track_gain) < 30)
            out->gain_db = m->replaygain_track_gain;
        if (isfinite(m->replaygain_track_peak) && m->replaygain_track_peak > 0 && m->replaygain_track_peak < 10)
            out->peak = m->replaygain_track_peak;
        if (with_lyrics && m->lrc && m->lrc_size > 0 && m->lrc_size < 1000000) {
            size_t n = strnlen(m->lrc, (size_t)m->lrc_size);
            if ((out->lyrics = malloc(n + 1))) {
                memcpy(out->lyrics, m->lrc, n);
                out->lyrics[n] = '\0';
            }
        }
    }
    if (m) {
        free(m->title);
        free(m->artist);
        free(m->album);
        free(m->style);
        free(m->album_artist);
        free(m->data);
        free(m->disc);
        free(m->track);
        free(m->lrc);
        free(m->cue_sheet);
        free(m);
    }
    return ok;
}

int decoder_open(const char *path)
{
    pthread_mutex_lock(&lock);
    int handle = api.library ? api.open((char *)path, NULL, NULL, 0) : -1;
    pthread_mutex_unlock(&lock);
    return handle;
}

void decoder_close(int handle)
{
    pthread_mutex_lock(&lock);
    if (api.library && handle >= 0)
        api.close(handle);
    pthread_mutex_unlock(&lock);
}

int decoder_read(int handle, int32_t *frames, int count)
{
    int bytes = count * 8;
    pthread_mutex_lock(&lock);
    int n = api.library ? api.read(handle, (char *)frames, bytes) : -1;
    pthread_mutex_unlock(&lock);
    if (n < 0 || n > bytes || n % 8)
        return -1;
    return n / 8;
}

static void raw_seek(int handle, double position)
{
    pthread_mutex_lock(&lock);
    if (api.library)
        api.seek(handle, position);
    pthread_mutex_unlock(&lock);
}

bool decoder_seek(int handle, int32_t position_ms)
{
    if (unit != SEEK_SECONDS && unit != SEEK_MILLISECONDS)
        return false;
    raw_seek(handle, unit == SEEK_SECONDS ? position_ms / 1000.0 : position_ms);
    return true;
}

void *decoder_picture(const char *path, size_t max, size_t *length)
{
    char *data = NULL;
    pthread_mutex_lock(&lock);
    int n = api.library && api.picture ? api.picture((char *)path, &data, (int)max) : 0;
    pthread_mutex_unlock(&lock);
    if (n <= 0 || (size_t)n > max || !data) {
        free(data);
        return NULL;
    }
    *length = (size_t)n;
    return data;
}

void decoder_set_seek_unit(seek_unit value)
{
    unit = value;
}

seek_unit decoder_seek_unit(void)
{
    return unit;
}

/* Jump to 5 s before the end and count what is left. */
static bool leaves_five_seconds(const char *path, const track_info *info, double target)
{
    int handle = decoder_open(path);
    if (handle < 0)
        return false;
    raw_seek(handle, target);
    static int32_t block[1024 * 2];
    int64_t frames = 0;
    int empty = 0;
    while (frames < (int64_t)info->rate * 9) {
        int n = decoder_read(handle, block, 1024);
        if (n < 0 || (n == 0 && ++empty > 50))
            break;
        if (n == 0)
            usleep(2000);
        frames += n;
    }
    decoder_close(handle);
    return frames > info->rate * 2 && frames < (int64_t)info->rate * 9;
}

seek_unit decoder_measure_seek(const char *path, const track_info *info)
{
    if (info->duration_ms < 30000 || info->rate <= 0)
        return SEEK_UNKNOWN;
    double target = info->duration_ms - 5000;
    if (leaves_five_seconds(path, info, target / 1000))
        return SEEK_SECONDS;
    if (leaves_five_seconds(path, info, target))
        return SEEK_MILLISECONDS;
    return SEEK_NONE;
}
