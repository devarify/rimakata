#ifndef RK_UI_H
#define RK_UI_H

#include <stdbool.h>

#include "http.h"

/* The sleep timer, for the version that takes over: ms to go, and out of how many. All 0: none is set. */
typedef struct {
    int left, whole; /* left < 0: when the song is over; 0 of some: it has run out just now */
} ui_nap;

typedef struct {
    const char *music, *data, *app, *cjk_font;
    const http_server *server, *spare;
    const http_server *translate; /* who puts lyrics into another language, for who allows that */
    const http_server *update, *update_again; /* where newer versions of the app are published, and the same place once more by another way */
    /* What belongs to the Disc's own player: its databases and its Wi-Fi networks. Read, never written. */
    const char *stock_songs, *stock_settings, *stock_wifi;
    bool can_switch_off; /* the system lets this program switch the Disc off */
    ui_nap nap; /* from the version before */
} ui_options;

/* Needs a registered 360 x 360 display and pointer. Shows the logo and is quick. */
void ui_welcome(const ui_options *options);
/* Everything else that has to be there before the first page, once the decoder is loaded. */
void ui_start(void);
/* Does what is due. Returns ms until it wants to run again. Call before lv_timer_handler. */
int ui_step(void);
void ui_stop(void);
bool ui_done(void);
/* Done because nobody needs the Disc any more: once everything is closed it is to be switched off. The screen stays dark. */
bool ui_switch_off(void);
/* Done because a newer version is on the card: once everything is closed it is to be opened. */
bool ui_opens_again(void);
ui_nap ui_nap_left(void);
/* True while a finger is down or something moves: keep drawing frames. */
bool ui_busy(void);
/* Readable when a background thread has news. */
int ui_wake_fd(void);
void ui_key(unsigned int code, int value);
/* Tells about the finger. Returns false when LVGL must not see this touch. */
bool ui_touch(bool pressed, int x, int y);

#endif
