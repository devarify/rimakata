#ifndef RK_PORT_H
#define RK_PORT_H

#include <stdbool.h>
#include <stddef.h>

/* The USB-C port. The firmware turns it into a plain charging port whenever it opens an app, unless the app says in
 * app.json that it looks after the port itself ("power_manage": "n"). Rimakata does, so that a DAC that was connected in
 * the Disc's USB Audio mode stays connected. In every other mode it charges the way the firmware does for apps. */

/* protect: the Disc's own setting to stop at 80 %. */
void port_start(bool protect);
void port_stop(void);
/* False when the Disc still has Rimakata registered the old way: then the firmware charges and has switched the DAC off. */
bool port_ours(void);
/* The Disc is in USB Audio mode: it feeds a DAC instead of being charged. */
bool port_feeds(void);
/* The sound card of the connected USB DAC, or -1. The name may be NULL. */
int port_dac(char *name, size_t size);
/* What is left in the battery in percent, or -1 when the system doesn't tell. */
int port_battery(bool *charging);

/* Only the tests change these. */
typedef struct {
    const char *role, *sound, *charger, *plug, *meter, *battery, *status, *parent;
    int (*request)(int fd, unsigned long what);
    long (*fetch)(int fd, void *data, size_t size);
    int pace_ms, retry_ms;
} port_ways;
extern port_ways port;

#endif
