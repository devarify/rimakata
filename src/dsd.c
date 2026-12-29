#include "dsd.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Filters after each other. The first goes from the bits to 352.8 kHz and takes eight bits at a time from a table, so no bit costs a
 * multiplication. The second halves that rate; it keeps all that can be heard and lets the noise far above it fall away, which DSD has
 * by nature. For a narrow sound the second takes only every fourth value, and a third halves the rate once more, cutting off sharply
 * above 20 kHz. None shifts anything in time. */
enum {
    UNIT = 4096,        /* bytes of a channel that are read at a time; a .dsf has them side by side in the file */
    PORTION = 512,      /* values of the first filter that are made at a time */
    FIRST = 12,         /* length of the first filter in bytes, for the slowest DSD; the others are as long in time */
    SECOND = 33,        /* values the second and the third filter take on each side of the middle one */
    THIRD = 91,
    MOST_STEP = 8,      /* DSD512 */
    SILENCE = 0x69,     /* four ones and four zeros: what the makers of DSD use for nothing */
    MOST_CHANNELS = 6
};

static struct {
    FILE *f;
    dsd_format is;
    bool narrow;
    int rate, step, length;  /* of the sound; bytes from one value of the first filter to the next; bytes it looks at */
    int64_t bytes, frames;   /* of the song, for one channel */
    int64_t next;            /* the first frame of the next portion */
    int warm;                /* portions until the filters know what came before */
    bool broken;             /* the file ended early, or the card is gone */
    int64_t unit;            /* the one in read, or -1 */
    uint8_t read[2][UNIT], raw[UNIT * MOST_CHANNELS];
    char after[1024];        /* the song that follows, or empty */
    uint8_t first[2][UNIT], last[2][UNIT]; /* how that one begins, and how the one before this ended */
    float table[FIRST * MOST_STEP][256];
    double second[SECOND + 1], third[THIRD + 1];
    /* What each filter still needs of the portion before, and behind it the new one. */
    uint8_t bits[2][(FIRST + PORTION) * MOST_STEP];
    double half[2][SECOND * 2 + PORTION], quarter[2][THIRD * 2 + PORTION / 4];
    int32_t out[PORTION];
    int have, at;
} *now;

/* The end of the last song, for the one that was to follow it. */
static struct {
    char path[1024];
    int rate;
    uint8_t bits[2][UNIT];
} left_over;

static uint64_t number(const uint8_t *p, int n, bool high)
{
    uint64_t v = 0;
    for (int i = 0; i < n; ++i)
        v = v << 8 | p[high ? i : n - 1 - i];
    return v;
}

static bool read_at(FILE *f, int64_t at, void *out, size_t n)
{
    return fseeko(f, (off_t)at, SEEK_SET) == 0 && fread(out, 1, n, f) == n;
}

/* No more than the file really holds: `have` bytes of sound. */
static void fit(dsd_format *d, int64_t have)
{
    int64_t whole = have / ((int64_t)d->block * d->channels), rest = have % ((int64_t)d->block * d->channels) - (int64_t)d->block * (d->channels - 1);
    int64_t most = (whole * d->block + (rest > 0 ? rest : 0)) * 8;
    if (d->bits > most)
        d->bits = most;
}

static bool look_dsf(FILE *f, int64_t size, const uint8_t *h, dsd_format *d)
{
    uint8_t p[52];
    uint64_t length = number(h + 4, 8, false), tag = number(h + 20, 8, false);
    if (length != 28 || !read_at(f, 28, p, 52) || memcmp(p, "fmt ", 4))
        return false;
    uint64_t shape = number(p + 4, 8, false), bits = number(p + 36, 8, false);
    uint8_t data[12];
    if (shape < 52 || shape > 4096 || number(p + 16, 4, false) || number(p + 44, 4, false) != UNIT || !read_at(f, 28 + (int64_t)shape, data, 12) || memcmp(data, "data", 4))
        return false;
    uint64_t order = number(p + 32, 4, false), sound = number(data + 4, 8, false);
    d->channels = (int)(number(p + 24, 4, false) & INT32_MAX);
    d->rate = (int)(number(p + 28, 4, false) & INT32_MAX);
    if (d->channels < 1 || d->channels > MOST_CHANNELS || d->rate < 1 || (order != 1 && order != 8) || sound < 12)
        return false;
    d->low_first = order == 1;
    d->block = UNIT;
    d->at = 28 + (int64_t)shape + 12;
    d->bits = bits < INT64_MAX ? (int64_t)bits : INT64_MAX;
    d->tag = tag >= 28 && tag < (uint64_t)size ? (int64_t)tag : 0;
    int64_t have = size - d->at;
    fit(d, sound - 12 < (uint64_t)have ? (int64_t)sound - 12 : have);
    return true;
}

static bool look_dff(FILE *f, int64_t size, dsd_format *d)
{
    uint8_t h[12], v[4];
    int64_t at = 16, sound = 0;
    d->block = 1;
    for (int i = 0; i < 200 && at + 12 <= size && read_at(f, at, h, 12); ++i) {
        uint64_t n = number(h + 4, 8, true);
        int64_t left = size - at - 12, inside = at + 12;
        if (!memcmp(h, "PROP", 4) && n >= 4 && left >= 4) { /* holds others: go in */
            at += 16;
            continue;
        }
        if (!memcmp(h, "FS  ", 4) && n >= 4 && read_at(f, inside, v, 4))
            d->rate = (int)(number(v, 4, true) & INT32_MAX);
        else if (!memcmp(h, "CHNL", 4) && n >= 2 && read_at(f, inside, v, 2))
            d->channels = (int)number(v, 2, true);
        else if (!memcmp(h, "CMPR", 4) && n >= 4 && read_at(f, inside, v, 4))
            d->packed |= memcmp(v, "DSD ", 4) != 0;
        else if (!memcmp(h, "ID3 ", 4) && !d->tag)
            d->tag = inside;
        else if (!memcmp(h, "DST ", 4))
            d->packed = true;
        else if (!memcmp(h, "DSD ", 4) && !d->at) {
            d->at = inside;
            sound = n < (uint64_t)left ? (int64_t)n : left;
        }
        if (n >= (uint64_t)left)
            break;
        at = inside + (int64_t)(n + (n & 1));
    }
    if (d->channels < 1 || d->channels > MOST_CHANNELS || d->rate < 1 || (!d->at && !d->packed))
        return false;
    if (!d->packed) {
        d->bits = INT64_MAX;
        fit(d, sound);
    }
    return true;
}

int32_t dsd_ms(const dsd_format *d)
{
    int64_t ms = d->rate > 0 ? d->bits / d->rate * 1000 + d->bits % d->rate * 1000 / d->rate : 0;
    return ms < INT32_MAX ? (int32_t)ms : INT32_MAX;
}

bool dsd_look(FILE *f, int64_t size, dsd_format *out)
{
    uint8_t h[28];
    memset(out, 0, sizeof(*out));
    if (!read_at(f, 0, h, sizeof(h)))
        return false;
    if (!memcmp(h, "DSD ", 4))
        return look_dsf(f, size, h, out);
    return !memcmp(h, "FRM8", 4) && !memcmp(h + 12, "DSD ", 4) && look_dff(f, size, out);
}

bool dsd_named(const char *path)
{
    uint8_t h[16];
    FILE *f = fopen(path, "rbe");
    bool is = f && read_at(f, 0, h, sizeof(h)) && (!memcmp(h, "DSD ", 4) || (!memcmp(h, "FRM8", 4) && !memcmp(h + 12, "DSD ", 4)));
    if (f)
        fclose(f);
    return is;
}

/* A Kaiser window: how the ends of a filter are faded, for about 130 dB between what stays and what goes. */
static double window(double x)
{
    static const double shape = 13.4;
    double from[2] = {shape * sqrt(x < 1 && x > -1 ? 1 - x * x : 0), shape}, sums[2] = {1, 1};
    for (int i = 0; i < 2; ++i) {
        double part = 1;
        for (int k = 1; k < 60; ++k) {
            part *= from[i] / 2 / k * (from[i] / 2 / k);
            sums[i] += part;
        }
    }
    return sums[0] / sums[1];
}

static double wave(double x)
{
    return x == 0 ? 1 : sin(M_PI * x) / (M_PI * x);
}

/* The middle and one side of a filter that lets half through at `corner`, a part of the rate. */
static void make_side(double *h, int side, double corner)
{
    double all = 0;
    for (int i = 0; i <= side; ++i) {
        h[i] = wave(2 * corner * i) * window(i / (side + 0.5));
        all += h[i] * (i ? 2 : 1);
    }
    for (int i = 0; i <= side; ++i)
        h[i] /= all;
}

static void make_filters(void)
{
    static double h[FIRST * MOST_STEP * 8];
    int n = now->length * 8;
    double all = 0;
    for (int i = 0; i < n; ++i) {
        double x = i - (n - 1) / 2.0;
        all += h[i] = wave(2 * 0.056 / now->step * x) * window(x * 2 / n); /* 158 kHz */
    }
    for (int i = 0; i < now->length; ++i)
        for (int byte = 0; byte < 256; ++byte) {
            double v = 0;
            for (int b = 0; b < 8; ++b)
                v += byte >> (7 - b) & 1 ? h[i * 8 + b] : -h[i * 8 + b];
            now->table[i][byte] = (float)(v / all);
        }
    make_side(now->second, SECOND, now->narrow ? 0.125 : 0.1335); /* 44 and 47 kHz */
    make_side(now->third, THIRD, 0.25); /* 22 kHz */
}

static uint8_t turned(uint8_t b)
{
    b = (uint8_t)(b >> 4 | b << 4);
    b = (uint8_t)((b & 0xCC) >> 2 | (b & 0x33) << 2);
    return (uint8_t)((b & 0xAA) >> 1 | (b & 0x55) << 1);
}

static bool take(FILE *f, const dsd_format *is, int64_t unit, uint8_t out[2][UNIT])
{
    int channels = is->channels, sides = channels > 1 ? 2 : 1;
    int64_t left = is->bits / 8 - unit * UNIT, n = left < UNIT ? left : UNIT;
    bool blocks = is->block == UNIT;
    /* The last block may be cut off in the file, so no more is asked for than what counts. */
    size_t want = (size_t)(blocks ? (sides - 1) * UNIT + n : n * channels);
    if (!read_at(f, is->at + unit * UNIT * channels, now->raw, want))
        return false;
    for (int c = 0; c < sides; ++c)
        for (int i = 0; i < n; ++i) {
            uint8_t b = now->raw[blocks ? c * UNIT + i : i * channels + c];
            out[c][i] = is->low_first ? turned(b) : b;
        }
    return true;
}

static bool load(int64_t unit)
{
    if (now->unit == unit)
        return true;
    now->unit = -1;
    if (!take(now->f, &now->is, unit, now->read))
        return false;
    now->unit = unit;
    return true;
}

/* n bytes of each side from `from` on. Before and behind the song there are its neighbours, as far as a filter can see, or silence. */
static bool fetch(int64_t from, int n, uint8_t *left, uint8_t *right)
{
    const uint8_t *other = now->read[now->is.channels > 1];
    for (int part; n > 0; n -= part, from += part, left += part, right += part) {
        part = n;
        if (from < 0 || from >= now->bytes) {
            uint8_t (*beside)[UNIT] = from < 0 ? now->last : now->first;
            int64_t in = from < 0 ? from + UNIT : from - now->bytes; /* where in there */
            int room = in < 0 ? (int)(-in < part ? -in : part) : in < UNIT ? (int)(UNIT - in) : part;
            if (part > room)
                part = room;
            if (in >= 0 && in < UNIT) {
                memcpy(left, beside[0] + in, (size_t)part);
                memcpy(right, beside[1] + in, (size_t)part);
            } else {
                memset(left, SILENCE, (size_t)part);
                memset(right, SILENCE, (size_t)part);
            }
            continue;
        }
        int in = (int)(from % UNIT);
        if (!load(from / UNIT))
            return false;
        if (part > UNIT - in)
            part = UNIT - in;
        if (part > now->bytes - from)
            part = (int)(now->bytes - from);
        memcpy(left, now->read[0] + in, (size_t)part);
        memcpy(right, other + in, (size_t)part);
    }
    return true;
}

static int32_t whole(double v)
{
    v *= 2147483648.0;
    return v >= INT32_MAX ? INT32_MAX : v <= INT32_MIN ? INT32_MIN : (int32_t)lrint(v);
}

/* The next frames, in out. */
static bool portion(void)
{
    int step = now->step, kept = now->length - step, count = now->narrow ? PORTION / 8 : PORTION / 2;
    /* The newest byte that the first new value looks at lies half its length ahead of the frame, and so on. */
    int64_t ahead = now->narrow ? now->next * 8 + THIRD * 4 + SECOND : now->next * 2 + SECOND;
    for (int c = 0; c < 2; ++c)
        memmove(now->bits[c], now->bits[c] + PORTION * step, (size_t)kept);
    if (!fetch((ahead - 1) * step + now->length / 2, PORTION * step, now->bits[0] + kept, now->bits[1] + kept))
        return false;
    for (int c = 0; c < 2; ++c) {
        double *half = now->half[c], *quarter = now->quarter[c];
        memmove(half, half + PORTION, SECOND * 2 * sizeof(*half));
        for (int i = 0; i < PORTION; ++i) {
            const uint8_t *p = now->bits[c] + i * step;
            float v = 0;
            for (int k = 0; k < now->length; ++k)
                v += now->table[k][p[k]];
            half[SECOND * 2 + i] = v;
        }
        if (now->narrow)
            memmove(quarter, quarter + PORTION / 4, THIRD * 2 * sizeof(*quarter));
        for (int i = 0; i < (now->narrow ? PORTION / 4 : PORTION / 2); ++i) {
            const double *m = half + SECOND + i * (now->narrow ? 4 : 2);
            double v = now->second[0] * m[0];
            for (int k = 1; k <= SECOND; ++k)
                v += now->second[k] * (m[-k] + m[k]);
            if (now->narrow)
                quarter[THIRD * 2 + i] = v;
            else
                now->out[i * 2 + c] = whole(v);
        }
        for (int i = 0; now->narrow && i < PORTION / 8; ++i) {
            const double *m = quarter + THIRD + i * 2;
            double v = now->third[0] * m[0];
            for (int k = 1; k <= THIRD; k += 2) /* the others are 0, since it lets half through at half its new rate */
                v += now->third[k] * (m[-k] + m[k]);
            now->out[i * 2 + c] = whole(v);
        }
    }
    int64_t left = now->frames - now->next;
    now->next += count;
    now->have = left < count ? (int)left : count;
    now->at = 0;
    return true;
}

void dsd_close(void)
{
    if (now && now->after[0] && !now->broken && now->next >= now->frames && now->at == now->have && fetch(now->bytes - UNIT, UNIT, left_over.bits[0], left_over.bits[1])) {
        snprintf(left_over.path, sizeof(left_over.path), "%s", now->after);
        left_over.rate = now->is.rate;
    }
    if (now)
        fclose(now->f);
    free(now);
    now = NULL;
}

bool dsd_is_open(void)
{
    return now;
}

bool dsd_open(const char *path, bool narrow, dsd_sound *out)
{
    dsd_close();
    memset(out, 0, sizeof(*out));
    bool joined = left_over.path[0] && !strcmp(left_over.path, path);
    left_over.path[0] = '\0';
    FILE *f = fopen(path, "rbe");
    if (!f)
        return false;
    dsd_format is = {0};
    int64_t size = fseeko(f, 0, SEEK_END) == 0 ? (int64_t)ftello(f) : 0;
    bool good = size > 0 && dsd_look(f, size, &is) && !is.packed;
    int base = good && is.rate % 44100 ? 48000 : 44100, times = good && is.rate % base == 0 ? is.rate / base : 0;
    int64_t frames = 0;
    if (times == 64 || times == 128 || times == 256 || times == MOST_STEP * 64)
        frames = is.bits / (narrow ? times : times / 4);
    if (frames < 1 || !(now = calloc(1, sizeof(*now)))) {
        fclose(f);
        return false;
    }
    now->f = f;
    now->is = is;
    now->narrow = narrow;
    now->rate = narrow ? base : base * 4;
    now->step = times / 64;
    now->length = FIRST * now->step;
    now->bytes = is.bits / 8;
    now->frames = frames;
    now->unit = -1;
    memset(now->first, SILENCE, sizeof(now->first));
    memset(now->last, SILENCE, sizeof(now->last));
    if (joined && left_over.rate == is.rate)
        memcpy(now->last, left_over.bits, sizeof(now->last));
    make_filters();
    dsd_seek(0);
    out->rate = now->rate;
    out->channels = is.channels;
    out->duration_ms = dsd_ms(&is);
    return true;
}

void dsd_seek(int32_t position_ms)
{
    if (!now)
        return;
    int64_t frame = position_ms > 0 ? (int64_t)position_ms * now->rate / 1000 : 0;
    if (frame > now->frames)
        frame = now->frames;
    /* Two portions more than cover what the filters look back at, so it sounds as if it had been played up to here. */
    now->warm = 2;
    now->next = frame - now->warm * (now->narrow ? PORTION / 8 : PORTION / 2);
    now->have = now->at = 0;
    now->broken = false;
}

int dsd_read(int32_t *frames, int count)
{
    int done = 0;
    while (now && done < count) {
        if (now->at == now->have) {
            if (now->broken || (!now->warm && now->next >= now->frames))
                break;
            do
                now->broken = !portion();
            while (!now->broken && now->warm-- > 0);
            now->warm = 0;
            if (now->broken || now->have <= 0) {
                now->have = now->at = 0;
                break;
            }
        }
        int n = now->have - now->at < count - done ? now->have - now->at : count - done;
        memcpy(frames + done * 2, now->out + now->at * 2, (size_t)n * 8);
        now->at += n;
        done += n;
    }
    return done ? done : -1;
}

void dsd_follow(const char *path)
{
    if (!now)
        return;
    now->after[0] = '\0';
    memset(now->first, SILENCE, sizeof(now->first));
    FILE *f = path && strlen(path) < sizeof(now->after) ? fopen(path, "rbe") : NULL;
    if (!f)
        return;
    dsd_format is;
    int64_t size = fseeko(f, 0, SEEK_END) == 0 ? (int64_t)ftello(f) : 0;
    if (size > 0 && dsd_look(f, size, &is) && !is.packed && is.rate == now->is.rate && is.bits >= 8) {
        if (take(f, &is, 0, now->first)) {
            if (is.channels == 1)
                memcpy(now->first[1], now->first[0], UNIT);
            snprintf(now->after, sizeof(now->after), "%s", path);
        } else
            memset(now->first, SILENCE, sizeof(now->first));
    }
    fclose(f);
}
