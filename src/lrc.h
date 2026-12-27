#ifndef RK_LRC_H
#define RK_LRC_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    int32_t at_ms;
    char *text;
} lrc_line;

typedef struct {
    int count;
    lrc_line *lines;
    char *memory;
} lrc;

/* Standard LRC. NULL when the text holds no timed line. Accepts UTF-8 and UTF-16 with a BOM. */
lrc *lrc_parse(const char *data, size_t length);
void lrc_free(lrc *lyrics);
/* Line being sung at a position, -1 before the first one. */
int lrc_index(const lrc *lyrics, int32_t position_ms);

#endif
