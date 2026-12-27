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
    LYR_WAITING, /* nothing on the card; not searched online yet */
    LYR_OFFLINE,
    LYR_WIFI_FAILED,
    LYR_NOT_FOUND,
    LYR_SERVER,
} lyrics_state;

typedef struct {
    char path[1024];
    char title[256], artist[256], album[256];
    int32_t duration_ms;
} lyrics_song;

typedef enum { SCAN_NONE, SCAN_BUSY, SCAN_DONE, SCAN_FAILED } scan_state;

bool lyrics_start(void (*changed)(void), const http_server *server);
void lyrics_stop(void);

/* songs[0] is playing now; the others are fetched too while the Wi-Fi is on anyway.
 * online: may use the Wi-Fi. again: also when an earlier search found nothing. */
unsigned int lyrics_request(const lyrics_song *songs, int count, bool online, bool again);
/* State of the newest request. *found is handed over once, when the state is LYR_READY. */
lyrics_state lyrics_get(lrc **found);

/* Uses this file for the song from now on. NULL when it holds no timed line. */
lrc *lyrics_choose(const char *song, const char *file);

void lyrics_scan(void);
scan_state lyrics_scan_result(wifi_net *list, int max, int *count);
/* Saves the network and searches again; password may be NULL for a saved one. */
bool lyrics_join(const char *hex, const char *password);
/* The Wi-Fi goes off when nothing needs it. */
void lyrics_rest(void);

/* For tests: does this LRCLIB record belong to the song? */
bool lyrics_same(const char *a, const char *b);

#endif
