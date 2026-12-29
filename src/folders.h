#ifndef RK_FOLDERS_H
#define RK_FOLDERS_H

#include <stddef.h>

#include "library.h"

/* The card as folders, made from the paths of the songs: a folder without a song isn't there. */
typedef struct {
    char *name;
    int songs; /* in it and in all that is below */
} folder;
typedef struct {
    folder *list;
    int count;
} folders;

/* The folders in a folder. Names go the way people count: "CD 2" comes before "CD 10". */
folders folders_in(const library *lib, const char *path);
void folders_free(folders *f);
/* The songs that are right in a folder; with a "/" after its path all songs of the folders in it come first, as on its page.
 * Caller frees. */
int *folders_tracks(const library *lib, const char *path, int *count);
/* From the root of the card down to the first folder where there is something to choose. */
void folders_top(const library *lib, const char *root, char *out, size_t size);

#endif
