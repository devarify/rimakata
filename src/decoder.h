#ifndef RK_DECODER_H
#define RK_DECODER_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    int rate, channels;
    int32_t duration_ms;
    float gain_db, peak;
    bool remade; /* from DSD: the rate is what Rimakata chose, and `narrow` counts */
} decoder_info;

/* The firmware decoder, used the way the SDK example does: one song at a time, started fresh and shut down
 * for each song, because it carries state from one song into the next. Only the player thread may use it. */
bool decoder_load(void);
void decoder_unload(void);
/* Opens a song and makes sure sound really comes out of it. narrow: its sound is turned into a lower rate on its way, see dsd_open. */
bool decoder_open(const char *path, bool narrow, decoder_info *info);
void decoder_close(void);
/* Stereo 32-bit frames. >0 frames, 0 nothing yet, -1 end or error. */
int decoder_read(int32_t *frames, int count);
void decoder_follow(const char *path); /* the song after this one, see dsd_follow; others need no such help */
void decoder_seek(int32_t position_ms);

#endif
