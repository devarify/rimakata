#ifndef RK_STORE_H
#define RK_STORE_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    char path[1024];
    int32_t position_ms;
    bool playing, on_lyrics;
    int volume;
    int seek_unit;
    bool key_release; /* the side keys report being let go */
    char lang[12]; /* empty: follow the system */
} saved_state;

/* Folder for settings. Falls back to memory only when it can't be written. */
void store_init(const char *dir);
const char *store_path(const char *name, char *out, unsigned long size);
saved_state store_load(void);
void store_save(const saved_state *state);

/* Lyric timing per song, in ms, kept within 10 s. */
int store_shift(const char *song);
void store_set_shift(const char *song, int ms);

#endif
