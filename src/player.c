#include "player.h"

#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "audio_out.h"
#include "decoder.h"
#include "util.h"

#define BLOCK 2048
#ifndef SLEEP_AFTER_MS
#define SLEEP_AFTER_MS 20000
#endif

static pthread_t thread;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake;
static bool running;
static void (*notify)(void);

/* Requests from the UI, newest wins. */
static struct {
    bool quit, play, seek, pause_set, paused;
    char path[1024];
    int32_t position_ms;
    unsigned int serial;
} ask;

/* What the UI sees. The position is stamped so it can be carried forward between updates. */
static player_status seen;
static uint64_t seen_at;
static int32_t seen_limit_ms;

/* Owned by the player thread. */
static struct {
    int handle;
    unsigned int rate, out_rate, step; /* step: whole-number upsampling for unusual rates */
    int64_t base, written;             /* frames at out_rate */
    float gain;
    int32_t last[2];
    int32_t *recent; /* what is still in the output buffer, to play again after a pause */
    unsigned int recent_size, recent_at, replay;
    bool done;
} song = {.handle = -1};

static void publish(player_state state, bool with_position)
{
    pthread_mutex_lock(&lock);
    if (ask.play) { /* a newer song was asked for: news about the old one is void */
        pthread_mutex_unlock(&lock);
        return;
    }
    bool changed = seen.state != state;
    seen.state = state;
    if (with_position && song.out_rate && !ask.seek) {
        int64_t end = song.base + song.written, heard = end - ao_delay() - song.replay;
        if (heard < 0)
            heard = 0;
        seen.position_ms = (int32_t)(heard * 1000 / song.out_rate);
        seen_limit_ms = (int32_t)(end * 1000 / song.out_rate);
        seen_at = now_ms();
    }
    pthread_mutex_unlock(&lock);
    if (changed && notify)
        notify();
}

static void close_song(void)
{
    if (song.handle >= 0)
        decoder_close(song.handle);
    song.handle = -1;
    song.replay = 0;
}

static unsigned int output_rate(unsigned int rate)
{
    static const unsigned int good[] = {44100, 48000, 88200, 96000, 176400, 192000, 352800, 384000};
    for (size_t i = 0; i < ARRAY_LEN(good); ++i)
        if (rate && good[i] % rate == 0)
            return good[i];
    return 0;
}

/* Reads and prepares one block at the output rate. >0 frames, 0 nothing yet, -1 end. */
static int next_block(int32_t *out)
{
    static int32_t in[BLOCK * 2];
    int n = decoder_read(song.handle, in, BLOCK / (int)song.step);
    if (n <= 0)
        return n;
    int32_t *o = out;
    for (int i = 0; i < n; ++i) {
        for (unsigned int k = 1; k <= song.step; ++k)
            for (int c = 0; c < 2; ++c) {
                int64_t v = song.last[c] + ((int64_t)in[i * 2 + c] - song.last[c]) * k / song.step;
                if (song.gain != 1.0f) {
                    double g = (double)v * song.gain;
                    v = g > INT32_MAX ? INT32_MAX : g < INT32_MIN ? INT32_MIN : (int64_t)g;
                }
                *o++ = (int32_t)v;
            }
        song.last[0] = in[i * 2];
        song.last[1] = in[i * 2 + 1];
    }
    return n * (int)song.step;
}

static bool urgent(void)
{
    pthread_mutex_lock(&lock);
    bool yes = ask.quit || ask.play || ask.seek;
    pthread_mutex_unlock(&lock);
    return yes;
}

static void go_to(int32_t position_ms)
{
    int64_t target = (int64_t)position_ms * song.out_rate / 1000;
    song.replay = 0;
    song.recent_at = 0;
    song.done = false;
    song.written = 0;
    song.last[0] = song.last[1] = 0;
    if (position_ms <= 0 || decoder_seek(song.handle, position_ms)) {
        song.base = position_ms > 0 ? target : 0;
        if (position_ms <= 0)
            decoder_seek(song.handle, 0);
        return;
    }
    /* No usable seek: decode up to the target without playing it. */
    static int32_t skip[BLOCK * 2];
    song.base = 0;
    int empty = 0;
    while (song.base < target && !urgent()) {
        int n = next_block(skip);
        if (n < 0 || (n == 0 && ++empty > 200))
            break;
        song.base += n;
    }
}

static bool rewind_song(const char *path)
{
    decoder_close(song.handle);
    song.handle = decoder_open(path);
    return song.handle >= 0;
}

static bool remember(unsigned int frames)
{
    if (song.recent_size >= frames)
        return true;
    int32_t *more = realloc(song.recent, (size_t)frames * 8);
    if (!more)
        return false;
    song.recent = more;
    song.recent_size = frames;
    song.recent_at = 0;
    song.replay = 0;
    return true;
}

static player_state open_song(const char *path, int32_t position_ms)
{
    close_song();
    track_info info;
    if (!decoder_info(path, &info, false))
        return PLAYER_BAD_FILE;
    unsigned int out = output_rate((unsigned int)info.rate);
    if (!out)
        return PLAYER_BAD_FILE;
    if (decoder_seek_unit() == SEEK_UNKNOWN)
        decoder_set_seek_unit(decoder_measure_seek(path, &info));
    song.handle = decoder_open(path);
    if (song.handle < 0)
        return PLAYER_BAD_FILE;
    song.rate = (unsigned int)info.rate;
    song.out_rate = out;
    song.step = out / song.rate;
    song.gain = info.gain_db != 0 ? powf(10, info.gain_db / 20) : 1;
    /* Never push a loud song into clipping. */
    if (song.gain > 1 && song.gain * (info.peak > 0 ? info.peak : 1) > 1)
        song.gain = info.peak > 0 && info.peak < 1 ? 1 / info.peak : 1;
    if (info.duration_ms > 0 && position_ms >= info.duration_ms)
        position_ms = 0;
    pthread_mutex_lock(&lock);
    if (!ask.play)
        seen.duration_ms = info.duration_ms;
    pthread_mutex_unlock(&lock);
    if (!ao_open(out) || !remember(ao_buffer()))
        return PLAYER_BAD_AUDIO;
    go_to(position_ms);
    return PLAYER_PLAYING;
}

static bool send(const int32_t *frames, unsigned int count)
{
    if (!ao_write(frames, count))
        return false;
    for (unsigned int i = 0; i < count && song.recent_size; ++i) {
        memcpy(song.recent + song.recent_at * 2, frames + i * 2, 8);
        song.recent_at = (song.recent_at + 1) % song.recent_size;
    }
    return true;
}

/* Keeps the frames that were cut off, so nothing is lost when the song goes on. */
static void hold(void)
{
    unsigned int cut = ao_delay();
    ao_stop();
    song.replay = song.replay ? song.replay : cut > song.recent_size ? song.recent_size : cut;
}

static bool replay(void)
{
    if (!song.replay)
        return true;
    unsigned int count = song.replay, size = song.recent_size, from = (song.recent_at + size - count) % size;
    int32_t *copy = malloc((size_t)count * 8);
    if (!copy)
        return false;
    for (unsigned int i = 0; i < count; ++i)
        memcpy(copy + i * 2, song.recent + (from + i) % size * 2, 8);
    song.replay = 0;
    bool ok = send(copy, count);
    free(copy);
    return ok;
}

static void *run(void *unused)
{
    (void)unused;
    static int32_t block[BLOCK * 2];
    static char path[1024];
    player_state state = PLAYER_IDLE;
    bool paused = false, sleeping = true;
    int empty = 0;
    uint64_t quiet_since = now_ms();

    for (;;) {
        pthread_mutex_lock(&lock);
        while (!ask.quit && !ask.play && !ask.seek && !ask.pause_set && state != PLAYER_PLAYING) {
            if (sleeping) {
                pthread_cond_wait(&wake, &lock);
                continue;
            }
            struct timespec until;
            clock_gettime(CLOCK_MONOTONIC, &until);
            until.tv_sec += 1;
            pthread_cond_timedwait(&wake, &lock, &until);
            if (now_ms() - quiet_since > SLEEP_AFTER_MS)
                break;
        }
        bool quit = ask.quit, play = ask.play, seek = ask.seek, set = ask.pause_set;
        int32_t position = ask.position_ms;
        if (play)
            snprintf(path, sizeof(path), "%s", ask.path);
        if (set || play)
            paused = ask.paused;
        ask.play = ask.seek = ask.pause_set = false;
        pthread_mutex_unlock(&lock);
        if (quit)
            break;

        if (play) {
            ao_stop();
            state = open_song(path, position);
            sleeping = false;
            empty = 0;
            if (state == PLAYER_PLAYING && paused)
                state = PLAYER_PAUSED;
            quiet_since = now_ms();
            publish(state, state == PLAYER_PLAYING || state == PLAYER_PAUSED);
        } else if (seek && (state == PLAYER_PLAYING || state == PLAYER_PAUSED || state == PLAYER_ENDED) && song.handle >= 0) {
            ao_stop();
            seek_unit u = decoder_seek_unit();
            if (u != SEEK_SECONDS && u != SEEK_MILLISECONDS && !rewind_song(path))
                state = PLAYER_BAD_FILE;
            else {
                go_to(position);
                empty = 0;
                state = paused ? PLAYER_PAUSED : PLAYER_PLAYING;
                if (!paused) {
                    if (!ao_open(song.out_rate) || !remember(ao_buffer()))
                        state = PLAYER_BAD_AUDIO;
                    sleeping = false;
                }
            }
            quiet_since = now_ms();
            publish(state, state == PLAYER_PLAYING || state == PLAYER_PAUSED);
        } else if (set && paused && state == PLAYER_PLAYING) {
            hold();
            state = PLAYER_PAUSED;
            quiet_since = now_ms();
            publish(state, true);
        } else if (set && !paused && state == PLAYER_PAUSED) {
            state = ao_open(song.out_rate) && remember(ao_buffer()) && replay() ? PLAYER_PLAYING : PLAYER_BAD_AUDIO;
            sleeping = false;
            publish(state, state == PLAYER_PLAYING);
        }

        if (state != PLAYER_PLAYING) {
            if (!sleeping && now_ms() - quiet_since > SLEEP_AFTER_MS) {
                ao_sleep();
                sleeping = true;
            }
            continue;
        }

        int n = song.done ? -1 : next_block(block);
        if (n > 0) {
            empty = 0;
            if (!send(block, (unsigned int)n)) {
                /* One fresh start covers a hiccup; a second failure is shown. */
                ao_close();
                if (!ao_open(song.out_rate) || !remember(ao_buffer()) || !send(block, (unsigned int)n)) {
                    state = PLAYER_BAD_AUDIO;
                    quiet_since = now_ms();
                    publish(state, false);
                    continue;
                }
            }
            song.written += n;
            publish(state, true);
        } else if (n == 0 && ++empty <= 200) {
            struct timespec nap = {.tv_nsec = 5000000};
            nanosleep(&nap, NULL);
        } else {
            /* Let the last bit be heard, still listening for requests. */
            song.done = true;
            unsigned int left = ao_delay();
            publish(state, true);
            if (left > song.out_rate / 100 && ++empty < 400) {
                struct timespec nap = {.tv_nsec = 10000000};
                nanosleep(&nap, NULL);
            } else {
                ao_stop();
                state = song.base + song.written == 0 ? PLAYER_BAD_FILE : PLAYER_ENDED;
                quiet_since = now_ms();
                publish(state, false);
            }
        }
    }
    close_song();
    ao_close();
    free(song.recent);
    memset(&song, 0, sizeof(song));
    song.handle = -1;
    return NULL;
}

bool player_start(void (*changed)(void))
{
    pthread_condattr_t attr;
    pthread_condattr_init(&attr);
    pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
    pthread_cond_init(&wake, &attr);
    pthread_condattr_destroy(&attr);
    notify = changed;
    memset(&ask, 0, sizeof(ask));
    memset(&seen, 0, sizeof(seen));
    running = pthread_create(&thread, NULL, run, NULL) == 0;
    return running;
}

void player_stop(void)
{
    if (!running)
        return;
    pthread_mutex_lock(&lock);
    ask.quit = true;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
    pthread_join(thread, NULL);
    running = false;
}

unsigned int player_play(const char *path, int32_t position_ms, bool paused)
{
    pthread_mutex_lock(&lock);
    snprintf(ask.path, sizeof(ask.path), "%s", path);
    ask.position_ms = position_ms > 0 ? position_ms : 0;
    ask.play = true;
    ask.seek = false;
    ask.pause_set = false;
    ask.paused = paused;
    seen.state = PLAYER_OPENING;
    seen.position_ms = ask.position_ms;
    seen.duration_ms = 0;
    seen_limit_ms = ask.position_ms;
    unsigned int serial = ++seen.serial;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
    return serial;
}

void player_pause(bool paused)
{
    pthread_mutex_lock(&lock);
    ask.paused = paused;
    ask.pause_set = true;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
}

void player_seek(int32_t position_ms)
{
    pthread_mutex_lock(&lock);
    ask.position_ms = position_ms > 0 ? position_ms : 0;
    if (!ask.play)
        ask.seek = true;
    seen.position_ms = ask.position_ms;
    seen_limit_ms = ask.position_ms;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
}

player_status player_get(void)
{
    pthread_mutex_lock(&lock);
    player_status s = seen;
    if (s.state == PLAYER_PLAYING) {
        int64_t at = s.position_ms + (int64_t)(now_ms() - seen_at);
        s.position_ms = (int32_t)(at < seen_limit_ms ? at : seen_limit_ms > s.position_ms ? seen_limit_ms : s.position_ms);
    }
    if (s.duration_ms > 0 && s.position_ms > s.duration_ms)
        s.position_ms = s.duration_ms;
    pthread_mutex_unlock(&lock);
    return s;
}
