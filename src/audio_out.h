#ifndef RK_AUDIO_OUT_H
#define RK_AUDIO_OUT_H

#include <stdbool.h>
#include <stdint.h>

/* DAC session plus PCM. All calls come from the player thread, except ao_set_volume. */
bool ao_open(unsigned int rate);
bool ao_write(const int32_t *frames, unsigned int count);
/* Frames written but not heard yet. */
unsigned int ao_delay(void);
unsigned int ao_buffer(void);
/* Stops at once and drops what is buffered. */
void ao_stop(void);
/* Closes the PCM and lets the DAC sleep. ao_open wakes it. */
void ao_sleep(void);
void ao_close(void);
/* 0 to 100. Safe from any thread. */
void ao_set_volume(int percent);

#endif
