/* Writes a pretend song: a real FLAC header with real tags, then the text the pretend decoder reads.
 * fields: "FAKE\nms=200000\ntitle=Satu\n...". '|' in lyrics starts a new line. */
#ifndef FAKE_SONG_H
#define FAKE_SONG_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "util.h"
static long fake_number(const char *fields, const char *name, long other)
{
    const char *p = strstr(fields, name);
    return p && p[-1] == '\n' ? atol(p + strlen(name)) : other;
}
static bool fake_song(const char *path, const char *fields)
{
    static const char *const tags[] = {"title", "artist", "album", "album_artist", "disc", "track", "genre", "date", "lyrics"};
    uint8_t out[9000], *p = out;
    uint64_t rate = (uint64_t)fake_number(fields, "rate=", 48000), channels = (uint64_t)fake_number(fields, "channels=", 2);
    uint64_t frames = (uint64_t)fake_number(fields, "ms=", 0) * rate / 1000, v = rate << 44 | (channels - 1) << 41 | 15ULL << 36 | frames;
    memcpy(p, "fLaC\0\0\0\x22", 8); p += 8; memset(p, 0, 34);
    for (int i = 0; i < 8; ++i) p[10 + i] = (uint8_t)(v >> (56 - 8 * i));
    p += 34;
    uint8_t *head = p, *count = p + 8; p += 12; memset(head, 0, 12); head[0] = 0x84;
    for (size_t i = 0; i < sizeof(tags) / sizeof(*tags); ++i) {
        const char *row = fields; size_t k = strlen(tags[i]);
        while ((row = strchr(row, '\n')) && *++row)
            if (!strncmp(row, tags[i], k) && row[k] == '=') {
                size_t n = strcspn(row, "\n");
                p[0] = (uint8_t)n; p[1] = (uint8_t)(n >> 8); p[2] = p[3] = 0; memcpy(p + 4, row, n);
                for (size_t c = 4; c < n + 4; ++c) if (p[c] == '|') p[c] = '\n';
                p += 4 + n; ++*count;
            }
    }
    size_t body = (size_t)(p - head - 4); head[2] = (uint8_t)(body >> 8); head[3] = (uint8_t)body;
    size_t n = strlen(fields); memcpy(p, fields, n);
    return write_file(path, out, (size_t)(p - out) + n);
}
#endif
