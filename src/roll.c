#include "roll.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "library.h"
#include "util.h"

#define ROWS 8 /* one more than can be seen at once */
static int row_high = 62; /* or as much as larger letters need */
#define FOOT 104
#define MOST_RIGHT(lead) ((lead) ? 120 : 160) /* what stands on the right may take this much from the name */

static struct {
    lv_obj_t *obj, *symbol, *title, *sub, *right;
    picture art;
    uint64_t id;
    char path[1024];
    bool round;
    int shows; /* -1: nothing */
    int text_x, right_w, inset;
} rows[ROWS];
static roll_spec spec;
static lv_obj_t *box_, *thumb, *letter;
static bool on_letters, moved; /* moved: other rows came into sight, so other pictures are wanted */

static struct {
    int from, at;    /* the row that is taken along, and the place where it is now; from is -1: none */
    lv_obj_t *obj;
    uint64_t scrolled;
} held = {.from = -1};

#define HOLD_X 270 /* from here to the rim lie the signs a row is taken by */
#define NEAR 100   /* so near to the top or the bottom the list moves along */

static int row_top(int i)
{
    return spec.head + i * row_high;
}

/* Rows follow the round edge: near the top and the bottom they get narrower, so nothing is cut off. */
static void curve(int slot, bool again)
{
    int y = row_top(rows[slot].shows) - lv_obj_get_scroll_y(box_) + row_high / 2, far = abs(y - 180) + (tall(F18B) + tall(F16)) / 2 - 3;
    int inset = far >= 178 ? 110 : (int)(182 - sqrt(180.0 * 180 - far * far));
    inset = inset < 28 ? 28 : inset > 110 ? 110 : inset;
    if (inset == rows[slot].inset && !again)
        return;
    rows[slot].inset = inset;
    lv_obj_set_x(rows[slot].obj, (lv_coord_t)inset);
    lv_obj_set_width(rows[slot].obj, (lv_coord_t)(360 - 2 * inset));
    /* Where it gets tight the name matters more than what is said on the right. */
    bool tight = inset > 56;
    if (tight != lv_obj_has_flag(rows[slot].right, LV_OBJ_FLAG_HIDDEN))
        (tight ? lv_obj_add_flag : lv_obj_clear_flag)(rows[slot].right, LV_OBJ_FLAG_HIDDEN);
    int w = 360 - 2 * inset - rows[slot].text_x - (tight ? 0 : rows[slot].right_w);
    lv_obj_set_width(rows[slot].title, (lv_coord_t)(w < 20 ? 20 : w));
    lv_obj_set_width(rows[slot].sub, (lv_coord_t)(w < 20 ? 20 : w));
}

static void fill(int slot, int i)
{
    static roll_row r;
    memset(&r, 0, sizeof(r));
    /* The others make room for the one that is taken along. */
    int of = held.from < 0 ? i : i == held.at ? held.from : i >= held.from && i < held.at ? i + 1 : i <= held.from && i > held.at ? i - 1 : i;
    if (held.from < 0 || i != held.at)
        spec.describe(of, &r);
    lv_obj_t *o = rows[slot].obj;
    rows[slot].shows = i;
    rows[slot].id = r.art;
    rows[slot].round = r.round;
    snprintf(rows[slot].path, sizeof(rows[slot].path), "%s", r.art && r.art_path ? r.art_path : "");
    lv_obj_set_y(o, (lv_coord_t)row_top(i));
    lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_opa(o, r.off ? LV_OPA_50 : LV_OPA_COVER, 0);
    uint32_t ink = r.on ? colors.accent : colors.ink;
    bool lead = r.art || r.symbol;
    set_words(rows[slot].symbol, r.symbol && !r.art ? r.symbol : r.art ? IC_ALBUM : "");
    lv_obj_set_style_text_color(rows[slot].symbol, rgb(r.art ? SURFACE : colors.accent), 0);
    const char *right = r.on && !r.right[0] ? IC_GRAPHIC_EQ : r.more ? IC_MORE_HORIZ : r.right;
    bool sign = (unsigned char)right[0] == 0xEE; /* all icons live there */
    lv_obj_set_style_text_font(rows[slot].right, font(sign ? I26 : F16), 0);
    lv_obj_set_style_text_color(rows[slot].right, rgb(r.on ? colors.accent : colors.dim), 0);
    set_words(rows[slot].right, right);
    lv_point_t size;
    lv_txt_get_size(&size, right, font(sign ? I26 : F16), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    size.x = size.x > MOST_RIGHT(lead) ? MOST_RIGHT(lead) : size.x;
    lv_obj_set_size(rows[slot].right, (lv_coord_t)(size.x + 1), lv_font_get_line_height(font(sign ? I26 : F16)));
    int x = lead ? 68 : 14;
    rows[slot].text_x = x;
    rows[slot].right_w = *right ? size.x + 22 : 12;
    lv_obj_set_pos(rows[slot].title, (lv_coord_t)x, (lv_coord_t)(r.sub[0] ? 8 : (row_high - tall(F18B)) / 2 - 1));
    int most = 360 - 2 * 28 - x - rows[slot].right_w;
    lv_obj_set_style_text_font(rows[slot].title, r.own ? font_that_fits(F18B, r.title, most) : font(F18B), 0);
    lv_obj_set_style_text_font(rows[slot].sub, r.own ? font_that_fits(F16, r.sub, most) : font(F16), 0);
    lv_obj_set_style_text_color(rows[slot].title, rgb(ink), 0);
    set_words(rows[slot].title, r.title);
    lv_obj_set_pos(rows[slot].sub, (lv_coord_t)x, (lv_coord_t)(9 + tall(F18B)));
    lv_obj_set_style_text_color(rows[slot].sub, rgb(colors.dim), 0);
    set_words(rows[slot].sub, r.sub);
    curve(slot, true);
}

static void settle(void)
{
    int y = lv_obj_get_scroll_y(box_), first = (y - spec.head) / row_high;
    if (first > spec.count - ROWS + 1)
        first = spec.count - ROWS + 1;
    if (first < 0)
        first = 0;
    for (int i = first; i < first + ROWS; ++i) {
        int slot = i % ROWS;
        if (i >= spec.count) {
            if (rows[slot].shows >= spec.count || rows[slot].shows < first) {
                lv_obj_add_flag(rows[slot].obj, LV_OBJ_FLAG_HIDDEN);
                rows[slot].shows = -1;
            }
        } else if (rows[slot].shows != i) {
            fill(slot, i);
            picture_set(&rows[slot].art, NULL, 0, false);
            moved = true;
        } else
            curve(slot, false);
    }
    if (thumb) {
        int range = row_top(spec.count) + FOOT - 360;
        double turn = (range > 0 ? (double)y / range : 0) * 0.8 - 0.4;
        turn = turn < -0.4 ? -0.4 : turn > 0.4 ? 0.4 : turn;
        lv_obj_set_pos(thumb, (lv_coord_t)(180 + cos(turn) * 172 - 4), (lv_coord_t)(180 + sin(turn) * 172 - 11));
    }
}

static void scrolled(lv_event_t *e)
{
    (void)e;
    settle();
}

static void row_event(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    int slot = (int)(intptr_t)lv_event_get_user_data(e), i = rows[slot].shows;
    lv_point_t p;
    if (i < 0 || travel > TAP_TRAVEL || !lv_indev_get_act())
        return;
    lv_indev_get_point(lv_indev_get_act(), &p);
    if (code == LV_EVENT_LONG_PRESSED && spec.more)
        spec.more(i);
    else if (code == LV_EVENT_SHORT_CLICKED && spec.more && rows[slot].inset <= 56 && p.x > 310 - rows[slot].inset)
        spec.more(i);
    else if (code == LV_EVENT_SHORT_CLICKED && spec.take && p.x < rows[slot].inset + 62)
        spec.take(i);
    else if (code == LV_EVENT_SHORT_CLICKED && spec.tap)
        spec.tap(i);
}

/* ---- a row that is taken along ---- */

static void put_down(void)
{
    if (held.obj)
        lv_obj_del(held.obj);
    held.obj = NULL;
    held.from = -1;
}

static void take_up(int y)
{
    int i = (y + lv_obj_get_scroll_y(box_) - spec.head) / row_high, slot = i % ROWS;
    if (y + lv_obj_get_scroll_y(box_) < spec.head || i >= spec.count || rows[slot].shows != i || rows[slot].inset > 56)
        return;
    static roll_row r;
    memset(&r, 0, sizeof(r));
    spec.describe(i, &r);
    held.from = held.at = i;
    held.scrolled = now_ms();
    held.obj = filled(lv_obj_get_parent(box_), 28, y - row_high / 2, 304, row_high, 14, SURFACE);
    lv_obj_clear_flag(held.obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *title = words(held.obj, 68, r.sub[0] ? 8 : (row_high - tall(F18B)) / 2 - 1, 180, 1, F18B, colors.ink, r.title), *sub = words(held.obj, 68, 9 + tall(F18B), 180, 1, F16, colors.dim, r.sub);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_align(sub, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(icon(held.obj, r.right, I26, colors.accent), LV_ALIGN_RIGHT_MID, -12, 0);
    roll_update();
}

static void take_along(int y)
{
    uint64_t now = now_ms();
    int scroll = lv_obj_get_scroll_y(box_), most = row_top(spec.count) + FOOT - 360, fast = y < NEAR ? y - NEAR : y > 360 - NEAR ? y - (360 - NEAR) : 0;
    int by = (int)((int64_t)fast * 7 * (int64_t)(now - held.scrolled) / 1000);
    if (by || !fast) {
        held.scrolled = now;
        int to = scroll + by;
        to = to > most ? most : to;
        to = to < 0 ? 0 : to;
        if (to != scroll)
            lv_obj_scroll_to_y(box_, (lv_coord_t)to, LV_ANIM_OFF);
        scroll = to;
    }
    int top = y - row_high / 2;
    lv_obj_set_y(held.obj, (lv_coord_t)(top < 30 ? 30 : top > 330 - row_high ? 330 - row_high : top));
    int at = (y + scroll - spec.head) / row_high;
    at = at < 0 ? 0 : at >= spec.count ? spec.count - 1 : at;
    if (at != held.at) {
        held.at = at;
        roll_update();
    }
}

static void hold_event(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_point_t p;
    if (!lv_indev_get_act())
        return;
    lv_indev_get_point(lv_indev_get_act(), &p);
    if (code == LV_EVENT_PRESSED) {
        on_letters = true;
        take_up(p.y);
    } else if (held.from < 0)
        return;
    else if (code == LV_EVENT_PRESSING)
        take_along(p.y);
    else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        int from = held.from, to = held.at;
        put_down();
        if (code == LV_EVENT_RELEASED && from != to)
            spec.move(from, to);
        roll_update();
    }
}

static void hide_letter(void)
{
    if (letter)
        lv_obj_del(letter);
    letter = NULL;
}

static void edge_event(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        hide_letter();
        return;
    }
    if ((code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING) || !lv_indev_get_act())
        return;
    on_letters = true;
    if (code == LV_EVENT_PRESSED)
        return; /* only moving jumps, so a tap on the edge changes nothing */
    lv_point_t p;
    lv_indev_get_point(lv_indev_get_act(), &p);
    if (travel < 8)
        return;
    int i = (p.y - 100) * spec.count / 160;
    i = i < 0 ? 0 : i >= spec.count ? spec.count - 1 : i;
    lv_obj_scroll_to_y(box_, (lv_coord_t)(row_top(i) - 150), LV_ANIM_OFF);
    char s[8];
    if (spec.years)
        snprintf(s, sizeof(s), "%s", spec.name(i));
    else
        library_letter(spec.name(i), s);
    if (!letter) {
        letter = filled(lv_obj_get_parent(box_), 140, 140, 80, 80, 40, colors.accent);
        lv_obj_center(words(letter, 0, 0, 80, 1, spec.years ? F25X : F40X, 0x000000, s));
    }
    set_words(lv_obj_get_child(letter, 0), s);
}

lv_obj_t *roll_create(lv_obj_t *page, const roll_spec *what, int scroll)
{
    spec = *what;
    row_high = tall(F18B) + tall(F16) + 17;
    on_letters = false;
    held.from = -1;
    held.obj = NULL;
    thumb = letter = NULL;
    box_ = box(page, 0, 0, 360, 360);
    lv_obj_add_flag(box_, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scroll_dir(box_, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(box_, LV_SCROLLBAR_MODE_OFF);
    box(box_, 0, row_top(spec.count), 1, FOOT); /* makes room to scroll */
    for (int k = 0; k < ROWS; ++k) {
        lv_obj_t *o = rows[k].obj = box(box_, 28, 0, 304, row_high);
        rows[k].shows = -1;
        lv_obj_set_style_radius(o, 14, 0);
        lv_obj_set_style_bg_color(o, rgb(colors.ink), LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(o, LV_OPA_10, LV_STATE_PRESSED);
        lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_event_cb(o, row_event, LV_EVENT_ALL, (void *)(intptr_t)k);
        rows[k].symbol = icon(o, "", I34, colors.accent);
        lv_obj_align(rows[k].symbol, LV_ALIGN_LEFT_MID, 13, 0);
        rows[k].art = (picture){0};
        picture_create(&rows[k].art, o, 6, (row_high - COVER_THUMB) / 2);
        rows[k].title = words(o, 0, 0, 200, 1, F18B, colors.ink, "");
        rows[k].sub = words(o, 0, 0, 200, 1, F16, colors.dim, "");
        lv_obj_set_style_text_align(rows[k].title, LV_TEXT_ALIGN_LEFT, 0);
        lv_obj_set_style_text_align(rows[k].sub, LV_TEXT_ALIGN_LEFT, 0);
        rows[k].right = icon(o, "", I26, colors.dim);
        lv_label_set_long_mode(rows[k].right, LV_LABEL_LONG_DOT);
        lv_obj_align(rows[k].right, LV_ALIGN_RIGHT_MID, -12, 0);
    }
    if (spec.name && spec.count > 24) {
        thumb = filled(page, 0, 0, 8, 22, 4, colors.dim);
        lv_obj_t *edge = box(page, 322, 90, 38, 180);
        lv_obj_add_flag(edge, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(edge, LV_OBJ_FLAG_PRESS_LOCK);
        lv_obj_add_flag(edge, LV_OBJ_FLAG_PRESS_LOCK);
        lv_obj_add_event_cb(edge, edge_event, LV_EVENT_ALL, NULL);
    }
    if (spec.move) {
        lv_obj_t *side = box(page, HOLD_X, 60, 360 - HOLD_X, 250);
        lv_obj_add_flag(side, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
        lv_obj_add_event_cb(side, hold_event, LV_EVENT_ALL, NULL);
    }
    lv_obj_update_layout(box_);
    lv_obj_scroll_to_y(box_, (lv_coord_t)scroll, LV_ANIM_OFF);
    settle();
    lv_obj_add_event_cb(box_, scrolled, LV_EVENT_SCROLL, NULL);
    moved = true;
    return box_;
}

void roll_close(void)
{
    box_ = thumb = letter = NULL;
    on_letters = false;
    held.from = -1; /* it goes with the page */
    held.obj = NULL;
}

lv_obj_t *roll_part(void)
{
    return box_;
}

bool roll_open(void)
{
    return box_ != NULL;
}

bool roll_letters(void)
{
    bool was = on_letters;
    if (!letter)
        on_letters = false;
    return was;
}

int roll_scroll(void)
{
    return box_ ? lv_obj_get_scroll_y(box_) : 0;
}

void roll_show(int i)
{
    if (!box_)
        return;
    int y = row_top(i) - 150;
    lv_obj_scroll_to_y(box_, (lv_coord_t)(y < 0 ? 0 : y), LV_ANIM_OFF);
    settle();
}

void roll_update(void)
{
    for (int k = 0; box_ && k < ROWS; ++k)
        if (rows[k].shows >= 0)
            fill(k, rows[k].shows);
    moved = true;
}

void roll_pictures(const cover_job *first)
{
    static cover_job jobs[ROWS + 1];
    int count = 0;
    if (first && first->id)
        jobs[count++] = *first;
    if (box_) {
        int y = lv_obj_get_scroll_y(box_), top = (y - spec.head) / row_high;
        for (int i = top < 0 ? 0 : top; i < top + ROWS; ++i) {
            int k = i % ROWS;
            if (rows[k].shows == i && rows[k].id) {
                jobs[count].id = rows[k].id;
                memcpy(jobs[count++].path, rows[k].path, sizeof(rows[k].path));
            }
        }
    }
    if (moved || !box_)
        covers_want(false, jobs, count);
    moved = false;
    for (int k = 0; box_ && k < ROWS; ++k) {
        const cover *c = rows[k].shows >= 0 && rows[k].id ? covers_get(false, rows[k].id) : NULL;
        const uint32_t *data = !c ? NULL : rows[k].round ? c->dot : c->thumb;
        if ((const uint8_t *)data == rows[k].art.image.data && !lv_obj_has_flag(rows[k].art.obj, LV_OBJ_FLAG_HIDDEN) == !!data)
            continue;
        lv_obj_set_pos(rows[k].art.obj, rows[k].round ? 10 : 6, (lv_coord_t)((row_high - (rows[k].round ? COVER_DOT : COVER_THUMB)) / 2));
        picture_set(&rows[k].art, data, rows[k].round ? COVER_DOT : COVER_THUMB, true);
    }
}
