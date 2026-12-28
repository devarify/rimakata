#ifndef RK_LYRICS_H
#define RK_LYRICS_H

#include <stdbool.h>
#include <stdint.h>

#include "http.h"
#include "lrc.h"
#include "wifi.h"

typedef enum {
    LYR_SEARCHING,
    LYR_CONNECTING,
    LYR_READY,
    LYR_WAITING, /* nothing with times on the card; not searched online yet */
    LYR_OFFLINE,
    LYR_WIFI_FAILED,
    LYR_NOT_FOUND,
    LYR_INSTRUMENTAL,
    LYR_SERVER,
} lyrics_state;

typedef struct {
    char path[1024];
    char title[256], artist[256], album[256];
    int32_t duration_ms;
} lyrics_song;

typedef enum { SCAN_NONE, SCAN_BUSY, SCAN_DONE, SCAN_FAILED } scan_state;

/* spare is asked for what the first one doesn't have, once lyrics_use_spare allows it; it may be NULL. */
bool lyrics_start(void (*changed)(void), const http_server *server, const http_server *spare);
void lyrics_use_spare(bool use);
void lyrics_stop(void);

/* songs[0] is playing now; the others are fetched too while the Wi-Fi is on anyway.
 * online: may use the Wi-Fi. again: also when an earlier search found nothing. */
unsigned int lyrics_request(const lyrics_song *songs, int count, bool online, bool again);
/* State of the newest request. *found is handed over once. Words without times can come with any state:
 * they are there at once, while something better is still looked for. */
lyrics_state lyrics_get(lrc **found);

/* Uses this file for the song from now on. NULL when it holds no lyrics. */
lrc *lyrics_choose(const char *song, const char *file);

void lyrics_scan(void);
scan_state lyrics_scan_result(wifi_net *list, int max, int *count);
/* Saves the network and searches again; password may be NULL for a saved one. */
bool lyrics_join(const char *hex, const char *password);
/* The Wi-Fi goes off when nothing needs it. */
void lyrics_rest(void);
/* Something else that needs the Wi-Fi, done on the network thread: a search for lyrics ends for it, and later ones wait. It learns
 * whether there is a connection, ends early when *stop is set, and says for how many ms the Wi-Fi had better stay on. A new errand
 * ends the one under way, and NULL ends it without a new one. */
void lyrics_errand(int (*job)(wifi_result network, atomic_bool *stop));

/* Do two names mean the same? */
bool lyrics_same(const char *a, const char *b);

#endif
