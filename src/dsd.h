#ifndef RK_DSD_H
#define RK_DSD_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

/* DSD songs, .dsf and .dff: one bit at a time, but millions of them each second. Rimakata turns them into ordinary sound itself, since
 * what the firmware's decoder would give for them isn't known: 32 bits at 176.4 kHz, or 192 for the rarer kind. */
typedef struct {
    int rate, channels;     /* bits per second of one channel */
    int64_t bits;           /* of one channel */
    int64_t at;             /* where the sound begins in the file */
    int block;              /* bytes of one channel, then of the next */
    bool low_first, packed; /* the lowest bit of a byte comes first; packed as DST, which can't be played */
    int64_t tag;            /* where an ID3 tag begins, or 0 */
} dsd_format;

/* False when it isn't a DSD file, or one that makes no sense. */
bool dsd_look(FILE *f, int64_t size, dsd_format *out);
bool dsd_named(const char *path); /* it says so itself, whatever its name, and whether it can be played or not */
int32_t dsd_ms(const dsd_format *d); /* how long it is */

/* One song at a time. */
typedef struct {
    int rate, channels;
    int32_t duration_ms;
} dsd_sound;
/* narrow: at 44.1 or 48 kHz, with nothing left above what can be heard. DSD is full of noise up there, and whoever turns 176.4 kHz into a
 * lower rate without care, as the system does for Bluetooth, brings it down among the music. */
bool dsd_open(const char *path, bool narrow, dsd_sound *out);
void dsd_close(void);
bool dsd_is_open(void);
/* Stereo 32-bit frames, -1 at the end. A song with more channels is heard by its first two: front left and right. */
int dsd_read(int32_t *frames, int count);
/* The song that comes right after this one, or NULL. Many records run on without a pause where they are cut into songs. Its first bits
 * are looked at for the end of this one, and once this one is over, the last of its bits are kept for the beginning of that. */
void dsd_follow(const char *path);
void dsd_seek(int32_t position_ms);

#endif
