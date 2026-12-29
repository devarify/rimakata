#ifndef RK_STORAGE_H
#define RK_STORAGE_H

#include <stdbool.h>
#include <stdint.h>

/* How much room there is, on the card and in the Disc's own memory. Nobody is kept waiting for that: a card can take a while when it
 * is asked for the first time, so it is only asked when somebody looks, and on a thread of its own. */
typedef enum { STORAGE_CARD, STORAGE_INNER, STORAGE_PLACES } storage_place;

typedef struct {
    bool asked;           /* false: the answer isn't there yet */
    uint64_t total, left; /* bytes; a total of 0 means that it can't be read */
} storage_space;

/* changed is called on the other thread when storage_news has some. */
void storage_start(const char *card, const char *inner, void (*changed)(void));
/* Asks again. What was known before stays until then. */
void storage_look(void);
/* There are other numbers than before; asking starts over. */
bool storage_news(void);
storage_space storage_get(storage_place which);
void storage_stop(void);

#endif
