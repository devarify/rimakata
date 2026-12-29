#ifndef RK_LIBRARY_H
#define RK_LIBRARY_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    char *path, *title, *artist, *album, *album_artist, *genre;
    int disc, track;
    int year; /* 0: the song doesn't say, -1: nobody has looked yet */
    int32_t duration_ms;
    int64_t size, mtime;
    int64_t added; /* when it came onto the card, in seconds; 0: not known yet */
    int group;
    const char *owner; /* only while the albums are put together: whose album it is; NULL when nobody says it */
} track;

typedef struct {
    int first, count;
} album;

/* Tracks sorted by album, disc, track number. A snapshot never changes once published. */
typedef struct {
    int track_count, album_count, list_count;
    track *tracks;
    album *albums;
    char **lists; /* paths of .m3u and .m3u8 files */
} library;

void library_free(library *lib);
int library_find(const library *lib, const char *path);

typedef enum { BY_ARTIST, BY_GENRE } group_kind;
typedef struct {
    char *name; /* empty: the songs that don't say */
    int *tracks, count;
} group;
typedef struct {
    group *list;
    int count;
} groups;
/* Sorted by name, the unnamed group last. A song by "A feat. B" counts for A and "A; B" for both. */
groups library_groups(const library *lib, group_kind kind);
void groups_free(groups *g);
/* The year and the date begin with the latest. Who says no year or artist comes last. Songs that are the same in that stay in the order of
 * their albums, and albums are by name then. Both return numbers; caller frees. */
typedef enum { SORT_NAME, SORT_ARTIST, SORT_YEAR, SORT_NEWEST, SORTS } sort_by;
int *library_songs_by(const library *lib, sort_by what);
int *library_albums_by(const library *lib, sort_by what);
/* What came onto the card last first, but an album that came as a whole stays in its own order; caller frees. */
int *library_newest(const library *lib, int most, int *count);
/* Orders names the way people look for them: letters before signs, case and a leading "The" don't matter. */
int library_compare_names(const char *a, const char *b);
/* The group letter for the quick scroll: "A" to "Z", "#", or the first letter of another script. */
void library_letter(const char *name, char out[8]);
bool library_is_audio(const char *name);

/* For each song of `old` its number in `fresh`, or -1; caller frees. */
int *library_renumber(const library *old, const library *fresh);

/* Loads the index of the last scan, or NULL. */
library *library_load(const char *index_path);
bool library_save(const library *lib, const char *index_path);
/* Reads only files that are new or changed since `known`. Checks *stop between files. */
library *library_scan(const char *root, const library *known, atomic_int *found, atomic_bool *stop);

#endif
