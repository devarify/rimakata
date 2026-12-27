#include "eq.h"

#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>

typedef struct {
    double preamp;
    int count;
    struct { double b0, b1, b2, a1, a2, z[2][2]; } stages[EQ_BANDS];
} filter;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static eq_curve wanted; /* under the lock; the rest belongs to the thread that plays */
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

static void adopt(void)
{
    pthread_mutex_lock(&lock);
    eq_curve c = wanted;
    changed = false;
    pthread_mutex_unlock(&lock);
    build(&now, &c);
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

void eq_rate(unsigned int hz)
{
    rate = hz;
    adopt();
}

void eq_reset(void)
{
    for (int i = 0; i < now.count; ++i)
        memset(now.stages[i].z, 0, sizeof(now.stages[i].z));
}

static void run(filter *f, int32_t *frames, unsigned int count)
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
            frames[i * 2 + (unsigned int)c] = v >= INT32_MAX ? INT32_MAX : v <= INT32_MIN ? INT32_MIN : (int32_t)v;
        }
    /* In silence the memory of a filter shrinks to numbers so small that they are slow to work with. */
    for (int k = 0; k < f->count; ++k)
        for (int c = 0; c < 2; ++c)
            for (int n = 0; n < 2; ++n)
                if (fabs(f->stages[k].z[c][n]) < 1e-9)
                    f->stages[k].z[c][n] = 0;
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
