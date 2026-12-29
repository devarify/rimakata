#include "jpeg.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { MOST_MEMORY = 12 << 20, FAST = 9 };

typedef struct {
    bool ready;
    uint16_t fast[1 << FAST]; /* length << 8 | symbol */
    uint32_t end[17];         /* first code of the next length, moved to the top of 16 bits */
    int shift[17], count;
    uint8_t symbols[256];
} huffman;

typedef struct {
    int id, h, v, table;
    int across, down;   /* blocks, filled up to whole MCUs */
    int nx, ny;         /* pixels made of one block */
    uint8_t *pixels;
    int16_t *first;     /* progressive: the DC values */
    const huffman *dc, *ac;
    int before;
} part;

typedef struct {
    FILE *f;
    size_t left;
    uint8_t buffer[16384];
    size_t at, have;
    uint32_t bits;
    int count, marker, made_up;
    bool ended;

    uint16_t quant[4][64];
    huffman tables[2][4];
    part parts[3];
    int w, h, parts_count, wide, high, restart, shrink;
    bool progressive, adobe_rgb;
    int64_t blocks, done;
    int32_t wave[4][8][8]; /* for 1, 2, 4 and 8 pixels */
    atomic_bool *stop;
} jpeg;

static const uint8_t order[64] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
                                  35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};

/* ---- bytes and bits ---- */

static int byte(jpeg *j)
{
    if (j->at == j->have) {
        size_t want = j->left < sizeof(j->buffer) ? j->left : sizeof(j->buffer);
        j->have = want ? fread(j->buffer, 1, want, j->f) : 0;
        j->at = 0;
        j->left = j->have ? j->left - j->have : 0;
        if (!j->have) {
            j->ended = true;
            return -1;
        }
    }
    return j->buffer[j->at++];
}

static int word(jpeg *j)
{
    int a = byte(j), b = byte(j);
    return b < 0 ? -1 : a << 8 | b;
}

static void fill(jpeg *j)
{
    while (j->count <= 24) {
        int b = j->marker || j->ended ? -1 : byte(j);
        if (b == 0xFF) {
            int next;
            while ((next = byte(j)) == 0xFF)
                ;
            if (next > 0) {
                j->marker = next;
                b = -1;
            }
        }
        if (b < 0) { /* the data is over; zeros go on so that the last codes can be read */
            b = 0;
            j->made_up += 8;
        }
        j->bits |= (uint32_t)b << (24 - j->count);
        j->count += 8;
    }
}

static void skip(jpeg *j, int n)
{
    j->bits <<= n;
    j->count -= n;
}

static int take(jpeg *j, int n)
{
    if (!n)
        return 0;
    if (j->count < n)
        fill(j);
    int v = (int)(j->bits >> (32 - n));
    skip(j, n);
    return v;
}

static int extended(jpeg *j, int n)
{
    int v = take(j, n);
    return n && v < 1 << (n - 1) ? v - (1 << n) + 1 : v;
}

static int symbol(jpeg *j, const huffman *t)
{
    if (j->count < 16)
        fill(j);
    int e = t->fast[j->bits >> (32 - FAST)];
    if (e) {
        skip(j, e >> 8);
        return e & 255;
    }
    uint32_t top = j->bits >> 16;
    for (int n = FAST + 1; n <= 16; ++n)
        if (top < t->end[n]) {
            int i = (int)(top >> (16 - n)) + t->shift[n];
            skip(j, n);
            return i >= 0 && i < t->count ? t->symbols[i] : -1;
        }
    return -1;
}

static void forget_bits(jpeg *j)
{
    j->bits = 0;
    j->count = j->made_up = 0;
    for (int i = 0; i < j->parts_count; ++i)
        j->parts[i].before = 0;
}

/* The next marker; one that was met while reading codes counts too. */
static int next_marker(jpeg *j)
{
    int m = j->marker;
    j->marker = 0;
    while (!m) {
        int b;
        while ((b = byte(j)) >= 0 && b != 0xFF)
            ;
        while (b == 0xFF)
            b = byte(j);
        if (b < 0)
            return -1;
        m = b;
    }
    return m;
}

/* ---- headers ---- */

static bool read_huffman(jpeg *j, int n)
{
    while (n >= 17) {
        int head = byte(j), total = 0, code = 0, at = 0;
        uint8_t counts[17] = {0};
        for (int i = 1; i <= 16; ++i) {
            int c = byte(j);
            total += counts[i] = (uint8_t)(c < 0 ? 0 : c);
        }
        n -= 17 + total;
        if (head < 0 || (head & 15) > 3 || head >> 4 > 1 || total > 256 || n < 0)
            return false;
        huffman *t = &j->tables[head >> 4][head & 15];
        memset(t, 0, sizeof(*t));
        t->count = total;
        for (int i = 0; i < total; ++i)
            t->symbols[i] = (uint8_t)byte(j);
        for (int l = 1; l <= 16; ++l, code <<= 1) {
            t->shift[l] = at - code;
            for (int i = 0; i < counts[l]; ++i, ++code, ++at) {
                if (code >= 1 << l)
                    return false;
                if (l <= FAST)
                    for (int k = 0; k < 1 << (FAST - l); ++k)
                        t->fast[code << (FAST - l) | k] = (uint16_t)(l << 8 | t->symbols[at]);
            }
            t->end[l] = (uint32_t)code << (16 - l);
        }
        t->ready = true;
    }
    return n == 0;
}

static bool read_quant(jpeg *j, int n)
{
    while (n >= 65) {
        int head = byte(j), wide = head >> 4;
        n -= wide ? 129 : 65;
        if (head < 0 || (head & 15) > 3 || wide > 1 || n < 0)
            return false;
        for (int i = 0; i < 64; ++i) {
            int v = wide ? word(j) : byte(j);
            j->quant[head & 15][order[i]] = (uint16_t)(v < 0 ? 0 : v);
        }
    }
    return n == 0;
}

static bool read_frame(jpeg *j, int n, int least, bool coarse)
{
    int deep = byte(j);
    j->h = word(j);
    j->w = word(j);
    int count = byte(j);
    if (deep != 8 || j->w < 8 || j->h < 8 || (int64_t)j->w * j->h > 100000000 || (count != 1 && count != 3) || n != 6 + 3 * count || j->parts_count)
        return false;
    j->wide = j->high = 1;
    for (int i = 0; i < count; ++i) {
        part *p = &j->parts[i];
        p->id = byte(j);
        int hv = byte(j);
        p->table = byte(j);
        p->h = hv >> 4;
        p->v = hv & 15;
        if (hv < 0 || p->h < 1 || p->h > 4 || p->v < 1 || p->v > 4 || p->table < 0 || p->table > 3)
            return false;
        j->wide = p->h > j->wide ? p->h : j->wide;
        j->high = p->v > j->high ? p->v : j->high;
    }
    if (count == 1)
        j->wide = j->high = j->parts[0].h = j->parts[0].v = 1;
    int side = j->w < j->h ? j->w : j->h;
    j->shrink = 8;
    if (j->progressive && !coarse && side / 8 < least)
        return false;
    while (!j->progressive && j->shrink > 1 && side / j->shrink < least)
        j->shrink /= 2;
    int mcus_x = (j->w + 8 * j->wide - 1) / (8 * j->wide), mcus_y = (j->h + 8 * j->high - 1) / (8 * j->high);
    int64_t memory = (int64_t)(j->w / j->shrink) * (j->h / j->shrink) * 3;
    for (int i = 0; i < count; ++i) {
        part *p = &j->parts[i];
        p->across = mcus_x * p->h;
        p->down = mcus_y * p->v;
        p->nx = p->ny = 8 / j->shrink;
        /* Colours are often stored at half size: then their blocks shrink less and stay just as sharp. */
        while (!j->progressive && p->nx < 8 && p->nx * 2 * p->h * j->shrink <= 8 * j->wide)
            p->nx *= 2;
        while (!j->progressive && p->ny < 8 && p->ny * 2 * p->v * j->shrink <= 8 * j->high)
            p->ny *= 2;
        memory += (int64_t)p->across * p->down * (p->nx * p->ny + (j->progressive ? 2 : 0));
        j->blocks += (int64_t)p->across * p->down;
    }
    if (memory > MOST_MEMORY)
        return false;
    for (int i = 0; i < count; ++i) {
        part *p = &j->parts[i];
        size_t blocks = (size_t)p->across * (size_t)p->down;
        p->pixels = malloc(blocks * (size_t)(p->nx * p->ny));
        p->first = j->progressive ? calloc(blocks, sizeof(int16_t)) : NULL;
        j->parts_count = i + 1;
        if (!p->pixels || (j->progressive && !p->first))
            return false;
        memset(p->pixels, 128, blocks * (size_t)(p->nx * p->ny));
    }
    for (int k = 0; k < 4; ++k)
        for (int x = 0; x < 1 << k; ++x)
            for (int u = 0; u < 1 << k; ++u)
                j->wave[k][x][u] = (int32_t)lround(2048 * (u ? 0.5 * cos((2 * x + 1) * u * M_PI / (2 << k)) : 0.35355339));
    return true;
}

/* ---- blocks ---- */

static uint8_t clamp(int v)
{
    return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}

static int step(int nx)
{
    return nx == 1 ? 0 : nx == 2 ? 1 : nx == 4 ? 2 : 3;
}

/* Back from waves to pixels, using only the slow waves when fewer pixels are wanted. */
static void draw_block(jpeg *j, const part *p, const int *c, uint8_t *out)
{
    int nx = p->nx, ny = p->ny, width = p->across * nx, rows[8][8];
    if (nx == 1 && ny == 1) {
        *out = clamp(128 + ((c[0] + 4) >> 3));
        return;
    }
    const int32_t (*across)[8] = (const int32_t (*)[8])j->wave[step(nx)], (*down)[8] = (const int32_t (*)[8])j->wave[step(ny)];
    int wide = 1, high = 1; /* most blocks have only a few slow waves; the others add nothing */
    for (int v = 0; v < ny; ++v)
        for (int u = 0; u < nx; ++u)
            if (c[v * 8 + u]) {
                high = v + 1;
                wide = u >= wide ? u + 1 : wide;
            }
    for (int v = 0; v < high; ++v)
        for (int x = 0; x < nx; ++x) {
            int sum = 0;
            for (int u = 0; u < wide; ++u)
                sum += c[v * 8 + u] * across[x][u];
            rows[v][x] = sum >> 8;
        }
    for (int y = 0; y < ny; ++y, out += width)
        for (int x = 0; x < nx; ++x) {
            int sum = (128 << 14) + (1 << 13);
            for (int v = 0; v < high; ++v)
                sum += rows[v][x] * down[y][v];
            out[x] = clamp(sum >> 14);
        }
}

static int scaled(int value, int quant)
{
    int v = value * quant; /* 16 bits times 16 bits */
    return v < -4095 ? -4095 : v > 4095 ? 4095 : v;
}

static bool read_block(jpeg *j, part *p, int x, int y)
{
    const uint16_t *q = j->quant[p->table];
    int c[64] = {0};
    int n = symbol(j, p->dc);
    if (n < 0 || n > 15)
        return false;
    p->before = (int16_t)(p->before + extended(j, n));
    c[0] = scaled(p->before, q[0]);
    for (int k = 1; k < 64; ++k) {
        int s = symbol(j, p->ac);
        if (s < 0)
            return false;
        int zeros = s >> 4, size = s & 15;
        if (!size) {
            if (zeros < 15)
                break;
            k += 15;
            continue;
        }
        k += zeros;
        if (k > 63)
            return false;
        int v = extended(j, size), at = order[k];
        c[at] = scaled(v, q[at]);
    }
    draw_block(j, p, c, p->pixels + (size_t)y * (size_t)p->ny * (size_t)(p->across * p->nx) + (size_t)x * (size_t)p->nx);
    return true;
}

static bool read_first(jpeg *j, part *p, int x, int y, int high, int low)
{
    int16_t *value = &p->first[(size_t)y * (size_t)p->across + (size_t)x];
    if (high) {
        *value = (int16_t)(*value | take(j, 1) << low);
        return true;
    }
    int n = symbol(j, p->dc);
    if (n < 0 || n > 15)
        return false;
    p->before = (int16_t)(p->before + extended(j, n));
    *value = (int16_t)(p->before * (1 << low));
    return true;
}

/* False when nothing more can be read. What a broken scan did bring stays. */
static bool read_scan(jpeg *j, int n)
{
    part *use[3];
    int count = byte(j);
    if (count < 1 || count > j->parts_count || n != 4 + 2 * count)
        return false;
    for (int i = 0; i < count; ++i) {
        int id = byte(j), t = byte(j), found = -1;
        for (int k = 0; k < j->parts_count; ++k)
            if (j->parts[k].id == id)
                found = k;
        for (int k = 0; k < i; ++k)
            if (found >= 0 && use[k] == &j->parts[found])
                found = -1;
        if (found < 0 || t < 0 || t >> 4 > 3 || (t & 15) > 3)
            return false;
        use[i] = &j->parts[found];
        use[i]->dc = &j->tables[0][t >> 4];
        use[i]->ac = &j->tables[1][t & 15];
    }
    int from = byte(j), to = byte(j), bits = byte(j), high = bits >> 4, low = bits & 15;
    if (bits < 0 || low > 13)
        return false;
    (void)to;
    if (j->progressive && from)
        return true; /* finer detail; the next marker is looked for */
    for (int i = 0; i < count; ++i)
        if ((!high && !use[i]->dc->ready) || (!j->progressive && !use[i]->ac->ready))
            return false;
    int across = (j->w + 8 * j->wide - 1) / (8 * j->wide), down = (j->h + 8 * j->high - 1) / (8 * j->high);
    if (count == 1) { /* alone, a part leaves out the blocks that only fill up */
        across = ((j->w * use[0]->h + j->wide - 1) / j->wide + 7) / 8;
        down = ((j->h * use[0]->v + j->high - 1) / j->high + 7) / 8;
    }
    forget_bits(j);
    j->marker = 0;
    int left = j->restart;
    for (int y = 0; y < down; ++y) {
        if (*j->stop)
            return false;
        for (int x = 0; x < across; ++x) {
            if (j->restart && !left) {
                int m = next_marker(j);
                if (m < 0xD0 || m > 0xD7) {
                    j->marker = m < 0 ? 0 : m;
                    return m >= 0;
                }
                forget_bits(j);
                left = j->restart;
            }
            --left;
            for (int i = 0; i < count; ++i) {
                part *p = use[i];
                int h = count == 1 ? 1 : p->h, v = count == 1 ? 1 : p->v;
                for (int k = 0; k < h * v; ++k) {
                    int bx = x * h + k % h, by = y * v + k / h;
                    if (!(j->progressive ? read_first(j, p, bx, by, high, low) : read_block(j, p, bx, by)))
                        return true;
                    j->done += !high;
                }
            }
            if (j->made_up - j->count > 32)
                return true; /* cut off */
        }
    }
    return true;
}

static uint8_t *to_rgb(jpeg *j, int *w, int *h)
{
    *w = j->w / j->shrink;
    *h = j->h / j->shrink;
    uint8_t *out = malloc((size_t)*w * (size_t)*h * 3), *o = out;
    if (!out)
        return NULL;
    bool plain = j->parts_count == 3 && (j->adobe_rgb || (j->parts[0].id == 'R' && j->parts[1].id == 'G' && j->parts[2].id == 'B'));
    int box = 8 / j->shrink;
    uint16_t *from = malloc((size_t)*w * 3 * sizeof(*from)); /* which column of each part a pixel takes */
    if (!from) {
        free(out);
        return NULL;
    }
    for (int i = 0; i < j->parts_count; ++i)
        for (int x = 0; x < *w; ++x)
            from[x * 3 + i] = (uint16_t)(x * j->parts[i].h * j->parts[i].nx / (j->wide * box));
    for (int y = 0; y < *h; ++y) {
        const uint8_t *row[3] = {0};
        for (int i = 0; i < j->parts_count; ++i) {
            const part *p = &j->parts[i];
            row[i] = p->pixels + (size_t)(y * p->v * p->ny / (j->high * box)) * (size_t)(p->across * p->nx);
        }
        const uint16_t *u = from;
        for (int x = 0; x < *w; ++x, o += 3, u += 3) {
            int c[3] = {row[0][u[0]], 128, 128};
            if (row[2]) {
                c[1] = row[1][u[1]];
                c[2] = row[2][u[2]];
            }
            if (plain) {
                for (int i = 0; i < 3; ++i)
                    o[i] = (uint8_t)c[i];
                continue;
            }
            int l = (c[0] << 16) + 32768, b = c[1] - 128, r = c[2] - 128;
            o[0] = clamp((l + 91881 * r) >> 16);
            o[1] = clamp((l - 22554 * b - 46802 * r) >> 16);
            o[2] = clamp((l + 116130 * b) >> 16);
        }
    }
    free(from);
    return out;
}

static bool read_all(jpeg *j, int least, bool coarse)
{
    if (byte(j) != 0xFF || byte(j) != 0xD8)
        return false;
    for (int i = 0; i < 2000 && !*j->stop; ++i) {
        int m = next_marker(j);
        if (m < 0 || m == 0xD9)
            break;
        if (m == 0x01 || (m >= 0xD0 && m <= 0xD8))
            continue;
        int n = word(j) - 2;
        if (n < 0)
            break;
        bool good = true;
        if (m == 0xC4)
            good = read_huffman(j, n);
        else if (m == 0xDB)
            good = read_quant(j, n);
        else if (m == 0xDD && n == 2)
            j->restart = word(j) & 0xFFFF;
        else if (m == 0xC0 || m == 0xC1 || m == 0xC2) {
            j->progressive = m == 0xC2;
            if (!read_frame(j, n, least, coarse))
                return false;
        } else if (m == 0xDA) {
            if (!j->parts_count)
                return false;
            good = read_scan(j, n);
        } else if (m >= 0xC3 && m <= 0xCF)
            return false; /* kinds nobody uses for covers */
        else if (m == 0xEE && n >= 12) {
            uint8_t a[12];
            for (int k = 0; k < 12; ++k)
                a[k] = (uint8_t)byte(j);
            j->adobe_rgb = !memcmp(a, "Adobe", 5) && a[11] == 0;
            for (n -= 12; n > 0 && byte(j) >= 0; --n)
                ;
        } else
            for (; n > 0 && byte(j) >= 0; --n)
                ;
        if (!good)
            break;
    }
    return j->parts_count && j->done * 2 >= j->blocks && !*j->stop;
}

uint8_t *jpeg_read(FILE *f, size_t length, int least, bool coarse, atomic_bool *stop, int *w, int *h, int *full_w, int *full_h)
{
    jpeg *j = calloc(1, sizeof(*j));
    uint8_t *out = NULL;
    *full_w = *full_h = 0;
    if (!j)
        return NULL;
    j->f = f;
    j->left = length;
    j->stop = stop;
    bool good = read_all(j, least, coarse);
    *full_w = j->w > 0 ? j->w : 0;
    *full_h = j->h > 0 ? j->h : 0;
    if (good) {
        for (int i = 0; j->progressive && i < j->parts_count; ++i) {
            part *p = &j->parts[i];
            for (int k = 0; k < p->across * p->down; ++k)
                p->pixels[k] = clamp(128 + ((scaled(p->first[k], j->quant[p->table][0]) + 4) >> 3));
        }
        out = to_rgb(j, w, h);
    }
    for (int i = 0; i < j->parts_count; ++i) {
        free(j->parts[i].pixels);
        free(j->parts[i].first);
    }
    free(j);
    return out;
}
