/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* The player's own pattern: one for each tape, eight parts of up to 24 places, made on the keys (app/ui/steps.c). It starts
 * as a copy of what the tape plays, so nothing is ever begun from an empty page, and the written one is never touched.
 * A step is one number, written whole by the main loop and read by the audio:
 *   bits 0..3 how loud, 0 nothing; 4..6 how often (step_due)
 *   a drum:   7..8 strokes more, inside its place; 9..11 how late, in tenths of the place
 *   the bass: 7..9 places it is held, less one; 10..14 the degree, 7 the tonic; 15 slid into. The degree is 0 to 21 as the
 *             player puts it, and sounds as it is; 22 to 27 are the tape's own fourths and fifths (ST_LEANT), which stand on
 *             whichever of the two the maqam has pure (bass_leans)
 * Part of engine.c's build, inside rhythm.c. */

#define ST_LV(s) ((s) & 15u)
#define ST_OFTEN(s) ((s) >> 4 & 7u)
#define ST_MORE(s) ((s) >> 7 & 3u)
#define ST_LATE(s) ((s) >> 9 & 7u)
#define ST_LEN(s) (((s) >> 7 & 7u) + 1u)
#define ST_SLIDE(s) ((s) >> 15 & 1u)

static const int8_t ST_LEANT[6] = {-4, -3, 3, 4, 10, 11};
static int32_t st_deg(uint32_t s, int *leant)      /* a step's degree, 0 the tonic */
{
    const uint32_t c = s >> 10 & 31u;
    *leant = c > 21u && c < 28u;
    return *leant ? ST_LEANT[c - 22u] : c > 21u ? 0 : (int32_t)c - 7;
}
static uint32_t st_deg_code(int32_t d)             /* the tape's degree as a step has it */
{
    uint32_t i;
    for (i = 0; i < 6u; i++)
        if (ST_LEANT[i] == d)
            return 22u + i;
    return (uint32_t)(d + 7) > 21u ? 7u : (uint32_t)(d + 7);
}
static int32_t st_sounds(uint32_t s)               /* the degree that is played: moved with the song's root */
{
    int leant;
    const int32_t d = st_deg(s, &leant);
    return leant ? bass_leans(d) : bass.root + d;
}

static volatile uint16_t own[JE_NRHYTHM][ST_NPART][ST_PLACES] JE_POOL;
static volatile uint8_t own_has[JE_NRHYTHM], own_use[JE_NRHYTHM];
static volatile uint8_t own_bass[JE_NRHYTHM];         /* the player has changed the bass's steps too, and not only a drum's (st_look) */
static const uint8_t ST_KIND[ST_NPART] = {DR_DUM, DR_TAK, DR_KA, DR_LOW, DR_MID, DR_RIQ, DR_CLAP, 255};
static struct {                            /* a stroke that is not at its place's start: a late one, and the rest of a roll */
    uint16_t t, every;
    uint8_t left, gain;
} st_wait[ST_NPART];
static uint8_t st_held;                    /* places the bass's note still has */
static uint32_t st_skip;                   /* a place just struck by hand, a moment early: not twice (1 + part + 8 x place) */
static volatile uint8_t st_hit[ST_NPART];  /* counted, for the lights */

static uint32_t st_of_gain(uint32_t gain) { return gain < 24u ? 1u : (gain - 8u) >> 4 > 15u ? 15u : (gain - 8u) >> 4; }
static uint32_t st_gain(uint32_t level) { return level * 16u + 16u; }

static void st_struck(uint32_t kind)
{
    uint32_t i;
    for (i = 0; i < ST_BASS; i++)
        if (ST_KIND[i] == kind)
            st_hit[i]++;
}

static void st_reset(void)
{
    uint32_t i;
    for (i = 0; i < ST_NPART; i++)
        st_wait[i].left = 0;
    st_held = 0, st_skip = 0;
}

/* what the tape plays at a level, as steps */
static uint32_t st_written(uint32_t r, uint32_t level, uint32_t part, uint32_t place)
{
    const rhythm_t *y = &RHYTHMS[r];
    const uint32_t c = place < y->len[level] ? RHY_STEPS[y->at[level] + place] : 0u, acc = RHY_ACC[r][place], lo = RHY_LOW[r][place];
    switch (part) {
    case ST_DUM: return c == 1u ? st_of_gain((240u * acc) >> 8) : c == 3u ? st_of_gain(150u) : 0u;
    case ST_TAK: return c == 2u ? st_of_gain((220u * acc) >> 8) : c == 4u ? st_of_gain(128u) : 0u;
    case ST_KA: return c == 5u ? st_of_gain(116u) : 0u;
    case ST_LOW: return lo == 1u || lo == 4u ? st_of_gain(level ? 240u : 200u) : 0u;
    case ST_MID: return lo == 2u ? st_of_gain(220u) : lo == 4u ? st_of_gain(170u) : lo == 3u && level ? st_of_gain(140u) : 0u;
    case ST_RIQ: return RHY_RIQ[r][place] && level ? st_of_gain((RHY_RIQ[r][place] == 2u ? 210u : 120u) + 20u * level) : 0u;
    case ST_CLAP: return RHY_CLAP[r][place] ? st_of_gain(RHY_CLAP[r][place] == 2u ? 200u : 140u) : 0u;
    default: {                             /* the bass: the first cycle of its line, with its notes' lengths */
        const uint8_t *b = BASS_STEPS + BASS_LINES[r].at[level];
        uint32_t n = 1;
        if (b[place] == 2u)
            return 3u | 7u << 10;
        if (b[place] < 16u)
            return 0u;
        while (n < 8u && place + n < y->cycle && b[place + n] == 1u)
            n++;
        return (b[place] & 128u ? 15u : 12u) | (n - 1u) << 7 | st_deg_code((int32_t)(b[place] & 63u) - 23) << 10 | (b[place] & 64u ? 1u << 15 : 0u);
    }
    }
}

static int st_due(uint32_t s)              /* how often: always, 3 of 4, half, 1 of 4 by chance; 1st or 2nd of 2, 1st or 4th of 4 */
{
    static const uint8_t OF[4] = {16, 12, 8, 4};
    const uint32_t o = ST_OFTEN(s), c = rh.cycles;
    if (o < 4u)
        return !o || (rh_rand() & 15u) < OF[o];
    return o == 4u ? !(c & 1u) : o == 5u ? (int)(c & 1u) : o == 6u ? !(c & 3u) : (c & 3u) == 3u;
}

static uint32_t st_place_ticks(void) { return rh.due / (((uint32_t)rh_tempo * RHYTHMS[rh.rhythm].beat * 103885u) >> 10); }

static void st_strike(uint32_t part, uint32_t s, uint32_t gain)
{
    const uint32_t more = ST_MORE(s), late = ST_LATE(s);
    st_wait[part].left = 0;
    if (more || late) {
        const uint32_t whole = st_place_ticks(), at = (whole * late * 205u) >> 11;          /* tenths */
        st_wait[part].every = (uint16_t)((whole - at) / (more + 1u) + 1u);
        st_wait[part].t = (uint16_t)(late ? at + 1u : st_wait[part].every);
        st_wait[part].left = (uint8_t)(late ? more + 1u : more);
        st_wait[part].gain = (uint8_t)(gain > 255u ? 255u : gain);
    }
    if (!late)
        strike(ST_KIND[part], gain, 0);
}

static void st_tick(void)                  /* the late ones, and the rolls */
{
    uint32_t i;
    for (i = 0; i < ST_BASS; i++)
        if (st_wait[i].left && !--st_wait[i].t) {
            st_wait[i].left--;
            st_wait[i].t = st_wait[i].every;
            strike(ST_KIND[i], st_wait[i].gain, 0);
        }
}

/* the player's pattern at this place; what the accompaniment hears of it: 1 a dum, 2 a tak, 0 neither */
static uint32_t st_place(uint32_t place, uint32_t rolling)
{
    static const uint8_t MUTE[ST_NPART] = {RH_DUM, RH_TAK, RH_TAK, RH_DUM, RH_DUM, RH_TAK, RH_CLAP, RH_BASS};
    const uint32_t mute = rh_mute, vary = (uint32_t)ep[EP_VARY];
    uint32_t i, stroke = 0, hand = 0;
    for (i = 0; i < ST_BASS; i++) {
        const uint32_t s = own[rh.rhythm][i][place];
        uint32_t gain = st_gain(ST_LV(s));
        if (st_skip == 1u + i + 8u * place) {            /* struck by hand a moment ago */
            st_skip = 0;
            continue;
        }
        if (!ST_LV(s) || !st_due(s) || (rolling && i != ST_DUM && i < ST_LOW))
            continue;
        if (!rh.level && (ST_LV(s) < 7u || i == ST_RIQ))        /* Light: without the riq and the softest strokes */
            continue;
        if (vary && (i == ST_TAK || i == ST_KA) && ST_LV(s) < 9u) {       /* Variation: a soft stroke left out, or leant on */
            const uint32_t x = rh_rand() & 63u;
            if (x < vary)
                continue;
            if (x < 2u * vary)
                gain += 64u;
        }
        if (mute & MUTE[i])
            continue;
        if (i == ST_CLAP) {
            if (!rh_claps || rh.intro || (rh_claps == 1u && ST_LV(s) < 10u))     /* (one pair of hands: the strong places) */
                continue;
            rh_nclap++;
        }
        if (i == ST_DUM && !stroke)
            stroke = 1;
        if (i == ST_TAK)
            stroke = 2;
        hand |= i == ST_DUM || i == ST_TAK || i == ST_KA;
        st_strike(i, s, gain > 256u ? 256u : gain);
    }
    return stroke ? stroke : hand ? 5u : 0u;
}

static void st_bass(uint32_t place, int heard)
{
    const uint32_t s = own[rh.rhythm][ST_BASS][place], lv = ST_LV(s);
    if (lv && st_due(s)) {
        const uint32_t vel = lv * 8u + 2u;
        st_held = (uint8_t)ST_LEN(s);
        if (!heard)
            bass.gate = 0;
        else if (lv < 5u)                                 /* a dead note */
            bass_hand(bass.root, vel < 46u ? 46u : vel, 0, 1), bass_nhit++;
        else
            bass_hand(st_sounds(s), vel, (int)ST_SLIDE(s), 0), bass_nhit++;
        return;
    }
    if (st_held && !--st_held)
        bass.gate = bass.next.wait = 0;
    if (!heard || !st_held)
        bass.gate = 0;
}

/* A pattern of one's own starts as a copy of all of it, the bass with it. As long as nobody touches the bass's steps it goes on
 * playing its written line, and the page's Bass line goes on choosing it. */
static void st_look(uint32_t r)
{
    uint32_t level, k, same = 0;
    for (level = 0; level < 3u; level++) {
        for (k = 0; k < RHYTHMS[r].cycle && own[r][ST_BASS][k] == (uint16_t)st_written(r, level, ST_BASS, k); k++)
            ;
        same |= k == RHYTHMS[r].cycle;
    }
    own_bass[r] = !same;
}

/* ---- the hand: a part struck on the panel, and with REC on, put where it fell */
static void st_hand(uint32_t part, uint32_t deg, uint32_t vel, uint32_t keep)      /* deg: the bass's, as a step has it */
{
    const uint32_t level = vel >> 3 ? vel >> 3 : 1u;     /* 1..15 */
    uint32_t place;
    if (part == ST_BASS) {
        bass_play(st_sounds(deg << 10), vel, 0, 0), bass.dead = 900u;
        bass_nhit++;
    } else {
        strike(ST_KIND[part], st_gain(level), 0);
    }
    if (!keep || !rh.playing)
        return;
    place = rh.pos;
    while (place >= RHYTHMS[rh.rhythm].cycle)
        place -= RHYTHMS[rh.rhythm].cycle;
    if (rh.clock > rh.due >> 1) {                        /* nearer to the next one: that is where it goes, and it has sounded */
        place = place + 1u < RHYTHMS[rh.rhythm].cycle ? place + 1u : 0u;
        if (part != ST_BASS)
            st_skip = 1u + part + 8u * place;
    }
    own[rh.rhythm][part][place] = (uint16_t)(part == ST_BASS ? (level < 5u ? 5u : level) | 1u << 7 | deg << 10 : level);
    if (part == ST_BASS)
        st_look(rh.rhythm), ep[EP_BASS_LINE] = 3;
}
