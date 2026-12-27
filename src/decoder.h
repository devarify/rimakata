#ifndef RK_DECODER_H
#define RK_DECODER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TEXT_MAX 256

typedef struct {
    char title[TEXT_MAX], artist[TEXT_MAX], album[TEXT_MAX], album_artist[TEXT_MAX];
    int disc, track;
    int rate, channels;
    int32_t duration_ms;
    float gain_db, peak;
    char *lyrics; /* only filled when asked for; caller frees */
} track_info;

/* The firmware decoder is used by one caller at a time: every function here takes the same lock. */
bool decoder_init(void);
void decoder_shutdown(void);
bool decoder_info(const char *path, track_info *info, bool with_lyrics);
int decoder_open(const char *path);
void decoder_close(int handle);
/* Stereo 32-bit frames. >0 frames, 0 nothing yet, -1 end or error. */
int decoder_read(int handle, int32_t *frames, int count);
bool decoder_seek(int handle, int32_t position_ms);
/* Embedded cover, NULL when missing or too large; caller frees. */
void *decoder_picture(const char *path, size_t max, size_t *length);

/* The seek unit is not documented, so it is measured once with a real song. */
typedef enum { SEEK_UNKNOWN, SEEK_SECONDS, SEEK_MILLISECONDS, SEEK_NONE } seek_unit;
void decoder_set_seek_unit(seek_unit unit);
seek_unit decoder_seek_unit(void);
seek_unit decoder_measure_seek(const char *path, const track_info *info);

#endif
