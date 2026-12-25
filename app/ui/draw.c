/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* JALSA's drawing on the platform's canvas (base/device/gfx.c): a band of the screen is drawn off screen, in screen
 * coordinates, and sent in one transfer. One print language: flat colours, hard shadows, ordered dither.
 * Part of app.c's unity build, after the platform. */

/* The screen's five bands, by their first row and height. */
#define BAND_LABEL_Y 0
#define BAND_LABEL_H 24
#define BAND_WINDOW_Y 24
#define BAND_WINDOW_H 108
#define BAND_TITLE_Y 132
#define BAND_TITLE_H 50
#define BAND_SECOND_Y 182
#define BAND_SECOND_H 30
#define BAND_LEVERS_Y 212
#define BAND_LEVERS_H 28

#define HEX(v) RGB(((v) >> 16) & 0xFF, ((v) >> 8) & 0xFF, (v) & 0xFF)
#define C_INK HEX(0x1a1814)
#define C_PAPER HEX(0xefe9dd)
#define C_AMBER HEX(0xffb43a)

static int32_t g_oy;                     /* the band's first screen row */

static void g_begin(int32_t y0, int32_t h, uint16_t bg)
{
    cv_begin(240u, (uint32_t)h, bg);
    g_oy = y0;
}

static void g_end(void) { cv_blit(0, (uint32_t)g_oy); }

static void g_px(int32_t x, int32_t y, uint16_t c) { cv_pset(x, y - g_oy, c); }

static void g_rect(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)   /* x1, y1 are one past the end */
{
    cv_rect(x0, y0 - g_oy, x1 - x0, y1 - y0, c);
}

static void g_disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t x, y;
    for (y = -r; y <= r; y++)
        for (x = -r; x <= r; x++)
            if (5 * (x * x + y * y) <= 5 * r * r + 3 * r)
                g_px(cx + x, cy + y, c);
}

/* a colour k thirds of the way from a to b (k 0..3), for the lettering's four levels */
static uint16_t mix565(uint16_t a, uint16_t b, uint32_t k)
{
    uint32_t ar = a >> 11, ag = (a >> 5) & 63u, ab = a & 31u;
    uint32_t br = b >> 11, bg = (b >> 5) & 63u, bb = b & 31u;
    uint32_t r = (ar * (3u - k) + br * k + 1u) / 3u, g = (ag * (3u - k) + bg * k + 1u) / 3u, bl = (ab * (3u - k) + bb * k + 1u) / 3u;
    return (uint16_t)(r << 11 | g << 5 | bl);
}

/* a vertical gradient between two colours, dithered with a 4 x 4 ordered pattern: no smooth gradients on this screen */
static const uint8_t BAYER4[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
static void g_grad(int32_t y0, int32_t y1, uint16_t a, uint16_t b)
{
    int32_t x, y, span = y1 - y0 - 1;
    for (y = y0; y < y1; y++) {
        int32_t f = span > 0 ? (y - y0) * 32 / span : 0;         /* 0..32 */
        for (x = 0; x < 240; x++)
            g_px(x, y, f > 2 * BAYER4[y & 3][x & 3] + 1 ? b : a);
    }
}

/* The small Latin badges (tempo unit, counter, STEREO, the octave): a 5 x 7 face of the few characters they need. */
static const char T5_CHARS[] = "0123456789BPMSTEROC+-/%:X";
static const uint8_t T5_ROWS[][7] = {
    {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}, {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},
    {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}, {0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E},
    {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}, {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E},
    {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}, {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},
    {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C},
    {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}, {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10},
    {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}, {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E},
    {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}, {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F},
    {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}, {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E},
    {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}, {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00},
    {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}, {0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10},
    {0x19, 0x19, 0x02, 0x04, 0x08, 0x13, 0x13}, {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00},
    {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11},
};

static int32_t g_text5(int32_t x, int32_t y, const char *s, uint16_t c)
{
    for (; *s; s++, x += 6) {
        uint32_t i, r, b;
        for (i = 0; T5_CHARS[i] && T5_CHARS[i] != *s; i++)
            ;
        if (!T5_CHARS[i])
            continue;                        /* a space, or a character the face lacks: blank */
        for (r = 0; r < 7u; r++)
            for (b = 0; b < 5u; b++)
                if (T5_ROWS[i][r] >> (4u - b) & 1u)
                    g_px(x + (int32_t)b, y + (int32_t)r, c);
    }
    return x;
}

/* Seven-segment digits, as on a cassette deck: 12 x 20 a digit, 15 apart. An unlit segment shows as a dim checker. */
static const uint8_t SEG_BOX[7][4] = {{2, 0, 10, 3}, {9, 1, 12, 10}, {9, 10, 12, 19}, {2, 17, 10, 20},
                                      {0, 10, 3, 19}, {0, 1, 3, 10}, {2, 8, 10, 11}};          /* a b c d e f g */
static const uint8_t SEG_DIGIT[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};   /* bit 0 = a */

static void g_seg7(int32_t x, int32_t y, const char *s, uint16_t on, uint16_t off)
{
    for (; *s; s++, x += 15) {
        uint32_t lit = *s >= '0' && *s <= '9' ? SEG_DIGIT[*s - '0'] : 0u, k;
        for (k = 0; k < 7u; k++) {
            const uint8_t *b = SEG_BOX[k];
            int32_t xx, yy;
            if (lit >> k & 1u) {
                g_rect(x + b[0], y + b[1], x + b[2], y + b[3], on);
                continue;
            }
            for (yy = y + b[1]; yy < y + b[3]; yy++)
                for (xx = x + b[0]; xx < x + b[2]; xx++)
                    if (!((xx + yy) & 1))
                        g_px(xx, yy, off);
        }
    }
}
