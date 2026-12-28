#include "logo.h"

#include <math.h>

#include "util.h"

#define CREAM 0xFFDDB0
#define UNLIT 0x6E3A4D
#define MARKS 60 /* once around */

int logo_marks(const logo_ring *ring)
{
    return MARKS - ring->gap;
}

static void mark(const logo_ring *ring, int k, lv_point_t ends[2])
{
    double a = (k + (ring->gap + 1) / 2) * 2 * M_PI / MARKS;
    for (int i = 0; i < 2; ++i) {
        int r = i ? 168 : 154;
        ends[i] = (lv_point_t){(lv_coord_t)lround(180 + sin(a) * r), (lv_coord_t)lround(180 - cos(a) * r)};
    }
}

static bool shines(const logo_ring *ring, int k)
{
    int n = logo_marks(ring);
    return (k - ring->from + n) % n < ring->lit;
}

static void draw_marks(lv_event_t *e)
{
    const logo_ring *ring = lv_event_get_user_data(e);
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.width = 6;
    line.round_start = line.round_end = 1;
    for (int k = 0; k < logo_marks(ring); ++k) {
        lv_point_t ends[2];
        mark(ring, k, ends);
        line.color = rgb(shines(ring, k) ? LOGO_PINK : UNLIT);
        lv_draw_line(lv_event_get_draw_ctx(e), &line, &ends[0], &ends[1]);
    }
}

lv_obj_t *logo_sheet(lv_obj_t *parent, logo_ring *ring)
{
    ring->sheet = filled(parent, 0, 0, 360, 360, 0, LOGO_GROUND);
    lv_obj_add_event_cb(ring->sheet, draw_marks, LV_EVENT_DRAW_MAIN_END, ring);
    return ring->sheet;
}

void logo_turn(logo_ring *ring, int from, int lit)
{
    logo_ring was = *ring;
    ring->from = from;
    ring->lit = lit;
    for (int k = 0; k < logo_marks(ring); ++k) {
        if (shines(&was, k) == shines(ring, k))
            continue;
        lv_point_t ends[2];
        mark(ring, k, ends);
        lv_area_t a = {.x1 = LV_MIN(ends[0].x, ends[1].x) - 4, .y1 = LV_MIN(ends[0].y, ends[1].y) - 4, .x2 = LV_MAX(ends[0].x, ends[1].x) + 4, .y2 = LV_MAX(ends[0].y, ends[1].y) + 4};
        lv_obj_invalidate_area(ring->sheet, &a);
    }
}

void logo_signs(lv_obj_t *parent, int y, int percent)
{
#define PART(v) ((int)lround((v) * percent / 100.0))
    static const struct {
        int y, x;
        uint32_t dot;
    } rows[] = {{-45, -58, LOGO_PINK}, {0, -34, CREAM}, {45, -70, LOGO_PINK}}; /* from the middle of the screen */
    int bar = PART(21), dot = PART(29);
    for (size_t i = 0; i < ARRAY_LEN(rows); ++i) {
        int middle = y + PART(rows[i].y), left = PART(rows[i].x);
        filled(parent, 180 + left, middle - bar / 2, PART(21) - left, bar, bar / 2, LOGO_INK);
        filled(parent, 180 + PART(41), middle - dot / 2, dot, dot, dot / 2, rows[i].dot);
    }
#undef PART
}
