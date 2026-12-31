#ifndef RK_NEWS_H
#define RK_NEWS_H

/* What came with each version, in a few words. assets/yang-baru.txt tells it about the versions up to this one, and the list of a
 * release tells it in the same rows about those after it. */
typedef struct {
    char version[16], title[100], more[120]; /* in the language of the app */
    const char *symbol;                      /* one of icons.h */
} news_item;

extern const char rk_news[]; /* that file */

/* In the order of the rows, the newest version first. after: only what is newer than this version; NULL for all. */
int news_read(const char *rows, const char *after, news_item *out, int most);

#endif
