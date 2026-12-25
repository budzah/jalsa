/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* The window's scenes: a place, a light and the clappers, from the pictures tools/scenes.py drew
 * (data/scenes.h). The picture is unpacked in the palette of the intensity, the light's glow is dithered onto the
 * ground while it is unpacked, and the actors go on top: the fire or the lantern at that intensity, and as many
 * clappers as KNOB3 has seated, in the dress of the scene's place. Part of app.c's unity build, after draw.c. */
#include "../data/scenes.h"

/* a sprite: two pixels a byte, slot 15 is empty. head: the colour of slot SC_HEAD, or -1 to draw the slot as it is.
 * (the part of a clapper's dress that changes from one clapper to the next). flip mirrors it about the figure's
 * 16 columns, for a clapper who faces left */
static void sc_sprite(const sc_box_t *b, int32_t x0, int32_t y0, const uint16_t *pal, int32_t head, int32_t flip)
{
    const uint8_t *p = SC_SPR + b->at;
    const int32_t pitch = ((int32_t)b->w + 1) >> 1;
    int32_t x, y;
    for (y = 0; y < (int32_t)b->h; y++, p += pitch)
        for (x = 0; x < (int32_t)b->w; x++) {
            uint32_t c = (p[x >> 1] >> ((x & 1) ? 0 : 4)) & 15u;
            if (c == 15u)
                continue;
            g_px(flip ? x0 + 15 - x : x0 + x, y0 + y, (c == SC_HEAD && head >= 0) ? pal[head] : pal[c]);
        }
}

/* scene sc at intensity heat (0 Light, 1 Main, 2 Full), with KNOB3 on step claps (0..4); phase: the fire's flicker;
 * hands: 0 the picture at rest, 1 every clapper's hands apart, 2 every clapper's together (the rhythm's claps) */
static void scene_draw(uint32_t sc, uint32_t heat, uint32_t claps, uint32_t phase, uint32_t hands)
{
    const uint16_t *pal = SC_PAL[sc][heat];
    const uint32_t light = SC_LIGHT[sc], glows = SC_GLOWS[sc];
    const sc_box_t *gl = &SC_GLOW[light][heat];
    const uint8_t *glow = SC_GLOW_DATA + gl->at;
    const int32_t gpitch = ((int32_t)gl->w + 1) >> 1;
    uint32_t row, i;

    g_begin(BAND_WINDOW_Y, BAND_WINDOW_H, pal[0]);
    for (row = 0; row < SC_ROWS; row++) {
        const uint8_t *p = SC_BG + SC_BG_AT[sc] + SC_BG_ROW[sc][row];
        const int32_t y = BAND_WINDOW_Y + (int32_t)row, gy = y - gl->y;
        const int32_t lit = gy >= 0 && gy < (int32_t)gl->h;
        int32_t x = 0;
        while (x < 240) {
            uint32_t n = *p++, cell = 0, raw = n == 0u;
            if (raw)
                n = 60u;
            else {
                cell = (uint32_t)p[0] << 8 | p[1];
                p += 2;
            }
            while (n--) {
                uint32_t k;
                if (raw) {
                    cell = (uint32_t)p[0] << 8 | p[1];
                    p += 2;
                }
                for (k = 0; k < 4u; k++, x++) {
                    uint32_t c = (cell >> (12u - 4u * k)) & 15u;
                    const int32_t gx = x - gl->x;
                    if (lit && gx >= 0 && gx < (int32_t)gl->w && (glows >> c & 1u)) {
                        uint32_t q = (glow[gy * gpitch + (gx >> 1)] >> ((gx & 1) ? 0 : 4)) & 15u;
                        if (BAYER4[y & 3][x & 3] < q)
                            c = SC_AMBER;
                    }
                    g_px(x, y, pal[c]);
                }
            }
        }
    }
    {
        const sc_box_t *s = light ? &SC_LAMP[heat] : &SC_FIRE[heat][phase % SC_PHASES];
        sc_sprite(s, s->x, s->y, pal, -1, 0);
    }
    {
        const sc_box_t *dress = SC_CLAP[SC_DRESS[sc]];   /* the scene's own dress: clapping, hands apart */
        const uint8_t *turn = SC_TURN[SC_DRESS[sc]];
        for (i = 0; i < SC_SEATED[claps][0]; i++)    /* the left row claps */
        {
            const sc_box_t *s = &dress[hands == 1u ? 1 : 0];
            sc_sprite(s, SC_SEAT_L[i], SC_SEAT_BASE + s->y, pal, turn[i], 0);
        }
        for (i = 0; i < SC_SEATED[claps][1]; i++) {  /* the right row answers: hands apart, or doubling on the last step */
            const sc_box_t *s = &dress[hands ? 2u - hands : (claps == 4u && !(i & 1u)) ? 0u : 1u];
            sc_sprite(s, SC_SEAT_R[i], SC_SEAT_BASE + s->y, pal, turn[(i + 1u) & 3u], 1);
        }
    }
    g_end();
}

/* whether a tape's window moves by itself: a fire that is more than embers flickers */
static int scene_flickers(uint32_t tape, uint32_t heat)
{
    uint32_t sc = SC_OF_TAPE[tape % SC_NTAPE];
    return sc != SC_NONE && SC_LIGHT[sc] == 0u && heat > 0u;
}
