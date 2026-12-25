/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* The step sequencer, played on the keys and read off their lights. The FM-1's keyboard has sixteen white keys: they are the
 * places of the cycle, and the rhythm runs along them as a light. The black ones are the hands: each flashes when its drum
 * is struck, and one pressed is struck, and is the one whose steps the white keys show.
 *   a white key      an empty place: a stroke, as loud as the touch; a stroke: tapped, it goes
 *   ... held         KNOB1 to KNOB4 turn that stroke, or several held together: how loud, how often, strokes, how late;
 *                    for the bass its note, how often, how long, slid into
 *   REC              what is struck on the black keys is kept where it falls
 *   SEQ + a black    that drum rolls while both are held, a stroke a place; with REC on the roll is kept
 * Part of app.c's unity build, after pages.c; the pattern itself is engine/steps.c's. */

#define ST_TAP_MS 300u                     /* a stroke let go sooner than this is taken out; held longer, it was looked at */
#define ST_LOOK_MS 260u                    /* and a key held this long shows its four lines */
#define ST_WIPE_MS 700u                    /* the two keys that throw something away have to be held */
#define ST_HIT_MS 85u
#define ST_OPEN_MS 380u
#define BK_HALF 8u
#define BK_WIPE 9u
#define BK_MINE 10u

/* a key's place among the white ones, or 32 + its place among the black */
static const uint8_t ST_KEY[NKEYS] = {0, 32, 1, 33, 2, 34, 3, 4, 35, 5, 36, 6, 7, 37, 8, 38, 9, 39, 10, 11, 40, 12, 41, 13, 14, 42, 15};
static const uint8_t ST_WORD_OF[ST_NPART] = {LW_DUM, LW_TAK, LW_KA, LW_LOW_DRUMS, LW_ANSWER, LW_RIQ, LW_CLAPS, LW_BASS};
static const char *const ST_SAY[ST_NPART] = {"DUM", "TAK", "KA", "LOW DRUMS", "ANSWER", "RIQ", "CLAPS", "BASS"};

static struct {
    uint8_t on, part, half, live;          /* live: REC is on */
    uint8_t deg;                           /* the bass note put last: the next one is the same */
    uint32_t held, fresh, moved;           /* keys: of steps held; of those, the ones just put; the ones a knob has turned */
    uint32_t at[NKEYS];                    /* when each went down */
    uint8_t hits[ST_NPART];
    uint32_t hit_at[ST_NPART];
    uint32_t flash;                        /* parts struck a moment ago */
    uint8_t pos;
    uint32_t pos_at;
    uint8_t look;                          /* the window shows the held step's lines */
    uint8_t wiped;                         /* the black key held has thrown its thing away */
    uint8_t dirty;                         /* something not kept by the flash yet */
    uint8_t roll, roll_vel;                /* a hand that rolls (its number and 1), and how hard */
    uint8_t roll_key, roll_pos;
    uint32_t roll_at, open_at;             /* its next stroke with no rhythm to follow; when the steps were opened */
    uint32_t lit, mid, dim;                /* the lights as last worked out */
} sq;

static uint32_t sq_tape(void) { return eng_rh_playing() ? eng_rh_now() : scr.rhythm; }
static uint32_t sq_view(uint32_t r) { return eng_rh_cycle(r) > 16u ? eng_rh_cycle(r) >> 1 : eng_rh_cycle(r); }     /* places on the keys at once */
static uint32_t sq_place_of(uint32_t r, uint32_t w) { return w < sq_view(r) ? w + (eng_rh_cycle(r) > 16u && sq.half ? sq_view(r) : 0u) : 255u; }
static uint32_t sq_mark(uint32_t r) { const uint32_t s = eng_rh_steps(r); return s == 8u ? 4u : s; }

static uint32_t sq_held_key(void)          /* the first step key held, or NKEYS */
{
    uint32_t k;
    for (k = 0; k < NKEYS; k++)
        if (sq.held >> k & 1u)
            return k;
    return NKEYS;
}

static uint32_t sq_held_step(void)
{
    const uint32_t k = sq_held_key(), r = sq_tape();
    return k < NKEYS ? eng_st_get(r, sq.part, sq_place_of(r, ST_KEY[k])) : 0u;
}

static void sq_touch(void) { sq.dirty = 1, scr_dirty |= SD_WINDOW; }

/* ---- a held step's four lines, as the pages' */
static int32_t sq_get(uint32_t line)
{
    const uint32_t s = sq_held_step();
    if (sq.part == ST_BASS)
        return line == 0u ? eng_st_degree(s) : line == 1u ? (int32_t)(s >> 4 & 7u) : line == 2u ? (int32_t)(s >> 7 & 7u) + 1 : (int32_t)(s >> 15 & 1u);
    return line == 0u ? (int32_t)(s & 15u) : line == 1u ? (int32_t)(s >> 4 & 7u) : line == 2u ? (int32_t)(s >> 7 & 3u) + 1 : (int32_t)(s >> 9 & 7u);
}
static uint32_t sq_put(uint32_t s, uint32_t line, int32_t v)
{
    static const uint8_t AT[2][4] = {{0, 4, 7, 9}, {10, 4, 7, 15}}, WIDE[2][4] = {{15, 7, 3, 7}, {31, 7, 7, 1}};
    const uint32_t b = sq.part == ST_BASS;
    v += b ? (line == 0u ? 7 : line == 2u ? -1 : 0) : line == 2u ? -1 : 0;
    return (s & ~((uint32_t)WIDE[b][line] << AT[b][line])) | ((uint32_t)v & WIDE[b][line]) << AT[b][line];
}
static const knob_t ST_LINES[2][4] = {
    {{AP_ST_A, LW_LOUD, KD_NUM, 1, 15, 0, "LOUDNESS"}, {AP_ST_B, LW_CHANCE, KD_OFTEN, 0, 7, 0, "CHANCE"},
     {AP_ST_C, LW_STROKES, KD_NUM, 1, 4, 0, "STROKES"}, {AP_ST_D, LW_LATE, KD_NUM, 0, 7, 0, "LATE"}},
    {{AP_ST_A, LW_NOTE, KD_DEGREE, -7, 14, 0, "NOTE"}, {AP_ST_B, LW_CHANCE, KD_OFTEN, 0, 7, 0, "CHANCE"},
     {AP_ST_C, LW_LENGTH, KD_NUM, 1, 8, 0, "LENGTH"}, {AP_ST_D, LW_SLIDE, KD_WORDS, 0, 1, W_ONOFF, "SLIDE"}},
};

/* a knob with steps held: 1 when they took it. Each held step is moved from where it stands */
static int sq_turn(uint32_t knob, int32_t e)
{
    const knob_t *l = &ST_LINES[sq.part == ST_BASS][knob];
    const uint32_t r = sq_tape();
    uint32_t k, hold = sq.held;
    int32_t v = 0;
    char t[6];
    if (!sq.on || !hold || scr.page)
        return 0;
    for (k = 0; k < NKEYS; k++)
        if (hold >> k & 1u) {
            const uint32_t p = sq_place_of(r, ST_KEY[k]), s = eng_st_get(r, sq.part, p);
            if (!(s & 15u))
                continue;
            sq.held = 1u << k;                       /* (sq_get reads the first held) */
            v = clamp(sq_get(knob) + e, l->lo, l->hi);
            eng_st_set(r, sq.part, p, sq_put(s, knob, v));
            if (sq.part == ST_BASS && !knob)
                sq.deg = (uint8_t)(v + 7);
        }
    sq.held = hold;
    sq.moved |= hold;
    sq.look = 1;
    scr.line = (uint8_t)knob;
    sq_touch();
    if (sq.part == ST_BASS && !knob && !eng_rh_playing())
        eng_st_hand(ST_BASS, sq.deg, 100u, 0);           /* heard as it is turned */
    num_text(t, v, 0);
    app_say(l->say, t);
    return 1;
}

static void sq_on(int on)
{
    sq.on = on != 0;
    sq.live = 0;
    sq.held = sq.fresh = sq.moved = sq.flash = 0;
    sq.look = 0;
    sq.open_at = plat_ms();
    scr.steps = sq.on;
    scr_dirty |= SD_WINDOW;
    sticker(LW_STEPS, ST_WORD, on ? LW_ON : LW_OFF, 0);
    app_say("STEPS", on ? "ON" : "OFF");
}

static void sq_roll(uint32_t k, uint32_t vel)
{
    const uint32_t part = ST_KEY[k] - 32u;
    if (ST_KEY[k] < 32u || part >= ST_NPART)
        return;
    sq.roll = (uint8_t)(part + 1u), sq.roll_vel = (uint8_t)vel, sq.roll_key = (uint8_t)k;
    sq.roll_pos = (uint8_t)eng_rh_pos(), sq.roll_at = plat_ms();
    sq.part = (uint8_t)part;
    scr_dirty |= SD_WINDOW;
    eng_st_hand(part, sq.deg, vel, sq.on && sq.live && eng_rh_playing());
    app_say(ST_SAY[part], "ROLL");
}

static void sq_key_down(uint32_t k, uint32_t vel)
{
    const uint32_t r = sq_tape(), w = ST_KEY[k];
    sq.at[k] = plat_ms();
    sq.wiped = 0;
    if (w < 32u) {                                   /* a place */
        const uint32_t p = sq_place_of(r, w);
        uint32_t s;
        if (p == 255u)
            return;
        s = eng_st_get(r, sq.part, p);
        sq.held |= 1u << k;
        sq.moved &= ~(1u << k);
        sq.fresh &= ~(1u << k);
        if (!(s & 15u)) {
            uint32_t lv = vel >> 3;
            lv = lv < 3u ? 3u : lv > 15u ? 15u : lv;
            s = sq.part == ST_BASS ? (lv < 6u ? 6u : lv) | 1u << 7 | (uint32_t)sq.deg << 10 : lv;
            eng_st_set(r, sq.part, p, s);
            sq.fresh |= 1u << k;
            if (!eng_rh_playing())
                eng_st_hand(sq.part, sq.deg, vel, 0);        /* nothing plays: it is heard as it is put */
            sq_touch();
        }
        return;
    }
    if (w - 32u < ST_NPART) {                        /* a hand: chosen, and struck */
        const uint32_t part = w - 32u;
        const int keep = sq.live && eng_rh_playing();
        if (keep && !eng_st_used(r))                 /* (the pattern it is put in is there before it is) */
            eng_st_set(r, part, 0, eng_st_get(r, part, 0));
        eng_st_hand(part, sq.deg, vel, keep);        /* (the bass: the note put last) */
        if (part != sq.part || keep)
            sq.dirty |= (uint8_t)keep, scr_dirty |= SD_WINDOW;
        sq.part = (uint8_t)part;
        app_say(ST_SAY[part], "");
        return;
    }
    if (w - 32u == BK_HALF && eng_rh_cycle(r) > 16u) {
        sq.half = !sq.half;
        sq.held = 0;
        scr_dirty |= SD_WINDOW;
    }
}

static void sq_key_up(uint32_t k)
{
    const uint32_t r = sq_tape(), w = ST_KEY[k], bit = 1u << k;
    if (sq.held & bit) {
        if (!(sq.fresh & bit) && !(sq.moved & bit) && plat_ms() - sq.at[k] < ST_TAP_MS) {      /* tapped: it goes */
            eng_st_set(r, sq.part, sq_place_of(r, w), 0);
            sq_touch();
        }
        sq.held &= ~bit;
        if (!sq.held && sq.look)
            sq.look = 0, scr.line = 255, scr_dirty |= SD_WINDOW;
    } else if (w == 32u + BK_MINE && !sq.wiped) {     /* mine, and the tape's own: from one to the other */
        const int mine = eng_st_has(r) && !eng_st_used(r);
        if (eng_st_has(r))
            eng_st_use(r, mine);
        sticker(LW_STEPS, ST_WORD, mine ? LW_MINE : LW_ORIGINAL, 0);
        app_say("STEPS", mine ? "MINE" : "ORIGINAL");
        sq_touch();
    }
}

/* once a pass: the holds, the running light and the flashes */
/* With the steps closed and the band playing the rhythm still runs over the white keys, one light, on top of what they say about the
 * maqam: that there is a sequencer under them is seen without opening it. Bit k: the key it is on. */
static uint32_t sq_runner(uint32_t now)
{
    const uint32_t r = sq_tape(), view = sq_view(r), pos = eng_rh_pos();
    uint32_t k;
    if (!eng_rh_playing())
        return 0;
    if (pos != sq.pos)
        sq.pos = (uint8_t)pos, sq.pos_at = now;
    if (now - sq.pos_at > 70u)
        return 0;
    for (k = 0; k < NKEYS; k++)
        if (ST_KEY[k] < 32u && ST_KEY[k] == (pos >= view ? pos - view : pos))
            return 1u << k;
    return 0;
}

static void sq_poll(uint32_t keys, uint32_t now)
{
    const uint32_t r = sq_tape(), cycle = eng_rh_cycle(r), pos = eng_rh_pos(), run = eng_rh_playing() != 0;
    const uint32_t view = sq_view(r), base = cycle > 16u && sq.half ? view : 0u, mark = sq_mark(r);
    uint32_t k, i;
    sq.lit = sq.mid = sq.dim = 0;
    for (i = 0; i < ST_NPART; i++) {
        const uint8_t n = (uint8_t)eng_st_hits(i);
        if (n != sq.hits[i])
            sq.hits[i] = n, sq.hit_at[i] = now, sq.flash |= 1u << i;
        if ((sq.flash >> i & 1u) && now - sq.hit_at[i] > ST_HIT_MS)
            sq.flash &= ~(1u << i);
    }
    if (sq.roll && (!(keys >> sq.roll_key & 1u) || !(m.btn >> B_SEQ & 1u)))        /* either let go: it is over */
        sq.roll = 0;
    if (sq.roll && (run ? pos != sq.roll_pos : now - sq.roll_at >= 110u)) {       /* a stroke a place, the louder ones on the pulse */
        sq.roll_pos = (uint8_t)pos, sq.roll_at = now;
        eng_st_hand(sq.roll - 1u, sq.deg, !run || !(pos % mark) ? sq.roll_vel : (sq.roll_vel * 3u) >> 2, sq.on && sq.live && run);
    }
    if (!sq.on)
        return;
    if (now - sq.open_at < ST_OPEN_MS) {             /* opening: a light runs up the sixteen places, and leaves the steps behind it */
        const uint32_t at = (now - sq.open_at) * 20u / ST_OPEN_MS;
        for (k = 0; k < NKEYS; k++)
            if (ST_KEY[k] < 32u && ST_KEY[k] <= at && ST_KEY[k] + 4u > at) {
                if (ST_KEY[k] + 1u >= at)
                    sq.lit |= 1u << k;
                else
                    sq.mid |= 1u << k;
            }
        if (at < 16u)
            return;
    }
    if (pos != sq.pos)
        sq.pos = (uint8_t)pos, sq.pos_at = now, scr_dirty |= run && !sq.look && !scr.page ? SD_WINDOW : 0;
    for (k = 0; k < NKEYS; k++) {
        const uint32_t w = ST_KEY[k], bit = 1u << k;
        if (w < 32u) {
            const uint32_t p = w < view ? w + base : 255u;
            uint32_t s, here;
            if (p == 255u)
                continue;
            s = eng_st_get(r, sq.part, p);
            here = run && p == pos;
            if (sq.held & bit) {
                sq.lit |= bit;
                if (!sq.look && !(sq.fresh & bit) && now - sq.at[k] > ST_LOOK_MS && (s & 15u))
                    sq.look = 1, scr.line = 255, scr_dirty |= SD_WINDOW;
            } else if (here) {                       /* the light that runs: over an empty place it is lit, over a stroke it blinks */
                if ((s & 15u) && now - sq.pos_at < 60u)
                    ;                                /* (dark for a moment: that is the blink) */
                else
                    sq.lit |= bit;
            } else if (s & 15u) {
                if ((s >> 4 & 7u) && (now >> 7 & 1u))
                    sq.mid |= bit;                   /* a stroke that only comes sometimes twinkles */
                else
                    sq.lit |= bit;                   /* (loud or soft: the soft ones were at an eighth, and looked dark) */
            } else if (run && p == (pos ? pos - 1u : cycle - 1u) && now - sq.pos_at < 90u) {
                sq.mid |= bit;                       /* its tail */
            } else if (!(p % mark)) {
                sq.mid |= bit;                       /* the pulse */
            }
            continue;
        }
        i = w - 32u;
        if (i < ST_NPART) {                          /* the hands, playing */
            const uint32_t struck = sq.flash >> i & 1u;
            if (i == sq.part ? !struck || now - sq.hit_at[i] > ST_HIT_MS / 2u : struck)
                sq.lit |= bit;
            else
                sq.mid |= bit;
        } else if (i == BK_HALF) {
            if (cycle > 16u && (sq.half || (run && pos >= view && (now >> 7 & 1u))))
                sq.lit |= bit;
            else if (cycle > 16u)
                sq.dim |= bit;
        } else if (i == BK_MINE && eng_st_used(r)) {
            sq.lit |= bit;
        } else if (i == BK_WIPE || eng_st_has(r)) {
            sq.dim |= bit;
        }
        if ((keys & bit) && !sq.wiped && now - sq.at[k] > ST_WIPE_MS && (i == BK_WIPE || i == BK_MINE)) {
            sq.wiped = 1;
            if (i == BK_WIPE) {                      /* held: this hand rests; every one of its steps goes */
                uint32_t p;
                for (p = 0; p < cycle; p++)
                    eng_st_set(r, sq.part, p, 0);
                sticker(ST_WORD_OF[sq.part], ST_WORD, LW_ERASED, 0);
            } else {                                 /* held: mine begins again as a copy of the tape's */
                eng_st_mark(r, 0, 0);
                sticker(LW_MINE, ST_WORD, LW_ERASED, 0);
            }
            app_say("STEPS", "ERASED");
            sq_touch();
        }
    }
}

/* ---- the window: eight hands by the places of the cycle, as a deck's lamps */
static void sq_draw(const tape_t *t)
{
    const uint32_t r = sq_tape(), cycle = eng_rh_cycle(r), mark = sq_mark(r), run = eng_rh_playing() != 0, pos = eng_rh_pos();
    const int32_t ltr = lw_lang == LANG_EN, cell = (int32_t)(216u / cycle), x0 = 240 - 6 - cell * (int32_t)cycle;
    const uint32_t key = sq_held_key();
    uint32_t i, p;
    char txt[4];
    g_begin(BAND_WINDOW_Y, BAND_WINDOW_H, sq.look ? C_PAPER : C_INK);
    g_rect(0, 24, 240, 43, t->card_a);
    g_rect(0, 43, 240, 44, C_INK);
    lw_text(ST_WORD_OF[sq.part], ltr ? 8 + LW[ST_WORD_OF[sq.part]].w : 233, 38, C_PAPER, t->card_a);
    if (sq.look && key < NKEYS) {                    /* a step held: its number, and its four lines */
        const uint32_t at = sq_place_of(r, ST_KEY[key]) + 1u;
        digits(txt, at, at > 9u ? 2u : 1u);
        g_text5x2(ltr ? 236 - text5x2_w(txt) : 6, 27, txt, C_PAPER);
        for (i = 0; i < 4u; i++)
            page_line(t, &ST_LINES[sq.part == ST_BASS][i], 44 + 22 * (int32_t)i, i == scr.line);
        g_end();
        return;
    }
    {   /* on the other side: the record lamp, and whose pattern it is */
        const uint32_t own = eng_st_used(r) ? LW_MINE : LW_ORIGINAL;
        const int32_t right = ltr ? 232 : 8 + LW[own].w;
        lw_text(own, right, 38, eng_st_used(r) ? t->card_b : C_PAPER, t->card_a);
        if (sq.live)
            g_disc(ltr ? right - LW[own].w - 12 : right + 12, 33, 5, HEX(0xe4472b));
    }
    for (i = 0; i < ST_NPART; i++) {
        const int32_t y = 47 + 10 * (int32_t)i + (i > 2u ? 1 : 0) + (i > 5u ? 1 : 0);
        const int mine = i == sq.part;
        if (mine)
            g_rect(0, y - 1, 240, y + 9, HEX(0x3a332a));
        g_rect(4, y + 1, 10, y + 7, sq.flash >> i & 1u ? C_AMBER : mine ? C_PAPER : HEX(0x6a5f50));       /* the hand's lamp */
        for (p = 0; p < cycle; p++) {
            const uint32_t s = eng_st_get(r, i, p), lv = s & 15u, here = run && p == pos;
            const int32_t x = x0 + cell * (int32_t)p, w = cell - 2;
            if (lv) {
                const int32_t h = lv > 11u ? 8 : lv > 8u ? 6 : lv > 5u ? 4 : 3;
                const uint16_t c = here ? C_PAPER : !mine ? HEX(0xb8792a) : C_AMBER;
                g_rect(x, y + 8 - h, x + w, y + 8, c);
                if (s >> 4 & 7u)                     /* only sometimes: a hole in it */
                    g_rect(x + w / 2 - 1, y + 8 - h, x + w / 2 + 1, y + 8, C_INK);
                if (i == ST_BASS) {                  /* and how long the bass holds it */
                    uint32_t q;
                    for (q = 1; q <= (s >> 7 & 7u) && p + q < cycle && !(eng_st_get(r, i, p + q) & 15u); q++)
                        g_rect(x + cell * (int32_t)q - 2, y + 5, x + cell * (int32_t)q + w, y + 8, c);
                    if (q > 1u)
                        p += q - 1u;
                }
            } else {
                g_rect(x, y + 6, x + w, y + 8, here ? HEX(0xe4472b) : p % mark ? HEX(0x3f3022) : HEX(0x7a4a24));
            }
        }
    }
    g_end();
}

/* ---- kept by the flash with SAVE: every tape's own pattern, in one object */
#define STEPS_MAGIC (0x4A535450u + 1u)
static struct {
    uint32_t magic;
    struct { uint8_t has, used; } tapes[2];      /* bit r & 7 of tapes[r >> 3]: tape r has one, and plays it */
    uint16_t step[NRHYTHM][ST_NPART][ST_PLACES];                 /* last: a record from a build with fewer tapes is only shorter */
} sq_store;
typedef char sq_store_fits[sizeof sq_store <= PLAT_STORE_MAX ? 1 : -1];

static void sq_boot(void)
{
    uint32_t r, i, p;
    sq.part = 0, sq.deg = 7;
    {   /* a build with fewer tapes kept a shorter record: what it did not know is empty */
        const int head = (int)((char *)sq_store.step - (char *)&sq_store), got = plat_store_load(OBJ_STEPS, &sq_store, sizeof sq_store);
        if (got < head + (int)sizeof sq_store.step[0] * 8 || (got - head) % (int)sizeof sq_store.step[0] || sq_store.magic != STEPS_MAGIC)
            return;
    }
    for (r = 0; r < NRHYTHM; r++) {
        if (!(sq_store.tapes[r >> 3].has >> (r & 7u) & 1u))
            continue;
        for (i = 0; i < ST_NPART; i++)
            for (p = 0; p < ST_PLACES; p++)
                eng_st_load(r, i, p, sq_store.step[r][i][p]);
        eng_st_mark(r, 1, sq_store.tapes[r >> 3].used >> (r & 7u) & 1u);
    }
}

static int sq_save(void)                             /* 0: kept, or nothing to keep */
{
    uint32_t r, i, p;
    int got;
    if (!sq.dirty)
        return 0;
    sq_store.magic = STEPS_MAGIC;
    for (r = 0; r < 2u; r++)
        sq_store.tapes[r].has = sq_store.tapes[r].used = 0;
    for (r = 0; r < NRHYTHM; r++) {
        const int used = eng_st_used(r);
        if (eng_st_has(r))
            sq_store.tapes[r >> 3].has |= (uint8_t)(1u << (r & 7u));
        if (used)
            sq_store.tapes[r >> 3].used |= (uint8_t)(1u << (r & 7u));
        for (i = 0; i < ST_NPART; i++)
            for (p = 0; p < ST_PLACES; p++)
                sq_store.step[r][i][p] = (uint16_t)(eng_st_has(r) ? eng_st_mine(r, i, p) : 0u);
    }
    got = plat_store_save(OBJ_STEPS, &sq_store, sizeof sq_store);
    sq.dirty = got != 0;
    return got;
}
