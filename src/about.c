#include "about.h"

#include <stdio.h>

#include "logo.h"
#include "news.h"
#include "text.h"
#include "update.h"
#include "util.h"

#define QUIET 0xDDB3C0 /* words on the logo's ground that matter less */
#define RUNNERS 9      /* marks that run around */
#define RUN_MS 60      /* from one mark to the next */
#define NAMES 3        /* so much of what is new is said by name */

/* What is said, and what can be done about it. 0: nothing. */
static const struct {
    int says, first, second;
} pages[] = {
    [UPDATE_IDLE] = {0, T_LOOK_NEWER, T_NEWS},
    [UPDATE_LOOKING] = {T_LOOKING, 0, 0},
    [UPDATE_NEWEST] = {T_NEWEST, 0, 0},
    [UPDATE_THERE] = {T_NEWER, T_UPDATE, 0},
    [UPDATE_LOADING] = {T_LOADING, 0, 0},
    [UPDATE_DONE] = {T_OPENING, 0, 0},
    [UPDATE_NO_NETWORK] = {T_NO_WIFI_KNOWN, T_PICK_WIFI, 0},
    [UPDATE_NO_WIFI] = {M_WIFI_FAILED, M_WIFI_FAILED + 2, T_PICK_WIFI},
    [UPDATE_NO_ANSWER] = {T_GITHUB_SILENT, M_WIFI_FAILED + 2, 0},
    [UPDATE_REFUSED] = {T_NOT_GENUINE, M_WIFI_FAILED + 2, 0},
    [UPDATE_NO_CARD] = {T_CARD_CLOSED, M_WIFI_FAILED + 2, 0},
};

static logo_ring ring;
static lv_obj_t *percent;
static update_state shown;
static action wifi, tell;

static void press(int what)
{
    if (what == T_PICK_WIFI)
        wifi(0);
    else if (what == T_NEWS)
        tell(0);
    else if (what == T_UPDATE)
        update_load();
    else
        update_look();
}

static void show_percent(int n)
{
    char s[8];
    snprintf(s, sizeof(s), "%d%%", n);
    set_words(percent, s);
    logo_turn(&ring, 0, n * logo_marks(&ring) / 100);
}

/* In the middle of the room between the version and the button. */
static void say(const char *what, const char *more)
{
    lv_obj_t *line = words(ring.sheet, 50, 0, 260, 2, F18B, LOGO_INK, what);
    lv_obj_update_layout(line);
    int height = lv_obj_get_height(line), y = 202 - (height + (*more ? 22 : 0)) / 2;
    lv_obj_set_y(line, (lv_coord_t)y);
    if (*more)
        words(ring.sheet, 50, y + height + 2, 260, 1, F16, QUIET, more);
}

static void offer(int first, int second)
{
    lv_point_t size;
    lv_txt_get_size(&size, text(first), font(F18B), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    int w = size.x + 48 < 120 ? 120 : size.x + 48 > 240 ? 240 : size.x + 48;
    text_button(ring.sheet, 180 - w / 2, 236, w, 50, 0xFFFFFF, 0x000000, text(first), press, first);
    if (second)
        text_button(ring.sheet, 90, 288, 180, 40, NO_COLOR, LOGO_INK, text(second), press, second);
}

/* Who is to fetch something wants to know what for: its first features by name. The others are one tap further. */
static void show_names(const news_item *news, int count, const char *what, const char *size)
{
    enum { TOP = 147, STEP = 26, SIGN = 30 };
    logo_signs(ring.sheet, 68, 30);
    words(ring.sheet, 50, 93, 260, 1, F18B, LOGO_INK, what);
    words(ring.sheet, 60, 117, 240, 1, F16, QUIET, size);
    lv_point_t room;
    int widest = 0;
    for (int i = 0; i < count; ++i) {
        lv_txt_get_size(&room, news[i].title, font(F18), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        widest = room.x > widest ? room.x : widest;
    }
    widest = widest > 236 ? 236 : widest;
    for (int i = 0, x = 180 - (SIGN + widest) / 2; i < count; ++i) {
        lv_obj_align(icon(ring.sheet, news[i].symbol, I20, LOGO_PINK), LV_ALIGN_TOP_LEFT, (lv_coord_t)x, (lv_coord_t)(TOP + i * STEP + 1));
        lv_obj_set_style_text_align(words(ring.sheet, x + SIGN, TOP + i * STEP, widest + 2, 1, F18, LOGO_INK, news[i].title), LV_TEXT_ALIGN_LEFT, 0);
    }
}

void about_show(lv_obj_t *page, action pick_wifi, action tell_news)
{
    static char told[4097];
    update_status s = update_get();
    news_item news[NAMES];
    char line[80], more[40] = "";
    shown = s.state;
    wifi = pick_wifi;
    tell = tell_news;
    ring = (logo_ring){.gap = 5, .lit = s.state == UPDATE_LOOKING ? RUNNERS : s.state == UPDATE_DONE ? 55 : 0};
    logo_sheet(page, &ring);
    if (s.state != UPDATE_IDLE)
        snprintf(line, sizeof(line), text(pages[s.state].says), s.version);
    if (s.state == UPDATE_THERE && s.size)
        snprintf(more, sizeof(more), "%d%c%d MB", s.size / 1000000, text_lang() == LANG_ID ? ',' : '.', s.size % 1000000 / 100000);
    update_news(told, sizeof(told));
    int count = news_read(told, RK_VERSION, news, NAMES);
    if (count)
        show_names(news, count, line, more);
    else {
        char mine[40];
        logo_signs(ring.sheet, 86, 50);
        words(ring.sheet, 60, 117, 240, 1, F25X, LOGO_INK, "Rimakata");
        snprintf(mine, sizeof(mine), text(T_VERSION), RK_VERSION);
        words(ring.sheet, 60, 148, 240, 1, F18, QUIET, mine);
        if (s.state == UPDATE_IDLE) {
            words(ring.sheet, 50, 182, 260, 1, F16, QUIET, "github.com/devarify/rimakata");
            words(ring.sheet, 50, 203, 260, 1, F16, QUIET, text(T_LICENCE));
        } else
            say(line, more);
    }
    if (pages[s.state].first)
        offer(pages[s.state].first, count ? T_NEWS : pages[s.state].second);
    if (s.state == UPDATE_LOADING) {
        percent = words(ring.sheet, 100, 237, 160, 1, F30X, LOGO_INK, "");
        show_percent(s.percent);
    }
    if (s.state == UPDATE_NEWEST)
        lv_obj_align(icon(ring.sheet, IC_CHECK_CIRCLE, I34, LOGO_PINK), LV_ALIGN_TOP_MID, 0, 240);
}

bool about_opens(void)
{
    return shown == UPDATE_DONE;
}

bool about_refresh(int *next)
{
    update_status s = update_get();
    if (s.state != shown)
        return false;
    uint64_t now = now_ms();
    int wait = *next;
    if (s.state == UPDATE_LOOKING) {
        logo_turn(&ring, (int)(now / RUN_MS % (uint64_t)logo_marks(&ring)), RUNNERS);
        wait = RUN_MS - (int)(now % RUN_MS);
    } else if (s.state == UPDATE_LOADING) {
        show_percent(s.percent);
        wait = 100;
    }
    *next = wait < *next ? wait : *next;
    return true;
}
