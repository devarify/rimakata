/* The player on the pretend DAC. Every heard sample is checked. argv[1] picks a part, so parts run side by side. */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "check.h"
#include "decoder.h"
#include "fake_hw.h"
#include "player.h"
#include "util.h"

static char dir[] = "/tmp/rimakata-putar-XXXXXX";
static const char *song(const char *name, const char *fields)
{
    static char p[12][200];
    static int i;
    i = (i + 1) % 12;
    char text[600];
    snprintf(p[i], sizeof(p[i]), "%s/%s", dir, name);
    snprintf(text, sizeof(text), "FAKE\n%s\n", fields);
    if (!write_file(p[i], text, strlen(text))) exit(2);
    return p[i];
}
static bool wait_state(player_state s, int ms)
{
    for (uint64_t end = now_ms() + (uint64_t)ms; now_ms() < end; usleep(2000))
        if (player_get().state == s) return true;
    printf("  keadaan %d, menunggu %d\n", player_get().state, s);
    return false;
}
static void rest(int ms) { usleep((useconds_t)ms * 1000); }
static bool near(int a, int b, int by) { return abs(a - b) <= by; }

static void part_basic(void)
{
    const char *a = song("a.flac", "ms=200000"), *b = song("b.flac", "ms=1200\nrate=44100");
    unsigned int serial = player_play(a, 0, false);
    CHECK(player_get().state == PLAYER_OPENING);
    CHECK(wait_state(PLAYER_PLAYING, 1500));
    uint64_t t0 = now_ms(); int32_t p0 = player_get().position_ms;
    int32_t last = p0; bool back = false;
    while (now_ms() < t0 + 2000) { int32_t p = player_get().position_ms; back |= p < last; last = p; usleep(3000); }
    CHECK(near(last - p0, 2000, 60), "maju %d", last - p0);
    CHECK(!back);
    CHECK(near(last, (int)(hw.frames * 1000 / 48000), 40), "terdengar %lld", hw.frames * 1000 / 48000);
    CHECK(player_get().serial == serial && player_get().duration_ms == 200000 && hw.underruns == 0);
    /* Pause ten times: nothing lost, nothing repeated. */
    for (int i = 0; i < 10; ++i) {
        player_pause(true); CHECK(wait_state(PLAYER_PAUSED, 700));
        int32_t at = player_get().position_ms; rest(60); CHECK(player_get().position_ms == at);
        player_pause(false); CHECK(wait_state(PLAYER_PLAYING, 700)); rest(130);
    }
    /* The DAC plays on between "where are you" and "stop", so each pause may repeat a few samples (10 is 0.2 ms). */
    int lost = 0, again = 0;
    for (long long i = 1; i < hw.frames && i < hw.heard_room; ++i) {
        int jump = hw.heard[i] - hw.heard[i - 1] - 1;
        lost += jump > 0 || jump < -10;
        again += jump < 0;
    }
    CHECK(lost == 0 && again <= 10, "hilang %d, terulang %d", lost, again);
    /* Seek, also while paused and past the end. */
    player_seek(100000); rest(250);
    CHECK(near(player_get().position_ms, 100250, 120), "%d", player_get().position_ms);
    player_pause(true); wait_state(PLAYER_PAUSED, 700);
    player_seek(50000); CHECK(player_get().position_ms == 50000); rest(150);
    CHECK(player_get().state == PLAYER_PAUSED && player_get().position_ms == 50000);
    player_pause(false); rest(250); CHECK(near(player_get().position_ms, 50250, 130), "%d", player_get().position_ms);
    player_seek(999999); CHECK(wait_state(PLAYER_ENDED, 1500));
    player_seek(-5); CHECK(wait_state(PLAYER_PLAYING, 700));
    /* A short song at another rate ends by itself after its real length. */
    long long before = hw.frames; t0 = now_ms();
    player_play(b, 0, false); CHECK(wait_state(PLAYER_ENDED, 3000));
    CHECK(near((int)(now_ms() - t0), 1200, 200), "%d ms", (int)(now_ms() - t0));
    CHECK(near((int)(hw.frames - before), 52920, 2 * 2048), "%lld", hw.frames - before);
}
static void part_bad(void)
{
    const char *a = song("a.flac", "ms=200000"), *cut = song("cut.flac", "ms=200000\ncut=700"), *zero = song("nol.flac", "ms=0");
    player_play("/tidak/ada.flac", 0, false); CHECK(wait_state(PLAYER_BAD_FILE, 700));
    player_pause(true); player_pause(false); player_seek(5000); rest(50); CHECK(player_get().state == PLAYER_BAD_FILE);
    player_play(song("rusak.flac", "broken=1"), 0, false); CHECK(wait_state(PLAYER_BAD_FILE, 700));
    player_play(song("laju.flac", "rate=12345\nms=9000"), 0, false); CHECK(wait_state(PLAYER_BAD_FILE, 700));
    player_play(zero, 0, false); CHECK(wait_state(PLAYER_BAD_FILE, 1500));
    player_play(cut, 0, false); CHECK(wait_state(PLAYER_ENDED, 2500)); /* cut-off file moves on instead of hanging */
    player_play(a, 500000, false); CHECK(wait_state(PLAYER_PLAYING, 1500)); CHECK(player_get().position_ms < 1000);
    /* DAC trouble: one failure is hidden, lasting trouble is shown, then it recovers. */
    hw.write_fails = 1; rest(300); CHECK(player_get().state == PLAYER_PLAYING);
    hw.write_fails = 1000; CHECK(wait_state(PLAYER_BAD_AUDIO, 1500)); hw.write_fails = 0;
    player_play(a, 3000, false); CHECK(wait_state(PLAYER_PLAYING, 1500));
    hw.pcm_open_fails = 1000; player_play(song("c.flac", "ms=90000\nrate=96000"), 0, false); CHECK(wait_state(PLAYER_BAD_AUDIO, 1500));
    hw.pcm_open_fails = 0; hw.dac_open_fails = 1; player_play(a, 0, false); CHECK(wait_state(PLAYER_PLAYING, 1500));
    hw.max_period = 1000; player_play(song("d.flac", "ms=90000\nrate=44100"), 0, false);
    CHECK(wait_state(PLAYER_PLAYING, 1500)); rest(300); CHECK(player_get().position_ms > 200 && hw.underruns < 3, "%d", hw.underruns);
}
static void part_storm(void)
{
    const char *s[] = {song("a.flac", "ms=200000"), song("b.flac", "ms=100000\nrate=44100"), song("r.flac", "broken=1")};
    srand(11); unsigned int serial = 0;
    for (int i = 0; i < 1500; ++i) {
        switch (rand() % 5) {
        case 0: serial = player_play(s[rand() % 3], rand() % 90000, rand() % 2); break;
        case 1: player_pause(rand() % 2); break;
        case 2: player_seek(rand() % 300000 - 1000); break;
        default: usleep((useconds_t)(rand() % 8000));
        }
    }
    serial = player_play(s[0], 7000, false); CHECK(wait_state(PLAYER_PLAYING, 2000)); rest(300);
    CHECK(player_get().serial == serial && near(player_get().position_ms, 7300, 200), "%d", player_get().position_ms);
    /* News about an old song must never show up under a newer request. */
    const char *tiny = song("t.flac", "ms=30"); int wrong = 0;
    for (int i = 0; i < 40; ++i) {
        player_play(tiny, 0, false); usleep((useconds_t)(20000 + rand() % 60000));
        unsigned int now = player_play(s[0], 0, true); rest(4);
        player_status p = player_get(); wrong += p.serial != now || p.state == PLAYER_ENDED || p.duration_ms == 30;
    }
    CHECK(wrong == 0, "%d", wrong);
}
static void part_units(void)
{
    const char *a = song("a.flac", "ms=200000"), *up = song("u.flac", "ms=60000\nrate=22050"), *loud = song("k.flac", "ms=60000\ngain=6");
    const char *want = getenv("FAKE_SEEK");
    player_play(a, 90000, false); CHECK(wait_state(PLAYER_PLAYING, 4000));
    seek_unit u = decoder_seek_unit();
    CHECK(u == (!want ? SEEK_SECONDS : !strcmp(want, "ms") ? SEEK_MILLISECONDS : SEEK_NONE), "%d", u);
    rest(200); CHECK(near(hw.heard[1000], 90 * 48000 + 1000, want && !strcmp(want, "none") ? 2048 : 10), "%d", hw.heard[1000]);
    long long from = hw.frames; player_seek(30000); rest(400); CHECK(near(player_get().position_ms, 30300, 200), "%d", player_get().position_ms);
    CHECK(hw.frames > from);
    player_play(up, 0, false); CHECK(wait_state(PLAYER_PLAYING, 1500)); rest(500);
    CHECK(near(player_get().position_ms, 500, 120), "%d", player_get().position_ms);
    player_play(loud, 0, false); CHECK(wait_state(PLAYER_PLAYING, 1500)); rest(100); /* no peak known: never louder than the file */
    CHECK(player_get().state == PLAYER_PLAYING);
}
static void part_sleep(void)
{
    const char *a = song("a.flac", "ms=200000");
    player_play(a, 5000, false); wait_state(PLAYER_PLAYING, 1500); rest(300);
    CHECK(hw.dac_powered == 1);
    player_pause(true); wait_state(PLAYER_PAUSED, 700); int32_t at = player_get().position_ms;
    rest(3500); CHECK(hw.dac_powered == 0);
    player_seek(8000); rest(100); CHECK(hw.dac_powered == 0 && player_get().state == PLAYER_PAUSED);
    player_pause(false); CHECK(wait_state(PLAYER_PLAYING, 1500)); rest(200); CHECK(hw.dac_powered == 1 && near(player_get().position_ms, 8200, 150));
    CHECK(at > 5200);
    player_pause(true); wait_state(PLAYER_PAUSED, 700); rest(3500); CHECK(hw.dac_powered == 0); /* and again */
}

int main(int argc, char **argv)
{
    const char *part = argc > 1 ? argv[1] : "basic";
    hw.heard_room = 48000 * 40; hw.heard = calloc((size_t)hw.heard_room, sizeof(int));
    if (!mkdtemp(dir) || !decoder_init() || !player_start(NULL)) return 2;
    if (!strcmp(part, "basic")) part_basic();
    else if (!strcmp(part, "bad")) part_bad();
    else if (!strcmp(part, "storm")) part_storm();
    else if (!strcmp(part, "units")) part_units();
    else part_sleep();
    player_stop(); decoder_shutdown();
    CHECK(hw.dac_powered == 0);
    free(hw.heard);
    char cmd[100]; snprintf(cmd, sizeof(cmd), "rm -rf '%s'", dir); if (system(cmd)) return 2;
    char name[40]; snprintf(name, sizeof(name), "pemutar %s", part);
    return CHECK_DONE(name);
}
