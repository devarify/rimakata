#ifndef RK_PLAYER_H
#define RK_PLAYER_H

#include <stdbool.h>
#include <stdint.h>

typedef enum { PLAYER_IDLE, PLAYER_OPENING, PLAYER_PLAYING, PLAYER_PAUSED, PLAYER_ENDED, PLAYER_BAD_FILE, PLAYER_BAD_AUDIO } player_state;

typedef struct {
    player_state state;
    int32_t position_ms, duration_ms;
    unsigned int serial; /* which player_play call this answers */
} player_status;

bool player_start(void (*changed)(void));
void player_stop(void);
unsigned int player_play(const char *path, int32_t position_ms, bool paused);
void player_pause(bool paused);
void player_seek(int32_t position_ms);
/* Position of the sound that is coming out right now. */
player_status player_get(void);

#endif
