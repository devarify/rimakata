#include "store.h"

#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "eq.h"
#include "util.h"

static char folder[512];
static saved_state last_saved;
static bool have_last;

/* A number for each of the songs it was last set for, without their names. */
typedef struct {
    uint64_t song;
    int ms;
} entry;
typedef struct {
    const char *file;
    int low, high, most, count;
    entry *list;
} table;
static entry shift_list[2000], place_list[100], sound_list[50];
#define SOUNDS (22 * CROSS_COUNT) /* as on the Disc, off, and 20 presets, each with any crossfeed */
static table shifts = {"geser", -10000, 10000, ARRAY_LEN(shift_list), 0, shift_list}, places = {"tempat", 0, 86400000, ARRAY_LEN(place_list), 0, place_list},
             sounds = {"suara", 1, SOUNDS, ARRAY_LEN(sound_list), 0, sound_list};

const char *store_path(const char *name, char *out, unsigned long size)
{
    snprintf(out, size, "%s/%s", folder, name);
    return out;
}

static int limit(long value, long low, long high, long otherwise)
{
    return (int)(value < low || value > high ? otherwise : value);
}

static void table_load(table *t)
{
    char path[600], *data = read_file(store_path(t->file, path, sizeof(path)), 200000, NULL);
    t->count = 0;
    for (char *row = data; row && *row && t->count < t->most;) {
        unsigned long long song;
        int ms;
        if (sscanf(row, "%llx %d", &song, &ms) == 2 && ms >= t->low && ms <= t->high && ms)
            t->list[t->count++] = (entry){song, ms};
        row = strchr(row, '\n');
        if (row)
            ++row;
    }
    free(data);
}

static int table_get(const table *t, const char *song)
{
    uint64_t key = hash_text(song);
    for (int i = 0; i < t->count; ++i)
        if (t->list[i].song == key)
            return t->list[i].ms;
    return 0;
}

/* 0 forgets the song. When there are too many, the one that wasn't set for the longest time goes. */
static void table_set(table *t, const char *song, int ms)
{
    ms = ms > t->high ? t->high : ms < t->low ? t->low : ms;
    if (ms == table_get(t, song))
        return;
    uint64_t key = hash_text(song);
    int kept = 0;
    for (int i = 0; i < t->count; ++i)
        if (t->list[i].song != key)
            t->list[kept++] = t->list[i];
    if (ms) {
        if (kept == t->most)
            memmove(t->list, t->list + 1, sizeof(entry) * (size_t)--kept);
        t->list[kept++] = (entry){key, ms};
    }
    t->count = kept;
    char *data = NULL, path[600];
    size_t length = 0;
    FILE *f = open_memstream(&data, &length);
    if (!f)
        return;
    for (int i = 0; i < t->count; ++i)
        fprintf(f, "%016llx %d\n", (unsigned long long)t->list[i].song, t->list[i].ms);
    if (fclose(f) == 0)
        write_file(store_path(t->file, path, sizeof(path)), data, length);
    free(data);
}

int store_shift(const char *song) { return table_get(&shifts, song); }
void store_set_shift(const char *song, int ms) { table_set(&shifts, song, ms); }
int store_place(const char *song) { return table_get(&places, song); }
void store_set_place(const char *song, int ms) { table_set(&places, song, ms); }

bool store_sound(const char *device, int *eq, int *cross)
{
    int n = table_get(&sounds, device) - 1;
    if (n < 0)
        return false;
    *eq = n / CROSS_COUNT - 1;
    *cross = n % CROSS_COUNT;
    return true;
}

void store_set_sound(const char *device, int eq, int cross)
{
    table_set(&sounds, device, (eq + 1) * CROSS_COUNT + cross + 1);
}

int store_recent(recent_source *list, int max)
{
    char path[600], *data = read_file(store_path("riwayat", path, sizeof(path)), 65536, NULL), *next = NULL;
    int count = 0;
    for (char *row = data ? strtok_r(data, "\n", &next) : NULL; row && count < max; row = strtok_r(NULL, "\n", &next)) {
        char *name = strchr(row, ' ');
        long kind = strtol(row, NULL, 10);
        if (!isdigit((unsigned char)*row) || !name || kind > 99 || strlen(name + 1) >= sizeof(list[0].name))
            continue;
        memset(&list[count], 0, sizeof(list[0]));
        list[count].kind = (int)kind;
        strcpy(list[count++].name, name + 1);
    }
    free(data);
    return count;
}

void store_set_recent(const recent_source *list, int count)
{
    char *data = NULL, path[600];
    size_t length = 0;
    FILE *f = open_memstream(&data, &length);
    if (!f)
        return;
    for (int i = 0; i < count; ++i)
        if (!strchr(list[i].name, '\n')) /* a card can have even that in the name of a file */
            fprintf(f, "%d %s\n", list[i].kind, list[i].name);
    if (fclose(f) == 0)
        write_file(store_path("riwayat", path, sizeof(path)), data, length);
    free(data);
}

void store_init(const char *dir)
{
    snprintf(folder, sizeof(folder), "%s", dir);
    char path[600];
    make_dirs(store_path("lirik", path, sizeof(path)));
    have_last = false;
    table_load(&shifts);
    table_load(&places);
    table_load(&sounds);
}

saved_state store_load(void)
{
    saved_state s = {.volume = 40, .volume_before_14 = -1, .far_volume = 50, .usb_volume = 25, .eq = -1, .ears = EARS_REST | EARS_USB, .carry_on = true, .lock = true, .lock_shows = 8, .dark_after = 30, .lyrics_dark = 300, .online = true, .disc_wifi = true};
    char path[600];
    char *data = read_file(store_path("terakhir", path, sizeof(path)), 8192, NULL);
    char *next = NULL;
    for (char *row = data ? strtok_r(data, "\n", &next) : NULL; row; row = strtok_r(NULL, "\n", &next)) {
        char *value = strchr(row, '=');
        if (!value)
            continue;
        *value++ = '\0';
        long n = strtol(value, NULL, 10);
        if (!strcmp(row, "lagu") && value[0] == '/' && strlen(value) < sizeof(s.path))
            strcpy(s.path, value);
        else if (!strcmp(row, "posisi"))
            s.position_ms = limit(n, 0, 86400000, 0);
        else if (!strcmp(row, "putar"))
            s.playing = n == 1;
        else if (!strcmp(row, "lirik"))
            s.on_lyrics = n == 1;
        else if (!strcmp(row, "volume-dac"))
            s.volume = limit(n, 0, 100, 40);
        else if (!strcmp(row, "volume"))
            s.volume_before_14 = limit(n, 0, 100, -1);
        else if (!strcmp(row, "volume-bt"))
            s.far_volume = limit(n, 0, 100, 50);
        else if (!strcmp(row, "volume-usb"))
            s.usb_volume = limit(n, 0, 100, 25);
        else if (!strcmp(row, "warna"))
            s.color = limit(n, 0, THEME_COUNT - 1, 0);
        else if (!strcmp(row, "telinga"))
            s.ears = limit(n, 0, EARS_REST | EARS_USB, EARS_REST | EARS_USB);
        else if (!strcmp(row, "eq"))
            s.eq = limit(n, -1, 20, -1);
        else if (!strcmp(row, "crossfeed"))
            s.cross = limit(n, 0, CROSS_COUNT - 1, CROSS_OFF);
        else if (!strcmp(row, "bluetooth") && strlen(value) < sizeof(s.bluetooth))
            strcpy(s.bluetooth, value);
        else if (!strcmp(row, "bahasa") && strlen(value) < sizeof(s.lang))
            strcpy(s.lang, value);
        else if (!strcmp(row, "acak"))
            s.shuffle = n == 1;
        else if (!strcmp(row, "lanjut"))
            s.carry_on = n != 0;
        else if (!strcmp(row, "kunci"))
            s.lock = n != 0;
        else if (!strcmp(row, "kunci-tampil"))
            s.lock_shows = limit(n, 3, 120, 8);
        else if (!strcmp(row, "kunci-jeda"))
            s.lock_after = limit(n, 0, 60, 0);
        else if (!strcmp(row, "layar-mati"))
            s.dark_after = limit(n, 10, 3600, 30);
        else if (!strcmp(row, "layar-lirik"))
            s.lyrics_dark = n == 0 ? 0 : limit(n, 10, 3600, 300);
        else if (!strcmp(row, "latar-lirik"))
            s.lyrics_back = limit(n, 0, BACK_COUNT - 1, BACK_ALBUM);
        else if (!strcmp(row, "huruf-lirik"))
            s.lyrics_size = limit(n, 0, LYRICS_SIZES - 1, 0);
        else if (!strcmp(row, "baterai-mah"))
            s.battery_mah = limit(n, 100, 5000, 0);
        else if (!strcmp(row, "lirik-online"))
            s.online = n != 0;
        else if (!strcmp(row, "lirik-cadangan"))
            s.spare = n == 1;
        else if (!strcmp(row, "wifi-disc"))
            s.disc_wifi = n != 0;
        else if (!strcmp(row, "ulang"))
            s.repeat = limit(n, 0, 2, 0);
        else if (!strcmp(row, "sumber"))
            s.source = limit(n, 0, 99, 0);
        else if (!strcmp(row, "nama") && strlen(value) < sizeof(s.source_name))
            strcpy(s.source_name, value);
        else if (!strcmp(row, "sejak"))
            s.source_since = limit(n, 0, INT_MAX, 0);
        else if (!strcmp(row, "ke"))
            s.list_at = limit(n, 0, INT_MAX, 0);
        else if (!strcmp(row, "urutan") && sscanf(value, "%u %d %d", &s.order_seed, &s.order_first, &s.order_count) != 3)
            s.order_count = 0;
    }
    free(data);
    return s;
}

void store_save(const saved_state *s)
{
    if (have_last && !strcmp(last_saved.path, s->path) && last_saved.position_ms == s->position_ms &&
        last_saved.playing == s->playing && last_saved.on_lyrics == s->on_lyrics && last_saved.volume == s->volume && last_saved.far_volume == s->far_volume && last_saved.usb_volume == s->usb_volume && last_saved.eq == s->eq && last_saved.cross == s->cross && last_saved.color == s->color && last_saved.ears == s->ears &&
        !strcmp(last_saved.bluetooth, s->bluetooth) && !strcmp(last_saved.lang, s->lang) && last_saved.shuffle == s->shuffle && last_saved.carry_on == s->carry_on && last_saved.lock == s->lock && last_saved.lock_shows == s->lock_shows && last_saved.lock_after == s->lock_after && last_saved.dark_after == s->dark_after && last_saved.lyrics_dark == s->lyrics_dark && last_saved.lyrics_back == s->lyrics_back && last_saved.lyrics_size == s->lyrics_size && last_saved.battery_mah == s->battery_mah && last_saved.online == s->online && last_saved.spare == s->spare && last_saved.disc_wifi == s->disc_wifi && last_saved.repeat == s->repeat &&
        last_saved.source == s->source && !strcmp(last_saved.source_name, s->source_name) && last_saved.source_since == s->source_since && last_saved.order_seed == s->order_seed && last_saved.order_first == s->order_first && last_saved.order_count == s->order_count && last_saved.list_at == s->list_at)
        return;
    char data[2800], path[600];
    int n = snprintf(data, sizeof(data), "lagu=%s\nposisi=%d\nputar=%d\nlirik=%d\nvolume-dac=%d\nvolume-bt=%d\nvolume-usb=%d\nwarna=%d\ntelinga=%d\neq=%d\ncrossfeed=%d\nbluetooth=%s\nbahasa=%s\nacak=%d\nlanjut=%d\nkunci=%d\nkunci-tampil=%d\nkunci-jeda=%d\nlayar-mati=%d\nlayar-lirik=%d\nlatar-lirik=%d\nhuruf-lirik=%d\nbaterai-mah=%d\nlirik-online=%d\nlirik-cadangan=%d\nwifi-disc=%d\nulang=%d\nsumber=%d\nsejak=%d\nurutan=%u %d %d\nke=%d\nnama=%s\n", s->path,
                     (int)s->position_ms, s->playing, s->on_lyrics, s->volume, s->far_volume, s->usb_volume, s->color, s->ears, s->eq, s->cross, s->bluetooth, s->lang, s->shuffle, s->carry_on, s->lock, s->lock_shows, s->lock_after, s->dark_after, s->lyrics_dark, s->lyrics_back, s->lyrics_size, s->battery_mah, s->online, s->spare, s->disc_wifi, s->repeat, s->source,
                     s->source_since, s->order_seed, s->order_first, s->order_count, s->list_at, s->source_name);
    if (n > 0 && (size_t)n < sizeof(data) && write_file(store_path("terakhir", path, sizeof(path)), data, (size_t)n)) {
        last_saved = *s;
        have_last = true;
    }
}
