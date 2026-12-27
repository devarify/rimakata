/* Stand-in for /usr/lib/libfiio_decoder.so. A "song" is a text file:
 *   FAKE rate=48000 ms=200000 title=... artist=... album=... track=1 broken=1 cut=5000
 * one field per line. Each sample holds its own frame number, so tests can prove nothing is lost or repeated. */
#define MAKE_NEW_FIIO_DECODER
#include "fiio_decoder.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct {
    long rate, ms, broken, cut, bits, gain, channels, seekable;
    char text[8][300];
    char lyrics[4000], cover[600];
} song;
static const char *const names[] = {"title", "artist", "album", "style", "album_artist", "date", "disc", "track"};

static int load(const char *path, song *s)
{
    memset(s, 0, sizeof(*s));
    s->rate = 48000;
    s->channels = 2;
    s->bits = 1000;
    s->seekable = 1;
    FILE *f = fopen(path, "r");
    char row[4100];
    if (!f)
        return -1;
    if (!fgets(row, sizeof(row), f) || strncmp(row, "FAKE", 4)) {
        fclose(f);
        return -1;
    }
    while (fgets(row, sizeof(row), f)) {
        row[strcspn(row, "\n")] = 0;
        char *v = strchr(row, '=');
        if (!v)
            continue;
        *v++ = 0;
        long n = atol(v);
        if (!strcmp(row, "rate")) s->rate = n;
        if (!strcmp(row, "ms")) s->ms = n;
        if (!strcmp(row, "broken")) s->broken = n;
        if (!strcmp(row, "cut")) s->cut = n;
        if (!strcmp(row, "channels")) s->channels = n;
        if (!strcmp(row, "gain")) s->gain = n;
        if (!strcmp(row, "cover")) snprintf(s->cover, sizeof(s->cover), "%s", v);
        if (!strcmp(row, "lyrics"))
            for (size_t i = 0; v[i] && i < sizeof(s->lyrics) - 1; ++i) s->lyrics[i] = v[i] == '|' ? '\n' : v[i];
        for (int i = 0; i < 8; ++i)
            if (!strcmp(row, names[i])) snprintf(s->text[i], sizeof(s->text[i]), "%s", v);
    }
    fclose(f);
    return s->broken ? -1 : 0;
}

static struct { int used; song s; long long at, end; } open_songs[16];

void wzInitAllFileHandle(void) {}
void WzCloseAllFileHandle(void) {}

static int info(char *path, struct MediaInfo **out, int full)
{
    song s;
    if (load(path, &s))
        return -1;
    struct MediaInfo *m = calloc(1, sizeof(*m));
    m->sampleRate = (int)s.rate;
    m->channels = (int)s.channels;
    m->bit_per_sample = 16;
    const char *unit = getenv("FAKE_DURATION");
    m->duration = (int)(unit && !strcmp(unit, "ms") ? s.ms : s.ms / 1000);
    char **t[] = {&m->title, &m->artist, &m->album, &m->style, &m->album_artist, &m->data, &m->disc, &m->track};
    for (int i = 0; i < 8; ++i)
        *t[i] = s.text[i][0] ? strdup(s.text[i]) : NULL;
    m->replaygain_track_gain = (float)s.gain;
    if (full && s.lyrics[0]) {
        m->lrc = strdup(s.lyrics);
        m->lrc_size = (long)strlen(s.lyrics) + 1;
    }
    *out = m;
    return 1;
}
int GetAudioMediaInfo(char *p, struct MediaInfo **m) { return info(p, m, 1); }
int GetAudioMediaInfoSimple(char *p, struct MediaInfo **m) { return info(p, m, 0); }

int AudioCodecOpen(char *path, char *mode, char *suffix, int target)
{
    (void)mode; (void)suffix; (void)target;
    for (int i = 0; i < 16; ++i)
        if (!open_songs[i].used) {
            if (load(path, &open_songs[i].s))
                return -1;
            open_songs[i].used = 1;
            open_songs[i].at = 0;
            long ms = open_songs[i].s.cut ? open_songs[i].s.cut : open_songs[i].s.ms;
            open_songs[i].end = (long long)ms * open_songs[i].s.rate / 1000;
            return i;
        }
    return -1;
}
int AudioCodecClose(int h) { if (h < 0 || h > 15 || !open_songs[h].used) abort(); open_songs[h].used = 0; return 0; }
int AudioCodecSeek(int h, double p)
{
    if (h < 0 || h > 15 || !open_songs[h].used) abort();
    const char *unit = getenv("FAKE_SEEK");
    if (unit && !strcmp(unit, "none")) return -1;
    double s = unit && !strcmp(unit, "ms") ? p / 1000 : p;
    open_songs[h].at = (long long)(s * open_songs[h].s.rate + 0.5);
    if (open_songs[h].at > open_songs[h].end) open_songs[h].at = open_songs[h].end;
    return 0;
}
int AudioCodecRead(int h, char *buffer, int size)
{
    if (h < 0 || h > 15 || !open_songs[h].used) abort();
    static int hiccup;
    if (++hiccup % 37 == 0) return 0;
    int n = size / 8, *o = (int *)buffer;
    if (open_songs[h].at >= open_songs[h].end) return -1;
    if (n > open_songs[h].end - open_songs[h].at) n = (int)(open_songs[h].end - open_songs[h].at);
    for (int i = 0; i < n; ++i, ++open_songs[h].at) o[i * 2] = o[i * 2 + 1] = (int)open_songs[h].at;
    return n * 8;
}
int AudioCodecGetPicBytesNew(char *path, char **buf, int max)
{
    song s;
    if (load(path, &s) || !s.cover[0]) return 0;
    FILE *f = fopen(s.cover, "rb");
    if (!f) return 0;
    struct stat st;
    fstat(fileno(f), &st);
    if (st.st_size > max) { fclose(f); return 0; }
    *buf = malloc((size_t)st.st_size + 1);
    int n = (int)fread(*buf, 1, (size_t)st.st_size, f);
    fclose(f);
    return n;
}
