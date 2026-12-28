#ifndef RK_PORT_H
#define RK_PORT_H

#include <stdbool.h>
#include <stddef.h>

/* The USB-C port. The firmware turns it into a plain charging port whenever it opens an app, unless the app says in
 * app.json that it looks after the port itself ("power_manage": "n"). Rimakata does, so that a DAC that was connected in
 * the Disc's USB Audio mode stays connected. In every other mode it charges the way the firmware does for apps. */

/* What a charger on the cable does. None: there is no charger, or it can't be told. */
typedef enum {
    CHARGER_NONE,
    CHARGER_FILLS,
    CHARGER_HELD, /* the Disc's own limit of 80 % is reached */
    CHARGER_WAITS /* the battery is too cold or too hot */
} charger_state;

/* protect: the Disc's own setting to stop at 80 %. changed: called from another thread when port_charger tells something new. */
void port_start(bool protect, void (*changed)(void));
void port_stop(void);
/* False when the Disc still has Rimakata registered the old way: then the firmware charges and has switched the DAC off. */
bool port_ours(void);
/* The Disc is in USB Audio mode: it feeds a DAC instead of being charged. */
bool port_feeds(void);
/* Leaves USB Audio to charge the battery, when the listener asks for it. A DAC needs the Disc's own player to come back. */
bool port_take_power(void);
/* The sound card of the connected USB DAC, or -1. The name may be NULL. */
int port_dac(char *name, size_t size);
/* What is left in the battery in percent, or -1 when the system doesn't tell. */
int port_battery(void);
/* Another number of the battery's gauge, by the name the system gives it. False when it isn't told. */
bool port_gauge(const char *name, long *value);
/* The same for a word. Empty when it isn't told. */
void port_gauge_word(const char *name, char *out, size_t size);
charger_state port_charger(void);
/* Whether the cable brings power, so that nothing is used up. This can be told even where port_charger can't. */
bool port_powered(void);

/* Only the tests change these. */
typedef struct {
    const char *role, *sound, *charger, *plug, *meter, *battery, *status, *parent;
    int (*request)(int fd, unsigned long what);
    long (*fetch)(int fd, void *data, size_t size);
    int pace_ms, retry_ms;
} port_ways;
extern port_ways port;

#endif
