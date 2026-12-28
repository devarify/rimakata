#include "splash.h"

#include "draw.h"
#include "logo.h"
#include "util.h"

#define PICTURE_MS 60 /* at least so long between two pictures */

static logo_ring ring;
static uint64_t drawn;

static void show(void)
{
    lv_refr_now(NULL);
    drawn = now_ms();
}

void splash_show(void)
{
    ring = (logo_ring){.lit = 4};
    logo_signs(logo_sheet(lv_layer_top(), &ring), 158, 100);
    words(ring.sheet, 60, 233, 240, 1, F30X, LOGO_INK, "Rimakata");
    show();
}

void splash_step(int marks)
{
    if (!ring.sheet)
        return;
    if (marks > ring.lit)
        logo_turn(&ring, 0, marks < SPLASH_MARKS ? marks : SPLASH_MARKS);
    if (now_ms() - drawn >= PICTURE_MS)
        show();
}

void splash_end(void)
{
    if (ring.sheet)
        lv_obj_del(ring.sheet);
    ring.sheet = NULL;
}
