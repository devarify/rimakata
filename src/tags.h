#ifndef RK_TAGS_H
#define RK_TAGS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TEXT_MAX 256

typedef struct {
    char title[TEXT_MAX], artist[TEXT_MAX], album[TEXT_MAX], album_artist[TEXT_MAX], genre[TEXT_MAX];
    int disc, track;
    int year; /* 0 when unknown */
    int rate, channels; /* 0 when unknown */
    int32_t duration_ms;
    /* For those who want to know what they hear. */
    char codec[12]; /* "" when unknown */
    int bits;       /* 0 for lossy formats, which have no fixed depth */
    int kbit;       /* average */
    bool lossless, varies; /* varies: an MP3 with a changing bit rate */
    int64_t bytes;
} track_info;

/* Reads song files directly, so the firmware decoder is left to the player alone.
 * FLAC, MP3/AAC (ID3), M4A, Ogg, Opus, WAV, AIFF, APE and DSD. False when nothing was recognised. */
bool tags_read(const char *path, track_info *info);
/* Lyrics stored inside the song; caller frees. */
char *tags_lyrics(const char *path);
/* Where the cover inside the song lies, without loading it: length bytes at `at`. When it had to be unpacked first,
 * data holds it instead (caller frees). False when it is missing or larger than max. */
typedef struct {
    int64_t at;
    size_t length;
    uint8_t *data;
} tags_place;
bool tags_picture(const char *path, size_t max, tags_place *out);

#endif
