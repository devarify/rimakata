#include "wifi.h"

#include <ctype.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "http.h"
#include "store.h"
#include "util.h"

#define MAX_SAVED 12

static char script_path[600];
static bool is_up;

void wifi_init(const char *script)
{
    snprintf(script_path, sizeof(script_path), "%s", script);
    is_up = false;
}

/* Runs wifi.sh and collects its output. Returns the exit code, -1 on time-out or stop. */
static int run(const char *command, char *out, size_t size, int limit_ms, atomic_bool *stop)
{
    char config[600];
    store_path("wifi.conf", config, sizeof(config));
    int pipes[2];
    if (pipe2(pipes, O_CLOEXEC))
        return -1;
    pid_t child = fork();
    if (child == 0) {
        setpgid(0, 0);
        int nothing = open("/dev/null", O_RDWR);
        dup2(nothing, 0);
        dup2(pipes[1], 1);
        sigset_t none;
        sigemptyset(&none);
        sigprocmask(SIG_SETMASK, &none, NULL);
        signal(SIGPIPE, SIG_DFL);
        execl("/bin/sh", "sh", script_path, command, config, (char *)NULL);
        _exit(127);
    }
    close(pipes[1]);
    if (child < 0) {
        close(pipes[0]);
        return -1;
    }
    setpgid(child, child);
    size_t used = 0;
    uint64_t end = now_ms() + (uint64_t)limit_ms;
    bool closed = false;
    while (!closed && now_ms() < end && !(stop && *stop)) {
        struct pollfd p = {.fd = pipes[0], .events = POLLIN};
        if (poll(&p, 1, 200) <= 0)
            continue;
        char spill[256];
        bool full = used + 1 >= size;
        ssize_t n = read(pipes[0], full ? spill : out + used, full ? sizeof(spill) : size - 1 - used);
        if (n <= 0)
            closed = true;
        else if (!full)
            used += (size_t)n;
    }
    close(pipes[0]);
    if (size)
        out[used] = '\0';
    if (!closed)
        kill(-child, SIGTERM);
    int status = 0;
    for (int i = 0; waitpid(child, &status, WNOHANG) == 0; ++i) {
        if (i == 150)
            kill(-child, SIGKILL);
        usleep(20000);
    }
    return closed && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

typedef struct {
    char hex[65], key[65]; /* key empty: open network */
} saved_net;

static int load_saved(saved_net *list)
{
    char path[600];
    char *data = read_file(store_path("wifi.conf", path, sizeof(path)), 8192, NULL);
    int count = 0;
    for (char *p = data; p && (p = strstr(p, "\tssid=")) && count < MAX_SAVED;) {
        saved_net n = {0};
        p += 6;
        size_t k = strspn(p, "0123456789abcdef");
        char *end = strchr(p, '}'), *psk = strstr(p, "\tpsk=");
        if (k && k <= 64 && k % 2 == 0) {
            memcpy(n.hex, p, k);
            if (psk && end && psk < end && strspn(psk + 5, "0123456789abcdef") == 64)
                memcpy(n.key, psk + 5, 64);
            list[count++] = n;
        }
    }
    free(data);
    return count;
}

static bool store_saved(const saved_net *list, int count)
{
    char data[4096], path[600];
    int n = snprintf(data, sizeof(data), "ctrl_interface=/tmp/rimakata-wifi/ctrl\nupdate_config=0\n");
    for (int i = 0; i < count; ++i) {
        n += snprintf(data + n, sizeof(data) - (size_t)n, "network={\n\tssid=%s\n", list[i].hex);
        n += list[i].key[0] ? snprintf(data + n, sizeof(data) - (size_t)n, "\tkey_mgmt=WPA-PSK\n\tpsk=%s\n}\n", list[i].key)
                            : snprintf(data + n, sizeof(data) - (size_t)n, "\tkey_mgmt=NONE\n}\n");
    }
    return write_file(store_path("wifi.conf", path, sizeof(path)), data, (size_t)n);
}

bool wifi_has_saved(void)
{
    saved_net list[MAX_SAVED];
    return load_saved(list) > 0;
}

static size_t from_hex(const char *hex, unsigned char *out)
{
    size_t n = strlen(hex) / 2;
    if (n > 32)
        n = 32;
    for (size_t i = 0; i < n; ++i) {
        unsigned int byte = 0;
        sscanf(hex + i * 2, "%2x", &byte);
        out[i] = (unsigned char)byte;
    }
    return n;
}

bool wifi_save(const char *hex, const char *password)
{
    saved_net list[MAX_SAVED + 1], add = {0};
    unsigned char name[33];
    size_t length = strlen(password);
    if (!*hex || strlen(hex) > 64 || (length && (length < 8 || length > 63)))
        return false;
    snprintf(add.hex, sizeof(add.hex), "%s", hex);
    if (length && !http_wifi_key(password, name, from_hex(hex, name), add.key))
        return false;
    wifi_forget(hex);
    int count = load_saved(list + 1);
    if (count == MAX_SAVED)
        --count;
    list[0] = add; /* the newest is tried first */
    return store_saved(list, count + 1);
}

void wifi_forget(const char *hex)
{
    saved_net list[MAX_SAVED];
    int count = load_saved(list), kept = 0;
    for (int i = 0; i < count; ++i)
        if (strcmp(list[i].hex, hex))
            list[kept++] = list[i];
    if (kept != count)
        store_saved(list, kept);
}

bool wifi_import(const char *path)
{
    char *data = read_file(path, 1000, NULL);
    if (!data)
        return false;
    char *name = data;
    if (!strncmp(name, "\xEF\xBB\xBF", 3))
        name += 3;
    char *password = name + strcspn(name, "\r\n");
    if (*password) {
        *password++ = '\0';
        password += strspn(password, "\r\n");
        password[strcspn(password, "\r\n")] = '\0';
    }
    char hex[65] = "";
    size_t n = strlen(name);
    bool ok = n > 0 && n <= 32;
    for (size_t i = 0; ok && i < n; ++i)
        sprintf(hex + i * 2, "%02x", (unsigned char)name[i]);
    ok = ok && wifi_save(hex, password);
    free(data);
    return ok;
}

/* wpa_cli prints unusual bytes as \xNN. */
static size_t unescape(const char *in, unsigned char *out)
{
    size_t n = 0;
    while (*in && n < 32) {
        unsigned int byte;
        if (in[0] == '\\' && in[1] == 'x' && isxdigit((unsigned char)in[2]) && isxdigit((unsigned char)in[3])) {
            sscanf(in + 2, "%2x", &byte);
            out[n++] = (unsigned char)byte;
            in += 4;
        } else if (in[0] == '\\' && in[1]) {
            out[n++] = in[1] == 'n' ? '\n' : in[1] == 't' ? '\t' : in[1] == 'r' ? '\r' : in[1] == 'e' ? 27 : (unsigned char)in[1];
            in += 2;
        } else
            out[n++] = (unsigned char)*in++;
    }
    out[n] = 0;
    return n;
}

int wifi_scan(wifi_net *list, int max, atomic_bool *stop)
{
    static char out[16384];
    if (run("scan", out, sizeof(out), 30000, stop) != 0)
        return -1;
    is_up = true;
    saved_net saved[MAX_SAVED];
    int known = load_saved(saved), count = 0;
    char *next = NULL;
    for (char *row = strtok_r(out, "\n", &next); row; row = strtok_r(NULL, "\n", &next)) {
        /* bssid, frequency, signal, flags, name */
        char *field[5];
        int n = 0;
        for (char *p = row; p && n < 5; ++n) {
            field[n] = p;
            if (n < 4 && (p = strchr(p, '\t')))
                *p++ = '\0';
            else if (n == 4)
                p = NULL;
        }
        if (n < 5 || strlen(field[0]) != 17 || !*field[4])
            continue;
        unsigned char raw[33];
        size_t length = unescape(field[4], raw);
        wifi_net w = {.signal = atoi(field[2])};
        bool blank = true;
        for (size_t i = 0; i < length; ++i) {
            sprintf(w.hex + i * 2, "%02x", raw[i]);
            blank &= raw[i] == 0;
        }
        if (blank)
            continue;
        text_clean(w.name, sizeof(w.name), (char *)raw);
        bool secured = strstr(field[3], "WPA") || strstr(field[3], "WEP") || strstr(field[3], "RSN") || strstr(field[3], "SAE") || strstr(field[3], "OWE");
        w.open = !secured;
        w.usable = w.open || strstr(field[3], "PSK");
        for (int i = 0; i < known; ++i)
            w.saved |= !strcmp(saved[i].hex, w.hex);
        int at = 0;
        while (at < count && strcmp(list[at].hex, w.hex))
            ++at;
        if (at == count) {
            if (count == max)
                continue;
            list[count++] = w;
        } else if (list[at].signal < w.signal)
            list[at] = w;
    }
    for (int i = 1; i < count; ++i) /* saved first, then the strongest */
        for (int k = i; k > 0 && (list[k].saved > list[k - 1].saved ||
                                  (list[k].saved == list[k - 1].saved && list[k].signal > list[k - 1].signal)); --k) {
            wifi_net t = list[k];
            list[k] = list[k - 1];
            list[k - 1] = t;
        }
    return count;
}

wifi_result wifi_up(atomic_bool *stop)
{
    if (!wifi_has_saved())
        return WIFI_NO_NETWORK;
    char out[256];
    is_up = true;
    return run("up", out, sizeof(out), 45000, stop) == 0 ? WIFI_OK : WIFI_FAILED;
}

void wifi_down(void)
{
    char out[64];
    if (is_up)
        run("down", out, sizeof(out), 8000, NULL);
    is_up = false;
}
