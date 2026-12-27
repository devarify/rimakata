#ifndef RK_AUDIO_OUT_H
#define RK_AUDIO_OUT_H

#include <stdbool.h>
#include <stdint.h>

/* DAC session plus PCM. All calls come from the player thread, except the volumes. */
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
/* 0 to 100, for the sockets and for Bluetooth headphones. Safe from any thread. */
void ao_set_volume(int percent);
void ao_set_far_volume(int percent);

/* What the Disc's Settings say about the sound. Call before the first ao_open. */
typedef struct {
    int balance; /* -20 to the left ... 20 to the right, in half dB */
    int filter;  /* 0 to 5, -1: leave it */
    int dre;     /* 0 or 1, -1: leave it */
} ao_tuning;
void ao_tune(const ao_tuning *t);

/* Sends the sound to these Bluetooth headphones from the next ao_open on; empty: to the sockets. Safe from any thread. */
void ao_route(const char *address);
bool ao_wireless(void);
extern const char *ao_alsa_library;

#endif
