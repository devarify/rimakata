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
/* The words of many songs, one after the other. A song without an answer is asked for once more after all the others. What has words with times is left alone, and so is what was looked for not long
 * ago; the song that plays always goes first. song tells about number i of them, and is only used before lyrics_fetch returns.
 * It ends by itself, or stops where it can't go on, and lyrics_fetch_again goes on from there. */
typedef enum {
    FETCH_OFF,
    FETCH_CHECKING, /* which ones have words already, without the Wi-Fi */
    FETCH_CONNECTING,
    FETCH_ASKING,
    FETCH_OVER,
    FETCH_OFFLINE, /* there is no network to use */
    FETCH_WIFI_FAILED,
    FETCH_SERVER,
    FETCH_CARD, /* it can't be written */
} fetch_state;
typedef struct {
    fetch_state state;
    bool busy;
    int count, checked;       /* songs */
    int had, wanted, done;    /* those with words already; those to look for, and how many of them had their turn */
    int found, missing;       /* new words; none to be had */
    uint64_t last;            /* hash_text of the path of the song that got words last */
} fetch_status;
bool lyrics_fetch(int count, void (*song)(int i, lyrics_song *out));
bool lyrics_fetch_again(void);
/* Another network may be used from now on, or none: what is connected ends at once. */
void lyrics_reconnect(void);
void lyrics_fetch_stop(void);
fetch_status lyrics_fetched(void);
/* The Wi-Fi goes off when nothing needs it. */
void lyrics_rest(void);
/* Something else that needs the Wi-Fi, done on the network thread: a search for lyrics ends for it, and later ones wait. It learns
 * whether there is a connection, ends early when *stop is set, and says for how many ms the Wi-Fi had better stay on. A new errand
 * ends the one under way, and NULL ends it without a new one. */
void lyrics_errand(int (*job)(wifi_result network, atomic_bool *stop));
/* One for the song that plays: it goes after the lyrics themselves and before the words of many songs. due is asked right before the
 * Wi-Fi is switched on for it, and may not call anything from here: in how many ms can it begin? Less than 0: it isn't wanted any more.
 * When something more urgent ends the job early and it returns true, it is begun anew after that. */
void lyrics_beside(int (*due)(void), bool (*job)(wifi_result network, atomic_bool *stop));
/* The lyrics that are looked for may be followed by such an errand: then the Wi-Fi stays on for a moment after them, and this is
 * called, on the network thread, once there is a network for them. NULL: nothing follows. */
void lyrics_expect(void (*connected)(void));
/* One that can wait until nothing else is to be done: then it goes along while the Wi-Fi is still on, or, when alone is true, the
 * Wi-Fi is switched on for it. Whatever comes up meanwhile goes first, and after that it is begun anew. NULL: not any more. */
void lyrics_along(int (*job)(wifi_result network, atomic_bool *stop), bool alone);

/* Do two names mean the same? */
bool lyrics_same(const char *a, const char *b);

#endif
