#include "ui.h"

#include <dirent.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/eventfd.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>

#include "decoder.h"
#include "disc_hw.h"
#include "draw.h"
#include "library.h"
#include "lyrics.h"
#include "player.h"
#include "power.h"
#include "audio_out.h"
#include "store.h"
#include "text.h"
#include "util.h"

typedef enum { S_SHELF, S_SONGS, S_PLAYER, S_LYRICS, S_SHIFT, S_FILES, S_BAD_LRC, S_SETTINGS, S_LANGUAGE, S_WIFI, S_KEYS, S_CHECK } screen_id;
typedef enum { FINE, BAD_SONG, NO_CARD, NO_SOUND } trouble_id;

#define PAGE_ROWS 50
#define SAVE_MS 60000
#define HOLD_MS 600
#define AHEAD 6

static ui_options opt;
static int wake_fd = -1;
static bool done;

static library *lib;
static int current = -1;       /* track that plays */
static lyrics_song song;       /* its details, valid even when the library changes */
static bool playing;           /* what the listener wants */
static unsigned int serial;
static trouble_id trouble;
static int32_t stopped_at;     /* position while there is trouble */
static int bad_in_a_row;
static uint64_t saved_at, card_checked;

static lrc *lines;
static lyrics_state lyric_state = LYR_WAITING;
static int shift;

static screen_id screen;
static bool releases_seen;
static int pick, first_row;    /* album on the shelf; first row of a long list */
static bool dirty, album_colors;
static int volume, chosen_lang = -1, system_lang = -1;
static char lang_report[2000];

/* ---- library scan ---- */

static pthread_t scan_thread;
static bool scanning, scan_started;
static atomic_bool scan_stop, scan_ready;
static atomic_int scan_found;
static library *scan_result;

static void wake(void)
{
    uint64_t one = 1;
    if (write(wake_fd, &one, sizeof(one)) < 0)
        return;
}

static void *scan_run(void *known)
{
    scan_result = library_scan(opt.music, known, &scan_found, &scan_stop);
    scan_ready = true;
    wake();
    return NULL;
}

/* ---- page and touch targets ---- */

typedef void (*action)(int);
static struct {
    lv_area_t area;
    action run;
    int arg;
    lv_obj_t *obj;
} targets[24];
static int target_count, pressed = -1;
static lv_obj_t *page, *pill, *list;
static lv_point_t from, last_point;
static double closest; /* how near the finger's path came to the middle */
static bool finger, ring_drag, touch_swallowed;
static int32_t scrub = -1;
static uint64_t last_touch, pill_until;
static int touch_x, touch_y;

static struct {
    lv_obj_t *now, *previous, *line, *next, *shift, *text, *password;
} view;
static int line_shown;

static void build(void);
static void go(int s);
static void play_index(int i, int32_t position, bool start, bool stay);
static void toggle(int unused);

static void target(lv_obj_t *obj, int x, int y, int w, int h, action run, int arg)
{
    if (target_count == (int)ARRAY_LEN(targets))
        return;
    targets[target_count].area = (lv_area_t){(lv_coord_t)x, (lv_coord_t)y, (lv_coord_t)(x + w - 1), (lv_coord_t)(y + h - 1)};
    targets[target_count].run = run;
    targets[target_count].arg = arg;
    targets[target_count++].obj = obj;
}

static lv_obj_t *button(int x, int y, int w, int h, uint32_t back, bool line, action run, int arg)
{
    lv_obj_t *o = box(page, x, y, w, h);
    lv_obj_set_style_radius(o, (lv_coord_t)(h / 2), 0);
    if (back != UINT32_MAX) {
        lv_obj_set_style_bg_color(o, rgb(back), 0);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    }
    if (line) {
        lv_obj_set_style_border_width(o, 2, 0);
        lv_obj_set_style_border_color(o, rgb(colors.accent), 0);
    }
    target(o, x, y, w, h, run, arg);
    return o;
}

static lv_obj_t *text_button(int x, int y, int w, int h, uint32_t back, bool line, uint32_t ink, const char *s, action run, int arg)
{
    lv_obj_t *o = button(x, y, w, h, back, line, run, arg), *l = words(o, 0, 0, w - 16, 1, F18B, ink, s);
    lv_obj_center(l);
    return o;
}

static void pill_show(const char *s, int ms)
{
    if (!pill) {
        pill = filled(lv_layer_top(), 105, 130, 150, 80, 40, colors.accent);
        lv_obj_center(words(pill, 0, 0, 144, 1, F40X, colors.ground, s));
    }
    lv_obj_set_style_bg_color(pill, rgb(colors.accent), 0);
    lv_obj_set_style_outline_width(pill, 5, 0); /* stands out from a row of the same colour */
    lv_obj_set_style_outline_color(pill, rgb(colors.ground), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(pill, 0), rgb(colors.ground), 0);
    set_words(lv_obj_get_child(pill, 0), s);
    pill_until = now_ms() + (uint64_t)ms;
}

static void pill_hide(void)
{
    if (pill)
        lv_obj_del(pill);
    pill = NULL;
}

static void clock_text(char *out, size_t size, int32_t ms)
{
    int s = ms / 1000;
    if (s >= 3600)
        snprintf(out, size, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    else
        snprintf(out, size, "%d:%02d", s / 60, s % 60);
}

static int32_t position(void)
{
    return trouble ? stopped_at : player_get().position_ms;
}

static bool has_ring(void)
{
    return song.duration_ms > 0 && !trouble && (screen == S_PLAYER || screen == S_LYRICS || screen == S_SHIFT);
}

static int marks_done(int32_t at)
{
    return song.duration_ms > 0 ? (int)((int64_t)at * MARKS / song.duration_ms) : -1;
}

/* ---- saving ---- */

static void save(void)
{
    saved_state s = {.key_release = releases_seen, .position_ms = position(), .playing = playing, .on_lyrics = screen == S_LYRICS || screen == S_SHIFT, .volume = volume,
                     .seek_unit = decoder_seek_unit() == SEEK_NONE ? SEEK_UNKNOWN : (int)decoder_seek_unit()};
    snprintf(s.path, sizeof(s.path), "%s", song.path);
    if (chosen_lang >= 0)
        snprintf(s.lang, sizeof(s.lang), "%s", lang_tags[chosen_lang]);
    store_save(&s);
    saved_at = now_ms();
}

/* ---- songs ---- */

static uint64_t album_id(int group)
{
    if (!lib || group < 0 || group >= lib->album_count)
        return 0;
    const track *t = &lib->tracks[lib->albums[group].first];
    uint64_t h = hash_text(t->path) ^ (uint64_t)t->mtime * 31 ^ (uint64_t)t->size;
    return h ? h : 1;
}

static int near_album(int group, int step)
{
    int n = lib ? lib->album_count : 0;
    return n ? ((group + step) % n + n) % n : 0;
}

static void want_covers(int group)
{
    static const int order[] = {0, 1, -1, 2, -2};
    cover_job jobs[5];
    int count = 0;
    for (size_t i = 0; i < ARRAY_LEN(order) && lib && lib->album_count; ++i) {
        int g = near_album(group, order[i]);
        jobs[count].id = album_id(g);
        snprintf(jobs[count++].path, sizeof(jobs[0].path), "%s", lib->tracks[lib->albums[g].first].path);
    }
    covers_want(jobs, count);
}

static void fetch_lyrics(bool online, bool again)
{
    static lyrics_song ahead[AHEAD];
    int count = 1;
    ahead[0] = song;
    for (; online && lib && current >= 0 && count < AHEAD && count < lib->track_count; ++count) {
        const track *t = &lib->tracks[(current + count) % lib->track_count];
        lyrics_song *s = &ahead[count];
        snprintf(s->path, sizeof(s->path), "%s", t->path);
        snprintf(s->title, sizeof(s->title), "%s", t->title);
        snprintf(s->artist, sizeof(s->artist), "%s", t->artist);
        snprintf(s->album, sizeof(s->album), "%s", t->album);
        s->duration_ms = t->duration_ms;
    }
    lyric_state = LYR_SEARCHING;
    lyrics_request(ahead, count, online, again);
}

static void take_lines(lrc *l)
{
    lrc_free(lines);
    lines = l;
    line_shown = -2;
    dirty = true;
}

static void play_index(int i, int32_t at, bool start, bool stay)
{
    if (!lib || i < 0 || i >= lib->track_count)
        return;
    const track *t = &lib->tracks[i];
    current = i;
    snprintf(song.path, sizeof(song.path), "%s", t->path);
    snprintf(song.title, sizeof(song.title), "%s", t->title);
    snprintf(song.artist, sizeof(song.artist), "%s", t->artist);
    snprintf(song.album, sizeof(song.album), "%s", t->album);
    song.duration_ms = t->duration_ms;
    trouble = FINE;
    playing = start;
    stopped_at = at;
    scrub = -1;
    shift = store_shift(song.path);
    serial = player_play(song.path, at, !start);
    take_lines(NULL);
    fetch_lyrics(false, false);
    if (!stay)
        screen = S_PLAYER;
    else if (screen == S_SHIFT)
        screen = S_LYRICS;
    pick = t->group;
    album_colors = true;
    save();
}

static void step_song(int by)
{
    if (lib && lib->track_count && current >= 0) {
        bool stay = screen == S_PLAYER || screen == S_LYRICS || screen == S_SHIFT;
        screen_id was = screen;
        play_index((current + by + lib->track_count) % lib->track_count, 0, true, stay);
        if (!stay) /* the shelf or settings stay open */
            screen = was;
    }
}

static void next_good(int unused)
{
    (void)unused;
    step_song(1);
}

static void toggle(int unused)
{
    (void)unused;
    if (current < 0)
        return;
    playing = !playing;
    if (trouble || player_get().state == PLAYER_ENDED)
        play_index(current, position(), playing, true);
    else
        player_pause(!playing);
    dirty = true;
    save();
}

static void retry_sound(int unused)
{
    (void)unused;
    play_index(current, stopped_at, true, true);
}

static void set_volume(int value)
{
    volume = value < 0 ? 0 : value > 100 ? 100 : value;
    ao_set_volume(volume);
    char s[8];
    snprintf(s, sizeof(s), "%d", volume);
    if (!power_screen_off())
        pill_show(s, 1200);
}

static void fail(trouble_id what)
{
    stopped_at = player_get().position_ms;
    trouble = what;
    if (what == BAD_SONG && power_screen_off() && ++bad_in_a_row <= 5 && lib && lib->track_count > 1) {
        step_song(1); /* nobody is looking: just go on */
        return;
    }
    dirty = true;
    save();
}

static void watch_player(void)
{
    player_status p = player_get();
    if (p.serial != serial || trouble || current < 0)
        return;
    if (p.duration_ms > 0 && p.duration_ms != song.duration_ms) {
        song.duration_ms = p.duration_ms;
        dirty = true;
    }
    if (p.state == PLAYER_PLAYING && p.position_ms > 3000)
        bad_in_a_row = 0;
    if (p.state == PLAYER_BAD_AUDIO)
        fail(NO_SOUND);
    if (p.state == PLAYER_BAD_FILE || p.state == PLAYER_ENDED) {
        const char *other = lib->tracks[(current + 1) % lib->track_count].path;
        if (!file_exists(song.path) && !file_exists(other))
            fail(NO_CARD);
        else if (p.state == PLAYER_BAD_FILE)
            fail(BAD_SONG);
        else
            step_song(1);
    }
}

/* ---- list rows ---- */

static void row_event(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target(e);
    action run = (action)(uintptr_t)lv_event_get_user_data(e);
    run((int)(intptr_t)lv_obj_get_user_data(o));
}

static void list_begin(const char *title)
{
    words(page, 80, 74, 200, 1, F21X, colors.ink, title);
    list = box(page, 40, 106, 280, 254);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, 6, 0);
    lv_obj_set_style_pad_left(list, 6, 0);
    lv_obj_set_style_pad_bottom(list, 100, 0); /* so the last row can reach the wide middle */
}

static lv_obj_t *row(const char *name, const char *note, bool on, action run, int arg)
{
    lv_obj_t *o = box(list, 0, 0, 268, 56);
    uint32_t ink = on ? colors.ground : colors.ink;
    lv_obj_set_style_radius(o, 18, 0);
    lv_obj_set_style_border_width(o, 2, 0);
    lv_obj_set_style_border_color(o, rgb(colors.accent), 0);
    lv_obj_set_style_bg_color(o, rgb(on ? colors.accent : colors.ink), 0);
    lv_obj_set_style_bg_opa(o, on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_opa(o, on ? LV_OPA_COVER : LV_OPA_20, LV_STATE_PRESSED);
    lv_obj_t *right = lv_label_create(o);
    lv_obj_set_style_text_font(right, font(F16), 0);
    lv_obj_set_style_text_color(right, rgb(ink), 0);
    lv_label_set_text(right, note);
    lv_obj_align(right, LV_ALIGN_RIGHT_MID, -16, 0);
    lv_point_t size;
    lv_txt_get_size(&size, note, font(F16), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    lv_obj_t *left = words(o, 0, 0, 268 - 36 - (*note ? size.x + 10 : 0), 1, F18B, ink, name);
    lv_obj_set_style_text_align(left, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(left, LV_ALIGN_LEFT_MID, 16, 0);
    if (run) {
        lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_user_data(o, (void *)(intptr_t)arg);
        lv_obj_add_event_cb(o, row_event, LV_EVENT_SHORT_CLICKED, (void *)(uintptr_t)run);
    } else
        lv_obj_set_style_opa(o, LV_OPA_60, 0);
    return o;
}

/* ---- screens ---- */

static void message(int id, const char *body, action first, action second, int arg)
{
    lv_obj_t *col = box(page, 54, 68, 252, 246);
    lv_obj_t *title = words(col, 0, 0, 252, 3, F25X, colors.ink, text(id));
    lv_obj_t *note = words(col, 0, 0, 252, 4, F18, colors.dim, body ? body : text(id + 1));
    const char *a = text(id + 2), *b = text(id + 3);
    lv_obj_update_layout(col);
    int h1 = lv_obj_get_height(title), h2 = lv_obj_get_height(note);
    int total = h1 + 8 + h2 + (*a && first ? 12 + 54 : 0) + (*b && second ? 2 + 48 : 0), y = (246 - total) / 2;
    lv_obj_set_y(title, (lv_coord_t)y);
    lv_obj_set_y(note, (lv_coord_t)(y + h1 + 8));
    y += 68 + h1 + 8 + h2 + 12;
    if (*a && first) {
        lv_point_t size;
        lv_txt_get_size(&size, a, font(F18B), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        int w = size.x + 48 < 120 ? 120 : size.x + 48 > 252 ? 252 : size.x + 48;
        text_button(180 - w / 2, y, w, 54, colors.accent, false, colors.ground, a, first, arg);
        y += 56;
    }
    if (*b && second)
        text_button(80, y, 200, 48, UINT32_MAX, false, colors.ink, b, second, arg);
    view.text = body ? note : NULL;
}

static lv_img_dsc_t art[3];

static lv_obj_t *picture(int slot, int x, int y, int size, const uint32_t *data)
{
    if (!data)
        return filled(page, x, y, size, size, size == COVER_DISC ? size / 2 : 18, lv_color_to32(lv_color_mix(rgb(colors.accent), rgb(colors.ground), 60)) & 0xFFFFFF);
    lv_img_cache_invalidate_src(&art[slot]);
    art[slot] = (lv_img_dsc_t){.header = {.cf = LV_IMG_CF_TRUE_COLOR_ALPHA, .w = (uint32_t)size & 0x7FF, .h = (uint32_t)size & 0x7FF},
                               .data_size = (uint32_t)(size * size * 4), .data = (const uint8_t *)data};
    lv_obj_t *o = lv_img_create(page);
    lv_img_set_src(o, &art[slot]);
    lv_obj_set_pos(o, (lv_coord_t)x, (lv_coord_t)y);
    return o;
}

static void back(int unused)
{
    (void)unused;
    switch (screen) {
    case S_SHIFT:
        store_set_shift(song.path, shift);
        go(S_LYRICS);
        break;
    case S_SONGS:
    case S_SETTINGS:
        go(S_SHELF);
        break;
    case S_FILES:
    case S_BAD_LRC:
        go(S_LYRICS);
        break;
    case S_LANGUAGE:
    case S_CHECK:
        go(S_SETTINGS);
        break;
    case S_KEYS:
        go(S_WIFI);
        break;
    case S_WIFI:
        lyrics_rest();
        go(lyric_state == LYR_READY || current < 0 ? S_SETTINGS : S_LYRICS);
        break;
    default:
        if (current >= 0)
            go(S_PLAYER);
    }
}

static void change_song(int by)
{
    step_song(by);
}

static void change_album(int by)
{
    pick = near_album(pick, by);
    album_colors = true;
    dirty = true;
}

static void play_album(int unused)
{
    (void)unused;
    if (current >= 0 && lib->tracks[current].group == pick && !trouble)
        go(S_PLAYER);
    else
        play_index(lib->albums[pick].first, 0, true, false);
}

static void show_shelf(void)
{
    const album *a = &lib->albums[pick];
    const track *t = &lib->tracks[a->first];
    if (lib->album_count > 1) {
        int before = near_album(pick, -1), after = near_album(pick, 1);
        const cover *l = covers_get(album_id(before)), *r = covers_get(album_id(after));
        target(picture(0, -58, 78, COVER_SIDE, l ? l->side : NULL), 0, 78, 70, COVER_SIDE, change_album, -1);
        target(picture(1, 294, 78, COVER_SIDE, r ? r->side : NULL), 290, 78, 70, COVER_SIDE, change_album, 1);
    }
    const cover *c = covers_get(album_id(pick));
    lv_obj_t *o = picture(2, 98, 58, COVER_BIG, c ? c->big : NULL);
    icon(filled(o, 50, 50, 64, 64, 32, colors.ground), LV_SYMBOL_PLAY, colors.ink);
    target(o, 98, 58, COVER_BIG, COVER_BIG, play_album, 0);
    words(page, 54, 228, 252, 1, F21X, colors.ink, *t->album ? t->album : text(T_NO_ALBUM));
    const char *artist = *t->album_artist ? t->album_artist : t->artist;
    words(page, 62, 254, 236, 1, F18, colors.dim, *artist ? artist : text(T_NO_ARTIST));
    char s[60];
    snprintf(s, sizeof(s), a->count == 1 ? text(T_SONG1) : text(T_SONGS), a->count);
    text_button(94, 284, 118, 48, UINT32_MAX, true, colors.ink, s, go, S_SONGS);
    icon(button(218, 284, 48, 48, UINT32_MAX, true, go, S_SETTINGS), LV_SYMBOL_SETTINGS, colors.ink);
}

static void play_row(int i)
{
    if (i == current && !trouble)
        go(S_PLAYER);
    else
        play_index(i, 0, true, false);
}

static void turn_page(int by)
{
    first_row += by;
    dirty = true;
}

/* Long lists come in parts, so a folder with thousands of songs opens as fast as any other. */
static int list_from(int count)
{
    if (first_row < 0 || first_row >= count)
        first_row = 0;
    if (first_row > 0)
        row(text(T_EARLIER), LV_SYMBOL_UP, false, turn_page, -PAGE_ROWS);
    return first_row;
}

static void show_songs(void)
{
    const album *a = &lib->albums[pick];
    const track *t = &lib->tracks[a->first];
    list_begin(*t->album ? t->album : text(T_NO_ALBUM));
    lv_obj_t *playing_row = NULL;
    int i = list_from(a->count);
    for (int end = i + PAGE_ROWS; i < a->count && i < end; ++i) {
        const track *s = &t[i];
        char time[20] = "";
        if (s->duration_ms > 0)
            clock_text(time, sizeof(time), s->duration_ms);
        lv_obj_t *r = row(*s->title ? s->title : text(T_NO_TITLE), time, a->first + i == current, play_row, a->first + i);
        if (a->first + i == current)
            playing_row = r;
    }
    if (i < a->count)
        row(text(T_MORE), LV_SYMBOL_DOWN, false, turn_page, PAGE_ROWS);
    if (playing_row) {
        lv_obj_update_layout(list);
        lv_obj_scroll_to_y(list, (lv_coord_t)(lv_obj_get_y(playing_row) - 62), LV_ANIM_OFF);
    }
}

static void show_player(void)
{
    const cover *c = covers_get(album_id(lib->tracks[current].group));
    lv_obj_t *o = picture(2, 105, 34, COVER_DISC, c ? c->disc : NULL);
    target(o, 105, 34, COVER_DISC, COVER_DISC, toggle, 0);
    if (!playing)
        icon(filled(o, 39, 39, 72, 72, 36, colors.ground), LV_SYMBOL_PLAY, colors.ink);
    icon(button(36, 122, 58, 58, colors.accent, false, change_song, -1), LV_SYMBOL_PREV, colors.ground);
    icon(button(266, 122, 58, 58, colors.accent, false, change_song, 1), LV_SYMBOL_NEXT, colors.ground);
    words(page, 60, 191, 240, 1, F25X, colors.ink, *song.title ? song.title : text(T_NO_TITLE));
    words(page, 60, 223, 240, 1, F18, colors.dim, *song.artist ? song.artist : text(T_NO_ARTIST));

    o = button(91, 256, 50, 50, UINT32_MAX, false, go, S_SHELF);
    for (int i = 0; i < 4; ++i) {
        lv_obj_t *s = box(o, 14 + i % 2 * 13, 14 + i / 2 * 13, 10, 10);
        lv_obj_set_style_radius(s, 2, 0);
        lv_obj_set_style_border_width(s, 2, 0);
        lv_obj_set_style_border_color(s, rgb(colors.accent), 0);
    }
    o = button(219, 256, 50, 50, UINT32_MAX, false, go, S_LYRICS);
    static const int widths[] = {22, 22, 13};
    for (int i = 0; i < 3; ++i)
        filled(o, 14, 16 + i * 8, widths[i], 3, 2, colors.accent);

    char s[20];
    clock_text(s, sizeof(s), position());
    view.now = words(page, 141, 258, 78, 1, F21X, colors.ink, s);
    clock_text(s, sizeof(s), song.duration_ms);
    words(page, 141, 282, 78, 1, F16, colors.dim, song.duration_ms > 0 ? s : "");
}

static const char *line_text(int i)
{
    return lines && i >= 0 && i < lines->count ? lines->lines[i].text : "";
}

static void rise(void *obj, int32_t v)
{
    lv_obj_set_style_translate_y(obj, (lv_coord_t)v, 0);
}

static void draw_lines(int i, bool move)
{
    bool note = !*line_text(i);
    const char *now = note ? LV_SYMBOL_AUDIO : line_text(i);
    int length = 0;
    for (const char *p = now; *p; ++p)
        length += (*p & 0xC0) != 0x80 ? ((unsigned char)*p >= 0xE3 ? 2 : 1) : 0; /* CJK letters are twice as wide */
    font_id f = length > 80 ? F18B : length > 40 ? F22X : F30X;
    int rows = length > 40 ? 5 : 3;
    set_words(view.previous, line_text(i - 1));
    set_words(view.next, line_text(i + 1));
    const lv_font_t *type = note ? &lv_font_montserrat_24 : font(f);
    char folded[1300];
    fold(folded, sizeof(folded), now, type, 268);
    now = folded;
    lv_point_t size;
    int line = lv_font_get_line_height(type);
    lv_txt_get_size(&size, now, type, 0, 0, 274, LV_TEXT_FLAG_NONE);
    int h = size.y > rows * line ? rows * line : size.y < line ? line : size.y;
    lv_obj_set_style_text_font(view.line, type, 0);
    lv_obj_set_height(view.line, (lv_coord_t)h);
    lv_label_set_text(view.line, now);
    int y = 175 - h / 2;
    lv_obj_set_y(view.line, (lv_coord_t)y);
    lv_obj_set_y(view.previous, (lv_coord_t)(y - 36));
    lv_obj_set_y(view.next, (lv_coord_t)(y + h + 12));
    if (move) {
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, view.line);
        lv_anim_set_exec_cb(&a, rise);
        lv_anim_set_values(&a, 14, 0);
        lv_anim_set_time(&a, 160);
        lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
        lv_anim_start(&a);
    }
    line_shown = i;
}

static void pick_wifi(int unused)
{
    (void)unused;
    lyrics_scan();
    go(S_WIFI);
}

static void search_again(int unused)
{
    (void)unused;
    fetch_lyrics(true, true);
    go(S_LYRICS);
}

static void show_lyrics(void)
{
    if (lines) {
        view.previous = words(page, 67, 90, 226, 1, F18, colors.dim, "");
        view.line = words(page, 43, 150, 274, 1, F30X, colors.ink, "");
        view.next = words(page, 67, 220, 226, 1, F18, colors.dim, "");
        draw_lines(lrc_index(lines, position() - shift), false);
        text_button(100, 276, 160, 48, UINT32_MAX, false, colors.ink, text(T_ADJUST), go, S_SHIFT);
        return;
    }
    switch (lyric_state) {
    case LYR_CONNECTING: message(M_CONNECTING, NULL, NULL, NULL, 0); break;
    case LYR_OFFLINE: message(M_OFFLINE, NULL, pick_wifi, go, S_FILES); break;
    case LYR_WIFI_FAILED: message(M_WIFI_FAILED, NULL, pick_wifi, go, S_FILES); break;
    case LYR_NOT_FOUND: message(M_NOT_FOUND, NULL, go, search_again, S_FILES); break;
    case LYR_SERVER: message(M_SERVER, NULL, search_again, go, S_FILES); break;
    default: message(M_SEARCHING, NULL, NULL, NULL, 0);
    }
}

static void shift_text(char *out, size_t size)
{
    int a = abs(shift);
    snprintf(out, size, "%s%d%c%d", shift > 0 ? "+" : shift < 0 ? "−" : "", a / 1000, text_lang() == LANG_ID ? ',' : '.', a % 1000 / 100);
}

static void move_shift(int by)
{
    shift += by;
    shift = shift > 10000 ? 10000 : shift < -10000 ? -10000 : shift;
    char s[20];
    shift_text(s, sizeof(s));
    set_words(view.shift, s);
}

static void show_shift(void)
{
    line_shown = lrc_index(lines, position() - shift);
    view.line = words(page, 70, 58, 220, 2, F18, colors.dim, line_text(line_shown));
    lv_obj_set_height(view.line, (lv_coord_t)(lv_font_get_line_height(font(F18)) * 2));
    lv_obj_center(words(button(36, 126, 72, 72, colors.accent, false, move_shift, -500), 0, 0, 72, 1, F40X, colors.ground, "−"));
    lv_obj_center(words(button(252, 126, 72, 72, colors.accent, false, move_shift, 500), 0, 0, 72, 1, F40X, colors.ground, "+"));
    char s[20];
    shift_text(s, sizeof(s));
    view.shift = words(page, 110, 124, 140, 1, F40X, colors.ink, s);
    words(page, 110, 174, 140, 1, F18, colors.dim, text(T_SECONDS));
    text_button(100, 236, 160, 56, UINT32_MAX, true, colors.ink, text(T_DONE), back, 0);
}

/* ---- lyric files on the card ---- */

static struct {
    char *path;
    bool match;
} files[150];
static int file_count;

static void find_files(const char *dir, int depth, uint64_t end)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    while (d && (e = readdir(d)) && file_count < (int)ARRAY_LEN(files) && now_ms() < end) {
        char path[1024];
        struct stat st;
        if (e->d_name[0] == '.' || (size_t)snprintf(path, sizeof(path), "%s/%s", dir, e->d_name) >= sizeof(path) || lstat(path, &st))
            continue;
        if (S_ISDIR(st.st_mode) && depth > 0)
            find_files(path, depth - 1, end);
        if (!S_ISREG(st.st_mode) || !has_ext(path, "lrc"))
            continue;
        bool twice = false;
        for (int i = 0; i < file_count; ++i)
            twice |= !strcmp(files[i].path, path);
        if (twice)
            continue;
        char stem[1024], name[300];
        path_stem(stem, sizeof(stem), path);
        text_clean(name, sizeof(name), path_name(stem));
        char *title = strstr(name, " - ");
        bool match = lyrics_same(name, song.title) || (title && lyrics_same(title + 3, song.title));
        int at = file_count++;
        for (; match && at > 0 && !files[at - 1].match; --at)
            files[at] = files[at - 1];
        files[at].path = text_dup(path);
        files[at].match = match;
    }
    if (d)
        closedir(d);
}

static void list_files(void)
{
    char dir[1024];
    while (file_count)
        free(files[--file_count].path);
    path_dir(dir, sizeof(dir), song.path);
    uint64_t end = now_ms() + 1200; /* a huge card must not freeze the screen */
    find_files(dir, 0, end);
    find_files(opt.music, 4, end);
}

static void use_file(int i)
{
    lrc *l = lyrics_choose(song.path, files[i].path);
    if (l) {
        lyric_state = LYR_READY;
        take_lines(l);
        go(S_LYRICS);
    } else
        go(S_BAD_LRC);
}

static void show_files(void)
{
    if (!file_count) {
        message(M_NO_FILES, NULL, go, NULL, S_LYRICS);
        return;
    }
    list_begin(text(T_PICK_FILE));
    for (int i = 0; i < file_count; ++i) {
        char name[300];
        text_clean(name, sizeof(name), path_name(files[i].path));
        row(name, files[i].match ? text(T_MATCH) : "", false, use_file, i);
    }
}

/* ---- Wi-Fi ---- */

static wifi_net nets[32];
static int net_count;
static wifi_net joining;
static char password[64];
static int key_page;

static void joined(void)
{
    if (current < 0) {
        go(S_SETTINGS);
        return;
    }
    if (lines)
        go(S_LYRICS);
    else
        search_again(0);
}

static void join_net(int i)
{
    joining = nets[i];
    password[0] = '\0';
    key_page = 0;
    if (joining.open ? lyrics_join(joining.hex, "") : joining.saved && lyric_state != LYR_WIFI_FAILED && lyrics_join(joining.hex, NULL))
        joined();
    else
        go(S_KEYS);
}

static void show_wifi(void)
{
    scan_state s = lyrics_scan_result(nets, ARRAY_LEN(nets), &net_count);
    if (s == SCAN_BUSY) {
        message(M_FINDING_WIFI, NULL, NULL, NULL, 0);
        return;
    }
    if (s != SCAN_DONE || !net_count) {
        message(M_NO_WIFI_NEAR, NULL, pick_wifi, NULL, 0);
        return;
    }
    list_begin(text(T_PICK_WIFI));
    for (int i = 0; i < net_count; ++i)
        row(nets[i].name, nets[i].saved ? text(T_SAVED) : !nets[i].usable ? text(T_UNSUPPORTED) : nets[i].signal < -75 ? text(T_WEAK) : nets[i].open ? text(T_OPEN) : "",
            false, nets[i].usable ? join_net : NULL, i);
    row(text(T_RESCAN), LV_SYMBOL_REFRESH, false, pick_wifi, 0);
}

static void type_key(lv_event_t *e)
{
    lv_obj_t *m = lv_event_get_target(e);
    const char *s = lv_btnmatrix_get_btn_text(m, lv_btnmatrix_get_selected_btn(m));
    size_t n = strlen(password);
    if (!s || !strcmp(s, " "))
        return;
    if (!strcmp(s, LV_SYMBOL_BACKSPACE)) {
        if (n)
            password[n - 1] = '\0';
    } else if (!strcmp(s, LV_SYMBOL_UP)) {
        key_page = key_page == 0 ? 1 : key_page == 1 ? 0 : key_page == 2 ? 3 : 2;
        dirty = true;
    } else if (n + 1 < sizeof(password)) {
        password[n] = !strcmp(s, "##") ? '#' : *s;
        password[n + 1] = '\0';
    }
    set_words(view.password, password);
}

static void key_symbols(int unused)
{
    (void)unused;
    key_page = key_page < 2 ? 2 : 0;
    dirty = true;
}

static void key_space(int unused)
{
    (void)unused;
    size_t n = strlen(password);
    if (n + 1 < sizeof(password)) {
        memcpy(password + n, " ", 2);
        set_words(view.password, password);
    }
}

static void key_done(int unused)
{
    (void)unused;
    if (strlen(password) >= 8 && lyrics_join(joining.hex, password)) {
        memset(password, 0, sizeof(password));
        joined();
    } else
        set_words(view.text, text(T_SHORT_PASSWORD));
}

static void show_keys(void)
{
    static const char *const pages[4][32] = {
        {"a", "b", "c", "d", "e", "f", "g", "\n", "h", "i", "j", "k", "l", "m", "n", "\n", "o", "p", "q", "r", "s", "t", "u", "\n", "v", "w", "x", "y", "z", LV_SYMBOL_UP, LV_SYMBOL_BACKSPACE, ""},
        {"A", "B", "C", "D", "E", "F", "G", "\n", "H", "I", "J", "K", "L", "M", "N", "\n", "O", "P", "Q", "R", "S", "T", "U", "\n", "V", "W", "X", "Y", "Z", LV_SYMBOL_UP, LV_SYMBOL_BACKSPACE, ""},
        {"1", "2", "3", "4", "5", "6", "7", "\n", "8", "9", "0", ".", "-", "_", "@", "\n", "!", "##", "$", "%", "&", "*", "+", "\n", "=", "?", ",", "/", "'", LV_SYMBOL_UP, LV_SYMBOL_BACKSPACE, ""},
        {"(", ")", "[", "]", "{", "}", "<", "\n", ">", ":", ";", "\"", "`", "~", "^", "\n", "|", "\\", " ", " ", " ", " ", " ", "\n", " ", " ", " ", " ", " ", LV_SYMBOL_UP, LV_SYMBOL_BACKSPACE, ""},
    };
    view.text = words(page, 90, 26, 180, 1, F16, colors.dim, *password ? joining.name : text(T_PASSWORD));
    view.password = words(page, 66, 48, 228, 1, F21X, colors.ink, password);
    lv_obj_t *m = lv_btnmatrix_create(page);
    lv_obj_remove_style_all(m);
    lv_btnmatrix_set_map(m, (const char **)pages[key_page]);
    lv_obj_set_pos(m, 38, 80);
    lv_obj_set_size(m, 284, 184);
    lv_btnmatrix_set_btn_ctrl_all(m, LV_BTNMATRIX_CTRL_NO_REPEAT | LV_BTNMATRIX_CTRL_CLICK_TRIG);
    lv_obj_set_style_pad_gap(m, 2, 0);
    lv_obj_set_style_text_font(m, font(F22X), LV_PART_ITEMS);
    lv_obj_set_style_text_color(m, rgb(colors.ink), LV_PART_ITEMS);
    lv_obj_set_style_radius(m, 12, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(m, rgb(colors.ink), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(m, 26, LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(m, LV_OPA_50, LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_add_event_cb(m, type_key, LV_EVENT_VALUE_CHANGED, NULL);
    text_button(70, 270, 64, 48, UINT32_MAX, true, colors.ink, key_page < 2 ? "123" : "abc", key_symbols, 0);
    text_button(138, 270, 42, 48, UINT32_MAX, true, colors.ink, "␣", key_space, 0);
    lv_obj_t *space = lv_obj_get_child(targets[target_count - 1].obj, 0);
    lv_obj_add_flag(space, LV_OBJ_FLAG_HIDDEN);
    filled(targets[target_count - 1].obj, 9, 26, 20, 3, 1, colors.ink);
    text_button(184, 270, 112, 48, colors.accent, false, colors.ground, text(T_JOIN), key_done, 0);
}

/* ---- settings ---- */

static void leave(int unused)
{
    (void)unused;
    done = true;
}

static void show_settings(void)
{
    list_begin(text(T_SETTINGS));
    row(text(T_LANGUAGE), chosen_lang < 0 ? text(T_FOLLOW) : lang_names[chosen_lang], false, go, S_LANGUAGE);
    row("Wi-Fi", LV_SYMBOL_WIFI, false, pick_wifi, 0);
    row(text(T_CHECK), "", false, go, S_CHECK);
    row(text(T_EXIT), "", false, leave, 0);
}

static void use_lang(int i)
{
    chosen_lang = i;
    text_set(i >= 0 ? (language)i : system_lang >= 0 ? (language)system_lang : LANG_EN);
    save();
    go(S_SETTINGS);
}

static void show_language(void)
{
    list_begin(text(T_LANGUAGE));
    row(text(T_FOLLOW), "", chosen_lang < 0, use_lang, -1);
    for (int i = 0; i < LANG_COUNT; ++i)
        row(lang_names[i], "", chosen_lang == i, use_lang, i);
}

static struct {
    uint32_t at;
    unsigned int code;
    int value;
} key_log[40];
static int key_logged;

static void check_text(char *out, size_t size)
{
    int volts = 0, warm = 0;
    disc_hw_battery_voltage_uv(&volts);
    disc_hw_battery_temperature_decic(&warm);
    static const char *const units[] = {"?", "s", "ms", "-"};
    char key[60] = "-";
    if (key_logged)
        snprintf(key, sizeof(key), "%u / %d", key_log[(key_logged - 1) % 40].code, key_log[(key_logged - 1) % 40].value);
    snprintf(out, size, "Key %s\nTouch %d, %d\nSeek %s   Audio %u\n%d.%02d V   %d °C\nRimakata %s", key, touch_x, touch_y, units[decoder_seek_unit()],
             ao_buffer(), volts / 1000000, volts % 1000000 / 10000, warm / 10, RK_VERSION);
}

static void copy_file(FILE *f, const char *title, const char *path)
{
    char data[1500];
    FILE *in = fopen(path, "r");
    size_t n = in ? fread(data, 1, sizeof(data) - 1, in) : 0;
    if (in)
        fclose(in);
    data[n] = '\0';
    fprintf(f, "\n[%s]\n%s\n", title, n ? data : "-");
}

/* For fixing what could only be guessed without the device. Holds no network names or passwords. */
static void write_report(int unused)
{
    (void)unused;
    char path[700], s[300], *data = NULL;
    size_t length = 0;
    FILE *f = open_memstream(&data, &length);
    if (!f)
        return;
    check_text(s, sizeof(s));
    fprintf(f, "Rimakata\n\n%s\n\n[keys: ms code value]\n", s);
    for (int i = key_logged > 40 ? key_logged - 40 : 0; i < key_logged; ++i)
        fprintf(f, "%u %u %d\n", key_log[i % 40].at, key_log[i % 40].code, key_log[i % 40].value);
    fprintf(f, "\n[language settings seen]\n%s\nresult: %s\n", lang_report, system_lang < 0 ? "-" : lang_tags[system_lang]);
    player_status p = player_get();
    track_info info;
    if (current >= 0 && decoder_info(song.path, &info, false))
        fprintf(f, "\n[song]\nrate %d channels %d length %d ms, state %d at %d ms, size %lld\n", info.rate, info.channels, (int)info.duration_ms, (int)p.state,
                (int)p.position_ms, lib ? (long long)lib->tracks[current].size : 0);
    fprintf(f, "\n[library]\n%d songs, %d albums\n", lib ? lib->track_count : 0, lib ? lib->album_count : 0);
    static const char *const tools[] = {"/usr/share/udhcpc/default.script", "/usr/project/config/fonts/SourceHanSans-Regular.ttc", "/usr/lib/libfiio_decoder.so"};
    fprintf(f, "\n[files]\n");
    for (size_t i = 0; i < ARRAY_LEN(tools); ++i)
        fprintf(f, "%s: %s\n", tools[i], file_exists(tools[i]) ? "yes" : "no");
    fprintf(f, "font in use: %s\n", file_exists(opt.cjk_font) ? "yes" : "no");
    struct utsname u;
    if (uname(&u) == 0)
        fprintf(f, "\n[system]\n%s %s %s\n", u.sysname, u.release, u.machine);
    copy_file(f, "os-release", "/etc/os-release");
    copy_file(f, "memory", "/proc/meminfo");
    snprintf(path, sizeof(path), "%s/laporan.txt", opt.app);
    bool ok = fclose(f) == 0 && write_file(path, data, length);
    free(data);
    set_words(view.shift, text(ok ? T_REPORT_SAVED : T_REPORT_FAILED));
}

static void show_check(void)
{
    char s[300];
    check_text(s, sizeof(s));
    view.shift = words(page, 60, 78, 240, 2, F18, colors.dim, text(T_PRESS_KEYS));
    view.text = words(page, 40, 124, 280, 0, F18B, colors.ink, s);
    text_button(80, 264, 200, 50, colors.accent, false, colors.ground, text(T_SAVE_REPORT), write_report, 0);
}

/* ---- navigation ---- */

static void go(int s)
{
    if (screen == S_SHIFT && s != S_SHIFT && song.path[0])
        store_set_shift(song.path, shift);
    screen = (screen_id)s;
    first_row = 0;
    if (s == S_SHELF && current >= 0 && lib)
        pick = lib->tracks[current].group;
    if (s == S_SONGS && current >= 0 && lib && lib->tracks[current].group == pick)
        first_row = (current - lib->albums[pick].first) / PAGE_ROWS * PAGE_ROWS;
    if (s == S_FILES)
        list_files();
    if (s == S_LYRICS && !lines && lyric_state == LYR_WAITING)
        fetch_lyrics(true, false);
    album_colors = true;
    dirty = true;
    if (s == S_PLAYER || s == S_LYRICS)
        save();
}

static void update_colors(void)
{
    int group = screen == S_SHELF || screen == S_SONGS ? pick : current >= 0 && lib ? lib->tracks[current].group : pick;
    if (!lib || !lib->album_count)
        return;
    want_covers(group);
    const cover *c = covers_get(album_id(group));
    if (c) /* until then the last album's colours stay, which looks calmer than a flash */
        colors = c->colors;
}

static void build(void)
{
    dirty = false;
    lv_obj_clean(page);
    memset(&view, 0, sizeof(view));
    list = NULL;
    target_count = 0;
    pressed = -1;
    for (int i = 0; i < 3; ++i)
        lv_img_cache_invalidate_src(&art[i]);
    if (album_colors)
        update_colors();
    lv_obj_set_style_bg_color(page, rgb(colors.ground), 0);
    lv_obj_invalidate(page);

    bool music = lib && lib->track_count > 0, setup = screen >= S_SETTINGS;
    if (!music && !setup) {
        if (scanning) {
            char s[80];
            snprintf(s, sizeof(s), text(M_READING + 1), (int)scan_found);
            message(M_READING, s, NULL, NULL, 0);
        } else
            message(M_EMPTY, NULL, leave, NULL, 0);
        return;
    }
    if (current < 0 && screen >= S_PLAYER && screen < S_SETTINGS)
        screen = S_SHELF;
    if (screen == S_SHIFT && !lines)
        screen = S_LYRICS;
    if (has_ring()) {
        static bool longer[MARKS];
        memset(longer, 0, sizeof(longer));
        for (int i = 0; lines && i < lines->count; ++i) {
            int64_t at = lines->lines[i].at_ms + shift;
            if (at >= 0 && at < song.duration_ms && *lines->lines[i].text)
                longer[at * MARKS / song.duration_ms] = true;
        }
        ring_create(page);
        ring_set(longer, marks_done(position()));
    }
    if (trouble && screen >= S_PLAYER && screen <= S_SHIFT) {
        char time[20], s[160];
        clock_text(time, sizeof(time), stopped_at);
        snprintf(s, sizeof(s), text(M_CARD + 1), time);
        if (trouble == BAD_SONG)
            message(M_BAD_SONG, NULL, next_good, NULL, 0);
        else if (trouble == NO_CARD)
            message(M_CARD, s, NULL, NULL, 0);
        else
            message(M_SOUND, NULL, retry_sound, NULL, 0);
        icon(button(156, 8, 48, 48, UINT32_MAX, false, go, S_SHELF), LV_SYMBOL_LIST, colors.ink);
        return;
    }
    bool arrow = screen != S_PLAYER && screen != S_SHIFT && screen != S_KEYS && !(screen == S_SHELF && current < 0);
    switch (screen) {
    case S_SHELF: show_shelf(); break;
    case S_SONGS: show_songs(); break;
    case S_PLAYER: show_player(); break;
    case S_LYRICS: show_lyrics(); break;
    case S_SHIFT: show_shift(); break;
    case S_FILES: show_files(); break;
    case S_BAD_LRC: message(M_BAD_LRC, NULL, go, NULL, S_FILES); break;
    case S_SETTINGS: show_settings(); break;
    case S_LANGUAGE: show_language(); break;
    case S_WIFI: show_wifi(); break;
    case S_KEYS: show_keys(); break;
    case S_CHECK: show_check(); break;
    }
    if (arrow)
        icon(button(144, screen == S_SHELF ? 6 : 26, 72, 46, UINT32_MAX, false, back, 0), LV_SYMBOL_DOWN, colors.ink);
    if (screen == S_KEYS)
        icon(button(150, 316, 60, 42, UINT32_MAX, false, back, 0), LV_SYMBOL_CLOSE, colors.ink);
}

/* ---- finger ---- */

static double radius(lv_point_t p)
{
    return hypot(p.x - 179.5, p.y - 179.5);
}

static int32_t ring_position(lv_point_t p)
{
    double turn = atan2(p.x - 179.5, 179.5 - p.y) / (2 * M_PI);
    return (int32_t)((turn < 0 ? turn + 1 : turn) * song.duration_ms);
}

static void follow(lv_point_t p)
{
    double dx = p.x - last_point.x, dy = p.y - last_point.y, square = dx * dx + dy * dy;
    double k = square > 0 ? -((last_point.x - 179.5) * dx + (last_point.y - 179.5) * dy) / square : 0;
    k = k < 0 ? 0 : k > 1 ? 1 : k;
    double near = hypot(last_point.x - 179.5 + dx * k, last_point.y - 179.5 + dy * k);
    closest = near < closest ? near : closest;
    last_point = p;
}

static void swipe(int dx, int dy)
{
    if (list || screen == S_KEYS)
        return;
    if (abs(dx) > abs(dy)) {
        if (screen == S_SHELF && lib && lib->album_count)
            change_album(dx < 0 ? 1 : -1);
        else if ((screen == S_PLAYER || screen == S_LYRICS) && !trouble)
            step_song(dx < 0 ? 1 : -1);
    } else if (dy < 0) {
        if (screen == S_PLAYER && !trouble)
            go(S_LYRICS);
    } else if (screen == S_PLAYER)
        go(S_SHELF);
    else
        back(0);
}

static void lift(int i, bool down)
{
    if (i >= 0 && targets[i].obj)
        lv_obj_set_style_opa(targets[i].obj, down ? LV_OPA_60 : LV_OPA_COVER, 0);
}

static void page_event(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *indev = lv_indev_get_act();
    if (!indev || (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING && code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST))
        return;
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    if (code == LV_EVENT_PRESSED) {
        from = last_point = p;
        closest = radius(p);
        finger = true;
        scrub = -1;
        ring_drag = has_ring() && radius(p) > 148;
        pressed = -1;
        for (int i = target_count - 1; i >= 0 && pressed < 0 && !ring_drag; --i)
            if (p.x >= targets[i].area.x1 && p.x <= targets[i].area.x2 && p.y >= targets[i].area.y1 && p.y <= targets[i].area.y2)
                pressed = i;
        lift(pressed, true);
    }
    if (!finger)
        return;
    follow(p);
    double moved = hypot(p.x - from.x, p.y - from.y);
    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) {
        if (ring_drag && closest < 130)
            ring_drag = false; /* it crosses the middle, so it is a swipe */
        scrub = ring_drag && has_ring() ? ring_position(p) : -1;
        if (scrub >= 0) {
            char s[20];
            clock_text(s, sizeof(s), scrub);
            pill_show(s, 60000);
        } else if (!ring_drag && code == LV_EVENT_PRESSING && pill_until > now_ms() + 2000)
            pill_hide();
        if (pressed >= 0 && moved > 40)
            lift(pressed, false);
        return;
    }
    finger = false;
    if (pill_until > now_ms() + 2000)
        pill_hide();
    int hit = pressed;
    lift(pressed, false);
    pressed = -1;
    if (code == LV_EVENT_PRESS_LOST) {
        scrub = -1;
        return;
    }
    scrub = -1;
    /* A path that stays on the edge moves the song; one that crosses the middle is a swipe. */
    if (has_ring() && radius(from) > 148 && closest > 130) {
        if (radius(p) < 200) {
            int32_t at = ring_position(p);
            player_seek(at);
            ring_progress(marks_done(at));
            stopped_at = at;
        }
    } else if (moved > 40)
        swipe(p.x - from.x, p.y - from.y);
    else if (hit >= 0)
        targets[hit].run(targets[hit].arg);
}

bool ui_touch(bool down, int x, int y)
{
    static bool was_down;
    if (down) {
        bool lit = power_touch();
        if (!was_down)
            touch_swallowed = !lit;
        last_touch = now_ms();
        touch_x = x;
        touch_y = y;
    } else
        touch_swallowed = touch_swallowed && was_down;
    was_down = down;
    return !touch_swallowed;
}

/* ---- buttons on the side ---- */

static struct {
    uint64_t since; /* 0: not held */
    bool used;
} held[5];
static uint64_t last_skip;

static void skip(int key)
{
    if (now_ms() - last_skip < 400)
        return;
    last_skip = now_ms();
    step_song(key == DISC_HW_KEY_VOLUME_UP ? -1 : 1);
}

/* Which codes mean a long press isn't documented. Both ways are covered: the hold is timed here, and the
 * second group of codes (262 and up) counts as a hold the firmware noticed itself. */
void ui_key(unsigned int code, int value)
{
    disc_hw_key key = disc_hw_key_from_code(code);
    key_log[key_logged % 40].at = (uint32_t)now_ms();
    key_log[key_logged % 40].code = code;
    key_log[key_logged++ % 40].value = value;
    if (value == 2 || (unsigned int)key > DISC_HW_KEY_VOLUME_UP)
        return;
    bool volume_key = key == DISC_HW_KEY_VOLUME_UP || key == DISC_HW_KEY_VOLUME_DOWN;
    if (!power_screen_off() && key != DISC_HW_KEY_POWER && value == 1)
        power_touch();
    if (screen == S_CHECK && key != DISC_HW_KEY_POWER && !power_screen_off())
        return;
    int step = key == DISC_HW_KEY_VOLUME_UP ? 5 : -5;
    if (code >= 262) {
        if (value == 1 && volume_key && !(held[key].since && held[key].used)) {
            held[key].used = true;
            skip(key);
        }
        return;
    }
    if (value == 1) {
        held[key].since = now_ms();
        held[key].used = false;
        if (key == DISC_HW_KEY_POWER)
            power_toggle();
        else if (key == DISC_HW_KEY_PLAY)
            toggle(0);
        else if (volume_key && !releases_seen) { /* until a release is seen, act at once */
            set_volume(volume + step);
            held[key].used = true;
        }
    } else {
        releases_seen = true;
        if (volume_key && held[key].since && !held[key].used)
            set_volume(volume + step);
        held[key].since = 0;
    }
}

static int watch_keys(int next)
{
    for (int key = DISC_HW_KEY_VOLUME_DOWN; key <= DISC_HW_KEY_VOLUME_UP; ++key) {
        if (!held[key].since || held[key].used || !releases_seen)
            continue;
        int left = HOLD_MS - (int)(now_ms() - held[key].since);
        if (left <= 0) {
            held[key].used = true;
            skip(key);
        } else if (left < next)
            next = left;
    }
    return next;
}

/* ---- the clockwork ---- */

static void take_scan(void)
{
    pthread_join(scan_thread, NULL);
    scan_started = scanning = scan_ready = false;
    library *fresh = scan_result;
    scan_result = NULL;
    if (!fresh)
        return;
    char path[700];
    /* An empty result while songs were known means the card is not there: keep what we have. */
    if (!fresh->track_count && lib && lib->track_count) {
        library_free(fresh);
        return;
    }
    library_save(fresh, store_path("koleksi", path, sizeof(path)));
    char *shown_album = lib && pick < lib->album_count ? text_dup(lib->tracks[lib->albums[pick].first].path) : NULL;
    library_free(lib);
    lib = fresh;
    int was = current;
    current = library_find(lib, song.path);
    if (current < 0 && was >= 0) {
        player_pause(true);
        playing = false;
        song = (lyrics_song){0};
        if (screen < S_SETTINGS)
            screen = S_SHELF;
    }
    int album_track = library_find(lib, shown_album);
    pick = album_track >= 0 ? lib->tracks[album_track].group : current >= 0 ? lib->tracks[current].group : 0;
    free(shown_album);
    album_colors = true;
    dirty = true;
}

static void watch_lyrics(void)
{
    lrc *l = NULL;
    lyrics_state s = lyrics_get(&l);
    if (l)
        take_lines(l);
    if (s != lyric_state) {
        lyric_state = s;
        if (screen == S_LYRICS)
            dirty = true;
    }
    if (screen == S_LYRICS && !lines && s == LYR_WAITING && !power_screen_off() && !trouble)
        fetch_lyrics(true, false);
    static scan_state seen;
    int n;
    scan_state now = lyrics_scan_result(nets, 0, &n);
    if (now != seen && screen == S_WIFI)
        dirty = true;
    seen = now;
}

static int refresh(int next)
{
    char s[300];
    if (view.now) {
        clock_text(s, sizeof(s), scrub >= 0 ? scrub : position());
        set_words(view.now, s);
    }
    int32_t at = position();
    if (has_ring() && scrub < 0)
        ring_progress(marks_done(at));
    if (lines && view.line && (screen == S_LYRICS || screen == S_SHIFT)) {
        int i = lrc_index(lines, at - shift);
        if (i != line_shown) {
            if (screen == S_LYRICS)
                draw_lines(i, true);
            else
                set_words(view.line, line_text(i));
            line_shown = i;
        }
        if (playing && i + 1 < lines->count) {
            int wait = lines->lines[i + 1].at_ms + shift - at + 1;
            next = wait < 1 ? 1 : wait < next ? wait : next;
        }
    }
    if (playing) {
        int second = 1001 - at % 1000;
        next = view.now && second < next ? second : next;
    }
    if (screen == S_CHECK && view.text) {
        check_text(s, sizeof(s));
        set_words(view.text, s);
        next = next < 300 ? next : 300;
    }
    if (scanning && !(lib && lib->track_count) && view.text) {
        snprintf(s, sizeof(s), text(M_READING + 1), (int)scan_found);
        set_words(view.text, s);
        next = next < 300 ? next : 300;
    }
    return next;
}

int ui_step(void)
{
    uint64_t news;
    if (read(wake_fd, &news, sizeof(news)) > 0 && album_colors)
        dirty = true; /* maybe the cover of this album arrived */
    if (scan_started && scan_ready && !finger)
        take_scan();
    watch_player();
    watch_lyrics();
    int next = watch_keys(5000);
    uint64_t now = now_ms();
    if (trouble == NO_CARD) {
        if (now - card_checked > 1500) {
            card_checked = now;
            if (file_exists(song.path))
                play_index(current, stopped_at, playing, true);
        }
        next = next < 1500 ? next : 1500;
    }
    if (playing && !trouble && now - saved_at > SAVE_MS)
        save();
    static bool dark;
    bool reading = screen == S_LYRICS && playing && lines;
    if (finger)
        power_touch();
    int light = power_update(reading ? USE_READING : playing ? USE_PLAYING : USE_PAUSED);
    next = light < next ? light : next;
    if (pill && now >= pill_until)
        pill_hide();
    if (pill && (int)(pill_until - now) < next)
        next = (int)(pill_until - now);
    if (power_screen_off() != dark) {
        dark = !dark;
        if (dark)
            _lv_inv_area(NULL, NULL); /* forget what was about to be drawn */
        else
            dirty = true;
        lv_disp_enable_invalidation(NULL, !dark);
    }
    if (dark)
        return next < 1 ? 1 : next;
    if (dirty && !finger && !(list && lv_indev_get_act() && ui_busy() && last_touch + 100 > now))
        build();
    next = refresh(next);
    return next < 1 ? 1 : next;
}

bool ui_busy(void)
{
    return finger || now_ms() - last_touch < (list ? 1500u : 300u) || lv_anim_count_running() > 0 || dirty;
}

bool ui_done(void)
{
    return done;
}

int ui_wake_fd(void)
{
    return wake_fd;
}

void ui_start(const ui_options *options)
{
    opt = *options;
    wake_fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    done = false;
    current = -1;
    screen = S_SHELF;
    song = (lyrics_song){0};
    trouble = FINE;
    chosen_lang = -1;
    pick = 0;
    lyric_state = LYR_WAITING;
    memset(held, 0, sizeof(held));
    last_skip = 0;
    key_logged = 0;
    bad_in_a_row = 0;

    char path[700];
    store_init(opt.data);
    saved_state s = store_load();
    static const char *const folders[] = {"/usr/data", "/data", NULL};
    system_lang = text_system(folders, lang_report, sizeof(lang_report));
    for (int i = 0; i < LANG_COUNT; ++i)
        if (!strcmp(s.lang, lang_tags[i]))
            chosen_lang = i;
    text_set(chosen_lang >= 0 ? (language)chosen_lang : system_lang >= 0 ? (language)system_lang : LANG_EN);
    releases_seen = s.key_release;
    volume = s.volume;
    ao_set_volume(volume);
    decoder_set_seek_unit((seek_unit)s.seek_unit);

    draw_init(opt.cjk_font);
    power_init();
    page = lv_scr_act();
    lv_obj_remove_style_all(page);
    lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);
    lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(page, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(page, page_event, LV_EVENT_ALL, NULL);

    snprintf(path, sizeof(path), "%s/wifi.sh", opt.app);
    wifi_init(path);
    snprintf(path, sizeof(path), "%s/wifi.txt", opt.app);
    if (wifi_import(path))
        unlink(path); /* the password is stored as a key now and must not stay readable on the card */
    snprintf(path, sizeof(path), "%s/sampul", opt.app);
    covers_start(path, wake);
    player_start(wake);
    lyrics_start(wake, opt.server);

    lib = library_load(store_path("koleksi", path, sizeof(path)));
    int last = library_find(lib, s.path);
    if (last >= 0) {
        play_index(last, s.position_ms, s.playing, false);
        if (s.on_lyrics)
            go(S_LYRICS);
    }
    scan_stop = scan_ready = false;
    scan_found = 0;
    scanning = scan_started = pthread_create(&scan_thread, NULL, scan_run, lib) == 0;
    album_colors = dirty = true;
}

void ui_stop(void)
{
    if (current >= 0) {
        if (screen == S_SHIFT)
            store_set_shift(song.path, shift);
        save();
    }
    player_stop();
    scan_stop = true;
    if (scan_started)
        pthread_join(scan_thread, NULL);
    scan_started = scanning = false;
    library_free(scan_result);
    scan_result = NULL;
    lyrics_stop();
    pill_hide();
    if (page) {
        lv_obj_remove_event_cb(page, page_event);
        lv_obj_clean(page);
    }
    list = NULL;
    memset(&view, 0, sizeof(view));
    for (int i = 0; i < 3; ++i)
        lv_img_cache_invalidate_src(&art[i]);
    covers_stop();
    draw_free();
    power_restore();
    while (file_count)
        free(files[--file_count].path);
    lrc_free(lines);
    lines = NULL;
    library_free(lib);
    lib = NULL;
    close(wake_fd);
}
