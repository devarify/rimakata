#ifndef RK_UPDATE_H
#define RK_UPDATE_H

#include <stdbool.h>
#include <stdint.h>

#include "http.h"

/* A newer version of this app, from where it is published. Nothing goes online by itself: only update_look and update_load do, and
 * update_peek, which is for who switched that on. They work on the network thread, so all return at once. What was fetched is used only when the list of the release is signed
 * and every file is exactly the one on that list. */
typedef enum {
    UPDATE_IDLE,
    UPDATE_LOOKING,
    UPDATE_NEWEST,     /* there is none after this one */
    UPDATE_THERE,
    UPDATE_LOADING,
    UPDATE_DONE,       /* it is on the card, and runs as soon as the app is opened again */
    UPDATE_NO_NETWORK, /* none is known */
    UPDATE_NO_WIFI,    /* none could be reached */
    UPDATE_NO_ANSWER,
    UPDATE_REFUSED,    /* not what was published */
    UPDATE_NO_CARD,    /* it can't be written */
} update_state;

typedef struct {
    update_state state;
    char version[16]; /* the newer one */
    int size;         /* bytes that are to be fetched */
    int percent;
} update_status;

/* folder: where the app itself lies. The second place is asked when the first one doesn't answer; its host may be NULL. */
void update_start(const char *folder, const http_server *first, const http_server *second, void (*changed)(void));
void update_look(void);
/* Only after UPDATE_THERE. */
void update_load(void);
/* Back to UPDATE_IDLE. What is under way ends, and nothing of it stays on the card. */
void update_forget(void);
update_status update_get(void);
/* What is new in it, in the rows of assets/yang-baru.txt, for news_read. Nothing when none was found, or it doesn't say. */
void update_news(char *out, size_t size);
/* Somebody waits for what is under way. */
bool update_busy(void);

/* Only looks whether there is one, and nothing of it shows in update_get. Not within a day from `known`, when that was known last (in
 * seconds since 1970, 0: never). ALONG: as soon as the Wi-Fi is on for something else and has nothing more to do. NOW: it is
 * switched on for this. NOT: nobody wants to know any more. Whatever else needs the network goes first. */
typedef enum { PEEK_NOT, PEEK_ALONG, PEEK_NOW } peek_how;
void update_peek(peek_how how, int64_t known);
/* True once after an answer, also after update_look: version is the newer one that is there, or empty when this is the newest. */
bool update_heard(char version[16]);

#endif
