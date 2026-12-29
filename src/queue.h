#ifndef RK_QUEUE_H
#define RK_QUEUE_H

#include <stdbool.h>

#include "library.h"

/* What plays after what. Holds track numbers of the current library. */
typedef enum { REPEAT_OFF, REPEAT_ALL, REPEAT_ONE } repeat_mode;

typedef struct {
    int track, home; /* home: its place without shuffle */
    bool added;      /* by itself, after the songs that were chosen */
} queue_item;

void queue_clear(void);
/* These songs, starting with number `start` of them. Shuffled at once when shuffle is on. */
bool queue_set(const int *tracks, int count, int start);
/* How a shuffled queue came to its order. */
typedef struct {
    unsigned int seed;
    int first, count; /* the place of its first song without shuffle, and how many there were; 0: it isn't shuffled */
} queue_order;
queue_order queue_mixed(void);
int queue_home(void); /* the place of the current song without shuffle */
/* As queue_set, but in the same order as then, when there still are as many songs. */
bool queue_set_again(const int *tracks, int count, int now, queue_order order);
int queue_count(void);
int queue_at(void);
/* The track at a place in the queue, or -1. */
int queue_track(int place);
int queue_current(void);
bool queue_jump(int place);
/* by: 1 or -1. ended: the song ended by itself, so repeat decides; -1 means the music is over. */
int queue_step(int by, bool ended);
/* The track `ahead` places further as queue_step would go, or -1. */
int queue_peek(int ahead);
/* The track queue_step(1, true) would go to, or -1. */
int queue_next(void);
/* Right after the current song. */
bool queue_insert(int track);
/* The same with several, in this order. */
bool queue_insert_all(const int *tracks, int n);
/* By hand: one song to another place, and out of the queue. What is heard now goes on, so that one can only be moved.
 * The one that was taken out can be put back. */
bool queue_move(int from, int to);
bool queue_remove(int place, queue_item *gone);
bool queue_put_back(int place, queue_item it);
/* Was it changed by hand? Then it can't be made anew from where the songs came from. */
bool queue_arranged(void);
unsigned int queue_changes(void); /* another number whenever it isn't the same any more */
queue_item queue_get(int place); /* its track is -1 when there is none */
/* These songs in this order, with the one from `home` as the current one. */
bool queue_restore(const queue_item *list, int count, int home);
/* The same in a file, without the names of the songs. home: a queue_home(). */
bool queue_write(const char *path, const library *lib);
bool queue_read(const char *path, const library *lib, int home);
/* After all the others, without being asked for. */
bool queue_append(int track);
/* Is the current song one of those? */
bool queue_added(void);
/* Takes those out that didn't have their turn yet. */
void queue_drop_added(void);

void queue_set_shuffle(bool on);
bool queue_shuffle(void);
void queue_set_repeat(repeat_mode mode);
repeat_mode queue_repeat(void);
/* The library changed: fresh[old number] is the new one, or -1. Returns the current track, or -1 when it is gone. */
int queue_renumber(const int *fresh, int count);

#endif
