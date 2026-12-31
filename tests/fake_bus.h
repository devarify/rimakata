#ifndef FAKE_BUS_H
#define FAKE_BUS_H
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
/* A message bus with BlueZ on it, as src/remote.c sees them. It takes what the D-Bus specification allows and nothing else: anything
 * else aborts the test. tests/bus.py asks the same of the real dbus-daemon. */
typedef struct {
    atomic_int visits, players; /* connections so far; players that are registered now */
    atomic_int told;            /* how often it heard whether something plays, the first time included */
    char status[20];            /* and what it heard last */
    atomic_int refuses;         /* so many players aren't taken */
    atomic_bool silent;         /* it lets anybody in and then answers nothing */
    atomic_int way;             /* the buttons of the headphones: 1 connected, 0 not yet, -1 they have none */
    atomic_bool way_fails;      /* asked for, and it doesn't come about */
    atomic_int way_looked, way_asked;
    char way_of[60];            /* for whom */
    atomic_int answers, errors; /* what its calls got back */
} fake_bus;
extern fake_bus bus;
void fake_bus_start(const char *path);
void fake_bus_stop(void);
/* As BlueZ hands on a button: a call to the player that wants no answer. False when there is no player. */
bool fake_bus_press(const char *name);
/* The same with everything open: which interface, whether it wants an answer, and in how many pieces it comes. */
bool fake_bus_call(const char *interface, const char *name, bool answer, int pieces);
/* Any bytes, and hanging up. */
void fake_bus_send(const void *bytes, size_t n);
void fake_bus_drop(void);
/* The bytes of such a call, to be spoilt. */
size_t fake_bus_write(unsigned char *out, size_t size, const char *interface, const char *name, bool answer);
#endif
