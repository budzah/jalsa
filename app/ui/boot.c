/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* The power-on card: the logotype large, as on a cassette's front, and whose instrument it is. The platform shows it
 * the moment the screen is up (app_splash, before the engine starts), and JALSA keeps it for a moment or until the
 * first touch (app.c). Drawn in three bands, the canvas being a band tall.
 * Part of app.c's unity build. */

static void boot_band(int32_t y0, int32_t h)
{
    const lw_t *lg = &LW[LW_LOGO_BIG], *by = &LW[LW_BYLINE], *ve = &LW[LW_BOOT_VERSION];
    int32_t x, y, row;
    g_begin(y0, h, C_PAPER);
    scr_strip(C_INK, C_AMBER);
    g_rect(86, 5, 128, 16, C_PAPER);                          /* the badge */
    g_rect(87, 6, 127, 15, C_INK);
    g_text5(90, 7, "STEREO", C_PAPER);
    lw_title(LW_LOGO_BIG, 120 + lg->w / 2, 34 + (96 - lg->h) / 2, HEX(0xe4472b), C_INK, HEX(0xf0b323));
    g_rect(96, 137, 144, 138, C_INK);                         /* a short rule, the byline, and which version it is */
    g_rect(96, 139, 144, 140, HEX(0xe4472b));
    lw_text(LW_BYLINE, 120 + by->w / 2, 165, C_INK, C_PAPER);
    lw_text(LW_BOOT_VERSION, 120 + ve->w / 2, 188, HEX(0xe4472b), C_PAPER);
    g_rect(0, 196, 240, 197, C_INK);                          /* the carpet along the foot */
    g_rect(0, 197, 240, 240, HEX(0x8c2218));
    for (row = 0; row < 2; row++)
        for (x = 4 + 6 * row; x < 240; x += 12)
            for (y = 0; y < 4; y++) {
                int32_t top = 203 + 17 * row;
                g_rect(x - y, top + y, x + y + 1, top + y + 1, C_AMBER);
                g_rect(x - y, top + 7 - y, x + y + 1, top + 8 - y, C_AMBER);
            }
    g_end();
}

static void boot_card(void)
{
    boot_band(0, 108);
    boot_band(108, 108);
    boot_band(216, 24);
}
