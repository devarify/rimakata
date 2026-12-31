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

static void forget_names(void)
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
    forget_names();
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
        forget_names();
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

/* ---- close enough ---- */

/* What a mistake costs. The less likely ones cost a little more: of two names with as many, the likelier one comes first. */
#define MISTAKE 16
#define BESIDE 1 /* a key of the row above or below; the one to the left or right costs nothing more, for keys are narrow and tall */
#define SWAPPED 1
#define GAP 2 /* a letter too many, or one that is missing */
#define OTHER 3
#define LONGEST 70 /* letters of a word; no more can be typed */

static int least(int a, int b)
{
    return a < b ? a : b;
}

/* Where the middle of a key is, or -1 for what has none. */
static int key_at(char c, int *row)
{
    static const char *const rows[] = {"qwertyuiop", "asdfghjkl", " zxcvbnm"}; /* where the space is, there is the key for capitals */
    for (*row = 0; *row < (int)ARRAY_LEN(rows); ++*row) {
        const char *at = c > ' ' ? strchr(rows[*row], c) : NULL;
        if (at)
            return *row ? 17 + 35 * (int)(at - rows[*row]) : 16 + 31 * (int)(at - rows[*row]);
    }
    return -1;
}

/* What it costs to have met one key instead of the other. */
static int slip_of(char hit, char meant)
{
    int row, other, x = key_at(hit, &row), y = key_at(meant, &other), far = abs(x - y);
    if (x < 0 || y < 0 || abs(row - other) > 1 || far > (row == other ? 36 : 26))
        return OTHER;
    return row == other ? 0 : BESIDE;
}

static signed char slips[26][26]; /* the same, ready to be looked up */

static int slip(char hit, char meant)
{
    return hit < 'a' || hit > 'z' || meant < 'a' || meant > 'z' ? OTHER : slips[hit - 'a'][meant - 'a'];
}

/* How far the word is from the beginning of a name, whose own spaces don't count. -1: more than the limit. */
static int strays(const char *name, const char *word, int length, int limit)
{
    enum { NEVER = 1000 };
    char t[LONGEST + 3];
    int n = 0, most = limit / MISTAKE, best = NEVER, rows[3][LONGEST + 4];
    int *before = rows[0], *last = rows[1], *now = rows[2]; /* what it costs to get from so many letters of the word to so many of the name */
    for (; *name && n < length + most; ++name)
        if (*name != ' ')
            t[n++] = *name;
    for (int j = 0; j <= n + 1; ++j)
        last[j] = j <= most ? j * (MISTAKE + GAP) : NEVER;
    for (int i = 1; i <= length; ++i) {
        int from = i - most < 1 ? 1 : i - most, to = least(n, i + most); /* further apart are too many mistakes already */
        best = now[from - 1] = from == 1 && i <= most ? i * (MISTAKE + GAP) : NEVER;
        for (int j = from; j <= to; ++j) {
            int c = last[j - 1] + (word[i - 1] == t[j - 1] ? 0 : MISTAKE + slip(word[i - 1], t[j - 1]));
            c = least(c, least(last[j], now[j - 1]) + MISTAKE + GAP);
            if (i > 1 && j > 1 && word[i - 1] == t[j - 2] && word[i - 2] == t[j - 1] && word[i - 1] != t[j - 1])
                c = least(c, before[j - 2] + MISTAKE + SWAPPED);
            now[j] = c;
            best = least(best, c);
        }
        if (to < from || best > limit + (i < length ? GAP - SWAPPED : 0)) /* of two letters that changed places, the first alone looks worse */
            return -1;
        now[to + 1] = NEVER;
        int *free_row = before;
        before = last;
        last = now;
        now = free_row;
    }
    return best; /* the rest of the name isn't typed yet */
}

/* How much may be wrong with a word. In a short one nearly everything would fit; another number is another thing; and what the
 * keys don't have can't be a slip on them. */
static int limit_of(const char *word)
{
    size_t n = strlen(word), letters = 0;
    for (const char *c = word; *c; ++c) {
        if ((unsigned char)*c >= 0x80)
            return 0;
        letters += *c >= 'a' && *c <= 'z';
    }
    return !letters || n < 3 || n > LONGEST ? 0 : n == 3 ? MISTAKE + BESIDE : (MISTAKE + OTHER) * (n < 8 ? 1 : 2);
}

/* ---- what fits ---- */

#define EACH 1000000 /* of a score, for a mistake: fewer of them always win */

/* How well a word fits, the smaller the better, and with which of the names. -1: with none. */
static int fit(const char *const fields[FIELDS], const char *word, int limit, int *by)
{
    int best = -1, length = (int)strlen(word);
    for (*by = 0; *by < FIELDS; ++*by)
        if (begins(fields[*by], word))
            return *by * 2;
    for (*by = 0; *by < FIELDS; ++*by)
        if (strstr(fields[*by], word))
            return FIELDS * 2;
    for (int f = 0; limit && f < FIELDS; ++f)
        for (const char *from = fields[f]; (from = strchr(from, ' ')); ++from) {
            int off = strays(from + 1, word, length, limit), c = off / MISTAKE * EACH + off % MISTAKE * 1000 + f * 2;
            if (off >= 0 && (best < 0 || c < best)) {
                best = c;
                *by = f;
            }
        }
    return best;
}

typedef struct {
    char *list[24], cut[200], whole[200];
    int limits[24], count;
} typed_words;

/* The smaller the better, -1 when it doesn't fit. by: the first of the names that a word was found in. */
static int fits(const char *const fields[FIELDS], const typed_words *w, bool closely, int *by)
{
    int sum = strncmp(fields[0], w->whole, strlen(w->whole)) != 0;
    *by = FIELDS;
    for (int i = 0; i < w->count; ++i) {
        int f, score = fit(fields, w->list[i], closely ? 0 : w->limits[i], &f);
        if (score < 0)
            return -1;
        sum += score;
        *by = least(*by, f);
    }
    return sum;
}

static const char *name_of(const track *t, const typed_words *w, bool closely, int by)
{
    char artist[600];
    const char *const alone[FIELDS] = {artist, "", ""};
    int unused;
    if (by != 1)
        return by ? t->album : t->title;
    simple(artist, sizeof(artist), t->artist);
    for (int i = 0; i < w->count; ++i)
        if (fit(alone, w->list[i], closely ? 0 : w->limits[i], &unused) >= 0)
            return t->artist;
    return t->album_artist;
}

typedef struct {
    int track, place, score, by;
} hit;

typedef struct { /* a search, as far as it has come */
    typed_words words;
    const library *lib;
    bool closely; /* only what has the words as they were typed */
    hit *hits;    /* NULL: there is none */
    int at, found;
    bool ready;   /* it was at every song, and the best come first */
} looking;

static int compare_hit(const void *a, const void *b)
{
    const hit *x = a, *y = b;
    return x->score != y->score ? x->score - y->score : x->place - y->place;
}

/* False when there is nothing to look for, or nothing to look in. */
static bool begin(looking *l, const library *lib, const char *what, bool closely)
{
    typed_words *w = &l->words;
    char *rest = NULL;
    memset(l, 0, sizeof(*l));
    simple(w->whole, sizeof(w->whole), what);
    snprintf(w->cut, sizeof(w->cut), "%s", w->whole);
    for (char *s = strtok_r(w->cut, " ", &rest); s && w->count < (int)ARRAY_LEN(w->list); s = strtok_r(NULL, " ", &rest)) {
        w->limits[w->count] = limit_of(s);
        w->list[w->count++] = s;
    }
    if (!lib || !lib->track_count || !w->count || !prepare(lib))
        return false;
    for (int i = 0; !closely && i < 26 * 26; ++i)
        slips[i / 26][i % 26] = (signed char)slip_of((char)('a' + i / 26), (char)('a' + i % 26));
    l->lib = lib;
    l->closely = closely;
    l->hits = malloc(sizeof(*l->hits) * (size_t)lib->track_count);
    return l->hits;
}

/* Looks at one song after the other until then, at one at least; 0: at all of them. True when that was the last one. */
static bool go_on(looking *l, uint64_t until)
{
    while (l->at < l->lib->track_count) {
        int track = names.order[l->at], by;
        const char *fields[FIELDS] = {names.text + names.at[track]};
        for (int f = 1; f < FIELDS; ++f)
            fields[f] = fields[f - 1] + strlen(fields[f - 1]) + 1;
        int score = fits(fields, &l->words, l->closely, &by);
        if (score >= 0)
            l->hits[l->found++] = (hit){track, l->at, score, by};
        ++l->at;
        if (until && now_ms() >= until)
            break;
    }
    if (l->at < l->lib->track_count)
        return false;
    if (!l->ready) {
        int fewest = -1, kept = 0;
        for (int i = 0; i < l->found; ++i)
            fewest = fewest < 0 ? l->hits[i].score / EACH : least(fewest, l->hits[i].score / EACH);
        for (int i = 0; i < l->found; ++i) /* whoever is found with one mistake wasn't meant with two */
            if (l->hits[i].score / EACH == fewest)
                l->hits[kept++] = l->hits[i];
        l->found = kept;
        qsort(l->hits, (size_t)kept, sizeof(*l->hits), compare_hit);
        l->ready = true;
    }
    return true;
}

/* What was found, for the caller to free. NULL: nothing. */
static int *list_of(const looking *l, int *count, const char **by)
{
    int *out = l->hits && l->ready && l->found ? malloc(sizeof(int) * (size_t)l->found) : NULL;
    for (int i = 0; out && i < l->found; ++i)
        out[i] = l->hits[i].track;
    *count = out ? l->found : 0;
    if (by)
        *by = out ? name_of(&l->lib->tracks[out[0]], &l->words, l->closely, l->hits[0].by) : NULL;
    return out;
}

int *search_exactly(const library *lib, const char *what, int *count, const char **by)
{
    looking l;
    if (begin(&l, lib, what, true))
        go_on(&l, 0);
    int *out = list_of(&l, count, by);
    free(l.hits);
    return out;
}

/* What comes close to the words that were typed last. It stays when it is complete: the list that opens wants the same. */
static looking loose;
int search_step_ms = 8;

/* True when it is complete. */
static bool look_closer(const library *lib, const char *what, uint64_t until)
{
    char whole[sizeof(loose.words.whole)];
    simple(whole, sizeof(whole), what);
    if (!loose.hits || loose.lib != lib || names.lib != lib || strcmp(loose.words.whole, whole)) {
        free(loose.hits);
        if (!begin(&loose, lib, what, false))
            return true;
    }
    return go_on(&loose, until);
}

bool search_closer(const library *lib, const char *what, int *count, const char **by)
{
    bool complete = look_closer(lib, what, now_ms() + (uint64_t)search_step_ms);
    free(list_of(&loose, count, by));
    return complete;
}

int *search_songs(const library *lib, const char *what, int *count, const char **by)
{
    int *out = search_exactly(lib, what, count, by);
    if (out)
        return out;
    look_closer(lib, what, 0);
    return list_of(&loose, count, by);
}

void search_forget(void)
{
    forget_names();
    free(loose.hits);
    memset(&loose, 0, sizeof(loose));
}
