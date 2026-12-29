#ifndef RK_EQ_H
#define RK_EQ_H

#include <stdbool.h>
#include <stdint.h>

/* The equalizer. The Disc's own one is a program too, not a part of the sound chip, so it doesn't reach other apps. */
#define EQ_BANDS 10
typedef struct {
    double preamp; /* dB */
    int count;
    struct { double hz, gain, q; } bands[EQ_BANDS]; /* peaks */
} eq_curve;

/* Rimakata's own curve for one of the ten presets the Disc comes with. */
bool eq_preset(int preset, eq_curve *out);
/* For headphones: a little of the low tones of each side is also heard on the other, as from loudspeakers. */
enum { CROSS_OFF, CROSS_LIGHT, CROSS_MEDIUM, CROSS_STRONG, CROSS_COUNT };
void eq_cross(int strength);
/* NULL or a flat curve: the sound passes untouched. Any time, from any thread; the others belong to the one that plays. */
void eq_set(const eq_curve *curve);
void eq_rate(unsigned int hz);
/* Forgets what was played: after a jump. */
void eq_reset(void);
void eq_run(int32_t *frames, unsigned int count);

#endif
