#ifndef RK_DRAW_H
#define RK_DRAW_H

#include <lvgl/lvgl.h>

#include "cover.h"

typedef enum { F16, F18, F18B, F21X, F22X, F25X, F30X, F40X, F_COUNT } font_id;

/* cjk: the firmware's font for letters that Red Hat Display lacks. */
void draw_init(const char *cjk);
void draw_free(void);
const lv_font_t *font(font_id id);

extern palette colors;
lv_color_t rgb(uint32_t c);

lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h);
lv_obj_t *filled(lv_obj_t *parent, int x, int y, int w, int h, int radius, uint32_t color);
/* Breaks text into lines of about the same length. LVGL alone would also break inside "a.lrc" and "1:01". */
void fold(char *out, size_t size, const char *in, const lv_font_t *f, int width);
/* Centred text. rows > 0: at most that many lines, then "...". */
lv_obj_t *words(lv_obj_t *parent, int x, int y, int w, int rows, font_id f, uint32_t color, const char *s);
lv_obj_t *icon(lv_obj_t *parent, const char *symbol, uint32_t color);
/* Only touches the label when the text is new, so nothing is redrawn for free. */
void set_words(lv_obj_t *label, const char *s);

/* The ring on the edge: 120 marks, longer where a line of lyrics starts. */
#define MARKS 120
void ring_create(lv_obj_t *parent);
void ring_set(const bool *longer, int done);
void ring_progress(int done);

#endif
