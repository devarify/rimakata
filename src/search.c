#include "search.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "util.h"

#define FIELDS 3 /* title, artist, album */
static struct {
    const library *lib;
    char *text;       /* FIELDS simple names for each song, each one ended by a NUL */
    size_t used, room;
    uint32_t *at;     /* where those of a song begin */
    int *order;       /* by title */
} names;

void search_forget(void)
{
    free(names.text);
    free(names.at);
    free(names.order);
    memset(&names, 0, sizeof(names));
}

/* Lower case without accents, every word after exactly one space: " dont stop me now". */
static void simple(char *out, size_t size, const char *in)
{
    char flat[600];
    size_t used = 0;
    bool gap = true;
    text_plain(flat, sizeof(flat), in);
    for (const char *c = flat; *c && used + 6 < size; ++c) {
        bool letter = (unsigned char)*c >= 0x80 || (*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9');
        if (*c == '\'' || *c == '.')
            continue;
        if (*c == '&') {
            memcpy(out + used, " and", 4);
            used += 4;
        }
        if (letter && gap)
            out[used++] = ' ';
        if (letter)
            out[used++] = *c;
        gap = !letter;
    }
    out[used] = '\0';
    if (!used && *flat) /* a name of only signs, like "???" */
        snprintf(out, size, " %s", flat);
}

static bool keep(const char *name)
{
    size_t n = strlen(name) + 1;
    if (names.used + n > names.room) {
        size_t room = names.room ? names.room * 2 : 1 << 16;
        char *more = realloc(names.text, room);
        if (!more)
            return false;
        names.text = more;
        names.room = room;
    }
    memcpy(names.text + names.used, name, n);
    names.used += n;
    return true;
}

static bool prepare(const library *lib)
{
    if (names.lib == lib)
        return true;
    search_forget();
    names.at = malloc(sizeof(*names.at) * (size_t)(lib->track_count + 1));
    names.order = library_songs_by(lib, SORT_NAME);
    bool ok = names.at && names.order;
    for (int i = 0; ok && i < lib->track_count; ++i) {
        const track *t = &lib->tracks[i];
        char s[600], people[600];
        bool both = *t->album_artist && strcmp(t->album_artist, t->artist);
        snprintf(people, sizeof(people), "%.290s%s%.290s", t->artist, both ? " " : "", both ? t->album_artist : "");
        const char *const fields[FIELDS] = {t->title, people, t->album};
        names.at[i] = (uint32_t)names.used;
        for (int f = 0; ok && f < FIELDS; ++f) {
            simple(s, sizeof(s), fields[f]);
            ok = keep(s);
        }
    }
    if (!ok) {
        search_forget();
        return false;
    }
    names.lib = lib;
    return true;
}

/* Does a word of the name begin like this? The name's own spaces don't count from there on. */
static bool begins(const char *name, const char *word)
{
    for (const char *from = name; (from = strchr(from, ' ')); ++from) {
        const char *n = from + 1, *w = word;
        for (; *w && *n; ++n) {
            if (*n == ' ')
                continue;
            if (*n != *w)
                break;
            ++w;
        }
        if (!*w)
            return true;
    }
    return false;
}

/* The smaller the better, -1 when it doesn't fit. */
static int fits(const char *const fields[FIELDS], char *const *words, int count, const char *whole)
{
    int sum = strncmp(fields[0], whole, strlen(whole)) != 0;
    for (int i = 0; i < count; ++i) {
        int best = -1;
        for (int f = 0; f < FIELDS && best < 0; ++f)
            if (begins(fields[f], words[i]))
                best = f;
        for (int f = 0; f < FIELDS && best < 0; ++f)
            if (strstr(fields[f], words[i]))
                best = FIELDS;
        if (best < 0)
            return -1;
        sum += best * 2;
    }
    return sum;
}

typedef struct {
    int track, place, score;
} hit;

static int compare_hit(const void *a, const void *b)
{
    const hit *x = a, *y = b;
    return x->score != y->score ? x->score - y->score : x->place - y->place;
}

int *search_songs(const library *lib, const char *what, int *count)
{
    char whole[200], cut[200], *words[24], *rest = NULL;
    int n = 0, found = 0;
    *count = 0;
    simple(whole, sizeof(whole), what);
    snprintf(cut, sizeof(cut), "%s", whole);
    for (char *w = strtok_r(cut, " ", &rest); w && n < (int)ARRAY_LEN(words); w = strtok_r(NULL, " ", &rest))
        words[n++] = w;
    if (!lib || !lib->track_count || !n || !prepare(lib))
        return NULL;
    hit *hits = malloc(sizeof(*hits) * (size_t)lib->track_count);
    for (int i = 0; hits && i < lib->track_count; ++i) {
        const char *fields[FIELDS] = {names.text + names.at[names.order[i]]};
        for (int f = 1; f < FIELDS; ++f)
            fields[f] = fields[f - 1] + strlen(fields[f - 1]) + 1;
        int score = fits(fields, words, n, whole);
        if (score >= 0)
            hits[found++] = (hit){names.order[i], i, score};
    }
    int *out = found ? malloc(sizeof(int) * (size_t)found) : NULL;
    if (out) {
        qsort(hits, (size_t)found, sizeof(*hits), compare_hit);
        for (int i = 0; i < found; ++i)
            out[i] = hits[i].track;
        *count = found;
    }
    free(hits);
    return out;
}
