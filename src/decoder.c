#define MAKE_NEW_FIIO_DECODER
#include "decoder.h"
#include "fiio_decoder.h"

#include <dlfcn.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "dsd.h"
#include "tags.h"
#include "util.h"

#define FRAMES 512 /* what the SDK example asks for at a time */

static struct {
    void *library;
    __typeof__(wzInitAllFileHandle) *init;
    __typeof__(WzCloseAllFileHandle) *shutdown;
    __typeof__(GetAudioMediaInfo) *info;
    __typeof__(AudioCodecOpen) *open;
    __typeof__(AudioCodecRead) *read;
    __typeof__(AudioCodecSeek) *seek;
    __typeof__(AudioCodecClose) *close;
} api;

static struct {
    bool started;
    int handle;
    /* The header doesn't say whether a mono song comes as one or two channels, so the sound tells. */
    enum { STEREO, MONO, MONO_UNSURE } layout;
    int32_t block[FRAMES * 2];
    int have, at;
} now = {.handle = -1};

bool decoder_load(void)
{
    const char *path = getenv("RIMAKATA_DECODER");
    void *l = dlopen(path ? path : "/usr/lib/libfiio_decoder.so", RTLD_NOW | RTLD_LOCAL);
    if (!l) {
        note("decoder: %s", dlerror());
        return false;
    }
    api.init = dlsym(l, "wzInitAllFileHandle");
    api.shutdown = dlsym(l, "WzCloseAllFileHandle");
    api.info = dlsym(l, "GetAudioMediaInfo");
    api.open = dlsym(l, "AudioCodecOpen");
    api.read = dlsym(l, "AudioCodecRead");
    api.seek = dlsym(l, "AudioCodecSeek");
    api.close = dlsym(l, "AudioCodecClose");
    /* Without the Simple call this is the old library, whose MediaInfo has another layout. */
    if (!api.init || !api.shutdown || !api.info || !api.open || !api.read || !api.seek || !api.close || !dlsym(l, "GetAudioMediaInfoSimple")) {
        note("decoder: this firmware has an older decoder library");
        dlclose(l);
        return false;
    }
    api.library = l;
    return true;
}

void decoder_unload(void)
{
    decoder_close();
    if (api.library)
        dlclose(api.library);
    memset(&api, 0, sizeof(api));
}

void decoder_close(void)
{
    dsd_close();
    if (now.handle >= 0)
        api.close(now.handle);
    if (now.started)
        api.shutdown();
    now.handle = -1;
    now.started = false;
    now.have = now.at = 0;
}

/* Fills the block. >0 frames, 0 nothing yet, -1 end, other values below 0 are what the decoder said. */
static int fill(void)
{
    int size = now.layout == STEREO ? 8 : 4;
    int bytes = api.read(now.handle, (char *)now.block, FRAMES * size);
    if (bytes <= 0)
        return bytes;
    if (bytes > FRAMES * size || bytes % size)
        return -100000 - bytes;
    int samples = bytes / 4;
    if (now.layout == MONO_UNSURE) {
        bool sound = false, pairs = samples % 2 == 0;
        for (int i = 0; i + 1 < samples; i += 2) {
            sound |= now.block[i] || now.block[i + 1];
            pairs &= now.block[i] == now.block[i + 1];
        }
        if (sound)
            now.layout = pairs ? STEREO : MONO;
    }
    if (now.layout != STEREO) {
        for (int i = samples - 1; i >= 0; --i)
            now.block[i * 2] = now.block[i * 2 + 1] = now.block[i];
        return samples;
    }
    return samples / 2;
}

static bool try_open(const char *path, decoder_info *out)
{
    memset(out, 0, sizeof(*out));
    decoder_close();
    api.init();
    now.started = true;
    struct MediaInfo *m = NULL;
    int result = api.info((char *)path, &m);
    if (result > 0 && m) {
        out->rate = m->sampleRate;
        out->channels = m->channels;
        out->duration_ms = m->duration <= 0 ? 0 : m->duration < 10000 ? m->duration * 1000 : m->duration; /* seconds or ms */
        if (isfinite(m->replaygain_track_gain) && fabsf(m->replaygain_track_gain) < 30)
            out->gain_db = m->replaygain_track_gain;
        if (isfinite(m->replaygain_track_peak) && m->replaygain_track_peak > 0 && m->replaygain_track_peak < 10)
            out->peak = m->replaygain_track_peak;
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
    int said_rate = out->rate, said_channels = out->channels;
    /* The file itself knows its length and shape best. */
    static track_info file;
    if (tags_read(path, &file)) {
        if (file.duration_ms > 0)
            out->duration_ms = file.duration_ms;
        if (out->rate <= 0)
            out->rate = file.rate;
        if (out->channels <= 0)
            out->channels = file.channels;
    }
    int first = 0;
    if (out->rate > 0 && (out->channels == 1 || out->channels == 2)) {
        now.handle = api.open((char *)path, NULL, NULL, 0);
        now.layout = out->channels == 1 ? MONO_UNSURE : STEREO;
        for (int i = 0; now.handle >= 0 && i < 100 && (first = fill()) == 0; ++i)
            usleep(5000);
        if (first > 0) {
            now.have = first;
            return true;
        }
    }
    note("song failed: %s | info %d rate %d channels %d | file rate %d channels %d | open %d read %d", path_name(path), result, said_rate,
         said_channels, file.rate, file.channels, now.handle, first);
    decoder_close();
    return false;
}

bool decoder_open(const char *path, bool narrow, decoder_info *info)
{
    if (!api.library || !file_exists(path))
        return false;
    decoder_close();
    dsd_sound s;
    if (dsd_open(path, narrow, &s)) {
        *info = (decoder_info){.rate = s.rate, .channels = s.channels, .duration_ms = s.duration_ms, .remade = true};
        return true;
    }
    if (has_ext(path, "dsf") || has_ext(path, "dff") || dsd_named(path)) { /* the firmware might play the bits as they are, and that is loud noise */
        note("song failed: %s | no DSD that can be played", path_name(path));
        return false;
    }
    return try_open(path, info) || try_open(path, info);
}

void decoder_follow(const char *path)
{
    dsd_follow(path);
}

int decoder_read(int32_t *frames, int count)
{
    if (dsd_is_open())
        return dsd_read(frames, count);
    int done = 0;
    while (now.handle >= 0 && done < count) {
        if (now.at == now.have) {
            now.at = now.have = 0;
            int n = fill();
            if (n < -1)
                note("read said %d", n);
            if (n <= 0)
                return done ? done : n < 0 ? -1 : 0;
            now.have = n;
        }
        int n = now.have - now.at < count - done ? now.have - now.at : count - done;
        memcpy(frames + done * 2, now.block + now.at * 2, (size_t)n * 8);
        now.at += n;
        done += n;
    }
    return done ? done : -1;
}

/* Milliseconds: with seconds the decoder starts over (seen on real devices by the Disc Albums project). */
void decoder_seek(int32_t position_ms)
{
    dsd_seek(position_ms);
    now.have = now.at = 0;
    if (now.handle >= 0)
        api.seek(now.handle, position_ms);
}
