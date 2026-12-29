#include "eq.h"

#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>

typedef struct {
    double preamp;
    int count;
    struct { double b0, b1, b2, a1, a2, z[2][2]; } stages[EQ_BANDS];
    struct {
        bool on;
        double low, low_kept, high, high_before, high_kept, gain;
        double lows[2], highs[2], last[2]; /* what was played, for each side */
    } cross;
} filter;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static eq_curve wanted; /* under the lock, as the next; the rest belongs to the thread that plays */
static int wanted_cross;
static atomic_bool changed;
static filter now = {.preamp = 1};
static unsigned int rate;

/* Drawn for Rimakata, after what the names promise. The Disc keeps its own curves inside its player. In half dB, at
 * 32, 64, 125, 250, 500, 1000, 2000, 4000, 8000 and 16000 Hz. */
static const signed char shapes[8][10] = {
    {6, 5, 2, 3, -2, -2, 0, 2, 5, 6},      /* Jazz */
    {8, 6, 4, 1, -2, -1, 2, 5, 7, 7},      /* Rock */
    {9, 10, 7, 2, -3, -2, 2, 3, 4, 5},     /* R&B */
    {10, 9, 5, 3, -2, -1, 2, 0, 3, 4},     /* Hip-Hop */
    {-2, 0, 3, 5, 6, 5, 2, 0, -1, -2},     /* Pop */
    {9, 9, 4, 0, 0, -3, -2, 2, 5, 6},      /* Dance */
    {5, 4, 2, 1, -1, -1, 0, 2, 4, 5},      /* Classical */
    {-4, 1, 5, 5, 3, 1, 0, -3, -6, -10}};  /* Retro */

static void build(filter *f, const eq_curve *c)
{
    memset(f, 0, sizeof(*f));
    f->preamp = pow(10, c->preamp / 20);
    for (int i = 0; i < c->count && i < EQ_BANDS; ++i) {
        double hz = c->bands[i].hz, g = c->bands[i].gain, q = c->bands[i].q;
        if (g == 0 || hz <= 0 || q <= 0 || hz >= rate * 0.49)
            continue;
        /* A peak filter as in the well-known "Audio EQ Cookbook" by Robert Bristow-Johnson. */
        double a = pow(10, g / 40), w = 2 * M_PI * hz / rate, alpha = sin(w) / (2 * q), a0 = 1 + alpha / a;
        int k = f->count++;
        f->stages[k].b0 = (1 + alpha * a) / a0;
        f->stages[k].b1 = f->stages[k].a1 = -2 * cos(w) / a0;
        f->stages[k].b2 = (1 - alpha * a) / a0;
        f->stages[k].a2 = (1 - alpha / a) / a0;
    }
}

/* The low tones of the other side come softer by so many dB, and only those below about 700 Hz: higher ones a head keeps
 * away. The shape is the one Boris Mikhaylov found for his "bs2b"; what both sides share stays as it was. */
static void build_cross(filter *f, int strength)
{
    static const struct { double hz, level; } kinds[CROSS_COUNT] = {[CROSS_LIGHT] = {650, 9.5}, [CROSS_MEDIUM] = {700, 6}, [CROSS_STRONG] = {700, 4.5}};
    if (strength <= CROSS_OFF || strength >= CROSS_COUNT)
        return;
    double level = kinds[strength].level, hz = kinds[strength].hz;
    double other = -level * 5 / 6 - 3, own = level / 6 - 3; /* dB of the low tones on either side */
    double through = pow(10, other / 20), taken = 1 - pow(10, own / 20);
    double x = exp(-2 * M_PI * hz / rate);
    f->cross.on = true;
    f->cross.low = through * (1 - x);
    f->cross.low_kept = x;
    x = exp(-2 * M_PI * hz * pow(2, (other - 20 * log10(taken)) / 12) / rate);
    f->cross.high = 1 - taken * (1 - x);
    f->cross.high_before = -x;
    f->cross.high_kept = x;
    f->cross.gain = 0.89 / (1 - taken + through); /* 1 dB less: loud records come out a little higher than they went in */
}

static void adopt(void)
{
    pthread_mutex_lock(&lock);
    eq_curve c = wanted;
    int strength = wanted_cross;
    changed = false;
    pthread_mutex_unlock(&lock);
    filter old = now;
    build(&now, &c);
    build_cross(&now, strength);
    bool same = now.count == old.count; /* only the crossfeed is another: the curve goes on where it was */
    for (int i = 0; same && i < now.count; ++i)
        same = now.stages[i].b0 == old.stages[i].b0 && now.stages[i].b1 == old.stages[i].b1 && now.stages[i].b2 == old.stages[i].b2 && now.stages[i].a2 == old.stages[i].a2;
    for (int i = 0; same && i < now.count; ++i)
        memcpy(now.stages[i].z, old.stages[i].z, sizeof(now.stages[i].z));
}

bool eq_preset(int preset, eq_curve *out)
{
    memset(out, 0, sizeof(*out));
    if (preset < 1 || preset > 10)
        return false;
    if (preset > 8) { /* only takes something away: the sharp s */
        out->count = preset - 8;
        out->bands[0].hz = preset == 9 ? 6500 : 5500;
        out->bands[0].gain = -4;
        out->bands[0].q = 1.8;
        out->bands[1].hz = 8500;
        out->bands[1].gain = preset == 9 ? 0 : -6;
        out->bands[1].q = 1.6;
        return true;
    }
    double most = 0;
    out->count = EQ_BANDS;
    for (int i = 0; i < EQ_BANDS; ++i) {
        out->bands[i].hz = 31.25 * (1 << i);
        out->bands[i].gain = shapes[preset - 1][i] / 2.0;
        out->bands[i].q = 1.41;
        most = fmax(most, out->bands[i].gain);
    }
    out->preamp = -most - 1.5; /* neighbours add up a little; so nothing is ever cut off */
    return true;
}

void eq_set(const eq_curve *c)
{
    pthread_mutex_lock(&lock);
    memset(&wanted, 0, sizeof(wanted));
    if (c)
        wanted = *c;
    changed = true;
    pthread_mutex_unlock(&lock);
}

void eq_cross(int strength)
{
    pthread_mutex_lock(&lock);
    wanted_cross = strength;
    changed = true;
    pthread_mutex_unlock(&lock);
}

void eq_rate(unsigned int hz)
{
    rate = hz;
    adopt();
}

void eq_reset(void)
{
    for (int i = 0; i < now.count; ++i)
        memset(now.stages[i].z, 0, sizeof(now.stages[i].z));
    for (int c = 0; c < 2; ++c)
        now.cross.lows[c] = now.cross.highs[c] = now.cross.last[c] = 0;
}

static int32_t whole(double v)
{
    return v >= INT32_MAX ? INT32_MAX : v <= INT32_MIN ? INT32_MIN : (int32_t)v;
}

/* In silence the memory of a filter shrinks to numbers so small that they are slow to work with. */
static void settle(double *v)
{
    if (fabs(*v) < 1e-9)
        *v = 0;
}

static void run_curve(filter *f, int32_t *frames, unsigned int count)
{
    if (!f->count && f->preamp == 1)
        return;
    for (int c = 0; c < 2; ++c)
        for (unsigned int i = 0; i < count; ++i) {
            double v = frames[i * 2 + (unsigned int)c] * f->preamp;
            for (int k = 0; k < f->count; ++k) {
                double in = v, *z = f->stages[k].z[c];
                v = f->stages[k].b0 * in + z[0];
                z[0] = f->stages[k].b1 * in - f->stages[k].a1 * v + z[1];
                z[1] = f->stages[k].b2 * in - f->stages[k].a2 * v;
            }
            frames[i * 2 + (unsigned int)c] = whole(v);
        }
    for (int k = 0; k < f->count; ++k)
        for (int c = 0; c < 2; ++c)
            for (int n = 0; n < 2; ++n)
                settle(&f->stages[k].z[c][n]);
}

static void run_cross(filter *f, int32_t *frames, unsigned int count)
{
    if (!f->cross.on)
        return;
    double *low = f->cross.lows, *high = f->cross.highs, *last = f->cross.last;
    for (unsigned int i = 0; i < count; ++i) {
        for (unsigned int c = 0; c < 2; ++c) {
            double in = frames[i * 2 + c];
            low[c] = f->cross.low * in + f->cross.low_kept * low[c];
            high[c] = f->cross.high * in + f->cross.high_before * last[c] + f->cross.high_kept * high[c];
            last[c] = in;
        }
        frames[i * 2] = whole((high[0] + low[1]) * f->cross.gain);
        frames[i * 2 + 1] = whole((high[1] + low[0]) * f->cross.gain);
    }
    for (int c = 0; c < 2; ++c)
        settle(&low[c]), settle(&high[c]);
}

static void run(filter *f, int32_t *frames, unsigned int count)
{
    run_curve(f, frames, count);
    run_cross(f, frames, count);
}

void eq_run(int32_t *frames, unsigned int count)
{
    enum { FADE = 1024 };
    static int32_t before[FADE * 2];
    if (changed && rate && count) { /* another curve while the music plays: fade over, or it would click */
        unsigned int n = count < FADE ? count : FADE;
        filter old = now;
        adopt();
        memcpy(before, frames, n * 2 * sizeof(*frames));
        run(&old, before, n);
        run(&now, frames, n);
        for (unsigned int i = 0; i < n * 2; ++i)
            frames[i] = (int32_t)(before[i] + ((double)frames[i] - before[i]) * (i / 2 + 1) / n);
        frames += n * 2;
        count -= n;
    }
    run(&now, frames, count);
}
