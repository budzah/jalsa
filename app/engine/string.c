/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* The plucked string, for the oud and the qanun: a commuted waveguide (J. O. Smith; M. Karjalainen, V. Valimaki and
 * others). A real instrument's sound is the pluck, convolved with the string, convolved with the body. The order of
 * convolutions does not matter, so the body is folded into the pluck beforehand: tools/gen_strings.py turns the
 * measured body of each instrument into one short table, and here that table is fed to a string that is only a delay
 * line and a small filter. A course is two strings, a few cents apart, as on the instrument: their beating is the
 * slow life in a held note. Fixed point, by the rules at the top of fm.c. Part of engine.c's build, after fm.c.
 *
 * One string, a sample:  out = allpass(line[now - L]);  low += b (out - low);  line[now] = low - loss low + pluck.
 * L, the allpass and the filter's own delay add up to one period, whatever the tuning asks. */

#define SL 1024u                           /* the longest string: 43 Hz */
#ifndef JE_POOL
#define JE_POOL __attribute__((section(".pool")))
#endif

typedef struct {
    int32_t apx, apy, low;
    uint32_t len;
    int32_t ap;                            /* the allpass coefficient, Q10 */
} course_t;

#define TOUCH 64u                          /* it comes down on it, and leaves it, in 1.5 ms */
typedef struct {
    course_t c[2];
    uint32_t w;                            /* where both lines are written */
    uint32_t pos, exlen;                   /* where in the pluck, and its length, in samples */
    uint32_t comb;                         /* the pluck's echo from the bridge: samples behind */
    int32_t exlow, exb, exgain;            /* the pluck's lowpass (a soft touch is a dull one), and its level */
    uint32_t period;                       /* as last tuned, Q16 samples */
    uint32_t quiet;
    uint32_t touch, turn;                  /* the pick lies on the string: samples left, and of how many */
    uint32_t ring;                         /* its loss, x this Q8 (0: as measured) ... */
    int32_t stop;                          /* ... and the hand that stops it (0: the instrument's): shape.c */
    uint32_t loud, top, left;              /* how loud it is, was at most since it was struck, and was when the key was let go */
    uint32_t up;                           /* the next stroke of a tremolo goes up */
    const string_note_t *n;
} string_t;

#define STR_N (JE_NVOICE + 1u)              /* one for each voice, and the bass's own */
#define STR_OF_BASS JE_NVOICE
static int32_t lines[STR_N][2][SL] JE_POOL;
static string_t strs[STR_N];

/* a pitch's period in samples, Q16: the increment table read backwards. 2^32/inc = T, and T x 65536 is the
 * increment of a pitch as far below 8.794 octaves as this one is above 0. Read three octaves higher and brought back
 * down, so that it holds past MIDI 127 with every bend on it: 8.794 octaves is only MIDI 105.5 */
#define PERIOD_TOP (576341u + (3u << 16))
static uint32_t period_q16(uint32_t pitch) { return tun_inc(pitch < PERIOD_TOP ? PERIOD_TOP - pitch : 0u) >> 3; }

static int32_t sine_q15(uint32_t ph)                    /* (rhythm.c's too) */
{
    uint32_t i = ph >> 22;
    int32_t a = JT_SINE[i];
    return a + (((JT_SINE[i + 1u] - a) * (int32_t)((ph >> 6) & 0xFFFFu)) >> 16);
}

static void course_tune(course_t *c, const string_note_t *n, uint32_t pitch)
{
    uint32_t d, period = period_q16(pitch);
    int32_t num, den;
    const int high = period < (64u << 16);
    period -= n->delay;                                /* the loop filter's own delay */
    /* the allpass takes between a half and one and a half; on the very shortest strings 0.3 to 1.3, since past half a
     * period it would no longer be stable */
    c->len = (period - (period < (8u << 16) ? 19661u : 32768u)) >> 16;
    d = (period - (c->len << 16) + 32u) >> 6;          /* Q10 */
    if (high) {                                        /* a short string: the delay has to be right at the note itself, */
        uint32_t inc = tun_inc(pitch) >> 11;           /* not only far below it: sin((1 - d) w/2) / sin((1 + d) w/2) */
        num = d < 1024u ? sine_q15(inc * (1024u - d)) : -sine_q15(inc * (d - 1024u));
        den = sine_q15(inc * (1024u + d));
    } else {                                           /* the same where the sines are straight lines */
        num = 1024 - (int32_t)d;
        den = 1024 + (int32_t)d;
    }
    num *= 1024;
    c->ap = (num + (num < 0 ? -(den >> 1) : den >> 1)) / den;
}

/* past what the line can hold, the octave above; past what the allpass can (MIDI 131.8, a period of 2.65 samples: more
 * than note 127 bent full up), the octave below */
static uint32_t string_pitch(uint32_t pitch)
{
    while (pitch < 160000u)
        pitch += 65536u;
    while (pitch > 720000u)
        pitch -= 65536u;
    return pitch;
}

static void string_tune(string_t *s, const string_patch_t *p, uint32_t pitch)
{
    uint32_t a;
    pitch = string_pitch(pitch);
    a = period_q16(pitch);
    if (a == s->period)
        return;
    s->period = a;
    course_tune(&s->c[0], s->n, pitch - (p->spread >> 1));
    course_tune(&s->c[1], s->n, pitch + (p->spread >> 1));
}

static void string_start(uint32_t i, const string_patch_t *p, int32_t note, uint32_t pitch, uint32_t vel)
{
    string_t *s = &strs[i];
    uint32_t k, t;
    for (k = 0; k < SL; k++)
        lines[i][0][k] = lines[i][1][k] = 0;
    for (k = 0; k < sizeof *s; k++)
        ((uint8_t *)s)[k] = 0;
    while (note < 29)
        note += 12;                                    /* (as string_pitch does) */
    s->n = &STR_NOTE[p - STRINGS][note];
    string_tune(s, p, pitch);
    t = s->period >> 16;
    s->exlen = (uint32_t)p->n << 1;
    s->comb = (t * p->pluck) >> 8;                     /* pluck: where the risha strikes, in 1/256ths of the string */
    s->exb = (int32_t)(p->soft + (((1024u - p->soft) * vel) >> 7));
    s->exgain = (int32_t)(40u + vel);
}

/* The same string struck again while it sounds (the risha's tremolo). The pick stops the string for a moment as it passes: without
 * that the strokes pile up on what still rings, and on some notes at some speeds they swelled into one hum. So what goes round is
 * turned down once, to a third, while the new pluck goes in whole. Down is stronger than up. */
static void string_again(uint32_t i, const string_patch_t *p, uint32_t vel)
{
    string_t *s = &strs[i];
    s->pos = 0;
    s->exlow = 0;
    s->exb = (int32_t)(p->soft + (((1024u - p->soft) * vel) >> 7));
    s->exgain = (int32_t)((40u + vel) * (s->up ? 9u : 12u)) >> 4;
    s->up ^= 1u;
    s->top = 0;
    if (!s->touch)
        s->turn = s->touch = (s->period >> 16) + TOUCH;
}

/* a new note on a string that may still sound: the finger moves along it and strikes again (the bass) */
static void string_next(uint32_t i, const string_patch_t *p, int32_t note, uint32_t pitch, uint32_t vel)
{
    string_t *s = &strs[i];
    while (note < 29)
        note += 12;
    s->n = &STR_NOTE[p - STRINGS][note];
    s->period = 0;                                     /* (tuned anew, with this note's filter) */
    string_tune(s, p, pitch);
    s->comb = ((s->period >> 16) * p->pluck) >> 8;
    s->pos = s->quiet = 0;
    s->exlow = 0;
    s->exb = (int32_t)(p->soft + (((1024u - p->soft) * vel) >> 7));
    s->exgain = (int32_t)(40u + vel);
}

static int32_t pluck_at(const string_patch_t *p, uint32_t pos, uint32_t len)   /* the table is at half the rate */
{
    const int16_t *t = STR_PLUCK + p->at;
    if (pos >= len)
        return 0;
    return pos & 1u ? ((int32_t)t[pos >> 1] + t[(pos >> 1) + 1u]) >> 1 : t[pos >> 1];
}

/* what one turn takes from a sample: rounded so that either sign always loses something, or the last crumb of a note would go
 * round for ever and keep its voice */
static int32_t string_loss(int32_t x, int32_t loss)
{
    const int32_t y = (x >> 4) * (loss >> 2);
    return (y + (4095 & ~(y >> 31))) >> 12;
}

/* one control tick into mix[]; 0 when the string has died away */
static int string_tick(uint32_t i, const string_patch_t *p, uint32_t pitch, int32_t gate, uint32_t gain, int32_t *mix)
{
    string_t *s = &strs[i];
    int32_t *l0 = lines[i][0], *l1 = lines[i][1], loss, peak = 0;
    course_t a, b;
    const int32_t lp = s->n->lp;
    uint32_t k;
    string_tune(s, p, pitch);
    loss = s->n->loss;
    if (s->ring)
        loss = (int32_t)(((uint32_t)loss * s->ring) >> 8);
    if (!gate)
        loss += s->stop ? s->stop : p->damp;                               /* the finger lifts: the string is stopped, not cut */
    loss = loss > 130000 ? 130000 : loss;
    a = s->c[0];
    b = s->c[1];
    for (k = 0; k < JT_CTRL; k++) {
        const uint32_t w = s->w & (SL - 1u);
        int32_t ex = 0, x, y, out, held;
        if (s->pos < s->exlen + s->comb) {
            x = pluck_at(p, s->pos, s->exlen);
            if (s->pos >= s->comb)
                x -= (pluck_at(p, s->pos - s->comb, s->exlen) * p->echo) >> 7;
            s->exlow += ((x - s->exlow) * s->exb) >> 10;
            ex = (s->exlow * s->exgain) >> 6;
            s->pos++;
        }
        if (s->touch) {                                /* 256 down to 85, through one turn of the string, and back */
            const uint32_t in = s->turn - s->touch--;
            const uint32_t down = in < TOUCH ? in : s->touch < TOUCH ? s->touch : TOUCH;
            held = 256 - (int32_t)((down * 171u) >> 6);
        } else {
            held = 256;
        }
        x = l0[(w - a.len) & (SL - 1u)];
        y = (((x - a.apy) * a.ap) >> 10) + a.apx;
        a.apx = x;
        a.apy = y;
        a.low += ((y - a.low) * lp + 512) >> 10;
        l0[w] = ((a.low >> 8) * held + (((a.low & 255) * held) >> 8)) - string_loss(a.low, loss) + ex;
        out = y;
        if (p->second) {
            x = l1[(w - b.len) & (SL - 1u)];
            y = (((x - b.apy) * b.ap) >> 10) + b.apx;
            b.apx = x;
            b.apy = y;
            b.low += ((y - b.low) * lp + 512) >> 10;
            l1[w] = ((b.low >> 8) * held + (((b.low & 255) * held) >> 8)) - string_loss(b.low, loss) + ((ex * p->second) >> 7);
            out += y;
        }
        s->w++;
        if (out > peak)
            peak = out;
        mix[k] += (out >> 4) * (int32_t)gain;
    }
    s->c[0] = a;
    s->c[1] = b;
    s->loud = (uint32_t)peak > s->loud ? (uint32_t)peak : s->loud - (s->loud >> 7);
    s->top = s->loud > s->top ? s->loud : s->top;
    if (!gate && !s->left)
        s->left = s->loud | 1u;
    s->quiet = peak < 60 && s->pos >= s->exlen ? s->quiet + 1u : 0u;
    return s->quiet < 60u;
}
