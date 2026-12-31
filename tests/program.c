/* For the released program itself, loaded before it (see program.sh): the screen is a file, the finger a pipe, and the rest of the
 * Disc is fake_hw.c, which is built into this library too. Every tenth of a second it writes down how the device is. */
#include <dlfcn.h>
#include <fcntl.h>
#include <glob.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#include "fake_hw.h"

static int finger = -1;
static unsigned yoffset = 360; /* the player of the Disc has left its picture in the second half */

static void *next(const char *name) { return dlsym(RTLD_NEXT, name); }
static int real_open(const char *path, int flags, mode_t mode) { static int (*f)(const char *, int, ...); if (!f) *(void **)&f = next("open64"); return f(path, flags, mode); }
static int pretend_open(const char *path, int flags, mode_t mode)
{
    if (!strcmp(path, "/dev/fb0")) return real_open(getenv("LAYAR"), O_RDWR | O_CLOEXEC, 0);
    if (!strcmp(path, "/dev/input/event0")) return finger = real_open(getenv("JARI"), O_RDWR | O_NONBLOCK | O_CLOEXEC, 0);
    return real_open(path, flags, mode);
}
/* Both names, for with 64-bit files the headers turn one into the other. */
#define OPENS(here, name) \
    int here(const char *path, int flags, ...) __asm__(name); \
    int here(const char *path, int flags, ...) { va_list a; va_start(a, flags); mode_t mode = (mode_t)va_arg(a, int); va_end(a); return pretend_open(path, flags, mode); }
OPENS(open_32, "open")
OPENS(open_64, "open64")

typedef int glob_error(const char *, int);
static int pretend_glob(const char *name, const char *pattern, int flags, glob_error *error, glob_t *out)
{
    if (!strcmp(pattern, "/dev/input/event*")) { memset(out, 0, sizeof(*out)); out->gl_pathv = calloc(2, sizeof(char *)); out->gl_pathv[0] = strdup("/dev/input/event0"); out->gl_pathc = 1; return 0; }
    int (*f)(const char *, int, glob_error *, glob_t *); *(void **)&f = next(name); return f(pattern, flags, error, out);
}
#define GLOBS(here, name) \
    int here(const char *pattern, int flags, glob_error *error, glob_t *out) __asm__(name); \
    int here(const char *pattern, int flags, glob_error *error, glob_t *out) { return pretend_glob(name, pattern, flags, error, out); }
GLOBS(glob_32, "glob")
GLOBS(glob_64, "glob64")

ssize_t readlink(const char *path, char *out, size_t size)
{
    static ssize_t (*f)(const char *, char *, size_t); if (!f) *(void **)&f = next("readlink");
    if (strcmp(path, "/proc/self/exe")) return f(path, out, size); /* that would be the emulator */
    const char *me = getenv("PROGRAM"); size_t n = strlen(me); n = n < size ? n : size; memcpy(out, me, n); return (ssize_t)n;
}

int ioctl(int fd, unsigned long what, ...)
{
    static int (*f)(int, unsigned long, void *); if (!f) *(void **)&f = next("ioctl");
    va_list a; va_start(a, what); void *p = va_arg(a, void *); va_end(a);
    struct stat s, screen; bool is_screen = fstat(fd, &s) == 0 && stat(getenv("LAYAR"), &screen) == 0 && s.st_ino == screen.st_ino && s.st_dev == screen.st_dev;
    if (is_screen && what == FBIOGET_VSCREENINFO) {
        struct fb_var_screeninfo *v = p; memset(v, 0, sizeof(*v)); v->xres = v->yres = v->xres_virtual = 360; v->yres_virtual = 720; v->bits_per_pixel = 32; v->yoffset = yoffset;
        v->red.offset = 16; v->green.offset = 8; v->red.length = v->green.length = v->blue.length = 8; return 0;
    }
    if (is_screen && what == FBIOGET_FSCREENINFO) { struct fb_fix_screeninfo *x = p; memset(x, 0, sizeof(*x)); x->smem_len = 360 * 4 * 720; x->line_length = 1440; return 0; }
    if (is_screen && what == FBIOPAN_DISPLAY) { yoffset = ((struct fb_var_screeninfo *)p)->yoffset; return 0; }
    if (is_screen) { /* the panel's pace */
        struct timespec t = {0, 16000000}; nanosleep(&t, NULL);
        if (what == FBIO_WAITFORVSYNC) { clock_gettime(CLOCK_MONOTONIC, &t); *(unsigned long long *)p = (unsigned long long)t.tv_sec * 1000000000ULL + (unsigned long long)t.tv_nsec; }
        return 0;
    }
    if (fd == finger && finger >= 0) { if (_IOC_TYPE(what) == 'E' && _IOC_NR(what) == 0x06) { strcpy(p, "cst816t"); return 8; } return 0; }
    return f(fd, what, p);
}

/* What the device is doing, for the judge outside. */
static void tell(void)
{
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER; const char *to = getenv("KEADAAN"); char path[200]; if (!to) return; snprintf(path, sizeof(path), "%s-", to);
    pthread_mutex_lock(&lock); FILE *f = fopen(path, "we");
    if (f) { fprintf(f, "%u %d %lld %d %d %d %lld\n", yoffset, hw.screen, hw.frames, hw.percent_left, hw.dac_powered, hw.underruns, hw.silent); fclose(f); syscall(SYS_rename, path, to); }
    pthread_mutex_unlock(&lock);
}

/* Keys come as "250 1" through a pipe. */
static void *follow(void *unused)
{
    int keys = real_open(getenv("TOMBOL"), O_RDWR | O_NONBLOCK | O_CLOEXEC, 0);
    for (;;) {
        char in[200]; ssize_t n = read(keys, in, sizeof(in) - 1); int code, value, used; in[n > 0 ? n : 0] = '\0';
        for (char *c = in; sscanf(c, "%d %d%n", &code, &value, &used) == 2; c += used) fake_key(code, value);
        tell(); usleep(100000);
    }
    return unused;
}
__attribute__((constructor)) static void begin(void)
{
    static const long long space[2][2] = {{64000000000LL, 20000000000LL}, {200000000LL, 90000000LL}}; memcpy(hw.space, space, sizeof(space));
    pthread_t t; if (getenv("KEADAAN") && pthread_create(&t, NULL, follow, NULL) == 0) pthread_detach(t);
}
__attribute__((destructor)) static void end(void) { tell(); } /* how it was left */
