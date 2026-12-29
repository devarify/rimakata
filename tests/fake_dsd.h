/* Writes real .dsf and .dff files. bits: for each channel its bytes, the highest bit first. */
#ifndef FAKE_DSD_H
#define FAKE_DSD_H
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void dsd_put(uint8_t **p, uint64_t v, int n, bool high) { for (int i = 0; i < n; ++i) *(*p)++ = (uint8_t)(v >> 8 * (high ? n - 1 - i : i)); }
static void dsd_word(uint8_t **p, const char *four) { memcpy(*p, four, 4); *p += 4; }
static uint8_t dsd_turned(uint8_t b) { uint8_t r = 0; for (int i = 0; i < 8; ++i) r |= (uint8_t)((b >> i & 1) << (7 - i)); return r; }

/* A tag with a title and an artist, as ID3v2.3. */
static size_t dsd_tag(uint8_t *out, const char *title, const char *artist)
{
    uint8_t *p = out + 10;
    const char *names[] = {"TIT2", "TPE1"}, *values[] = {title, artist};
    for (int i = 0; i < 2; ++i) { size_t n = strlen(values[i]); dsd_word(&p, names[i]); dsd_put(&p, n + 1, 4, true); dsd_put(&p, 0, 3, true); memcpy(p, values[i], n); p += n; }
    size_t all = (size_t)(p - out) - 10; p = out; dsd_word(&p, "ID3\3"); dsd_put(&p, 0, 2, true); dsd_put(&p, 0, 2, true); dsd_put(&p, all >> 7 & 127, 1, true); dsd_put(&p, all & 127, 1, true);
    return all + 10;
}

/* n bytes for each channel; low: the lowest bit first, as nearly all have it. */
static bool fake_dsf(const char *path, int rate, int channels, uint8_t *const *bits, size_t n, bool low, const char *title)
{
    size_t blocks = (n + 4095) / 4096, sound = blocks * 4096 * (size_t)channels; uint8_t *all = calloc(1, sound + 600), *p = all, tag[400]; size_t extra = title ? dsd_tag(tag, title, "Senja Utara") : 0;
    dsd_word(&p, "DSD "); dsd_put(&p, 28, 8, false); dsd_put(&p, 92 + sound + extra, 8, false); dsd_put(&p, extra ? 92 + sound : 0, 8, false);
    dsd_word(&p, "fmt "); dsd_put(&p, 52, 8, false); dsd_put(&p, 1, 4, false); dsd_put(&p, 0, 4, false); dsd_put(&p, channels == 1 ? 1 : channels == 2 ? 2 : 7, 4, false); dsd_put(&p, (uint64_t)channels, 4, false);
    dsd_put(&p, (uint64_t)rate, 4, false); dsd_put(&p, low ? 1 : 8, 4, false); dsd_put(&p, n * 8, 8, false); dsd_put(&p, 4096, 4, false); dsd_put(&p, 0, 4, false);
    dsd_word(&p, "data"); dsd_put(&p, 12 + sound, 8, false);
    for (size_t b = 0; b < blocks; ++b) for (int c = 0; c < channels; ++c) for (size_t i = b * 4096; i < (b + 1) * 4096; ++i) *p++ = i >= n ? 0 : low ? dsd_turned(bits[c][i]) : bits[c][i];
    memcpy(p, tag, extra); p += extra;
    FILE *f = fopen(path, "wb"); bool ok = f && fwrite(all, 1, (size_t)(p - all), f) == (size_t)(p - all); if (f) fclose(f); free(all); return ok;
}

/* kind: "DSD " or "DST ". */
static bool fake_dff(const char *path, int rate, int channels, uint8_t *const *bits, size_t n, const char *kind, const char *title)
{
    size_t sound = n * (size_t)channels; uint8_t *all = calloc(1, sound + 800), *p = all, tag[400]; size_t extra = title ? dsd_tag(tag, title, "Senja Utara") : 0;
    dsd_word(&p, "FRM8"); uint8_t *whole = p; p += 8; dsd_word(&p, "DSD "); dsd_word(&p, "FVER"); dsd_put(&p, 4, 8, true); dsd_put(&p, 0x01050000, 4, true);
    dsd_word(&p, "PROP"); uint8_t *prop = p; p += 8; dsd_word(&p, "SND "); dsd_word(&p, "FS  "); dsd_put(&p, 4, 8, true); dsd_put(&p, (uint64_t)rate, 4, true);
    dsd_word(&p, "CHNL"); dsd_put(&p, 2 + 4 * (uint64_t)channels, 8, true); dsd_put(&p, (uint64_t)channels, 2, true);
    static const char *const names[] = {"SLFT", "SRGT", "C   ", "LFE ", "LS  ", "RS  "}; for (int c = 0; c < channels; ++c) dsd_word(&p, names[c % 6]);
    dsd_word(&p, "CMPR"); dsd_put(&p, 5 + 14 + 1, 8, true); dsd_word(&p, kind); *p++ = 14; memcpy(p, "not compressed\0", 15); p += 15; /* an odd length is filled up */
    uint8_t *end = p; p = prop; dsd_put(&p, (uint64_t)(end - prop) - 8, 8, true); p = end;
    dsd_word(&p, kind); dsd_put(&p, sound, 8, true); for (size_t i = 0; i < n; ++i) for (int c = 0; c < channels; ++c) *p++ = bits[c][i];
    if (sound & 1) *p++ = 0;
    if (extra) { dsd_word(&p, "ID3 "); dsd_put(&p, extra, 8, true); memcpy(p, tag, extra); p += extra; if (extra & 1) *p++ = 0; }
    end = p; p = whole; dsd_put(&p, (uint64_t)(end - whole) - 8, 8, true);
    FILE *f = fopen(path, "wb"); bool ok = f && fwrite(all, 1, (size_t)(end - all), f) == (size_t)(end - all); if (f) fclose(f); free(all); return ok;
}

/* A tone as one-bit sound, by a modulator of the second order; loud 0: digital silence as real discs have it. */
static uint8_t *fake_bits(size_t n, int rate, double hz, double loud)
{
    uint8_t *out = calloc(1, n ? n : 1); double a = 0, b = 0;
    for (size_t i = 0; i < n * 8; ++i) {
        double in = loud * sin(2 * M_PI * hz * (double)i / rate), v = b >= 0 ? 1 : -1;
        if (loud == 0) { out[i / 8] = 0x69; i += 7; continue; }
        a += in - v; b += a - v; if (v > 0) out[i / 8] |= (uint8_t)(0x80 >> i % 8);
    }
    return out;
}
#endif
