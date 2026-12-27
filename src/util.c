#include "util.h"

#include <errno.h>
#include <fcntl.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifdef RK_TEST
atomic_ullong time_skip; /* lets tests jump ahead */
#define SKIP time_skip
#else
#define SKIP 0
#endif

uint64_t now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000 + SKIP;
}

uint64_t hash_text(const char *text)
{
    uint64_t h = 1469598103934665603ULL;
    for (; *text; ++text)
        h = (h ^ (unsigned char)*text) * 1099511628211ULL;
    return h;
}

char *read_file(const char *path, size_t max, size_t *length)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return NULL;
    struct stat st;
    if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode) || st.st_size < 0 || (uint64_t)st.st_size > max) {
        close(fd);
        return NULL;
    }
    size_t size = (size_t)st.st_size, used = 0;
    char *data = malloc(size + 1);
    while (data && used < size) {
        ssize_t n = read(fd, data + used, size - used);
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0) {
            free(data);
            data = NULL;
        }
        if (n <= 0)
            break;
        used += (size_t)n;
    }
    close(fd);
    if (!data)
        return NULL;
    data[used] = '\0';
    if (length)
        *length = used;
    return data;
}

bool write_file(const char *path, const void *data, size_t length)
{
    char temp[1100];
    if ((size_t)snprintf(temp, sizeof(temp), "%s.tmp", path) >= sizeof(temp))
        return false;
    int fd = open(temp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0)
        return false;
    const char *p = data;
    size_t left = length;
    while (left) {
        ssize_t n = write(fd, p, left);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;
        p += n;
        left -= (size_t)n;
    }
    bool ok = left == 0 && fsync(fd) == 0;
    ok = close(fd) == 0 && ok;
    ok = ok && rename(temp, path) == 0;
    if (!ok)
        unlink(temp);
    return ok;
}

bool file_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

bool make_dirs(const char *path)
{
    char buf[1024];
    if ((size_t)snprintf(buf, sizeof(buf), "%s", path) >= sizeof(buf))
        return false;
    for (char *p = buf + 1; *p; ++p) {
        if (*p != '/')
            continue;
        *p = '\0';
        if (mkdir(buf, 0700) < 0 && errno != EEXIST)
            return false;
        *p = '/';
    }
    return mkdir(buf, 0700) == 0 || errno == EEXIST;
}

char *text_dup(const char *text)
{
    return strdup(text ? text : "");
}

static int utf8_length(const unsigned char *s)
{
    int n = s[0] < 0x80 ? 1 : (s[0] & 0xE0) == 0xC0 && s[0] >= 0xC2 ? 2 : (s[0] & 0xF0) == 0xE0 ? 3
            : (s[0] & 0xF8) == 0xF0 && s[0] <= 0xF4 ? 4 : 0;
    for (int i = 1; i < n; ++i)
        if ((s[i] & 0xC0) != 0x80)
            return 0;
    if (n == 3 && ((s[0] == 0xE0 && s[1] < 0xA0) || (s[0] == 0xED && s[1] > 0x9F)))
        return 0;
    if (n == 4 && ((s[0] == 0xF0 && s[1] < 0x90) || (s[0] == 0xF4 && s[1] > 0x8F)))
        return 0;
    return n;
}

void text_clean(char *out, size_t size, const char *in)
{
    size_t used = 0;
    const unsigned char *s = (const unsigned char *)(in ? in : "");
    while (*s == ' ' || *s == '\t')
        ++s;
    while (*s) {
        int n = utf8_length(s);
        size_t need = n ? (size_t)n : 1;
        if (used + need >= size)
            break;
        if (n == 0)
            out[used++] = '?', ++s;
        else if (n == 1)
            out[used++] = *s < 0x20 || *s == 0x7F ? ' ' : (char)*s, ++s;
        else {
            memcpy(out + used, s, need);
            used += need;
            s += need;
        }
    }
    while (used && out[used - 1] == ' ')
        --used;
    out[used] = '\0';
}

const char *path_name(const char *path)
{
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

void path_dir(char *out, size_t size, const char *path)
{
    const char *name = path_name(path);
    size_t n = name > path ? (size_t)(name - path - 1) : 0;
    if (n >= size)
        n = size - 1;
    memcpy(out, path, n);
    out[n] = '\0';
}

void path_stem(char *out, size_t size, const char *path)
{
    snprintf(out, size, "%s", path);
    char *name = strrchr(out, '/');
    char *dot = strrchr(name ? name + 1 : out, '.');
    if (dot && dot != (name ? name + 1 : out))
        *dot = '\0';
}

bool has_ext(const char *path, const char *ext)
{
    const char *dot = strrchr(path_name(path), '.');
    return dot && strcasecmp(dot + 1, ext) == 0;
}
