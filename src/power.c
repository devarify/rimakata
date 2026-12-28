#include "power.h"

#include <stdio.h>
#include <string.h>

#include "disc_hw.h"
#include "util.h"

#define TOUCH_REST_MS 60000

static enum { LIGHT_ON, LIGHT_DIM, LIGHT_OFF } light;
static unsigned int full = 60;
static uint64_t touched, off_since;
static bool touch_asleep;
static int most_s = 30, lyrics_s = 300, lock_s = 8;

void power_init(void)
{
    unsigned int now = 0;
    light = LIGHT_ON;
    touched = now_ms();
    touch_asleep = false;
    if (disc_hw_backlight_get(&now) == 0 && now > 0)
        full = now;
    else
        disc_hw_screen_set(full);
}

void power_times(int most, int lyrics, int lock)
{
    most_s = most;
    lyrics_s = lyrics;
    lock_s = lock;
}

/* Dim first, dark later. */
static void limits(screen_use use, uint64_t *dim, uint64_t *dark)
{
    int s = use == USE_LOCKED ? lock_s : use == USE_READING ? lyrics_s : use == USE_PHOTO && most_s < 300 ? 300 : use == USE_SLOW && most_s < 60 ? 60 : most_s;
    *dark = s ? (uint64_t)s * 1000 : UINT64_MAX;
    *dim = s ? (uint64_t)s * 2000 / 3 : 20000;
    if (use == USE_READING && *dim > 20000)
        *dim = 20000;
}

static void sleep_touch(void)
{
    touch_asleep = disc_hw_touch_set_awake(0) == 0;
}

static void wake(void)
{
    if (light == LIGHT_DIM)
        disc_hw_backlight_set(full);
    if (light == LIGHT_OFF) {
        int result = disc_hw_screen_set(full);
        if (result) {
            note("Screen on: %s", strerror(-result));
            return;
        }
        if (touch_asleep && disc_hw_touch_set_awake(1) == 0)
            touch_asleep = false;
    }
    light = LIGHT_ON;
    touched = now_ms();
}

static void screen_off(void)
{
    if (disc_hw_screen_set(0))
        return;
    light = LIGHT_OFF;
    off_since = now_ms();
}

int power_update(screen_use use)
{
    uint64_t now = now_ms(), idle = now - touched, dim, dark;
    limits(use, &dim, &dark);
    if (light == LIGHT_OFF) {
        /* For a minute a touch still wakes the screen; after that the touch chip rests and the power key does. */
        if (!touch_asleep && now - off_since >= TOUCH_REST_MS)
            sleep_touch();
        return touch_asleep ? 60000 : (int)(TOUCH_REST_MS - (now - off_since));
    }
    if (idle >= dark) {
        if (use == USE_LOCKED)
            sleep_touch(); /* before the screen, as the SDK asks */
        screen_off();
        return 1000;
    }
    if (idle >= dim) {
        if (light == LIGHT_ON) {
            unsigned int low = full / 4 < 4 ? 4 : full / 4;
            if (low < full)
                disc_hw_backlight_set(low);
            light = LIGHT_DIM;
        }
        return dark - idle > 60000 ? 60000 : (int)(dark - idle);
    }
    return (int)(dim - idle);
}

bool power_touch(void)
{
    bool was_off = light == LIGHT_OFF;
    if (light != LIGHT_ON)
        wake();
    touched = now_ms();
    return !was_off;
}

void power_toggle(void)
{
    if (light == LIGHT_OFF) {
        wake();
        return;
    }
    if (light == LIGHT_DIM)
        disc_hw_backlight_set(full);
    light = LIGHT_ON;
    sleep_touch(); /* before the screen, as the SDK asks */
    screen_off();
    if (light != LIGHT_OFF && touch_asleep && disc_hw_touch_set_awake(1) == 0)
        touch_asleep = false;
}

bool power_screen_off(void)
{
    return light == LIGHT_OFF;
}

uint64_t power_dark_since(void)
{
    return off_since;
}

bool power_screen_dim(void)
{
    return light == LIGHT_DIM;
}

void power_restore(void)
{
    if (light != LIGHT_ON)
        wake();
}
