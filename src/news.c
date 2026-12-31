#include "news.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "icons.h"
#include "text.h"
#include "util.h"

#define LONGEST 400 /* of a row; a longer one isn't ours */

static const char *symbol_of(const char *name)
{
    static const struct {
        const char *name, *symbol;
    } known[] = {
        {"headphones", IC_HEADPHONES}, {"calendar", IC_CALENDAR_MONTH}, {"settings", IC_SETTINGS}, {"search", IC_SEARCH}, {"battery", IC_BATTERY_STD},
        {"notice", IC_NOTIFICATIONS}, {"keyboard", IC_KEYBOARD}, {"edit", IC_EDIT}, {"night", IC_DARK_MODE}, {"size", IC_FORMAT_SIZE}, {"sort", IC_SORT},
        {"clock", IC_SCHEDULE}, {"card", IC_SD_CARD}, {"equalizer", IC_GRAPHIC_EQ}, {"history", IC_HISTORY}, {"download", IC_FILE_DOWNLOAD},
        {"order", IC_SWAP_VERT}, {"long", IC_FORWARD_15}, {"folder", IC_FOLDER}, {"crossfeed", IC_COMPARE_ARROWS}, {"file", IC_MUSIC_NOTE},
        {"often", IC_WHATSHOT}, {"update", IC_REFRESH}, {"sleep", IC_BEDTIME}, {"song", IC_ALBUM}, {"playlist", IC_QUEUE_MUSIC}, {"lyrics", IC_LYRICS},
        {"share", IC_SHARE}, {"volume", IC_VOLUME_UP}, {"bluetooth", IC_BLUETOOTH}, {"usb", IC_USB}, {"wifi", IC_WIFI}, {"lock", IC_LOCK},
        {"screen", IC_BRIGHTNESS_6}, {"color", IC_PALETTE}, {"ears", IC_HEARING}, {"language", IC_LANGUAGE}, {"help", IC_LIGHTBULB}, {"timer", IC_TIMER}};
    for (size_t i = 0; i < sizeof(known) / sizeof(known[0]); ++i)
        if (!strcmp(name, known[i].name))
            return known[i].symbol;
    return IC_AUTO_AWESOME; /* what only a later version knows */
}

/* The next row that says something, without the blanks around it. One that is too long says nothing, but it has its place. */
static const char *next_row(const char *s, char row[LONGEST])
{
    while (s && *s) {
        size_t length = strcspn(s, "\n");
        const char *from = s, *to = s + length;
        s = *to ? to + 1 : to;
        while (from < to && (*from == ' ' || *from == '\t'))
            ++from;
        while (to > from && (to[-1] == ' ' || to[-1] == '\t' || to[-1] == '\r'))
            --to;
        if (from == to || *from == '#')
            continue;
        size_t kept = to - from < LONGEST ? (size_t)(to - from) : 0;
        memcpy(row, from, kept);
        row[kept] = '\0';
        return s;
    }
    return NULL;
}

int news_read(const char *rows, const char *after, news_item *out, int most)
{
    char row[LONGEST], version[16] = "";
    const char *symbol = IC_AUTO_AWESOME;
    int count = 0, place = LANG_COUNT; /* which language the next row is in; behind the last one comes a sign */
    bool wanted = false;
    while (count < most && (rows = next_row(rows, row))) {
        if (newer_version(row, "0.0.0") && strlen(row) < sizeof(version)) {
            strcpy(version, row);
            wanted = !after || newer_version(version, after);
            place = LANG_COUNT;
        } else if (place == LANG_COUNT) {
            symbol = symbol_of(row);
            place = 0;
        } else if (place++ == (int)text_lang() && wanted) {
            news_item *n = &out[count];
            size_t length = strcspn(row, "|");
            const char *more = row[length] ? row + length + 1 : "";
            if (!length || length >= sizeof(n->title) || strlen(more) >= sizeof(n->more))
                continue;
            strcpy(n->version, version);
            snprintf(n->title, sizeof(n->title), "%.*s", (int)length, row);
            strcpy(n->more, more);
            n->symbol = symbol;
            ++count;
        }
    }
    return count;
}
