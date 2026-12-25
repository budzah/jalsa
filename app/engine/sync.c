/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* The clock shared with other machines: 24 to a counted beat, whatever the rhythm, so that both ends show the same number.
 * Leading, the rhythm's own clock is counted into those 24ths and handed out with the moment each one falls on
 * (eng_sync_out). Following, what comes in gives a tempo (the last beat's worth of clocks) and a place, and the rhythm's
 * clock is hurried or held a little until it stands on that place: never a jump, so nothing is struck twice or lost.
 * Start, Stop, Continue and the song position do what they say; Start and Continue play on the clock after them.
 * Part of engine.c's build, inside rhythm.c, before the rhythm's clock. */

#define CK_BEAT 24u
#define CK_LOST 1378u                      /* ticks without a clock (half a second), and it is gone */

static volatile uint8_t ck_mode;           /* SYNC_ */
static volatile uint8_t ck_ext;            /* a clock from outside leads now */
static struct {
    uint32_t t;                            /* ticks since power-on */
    uint32_t seen[CK_BEAT];                /* when the last beat's clocks came */
    uint32_t n;                            /* how many have come in a row */
    uint32_t per;                          /* ticks x 256 between two of them, over the last beat */
    int32_t slow;                          /* the same x 64, settled, for the number on the screen */
    uint32_t last;                         /* when the last one came */
    uint32_t in;                           /* clocks from outside since the rhythm began */
    uint32_t at, frac;                     /* the rhythm's own, and how far to the next, of RH_ONE */
    uint32_t song;                         /* the song position, in clocks */
    uint32_t quiet;                        /* the same as frac, while nothing plays */
    uint8_t armed;                         /* a Start (1) or a Continue (2) waits for its clock */
} ck;

/* what goes out: a ring the audio side fills and the timer empties, each with its moment in the block */
#define CK_OUT 32u
static volatile struct { uint8_t what, tick; } ck_out[CK_OUT];
static volatile uint32_t ck_w, ck_r;
static uint32_t ck_in_block;               /* the control tick of the block being made */

static void ck_send(uint32_t what)
{
    if (ck_ext || ck_mode == SYNC_FOLLOW || ck_mode == SYNC_OFF || ck_w - ck_r >= CK_OUT)
        return;
    ck_out[ck_w % CK_OUT].what = (uint8_t)what;
    ck_out[ck_w % CK_OUT].tick = (uint8_t)ck_in_block;
    ck_w++;
}

static uint32_t ck_beat(void) { return RHYTHMS[rh.playing ? rh.rhythm : rh_want].beat; }

static void ck_begin(void)                 /* the rhythm starts, on the clock that has just come: both counts from here */
{
    ck.at = ck.in = ck.frac = ck.quiet = 0;
    ck_send(0xFAu);
    ck_send(0xF8u);
}

static uint32_t ck_own_step(void) { return ((uint32_t)rh_tempo * ck_beat() * 103885u) >> 10; }     /* RH_ONE x 16 / (60 x 44100) a beat's place */

static uint32_t ck_step(void)              /* how far the rhythm's clock goes in this tick */
{
    uint32_t step, part;
    int32_t off;
    if (!ck_ext || !ck.per)
        return ck_own_step();
    step = ((RH_ONE / CK_BEAT) * ck_beat() << 8) / ck.per;
    part = ((ck.t - ck.last) << 16) / ck.per;            /* what of the next clock has passed, of 256 */
    part = part > 256u ? 256u : part;
    off = (int32_t)((ck.in - ck.at) * 256u + part) - (int32_t)(ck.frac >> 16);       /* how far behind it we are */
    off = off > 1024 ? 1024 : off < -1024 ? -1024 : off;
    return (uint32_t)((int32_t)step + ((int32_t)(step >> 8) * off >> 4));            /* a clock behind: a sixteenth faster */
}

static void ck_count(uint32_t step)        /* the rhythm has gone on by that much: count its 24ths */
{
    const uint32_t beat = ck_beat();
    ck.frac += step * CK_BEAT / beat;
    if (ck.frac >= RH_ONE) {
        ck.frac -= RH_ONE;
        ck.at++;
        ck_send(0xF8u);
    }
}

/* somebody takes the lead of a band that already plays, and has not said where he is: his clocks and ours were counted from
 * different moments, so from now on they are counted together. What is left between them is less than half a clock */
static void ck_take(void)
{
    if (!ck_ext)
        ck.in = ck.at + (ck.frac >= RH_ONE / 2u);
    ck_ext = 1;
}

static void rh_play_from(uint32_t intro, uint32_t clocks);
static void rh_stop(void);

static void ck_msg(uint32_t what, uint32_t v)            /* from the render: 0xF8, 0xFA, 0xFB, 0xFC, 0xF2 */
{
    if (ck_mode == SYNC_SEND || ck_mode == SYNC_OFF)
        return;
    if (what == 0xF2u) {                                 /* the song position, in sixteenths of the leader */
        ck.song = v * 6u;
    } else if (what == 0xFAu || what == 0xFBu) {
        ck.armed = what == 0xFAu ? 1u : 2u;
        if (what == 0xFAu)
            ck.song = 0;
    } else if (what == 0xFCu) {
        ck.armed = 0;
        if (rh.playing) {
            ck.song += ck.in + 1u;                       /* (a Continue goes on with the clock after this one) */
            ck_ext = 1;                                  /* (told to stop: nothing is told back) */
            ck.last = ck.t;
            rh_stop();
        }
    } else if (what == 0xF8u) {
        uint32_t many;
        if (ck.n > 2u && (ck.t - ck.last) * 256u > 4u * ck.per)
            ck.n = 0;                                    /* a gap: the tempo is measured anew */
        many = ck.n < CK_BEAT ? ck.n : CK_BEAT;
        if (many)
            ck.per = ((ck.t - ck.seen[ck.n < CK_BEAT ? 0u : ck.n % CK_BEAT]) * 256u + (many >> 1)) / many;
        ck.seen[ck.n % CK_BEAT] = ck.t;
        ck.last = ck.t;
        ck.n = ck.n + 1u < 1024u * CK_BEAT ? ck.n + 1u : CK_BEAT;
        ck.in++;
        if (ck.n > 6u || ck.armed)
            ck_take();                                   /* somebody leads: nothing goes out from here */
        if (ck.armed) {
            const uint32_t cycle = CK_BEAT / RHYTHMS[rh_want].beat * RHYTHMS[rh_want].cycle, from = ck.armed == 1u ? 0u : ck.song;
            ck.armed = 0;
            rh_play_from(0, cycle ? from % cycle : 0u);
        }
        if (ck_ext && ck.n >= CK_BEAT && ck.per) {       /* the number on the screen, which the echo goes by too */
            int32_t to = (int32_t)(ck.per << 6) - ck.slow, bpm, now = rh_tempo;       /* smoothed: a clock is read to 2.9 ms */
            ck.slow += to > ck.slow >> 4 || -to > ck.slow >> 4 ? to : to >> 5;
            bpm = (int32_t)(225792000u / (uint32_t)ck.slow);                           /* 2 x 64 x 1,764,000: in halves */
            if (bpm > 2 * now + 1 || bpm < 2 * now - 1 || ck.n == CK_BEAT)
                now = (bpm + 1) >> 1;
            rh_tempo = (uint16_t)(now < 40 ? 40 : now > 240 ? 240 : now);
        }
    }
}

static void ck_tick(void)                  /* once a control tick, before the rhythm's clock */
{
    ck.t++;
    if (ck_ext && ck.t - ck.last > CK_LOST)              /* the leader has gone: the band goes on by itself */
        ck_ext = 0, ck.n = 0;
    if (!rh.playing && !ck_ext) {                        /* nothing plays: the tempo is told all the same */
        ck.quiet += ck_own_step() * CK_BEAT / ck_beat();
        if (ck.quiet >= RH_ONE)
            ck.quiet -= RH_ONE, ck_send(0xF8u);
    }
}

static void ck_reset(void)
{
    ck_ext = 0;
    ck.n = ck.per = ck.in = ck.at = ck.frac = ck.quiet = ck.song = 0;
    ck.armed = 0;
}
