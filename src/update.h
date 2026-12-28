#ifndef RK_UPDATE_H
#define RK_UPDATE_H

#include <stdbool.h>

#include "http.h"

/* A newer version of this app, from where it is published. Nothing goes online by itself: only update_look and update_load do,
 * on the network thread, so both return at once. What was fetched is used only when the list of the release is signed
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
/* Somebody waits for what is under way. */
bool update_busy(void);
/* 1.10.0 comes after 1.9.9. False for what is no version. */
bool update_newer(const char *version, const char *than);

#endif
