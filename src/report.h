#ifndef RK_REPORT_H
#define RK_REPORT_H

#include <stdbool.h>
#include <stddef.h>

/* What the app saw of the Disc, for fixing what can only be found out on a real one. */
typedef struct {
    int touch_x, touch_y, songs, albums;
    const char *settings, *song, *app;
    int system_language;
} report_facts;

void report_key(unsigned int code, int value);
/* The few lines on the check screen. */
void report_text(char *out, size_t size, const report_facts *facts);
/* Writes laporan.txt next to the app. Holds no network names or passwords. */
bool report_save(const report_facts *facts);

#endif
