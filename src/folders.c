#include "folders.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "util.h"

static bool digit(char c)
{
    return c >= '0' && c <= '9';
}

static int small(char c)
{
    return (unsigned char)(c >= 'A' && c <= 'Z' ? c + 32 : c);
}

/* Numbers by their value, letters without regard to case, all others by their code. */
static int compare_names(const char *a, size_t x, const char *b, size_t y)
{
    const char *const end_a = a + x, *const end_b = b + y;
    while (a < end_a && b < end_b) {
        if (!digit(*a) || !digit(*b)) {
            if (small(*a) != small(*b))
                return small(*a) - small(*b);
            ++a, ++b;
            continue;
        }
        while (a < end_a && *a == '0')
            ++a;
        while (b < end_b && *b == '0')
            ++b;
        size_t m = 0, n = 0;
        while (a + m < end_a && digit(a[m]))
            ++m;
        while (b + n < end_b && digit(b[n]))
            ++n;
        int d = m != n ? (m > n) - (m < n) : memcmp(a, b, m);
        if (d)
            return d;
        a += m, b += n;
    }
    return (a < end_a) - (b < end_b);
}

static int order_names(const char *a, size_t x, const char *b, size_t y)
{
    int d = compare_names(a, x, b, y);
    if (!d) /* "1" and "01": one of them has to come first, and always the same */
        d = memcmp(a, b, x < y ? x : y);
    return d ? d : (x > y) - (x < y);
}

static const library *sorted; /* for compare_paths, which only the screens need */
static size_t skip;

/* As on the pages: in each folder first the folders, then the songs. */
static int compare_paths(const void *pa, const void *pb)
{
    const char *a = sorted->tracks[*(const int *)pa].path + skip, *b = sorted->tracks[*(const int *)pb].path + skip;
    for (;;) {
        size_t x = strcspn(a, "/"), y = strcspn(b, "/");
        if (x == y && !memcmp(a, b, x)) {
            if (!a[x] || !b[y])
                return (a[x] != 0) - (b[y] != 0);
            a += x + 1, b += y + 1;
            continue;
        }
        if (!a[x] != !b[y])
            return a[x] ? -1 : 1;
        return order_names(a, x, b, y);
    }
}

/* The songs under a path of that length: all, or only those that are right in it. */
static int *below(const library *lib, const char *path, size_t length, bool all, int *count)
{
    int n = lib ? lib->track_count : 0, *out = malloc(sizeof(int) * (size_t)(n + 1));
    *count = 0;
    for (int i = 0; out && i < n; ++i)
        if (!strncmp(lib->tracks[i].path, path, length) && lib->tracks[i].path[length] == '/' && (all || !strchr(lib->tracks[i].path + length + 1, '/')))
            out[(*count)++] = i;
    sorted = lib;
    skip = length + 1;
    if (*count)
        qsort(out, (size_t)*count, sizeof(int), compare_paths);
    return out;
}

/* Songs that stand together in the library and are in the same folder. */
typedef struct {
    const char *name;
    size_t length;
    int songs;
} part;

static int compare_parts(const void *pa, const void *pb)
{
    const part *a = pa, *b = pb;
    return order_names(a->name, a->length, b->name, b->length);
}

/* The page of a folder is made anew with every song, so not all songs of the card are sorted for it, only the few folders. */
folders folders_in(const library *lib, const char *path)
{
    folders f = {0};
    part *parts = NULL;
    int count = 0, room = 0;
    size_t length = strlen(path);
    for (int i = 0; lib && i < lib->track_count; ++i) {
        const char *name = lib->tracks[i].path + length + 1;
        if (strncmp(lib->tracks[i].path, path, length) || name[-1] != '/')
            continue;
        size_t n = strcspn(name, "/");
        if (!name[n])
            continue;
        if (count && parts[count - 1].length == n && !memcmp(parts[count - 1].name, name, n)) {
            ++parts[count - 1].songs;
            continue;
        }
        if (count == room) {
            part *more = realloc(parts, sizeof(*parts) * (size_t)(room = room * 2 + 64));
            if (!more)
                break;
            parts = more;
        }
        parts[count++] = (part){name, n, 1};
    }
    if (count)
        qsort(parts, (size_t)count, sizeof(*parts), compare_parts);
    int kinds = 0;
    for (int i = 0; i < count; ++i) {
        if (kinds && !compare_parts(&parts[kinds - 1], &parts[i]))
            parts[kinds - 1].songs += parts[i].songs;
        else
            parts[kinds++] = parts[i];
    }
    f.list = kinds ? malloc(sizeof(*f.list) * (size_t)kinds) : NULL;
    for (int i = 0; f.list && i < kinds && (f.list[i].name = strndup(parts[i].name, parts[i].length)); ++i)
        f.list[f.count++].songs = parts[i].songs;
    free(parts);
    return f;
}

void folders_free(folders *f)
{
    for (int i = 0; i < f->count; ++i)
        free(f->list[i].name);
    free(f->list);
    *f = (folders){0};
}

int *folders_tracks(const library *lib, const char *path, int *count)
{
    size_t length = strlen(path);
    bool all = length && path[length - 1] == '/';
    return below(lib, path, all ? length - 1 : length, all, count);
}

void folders_top(const library *lib, const char *root, char *out, size_t size)
{
    size_t length = strlen(root);
    bool any = false;
    snprintf(out, size, "%s", root);
    for (int i = 0; lib && i < lib->track_count; ++i) {
        const char *path = lib->tracks[i].path;
        if (strncmp(path, root, length) || path[length] != '/' || strlen(path) >= size)
            continue;
        if (!any)
            strcpy(out, path);
        any = true;
        for (size_t n = strlen(out); strncmp(path, out, n) || path[n] != '/'; n = strlen(out))
            *strrchr(out, '/') = '\0';
    }
}
