#ifndef RK_TEXT_H
#define RK_TEXT_H

typedef enum { LANG_ID, LANG_EN, LANG_HANS, LANG_HANT, LANG_COUNT } language;

typedef enum {
    T_ADJUST, T_SECONDS, T_DONE, T_SONGS, T_SONG1, T_NO_TITLE, T_NO_ARTIST, T_NO_ALBUM, T_PICK_WIFI, T_PICK_FILE,
    T_SAVED, T_WEAK, T_MATCH, T_OPEN, T_UNSUPPORTED, T_SETTINGS, T_LANGUAGE, T_FOLLOW, T_CHECK, T_EXIT, T_JOIN, T_SPACE,
    T_SHORT_PASSWORD, T_PASSWORD, T_SAVE_REPORT, T_REPORT_SAVED, T_REPORT_FAILED, T_PRESS_KEYS, T_RESCAN, T_EARLIER, T_MORE,
    /* Messages: title, text, first button, second button. */
    M_SEARCHING, M_CONNECTING = M_SEARCHING + 4, M_OFFLINE = M_CONNECTING + 4, M_NOT_FOUND = M_OFFLINE + 4,
    M_SERVER = M_NOT_FOUND + 4, M_WIFI_FAILED = M_SERVER + 4, M_BAD_LRC = M_WIFI_FAILED + 4, M_BAD_SONG = M_BAD_LRC + 4,
    M_CARD = M_BAD_SONG + 4, M_EMPTY = M_CARD + 4, M_SOUND = M_EMPTY + 4, M_READING = M_SOUND + 4, M_FINDING_WIFI = M_READING + 4,
    M_NO_WIFI_NEAR = M_FINDING_WIFI + 4, M_NO_FILES = M_NO_WIFI_NEAR + 4, T_COUNT = M_NO_FILES + 4
} text_id;

extern const char *const lang_tags[LANG_COUNT];
extern const char *const lang_names[LANG_COUNT];
void text_set(language lang);
language text_lang(void);
const char *text(int id);
/* "id", "zh_TW", "zh-Hans" and the like. -1 when it means nothing. */
int text_match(const char *tag);
/* Looks for the language the Disc itself is set to. -1 when it can't be told. Notes what was seen in report. */
int text_system(const char *const *folders, char *report, unsigned long size);

#endif
