#ifndef RK_WIFI_H
#define RK_WIFI_H

#include <stdatomic.h>
#include <stdbool.h>

typedef struct {
    char name[33 * 3];   /* for the screen */
    char hex[65];        /* the real name */
    int signal;
    bool open, usable, saved;
} wifi_net;

typedef enum { WIFI_OK, WIFI_NO_NETWORK, WIFI_FAILED } wifi_result;

/* Everything here blocks, so it runs on the network thread. The radio is only on between up/scan and down. */
void wifi_init(const char *script);
bool wifi_has_saved(void);
int wifi_scan(wifi_net *list, int max, atomic_bool *stop);
wifi_result wifi_up(atomic_bool *stop);
void wifi_down(void);
/* Empty password: open network. False when the password can't be right. */
bool wifi_save(const char *hex, const char *password);
void wifi_forget(const char *hex);
/* First line the name, second line the password. */
bool wifi_import(const char *path);

#endif
