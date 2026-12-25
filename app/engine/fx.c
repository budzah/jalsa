/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* The effects, shared by the whole band: one echo in time with the rhythm, one room, one chorus, and the tape that
 * everything goes through last (warmth, wow and flutter, tone, hiss). Each part of the band has its own send, so the
 * seven parts sit in one room. Written for this project; fixed point, by the rules at the top of fm.c. The echo and
 * the room run at half the audio rate: a tape echo and a room are dull at the top anyway, and it halves their cost.
 * Part of engine.c's build, after string.c. */

#define FXH (JT_CTRL / 2u)
#define EC_LEN 32768u                      /* the echo's tape: 1.49 s at 22,050 Hz */
#define CH_LEN 1024u
static int16_t ec_line[EC_LEN] JE_POOL;
static int32_t rm_line[5840] JE_POOL;      /* the room's six lines, one after another */
static int32_t ch_line[CH_LEN] JE_POOL;
static int32_t tp_line[2][CH_LEN] JE_POOL;

static const uint16_t RM_LEN[6] = {131, 379, 887, 1151, 1433, 1777};   /* two diffusers, then the four walls */
static const uint16_t RM_AT[6] = {0, 131, 510, 1397, 2548, 3981};

static struct {
    int32_t on;                            /* the FX button: 0..256, a step a tick */
    int32_t echo, room, cho, warm, wob, hiss;   /* the amounts as they are now, Q8, gliding to the panel's */
    uint32_t ew, ed;                       /* the echo's write head, and its delay in Q8 samples */
    int32_t elp, edc, eo[2];               /* its filters, and its last outputs for the step up to 44,100 */
    uint16_t ri[6];
    int32_t rlp[4], ro[2];
    uint32_t cw, cph;
    int32_t cd[2];
    uint32_t tw, wph, fph;
    int32_t td, tlp[2];
    uint32_t rng;
    uint32_t quiet;                        /* ticks since anything was sent: the tails are over, nothing runs */
} fx;

static int32_t clamp16(int32_t x) { return x > 32767 ? 32767 : x < -32767 ? -32767 : x; }
static int32_t fx_to(int32_t now, int32_t want) { return now + (want > now ? 1 : want < now ? -1 : 0); }

static void fx_reset(void)
{
    uint32_t i;
    for (i = 0; i < sizeof fx; i++)
        ((uint8_t *)&fx)[i] = 0;
    for (i = 0; i < EC_LEN; i++)
        ec_line[i] = 0;
    for (i = 0; i < 5840u; i++)
        rm_line[i] = 0;
    for (i = 0; i < CH_LEN; i++)
        ch_line[i] = tp_line[0][i] = tp_line[1][i] = 0;
    fx.rng = 0x2545F491u;
    fx.ed = 8000u << 8;
    fx.on = 256;
    fx.quiet = 1u << 20;
}

/* the echo's time: a part of the counted pulse, at the tempo that is running */
static const uint8_t EC_NUM[6] = {1, 1, 1, 3, 1, 3}, EC_DEN[6] = {4, 3, 2, 4, 1, 2};
static uint32_t echo_len(uint32_t which, uint32_t bpm)
{
    uint32_t n = 1323000u * EC_NUM[which % 6u] / (bpm * EC_DEN[which % 6u]);      /* 22,050 x 60 / bpm (no constant divides) */
    while (n > EC_LEN - 600u)
        n >>= 1;
    return n;
}

/* one tick: what was sent to the echo, the room and the chorus comes back in wet[2][] */
static void fx_tick(const int32_t *es, const int32_t *rs, const int32_t *cs, int32_t (*wet)[JT_CTRL], uint32_t bpm)
{
    uint32_t i, k, any = 0;
    for (i = 0; i < JT_CTRL; i++)
        any |= (uint32_t)(es[i] | rs[i] | cs[i]);
    fx.quiet = any ? 0u : fx.quiet + 1u;
    if (fx.quiet > 16000u) {               /* six seconds of nothing: every tail has died (rooms and echoes both) */
        fx.quiet = 16001u;
        fx.ed = echo_len((uint32_t)ep[EP_ECHO_TIME], bpm) << 8;         /* (nobody hears the tape wind) */
        return;
    }
    {   /* the echo */
        const uint32_t want = echo_len((uint32_t)ep[EP_ECHO_TIME], bpm) << 8;
        const int32_t fb = 20 + ep[EP_ECHO_FB] * 13;
        int32_t move = ((int32_t)want - (int32_t)fx.ed) >> 7, step;
        if (move > 1200)                   /* a new time winds the tape there: heard as a slide, never a click */
            move = 1200;
        if (move < -1200)
            move = -1200;
        if (!move)
            move = (int32_t)want - (int32_t)fx.ed;
        step = move / (int32_t)FXH;
        for (i = 0; i < FXH; i++) {
            const int32_t in = clamp16(((es[2u * i] >> 1) + (es[2u * i + 1u] >> 1)) >> 8);
            uint32_t at, f;
            int32_t a, b, x, y;
            fx.ed = (uint32_t)((int32_t)fx.ed + step);
            at = (fx.ew << 8) - fx.ed;
            f = at & 255u;
            a = ec_line[(at >> 8) & (EC_LEN - 1u)];
            b = ec_line[((at >> 8) + 1u) & (EC_LEN - 1u)];
            x = a + (((b - a) * (int32_t)f) >> 8);
            y = ec_line[((at >> 8) + 243u) & (EC_LEN - 1u)];   /* the other ear hears it 11 ms sooner */
            fx.elp += ((x - fx.elp) * 120) >> 8;               /* each pass is duller, as on tape ... */
            fx.edc += (fx.elp * 64 - fx.edc) >> 7;           /* ... and thinner */
            ec_line[fx.ew & (EC_LEN - 1u)] = (int16_t)clamp16(in + (fx.elp - (fx.edc >> 6)) * fb / 256);
            fx.ew++;
            wet[0][2u * i] += (x + fx.eo[0]) * 128;
            wet[0][2u * i + 1u] += x * 256;
            wet[1][2u * i] += (y + fx.eo[1]) * 128;
            wet[1][2u * i + 1u] += y * 256;
            fx.eo[0] = x;
            fx.eo[1] = y;
        }
    }
    if (!fx_lite) {   /* the room: two diffusers and four walls that feed each other */
        const int32_t g = 130 + ep[EP_ROOM_SIZE] * 7;
        for (i = 0; i < FXH; i++) {
            int32_t x = clamp16(((rs[2u * i] >> 1) + (rs[2u * i + 1u] >> 1)) >> 8) * 4, s, d[4], l, r;
            for (k = 0; k < 2u; k++) {
                int32_t *p = &rm_line[RM_AT[k] + fx.ri[k]], y = *p;
                x -= (y * 5) >> 3;
                *p = x;
                x = y + ((x * 5) >> 3);
                fx.ri[k] = (uint16_t)(fx.ri[k] + 1u < RM_LEN[k] ? fx.ri[k] + 1u : 0u);
            }
            for (k = 0; k < 4u; k++) {
                const int32_t y = rm_line[RM_AT[k + 2u] + fx.ri[k + 2u]];
                fx.rlp[k] += ((y - fx.rlp[k]) * 150) >> 8;
                d[k] = fx.rlp[k];
            }
            s = (d[0] + d[1] + d[2] + d[3]) >> 1;
            for (k = 0; k < 4u; k++) {
                rm_line[RM_AT[k + 2u] + fx.ri[k + 2u]] = (k & 1u ? -x : x) / 2 + (d[k] - s) * g / 256;
                fx.ri[k + 2u] = (uint16_t)(fx.ri[k + 2u] + 1u < RM_LEN[k + 2u] ? fx.ri[k + 2u] + 1u : 0u);
            }
            l = d[0] + d[2];
            r = d[1] - d[3];
            wet[0][2u * i] += (l + fx.ro[0]) * 32;
            wet[0][2u * i + 1u] += l * 64;
            wet[1][2u * i] += (r + fx.ro[1]) * 32;
            wet[1][2u * i + 1u] += r * 64;
            fx.ro[0] = l;
            fx.ro[1] = r;
        }
    }
    {   /* the chorus: two moving copies, one an ear */
        int32_t want[2], step[2];
        fx.cph += 992000u;                 /* 0.64 Hz */
        for (k = 0; k < 2u; k++) {
            want[k] = (420 << 8) + ((sine_q15(fx.cph + (k << 30)) * 170) >> 7);
            step[k] = (want[k] - fx.cd[k]) / (int32_t)JT_CTRL;
        }
        for (i = 0; i < JT_CTRL; i++) {
            ch_line[fx.cw & (CH_LEN - 1u)] = cs[i] >> 4;
            for (k = 0; k < 2u; k++) {
                uint32_t at;
                int32_t a, b;
                fx.cd[k] += step[k];
                at = (fx.cw << 8) - (uint32_t)fx.cd[k];
                a = ch_line[(at >> 8) & (CH_LEN - 1u)];
                b = ch_line[((at >> 8) + 1u) & (CH_LEN - 1u)];
                wet[k][i] += (a + (((b - a) >> 8) * (int32_t)(at & 255u))) * 16;
            }
            fx.cw++;
        }
    }
}

/* the tape: everything goes through it, both sides in place */
/* A filter in two halves of a turn: a state-variable one (Chamberlin's), lows or highs, 12 dB an octave. f is
 * 2 sin(pi fc / fs), q the damping, both Q20; the products are 64 bits wide in a call of their own, so that a low
 * corner stays exact and quiet. */
typedef struct { int32_t lo, ba; } svf_t;
static int32_t svf(svf_t *s, int32_t x, int32_t f, int32_t q, int highs)
{
    int32_t hi;
    s->lo += muls20(s->ba, f);
    hi = x - s->lo - muls20(s->ba, q);
    s->ba += muls20(hi, f);
    return highs ? hi : s->lo;
}

/* The mix's filter: one knob. Left of the middle the highs go, from 6 kHz down to 110 Hz; right of it the lows, from 60 Hz
 * up to 4.2 kHz. Over everything, or over the band alone, so that the player stands clear of it. */
static struct {
    svf_t s[4];
    int32_t f, q, wet;                     /* wet 0..256: it comes and goes without a click */
    uint8_t highs, band;                   /* changed only while it is not heard */
} flt;

static void flt_set(void)
{
    static const int32_t LOWS[15] = {869335, 662131, 501369, 378394, 285055, 214517, 161338, 121303, 91185, 68537, 51512, 38714, 29096, 21867, 16433};
    static const int32_t HIGHS[15] = {8964, 12142, 16446, 22277, 30175, 40872, 55360, 74981, 101546, 137504, 186143, 251862, 340470, 459473, 618146};
    const int32_t knob = ep[EP_FILTER], n = !fx_want ? 0 : knob < -15 ? -15 : knob > 15 ? 15 : knob;       /* the FX button lets go of it: the drop */
    const uint8_t highs = n > 0, band = ep[EP_FILTER_ON] == 1;
    const int same = highs == flt.highs && band == flt.band;
    uint32_t i;
    if (n && !flt.wet) {
        flt.highs = highs, flt.band = band;
        flt.f = n < 0 ? LOWS[-n - 1] : HIGHS[n - 1];
        for (i = 0; i < 4u; i++)
            flt.s[i].lo = flt.s[i].ba = 0;
    }
    if (n && same)
        flt.f += ((n < 0 ? LOWS[-n - 1] : HIGHS[n - 1]) - flt.f) >> 5;
    flt.q = 1363149 - 73400 * ep[EP_FILTER_RES];         /* 1.3 .. 0.25 */
    flt.wet += (n && same) || (n && !flt.wet) ? 8 : -8;
    flt.wet = flt.wet > 256 ? 256 : flt.wet < 0 ? 0 : flt.wet;
}

static void flt_line(uint32_t k, int32_t *x)
{
    uint32_t i;
    for (i = 0; i < JT_CTRL; i++) {
        const int32_t y = svf(&flt.s[k], x[i], flt.f, flt.q, flt.highs);
        x[i] = flt.wet == 256 ? y : x[i] + ((y - x[i]) >> 8) * flt.wet;
    }
}

/* The violin's body. A string alone has one recipe of overtones for every note; the wood adds its own, that stand still while
 * the notes move through them, so that no two notes are coloured alike and a vibrato shimmers. Four of them, found together
 * with the voices on eleven notes of a solo violin and ten of a section (docs/SOUND.md). All of a side's violins go through one. */
#define NBODY 4u
static const struct { int32_t f, q, g; } BODY[NBODY] = {{79161, 262144, 331519}, {154039, 262144, 338393}, {335148, 262144, 396332}, {601136, 436907, 660553}};      /* 530, 1032, 2253, 4081 Hz; +7 to +8 dB */
static struct { svf_t s[NBODY]; uint16_t left; } bod[2];
static void body_reset(void)
{
    uint32_t i;
    for (i = 0; i < sizeof bod; i++)
        ((uint8_t *)bod)[i] = 0;
}
static void body_tick(uint32_t side, int32_t *x, int playing)
{
    uint32_t i, k;
    if (playing)
        bod[side].left = 400;                  /* 0.15 s: it rings a little after */
    else if (!bod[side].left)
        return;
    else if (!--bod[side].left) {
        for (k = 0; k < NBODY; k++)
            bod[side].s[k].lo = bod[side].s[k].ba = 0;
        return;
    }
    for (k = 0; k < NBODY; k++) {
        svf_t s = bod[side].s[k];
        const int32_t f = BODY[k].f, q = BODY[k].q, g = BODY[k].g;
        for (i = 0; i < JT_CTRL; i++) {
            s.lo += muls20(s.ba, f);
            s.ba += muls20(x[i] - s.lo - muls20(s.ba, q), f);
            x[i] += muls20(s.ba, g);
        }
        bod[side].s[k] = s;
    }
}

static void tape_tick(int32_t (*mix)[JT_CTRL])
{
    const int32_t tone = fx.on > 128 ? ep[EP_TONE] : 0;
    uint32_t i, k;
    int32_t want, step;
    if (!fx.warm && !fx.wob && !fx.hiss && !tone && fx.td < 256)
        return;
    fx.wph += 850000u;                     /* wow, 0.55 Hz, and flutter, 6.3 Hz */
    fx.fph += 9740000u;
    want = fx.wob ? ((fx.wob * (32768 + sine_q15(fx.wph))) >> 8) * 54 / 256 + ((fx.wob * (32768 + sine_q15(fx.fph))) >> 8) * 3 / 256 + 256 : 0;
    step = want - fx.td;                   /* (moving the head itself is a slide of the pitch: a little at a time) */
    step = step > 64 ? 64 : step < -64 ? -64 : step;
    for (i = 0; i < JT_CTRL; i++) {
        const uint32_t at = (fx.tw << 8) - (uint32_t)(fx.td + step * (int32_t)i / (int32_t)JT_CTRL);
        fx.rng = fx.rng * 1664525u + 1013904223u;
        for (k = 0; k < 2u; k++) {
            int32_t x = mix[k][i], a, b;
            tp_line[k][fx.tw & (CH_LEN - 1u)] = x;
            a = tp_line[k][(at >> 8) & (CH_LEN - 1u)];
            b = at & 255u ? tp_line[k][((at >> 8) + 1u) & (CH_LEN - 1u)] : a;
            x = a + (((b - a) >> 8) * (int32_t)(at & 255u));
            if (fx.warm) {                 /* a soft shoulder, louder things rounder: 1.5 u - u^3 / 2 */
                int32_t u = clamp16((x >> 8) + (((x >> 8) * (fx.warm >> 1)) >> 8)), u2 = (u * u) >> 15;
                int32_t g = 32768 + (((16384 - (u2 >> 1)) * fx.warm) >> 8);    /* Q15: 1 .. 1.5 for what is quiet */
                x = x > 16777215 ? 16777215 : x < -16777215 ? -16777215 : x;
                x = ((x >> 4) * (g >> 6)) >> 5;
                x -= ((x >> 8) * fx.warm) >> 2;                                /* and about as loud as before */
            }
            fx.tlp[k] += ((x - fx.tlp[k]) >> 8) * 74;      /* 2.4 kHz */
            if (tone)
                x += ((x - fx.tlp[k]) >> 3) * tone;
            if (fx.hiss)
                x += (((int32_t)((k ? fx.rng << 9 : fx.rng) >> 16) - 32768) * fx.hiss) >> 8;
            mix[k][i] = x;
        }
        fx.tw++;
    }
    fx.td += step;
}
