#include "library.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "decoder.h"
#include "util.h"

#define MAX_TRACKS 20000
#define MAX_DEPTH 8
#define INDEX_HEADER "rimakata-index 2\n"

static const char *const audio_ext[] = {"flac", "mp3", "wav", "m4a", "aac", "ogg", "opus", "ape", "wma", "aif", "aiff"};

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
}

void library_free(library *lib)
{
    if (!lib)
        return;
    for (int i = 0; i < lib->track_count; ++i)
        track_clear(&lib->tracks[i]);
    free(lib->tracks);
    free(lib->albums);
    free(lib);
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

static library *finish(track *tracks, int count)
{
    library *lib = calloc(1, sizeof(*lib));
    album *albums = malloc(sizeof(*albums) * (size_t)(count ? count : 1));
    if (!lib || !albums) {
        for (int i = 0; i < count; ++i)
            track_clear(&tracks[i]);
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
    return lib;
}

typedef struct {
    track *tracks;
    int count, room;
    const library *known;
    int *by_path; /* known tracks sorted by path */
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
    if (!t->path || !t->title || !t->artist || !t->album || !t->album_artist)
        return false;
    s->tracks[s->count++] = *t;
    if (s->found)
        *s->found = s->count;
    return true;
}

static void add_file(scan *s, const char *path, const struct stat *st)
{
    track t = {.path = text_dup(path), .size = st->st_size, .mtime = st->st_mtime};
    const track *old = known_track(s, path);
    if (old && old->size == t.size && old->mtime == t.mtime) {
        t.title = text_dup(old->title);
        t.artist = text_dup(old->artist);
        t.album = text_dup(old->album);
        t.album_artist = text_dup(old->album_artist);
        t.disc = old->disc;
        t.track = old->track;
        t.duration_ms = old->duration_ms;
    } else {
        /* A file that can't be read stays in the list: tapping it explains what is wrong. */
        track_info info;
        decoder_info(path, &info, false);
        char stem[1024], dir[1024], name[TEXT_MAX];
        path_stem(stem, sizeof(stem), path);
        path_dir(dir, sizeof(dir), path);
        text_clean(name, sizeof(name), path_name(stem));
        t.title = text_dup(info.title[0] ? info.title : name);
        t.artist = text_dup(info.artist);
        text_clean(name, sizeof(name), path_name(dir));
        t.album = text_dup(info.album[0] ? info.album : name);
        t.album_artist = text_dup(info.album_artist);
        t.disc = info.disc;
        t.track = info.track;
        t.duration_ms = info.duration_ms;
        usleep(1000); /* let playback take the decoder */
    }
    if (!add(s, &t))
        track_clear(&t);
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
    }
    closedir(d);
}

library *library_scan(const char *root, const library *known, atomic_int *found, atomic_bool *stop)
{
    scan s = {.known = known, .found = found, .stop = stop};
    if (known && known->track_count && (s.by_path = malloc(sizeof(int) * (size_t)known->track_count))) {
        for (int i = 0; i < known->track_count; ++i)
            s.by_path[i] = i;
        sort_context = known; /* scans run one at a time */
        qsort(s.by_path, (size_t)known->track_count, sizeof(int), compare_known);
    }
    walk(&s, root, 0);
    free(s.by_path);
    return finish(s.tracks, s.count);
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
        fprintf(f, "%s\t%lld\t%lld\t%d\t%d\t%d\t%s\t%s\t%s\t%s\n", t->path, (long long)t->size, (long long)t->mtime,
                t->disc, t->track, (int)t->duration_ms, t->title, t->artist, t->album, t->album_artist);
    }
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
        char *field[10];
        int n = 0;
        for (char *p = row; p && n < 10; ++n) {
            field[n] = p;
            if ((p = strchr(p, '\t')))
                *p++ = '\0';
        }
        if (n == 10 && field[0][0] == '/') {
            char clean[4][TEXT_MAX];
            for (int i = 0; i < 4; ++i)
                text_clean(clean[i], TEXT_MAX, field[6 + i]);
            track t = {.path = text_dup(field[0]), .size = atoll(field[1]), .mtime = atoll(field[2]),
                       .disc = atoi(field[3]), .track = atoi(field[4]), .duration_ms = atoi(field[5]),
                       .title = text_dup(clean[0]), .artist = text_dup(clean[1]),
                       .album = text_dup(clean[2]), .album_artist = text_dup(clean[3])};
            if (t.duration_ms < 0)
                t.duration_ms = 0;
            if (!add(&s, &t))
                track_clear(&t);
        }
        row = end + 1;
    }
    free(data);
    if (!s.count) {
        free(s.tracks);
        return NULL;
    }
    return finish(s.tracks, s.count);
}
