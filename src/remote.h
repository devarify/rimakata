#ifndef RK_REMOTE_H
#define RK_REMOTE_H

#include <stdbool.h>

/* The buttons on Bluetooth headphones. They arrive at BlueZ, which hands them on to whoever has told it over the system's message
 * bus that it is a player. In return the headphones get to know whether something plays: many send "play" or "pause" by that.
 * Nothing else is told, no titles. */
typedef enum { REMOTE_NOTHING, REMOTE_PLAY, REMOTE_PAUSE, REMOTE_TOGGLE, REMOTE_NEXT, REMOTE_PREVIOUS } remote_press;

/* pressed: called from another thread when there is something to take. */
void remote_start(void (*pressed)(void));
void remote_stop(void);
/* How things are, as often as one likes. on: Bluetooth runs; address: of the headphones that are connected, or "". */
void remote_tell(bool on, const char *address, bool playing);
/* The next press that nobody has taken yet. */
remote_press remote_take(void);

/* For tests: where the bus is, how long after the sound the buttons are looked for, and how long until it is tried again. */
extern const char *remote_bus;
extern int remote_link_ms, remote_again_ms;

#endif
