#include "lrc.h"

#include <ctype.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "util.h"

#define MAX_LINES 5000
#define MAX_TEXT 400

static int compare(const void *a, const void *b)
{
    const lrc_line *x = a, *y = b;
    if (x->at_ms != y->at_ms)
        return x->at_ms < y->at_ms ? -1 : 1;
    return x->text < y->text ? -1 : x->text > y->text;
}

/* [mm:ss], [mm:ss.x], [mm:ss.xx], [mm:ss.xxx] and [mm:ss:xx]. Returns the end, or NULL. */
static const char *read_stamp(const char *p, char open, char close, int32_t *ms)
{
    if (*p++ != open)
        return NULL;
    int minutes = 0, seconds = 0, fraction = 0, digits = 0;
    while (isdigit((unsigned char)*p) && digits < 3)
        minutes = minutes * 10 + *p++ - '0', ++digits;
    if (!digits || *p++ != ':')
        return NULL;
    for (digits = 0; isdigit((unsigned char)*p) && digits < 2; ++digits)
        seconds = seconds * 10 + *p++ - '0';
    if (!digits || seconds > 59)
        return NULL;
    if (*p == '.' || *p == ':') {
        ++p;
        int scale = 100;
        for (digits = 0; isdigit((unsigned char)*p) && digits < 3; ++digits, scale /= 10)
            fraction += (*p++ - '0') * scale;
        if (!digits)
            return NULL;
    }
    if (*p != close)
        return NULL;
    *ms = (minutes * 60 + seconds) * 1000 + fraction;
    return p + 1;
}

static char *from_utf16(const unsigned char *in, size_t length, bool little)
{
    char *out = malloc(length / 2 * 3 + 1);
    size_t used = 0;
    for (size_t i = 0; out && i + 1 < length; i += 2) {
        uint32_t c = little ? in[i] | in[i + 1] << 8 : in[i] << 8 | in[i + 1];
        if (c >= 0xD800 && c < 0xDC00 && i + 3 < length) {
            uint32_t d = little ? in[i + 2] | in[i + 3] << 8 : in[i + 2] << 8 | in[i + 3];
            if (d >= 0xDC00 && d < 0xE000) {
                c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00);
                i += 2;
            }
        }
        if (c < 0x80)
            out[used++] = c ? (char)c : ' ';
        else if (c < 0x800) {
            out[used++] = (char)(0xC0 | c >> 6);
            out[used++] = (char)(0x80 | (c & 63));
        } else if (c < 0x10000) {
            out[used++] = (char)(0xE0 | c >> 12);
            out[used++] = (char)(0x80 | (c >> 6 & 63));
            out[used++] = (char)(0x80 | (c & 63));
        } else {
            out[used++] = (char)(0xF0 | c >> 18);
            out[used++] = (char)(0x80 | (c >> 12 & 63));
            out[used++] = (char)(0x80 | (c >> 6 & 63));
            out[used++] = (char)(0x80 | (c & 63));
        }
    }
    if (out)
        out[used] = '\0';
    return out;
}

lrc *lrc_parse(const char *data, size_t length)
{
    if (!data || !length)
        return NULL;
    const unsigned char *raw = (const unsigned char *)data;
    char *text;
    if (length >= 2 && ((raw[0] == 0xFF && raw[1] == 0xFE) || (raw[0] == 0xFE && raw[1] == 0xFF))) {
        text = from_utf16(raw + 2, length - 2, raw[0] == 0xFF);
    } else {
        size_t skip = length >= 3 && !memcmp(raw, "\xEF\xBB\xBF", 3) ? 3 : 0;
        text = malloc(length - skip + 1);
        if (text) {
            memcpy(text, data + skip, length - skip);
            text[length - skip] = '\0';
        }
    }
    lrc *out = calloc(1, sizeof(*out));
    size_t size = text ? strlen(text) : 0;
    /* Cleaning never grows a line, so the copy fits in the same number of bytes. */
    char *memory = malloc(size + 2);
    lrc_line *lines = malloc(sizeof(*lines) * MAX_LINES);
    if (!text || !out || !memory || !lines) {
        free(text);
        free(out);
        free(memory);
        free(lines);
        return NULL;
    }

    size_t used = 0;
    int count = 0;
    long offset = 0;
    for (char *row = text; row && *row && count < MAX_LINES;) {
        char *end = row + strcspn(row, "\r\n");
        char *next = *end ? end + 1 : NULL;
        *end = '\0';
        while (*row == ' ' || *row == '\t')
            ++row;
        if (!strncasecmp(row, "[offset:", 8)) {
            offset = strtol(row + 8, NULL, 10);
            if (offset > 60000 || offset < -60000)
                offset = 0;
        }
        int first = count;
        int32_t at;
        const char *p = row, *after;
        while (count < MAX_LINES && (after = read_stamp(p, '[', ']', &at))) {
            lines[count++].at_ms = at;
            for (p = after; *p == ' ' || *p == '\t'; ++p)
                ;
        }
        if (count > first) {
            /* Drop per-word stamps: <mm:ss.xx>. */
            char words[MAX_TEXT];
            size_t n = 0;
            while (*p && n + 1 < sizeof(words)) {
                if (*p == '<' && (after = read_stamp(p, '<', '>', &at)))
                    p = after;
                else
                    words[n++] = *p++;
            }
            words[n] = '\0';
            char *copy = memory + used;
            text_clean(copy, size + 2 - used, words);
            used += strlen(copy) + 1;
            for (int i = first; i < count; ++i)
                lines[i].text = copy;
        }
        row = next;
    }
    free(text);
    if (!count) {
        free(out);
        free(memory);
        free(lines);
        return NULL;
    }
    /* A positive offset shows the lyrics sooner. */
    for (int i = 0; i < count; ++i) {
        long at = (long)lines[i].at_ms - offset;
        lines[i].at_ms = at < 0 ? 0 : (int32_t)at;
    }
    qsort(lines, (size_t)count, sizeof(*lines), compare);
    lrc_line *fit = realloc(lines, sizeof(*lines) * (size_t)count);
    out->lines = fit ? fit : lines;
    out->count = count;
    out->memory = memory;
    return out;
}

void lrc_free(lrc *lyrics)
{
    if (!lyrics)
        return;
    free(lyrics->lines);
    free(lyrics->memory);
    free(lyrics);
}

int lrc_index(const lrc *lyrics, int32_t position_ms)
{
    int low = 0, high = lyrics ? lyrics->count : 0;
    while (low < high) {
        int mid = (low + high) / 2;
        if (lyrics->lines[mid].at_ms <= position_ms)
            low = mid + 1;
        else
            high = mid;
    }
    return low - 1;
}
