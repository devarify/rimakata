#include "tags.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "dsd.h"
#include "util.h"

#define MAX_TEXT (1 << 20) /* the largest text field worth reading: lyrics */

typedef struct {
    FILE *f;
    int64_t size;
    track_info *info;
    bool want_lyrics, want_picture, known;
    char *lyrics;
    size_t picture_max;
    tags_place picture;
    int64_t raw_at; /* where the bytes given to picture() lie in the file, -1 when they were unpacked */
    const uint8_t *raw;
    bool found, front;
    int64_t sound; /* MP4: bytes of sound */
} job;

enum { ART_HEAD = 128 << 10, ART_UNPACKED = 4 << 20 }; /* enough to find a picture; the most to unpack in memory */

static uint32_t be(const uint8_t *p, int n)
{
    uint32_t v = 0;
    while (n--)
        v = v << 8 | *p++;
    return v;
}

static uint32_t le(const uint8_t *p, int n)
{
    uint32_t v = 0;
    while (n--)
        v = v << 8 | p[n];
    return v;
}

static bool get(job *j, void *out, size_t n)
{
    return fread(out, 1, n, j->f) == n;
}

static bool go(job *j, int64_t at)
{
    return at >= 0 && at <= j->size && fseeko(j->f, (off_t)at, SEEK_SET) == 0;
}

/* The next n bytes with a NUL behind them. */
static uint8_t *take(job *j, size_t n, size_t max)
{
    if (n > max || (int64_t)n > j->size)
        return NULL;
    uint8_t *data = malloc(n + 1);
    if (data && !get(j, data, n)) {
        free(data);
        data = NULL;
    }
    if (data)
        data[n] = 0;
    return data;
}

/* The beginning of a picture, enough to see where its data starts. */
static uint8_t *take_head(job *j, size_t n, size_t *have)
{
    *have = n < ART_HEAD ? n : ART_HEAD;
    j->raw_at = (int64_t)ftello(j->f);
    return j->raw_at + (int64_t)n > j->size ? NULL : (uint8_t *)(j->raw = take(j, *have, ART_HEAD));
}

static int number(const char *s)
{
    int n = atoi(s);
    return n > 0 && n < 10000 ? n : 0;
}

/* "2011", "2011-03-04", "20110304" or "04/03/2011" */
static int year_in(const char *s)
{
    for (size_t n; *s; s += n) {
        n = strspn(s, "0123456789");
        if (n >= 4 && (*s == '1' || *s == '2'))
            return (s[0] - '0') * 1000 + (s[1] - '0') * 100 + (s[2] - '0') * 10 + s[3] - '0';
        n += !n;
    }
    return 0;
}

/* audio: how many bytes of the file are sound. */
static void describe(job *j, const char *codec, int bits, bool lossless, int64_t audio)
{
    track_info *t = j->info;
    snprintf(t->codec, sizeof(t->codec), "%s", codec);
    t->bits = bits > 0 && bits <= 64 ? bits : 0;
    t->lossless = lossless;
    if (audio > 0 && t->duration_ms > 0 && audio * 8 / t->duration_ms < 1000000)
        t->kbit = (int)((audio * 8 + t->duration_ms / 2) / t->duration_ms); /* bits per ms are kilobits per second */
}

enum { TITLE, ARTIST, ALBUM, ALBUM_ARTIST, GENRE, TRACK, DISC, YEAR, LYRICS, FIELDS };

static const char *const genres[] = {
    "Blues", "Classic Rock", "Country", "Dance", "Disco", "Funk", "Grunge", "Hip-Hop", "Jazz", "Metal", "New Age", "Oldies", "Other", "Pop", "R&B", "Rap",
    "Reggae", "Rock", "Techno", "Industrial", "Alternative", "Ska", "Death Metal", "Pranks", "Soundtrack", "Euro-Techno", "Ambient", "Trip-Hop", "Vocal",
    "Jazz+Funk", "Fusion", "Trance", "Classical", "Instrumental", "Acid", "House", "Game", "Sound Clip", "Gospel", "Noise", "Alternative Rock", "Bass",
    "Soul", "Punk", "Space", "Meditative", "Instrumental Pop", "Instrumental Rock", "Ethnic", "Gothic", "Darkwave", "Techno-Industrial", "Electronic",
    "Pop-Folk", "Eurodance", "Dream", "Southern Rock", "Comedy", "Cult", "Gangsta", "Top 40", "Christian Rap", "Pop/Funk", "Jungle", "Native American",
    "Cabaret", "New Wave", "Psychedelic", "Rave", "Showtunes", "Trailer", "Lo-Fi", "Tribal", "Acid Punk", "Acid Jazz", "Polka", "Retro", "Musical",
    "Rock & Roll", "Hard Rock", "Folk", "Folk-Rock", "National Folk", "Swing", "Fast Fusion", "Bebop", "Latin", "Revival", "Celtic", "Bluegrass",
    "Avantgarde", "Gothic Rock", "Progressive Rock", "Psychedelic Rock", "Symphonic Rock", "Slow Rock", "Big Band", "Chorus", "Easy Listening",
    "Acoustic", "Humour", "Speech", "Chanson", "Opera", "Chamber Music", "Sonata", "Symphony", "Booty Bass", "Primus", "Porn Groove", "Satire",
    "Slow Jam", "Club", "Tango", "Samba", "Folklore", "Ballad", "Power Ballad", "Rhythmic Soul", "Freestyle", "Duet", "Punk Rock", "Drum Solo",
    "A Cappella", "Euro-House", "Dance Hall"};

/* Old ID3 tags hold a number: "17", "(17)", "(17)Rock". */
static const char *genre_name(const char *value)
{
    const char *p = value + (*value == '(');
    char *end;
    long n = isdigit((unsigned char)*p) ? strtol(p, &end, 10) : -1;
    if (n < 0 || (*value == '(' ? *end != ')' : *end))
        return value;
    if (*value == '(' && end[1] && end[1] != '(')
        return end + 1;
    return n < (long)ARRAY_LEN(genres) ? genres[n] : "";
}

/* The first value wins, so a second artist or a leftover old tag changes nothing. */
static void field(job *j, int which, const char *value)
{
    track_info *t = j->info;
    char *text = which == TITLE ? t->title : which == ARTIST ? t->artist : which == ALBUM ? t->album : which == ALBUM_ARTIST ? t->album_artist : which == GENRE ? t->genre : NULL;
    j->known = true;
    if (text && !text[0])
        text_clean(text, TEXT_MAX, which == GENRE ? genre_name(value) : value);
    else if (which == TRACK && !t->track)
        t->track = number(value);
    else if (which == DISC && !t->disc)
        t->disc = number(value);
    else if (which == YEAR && !t->year)
        t->year = year_in(value);
    else if (which == LYRICS && j->want_lyrics && value[0] && (!j->lyrics || (!strchr(j->lyrics, '[') && strchr(value, '[')))) {
        free(j->lyrics); /* lyrics with times beat plain ones */
        j->lyrics = text_dup(value);
    }
}

static void picture(job *j, const uint8_t *data, size_t n, bool front)
{
    if (!j->want_picture || !n || n > j->picture_max || (j->found && (j->front || !front)))
        return;
    tags_place place = {.length = n, .at = j->raw_at < 0 ? 0 : j->raw_at + (data - j->raw)};
    if (j->raw_at < 0) {
        if (!(place.data = malloc(n)))
            return;
        memcpy(place.data, data, n);
    }
    free(j->picture.data);
    j->picture = place;
    j->found = true;
    j->front = front;
}

/* ---- text ---- */

static size_t put_char(char *out, uint32_t c)
{
    if (c < 0x80)
        return out[0] = (char)c, 1;
    if (c < 0x800)
        return out[0] = (char)(0xC0 | c >> 6), out[1] = (char)(0x80 | (c & 63)), 2;
    if (c < 0x10000)
        return out[0] = (char)(0xE0 | c >> 12), out[1] = (char)(0x80 | (c >> 6 & 63)), out[2] = (char)(0x80 | (c & 63)), 3;
    return out[0] = (char)(0xF0 | c >> 18), out[1] = (char)(0x80 | (c >> 12 & 63)), out[2] = (char)(0x80 | (c >> 6 & 63)), out[3] = (char)(0x80 | (c & 63)), 4;
}

/* ID3 text up to its terminator: 0 Latin-1, 1 UTF-16 with BOM, 2 UTF-16BE, 3 UTF-8. *used counts the terminator. */
static char *id3_text(const uint8_t *p, size_t n, int kind, size_t *used)
{
    char *out = malloc(n * 3 + 4);
    size_t o = 0, i = 0;
    if (!out)
        return NULL;
    if (kind == 1 || kind == 2) {
        bool big = kind == 2;
        if (n >= 2 && ((p[0] == 0xFF && p[1] == 0xFE) || (p[0] == 0xFE && p[1] == 0xFF)))
            big = p[0] == 0xFE, i = 2;
        for (; i + 1 < n; i += 2) {
            uint32_t c = big ? be(p + i, 2) : le(p + i, 2);
            if (!c) {
                i += 2;
                break;
            }
            if (c >= 0xD800 && c < 0xDC00 && i + 3 < n) {
                uint32_t low = big ? be(p + i + 2, 2) : le(p + i + 2, 2);
                if (low >= 0xDC00 && low < 0xE000)
                    c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00), i += 2;
            }
            o += put_char(out + o, c);
        }
    } else {
        for (; i < n && p[i]; ++i) {
            if (kind == 3)
                out[o++] = (char)p[i];
            else
                o += put_char(out + o, p[i]);
        }
        ++i;
    }
    out[o] = 0;
    if (used)
        *used = i < n ? i : n;
    return out;
}

/* ---- Vorbis comments: FLAC, Ogg, Opus ---- */

/* Only the first `have` of the n bytes are there. */
static void flac_picture(job *j, const uint8_t *p, size_t have, size_t n)
{
    if (have < 32)
        return;
    size_t at = 8, mime = be(p + 4, 4);
    if (mime > have - 32)
        return;
    at += mime;
    size_t words = be(p + at, 4);
    if (words > have - at - 24)
        return;
    at += 4 + words + 16;
    size_t length = be(p + at, 4);
    if (length <= n - at - 4)
        picture(j, p + at + 4, length, be(p, 4) == 3);
}

static uint8_t *base64(const char *s, size_t n, size_t *length)
{
    uint8_t *out = malloc(n / 4 * 3 + 4);
    uint32_t bits = 0;
    int have = 0;
    size_t o = 0;
    for (size_t i = 0; out && i < n; ++i) {
        char c = s[i];
        int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (v < 0)
            continue;
        bits = bits << 6 | (uint32_t)v;
        have += 6;
        if (have >= 8) {
            have -= 8;
            out[o++] = (uint8_t)(bits >> have);
        }
    }
    *length = o;
    return out;
}

static void vorbis_comments(job *j, uint8_t *p, size_t n)
{
    static const struct { const char *name; int which; } names[] = {
        {"title", TITLE}, {"artist", ARTIST}, {"album", ALBUM}, {"albumartist", ALBUM_ARTIST}, {"album artist", ALBUM_ARTIST},
        {"album_artist", ALBUM_ARTIST}, {"tracknumber", TRACK}, {"track", TRACK}, {"discnumber", DISC}, {"disc", DISC}, {"genre", GENRE}, {"date", YEAR}, {"year", YEAR},
        {"lyrics", LYRICS}, {"syncedlyrics", LYRICS}, {"unsyncedlyrics", LYRICS}, {"unsynced lyrics", LYRICS}};
    if (n < 8 || le(p, 4) > n - 8)
        return;
    size_t at = 4 + le(p, 4);
    uint32_t count = le(p + at, 4);
    at += 4;
    while (count-- && at + 4 <= n) {
        size_t length = le(p + at, 4);
        at += 4;
        if (length > n - at)
            break;
        char *row = (char *)p + at;
        at += length;
        uint8_t after = p[at]; /* p[n] exists: take() and the Ogg reader leave room for a NUL */
        p[at] = 0;
        char *value = memchr(row, '=', length);
        if (value) {
            *value++ = 0;
            for (size_t i = 0; i < ARRAY_LEN(names); ++i)
                if (!strcasecmp(row, names[i].name))
                    field(j, names[i].which, value);
            if (j->want_picture && !strcasecmp(row, "metadata_block_picture")) {
                size_t size;
                uint8_t *raw = base64(value, strlen(value), &size);
                j->raw_at = -1;
                if (raw)
                    flac_picture(j, raw, size, size);
                free(raw);
            }
        }
        p[at] = after;
    }
}

static bool flac(job *j)
{
    uint8_t h[4];
    int bits = 0;
    bool last = false;
    for (int i = 0; i < 200 && !last && get(j, h, 4); ++i) {
        size_t n = be(h + 1, 3);
        int64_t next = (int64_t)ftello(j->f) + (int64_t)n;
        int type = h[0] & 127;
        last = h[0] & 128;
        if (type == 0 && n >= 34) {
            uint8_t s[18];
            if (!get(j, s, sizeof(s)))
                break;
            uint32_t rate = be(s + 10, 3) >> 4;
            uint64_t frames = (uint64_t)(s[13] & 15) << 32 | be(s + 14, 4);
            j->info->rate = (int)rate;
            j->info->channels = (s[12] >> 1 & 7) + 1;
            bits = ((s[12] & 1) << 4 | s[13] >> 4) + 1;
            if (rate && frames * 1000 / rate < INT32_MAX)
                j->info->duration_ms = (int32_t)(frames * 1000 / rate);
            j->known = true;
        } else if (type == 4 || (type == 6 && j->want_picture)) {
            size_t have;
            uint8_t *data = type == 4 ? take(j, n, 8 << 20) : take_head(j, n, &have);
            if (data && type == 4)
                vorbis_comments(j, data, n);
            else if (data)
                flac_picture(j, data, have, n);
            free(data);
        }
        if (last)
            describe(j, "FLAC", bits, true, j->size - next);
        if (!go(j, next))
            break;
    }
    return j->known;
}

/* Collects packet by packet from the pages of one Ogg stream. */
static bool ogg(job *j)
{
    enum { LIMIT = 16 << 20 };
    uint8_t *packet = NULL, h[27], lace[255];
    size_t used = 0, room = 0;
    int done = 0;
    uint32_t serial = 0, skip = 0;
    bool opus = false, ok = go(j, 0);
    for (int page = 0; ok && done < 2 && page < 4000; ++page) {
        if (!get(j, h, 27) || memcmp(h, "OggS", 4) || !get(j, lace, h[26]))
            break;
        size_t body = 0;
        for (int i = 0; i < h[26]; ++i)
            body += lace[i];
        if (page && le(h + 14, 4) != serial) { /* another stream mixed in */
            ok = fseeko(j->f, (off_t)body, SEEK_CUR) == 0;
            continue;
        }
        serial = le(h + 14, 4);
        for (int i = 0; ok && i < h[26] && done < 2; ++i) {
            if (used + lace[i] + 1 > room) {
                size_t more = room ? room * 2 : 4096;
                uint8_t *grown = more <= LIMIT ? realloc(packet, more) : NULL;
                if (!grown) {
                    ok = false;
                    break;
                }
                packet = grown;
                room = more;
            }
            if (!(ok = get(j, packet + used, lace[i])))
                break;
            used += lace[i];
            if (lace[i] == 255)
                continue;
            packet[used] = 0;
            if (done == 0 && used >= 30 && !memcmp(packet, "\1vorbis", 7)) {
                j->info->channels = packet[11];
                j->info->rate = (int)le(packet + 12, 4);
            } else if (done == 0 && used >= 19 && !memcmp(packet, "OpusHead", 8)) {
                opus = true;
                j->info->channels = packet[9];
                j->info->rate = 48000;
                skip = le(packet + 10, 2);
            } else if (done == 1 && used > (opus ? 8u : 7u) && !memcmp(packet, opus ? "OpusTags" : "\3vorbis", opus ? 8 : 7))
                vorbis_comments(j, packet + (opus ? 8 : 7), used - (opus ? 8 : 7));
            else
                ok = false;
            j->known |= ok;
            ++done;
            used = 0;
        }
    }
    free(packet);
    int rate = j->info->rate;
    if (rate < 1 || rate > 768000) {
        j->info->rate = 0;
        return j->known;
    }
    /* The last page says how many frames there are. */
    int64_t from = j->size > 65536 ? j->size - 65536 : 0;
    size_t n = (size_t)(j->size - from);
    uint8_t *tail = go(j, from) ? take(j, n, 65536) : NULL;
    for (size_t i = tail && n > 27 ? n - 27 : 0; i > 0; --i)
        if (!memcmp(tail + i, "OggS", 4) && le(tail + i + 14, 4) == serial) {
            uint64_t frames = (uint64_t)le(tail + i + 10, 4) << 32 | le(tail + i + 6, 4);
            if (frames > skip && frames < 1ULL << 40)
                j->info->duration_ms = (int32_t)((frames - skip) * 1000 / (uint64_t)rate % INT32_MAX);
            break;
        }
    free(tail);
    describe(j, opus ? "Opus" : "Vorbis", 0, false, j->size);
    return j->known;
}

/* ---- ID3v2 ---- */

static size_t resync(uint8_t *p, size_t n)
{
    size_t o = 0;
    for (size_t i = 0; i < n; ++i) {
        p[o++] = p[i];
        if (p[i] == 0xFF && i + 1 < n && p[i + 1] == 0)
            ++i;
    }
    return o;
}

/* n bytes are there; `whole` counts those of a picture that were not read. */
static void id3_frame(job *j, const char *id, const uint8_t *p, size_t n, size_t whole)
{
    static const struct { char id[5], old[4]; int which; } names[] = {
        {"TIT2", "TT2", TITLE}, {"TPE1", "TP1", ARTIST}, {"TALB", "TAL", ALBUM}, {"TPE2", "TP2", ALBUM_ARTIST},
        {"TRCK", "TRK", TRACK}, {"TPOS", "TPA", DISC}, {"TCON", "TCO", GENRE}, {"TDRC", "TYE", YEAR}, {"TYER", "", YEAR}, {"TDRL", "", YEAR}};
    if (n < 2)
        return;
    size_t used;
    int kind = p[0];
    for (size_t i = 0; i < ARRAY_LEN(names); ++i)
        if (!strcmp(id, names[i].id) || !strcmp(id, names[i].old)) {
            char *s = id3_text(p + 1, n - 1, kind, NULL);
            if (s)
                field(j, names[i].which, s);
            free(s);
            return;
        }
    if ((!strcmp(id, "USLT") || !strcmp(id, "ULT")) && n > 5) {
        free(id3_text(p + 4, n - 4, kind, &used));
        char *s = 4 + used < n ? id3_text(p + 4 + used, n - 4 - used, kind, NULL) : NULL;
        if (s)
            field(j, LYRICS, s);
        free(s);
    } else if (!strcmp(id, "TXXX") || !strcmp(id, "TXX")) {
        char *name = id3_text(p + 1, n - 1, kind, &used);
        if (name && strcasestr(name, "lyrics") && 1 + used < n) {
            char *s = id3_text(p + 1 + used, n - 1 - used, kind, NULL);
            if (s)
                field(j, LYRICS, s);
            free(s);
        }
        free(name);
    } else if (!strcmp(id, "APIC") || !strcmp(id, "PIC")) {
        size_t at = 4; /* the old form has a fixed three-letter format */
        if (id[0] == 'A') {
            const uint8_t *end = memchr(p + 1, 0, n - 1);
            if (!end)
                return;
            at = (size_t)(end - p) + 1;
        }
        if (at + 2 >= n)
            return;
        int type = p[at++];
        free(id3_text(p + at, n - at, kind, &used));
        if (at + used < n)
            picture(j, p + at + used, whole - at - used, type == 3);
    }
}

static uint32_t safe(const uint8_t *p)
{
    return (uint32_t)(p[0] & 127) << 21 | (uint32_t)(p[1] & 127) << 14 | (uint32_t)(p[2] & 127) << 7 | (p[3] & 127);
}

/* Reads the tag at the current place. Returns the length it takes up, 0 when there is none. */
static int64_t id3(job *j)
{
    uint8_t h[10];
    int64_t start = (int64_t)ftello(j->f);
    if (!get(j, h, 10) || memcmp(h, "ID3", 3) || h[3] < 2 || h[3] > 4 || ((h[6] | h[7] | h[8] | h[9]) & 128))
        return 0;
    int version = h[3], id_size = version == 2 ? 3 : 4;
    int64_t end = start + 10 + safe(h + 6), all = end - start + (version == 4 && (h[5] & 16) ? 10 : 0);
    bool mixed = h[5] & 128;
    if (end > j->size)
        end = j->size;
    if ((h[5] & 64) && version > 2) {
        uint8_t x[4];
        if (!get(j, x, 4) || !go(j, start + 10 + (version == 4 ? safe(x) : be(x, 4) + 4)))
            return all;
    }
    for (int i = 0; i < 500; ++i) {
        uint8_t f[10];
        int head = version == 2 ? 6 : 10;
        int64_t at = (int64_t)ftello(j->f);
        if (at + head > end || !get(j, f, (size_t)head) || !isalnum(f[0]))
            break;
        size_t n = version == 2 ? be(f + 3, 3) : version == 3 ? be(f + 4, 4) : safe(f + 4);
        int64_t next = at + head + (int64_t)n;
        if (next > end)
            break;
        char id[5] = "";
        memcpy(id, f, (size_t)id_size);
        int flags = version == 2 ? 0 : f[9];
        bool closed = version == 4 ? flags & 12 : flags & 192; /* packed or encrypted */
        bool art = !strcmp(id, "APIC") || !strcmp(id, "PIC");
        bool words = !strcmp(id, "USLT") || !strcmp(id, "ULT") || !strncmp(id, "TXX", 3);
        bool wanted = art ? j->want_picture : words ? j->want_lyrics : id[0] == 'T';
        bool packed = mixed || (version == 4 && (flags & 2));
        size_t have = n;
        uint8_t *data = !wanted || closed ? NULL : !art ? take(j, n, MAX_TEXT) : packed ? take(j, n, ART_UNPACKED) : take_head(j, n, &have);
        if (packed)
            j->raw_at = -1;
        if (data) {
            size_t skip = version == 4 && (flags & 1) && n > 4 ? 4 : 0;
            size_t left = have - skip;
            if (packed)
                left = resync(data + skip, left);
            id3_frame(j, id, data + skip, left, packed ? left : n - skip);
        }
        free(data);
        if (!go(j, next))
            break;
    }
    return all;
}

static void id3_old(job *j)
{
    uint8_t t[128];
    static const struct { int at, which; } parts[] = {{3, TITLE}, {33, ARTIST}, {63, ALBUM}};
    if (j->size < 128 || !go(j, j->size - 128) || !get(j, t, 128) || memcmp(t, "TAG", 3))
        return;
    for (int i = 0; i < 3; ++i) {
        char *s = id3_text(t + parts[i].at, 30, 0, NULL);
        if (s && s[0])
            field(j, parts[i].which, s);
        free(s);
    }
    char year[5] = "";
    memcpy(year, t + 93, 4);
    if (year[0])
        field(j, YEAR, year);
    if (t[127] < ARRAY_LEN(genres) && !j->info->genre[0])
        field(j, GENRE, genres[t[127]]);
    if (!t[125] && t[126] && !j->info->track)
        j->info->track = t[126];
}

/* Rate, channels and length from the first MPEG or ADTS frame. */
static void mpeg(job *j, int64_t from)
{
    enum { LOOK = 65536 };
    size_t n = j->size - from < LOOK ? (size_t)(j->size > from ? j->size - from : 0) : LOOK;
    uint8_t *p = n > 200 && go(j, from) ? take(j, n, LOOK) : NULL;
    static const int rates[] = {44100, 48000, 32000}, aac_rates[] = {96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050, 16000, 12000, 11025, 8000, 7350};
    static const short kbits[5][15] = {
        {0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448}, {0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384},
        {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320}, {0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256},
        {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160}};
    for (size_t i = 0; p && i + 200 < n; ++i) {
        if (p[i] != 0xFF || (p[i + 1] & 0xE0) != 0xE0)
            continue;
        if ((p[i + 1] & 0xF6) == 0xF0) { /* ADTS */
            int r = p[i + 2] >> 2 & 15;
            size_t length = (size_t)(p[i + 3] & 3) << 11 | (size_t)p[i + 4] << 3 | p[i + 5] >> 5;
            if (r > 12 || length < 8 || i + length + 1 >= n || p[i + length] != 0xFF || (p[i + length + 1] & 0xF6) != 0xF0)
                continue;
            size_t frames = 0, end = i; /* the average over what was read tells the length */
            while (end + 6 < n && p[end] == 0xFF && (p[end + 1] & 0xF6) == 0xF0) {
                size_t one = (size_t)(p[end + 3] & 3) << 11 | (size_t)p[end + 4] << 3 | p[end + 5] >> 5;
                if (one < 8)
                    break;
                end += one;
                ++frames;
            }
            j->info->rate = aac_rates[r];
            j->info->channels = (p[i + 2] & 1) << 2 | p[i + 3] >> 6;
            j->info->duration_ms = (int32_t)((j->size - from) * (int64_t)frames / (int64_t)(end - i) * 1024 * 1000 / aac_rates[r] % INT32_MAX);
            j->known = true;
            describe(j, "AAC", 0, false, j->size - from);
            break;
        }
        int version = p[i + 1] >> 3 & 3, layer = 4 - (p[i + 1] >> 1 & 3), b = p[i + 2] >> 4, r = p[i + 2] >> 2 & 3;
        if (version == 1 || layer == 4 || b == 0 || b == 15 || r == 3)
            continue;
        bool one = version == 3, mono = p[i + 3] >> 6 == 3;
        int rate = rates[r] >> (one ? 0 : version == 2 ? 1 : 2);
        int kbit = kbits[one ? layer - 1 : layer == 1 ? 3 : 4][b], frame = layer == 1 ? 384 : layer == 3 && !one ? 576 : 1152;
        size_t length = layer == 1 ? (size_t)(12000 * kbit / rate + (p[i + 2] >> 1 & 1)) * 4 : (size_t)(frame / 8 * 1000 * kbit / rate + (p[i + 2] >> 1 & 1));
        /* One lucky byte pair is not a frame: the next one has to be there too. */
        if (i + length + 1 >= n || p[i + length] != 0xFF || (p[i + length + 1] & 0xFE) != (p[i + 1] & 0xFE))
            continue;
        const uint8_t *x = p + i + 4 + (one ? mono ? 17 : 32 : mono ? 9 : 17);
        uint64_t frames = 0;
        if ((!memcmp(x, "Xing", 4) || !memcmp(x, "Info", 4)) && (x[7] & 1))
            frames = be(x + 8, 4);
        else if (!memcmp(p + i + 36, "VBRI", 4))
            frames = be(p + i + 50, 4);
        uint64_t ms = frames ? frames * (uint64_t)frame * 1000 / (uint64_t)rate : (uint64_t)(j->size - from - (int64_t)i) * 8 / (uint64_t)kbit;
        j->info->rate = rate;
        j->info->channels = mono ? 1 : 2;
        j->info->duration_ms = ms < INT32_MAX ? (int32_t)ms : 0;
        j->known = true;
        describe(j, layer == 1 ? "MP1" : layer == 2 ? "MP2" : "MP3", 0, false, j->size - from - (int64_t)i);
        /* "Xing" stands for a changing rate, "Info" for a fixed one, which is then known exactly. */
        j->info->varies = frames && memcmp(x, "Info", 4);
        if (!j->info->varies)
            j->info->kbit = kbit;
        break;
    }
    free(p);
}

/* ---- MP4 ---- */

static void mp4_item(job *j, const uint8_t *id, int64_t end)
{
    static const struct { char id[5]; int which; } names[] = {
        {"\251nam", TITLE}, {"\251ART", ARTIST}, {"\251alb", ALBUM}, {"aART", ALBUM_ARTIST}, {"\251gen", GENRE}, {"\251day", YEAR}, {"\251lyr", LYRICS}};
    uint8_t h[16];
    if (!get(j, h, 16) || memcmp(h + 4, "data", 4) || be(h, 4) < 16)
        return;
    int64_t n = (int64_t)be(h, 4) - 16;
    if ((int64_t)ftello(j->f) + n > end)
        return;
    bool art = !memcmp(id, "covr", 4);
    if (art && !j->want_picture)
        return;
    size_t have;
    uint8_t *data = art ? take_head(j, (size_t)n, &have) : take(j, (size_t)n, MAX_TEXT);
    if (!data)
        return;
    if (art)
        picture(j, data, (size_t)n, true);
    else if (n >= 4 && !memcmp(id, "trkn", 4))
        j->info->track = (int)be(data + 2, 2) % 10000;
    else if (n >= 4 && !memcmp(id, "disk", 4))
        j->info->disc = (int)be(data + 2, 2) % 10000;
    else if (n >= 2 && !memcmp(id, "gnre", 4) && be(data, 2) > 0 && be(data, 2) <= ARRAY_LEN(genres))
        field(j, GENRE, genres[be(data, 2) - 1]);
    for (size_t i = 0; i < ARRAY_LEN(names); ++i)
        if (!memcmp(id, names[i].id, 4))
            field(j, names[i].which, (char *)data);
    free(data);
}

static void mp4(job *j, int64_t at, int64_t end, int depth, bool items)
{
    static const char inside[][5] = {"moov", "udta", "meta", "ilst", "trak", "mdia", "minf", "stbl", "stsd"};
    for (int i = 0; i < 2000 && at + 8 <= end && go(j, at); ++i) {
        uint8_t h[16];
        if (!get(j, h, 8))
            return;
        int64_t n = be(h, 4), head = 8;
        if (n == 1) {
            if (!get(j, h + 8, 8))
                return;
            n = (int64_t)((uint64_t)be(h + 8, 4) << 32 | be(h + 12, 4));
            head = 16;
        } else if (n == 0)
            n = end - at;
        if (n < head || n > end - at)
            return;
        const uint8_t *id = h + 4;
        if (items)
            mp4_item(j, id, at + n);
        else if (!memcmp(id, "mvhd", 4)) {
            uint8_t m[32];
            if (get(j, m, 32)) {
                uint64_t scale = be(m + (m[0] == 1 ? 20 : 12), 4);
                uint64_t length = m[0] == 1 ? (uint64_t)be(m + 24, 4) << 32 | be(m + 28, 4) : be(m + 16, 4);
                if (scale && length < 1ULL << 40 && length * 1000 / scale < INT32_MAX)
                    j->info->duration_ms = (int32_t)(length * 1000 / scale);
                j->known = true;
            }
        } else if (!memcmp(id, "mp4a", 4) || !memcmp(id, "alac", 4)) {
            uint8_t s[64] = {0};
            bool alac = id[0] == 'a';
            if (!j->info->rate && get(j, s, alac && n - head >= 64 ? 64 : 28)) {
                j->info->channels = (int)be(s + 16, 2);
                j->info->rate = (int)be(s + 24, 2);
                snprintf(j->info->codec, sizeof(j->info->codec), "%s", alac ? "ALAC" : "AAC");
                if ((j->info->lossless = alac) && !memcmp(s + 32, "alac", 4)) { /* its own box knows better, above all beyond 65 kHz */
                    uint32_t rate = be(s + 60, 4);
                    j->info->bits = s[45] <= 32 ? s[45] : 0;
                    j->info->channels = s[49] ? s[49] : j->info->channels;
                    j->info->rate = rate && rate <= 768000 ? (int)rate : j->info->rate;
                }
            }
        } else if (!memcmp(id, "mdat", 4)) {
            j->sound += n;
        } else if (depth < 9)
            for (size_t k = 0; k < ARRAY_LEN(inside); ++k)
                if (!memcmp(id, inside[k], 4)) {
                    int64_t skip = 0;
                    if (!strcmp(inside[k], "stsd"))
                        skip = 8;
                    else if (!strcmp(inside[k], "meta")) { /* some writers leave out the version */
                        uint8_t m[8];
                        skip = get(j, m, 8) && memcmp(m + 4, "hdlr", 4) ? 4 : 0;
                    }
                    mp4(j, at + head + skip, at + n, depth + 1, !strcmp(inside[k], "ilst"));
                }
        at += n;
    }
}

/* ---- WAV, AIFF, APE ---- */

static void wav_info(job *j, int64_t at, int64_t end)
{
    static const struct { char id[5]; int which; } names[] = {{"INAM", TITLE}, {"IART", ARTIST}, {"IPRD", ALBUM}, {"ITRK", TRACK}, {"IPRT", TRACK}, {"IGNR", GENRE}, {"ICRD", YEAR}};
    uint8_t h[8];
    for (int i = 0; i < 100 && at + 8 <= end && go(j, at) && get(j, h, 8); ++i) {
        int64_t n = le(h + 4, 4);
        for (size_t k = 0; k < ARRAY_LEN(names) && at + 8 + n <= end; ++k)
            if (!memcmp(h, names[k].id, 4)) {
                uint8_t *data = take(j, (size_t)n, 4096);
                if (data)
                    field(j, names[k].which, (char *)data);
                free(data);
                break;
            }
        at += 8 + n + (n & 1);
    }
}

static bool chunks(job *j, bool wav)
{
    int64_t at = 12, bytes_per_s = 0, data = 0;
    int kind = 1, bits = 0;
    uint8_t h[26];
    for (int i = 0; i < 200 && at + 8 <= j->size && go(j, at) && get(j, h, 8); ++i) {
        int64_t n = wav ? le(h + 4, 4) : be(h + 4, 4);
        if (wav && !memcmp(h, "fmt ", 4) && n >= 16 && get(j, h + 8, 16)) {
            j->info->channels = (int)le(h + 10, 2);
            j->info->rate = (int)(le(h + 12, 4) & INT32_MAX);
            bytes_per_s = le(h + 16, 4);
            kind = (int)le(h + 8, 2);
            bits = (int)le(h + 22, 2);
            j->known = true;
        } else if (wav && !memcmp(h, "data", 4))
            data = n < j->size - at - 8 ? n : j->size - at - 8;
        else if (wav && !memcmp(h, "LIST", 4) && n > 4 && get(j, h + 8, 4) && !memcmp(h + 8, "INFO", 4))
            wav_info(j, at + 12, at + 8 + n < j->size ? at + 8 + n : j->size);
        else if (!wav && !memcmp(h, "COMM", 4) && n >= 18 && get(j, h + 8, 18)) {
            int power = (int)(be(h + 16, 2) & 0x7FFF) - 16383;
            uint32_t rate = power >= 0 && power < 31 ? be(h + 18, 4) >> (31 - power) : 0;
            j->info->channels = (int)be(h + 8, 2);
            j->info->rate = (int)rate;
            bits = (int)be(h + 14, 2);
            if (rate && (uint64_t)be(h + 10, 4) * 1000 / rate < INT32_MAX)
                j->info->duration_ms = (int32_t)((uint64_t)be(h + 10, 4) * 1000 / rate);
            j->known = true;
        } else if (!strncasecmp((char *)h, "id3 ", 4))
            id3(j);
        at += 8 + n + (n & 1);
    }
    if (bytes_per_s > 0 && data * 1000 / bytes_per_s < INT32_MAX)
        j->info->duration_ms = (int32_t)(data * 1000 / bytes_per_s);
    if (j->known) {
        bool pcm = kind == 1 || kind == 3 || kind == 0xFFFE;
        describe(j, !wav ? "AIFF" : kind == 3 ? "WAV float" : "WAV", pcm ? bits : 0, pcm, 0);
        int64_t rate = pcm && bits ? (int64_t)j->info->rate * j->info->channels * bits / 1000 : bytes_per_s / 125;
        j->info->kbit = rate > 0 && rate < 1000000 ? (int)rate : 0;
    }
    return j->known;
}

static void apev2(job *j)
{
    static const struct { const char *name; int which; } names[] = {
        {"title", TITLE}, {"artist", ARTIST}, {"album", ALBUM}, {"album artist", ALBUM_ARTIST}, {"track", TRACK}, {"disc", DISC}, {"genre", GENRE}, {"year", YEAR}, {"lyrics", LYRICS}};
    uint8_t f[32];
    int64_t end = j->size;
    if (end >= 160 && go(j, end - 128) && get(j, f, 3) && !memcmp(f, "TAG", 3))
        end -= 128;
    if (end < 32 || !go(j, end - 32) || !get(j, f, 32) || memcmp(f, "APETAGEX", 8))
        return;
    int64_t at = end - le(f + 12, 4);
    end -= 32;
    for (uint32_t i = 0, count = le(f + 16, 4); i < count && i < 200 && at >= 0 && at + 11 < end && go(j, at); ++i) {
        uint8_t h[8];
        char key[40];
        int k = 0, c = 0;
        if (!get(j, h, 8))
            return;
        while (k < 39 && (c = getc(j->f)) > 0)
            key[k++] = (char)c;
        key[k] = 0;
        int64_t n = le(h, 4), from = at + 9 + k;
        if (c != 0 || n > end - from)
            return;
        bool art = !strcasecmp(key, "cover art (front)");
        size_t have = 0;
        uint8_t *data = !art ? take(j, (size_t)n, MAX_TEXT) : j->want_picture ? take_head(j, (size_t)n, &have) : NULL;
        if (data && art) {
            uint8_t *body = memchr(data, 0, have);
            if (body)
                picture(j, body + 1, (size_t)(n - (body + 1 - data)), true);
        } else if (data)
            for (size_t m = 0; m < ARRAY_LEN(names); ++m)
                if (!strcasecmp(key, names[m].name))
                    field(j, names[m].which, (char *)data);
        free(data);
        at = from + n;
    }
}

/* Monkey's Audio, from version 3.98 on. */
static void monkey(job *j, int64_t from)
{
    uint8_t d[12], h[24];
    if (!go(j, from) || !get(j, d, 12))
        return;
    describe(j, "APE", 0, true, 0);
    if (le(d + 4, 2) < 3980 || !go(j, from + le(d + 8, 4)) || !get(j, h, 24))
        return;
    uint32_t block = le(h + 4, 4), last = le(h + 8, 4), frames = le(h + 12, 4), rate = le(h + 20, 4);
    if (!frames || !rate || rate > 768000 || last > block)
        return;
    uint64_t ms = ((uint64_t)(frames - 1) * block + last) * 1000 / rate;
    j->info->rate = (int)rate;
    j->info->channels = (int)le(h + 18, 2);
    j->info->duration_ms = ms < INT32_MAX ? (int32_t)ms : 0;
    describe(j, "APE", (int)le(h + 16, 2), true, j->size - from);
}

static bool dsd(job *j)
{
    dsd_format d;
    if (!dsd_look(j->f, j->size, &d))
        return false;
    char name[12];
    snprintf(name, sizeof(name), d.packed ? "DST" : "DSD%d", d.rate / (d.rate % 44100 ? 48000 : 44100));
    j->info->rate = d.rate;
    j->info->channels = d.channels;
    j->info->duration_ms = dsd_ms(&d);
    describe(j, name, 1, true, 0);
    j->info->kbit = d.packed ? 0 : (int)(((int64_t)d.rate * d.channels + 500) / 1000);
    j->known = true;
    if (d.tag && go(j, d.tag))
        id3(j);
    return true;
}

static bool look(job *j)
{
    uint8_t h[12] = {0};
    int64_t start = 0;
    for (int i = 0; i < 3 && go(j, start); ++i) { /* a FLAC can carry an ID3 tag in front, or two */
        int64_t n = id3(j);
        if (!n)
            break;
        start += n;
    }
    if (!go(j, start) || !get(j, h, 12))
        return j->known;
    if (!memcmp(h, "fLaC", 4))
        return go(j, start + 4) && flac(j);
    if (!memcmp(h, "OggS", 4))
        return ogg(j);
    if (!memcmp(h + 4, "ftyp", 4)) {
        mp4(j, 0, j->size, 0, false);
        if (j->info->codec[0])
            describe(j, j->info->lossless ? "ALAC" : "AAC", j->info->bits, j->info->lossless, j->sound);
        return j->known;
    }
    if (!memcmp(h, "DSD ", 4) || !memcmp(h, "FRM8", 4))
        return dsd(j);
    if (!memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVE", 4))
        return chunks(j, true);
    if (!memcmp(h, "FORM", 4) && !memcmp(h + 8, "AIF", 3))
        return chunks(j, false);
    apev2(j);
    if (memcmp(h, "MAC ", 4))
        mpeg(j, start);
    else {
        j->known = true;
        monkey(j, start);
    }
    id3_old(j);
    return j->known;
}

static bool open_job(job *j, const char *path)
{
    memset(j->info, 0, sizeof(*j->info));
    if (!(j->f = fopen(path, "rbe")))
        return false;
    bool ok = fseeko(j->f, 0, SEEK_END) == 0 && (j->size = (int64_t)ftello(j->f)) > 0 && look(j);
    fclose(j->f);
    j->info->bytes = j->size > 0 ? j->size : 0;
    if (j->info->rate < 0 || j->info->rate > (j->info->bits == 1 ? 45158400 : 768000))
        j->info->rate = 0;
    return ok;
}

bool tags_read(const char *path, track_info *info)
{
    job j = {.info = info};
    return open_job(&j, path);
}

char *tags_lyrics(const char *path)
{
    track_info info;
    job j = {.info = &info, .want_lyrics = true};
    open_job(&j, path);
    return j.lyrics;
}

bool tags_picture(const char *path, size_t max, tags_place *out)
{
    track_info info;
    job j = {.info = &info, .want_picture = true, .picture_max = max};
    open_job(&j, path);
    *out = j.picture;
    return j.found;
}
