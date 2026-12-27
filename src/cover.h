#ifndef RK_COVER_H
#define RK_COVER_H

#include <stdbool.h>
#include <stdint.h>

#define COVER_BIG 164
#define COVER_DISC 150
#define COVER_SIDE 124

typedef struct {
    uint32_t ground, ink, dim, accent; /* 0xRRGGBB */
} palette;

typedef struct {
    uint32_t *big, *disc, *side; /* ARGB, already cut to shape */
    palette colors;
} cover;

typedef struct {
    uint64_t id;     /* 0: empty */
    char path[1024]; /* a song of the album */
} cover_job;

bool covers_start(const char *cache_dir, void (*changed)(void));
void covers_stop(void);
/* Loads these, most wanted first, and forgets the least recent others. Drop old pointers before calling. */
void covers_want(const cover_job *jobs, int count);
/* NULL while loading. Valid until the next covers_want. */
const cover *covers_get(uint64_t id);

/* Parts, open for testing. */
cover *cover_make(const char *path, uint64_t id, const char *cache_dir);
void cover_free(cover *c);
palette palette_from(const uint8_t *rgb, int pixels, uint64_t seed);
double contrast(uint32_t a, uint32_t b);

#endif
