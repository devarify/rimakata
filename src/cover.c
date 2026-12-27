#include "cover.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "decoder.h"
#include "util.h"

/* stb_image declares a GIF loader that is not built; that is only noticed at the end of the file. */
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_NO_STDIO
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#define STBI_MAX_DIMENSIONS 5000
#include "stb_image.h"
#pragma GCC diagnostic pop

#define MAX_FILE (12 << 20)
#define SLOTS 7

/* ---- colours ---- */

static double channel(int v)
{
    double c = v / 255.0;
    return c <= 0.03928 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}

static double light(uint32_t c)
{
    return 0.2126 * channel(c >> 16 & 255) + 0.7152 * channel(c >> 8 & 255) + 0.0722 * channel(c & 255);
}

double contrast(uint32_t a, uint32_t b)
{
    double x = light(a), y = light(b);
    return x > y ? (x + 0.05) / (y + 0.05) : (y + 0.05) / (x + 0.05);
}

static uint32_t hsl(double h, double s, double l)
{
    uint32_t out = 0;
    static const int shift[] = {0, 8, 4};
    for (int i = 0; i < 3; ++i) {
        double k = fmod(shift[i] + h / 30, 12), a = s * (l < 1 - l ? l : 1 - l);
        double m = fmin(fmin(k - 3, 9 - k), 1);
        int v = (int)lround(255 * (l - a * (m > -1 ? m : -1)));
        out = out << 8 | (uint32_t)(v < 0 ? 0 : v > 255 ? 255 : v);
    }
    return out;
}

/* Moves the lightness until the text can be read on this ground. */
static uint32_t readable(double h, double s, double l, double step, uint32_t ground, double least)
{
    uint32_t c = hsl(h, s, l);
    while (contrast(c, ground) < least && l > 0 && l < 1) {
        l += step;
        c = hsl(h, s, l < 0 ? 0 : l > 1 ? 1 : l);
    }
    return c;
}

palette palette_from(const uint8_t *rgb, int pixels, uint64_t seed)
{
    double weight[24] = {0}, lights[24] = {0}, count[24] = {0}, total = 0;
    for (int i = 0; i < pixels; ++i) {
        double r = rgb[i * 3] / 255.0, g = rgb[i * 3 + 1] / 255.0, b = rgb[i * 3 + 2] / 255.0;
        double hi = fmax(r, fmax(g, b)), lo = fmin(r, fmin(g, b)), d = hi - lo, l = (hi + lo) / 2;
        if (d < 0.08)
            continue;
        double s = d / (1 - fabs(2 * l - 1) + 1e-9);
        double h = hi == r ? fmod((g - b) / d + 6, 6) : hi == g ? (b - r) / d + 2 : (r - g) / d + 4;
        int k = (int)(h * 4) % 24;
        double w = s * (1 - fabs(2 * l - 1));
        weight[k] += w;
        lights[k] += l;
        count[k] += 1;
        total += w;
    }
    int best = 0;
    for (int k = 1; k < 24; ++k)
        if (weight[k] > weight[best])
            best = k;
    bool grey = pixels == 0 ? false : total < pixels * 0.02;
    double h = pixels == 0 ? (double)(seed % 24) * 15 : best * 15 + 7.5, s = grey ? 0.06 : 1;
    double l = count[best] > 0 ? lights[best] / count[best] : 0;
    palette p;
    /* A cover that is mostly one bright, warm colour keeps it as the ground; all others go dark. */
    if (!grey && pixels && count[best] > pixels * 0.4 && l > 0.45 && l < 0.7 && light(hsl(h, 0.88, 0.57)) > 0.4) {
        p.ground = hsl(h, 0.88, 0.57);
        p.ink = readable(h, 0.9, 0.09, -0.01, p.ground, 7);
        p.dim = readable(h, 0.9, 0.18, -0.01, p.ground, 4.6);
        p.accent = readable(fmod(h + 330, 360), 0.88, 0.34, -0.01, p.ground, 4.6);
        if (contrast(p.ink, p.ground) >= 7)
            return p;
    }
    p.ground = hsl(h, 0.62 * s, 0.13);
    p.ink = readable(h, s, 0.95, 0.01, p.ground, 12);
    p.dim = readable(h, 0.42 * s, 0.74, 0.01, p.ground, 5);
    p.accent = readable(h, s, 0.75, 0.01, p.ground, 5);
    return p;
}

/* ---- pictures ---- */

static bool room_for(double bytes)
{
    char text[2000];
    size_t n = 0;
    FILE *f = fopen("/proc/meminfo", "r");
    if (f) {
        n = fread(text, 1, sizeof(text) - 1, f);
        fclose(f);
    }
    text[n] = '\0';
    char *row = strstr(text, "MemAvailable:");
    return !row || strtod(row + 13, NULL) * 1024 > bytes + (8 << 20);
}

/* Cuts the middle square and averages it down to 164 x 164. */
static bool shrink(const uint8_t *data, size_t length, uint8_t *out)
{
    int w, h, n;
    if (length > MAX_FILE || !stbi_info_from_memory(data, (int)length, &w, &h, &n) || w < 8 || h < 8 ||
        (double)w * h > 16e6 || !room_for((double)w * h * 8))
        return false;
    uint8_t *image = stbi_load_from_memory(data, (int)length, &w, &h, &n, 3);
    if (!image)
        return false;
    int side = w < h ? w : h, left = (w - side) / 2, top = (h - side) / 2;
    for (int y = 0; y < COVER_BIG; ++y)
        for (int x = 0; x < COVER_BIG; ++x) {
            int x0 = x * side / COVER_BIG, x1 = (x + 1) * side / COVER_BIG, y0 = y * side / COVER_BIG, y1 = (y + 1) * side / COVER_BIG;
            if (x1 <= x0)
                x1 = x0 + 1;
            if (y1 <= y0)
                y1 = y0 + 1;
            uint32_t sum[3] = {0}, area = (uint32_t)((x1 - x0) * (y1 - y0));
            for (int v = y0; v < y1; ++v)
                for (int u = x0; u < x1; ++u)
                    for (int c = 0; c < 3; ++c)
                        sum[c] += image[((top + v) * w + left + u) * 3 + c];
            for (int c = 0; c < 3; ++c)
                out[(y * COVER_BIG + x) * 3 + c] = (uint8_t)(sum[c] / area);
        }
    stbi_image_free(image);
    return true;
}

static bool from_folder(const char *path, uint8_t *out)
{
    static const char *const names[] = {"cover.jpg", "folder.jpg", "Cover.jpg", "Folder.jpg", "front.jpg", "cover.png", "folder.png", "Cover.png", "cover.jpeg"};
    char dir[1024], file[1100];
    path_dir(dir, sizeof(dir), path);
    for (size_t i = 0; i < ARRAY_LEN(names); ++i) {
        snprintf(file, sizeof(file), "%s/%s", dir, names[i]);
        size_t length;
        char *data = read_file(file, MAX_FILE, &length);
        bool ok = data && shrink((uint8_t *)data, length, out);
        free(data);
        if (ok)
            return true;
    }
    return false;
}

/* Rings around a lamp, in the album's own colours. */
static void draw_plain(uint8_t *out, const palette *p, uint64_t seed)
{
    double cx = 40 + (double)(seed >> 8 & 63) * 1.3, cy = 120 + (double)(seed >> 16 & 31);
    for (int y = 0; y < COVER_BIG; ++y)
        for (int x = 0; x < COVER_BIG; ++x) {
            double r = hypot(x - cx, y - cy), band = fmod(r, 22);
            double a = r < 26 ? 1 : band < 6 ? fmin(1, fmin(band, 6 - band)) : 0;
            uint32_t back = p->accent, front = r < 26 ? p->ink : p->accent;
            for (int c = 0; c < 3; ++c) {
                int b = (int)(((back >> (16 - c * 8)) & 255) * 0.36), f = front >> (16 - c * 8) & 255;
                out[(y * COVER_BIG + x) * 3 + c] = (uint8_t)(b + (f - b) * a);
            }
        }
}

static uint32_t *shape(const uint8_t *rgb, int size, double radius)
{
    uint32_t *out = malloc((size_t)(size * size) * 4);
    for (int y = 0; out && y < size; ++y)
        for (int x = 0; x < size; ++x) {
            double half = size / 2.0, dx = fabs(x + 0.5 - half) - (half - radius), dy = fabs(y + 0.5 - half) - (half - radius);
            double edge = radius - hypot(dx > 0 ? dx : 0, dy > 0 ? dy : 0) + 0.5;
            uint32_t a = (uint32_t)(255 * (edge < 0 ? 0 : edge > 1 ? 1 : edge));
            double u = (x + 0.5) * COVER_BIG / size - 0.5, v = (y + 0.5) * COVER_BIG / size - 0.5;
            int x0 = u < 0 ? 0 : (int)u, y0 = v < 0 ? 0 : (int)v;
            int x1 = x0 + 1 < COVER_BIG ? x0 + 1 : x0, y1 = y0 + 1 < COVER_BIG ? y0 + 1 : y0;
            double fx = u < 0 ? 0 : u - x0, fy = v < 0 ? 0 : v - y0;
            uint32_t pixel = a;
            for (int c = 0; c < 3; ++c) {
#define AT(px, py) rgb[((py) * COVER_BIG + (px)) * 3 + c]
                double t = AT(x0, y0) * (1 - fx) + AT(x1, y0) * fx, b = AT(x0, y1) * (1 - fx) + AT(x1, y1) * fx;
#undef AT
                pixel = pixel << 8 | (uint32_t)(t * (1 - fy) + b * fy + 0.5);
            }
            out[y * size + x] = pixel;
        }
    return out;
}

cover *cover_make(const char *path, uint64_t id, const char *cache_dir)
{
    enum { BYTES = COVER_BIG * COVER_BIG * 3 };
    uint8_t *rgb = malloc(BYTES);
    cover *c = calloc(1, sizeof(*c));
    if (!rgb || !c) {
        free(rgb);
        free(c);
        return NULL;
    }
    char cached[700];
    snprintf(cached, sizeof(cached), "%s/%016llx.rgb", cache_dir, (unsigned long long)id);
    size_t length = 0;
    char *old = read_file(cached, BYTES, &length);
    bool picture = old && length == BYTES;
    if (picture)
        memcpy(rgb, old, BYTES);
    free(old);
    if (!picture) {
        uint8_t *data = decoder_picture(path, MAX_FILE, &length);
        picture = data && shrink(data, length, rgb);
        free(data);
        picture = picture || from_folder(path, rgb);
        if (picture)
            write_file(cached, rgb, BYTES);
    }
    c->colors = palette_from(rgb, picture ? COVER_BIG * COVER_BIG : 0, id);
    if (!picture)
        draw_plain(rgb, &c->colors, id);
    c->big = shape(rgb, COVER_BIG, 18);
    c->disc = shape(rgb, COVER_DISC, COVER_DISC / 2.0);
    c->side = shape(rgb, COVER_SIDE, 14);
    free(rgb);
    if (!c->big || !c->disc || !c->side) {
        cover_free(c);
        return NULL;
    }
    return c;
}

void cover_free(cover *c)
{
    if (!c)
        return;
    free(c->big);
    free(c->disc);
    free(c->side);
    free(c);
}

/* ---- loading in the background ---- */

static struct {
    uint64_t id, used;
    cover *c;
} slots[SLOTS];
static cover_job wanted[SLOTS];
static int wanted_count;
static uint64_t turn;
static char cache[600];
static bool quit, running;
static pthread_t thread;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static void (*notify)(void);

static int slot_of(uint64_t id)
{
    for (int i = 0; i < SLOTS; ++i)
        if (slots[i].c && slots[i].id == id)
            return i;
    return -1;
}

static void *run(void *unused)
{
    (void)unused;
    pthread_mutex_lock(&lock);
    while (!quit) {
        int next = -1;
        for (int i = 0; i < wanted_count && next < 0; ++i)
            if (wanted[i].id && slot_of(wanted[i].id) < 0)
                next = i;
        if (next < 0) {
            pthread_cond_wait(&wake, &lock);
            continue;
        }
        cover_job job = wanted[next];
        pthread_mutex_unlock(&lock);
        cover *c = cover_make(job.path, job.id, cache);
        pthread_mutex_lock(&lock);
        int empty = -1;
        for (int i = 0; i < SLOTS; ++i)
            if (!slots[i].c)
                empty = i;
        bool still = false;
        for (int i = 0; i < wanted_count; ++i)
            if (wanted[i].id == job.id) {
                still = true;
                if (!c)
                    wanted[i].id = 0; /* out of memory: don't try for ever */
            }
        if (c && still && empty >= 0) {
            slots[empty].id = job.id;
            slots[empty].used = ++turn;
            slots[empty].c = c;
            pthread_mutex_unlock(&lock);
            if (notify)
                notify();
            pthread_mutex_lock(&lock);
        } else
            cover_free(c);
    }
    pthread_mutex_unlock(&lock);
    return NULL;
}

bool covers_start(const char *cache_dir, void (*changed)(void))
{
    snprintf(cache, sizeof(cache), "%s", cache_dir);
    make_dirs(cache_dir);
    notify = changed;
    quit = false;
    wanted_count = 0;
    running = pthread_create(&thread, NULL, run, NULL) == 0;
    return running;
}

void covers_stop(void)
{
    if (!running)
        return;
    pthread_mutex_lock(&lock);
    quit = true;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
    pthread_join(thread, NULL);
    running = false;
    for (int i = 0; i < SLOTS; ++i) {
        cover_free(slots[i].c);
        slots[i].c = NULL;
    }
}

void covers_want(const cover_job *jobs, int count)
{
    pthread_mutex_lock(&lock);
    wanted_count = 0;
    for (int i = 0; i < count && wanted_count < SLOTS; ++i) {
        bool twice = false;
        for (int k = 0; k < wanted_count; ++k)
            twice |= wanted[k].id == jobs[i].id;
        if (jobs[i].id && !twice)
            wanted[wanted_count++] = jobs[i];
    }
    int missing = 0, empty = 0;
    for (int i = 0; i < wanted_count; ++i) {
        int s = slot_of(wanted[i].id);
        if (s >= 0)
            slots[s].used = ++turn;
        else
            ++missing;
    }
    for (int i = 0; i < SLOTS; ++i)
        empty += !slots[i].c;
    for (; empty < missing; ++empty) {
        int oldest = -1;
        for (int i = 0; i < SLOTS; ++i) {
            bool keep = false;
            for (int k = 0; k < wanted_count; ++k)
                keep |= wanted[k].id == slots[i].id;
            if (slots[i].c && !keep && (oldest < 0 || slots[i].used < slots[oldest].used))
                oldest = i;
        }
        if (oldest < 0)
            break;
        cover_free(slots[oldest].c);
        slots[oldest].c = NULL;
    }
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
}

const cover *covers_get(uint64_t id)
{
    pthread_mutex_lock(&lock);
    int s = id ? slot_of(id) : -1;
    const cover *c = s < 0 ? NULL : slots[s].c;
    pthread_mutex_unlock(&lock);
    return c;
}
