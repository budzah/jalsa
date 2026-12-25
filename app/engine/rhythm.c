/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* The rhythm: a clock, the pattern player, a small kit of recorded drums, the claps and the bass. The patterns are
 * data (assets/rhythms/ -> data/rhythms.h). It runs inside the render, a control tick at a time (0.36 ms), so its
 * time is the sample clock's and nothing on the panel can hold it up. Fixed point, by the rules at the top of fm.c.
 * Part of engine.c's build, after fm.c.
 *
 * The panel sets plain words (tempo, level, claps, balance, mutes, bass) and queues play, stop, fill and ending. A new
 * rhythm or level waits for the end of the cycle; the first stroke after PLAY comes at once. */

enum { DR_DUM, DR_TAK, DR_KA, DR_CLAP, DR_LOW, DR_MID, DR_RIQ, DR_N };
#define RH_ONE (1u << 24)                  /* one place of the pattern on the clock */
#define NDRUM 20u

/* A kit names the recorded stroke for dum, tak and ka, how fast it is played (Q12: a smaller drum is a faster one)
 * and how loud (of 128). The recordings are assets/kit/, turned into data/kit.h. */
typedef struct {
    uint8_t take;
    uint16_t speed;
    uint8_t level;
} drum_sound_t;

typedef char every_tape_counted[JE_NRHYTHM == JE_NRHYTHM_MAX ? 1 : -1];
static const drum_sound_t KIT[4][3] = {
    {{KIT_TABLA_DUM, 4096, 74}, {KIT_TABLA_TAK, 4096, 96}, {KIT_TABLA_KA, 4096, 76}},     /* tabla */
    {{KIT_TAR_DUM, 4096, 84}, {KIT_TAR_TAK, 4096, 88}, {KIT_TAR_TAK, 4500, 50}},           /* frame drums */
    {{KIT_TABLA_DUM, 5800, 84}, {KIT_TABLA_TAK, 5300, 104}, {KIT_TABLA_KA, 5000, 76}},     /* mirwas: the small drum, higher */
    {{KIT_TAR_DUM, 4300, 58}, {KIT_TAR_TAK, 4096, 96}, {KIT_TAR_TAK, 3700, 58}},           /* zir: frame drums round the big one */
};
/* The low drums, for each kit: the big one and the one that answers it. Every recording of the reference has the two
 * (assets/kit/, tools/make_kit.py); the mirwas has small ones. */
static const drum_sound_t LOWS[4][2] = {
    {{KIT_LOW, 4370, 112}, {KIT_MID, 4096, 152}},                                          /* 81 and 152 Hz */
    {{KIT_LOW, 3890, 124}, {KIT_MID, 4300, 96}},                                           /* 72 and 160 */
    {{KIT_MID, 2560, 112}, {KIT_MID, 4700, 96}},                                           /* 95 and 174 */
    {{KIT_ZIR, 4096, 124}, {KIT_ZIR, 5113, 100}},                                          /* 137 and 171, as measured on two of them */
};
#define LOW_INC 27391u                      /* where the two recordings settle: 72 Hz and 151, of 2^24 a turn */
#define MID_INC 57446u
#define ZIR_INC 52119u
static const drum_sound_t CLAPS = {KIT_CLAP, 4096, 82}, ONE_CLAP = {KIT_SOLO, 4096, 104}, RIQ = {KIT_RIQ, 4096, 62},
                          TARS = {KIT_TAR_TAK, 4350, 88}, DUFF = {KIT_TAR_TAK, 3400, 80};   /* the row of frame drums behind a tabla */

typedef struct {
    uint8_t on, kind, level, choke;
    uint16_t wait;                         /* ticks before it sounds: a hand that is a little late */
    uint16_t gain;                         /* 0..256 */
    uint8_t side[2];                       /* where it sits, left and right, of 128 */
    uint32_t pos, step;                    /* where in the recording, and how fast through it, Q16 */
    const take_t *t;
} drum_t;

static drum_t drums[NDRUM];
static struct {
    uint8_t on, gate;                      /* it sounds; the finger is on the string */
    uint8_t born;                          /* counted, a note at a time */
    int16_t note;
    uint8_t sound;                         /* which bass it is (BASSES), taken at each note */
    struct { uint8_t wait, slide, dead; int8_t d; uint8_t vel; } next;     /* a note that a human hand has not played yet */
    int32_t tilt;                          /* the tone knob's filter */
    uint32_t snap;                         /* the synthesizers' bite, falling away */
    uint32_t saw[2];
    int32_t lp;                            /* the saws, and their filter's second half (its first is `low`) */
    uint16_t age;                          /* ticks since the note began */
    int8_t root;                           /* the degree the line stands on for this cycle: 0 but where a song moves it */
    uint16_t pos;                          /* where it is in its own line, which may be longer than the drums' */
    uint16_t dead;                         /* ticks to the end of a dead note */
    uint32_t ph, env;                      /* the sine under the string, and its envelope */
    int32_t amp, slide, pitch;             /* a slide's way still to go; the pitch it had last */
    uint16_t vel;
    int32_t low;                           /* its tone's filter */
} bass;

/* the panel's words */
static volatile uint8_t rh_want, rh_level = 1, rh_claps = 3, rh_mute, rh_bass = 1;
static volatile uint16_t rh_tempo = 176;
static volatile int8_t rh_balance;

static struct {
    uint8_t playing, rhythm, level;
    uint8_t landed;                        /* a fill has just ended: its first stroke after is everybody's */
    uint8_t fill, ending;                  /* 1 a fill to the end of this cycle, 2 of the next; the last stroke, then silence */
    uint16_t pos;                          /* the place being played, in the level's own line */
    uint32_t clock, due;                   /* how far into it, and how long it lasts: RH_ONE, or what the feel says */
    uint32_t rng;
    uint32_t next;                         /* the drum voice to take next */
    uint8_t turn[DR_N];                       /* which take of each stroke was heard last */
    int32_t g_rhythm, g_live;              /* the balance's two gains, 0..128, a step a tick */
    uint8_t cycles, roll;                  /* cycles so far, and a small roll of the band's own at the end of this one */
    uint8_t other, from;                   /* Variation: this cycle plays another level's line, from this place on */
    uint8_t intro;                         /* the first cycle, drums alone */
    uint32_t bar_t;                        /* the clock at the cycle's start (seq.c) */
} rh;
static volatile uint8_t rh_sync;           /* waiting for the first note */
static int32_t glue_env, glue_gain = 1024; /* the drums' compressor (glue_tick) */

/* a level's gain, Q7: 12 is as recorded, 0 silent, about a decibel and a half a step */
static const uint8_t LV[16] = {0, 8, 14, 21, 29, 38, 48, 59, 71, 84, 98, 113, 128, 152, 180, 214};
static uint32_t lv_q7(uint32_t id) { return LV[ep[id] & 15]; }

static void seq_play(void);                /* seq.c: what else starts, stops and counts with the rhythm */
static void seq_stop(void);
static void seq_bar(void);
static void seq_last(void);
static void seq_pulse(void);
static void seq_at(uint32_t t);
static void comp_place(uint32_t stroke, uint32_t odd);
static int32_t deg_note(int32_t d);
static uint32_t low_speed(const drum_sound_t *s);
static volatile uint32_t rh_nclap, rh_npulse;   /* counted for the screen: claps and pulses so far */

#ifdef JALSA_TEST
static void (*rh_log)(uint32_t kind, uint32_t vel);   /* a test's ear: every stroke as it is struck */
#endif

static void st_struck(uint32_t kind);        /* steps.c: counted, for the lights */
static uint32_t rh_rand(void) { return (rh.rng = rh.rng * 1664525u + 1013904223u) >> 16; }

/* one drum struck: which, how hard (of 256), how many ticks late, and where it sits: -64 left .. 64 right */
/* ---- the band's notes, told to other machines: a drum as it is struck, the rest by looking at what sounds, once a block,
 * so that nothing the band does can leave a note hanging. Bass 2, accompaniment 3, drone 4, song 5, loops 6 and 7, and the
 * drums on 10 with the notes a General MIDI kit has them on. */
#define MO_N 64u
static uint32_t ck_in_block;               /* (sync.c) */
static volatile uint8_t mo_on;
static volatile struct { uint32_t msg; uint8_t tick; } mo[MO_N];
static volatile uint32_t mo_w, mo_r;
static void mo_put(uint32_t status, uint32_t a, uint32_t b, uint32_t tick)
{
    if (mo_w - mo_r >= MO_N)
        return;
    mo[mo_w % MO_N].msg = status | (a & 127u) << 8 | (b & 127u) << 16;
    mo[mo_w % MO_N].tick = (uint8_t)tick;
    mo_w++;
}
static void mo_drum(uint32_t kind, uint32_t gain, uint32_t wait)
{
    static const uint8_t GM[DR_N] = {36, 38, 37, 39, 35, 41, 54};       /* dum tak ka claps, the low drum and its answer, riq */
    const uint32_t vel = gain >> 1;
    if (mo_on)
        mo_put(0x99u, GM[kind < DR_N ? kind : 0u], vel < 1u ? 1u : vel > 127u ? 127u : vel, ck_in_block + wait);
}

static void strike_as(const drum_sound_t *s, uint32_t kind, uint32_t gain, uint32_t wait, int32_t pan)
{
    drum_t *d = &drums[rh.next];
    const uint32_t seed = rh_rand(), many = KIT_FIRST[s->take][1];
    uint32_t i, take = rh.turn[kind] + 1u;
    if (kind == DR_DUM || kind == DR_LOW || kind == DR_MID)            /* one skin: a new stroke stops the last one ringing */
        for (i = 0; i < NDRUM; i++)
            if (drums[i].on && drums[i].kind == kind)
                drums[i].choke = 1;
    rh.next = rh.next + 1u < NDRUM ? rh.next + 1u : 0u;
    take = take < many ? take : 0u;                     /* the takes in turn: never the same one twice running */
    rh.turn[kind] = (uint8_t)take;
    d->on = 1;
    d->kind = (uint8_t)kind;
    d->level = s->level;
    d->choke = 0;
    d->wait = (uint16_t)wait;
    d->t = &KIT_TAKE[KIT_FIRST[s->take][0] + take];
    d->pos = 0;
    d->step = ((d->t->rate >> 4) * (kind == DR_LOW || kind == DR_MID ? low_speed(s) : s->speed)) >> 8;
    gain = (gain * (244u + (seed & 15u))) >> 8;         /* no two strokes quite alike: within half a decibel */
    if (ep[EP_HUMAN]) {                                 /* and as human as the page says: up to 21 ms late, 4 dB softer, a */
        const uint32_t h = (uint32_t)ep[EP_HUMAN], b = rh_rand();         /* little higher or lower on the skin */
        const int low_one = kind == DR_LOW || kind == DR_MID;             /* (the low drums hold the time, and the tune) */
        d->wait = (uint16_t)(d->wait + ((((b & 31u) + (b >> 5 & 31u)) * h) >> (low_one ? 6 : 4)));
        gain -= (gain * (seed >> 9 & 7u) * h) >> (low_one ? 9 : 8);
        if (!low_one)
            d->step += (uint32_t)(((int32_t)(d->step >> 10) * ((int32_t)(b >> 10 & 31u) - 16) * (int32_t)h) >> 4);
    }
    d->gain = (uint16_t)(gain > 256u ? 256u : gain);
    d->side[0] = (uint8_t)(pan > 0 ? 128 - 2 * pan : 128);
    d->side[1] = (uint8_t)(pan < 0 ? 128 + 2 * pan : 128);
#ifdef JALSA_TEST
    if (rh_log && !wait)
        rh_log(kind, gain);
#endif
}

/* The strokes as the band makes them. A tak is a row of frame drums on both sides, never together; the big low drum sits in
 * the middle, the one that answers a little to the right. */
static void strike(uint32_t kind, uint32_t gain, uint32_t wait)
{
    const uint32_t kit = RHYTHMS[rh.rhythm].kit;
    uint32_t late;
    st_struck(kind);
    mo_drum(kind, gain, wait);
    switch (kind) {
    case DR_TAK:
        late = 9u + (rh_rand() & 15u);                    /* 3 to 9 ms */
        if (kit == 1u) {
            strike_as(&KIT[1][1], DR_TAK, gain, wait, -56);
            strike_as(&KIT[1][1], DR_TAK, (gain * 220u) >> 8, wait + late, 58);
        } else {
            strike_as(&KIT[kit][1], DR_TAK, gain, wait, -30);
            strike_as(&TARS, DR_TAK, (gain * (kit ? 90u : 200u)) >> 8, wait + late, 58);
        }
        break;
    case DR_KA:
        strike_as(&KIT[kit][2], DR_KA, gain, wait, rh.turn[DR_KA] & 1u ? 40 : -34);
        break;
    case DR_CLAP:                                         /* one pair of hands, or two rows across the carpet */
        if (kit == 3u) {                                  /* the ardah's men carry frame drums: theirs answer in place of claps */
            strike_as(&DUFF, DR_CLAP, gain, wait, rh_claps == 1u ? 12 : -54);
            if (rh_claps >= 3u)
                strike_as(&DUFF, DR_CLAP, (gain * 220u) >> 8, wait + 16u + (rh_rand() & 15u), 56);
            break;
        }
        if (rh_claps == 1u) {
            strike_as(&ONE_CLAP, DR_CLAP, gain, wait, 12);
        } else {
            strike_as(&CLAPS, DR_CLAP, gain, wait, -54);
            if (rh_claps >= 3u)
                strike_as(&CLAPS, DR_CLAP, (gain * 230u) >> 8, wait + 14u + (rh_rand() & 15u), 56);
        }
        break;
    case DR_LOW: strike_as(&LOWS[kit][0], DR_LOW, gain, wait, 0); break;
    case DR_MID: strike_as(&LOWS[kit][1], DR_MID, gain, wait, rh.turn[DR_MID] & 1u ? 46 : 30); break;
    case DR_RIQ: strike_as(&RIQ, DR_RIQ, gain, wait, rh.turn[DR_RIQ] & 1u ? 44 : 30); break;
    default: strike_as(&KIT[kit][0], DR_DUM, gain, wait, -30); break;
    }
}

/* one tick of one drum, added into both sides, at lv (Q7) */
static void drum_tick(drum_t *d, int32_t (*mix)[JT_CTRL], uint32_t lv)
{
    const uint8_t *p = KIT_PCM + d->t->at;
    const uint32_t n = d->t->n;
    int32_t g, gl, gr;
    uint32_t i;
    if (d->wait) {
        d->wait--;
        return;
    }
    if (d->choke) {
        d->gain = (uint16_t)(d->gain - ((d->gain + 7u) >> 3));
        if (!d->gain)
            d->on = 0;
    }
    g = (int32_t)(((uint32_t)d->gain * d->level * lv) >> 12);           /* Q10 */
    gl = (g * d->side[0]) >> 7;
    gr = (g * d->side[1]) >> 7;
    for (i = 0; i < JT_CTRL; i++) {
        const uint32_t at = d->pos >> 16;
        int32_t a, b;
        if (at >= n) {
            d->on = 0;
            return;
        }
        a = KIT_LIN[p[at]];
        b = KIT_LIN[p[at + 1u]];
        a += ((b - a) * (int32_t)((d->pos >> 2) & 0x3FFFu)) >> 14;
        mix[0][i] += ((a * gl) >> 10) * 128;
        mix[1][i] += ((a * gr) >> 10) * 128;
        d->pos += d->step;
    }
}

/* ---- the bass. Every rhythm has its own line (assets/rhythms/: light, main, full), in degrees of the maqam, so it is
 * in the key by its making: the tonic is the panel's, the notes are the maqam's, quarter tones and flipped notes
 * included. A plucked string (string.c) over a sine at the same pitch: the string is what a small speaker can give. */
static int32_t bass_degree(int32_t d)      /* the maqam's degree d as a note: 0 the tonic, 7 its octave */
{
    const maqam_t *m = &MAQAMAT[tun_now.maqam < JE_NMAQAM ? tun_now.maqam : 0u];
    int32_t n = (tun_now.tonic > 7u ? 24 : 36) + (int32_t)tun_now.tonic + 12 * ep[EP_BASS_OCT];
    while (d < 0)
        d += 7, n -= 12;
    while (d > 6)
        d -= 7, n += 12;
    n += m->semis[d];
    while (n < 29)                         /* (under a bass's lowest string) */
        n += 12;
    while (n > 64)
        n -= 12;
    return n;
}

/* A line's 5 and 4 are where the bass leans on another note, so it must agree with the tonic: the fifth where the maqam
 * has a true one, else the fourth, else the tonic itself. A maqam on E half flat has neither as the keys write them. */
static int32_t leans(int32_t r, int32_t d)      /* degree d of a line that stands on the degree r */
{
    int32_t o = 0, k, c0, c;
    static const uint8_t TRY[2][2] = {{4, 3}, {3, 4}};
    while (d < 0)
        d += 7, o -= 7;
    while (d > 6)
        d -= 7, o += 7;
    if (d != 3 && d != 4)
        return r + o + d;
    c0 = tun_cents(&tun_now, deg_note(r));
    for (k = 0; k < 2; k++) {
        const int32_t t = TRY[d == 3][k];
        c = tun_cents(&tun_now, deg_note(r + t)) - c0 - (t == 4 ? 700 : 500);
        if (c > -20 && c < 20)
            return r + o + t;
    }
    return r + o;
}
static int32_t bass_leans(int32_t d) { return leans(bass.root, d); }

/* The two low drums ring long enough to have a note, so they are tuned to the maqam: each to the tonic, or to the note the
 * bass leans on, whichever is nearer to how it was recorded. A song that moves the bass leaves them where they are. */
static uint32_t low_speed(const drum_sound_t *s)
{
    uint32_t k, best = 4096u, off = ~0u, own = ((s->take == KIT_LOW ? LOW_INC : s->take == KIT_ZIR ? ZIR_INC : MID_INC) * (uint32_t)s->speed) >> 12;       /* as recorded: 2^24 a turn */
    if (s->take == KIT_ZIR && s->speed != 4096u) {      /* the smaller zir stands above the big one, where it is tuned to: a fourth */
        const uint32_t big = (ZIR_INC * low_speed(&LOWS[3][0])) >> 12;      /* or a fifth, whichever the maqam has nearest to the third measured */
        for (k = 0; k < 2u; k++) {
            uint32_t inc = tun_inc((uint32_t)tun_pitch(&tun_now, deg_note(k ? leans(0, 4) : leans(0, 3)))) >> 8, far;
            while (inc > big * 2u)
                inc >>= 1;
            while (inc < big + (big >> 3))
                inc <<= 1;
            far = inc > own ? inc - own : own - inc;
            if (far < off)
                off = far, best = inc;
        }
        if (best * 5u > big * 9u)                       /* neither is true in this maqam: as far apart as on the recording */
            best = big + (big >> 2);
        return (best << 12) / ZIR_INC;
    }
    for (k = 0; k < 2u; k++) {
        int32_t note = deg_note(k ? leans(0, 4) : 0);
        uint32_t inc = tun_inc((uint32_t)tun_pitch(&tun_now, note)) >> 8, far;
        while (inc * 5u > own * 7u)
            inc >>= 1;
        while (inc * 7u < own * 5u)
            inc <<= 1;
        far = inc > own ? ((inc - own) << 8) / own : ((own - inc) << 8) / inc;
        if (far < off)
            off = far, best = (inc << 12) / own;
    }
    return (best * s->speed) >> 12;
}

/* The basses. Strings, with a sine under them; and two synthesizers: one
 * sine turning another's phase, as on the cassettes, and two saws through a filter that closes. */
#define BASS_FM 255u
#define BASS_SAW 254u
typedef struct {
    uint8_t string;                        /* STR_*, or one of the two above */
    uint8_t body, sine;                    /* how much of the string or the saws, and of the sine under it */
    uint8_t highs;                         /* what of the sound over 600 Hz it keeps, of 128 */
    uint16_t open;                         /* the finger's lowpass, Q10 */
} bass_sound_t;
static const bass_sound_t BASSES[NBASS] = {
    {BASS_FM, 0, 60, 128, 0},               {STR_BASS_CLEAR, 108, 26, 12, 188}, {STR_BASS_CLEAR, 92, 22, 128, 860},
    {STR_BASS_FRETLESS, 104, 26, 90, 330},  {BASS_SAW, 110, 18, 128, 0},         {STR_BASS_SLAP, 116, 30, 128, 1000},
    {STR_OUD, 38, 12, 128, 1000},
};

static void bass_play(int32_t d, uint32_t vel, int slide, int dead)
{
    const int32_t note = bass_degree(d);
    const int32_t pitch = (int32_t)tun_pitch(&tun_now, note), was = bass.on ? bass.pitch : 0;
    const uint32_t sound = (uint32_t)ep[EP_BASS_SOUND] < NBASS ? (uint32_t)ep[EP_BASS_SOUND] : 0u, str = BASSES[sound].string;
    bass.next.wait = 0;
    if (str >= BASS_SAW)
        ;
    else if (bass.on && bass.sound == sound)
        string_next(STR_OF_BASS, &STRINGS[str], note, (uint32_t)pitch, vel > 127u ? 127u : vel);
    else
        string_start(STR_OF_BASS, &STRINGS[str], note, (uint32_t)pitch, vel > 127u ? 127u : vel);
    bass.sound = (uint8_t)sound;
    bass.slide = 0;
    if (slide) {                           /* from the last note when it is near, else from a tone below */
        bass.slide = was - pitch;
        if (!was || bass.slide > 27400 || bass.slide < -27400 || !bass.slide)
            bass.slide = -10923;
    } else if (sound == BASS_FRETLESS && !dead) {       /* no frets: every note is reached, from near or from a little under */
        bass.slide = was - pitch;
        if (!was || bass.slide > 27400 || bass.slide < -27400 || !bass.slide)
            bass.slide = -4000;
    }
    bass.age = 0;
    bass.note = (int16_t)note;
    bass.pitch = pitch;
    bass.vel = (uint16_t)vel;
    bass.on = bass.gate = 1;
    bass.born += !dead;
    bass.dead = (uint16_t)(dead ? 110u : 0u);           /* 40 ms */
    if (!dead)
        bass.env = ENV_ONE;
    bass.snap = dead ? 0u : ENV_ONE;
#ifdef JALSA_TEST
    if (rh_log && !dead)
        rh_log(100u + (uint32_t)note, vel);
#endif
}

/* the same note by a human hand: a little late, never quite as loud twice, now and then slid into */
static void bass_hand(int32_t d, uint32_t vel, int slide, int dead)
{
    const uint32_t h = (uint32_t)ep[EP_BASS_HUMAN];
    uint32_t a, wait;
    if (!h) {
        bass_play(d, vel, slide, dead);
        return;
    }
    a = rh_rand();
    wait = (((a & 31u) + (a >> 5 & 31u)) * h) >> 5;     /* up to 10 ms: it keeps nearer the low drums than the hands do */
    vel -= (vel * (a >> 10 & 7u) * h) >> 8;
    if (h > 5u && (rh_rand() & 127u) < h)
        slide = !dead;
    if (!wait) {
        bass_play(d, vel, slide, dead);
        return;
    }
    bass.next.d = (int8_t)d, bass.next.vel = (uint8_t)vel, bass.next.slide = slide != 0, bass.next.dead = dead != 0;
    bass.next.wait = (uint8_t)wait;
}

/* what its line has at this place. Muted or off, it is counted all the same, so that it comes back where the band is */
static volatile uint8_t bass_nhit;         /* counted, for the lights */
static void bass_place(uint32_t in_cycle, int heard)
{
    const bass_line_t *b = &BASS_LINES[rh.rhythm];
    int32_t want = ep[EP_BASS_LINE] > 2 ? (int32_t)rh.level : ep[EP_BASS_LINE];       /* with the band, or its page's own */
    const uint32_t cycle = RHYTHMS[rh.rhythm].cycle;
    uint32_t c;
    want = want < 0 ? 0 : want > 2 ? 2 : want;
    if (in_cycle && bass.pos % cycle != in_cycle)       /* (the player's steps played until here, and did not count) */
        bass.pos = (uint16_t)(bass.pos - bass.pos % cycle + in_cycle);
    if (!in_cycle) {                       /* (a new cycle: the line may have changed, and its length) */
        bass.pos = (uint16_t)(bass.pos + cycle - 1u);
        bass.pos = (uint16_t)(bass.pos - bass.pos % cycle);
    }
    if (bass.pos >= b->len[want])
        bass.pos = 0;
    c = BASS_STEPS[b->at[want] + bass.pos++];
    if (c != 1u && bass.next.wait)                      /* a hand still on its way has to be there by now */
        bass_play(bass.next.d, bass.next.vel, bass.next.slide, bass.next.dead);
    if (c == 0u || !heard) {
        bass.gate = bass.next.wait = 0;
        if (heard && in_cycle && (rh_rand() & 127u) < (uint32_t)ep[EP_BASS_HUMAN])       /* a finger that only touches the string */
            bass_play(bass.root, 40u, 0, 1);
    } else if (c == 2u)
        bass_hand(bass.root, 46u, 0, 1);
    else if (c >= 16u)
        bass_hand(bass_leans((int32_t)(c & 63u) - 23), c & 128u ? 122u : 98u, (int)(c & 64u), 0), bass_nhit++;
}

static void bass_tick(int32_t *mix)
{
    const bass_sound_t *q = &BASSES[bass.sound];
    /* the tone knob tips the sound about 600 Hz: the lows' gain and the highs', Q7. Each end is far from the middle */
    static const uint16_t LOWS_G[17] = {150, 148, 146, 143, 140, 137, 134, 131, 128, 121, 113, 105, 97, 89, 81, 73, 66},
                          HIGHS_G[17] = {6, 9, 13, 19, 28, 41, 60, 88, 128, 150, 174, 200, 226, 254, 282, 312, 344};
    int32_t s[JT_CTRL], target, step, snap, cut = 0, pitch = (int32_t)tun_pitch(&tun_now, bass.note) + bass.slide;
    const int32_t knob = ep[EP_BASS_TONE], gl = LOWS_G[knob + 8], gh = (HIGHS_G[knob + 8] * (knob > 0 && q->highs < 64 ? q->highs + knob * 6 : q->highs)) >> 7;
    const int32_t tone = knob < 0 ? (q->open * (256 + 25 * knob)) >> 8 : q->open;             /* (and the finger goes softer) */
    uint32_t i, inc;
    bass.age += bass.age < 65535u;
    if (bass.sound == BASS_FRETLESS && bass.age > 700u) {       /* a held note sways: 5 times a second, up to 13 cents each way */
        const int32_t deep = bass.age < 1724u ? bass.age - 700 : 1024;
        pitch += (((sine_q15((uint32_t)bass.age * 7790000u) * deep) >> 10) * 700) >> 15;
    }
    inc = tun_inc((uint32_t)pitch);
    if (bass.dead && !--bass.dead)
        bass.gate = 0;
    bass.slide -= bass.slide > 63 || bass.slide < -63 ? bass.slide >> 6 : bass.slide;      /* two thirds of the way in 23 ms */
    for (i = 0; i < JT_CTRL; i++)
        s[i] = 0;
    if (q->string >= BASS_SAW) {
        if (!bass.gate && bass.env < ENV_ONE >> 10)
            bass.on = 0;
    } else if (!string_tick(STR_OF_BASS, &STRINGS[q->string], (uint32_t)pitch, bass.gate, 1500u, s) && !bass.gate)
        bass.on = 0;
    bass.env = mulu16(bass.env, JT_DECAY[bass.gate ? 98 : 56]);
    bass.snap = mulu16(bass.snap, JT_DECAY[74]);
    snap = 6400 + (int32_t)(((bass.snap >> 16) * bass.vel >> 8) * 3u);
    snap = (snap * (knob < 0 ? 16 + knob : 16)) >> 4;       /* 1.2 radians, and up to 5.8 as it is struck */
    if (q->string == BASS_SAW)                              /* the filter: 360 Hz, and up to 2,000 as it is struck; the knob moves it all */
        cut = ((52 + ((int32_t)((bass.snap >> 16) * bass.vel >> 7) * 5 >> 8)) * (knob < 0 ? 16 + knob : 16 + 3 * knob)) >> 4;
    cut = cut < 480 ? cut : 480;
    target = (int32_t)((bass.env >> 15) * bass.vel) >> 7;
    step = (target - bass.amp) / (int32_t)JT_CTRL;
    for (i = 0; i < JT_CTRL; i++) {
        int32_t u, x = s[i] >> 8;
        if (q->string == BASS_SAW) {
            bass.saw[0] += inc + (inc >> 9), bass.saw[1] += inc - (inc >> 9);         /* 3 cents either way */
            x = ((int32_t)bass.saw[0] >> 18) + ((int32_t)bass.saw[1] >> 18);
            bass.low += ((x - bass.low + ((bass.low - bass.lp) * 5 >> 2)) * cut) >> 10;
            bass.lp += ((bass.low - bass.lp) * cut) >> 10;
            u = clamp16(bass.lp);
            u = (u * bass.amp) >> 15;
        } else {
            bass.low += ((x - bass.low) * tone) >> 10;  /* a finger's flesh, or its nail */
            u = clamp16(bass.low * 2);
        }
        u = (u * (49152 - ((u * u) >> 16))) >> 15;      /* an amplifier's soft edge: overtones a small speaker keeps */
        bass.amp += step;
        bass.ph += inc;
        if (q->string == BASS_FM)                       /* one sine turns the other's phase, most as the note begins */
            x = ((sine_q15(bass.ph + ((uint32_t)(sine_q15(bass.ph) * snap) << 2)) * bass.amp) >> 15) * q->sine;
        else
            x = u * q->body + ((sine_q15(bass.ph) * bass.amp) >> 15) * q->sine;
        bass.tilt += ((x - bass.tilt) >> 10) * 84;
        mix[i] += (bass.tilt >> 7) * gl + ((x - bass.tilt) >> 7) * gh;
    }
    if (!bass.on)
        bass.amp = 0;
}

#include "steps.c"
#include "sync.c"

static uint32_t rh_len(void) { return RHYTHMS[rh.rhythm].len[rh.level]; }

static void rh_stop(void)
{
    if (rh.playing)
        ck_send(0xFCu);
    rh.playing = 0;
    rh.landed = rh.fill = rh.ending = rh.intro = 0;
    seq_stop();
    st_reset();
    bass.gate = bass.next.wait = 0;
}

/* how long a pulse's place lasts: the measured feel, less or more of it; an even rhythm can be made to swing */
static uint32_t rh_lasts(const rhythm_t *r, uint32_t pulse)
{
    int32_t dev = (int32_t)r->dur[pulse] - 128;
    dev = (dev * ep[EP_FEEL]) / 8;
    if (r->steps == 3u || (r->dur[0] == 128u && r->dur[1] == 128u && r->dur[2] == 128u && !(r->steps & 1u))) {     /* (above 8 it swings, below 8 */
        const int32_t sw = (ep[EP_FEEL] - 8) * (ep[EP_FEEL] > 8 ? 6 : 3);                       /* its offbeats hurry) */
        if (r->steps == 3u)                          /* in three: the middle one leans back, or hurries */
            dev += pulse == 0u ? sw >> 1 : pulse == 1u ? -(sw >> 1) : 0;
        else if (r->steps == 6u)                          /* the eighths, which these rhythms strike; in six, the first of three */
            dev += pulse < 2u ? sw : pulse > 3u ? -sw : 0;
        else
            dev += pulse & 2u ? -sw : sw;
    }
    return (uint32_t)(128 + dev) << 17;
}

/* what is due at this place of the line */
static void rh_place(void)
{
    const rhythm_t *r = &RHYTHMS[rh.rhythm];
    const uint32_t mute = rh_mute, claps = rh_claps, vary = (uint32_t)ep[EP_VARY], mine = own_use[rh.rhythm];
    uint32_t c, in_cycle = rh.pos, pulse, roll, landed;
    while (in_cycle >= r->cycle)
        in_cycle -= r->cycle;
    for (pulse = in_cycle; pulse >= r->steps;)
        pulse -= r->steps;
    landed = rh.landed, rh.landed = 0;                  /* (once, on this one stroke) */
    rh.due = rh_lasts(r, pulse);
    if (!pulse) {
        rh_npulse++;
        seq_pulse();
    }
    if (rh.ending && !in_cycle) {                                 /* the last word: everybody on the first place, and silence */
        if (!(mute & RH_DUM))
            strike(DR_DUM, 256u, 0), strike(DR_LOW, 256u, 0), strike(DR_MID, 150u, 20u);
        if (claps && !(mute & RH_CLAP))
            strike(DR_CLAP, 200u, 0), rh_nclap++;
        seq_last();
        rh_stop();
        if (rh_bass && !(mute & RH_BASS))
            bass.root = 0, bass_play(0, 124u, 1, 0), bass.dead = 2600u;       /* the tonic, slid into, for a second */
        return;
    }
    if (!in_cycle)
        seq_bar();                                      /* (after the ending: what it asks for is for this cycle's end) */
    if (!in_cycle) {                                    /* Variation: every fourth cycle ends in a small roll of the band's own; */
        const uint32_t x = rh_rand();
        rh.roll = (++rh.cycles & 3u) == 3u && (x & 15u) < vary + (vary != 0u);
        rh.other = rh.level;                            /* others borrow the end, or all, of the tape's own lighter or fuller */
        if (vary && !rh.intro && rh.cycles && (x >> 4 & 31u) < vary + (vary >> 1)) {      /* line: 4 in 10 at the middle, 7 at the end */
            rh.other = rh.level == 1u ? (x >> 9 & 3u && vary < 14u ? 2u : x >> 9 & 1u ? 2u : 0u) : 1u;
            rh.from = (uint8_t)(vary > 11u && x >> 11 & 1u ? 0u : r->cycle >> 1);
        }
    }
    c = RHY_STEPS[r->at[in_cycle >= rh.from && rh.other < 3u ? rh.other : rh.level] + rh.pos];
    roll = rh.fill == 1u ? (uint32_t)r->cycle >> (2u - (uint32_t)ep[EP_FILL_LEN]) : rh.roll ? (uint32_t)r->cycle >> 2 : 0u;
    if (roll && in_cycle >= (uint32_t)r->cycle - roll && !(mute & RH_TAK)) {
        uint32_t left = r->cycle - in_cycle;            /* the fill: the end of the cycle rolls, louder and louder */
        if (!(in_cycle & 1u) || left <= r->steps)
            strike(left <= 2u || (rh.fill == 1u && !pulse) ? DR_TAK : DR_KA, (left <= 2u ? 250u : 250u - 6u * (left < 16u ? left : 16u)) - (rh.fill == 1u ? 0u : 70u), 0);
        if (c != 1u)
            c = 0;
    } else {
        roll = 0;
    }
    if (mine) {                                         /* the player's own pattern in the place of all that */
        c = st_place(in_cycle, roll);
        if (!c && !roll && !(mute & RH_TAK) && vary && (rh_rand() & 63u) < vary)
            strike(DR_KA, 60u + 6u * vary, 0);
        if (rh.intro)
            return;
        if (own_bass[rh.rhythm] && ep[EP_BASS_LINE] > 2)            /* light, main, full: the written line, and the steps wait */
            st_bass(in_cycle, rh_bass && !(mute & RH_BASS));
        else
            bass_place(in_cycle, rh_bass && !(mute & RH_BASS));
        comp_place(c, pulse & 1u);
        return;
    }
    if (vary && (c == 4u || c == 5u)) {                 /* Variation: a soft stroke left out, or leant on */
        const uint32_t x = rh_rand() & (r->steps == 3u ? 31u : 63u);      /* (three to a pulse: it has few of them) */
        c = x < vary ? 0u : x < 2u * vary ? 2u : c;
    } else if (!c && !roll && vary && !rh.fill && !(mute & RH_TAK) && (rh_rand() & 31u) < (rh.level ? vary : (vary * 3u) >> 2)) {
        strike(rh_rand() & 3u ? DR_KA : DR_TAK, 76u + 7u * vary, 0);      /* and fingers that wander into empty places */
    }
    if (landed) {                       /* home from a fill: the clappers and the other drum come down with the dum */
        if (!(mute & RH_DUM))
            strike(DR_MID, 200u, 0);
        if (claps && !(mute & RH_CLAP) && !RHY_CLAP[rh.rhythm][0])
            strike(DR_CLAP, 200u, 0), rh_nclap++;
    }
    if ((c == 1u || c == 3u) && !(mute & RH_DUM))
        strike(DR_DUM, c == 1u ? (240u * RHY_ACC[rh.rhythm][in_cycle]) >> 8 : 150u, 0);        /* (the place's own accent) */
    if ((c == 2u || c == 4u) && !(mute & RH_TAK))
        strike(DR_TAK, c == 2u ? (220u * RHY_ACC[rh.rhythm][in_cycle]) >> 8 : 128u, 0);
    if (c == 5u && !(mute & RH_TAK))
        strike(DR_KA, 116u, 0);
    {   /* the other hands: the low drums, and the riq */
        const uint32_t lo = RHY_LOW[rh.rhythm][in_cycle], q = RHY_RIQ[rh.rhythm][in_cycle];
        const uint32_t z = vary && r->kit == 3u ? rh_rand() & 31u : 32u;       /* Variation: the zirs talk. The smaller one rests, or */
        if (z < vary && !(mute & RH_DUM) && !roll && (lo > 1u && lo < 4u ? 1 : !lo)) {                  /* picks up where it was silent */
            if (!lo)
                strike(DR_MID, 100u + 6u * vary, 0);
        } else if (lo && !(mute & RH_DUM)) {
            if (lo == 1u || lo == 4u)
                strike(DR_LOW, rh.level ? 240u : 200u, 0);
            if (lo == 1u)
                ;
            else if (lo == 4u)
                strike(DR_MID, 170u, 0);
            else if (lo == 2u || rh.level)              /* (light: the answer's strong stroke only) */
                strike(DR_MID, lo == 2u ? 220u : 140u, 0);
        }
        if (q && rh.level && !(mute & RH_TAK) && !(roll && rh.fill == 1u)) {        /* (it waits for the fill to end) */
            const uint32_t x = vary ? rh_rand() & 63u : 64u;           /* Variation: the riq breathes, or leans, too */
            if (x >= vary)
                strike(DR_RIQ, (q == 2u || x < 2u * vary ? 210u : 120u) + 20u * rh.level, 0);
        }
    }
    if (rh.intro)                                       /* the intro: the drums are alone until the cycle is over */
        return;
    if (claps && !(mute & RH_CLAP)) {                   /* the claps have their own line: one pair of hands on its strong
                                                         * places, then a row on all of them, then two rows */
        const uint32_t q = RHY_CLAP[rh.rhythm][in_cycle], next = RHY_CLAP[rh.rhythm][in_cycle + 1u < r->cycle ? in_cycle + 1u : 0u];
        if (q == 2u || (q && claps >= 2u)) {
            strike(DR_CLAP, claps == 1u ? 130u : q == 2u || rh.roll ? 200u : 140u, 0);
            rh_nclap++;
        } else if (claps == 4u && next == 2u) {
            strike(DR_CLAP, 84u, 0);                    /* doubles: a light clap just before */
        }
    }
    bass_place(in_cycle, rh_bass && !(mute & RH_BASS));
    comp_place(c, pulse & 1u);
}

/* a fill asked for: to the end of this cycle, or, when a good part of its time is gone, of the next. (It would be lost there: a hand that asks for it
 * just ahead of the one is early for the next, not late for this.) */
static void rh_fill(void)
{
    const uint32_t c = RHYTHMS[rh.rhythm].cycle, roll = c >> (2u - (uint32_t)ep[EP_FILL_LEN]);
    uint32_t in = rh.pos;
    while (in >= c)
        in -= c;
    if (rh.playing && !rh.ending)
        rh.fill = in + ((3u * roll) >> 2) > c - 1u || rh.fill == 2u ? 2u : 1u;
}

/* from `clocks` 24ths of a beat into the cycle: 0, but where another machine says to go on from the middle. Between two
 * places it goes on inside the one that has begun: that stroke is past, and the next one comes when it is due */
static void rh_play_from(uint32_t intro, uint32_t clocks)
{
    const rhythm_t *r = &RHYTHMS[rh_want];
    const uint32_t each = CK_BEAT / r->beat;              /* clocks a place */
    uint32_t place = 0, in = 0, gone, pulse = 0;
    rh.rhythm = rh_want;
    rh.level = rh_level;
    rh.landed = rh.fill = rh.ending = rh.intro = 0;
    bass.root = 0;
    rh_sync = 0;
    if (!rh_len())
        return;                                         /* this tape has no rhythm yet */
    while (clocks >= each * r->steps)
        clocks -= each * r->steps, place += r->steps, pulse++;
    gone = clocks * (RH_ONE / each);                    /* into the pulse, in places */
    seq_play();
    if (place || gone)
        seq_at(pulse * 256u + (gone >> 16) / r->steps);
    while (in + 1u < r->steps && gone >= rh_lasts(r, in))
        gone -= rh_lasts(r, in), in++;
    rh.pos = bass.pos = (uint16_t)(place + in);
    rh.clock = gone;
    rh.due = rh_lasts(r, in);
    rh.playing = 1;
    rh.intro = (uint8_t)intro;
    rh.fill = (uint8_t)intro;
    rh.cycles = place + in || gone ? 0 : 255, rh.roll = 0, rh.other = rh.level, rh.from = 0;
    st_reset();
    ck_begin();
    if (gone < RH_ONE >> 4)                             /* on the place, or within a few milliseconds of it */
        rh_place();
    else
        bass.pos++;
}
static void rh_play_as(uint32_t intro) { rh_play_from(intro, 0); }

static void rh_play(void) { rh_play_as(0); }

/* one tick of the clock */
static void rh_clock(void)
{
    const rhythm_t *r = &RHYTHMS[rh.rhythm];
    uint32_t step;
    ck_tick();
    if (!rh.playing)
        return;
    st_tick();
    step = ck_step();                                   /* its own, or the one that keeps it with the leader (sync.c) */
    rh.clock += step;
    ck_count(step);
    if (rh.clock < rh.due)
        return;
    rh.clock -= rh.due;
    rh.pos++;
    {
        uint32_t p = rh.pos;
        while (p >= r->cycle)
            p -= r->cycle;
        if (!p) {                                       /* a cycle is over: what was waiting takes its place */
            rh.landed = rh.fill == 1u && !rh.intro;
            rh.fill = rh.fill == 2u;
            rh.intro = 0;
            if (rh.rhythm != rh_want || rh.level != rh_level) {
                if (rh.rhythm != rh_want)
                    bass.pos = 0;
                rh.rhythm = rh_want;
                rh.level = rh_level;
                rh.pos = 0;
                if (!rh_len()) {
                    rh_stop();
                    return;
                }
            }
            if (rh.pos >= rh_len())
                rh.pos = 0;
        }
    }
    rh_place();
}

static void rh_reset(void)
{
    uint32_t i;
    for (i = 0; i < NDRUM; i++)
        drums[i].on = 0;
    glue_env = 0;
    glue_gain = 1024;
    bass.on = 0;
    bass.amp = bass.tilt = bass.low = bass.lp = 0;
    bass.next.wait = 0;
    rh.playing = rh.landed = rh.fill = rh.ending = rh.intro = 0;
    rh.pos = 0;
    rh_sync = 0;
}

static void rh_glide(void)                              /* the balance: the one turned down goes, the other stays */
{
    int32_t b = rh_balance, gr = b < 0 ? 128 + 16 * b : 128, gl = b > 0 ? 128 - 16 * b : 128;
    rh.g_rhythm += rh.g_rhythm < gr ? 1 : rh.g_rhythm > gr ? -1 : 0;
    rh.g_live += rh.g_live < gl ? 1 : rh.g_live > gl ? -1 : 0;
}

/* The drums' own glue: what makes a row of hands one instrument. A compressor that rides the loudest side (attack about a
 * millisecond, release 50) and an amplifier's soft edge. Without it a stroke stood 17 to 21 dB over the whole; the reference's
 * recordings stand 13 to 15. */
#define GLUE_AT 9000                       /* where it begins to hold, of 32767 */
static void glue_tick(int32_t (*x)[JT_CTRL])
{
    int32_t pk = 0, want, step, g = glue_gain * 64;
    uint32_t i, k;
    for (k = 0; k < 2u; k++)
        for (i = 0; i < JT_CTRL; i++) {
            const int32_t v = (x[k][i] < 0 ? -x[k][i] : x[k][i]) >> 8;
            pk = v > pk ? v : pk;
        }
    glue_env += pk > glue_env ? (pk - glue_env) >> 1 : -((glue_env - pk) >> 7);
    want = 1024 * 2 * GLUE_AT / (GLUE_AT + (glue_env > GLUE_AT ? glue_env : GLUE_AT));
    step = (want - glue_gain) * 64 / (int32_t)JT_CTRL;
    for (i = 0; i < JT_CTRL; i++) {
        g += step;
        for (k = 0; k < 2u; k++) {
            int32_t u = clamp16(((x[k][i] >> 8) * (g >> 6)) >> 11);       /* and 6 dB back */
            u = (u * (49152 - ((u * u) >> 16))) >> 15;
            x[k][i] = u * 330;
        }
    }
    glue_gain = want;
}

/* one tick of the drums and the claps, both sides, and of the bass, each into its own line of the mix */
static void rhythm_tick(int32_t (*drum)[JT_CTRL], int32_t (*clap)[JT_CTRL], int32_t *low)
{
    const uint32_t ld = lv_q7(EP_LV_DRUM), lc = lv_q7(EP_LV_CLAP), lb = lv_q7(EP_LV_BASS), ll = (ld * lv_q7(EP_LV_LOW)) >> 7;
    uint32_t i;
    rh_clock();
    rh_glide();
    for (i = 0; i < NDRUM; i++)
        if (drums[i].on)
            {
            const uint32_t k = drums[i].kind;
            drum_tick(&drums[i], k == DR_CLAP ? clap : drum, k == DR_CLAP ? lc : k == DR_LOW || k == DR_MID ? ll : ld);
        }
    if (bass.next.wait && !--bass.next.wait)
        bass_play(bass.next.d, bass.next.vel, bass.next.slide, bass.next.dead);
    if (bass.on) {
        int32_t b[JT_CTRL];
        for (i = 0; i < JT_CTRL; i++)
            b[i] = 0;
        bass_tick(b);
        for (i = 0; i < JT_CTRL; i++)
            low[i] += (b[i] >> 7) * (int32_t)lb;
    }
}
