#ifndef RK_HTTP_H
#define RK_HTTP_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>

typedef struct {
    const char *host, *port;
    const char *extra_root; /* PEM, for tests only */
} http_server;

bool http_init(void);
void http_free(void);
/* HTTPS GET. Returns the status code, or -1 when there is no usable answer. *body is NUL-terminated; caller frees. */
int http_get(const http_server *server, const char *path, char **body, atomic_bool *stop);
/* Adds text to out, encoded for a query string. False when it doesn't fit. */
bool http_encode(char *out, size_t size, const char *text);
/* WPA2 key from a password, as 64 hex digits. */
bool http_wifi_key(const char *password, const unsigned char *ssid, size_t ssid_length, char out[65]);
/* Splits an HTTP/1.x answer. Edits data in place. Returns the status, or -1. */
int http_parse(char *data, size_t length, char **body);

#endif
