/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* The home screen: the cassette's inlay card, in five bands. Each band is drawn whole and
 * sent only when what it shows has changed. The window shows the tape's scene (scene.c),
 * one for each rhythm (tools/scenes.py). A control that has just been touched puts its sticker over
 * the title for a moment: its name and its value.
 * Part of app.c's unity build. */

/* A tape: the colours of one rhythm's card. */
typedef struct {
    uint16_t card_a;       /* the label strip, the lever stems */
    uint16_t card_b;       /* the second line's band, the tonic's cap */
    uint16_t fill;         /* the title */
    uint16_t shadow;       /* the title's hard shadow */
    uint16_t sky[2];       /* the window's sky, top and horizon */
} tape_t;

#define NTAPE 9
static const tape_t TAPES[NTAPE] = {
    {HEX(0x2b2f77), HEX(0xf0b323), HEX(0xe4472b), HEX(0xf0b323), {HEX(0x16123f), HEX(0x8b3277)}},   /* samri */
    {HEX(0x1b8a8f), HEX(0xf2a093), HEX(0x1b8a8f), HEX(0xf26b5e), {HEX(0x123a4a), HEX(0xf2a093)}},   /* khobeiti */
    {HEX(0x5d5b25), HEX(0xd8b46a), HEX(0x7c7a3a), HEX(0xd8b46a), {HEX(0x14180f), HEX(0x5d5b25)}},   /* dosari */
    {HEX(0xd33f8c), HEX(0x2cc5c0), HEX(0xd33f8c), HEX(0x2cc5c0), {HEX(0x2a0f2e), HEX(0xd33f8c)}},   /* rumba */
    {HEX(0x1c3568), HEX(0xd9a62a), HEX(0xd9a62a), HEX(0x1c3568), {HEX(0x0b1030), HEX(0x1c3568)}},   /* sawt arabi */
    {HEX(0x3f8fc8), HEX(0xe8c76a), HEX(0x3f8fc8), HEX(0xe8c76a), {HEX(0x3f8fc8), HEX(0xe8c76a)}},   /* sawt shami */
    {HEX(0xa8452e), HEX(0x6fc7a8), HEX(0xa8452e), HEX(0x2e8b6e), {HEX(0x1b2a3a), HEX(0xa8452e)}},   /* adani */
    {HEX(0x5a2d82), HEX(0xf2793a), HEX(0xf2793a), HEX(0x5a2d82), {HEX(0x2a1a5e), HEX(0xe4572b)}},   /* khaliji */
    {HEX(0x2f5a3c), HEX(0xb9cfa6), HEX(0xb8442c), HEX(0x2f5a3c), {HEX(0x1a2430), HEX(0xd98a5a)}},   /* dag alzeer */
};

/* What the screen shows: the app fills this before a redraw (app.c). */
static struct {
    uint8_t rhythm, voice, maqam, tonic;
    uint16_t low;          /* lowered pitch classes */
    uint16_t tempo;        /* counted pulses a minute */
    uint16_t counter;      /* the tape counter */
    uint8_t recording, beat;
    uint8_t heat;          /* the intensity: 0 Light, 1 Main, 2 Full */
    uint8_t claps;         /* KNOB3's step, 0..4: how many clappers are seated */
    uint8_t phase;         /* the fire's flicker */
    uint8_t hands;         /* the clappers: 0 at rest, 1 the rhythm runs and hands are apart, 2 they meet */
    int8_t octave;         /* of the live voice: the badge says so when it is not 0 */
    uint8_t hot;           /* the counter in amber: the load is near its limit, or a block came late */
    uint8_t st_kind;       /* the sticker over the title: ST_NONE, or what its value is */
    uint8_t st_label;      /* its name, a word of the lettering (ST_NOLABEL: none) */
    int16_t st_val;        /* a number, a word of the lettering, or a pitch class */
    uint8_t st_sign;       /* a note's sign: 0 none, 1 sharp, 2 flat, 3 half-flat */
    uint8_t led;           /* another machine's clock leads: EXT, not BPM */
    uint8_t steps;         /* the step sequencer is in the window */
    uint8_t page, leaf, line;   /* the page open in the window + 1 (0: the scene), its leaf, the line last turned */
} scr;
static void scr_page(const tape_t *t);     /* pages.c */
static int page_shapes(uint32_t page, uint32_t leaf);      /* shape.c: the envelope and motion pages, and their window */
static void scr_shape(void);
static void sq_draw(const tape_t *t);      /* steps.c */
enum { ST_NONE, ST_NAME, ST_NUMBER, ST_SIGNED, ST_WORD, ST_NOTE };
#define ST_NOLABEL 255u
static uint8_t scr_dirty;  /* bit per band: 1 label, 2 window, 4 title, 8 second line, 16 levers */
enum { SD_LABEL = 1, SD_WINDOW = 2, SD_TITLE = 4, SD_SECOND = 8, SD_LEVERS = 16, SD_ALL = 31 };

static void digits(char *out, uint32_t v, uint32_t n)   /* n digits, leading zeros kept */
{
    out[n] = 0;
    while (n--) {
        out[n] = (char)('0' + v % 10u);
        v /= 10u;
    }
}

/* The top of the card, on the home screen and on the power-on card: the triple rule, the cassette's window with its
 * two reels, and the badge. */
static void scr_strip(uint16_t card, uint16_t rule)
{
    int32_t i;
    g_rect(0, 0, 240, 20, card);
    g_rect(0, 20, 240, 21, HEX(0xe4472b));                    /* the card's triple rule */
    g_rect(0, 21, 240, 22, rule);
    g_rect(0, 22, 240, 23, C_PAPER);
    g_rect(0, 23, 240, 24, C_INK);
    g_rect(16, 3, 58, 18, C_PAPER);                           /* the cassette's window and its two reels */
    g_rect(17, 4, 57, 17, C_INK);
    for (i = 0; i < 2; i++) {
        int32_t cx = i ? 48 : 26;
        g_disc(cx, 10, 3, C_PAPER);
        g_disc(cx, 10, 1, C_INK);
        g_px(cx, 7, C_INK);
        g_px(cx - 3, 11, C_INK);
        g_px(cx + 3, 11, C_INK);
    }
    g_rect(33, 15, 42, 16, card);
}

static void scr_label(const tape_t *t)
{
    char txt[6];
    g_begin(BAND_LABEL_Y, BAND_LABEL_H, t->card_a);
    scr_strip(t->card_a, t->card_b);
    g_disc(8, 10, 3, scr.recording ? HEX(0xe4472b) : C_INK);   /* the record lamp */
    if (scr.recording)
        g_px(7, 9, C_PAPER);
    digits(txt, scr.counter, 3u);                             /* the counter: until the rhythm runs the tape, the
                                                               * sound engine's load in percent (app.c) */
    g_text5(63, 7, txt, scr.hot ? C_AMBER : C_PAPER);
    g_rect(86, 5, 128, 16, C_PAPER);                          /* the badge: STEREO, or the octave when it is not 0 */
    if (scr.octave) {
        txt[0] = 'O', txt[1] = 'C', txt[2] = 'T', txt[3] = scr.octave < 0 ? '-' : '+';
        txt[4] = (char)('0' + (scr.octave < 0 ? -scr.octave : scr.octave)), txt[5] = 0;
        g_text5(93, 7, txt, C_INK);
    } else {
        g_rect(87, 6, 127, 15, t->card_a);
        g_text5(90, 7, "STEREO", C_PAPER);
    }
    g_rect(133, 5, 150, 16, HEX(0xe4472b));                   /* the tape's number */
    digits(txt, (uint32_t)scr.rhythm + 1u, 2u);
    g_text5(136, 7, txt, C_PAPER);
    lw_plain(LW_LOGO, 234, 1 + (19 - LW[LW_LOGO].h) / 2, C_PAPER, t->card_a, C_INK);
    g_end();
}

/* The window, until the screen phase draws the scenes: the tape's sky, the cycle's disc at rest, the carpet. */
static void scr_window(const tape_t *t)
{
    int32_t x, y;
    if (scr.page) {
        scr_page(t);
        return;
    }
    if (scr.steps) {
        sq_draw(t);
        return;
    }
    if (SC_OF_TAPE[scr.rhythm % NTAPE] != SC_NONE) {
        scene_draw(SC_OF_TAPE[scr.rhythm % NTAPE], scr.heat > 2u ? 2u : scr.heat, scr.claps > 4u ? 4u : scr.claps, scr.phase, scr.hands);
        return;
    }
    g_begin(BAND_WINDOW_Y, BAND_WINDOW_H, t->sky[0]);
    g_grad(24, 101, t->sky[0], t->sky[1]);
    g_disc(120, 62, 26, t->shadow);
    g_disc(120, 62, 23, C_PAPER);
    g_rect(0, 101, 240, 119, C_INK);
    g_rect(0, 119, 240, 132, HEX(0x8c2218));                  /* the carpet */
    g_rect(0, 119, 240, 120, C_INK);
    for (x = 4; x < 240; x += 12)
        for (y = 0; y < 4; y++) {                             /* a row of diamonds, the sadu's simplest figure */
            g_rect(x - y, 122 + y, x + y + 1, 123 + y, C_AMBER);
            g_rect(x - y, 129 - y, x + y + 1, 130 - y, C_AMBER);
        }
    g_end();
}

/* The sticker: a control's name on the right and its value on the left, on a label in the card's second colour with
 * a hard shadow. A number sits on a deck's display; a word or a note is lettered. */
static void scr_sticker(const tape_t *t)
{
    const int32_t base = 163, ltr = lw_lang == LANG_EN;       /* in English the name is on the left and the value on the right */
    int32_t left = 79, right = 227, room;
    g_rect(70, 141, 231, 177, C_INK);                         /* the shadow, then the label and its edge */
    g_rect(72, 139, 233, 175, C_INK);
    g_rect(73, 140, 232, 174, t->card_b);
    if (scr.st_label != ST_NOLABEL) {
        const lw_t *l = &LW[scr.st_label];
        if (scr.st_kind == ST_NAME)                           /* a name alone sits in the middle */
            right = 152 + l->w / 2;
        else if (scr.st_kind == ST_WORD && l->w + LW[scr.st_val].w + 22 > 150)
            right = 0;                                        /* no room beside the word: the word alone */
        if (!right)
            right = 227;
        else if (ltr && scr.st_kind != ST_NAME) {
            lw_text(scr.st_label, left + l->w, base, C_INK, t->card_b);
            left += l->w + 10;
        } else
            right = lw_text(scr.st_label, right, base, C_INK, t->card_b) - 10;
    }
    room = right - left;
    if (scr.st_kind == ST_NUMBER || scr.st_kind == ST_SIGNED) {
        char txt[4];
        int32_t v = scr.st_val < 0 ? -scr.st_val : scr.st_val, n = v > 99 ? 3 : v > 9 ? 2 : 1;
        int32_t sign = scr.st_kind == ST_SIGNED && scr.st_val ? 12 : 0, w = sign + n * 15 - 3, x = left + (room - w) / 2;
        digits(txt, (uint32_t)v, (uint32_t)n);
        g_rect(x - 5, 144, x + w + 5, 171, C_INK);
        if (sign) {
            g_rect(x, 156, x + 8, 158, C_AMBER);
            if (scr.st_val > 0)
                g_rect(x + 3, 153, x + 5, 161, C_AMBER);
        }
        g_seg7(x + sign, 147, txt, C_AMBER, HEX(0x8c2218));
    } else if (scr.st_kind == ST_WORD) {
        lw_text((uint32_t)scr.st_val, left + (room + LW[scr.st_val].w) / 2, base, C_INK, t->card_b);
    } else if (scr.st_kind == ST_NOTE) {
        uint32_t id = LW_FIRST_TONIC + LW_TONIC_SYLLABLE[scr.st_val % 12];
        const int32_t to = left + (room + LW[id].w) / 2 + (ltr ? -4 : 4), x = lw_text(id, to, base, C_INK, t->card_b);
        lw_sign(scr.st_sign, ltr ? to + 2 : x - 7, base - 11, C_INK);
    }
}

static void scr_title(const tape_t *t)
{
    char txt[4];
    const lw_t *w = &LW[LW_FIRST_RHYTHM + scr.rhythm % LW_NRHYTHM];
    g_begin(BAND_TITLE_Y, BAND_TITLE_H, C_PAPER);
    g_rect(0, 132, 240, 133, C_INK);
    g_rect(8, 139, 62, 176, C_INK);                           /* the tempo, on a deck's display */
    g_rect(7, 140, 63, 175, C_INK);
    digits(txt, scr.tempo, 3u);
    if (txt[0] == '0')
        txt[0] = ' ';
    g_seg7(13, 143, txt, C_AMBER, HEX(0x8c2218));
    g_text5(13, 166, scr.led ? "EXT" : "BPM", scr.led ? C_AMBER : C_PAPER);
    g_rect(52, 167, 57, 172, scr.beat ? C_AMBER : HEX(0x8c2218));
    if (scr.st_kind != ST_NONE)
        scr_sticker(t);
    else if (lw_lang == LANG_EN) {                            /* the Arabic title, and its name in English under it */
        const uint32_t name = LW_FIRST_CAPTION + scr.rhythm % LW_NRHYTHM;
        lw_title(LW_FIRST_RHYTHM + scr.rhythm % LW_NRHYTHM, 234, 134 + (37 - w->h) / 2, t->fill, C_INK, t->shadow);
        lw_text(name, 232, 180, C_INK, C_PAPER);
    } else
        lw_title(LW_FIRST_RHYTHM + scr.rhythm % LW_NRHYTHM, 234, 134 + (48 - w->h) / 2, t->fill, C_INK, t->shadow);
    g_end();
}

static void scr_second(const tape_t *t)
{
    const lw_t *v = &LW[LW_FIRST_VOICE + scr.voice % 8u];
    uint32_t size = LW_MAQAM_SIZE[lw_lang][scr.maqam], sign = LW_TONIC_SIGN[scr.tonic % 12u];
    int32_t x;
    g_begin(BAND_SECOND_Y, BAND_SECOND_H, t->card_b);
    g_rect(0, 182, 240, 183, C_INK);
    g_rect(8, 188, 60, 207, C_INK);                           /* the voice, in its badge */
    g_rect(7, 189, 61, 206, C_INK);
    lw_text(LW_FIRST_VOICE + scr.voice % 8u, 8 + (52 + v->w) / 2, 201, C_PAPER, C_INK);
    if (scr.low >> (scr.tonic % 12u) & 1u)
        sign = 3u;                                            /* a tonic that sounds a quarter tone low says so */
    if (lw_lang == LANG_EN) {                                 /* maqam, tonic, sign: left to right, to the same edge */
        const uint32_t ton = LW_FIRST_TONIC + size * LW_NSYLLABLE + LW_TONIC_SYLLABLE[scr.tonic % 12u];
        const int32_t end = sign ? 225 : 232;
        lw_sign(sign, 227, 190, C_INK);
        x = lw_text(ton, end, 201, C_INK, t->card_b);
        lw_text(LW_FIRST_MAQAM + scr.maqam, x - 6, 201, C_INK, t->card_b);
        g_end();
        return;
    }
    x = lw_text(LW_FIRST_MAQAM + scr.maqam, 232, 201, C_INK, t->card_b);          /* maqam, then tonic */
    x = lw_text(LW_FIRST_TONIC + size * LW_NSYLLABLE + LW_TONIC_SYLLABLE[scr.tonic % 12u], x - (size ? 5 : 6), 201, C_INK, t->card_b);
    lw_sign(sign, x - 7, 190, C_INK);
    g_end();
}

/* Twelve tuning levers, one per pitch class from C. A lowered note's lever sits down and glows amber; the tonic's
 * has a cap in the card's colour. Black keys' levers are the short ones. */
static void scr_levers(const tape_t *t)
{
    int32_t i;
    g_begin(BAND_LEVERS_Y, BAND_LEVERS_H, C_INK);
    for (i = 0; i < 12; i++) {
        int32_t cx = 14 + (i * 193 + 5) / 10, black = 0x54A >> i & 1;
        int32_t top = black ? 215 : 219, bot = black ? 226 : 234;
        int32_t low = scr.low >> i & 1, tonic = i == scr.tonic % 12;
        int32_t ky = low ? bot - 5 : top;
        uint16_t col = low ? C_AMBER : tonic ? t->card_b : C_PAPER;
        g_rect(cx, top, cx + 1, bot, t->card_a);
        g_rect(cx - 2, ky, cx + 3, ky + 5, col);
        if (low) {
            g_rect(cx - 3, ky + 1, cx - 2, ky + 4, HEX(0xe4472b));
            g_rect(cx + 3, ky + 1, cx + 4, ky + 4, HEX(0xe4472b));
        }
        if (tonic) {
            g_rect(cx - 3, ky - 2, cx + 4, ky - 1, t->card_b);
            g_px(cx, ky + 2, C_INK);
        }
        if (!black)
            g_rect(cx - 5, 237, cx + 6, 239, tonic ? t->card_b : low ? C_AMBER : t->card_a);
    }
    g_end();
}

static void scr_draw(void)
{
    const tape_t *t = &TAPES[scr.rhythm % NTAPE];
    if (scr_dirty & SD_LABEL)
        scr_label(t);
    if (scr_dirty & SD_WINDOW)
        scr_window(t);
    if (scr_dirty & SD_TITLE) {
        if (page_shapes(scr.page, scr.leaf))
            scr_shape();                                      /* the curve in its place */
        else
            scr_title(t);
    }
    if (scr_dirty & SD_SECOND)
        scr_second(t);
    if (scr_dirty & SD_LEVERS)
        scr_levers(t);
    scr_dirty = 0;
}
