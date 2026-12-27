#ifndef RK_STOCK_H
#define RK_STOCK_H

#include <stdbool.h>
#include <stddef.h>

#include "eq.h"

/* What the Disc's own player has set and saved, so nothing has to be set twice. Only ever read, with the firmware's sqlite3. */
#define STOCK_SONGS "/usr/data/fiio/db/song.db"
#define STOCK_SETTINGS "/usr/data/fiio/db/sysconfig.db"
#define STOCK_WIFI "/usr/data/wpa_supplicant.conf"

/* Reads the settings. Without them every question gets its fallback. */
bool stock_load(const char *settings);
int stock_number(const char *name, int fallback);
/* The settings that matter to a player, for the report. Nothing personal. */
void stock_describe(char *out, size_t size);

/* The curves of the equalizer presets 1 to 20. One without bands is kept by the player to itself, or was never made. */
void stock_curves(const char *songs, eq_curve out[21]);
extern const char *const stock_eq_names[21];

/* Copies favourites and playlists into folder as .m3u8 files, "Disukai.m3u8" for the favourites. Slow: not for the thread that draws. */
void stock_export(const char *songs, const char *folder);

#endif
