#ifndef RK_UI_H
#define RK_UI_H

#include <stdbool.h>

#include "http.h"

typedef struct {
    const char *music, *data, *app, *cjk_font;
    const http_server *server, *spare;
    /* What belongs to the Disc's own player: its databases and its Wi-Fi networks. Read, never written. */
    const char *stock_songs, *stock_settings, *stock_wifi;
} ui_options;

/* Needs a registered 360 x 360 display and pointer. */
void ui_start(const ui_options *options);
/* Does what is due. Returns ms until it wants to run again. Call before lv_timer_handler. */
int ui_step(void);
void ui_stop(void);
bool ui_done(void);
/* True while a finger is down or something moves: keep drawing frames. */
bool ui_busy(void);
/* Readable when a background thread has news. */
int ui_wake_fd(void);
void ui_key(unsigned int code, int value);
/* Tells about the finger. Returns false when LVGL must not see this touch. */
bool ui_touch(bool pressed, int x, int y);

#endif
