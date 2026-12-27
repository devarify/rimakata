#include "draw.h"

#include <math.h>
#include <string.h>

#include "util.h"

extern const char rk_font_medium[], rk_font_medium_end[], rk_font_bold[], rk_font_bold_end[], rk_font_black[], rk_font_black_end[];

palette colors = {0x3B0D22, 0xFFE9EE, 0xDDA3B5, 0xFF86A5};
static lv_font_t *fonts[F_COUNT], *others[F_COUNT];

void draw_init(const char *cjk)
{
    static const struct {
        const char *name, *from, *to;
        int size;
    } kinds[F_COUNT] = {
        [F16] = {"rk-m", rk_font_medium, rk_font_medium_end, 16}, [F18] = {"rk-m", rk_font_medium, rk_font_medium_end, 18},
        [F18B] = {"rk-b", rk_font_bold, rk_font_bold_end, 18},    [F21X] = {"rk-x", rk_font_black, rk_font_black_end, 21},
        [F22X] = {"rk-x", rk_font_black, rk_font_black_end, 22},  [F25X] = {"rk-x", rk_font_black, rk_font_black_end, 25},
        [F30X] = {"rk-x", rk_font_black, rk_font_black_end, 30},  [F40X] = {"rk-x", rk_font_black, rk_font_black_end, 40},
    };
    bool more = file_exists(cjk);
    for (int i = 0; i < F_COUNT; ++i) {
        lv_ft_info_t f = {.name = kinds[i].name, .mem = kinds[i].from, .mem_size = (size_t)(kinds[i].to - kinds[i].from), .weight = (uint16_t)kinds[i].size};
        lv_ft_info_t c = {.name = cjk, .weight = (uint16_t)kinds[i].size};
        fonts[i] = lv_ft_font_init(&f) ? f.font : NULL;
        others[i] = more && lv_ft_font_init(&c) ? c.font : NULL;
        /* The built-in font comes last: it holds the icons. */
        if (others[i])
            others[i]->fallback = &lv_font_montserrat_20;
        if (fonts[i])
            fonts[i]->fallback = others[i] ? others[i] : &lv_font_montserrat_20;
    }
}

void draw_free(void)
{
    for (int i = 0; i < F_COUNT; ++i) {
        if (fonts[i])
            lv_ft_font_destroy(fonts[i]);
        if (others[i])
            lv_ft_font_destroy(others[i]);
        fonts[i] = others[i] = NULL;
    }
}

const lv_font_t *font(font_id id)
{
    return fonts[id] ? fonts[id] : others[id] ? others[id] : id >= F25X ? &lv_font_montserrat_24 : &lv_font_montserrat_14;
}

lv_color_t rgb(uint32_t c)
{
    return lv_color_hex(c);
}

lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, (lv_coord_t)x, (lv_coord_t)y);
    lv_obj_set_size(o, (lv_coord_t)w, (lv_coord_t)h);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

lv_obj_t *filled(lv_obj_t *parent, int x, int y, int w, int h, int radius, uint32_t color)
{
    lv_obj_t *o = box(parent, x, y, w, h);
    lv_obj_set_style_radius(o, (lv_coord_t)radius, 0);
    lv_obj_set_style_bg_color(o, rgb(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    return o;
}

/* Greedy lines no wider than width. Returns how many. */
static int fill_lines(char *out, size_t size, const char *in, const lv_font_t *f, int width)
{
    size_t used = 0;
    int lines = 1, row = 0;
    lv_point_t p;
    while (*in && used + 2 < size) {
        /* One piece: a word, or a single letter of a script written without spaces. */
        size_t n = 0;
        while (in[n] && in[n] != ' ' && in[n] != '\n') {
            bool wide = (unsigned char)in[n] >= 0xE3 && (unsigned char)in[n] <= 0xE9;
            if (wide && n)
                break;
            ++n;
            while ((in[n] & 0xC0) == 0x80)
                ++n;
            /* Closing marks stay with the letter before them. */
            while (wide && (!strncmp(in + n, "\xE3\x80\x81", 3) || !strncmp(in + n, "\xE3\x80\x82", 3) || !strncmp(in + n, "\xEF\xBC", 3)))
                n += 3;
            if (wide)
                break;
        }
        char piece[256];
        size_t k = n < sizeof(piece) ? n : sizeof(piece) - 1;
        memcpy(piece, in, k);
        piece[k] = '\0';
        lv_txt_get_size(&p, piece, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        bool space = used && out[used - 1] == ' ';
        if (row && row + p.x > width) {
            if (space)
                --used;
            out[used++] = '\n';
            ++lines;
            row = 0;
        }
        if (used + n + 2 >= size)
            break;
        memcpy(out + used, in, n);
        used += n;
        row += p.x;
        in += n;
        if (*in == '\n') {
            out[used++] = *in++;
            ++lines;
            row = 0;
        }
        while (*in == ' ' && in[1] == ' ')
            ++in;
        if (*in == ' ') {
            out[used++] = *in++;
            row += lv_font_get_glyph_width(f, ' ', 0);
        }
    }
    out[used] = '\0';
    return lines;
}

void fold(char *out, size_t size, const char *in, const lv_font_t *f, int width)
{
    int lines = fill_lines(out, size, in, f, width), low = width / 2, high = width;
    if (lines == 1)
        return;
    while (high - low > 4) {
        int mid = (low + high) / 2;
        if (fill_lines(out, size, in, f, mid) > lines)
            low = mid;
        else
            high = mid;
    }
    fill_lines(out, size, in, f, high);
}

lv_obj_t *words(lv_obj_t *parent, int x, int y, int w, int rows, font_id f, uint32_t color, const char *s)
{
    char folded[1300];
    if (rows > 1) {
        fold(folded, sizeof(folded), s, font(f), w);
        s = folded;
    }
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_pos(l, (lv_coord_t)x, (lv_coord_t)y);
    lv_obj_set_width(l, (lv_coord_t)w);
    lv_obj_set_style_text_font(l, font(f), 0);
    lv_obj_set_style_text_color(l, rgb(color), 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(l, rows ? LV_LABEL_LONG_DOT : LV_LABEL_LONG_WRAP);
    lv_label_set_text(l, s);
    if (rows) {
        /* As tall as the text needs, up to the allowed number of lines. */
        lv_point_t size;
        int line = lv_font_get_line_height(font(f));
        lv_txt_get_size(&size, s, font(f), 0, 0, (lv_coord_t)w, LV_TEXT_FLAG_NONE);
        lv_obj_set_height(l, (lv_coord_t)(size.y < line ? line : size.y > rows * line ? rows * line : size.y));
    }
    return l;
}

lv_obj_t *icon(lv_obj_t *parent, const char *symbol, uint32_t color)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(l, rgb(color), 0);
    lv_label_set_text(l, symbol);
    lv_obj_center(l);
    return l;
}

void set_words(lv_obj_t *label, const char *s)
{
    if (label && strcmp(lv_label_get_text(label), s))
        lv_label_set_text(label, s);
}

/* ---- ring ---- */

static uint32_t pixels[360 * 360];
static lv_img_dsc_t picture;
static lv_obj_t *ring;
static bool longer_marks[MARKS];
static int shown;

/* Drawn here rather than with LVGL lines, whose ends sit on whole pixels and make the marks look uneven. */
static void mark(int i, bool done, bool refresh)
{
    double a = i * 2 * M_PI / MARKS, sx = sin(a), sy = -cos(a), r0 = longer_marks[i] ? 157 : 166, r1 = 173, half = done ? 1.5 : 1.2;
    double ax = 180 + sx * r0, ay = 180 + sy * r0, bx = 180 + sx * r1, by = 180 + sy * r1;
    int x0 = (int)(fmin(ax, bx) - 3), x1 = (int)(fmax(ax, bx) + 3), y0 = (int)(fmin(ay, by) - 3), y1 = (int)(fmax(ay, by) + 3);
    uint32_t color = done ? colors.accent : colors.ink;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            double px = x + 0.5 - ax, py = y + 0.5 - ay, along = px * sx + py * sy;
            along = along < 0 ? 0 : along > r1 - r0 ? r1 - r0 : along;
            double cover = half + 0.5 - hypot(px - sx * along, py - sy * along);
            if (cover > 0)
                pixels[y * 360 + x] = (uint32_t)((cover > 1 ? 1 : cover) * (done ? 255 : 80)) << 24 | color;
        }
    if (refresh) {
        lv_area_t area = {(lv_coord_t)x0, (lv_coord_t)y0, (lv_coord_t)x1, (lv_coord_t)y1};
        lv_obj_invalidate_area(ring, &area);
    }
}

static void gone(lv_event_t *e)
{
    (void)e;
    ring = NULL;
}

void ring_create(lv_obj_t *parent)
{
    picture = (lv_img_dsc_t){.header = {.cf = LV_IMG_CF_TRUE_COLOR_ALPHA, .w = 360, .h = 360}, .data_size = sizeof(pixels), .data = (const uint8_t *)pixels};
    ring = lv_img_create(parent);
    lv_img_set_src(ring, &picture);
    lv_obj_add_event_cb(ring, gone, LV_EVENT_DELETE, NULL);
}

void ring_set(const bool *longer, int done)
{
    memcpy(longer_marks, longer, sizeof(longer_marks));
    memset(pixels, 0, sizeof(pixels));
    for (int i = 0; i < MARKS; ++i)
        mark(i, i <= done, false);
    shown = done;
    if (ring)
        lv_obj_invalidate(ring);
}

void ring_progress(int done)
{
    if (!ring || done == shown)
        return;
    int from = done < shown ? done + 1 : shown + 1, to = done < shown ? shown : done;
    for (int i = from < 0 ? 0 : from; i <= to && i < MARKS; ++i) {
        /* Clear the old mark first: the two kinds differ in width. */
        double a = i * 2 * M_PI / MARKS;
        for (int r = 154; r <= 176; ++r)
            for (int s = -3; s <= 3; ++s) {
                int x = (int)(180 + sin(a) * r + cos(a) * s), y = (int)(180 - cos(a) * r + sin(a) * s);
                pixels[y * 360 + x] = 0;
            }
        mark(i, i <= done, true);
    }
    shown = done;
}
