#ifndef RK_BT_H
#define RK_BT_H

#include <stdbool.h>

/* Bluetooth headphones through the firmware's own BlueZ and BlueALSA. The launcher stops both when an app opens, so
 * bt.sh starts them again; what was paired on the Disc is known here too. */
typedef enum { BT_OFF, BT_STARTING, BT_READY, BT_SCANNING, BT_CONNECTING, BT_CONNECTED } bt_state;
typedef enum { BT_FINE, BT_NO_START, BT_NO_LINK } bt_problem;

typedef struct {
    char address[18], name[100];
    bool paired;
} bt_device;

typedef struct {
    bt_state state;
    bt_problem problem;  /* of the last thing that was tried */
    char linked[18];     /* in use, or being connected */
    int count;
    bt_device list[24];
} bt_status;

bool bt_start(const char *script, void (*changed)(void));
void bt_stop(void);
void bt_get(bt_status *out);
/* These return at once; the answer shows up in bt_get. */
void bt_turn(bool on);
void bt_scan(void);
void bt_connect(const char *address);
void bt_disconnect(void);
/* "AA:BB:CC:DD:EE:FF" and nothing else, for it ends up in commands. */
bool bt_is_address(const char *s);

#endif
