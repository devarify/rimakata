#ifndef FAKE_HW_H
#define FAKE_HW_H
#include <stdbool.h>
/* Knobs and counters of the pretend Disc. Any broken SDK rule aborts the test. */
typedef struct {
    int max_period;       /* pcm_open refuses longer periods; 0 = no limit */
    int pcm_open_fails, dac_open_fails, write_fails; /* how many times to fail */
    int no_delay;         /* the driver can't tell how much is waiting */
    double speed;         /* of the sound chip against the system clock; 0 = the same */
    int runaway;          /* writes return at once, as if the sound were already played */
    long long silent;     /* frames that went to a PCM nobody hears */
    int usb_card, usb_most_bytes, usb_most_rate, usb_gone; /* a DAC on the cable: its number, best sample and rate; pulled out */
    int usb_format; /* bytes of a sample, last opened */
    int taken_back, keeps_all; /* how often the driver gave back what waits, and whether it refuses to */
    int edge;                  /* it gives back so much that this begins 6 frames before a multiple of it; 0: as much as it is asked for */
    int only_rate;        /* pcm_open refuses other rates; 0 = none */
    int dac_opens, dac_powered, pcm_opens, underruns;
    int percent_left, percent_right; /* attenuation last set */
    int filter, dre;
    int screen, touch, screen_changes;
    int key_code, key_value;
    long long frames;     /* played so far */
    int *heard;           /* left channel of everything played */
    long long heard_room;
} fake_hw;
extern fake_hw hw;
void fake_key(int code, int value);
struct pcm;
long fake_take_back(struct pcm *p, unsigned long n);
void fake_reset(void);
#endif
