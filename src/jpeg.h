#ifndef RK_JPEG_H
#define RK_JPEG_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* Reads a JPEG from the current place in the file, already made smaller: by 8, 4 or 2, as long as the short side keeps
 * at least `least` pixels. The memory needed depends on the result, not on the picture: about 3 MB for a 3600 x 3600 cover.
 * Progressive pictures can only be read at one eighth; without `coarse` they are refused when that is less than `least`.
 * Returns RGB (caller frees), or NULL. The size of the picture itself goes to full_w and full_h, 0 when it is no JPEG. */
uint8_t *jpeg_read(FILE *f, size_t length, int least, bool coarse, atomic_bool *stop, int *w, int *h, int *full_w, int *full_h);

#endif
