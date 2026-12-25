/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* The window under the Envelope and the Motion pages: the curve that the role's instrument has now, over the one it has by nature,
 * and a light on it where the last note is. It stands in the title's place, on
 * these two pages only. Part of app.c's unity build, after pages.c. */

#define SH_INK C_INK
#define SH_X0 10
#define SH_X1 230
#define SH_Y0 141                           /* the top of the curve */
#define SH_Y1 176                           /* the floor */
static uint16_t sh_faint(void) { return HEX(0x6b4b1e); }
static uint16_t sh_hot(void) { return HEX(0xff5a32); }

static const uint8_t ROLE_WORD[NROLE] = {LW_KEYS, LW_MELODY, LW_REPLIES, LW_BACKING};
static const char *const ROLE_SAY[NROLE] = {"KEYS", "MELODY", "ANSWER", "BACKING"};
/* Whose the two pages are now. They follow who plays: your keys while you play them, else in a song the one whose turn it is, so that
 * what is turned is what is heard and the light has a note to follow. A knob holds them where they are for a while; ENV chooses, and
 * then they stay there until the page is closed. And the light as last drawn. */
static struct { uint8_t role, x, y, on, fixed; uint32_t at, turned, played, moved; } sh;
#define SH_HOLD_MS 3000                     /* after a knob */
#define SH_PLAYED_MS 2500                   /* after your last key */

static uint32_t sh_role(void) { return sh.role; }
static uint32_t ROLE_WORD_OF(uint32_t role) { return ROLE_WORD[role % NROLE]; }
static int page_shapes(uint32_t page, uint32_t leaf) { return page && PAGES[page - 1u].button == B_ENV && leaf < 2u; }

static void sh_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t thick, uint16_t c)
{
    const int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y1 - y0 : y0 - y1, n = dx > dy ? dx : dy;
    int32_t i;
    if (!n)
        return g_rect(x0, y0, x0 + thick, y0 + thick, c);
    for (i = 0; i <= n; i++) {
        const int32_t x = x0 + ((x1 - x0) * i) / n, y = y0 + ((y1 - y0) * i) / n;
        g_rect(x, y, x + thick, y + thick, c);
    }
}

/* the four corners after the start, on the screen */
static void sh_corners(uint32_t role, int natural, int32_t *x, int32_t *y)
{
    uint8_t c[4];
    const int plucked = eng_role_plucked(role);
    eng_shape_curve(role, natural, c);
    x[0] = SH_X0, y[0] = SH_Y1;
    x[1] = x[0] + 3 + (int32_t)c[0] * 6 / 10, y[1] = SH_Y0;
    x[2] = x[1] + (plucked ? (int32_t)c[1] : (int32_t)c[1] * 7 / 10), y[2] = SH_Y1 - (SH_Y1 - SH_Y0) * (int32_t)c[2] / 100;
    if (plucked)
        y[2] = SH_Y1 - 9;
    x[3] = x[2] + (plucked ? 0 : 34), y[3] = y[2];
    x[4] = x[3] + 4 + (int32_t)c[3] * 7 / 10, y[4] = SH_Y1;
    x[4] = x[4] > SH_X1 ? SH_X1 : x[4];
}

/* the pitch as a note is reached and held, against time: from a line below, up, and then the vibrato */
static int32_t sh_pitch(const uint16_t *m, int32_t ms)
{
    int32_t up = 1024, wave = 0;
    if (m[0]) {                             /* nine tenths of the way in m[0] ms */
        const int32_t t = ms * 1024 / (int32_t)m[0];
        int32_t rest = 1024, i;
        for (i = 0; i < t >> 7 && rest > 4; i++)
            rest -= rest >> 2;
        up = 1024 - rest;
    }
    if (ms > (int32_t)m[3]) {
        const int32_t gone = ms - (int32_t)m[3], in = gone >= 150 ? 256 : gone * 256 / 150;
        const int32_t ph = (gone * (int32_t)m[2] * 4) / 1000 & 63;       /* 64 a turn */
        const int32_t tri = ph < 16 ? ph : ph < 48 ? 32 - ph : ph - 64;
        wave = (tri * (int32_t)m[1] * in) >> 12;                         /* cents */
    }
    return SH_Y1 - 4 - ((up * 18) >> 10) - (wave * 14) / 60;
}
#define SH_MS 9                             /* ms a pixel: two seconds across */

static void sh_motion(uint32_t role, int natural, uint16_t c, int32_t thick)
{
    uint16_t m[4];
    int32_t x, last;
    eng_shape_motion(role, natural, m);
    last = sh_pitch(m, 0);
    if (!natural)
        sh_line(SH_X0, SH_Y1 - 4, SH_X0 + 16, SH_Y1 - 4, thick, c);
    for (x = 0; x < SH_X1 - SH_X0 - 18; x++) {
        const int32_t y = sh_pitch(m, x * SH_MS);
        sh_line(SH_X0 + 16 + x, x ? last : SH_Y1 - 4, SH_X0 + 17 + x, y, thick, c);
        last = y;
    }
}

/* where the light is now; 0: none */
static int sh_light(uint32_t leaf, int32_t *x, int32_t *y)
{
    uint32_t at, ms, part;
    int32_t cents;
    part = eng_shape_now(sh.role, &at, &cents, &ms);
    if (!part)
        return 0;
    if (leaf) {
        uint16_t m[4];
        int32_t px = (int32_t)(ms / SH_MS);
        eng_shape_motion(sh.role, 0, m);
        px = px > SH_X1 - SH_X0 - 20 ? SH_X1 - SH_X0 - 20 : px;
        *x = SH_X0 + 16 + px;
        *y = SH_Y1 - 22 - clamp(cents, -90, 90) * 14 / 60;
        *y = clamp(*y, SH_Y0 - 5, SH_Y1 + 1);
        return 1;
    }
    {
        int32_t cx[5], cy[5];
        const uint32_t i = part - 1u;
        sh_corners(sh.role, 0, cx, cy);
        *x = cx[i] + ((cx[i + 1u] - cx[i]) * (int32_t)at) / 255;
        *y = cy[i] + ((cy[i + 1u] - cy[i]) * (int32_t)at) / 255;
    }
    return 1;
}

static void scr_shape(void)
{
    const uint32_t patch = eng_role_patch(sh.role), leaf = scr.leaf, id = LW_FIRST_VOICE + patch;
    int32_t x[5], y[5], i, lx, ly;
    g_begin(BAND_TITLE_Y, BAND_TITLE_H, SH_INK);
    for (lx = SH_X0; lx < SH_X1; lx += 12)                    /* a scope's dots */
        for (ly = SH_Y0; ly <= SH_Y1; ly += 9)
            g_px(lx, ly, HEX(0x4a2a1c));
    lw_text(id, 232, 147, sh_faint(), SH_INK);                /* the instrument, behind the drawing */
    if (leaf) {
        sh_motion(sh.role, 1, sh_faint(), 1);
        sh_motion(sh.role, 0, C_AMBER, 2);
    } else {
        sh_corners(sh.role, 1, x, y);
        for (i = 0; i < 4; i++)
            sh_line(x[i], y[i], x[i + 1], y[i + 1], 1, sh_faint());
        sh_corners(sh.role, 0, x, y);
        for (i = 0; i < 4; i++) {
            const int hot = scr.line == (uint8_t)i;           /* the part that is being turned */
            if (x[i] != x[i + 1] || y[i] != y[i + 1])
                sh_line(x[i], y[i], x[i + 1], y[i + 1], 2, hot ? sh_hot() : C_AMBER);
        }
    }
    if (sh_light(leaf, &lx, &ly)) {
        g_disc(lx, ly, 4, SH_INK);
        g_disc(lx, ly, 3, C_PAPER);
        sh.x = (uint8_t)lx, sh.y = (uint8_t)ly, sh.on = 1;
    } else {
        sh.on = 0;
    }
    g_end();
}

/* the light moves with the note: looked at 30 times a second, drawn when it has moved */
static void sh_poll(uint32_t now)
{
    int32_t x = 0, y = 0;
    int on;
    if (!page_shapes(scr.page, scr.leaf) || now - sh.at < 33u)
        return;
    sh.at = now;
    if (!sh.fixed && (int32_t)(now - sh.turned) >= SH_HOLD_MS) {
        const uint32_t role = (int32_t)(now - sh.played) < SH_PLAYED_MS ? (uint32_t)ROLE_KEYS : eng_song_on() ? eng_song_role() : sh.role;
        if (role != sh.role) {
            sh.role = (uint8_t)role;
            scr.line = 255;
            scr_dirty |= SD_WINDOW | SD_TITLE;
        }
    }
    on = sh_light(scr.leaf, &x, &y);
    if (on != (int)sh.on || (on && ((uint8_t)x != sh.x || (uint8_t)y != sh.y)))
        scr_dirty |= SD_TITLE, sh.moved++;
}
