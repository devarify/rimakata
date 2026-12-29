#include "library.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "tags.h"
#include "util.h"

#define MAX_TRACKS 20000
#define MAX_DEPTH 8
#define MAX_LISTS 200
#define INDEX_HEADER "rimakata-index 4\n" /* up to 1.6.0 a row ends before the date the song came, and those versions leave out what is behind their end */
#define ONE_VISIT 3600 /* seconds: songs of an album came together when no more than this lies between one and the next */

static const char *const audio_ext[] = {"flac", "mp3", "wav", "m4a", "aac", "ogg", "opus", "ape", "wma", "aif", "aiff", "dsf", "dff"};

bool library_is_audio(const char *name)
{
    if (name[0] == '.')
        return false;
    for (size_t i = 0; i < ARRAY_LEN(audio_ext); ++i)
        if (has_ext(name, audio_ext[i]))
            return true;
    return false;
}

static void track_clear(track *t)
{
    free(t->path);
    free(t->title);
    free(t->artist);
    free(t->album);
    free(t->album_artist);
    free(t->genre);
}

void library_free(library *lib)
{
    if (!lib)
        return;
    for (int i = 0; i < lib->track_count; ++i)
        track_clear(&lib->tracks[i]);
    for (int i = 0; i < lib->list_count; ++i)
        free(lib->lists[i]);
    free(lib->lists);
    free(lib->tracks);
    free(lib->albums);
    free(lib);
}

/* ---- names ---- */

static const char *without_the(const char *s)
{
    return !strncasecmp(s, "the ", 4) && s[4] ? s + 4 : s;
}

/* 0 letters, 1 other scripts, 2 digits and signs */
static int name_class(const char *s)
{
    unsigned char c = (unsigned char)*s;
    return isalpha(c) ? 0 : c >= 0x80 ? 1 : 2;
}

int library_compare_names(const char *a, const char *b)
{
    a = without_the(a);
    b = without_the(b);
    if (!*a || !*b)
        return !*a - !*b;
    int c = name_class(a) - name_class(b);
    return c ? c : strcasecmp(a, b);
}

void library_letter(const char *name, char out[8])
{
    name = without_the(name);
    int kind = name_class(name);
    size_t n = 0;
    if (kind == 0)
        out[n++] = (char)toupper((unsigned char)*name);
    else if (kind == 2)
        out[n++] = '#';
    else
        do
            out[n] = name[n];
        while (++n < 5 && (name[n] & 0xC0) == 0x80);
    out[n] = '\0';
}

int library_find(const library *lib, const char *path)
{
    for (int i = 0; lib && path && i < lib->track_count; ++i)
        if (!strcmp(lib->tracks[i].path, path))
            return i;
    return -1;
}

/* Songs belong together when the album name matches and the album artist (or folder) does too. */
static int compare_album(const track *a, const track *b)
{
    int c = strcasecmp(a->album, b->album);
    if (c)
        return c;
    if (a->album_artist[0] && b->album_artist[0])
        return strcasecmp(a->album_artist, b->album_artist);
    size_t x = (size_t)(path_name(a->path) - a->path), y = (size_t)(path_name(b->path) - b->path);
    c = strncmp(a->path, b->path, x < y ? x : y);
    return c ? c : x < y ? -1 : x > y;
}

static int compare_track(const void *pa, const void *pb)
{
    const track *a = pa, *b = pb;
    int c = compare_album(a, b);
    if (!c)
        c = a->disc - b->disc;
    if (!c)
        c = a->track - b->track;
    return c ? c : strcmp(a->path, b->path);
}

static library *finish(track *tracks, int count, char **lists, int list_count)
{
    library *lib = calloc(1, sizeof(*lib));
    album *albums = malloc(sizeof(*albums) * (size_t)(count ? count : 1));
    if (!lib || !albums) {
        for (int i = 0; i < count; ++i)
            track_clear(&tracks[i]);
        for (int i = 0; i < list_count; ++i)
            free(lists[i]);
        free(lists);
        free(tracks);
        free(albums);
        free(lib);
        return NULL;
    }
    if (count)
        qsort(tracks, (size_t)count, sizeof(*tracks), compare_track);
    int groups = 0;
    for (int i = 0; i < count; ++i) {
        if (i == 0 || compare_album(&tracks[i - 1], &tracks[i]))
            albums[groups++] = (album){.first = i, .count = 0};
        albums[groups - 1].count++;
        tracks[i].group = groups - 1;
    }
    lib->tracks = tracks;
    lib->track_count = count;
    lib->albums = albums;
    lib->album_count = groups;
    lib->lists = lists;
    lib->list_count = list_count;
    return lib;
}

/* ---- artists and genres ---- */

typedef struct {
    char *name;
    int track;
} entry;

static int compare_entry(const void *pa, const void *pb)
{
    const entry *a = pa, *b = pb;
    int c = library_compare_names(a->name, b->name);
    if (!c)
        c = strcasecmp(a->name, b->name);
    return c ? c : a->track - b->track;
}

/* The next name in a tag, or NULL. "/" and "&" stay: "Pop/Rock", "Simon & Garfunkel". */
static char *next_name(char **rest)
{
    char *s = *rest;
    if (!s)
        return NULL;
    char *end = strchr(s, ';');
    *rest = end ? end + 1 : NULL;
    if (end)
        *end = '\0';
    while (*s == ' ')
        ++s;
    for (size_t n = strlen(s); n && s[n - 1] == ' ';)
        s[--n] = '\0';
    return s;
}

groups library_groups(const library *lib, group_kind kind)
{
    groups g = {0};
    int count = 0, room = lib ? lib->track_count + 64 : 0;
    entry *all = malloc(sizeof(*all) * (size_t)(room ? room : 1));
    for (int i = 0; lib && all && i < lib->track_count; ++i) {
        char names[TEXT_MAX], *rest = names, *name;
        const track *t = &lib->tracks[i];
        snprintf(names, sizeof(names), "%s", kind == BY_GENRE ? t->genre : *t->artist ? t->artist : t->album_artist);
        static const char *const guests[] = {" feat. ", " feat ", " ft. ", " (feat", " featuring "};
        for (size_t k = 0; kind == BY_ARTIST && k < ARRAY_LEN(guests); ++k) {
            char *guest = strcasestr(names, guests[k]);
            if (guest && guest != names)
                *guest = '\0';
        }
        for (int parts = 0; parts < 6 && (name = next_name(&rest));) {
            if (!*name && (parts || rest))
                continue;
            if (count == room) {
                entry *more = realloc(all, sizeof(*all) * (size_t)(room *= 2));
                if (!more)
                    break;
                all = more;
            }
            if ((all[count].name = text_dup(name)))
                all[count++].track = i;
            ++parts;
        }
    }
    if (count)
        qsort(all, (size_t)count, sizeof(*all), compare_entry);
    g.list = calloc((size_t)(count ? count : 1), sizeof(*g.list));
    for (int i = 0; g.list && i < count;) {
        int end = i;
        while (end < count && !strcasecmp(all[end].name, all[i].name))
            ++end;
        group *one = &g.list[g.count];
        one->tracks = malloc(sizeof(int) * (size_t)(end - i));
        if (!one->tracks)
            break;
        for (int k = i; k < end; ++k)
            if (!one->count || one->tracks[one->count - 1] != all[k].track)
                one->tracks[one->count++] = all[k].track;
        one->name = all[i].name;
        all[i].name = NULL;
        ++g.count;
        i = end;
    }
    for (int i = 0; all && i < count; ++i)
        free(all[i].name);
    free(all);
    return g;
}

void groups_free(groups *g)
{
    for (int i = 0; i < g->count; ++i) {
        free(g->list[i].name);
        free(g->list[i].tracks);
    }
    free(g->list);
    *g = (groups){0};
}

static const library *title_context;
static int compare_title(const void *pa, const void *pb)
{
    int a = *(const int *)pa, b = *(const int *)pb;
    int c = library_compare_names(title_context->tracks[a].title, title_context->tracks[b].title);
    return c ? c : a - b;
}

int *library_by_title(const library *lib)
{
    int *out = malloc(sizeof(int) * (size_t)(lib->track_count ? lib->track_count : 1));
    for (int i = 0; out && i < lib->track_count; ++i)
        out[i] = i;
    title_context = lib; /* only the UI asks */
    if (out)
        qsort(out, (size_t)lib->track_count, sizeof(int), compare_title);
    return out;
}

typedef struct {
    int64_t came, album_came;
    int track;
} arrival;

static int compare_arrival(const void *pa, const void *pb)
{
    const arrival *a = pa, *b = pb;
    return a->came != b->came ? (a->came < b->came) - (a->came > b->came) : a->track - b->track;
}

static int compare_visit(const void *pa, const void *pb)
{
    const arrival *a = pa, *b = pb;
    return a->album_came != b->album_came ? (a->album_came < b->album_came) - (a->album_came > b->album_came) : a->track - b->track;
}

int *library_newest(const library *lib, int most, int *count)
{
    *count = 0;
    int n = lib ? lib->track_count : 0;
    arrival *all = malloc(sizeof(*all) * (size_t)(n + 1));
    int *out = malloc(sizeof(int) * (size_t)(n + 1));
    for (int i = 0; all && i < n; ++i)
        all[i] = (arrival){.came = lib->tracks[i].added, .track = i};
    for (int i = 0; all && i < (n ? lib->album_count : 0); ++i) {
        arrival *one = all + lib->albums[i].first;
        qsort(one, (size_t)lib->albums[i].count, sizeof(*one), compare_arrival);
        for (int k = 0; k < lib->albums[i].count; ++k)
            one[k].album_came = k && one[k - 1].came - ONE_VISIT <= one[k].came ? one[k - 1].album_came : one[k].came;
    }
    if (all && out && n) {
        qsort(all, (size_t)n, sizeof(*all), compare_visit);
        while (*count < n && *count < most) {
            out[*count] = all[*count].track;
            ++*count;
        }
    }
    free(all);
    return out;
}

/* ---- scan ---- */

typedef struct {
    track *tracks;
    char **lists;
    int list_count;
    int count, room;
    const library *known;
    int *by_path; /* known tracks sorted by path */
    int met;      /* how many of them are still there */
    atomic_int *found;
    atomic_bool *stop;
} scan;

static const library *sort_context;
static int compare_known(const void *a, const void *b)
{
    return strcmp(sort_context->tracks[*(const int *)a].path, sort_context->tracks[*(const int *)b].path);
}

static const track *known_track(const scan *s, const char *path)
{
    int low = 0, high = s->by_path ? s->known->track_count : 0;
    while (low < high) {
        int mid = (low + high) / 2;
        const track *t = &s->known->tracks[s->by_path[mid]];
        int c = strcmp(path, t->path);
        if (!c)
            return t;
        if (c < 0)
            high = mid;
        else
            low = mid + 1;
    }
    return NULL;
}

static bool add(scan *s, const track *t)
{
    if (s->count == s->room) {
        int room = s->room ? s->room * 2 : 256;
        track *more = realloc(s->tracks, sizeof(*more) * (size_t)room);
        if (!more)
            return false;
        s->tracks = more;
        s->room = room;
    }
    if (!t->path || !t->title || !t->artist || !t->album || !t->album_artist || !t->genre)
        return false;
    s->tracks[s->count++] = *t;
    if (s->found)
        *s->found = s->count;
    return true;
}

/* The same file in another folder, or NULL. A copy next to it is another song. A card doesn't care about capitals: with others
 * the old path still leads to this file. */
static const track *moved_track(const scan *s, const char *path, const track *t)
{
    for (int i = 0; s->known && i < s->known->track_count; ++i) {
        const track *k = &s->known->tracks[i];
        if (k->size == t->size && k->mtime == t->mtime && !strcasecmp(path_name(k->path), path_name(path)) &&
            (!strcasecmp(k->path, path) || !file_exists(k->path)))
            return k;
    }
    return NULL;
}

static void add_file(scan *s, const char *path, const struct stat *st)
{
    track t = {.path = text_dup(path), .size = st->st_size, .mtime = st->st_mtime};
    const track *old = known_track(s, path), *was = old ? old : moved_track(s, path, &t);
    t.added = was && was->added ? was->added : st->st_ctime > 0 ? st->st_ctime : st->st_mtime; /* on a card this is when it was written there */
    t.group = !was; /* new here; finish() writes the album over it */
    s->met += was != NULL;
    if (old && old->size == t.size && old->mtime == t.mtime) {
        t.title = text_dup(old->title);
        t.artist = text_dup(old->artist);
        t.album = text_dup(old->album);
        t.album_artist = text_dup(old->album_artist);
        t.genre = text_dup(old->genre);
        t.disc = old->disc;
        t.track = old->track;
        t.duration_ms = old->duration_ms;
    } else {
        /* A file without tags is listed by its own and its folder's name. */
        track_info info;
        tags_read(path, &info);
        char stem[1024], dir[1024], name[TEXT_MAX];
        path_stem(stem, sizeof(stem), path);
        path_dir(dir, sizeof(dir), path);
        text_clean(name, sizeof(name), path_name(stem));
        t.title = text_dup(info.title[0] ? info.title : name);
        t.artist = text_dup(info.artist);
        text_clean(name, sizeof(name), path_name(dir));
        t.album = text_dup(info.album[0] ? info.album : name);
        t.album_artist = text_dup(info.album_artist);
        t.genre = text_dup(info.genre);
        t.disc = info.disc;
        t.track = info.track;
        t.duration_ms = info.duration_ms;
    }
    if (!add(s, &t))
        track_clear(&t);
}

static void add_list(scan *s, const char *path)
{
    char **more = s->list_count < MAX_LISTS ? realloc(s->lists, sizeof(char *) * (size_t)(s->list_count + 1)) : NULL;
    if (!more)
        return;
    s->lists = more;
    if ((s->lists[s->list_count] = text_dup(path)))
        ++s->list_count;
}

static void walk(scan *s, const char *dir, int depth)
{
    DIR *d = depth <= MAX_DEPTH ? opendir(dir) : NULL;
    if (!d)
        return;
    struct dirent *e;
    while (!*s->stop && s->count < MAX_TRACKS && (e = readdir(d))) {
        char path[1024];
        struct stat st;
        if (e->d_name[0] == '.' || !strcmp(e->d_name, "System Volume Information") ||
            (depth == 0 && !strcmp(e->d_name, "apps")) ||
            (size_t)snprintf(path, sizeof(path), "%s/%s", dir, e->d_name) >= sizeof(path) || strpbrk(path, "\t\n") ||
            lstat(path, &st) < 0)
            continue;
        if (S_ISDIR(st.st_mode))
            walk(s, path, depth + 1);
        else if (S_ISREG(st.st_mode) && library_is_audio(e->d_name))
            add_file(s, path, &st);
        else if (S_ISREG(st.st_mode) && (has_ext(path, "m3u") || has_ext(path, "m3u8")))
            add_list(s, path);
    }
    closedir(d);
}

static int *sort_by_path(const library *lib)
{
    int *order = malloc(sizeof(int) * (size_t)(lib->track_count + 1));
    for (int i = 0; order && i < lib->track_count; ++i)
        order[i] = i;
    sort_context = lib; /* scans run one at a time, and renumbering comes after the scan */
    if (order && lib->track_count)
        qsort(order, (size_t)lib->track_count, sizeof(int), compare_known);
    return order;
}

int *library_renumber(const library *old, const library *fresh)
{
    scan s = {.known = fresh, .by_path = sort_by_path(fresh)};
    int *out = s.by_path ? malloc(sizeof(int) * (size_t)(old->track_count + 1)) : NULL;
    for (int i = 0; out && i < old->track_count; ++i) {
        const track *t = known_track(&s, old->tracks[i].path);
        out[i] = t ? (int)(t - fresh->tracks) : -1;
    }
    free(s.by_path);
    return out;
}

library *library_scan(const char *root, const library *known, atomic_int *found, atomic_bool *stop)
{
    scan s = {.known = known, .found = found, .stop = stop};
    if (known && known->track_count)
        s.by_path = sort_by_path(known);
    struct stat before = {0}, after = {0};
    stat(root, &before);
    walk(&s, root, 0);
    stat(root, &after);
    free(s.by_path);
    /* Some computers put the date of the original on the card. So what wasn't there the last time is newer than all that was.
     * But on another card the dates are all there is. */
    int64_t newest = 0;
    for (int i = 0; known && s.met * 2 >= known->track_count && i < known->track_count; ++i)
        newest = known->tracks[i].added > newest ? known->tracks[i].added : newest;
    for (int i = 0; i < s.count; ++i)
        if (s.tracks[i].group && s.tracks[i].added <= newest)
            s.tracks[i].added = newest + ONE_VISIT + 1;
    library *lib = finish(s.tracks, s.count, s.lists, s.list_count);
    if (after.st_dev == before.st_dev && after.st_ino == before.st_ino)
        return lib;
    library_free(lib); /* the card was pulled out meanwhile, and a part of the songs is worse than none */
    return finish(NULL, 0, NULL, 0);
}

bool library_save(const library *lib, const char *index_path)
{
    char *data = NULL;
    size_t length = 0;
    FILE *f = open_memstream(&data, &length);
    if (!f)
        return false;
    fputs(INDEX_HEADER, f);
    for (int i = 0; i < lib->track_count; ++i) {
        const track *t = &lib->tracks[i];
        fprintf(f, "%s\t%lld\t%lld\t%d\t%d\t%d\t%s\t%s\t%s\t%s\t%s\t%lld\n", t->path, (long long)t->size, (long long)t->mtime,
                t->disc, t->track, (int)t->duration_ms, t->title, t->artist, t->album, t->album_artist, t->genre, (long long)t->added);
    }
    for (int i = 0; i < lib->list_count; ++i)
        fprintf(f, "@%s\n", lib->lists[i]);
    bool ok = fclose(f) == 0 && write_file(index_path, data, length);
    free(data);
    return ok;
}

library *library_load(const char *index_path)
{
    size_t length;
    char *data = read_file(index_path, 32 << 20, &length);
    if (!data)
        return NULL;
    scan s = {0};
    size_t head = strlen(INDEX_HEADER);
    char *row = !strncmp(data, INDEX_HEADER, head) ? data + head : NULL;
    while (row && *row && s.count < MAX_TRACKS) {
        char *end = strchr(row, '\n');
        if (!end)
            break; /* cut-off last line */
        *end = '\0';
        if (row[0] == '@' && row[1] == '/') {
            add_list(&s, row + 1);
            row = end + 1;
            continue;
        }
        char *field[12];
        int n = 0;
        for (char *p = row; p && n < 12; ++n) {
            field[n] = p;
            if ((p = strchr(p, '\t')))
                *p++ = '\0';
        }
        if (n >= 11 && field[0][0] == '/') {
            char clean[5][TEXT_MAX];
            for (int i = 0; i < 5; ++i)
                text_clean(clean[i], TEXT_MAX, field[6 + i]);
            track t = {.path = text_dup(field[0]), .size = atoll(field[1]), .mtime = atoll(field[2]),
                       .disc = atoi(field[3]), .track = atoi(field[4]), .duration_ms = atoi(field[5]),
                       .title = text_dup(clean[0]), .artist = text_dup(clean[1]),
                       .album = text_dup(clean[2]), .album_artist = text_dup(clean[3]), .genre = text_dup(clean[4]), .added = n > 11 ? atoll(field[11]) : 0};
            if (t.duration_ms < 0)
                t.duration_ms = 0;
            if (t.added < 0)
                t.added = 0;
            if (!add(&s, &t))
                track_clear(&t);
        }
        row = end + 1;
    }
    free(data);
    if (!s.count) {
        for (int i = 0; i < s.list_count; ++i)
            free(s.lists[i]);
        free(s.lists);
        free(s.tracks);
        return NULL;
    }
    return finish(s.tracks, s.count, s.lists, s.list_count);
}
