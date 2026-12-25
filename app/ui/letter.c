/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* The lettering blitter. The firmware never shapes Arabic: every word is a bitmap drawn at build time
 * (tools/lettering.py -> data/lettering.h), four coverage levels a pixel, painted here in the tape's colours.
 * Part of app.c's unity build. */
#include "../data/lettering.h"
static uint8_t lw_lang = LANG_EN;         /* the language on the screen: LW is its words */

static uint32_t lw_cov(const lw_t *w, int32_t x, int32_t y)
{
    if (x < 0 || y < 0 || x >= w->w || y >= w->h)
        return 0;
    return (LW_DATA[w->off + (uint32_t)y * (((uint32_t)w->w + 3u) / 4u) + (uint32_t)x / 4u] >> (6u - 2u * ((uint32_t)x & 3u))) & 3u;
}

static uint32_t lw_ring(const lw_t *w, int32_t x, int32_t y)
{
    uint32_t at;
    if (!w->ring || x < 0 || y < 0 || x >= w->w || y >= w->h)
        return 0;
    at = w->off + (((uint32_t)w->w + 3u) / 4u) * w->h + (uint32_t)y * (((uint32_t)w->w + 7u) / 8u) + (uint32_t)x / 8u;
    return (LW_DATA[at] >> (7u - ((uint32_t)x & 7u))) & 1u;
}

/* A word set level, its right edge at `right` and its baseline on row `base`, in fg over a flat bg.
 * Returns the word's left edge, where the next word to its left begins. */
static int32_t lw_text(uint32_t id, int32_t right, int32_t base, uint16_t fg, uint16_t bg)
{
    const lw_t *w = &LW[id];
    uint16_t ramp[4];
    int32_t x, y, x0 = right - w->w, y0 = base - w->base;
    uint32_t k;
    for (k = 1; k < 4u; k++)
        ramp[k] = mix565(bg, fg, k);
    for (y = 0; y < w->h; y++)
        for (x = 0; x < w->w; x++)
            if ((k = lw_cov(w, x, y)) != 0u)
                g_px(x0 + x, y0 + y, ramp[k]);
    return x0;
}

/* A word by its top right corner, with a one-pixel hard shadow down and to the left: the logotype in the strip. */
static void lw_plain(uint32_t id, int32_t right, int32_t top, uint16_t fg, uint16_t bg, uint16_t shadow)
{
    const lw_t *w = &LW[id];
    int32_t x, y, x0 = right - w->w;
    for (y = 0; y < w->h + 1; y++)
        for (x = -1; x < w->w; x++) {
            uint32_t k = lw_cov(w, x, y);
            if (k)
                g_px(x0 + x, top + y, mix565(lw_cov(w, x + 1, y - 1) ? shadow : bg, fg, k));
            else if (lw_cov(w, x + 1, y - 1))
                g_px(x0 + x, top + y, shadow);
        }
}

/* A title by its top right corner: a flat fill, the ink outline, and the hard shadow two pixels down and to the left,
 * all from the word's two planes. */
static void lw_title(uint32_t id, int32_t right, int32_t top, uint16_t fill, uint16_t ink, uint16_t shadow)
{
    const lw_t *w = &LW[id];
    uint16_t ramp[4];
    int32_t x, y, x0 = right - w->w;
    uint32_t k;
    for (k = 1; k < 4u; k++)
        ramp[k] = mix565(ink, fill, k);
    for (y = 0; y < w->h; y++)
        for (x = 0; x < w->w; x++) {
            if ((k = lw_cov(w, x, y)) != 0u)
                g_px(x0 + x, top + y, ramp[k]);
            else if (lw_ring(w, x, y))
                g_px(x0 + x, top + y, ink);
            else if (lw_ring(w, x - LW_SHADOW_X, y - LW_SHADOW_Y))
                g_px(x0 + x, top + y, shadow);
        }
}

/* The small signs beside a note name: 1 sharp, 2 flat, 3 half-flat (a flat with a stroke through its stem: the one
 * sign JALSA uses everywhere for a note lowered by a quarter tone). 5 x 10, top left at x, y. */
static void lw_sign(uint32_t sign, int32_t x, int32_t y, uint16_t c)
{
    static const uint8_t SHARP[10] = {0x0A, 0x0A, 0x0B, 0x1E, 0x0A, 0x0B, 0x1E, 0x1A, 0x0A, 0x0A};
    static const uint8_t FLAT[10] = {0x10, 0x10, 0x10, 0x10, 0x16, 0x19, 0x11, 0x12, 0x14, 0x18};
    static const uint8_t HALF[10] = {0x10, 0x12, 0x1C, 0x10, 0x16, 0x19, 0x11, 0x12, 0x14, 0x18};
    const uint8_t *rows = sign == 1u ? SHARP : sign == 2u ? FLAT : HALF;
    uint32_t r, b;
    if (!sign)
        return;
    for (r = 0; r < 10u; r++)
        for (b = 0; b < 5u; b++)
            if (rows[r] >> (4u - b) & 1u)
                g_px(x + (int32_t)b, y + (int32_t)r, c);
}
