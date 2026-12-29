#ifndef RK_QUEUE_H
#define RK_QUEUE_H

#include <stdbool.h>

/* What plays after what. Holds track numbers of the current library. */
typedef enum { REPEAT_OFF, REPEAT_ALL, REPEAT_ONE } repeat_mode;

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
