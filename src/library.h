#ifndef RK_LIBRARY_H
#define RK_LIBRARY_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    char *path, *title, *artist, *album, *album_artist;
    int disc, track;
    int32_t duration_ms;
    int64_t size, mtime;
    int group;
} track;

typedef struct {
    int first, count;
} album;

/* Tracks sorted by album, disc, track number. A snapshot never changes once published. */
typedef struct {
    int track_count, album_count;
    track *tracks;
    album *albums;
} library;

void library_free(library *lib);
int library_find(const library *lib, const char *path);
bool library_is_audio(const char *name);

/* Loads the index of the last scan, or NULL. */
library *library_load(const char *index_path);
bool library_save(const library *lib, const char *index_path);
/* Reads only files that are new or changed since `known`. Checks *stop between files. */
library *library_scan(const char *root, const library *known, atomic_int *found, atomic_bool *stop);

#endif
