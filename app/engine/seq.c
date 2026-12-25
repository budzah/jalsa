/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* What plays by itself besides the drums and the bass: the band's own voices (a layer over the live voice, the drone,
 * the accompaniment), two loops of the player's phrases, and the composer that makes a song. All of it runs on one
 * clock inside the render, tied to the rhythm's pulse. Fixed point, by the rules at the top of fm.c.
 * Part of engine.c's build, after rhythm.c. */

enum { PT_LIVE, PT_LAYER, PT_DRONE, PT_COMP, PT_LOOP1, PT_LOOP2, PT_SONG, PT_N };
#define VC_OUD 0u
#define VC_QANUN 1u
#define VC_NEY 2u
#define VC_KAMAN 3u
#define VC_STRINGS 4u
#define VC_RABABA 5u
#define VC_JARAS 6u
#define VC_ORG 7u

static uint8_t vpart[JE_NVOICE];
static volatile uint8_t band_cap = JE_NBAND;     /* how many of the band's voices may sound (the load's guard) */

static int32_t clamp_pitch(int32_t p) { return p < 0 ? 0 : p; }
static int32_t part_pitch(int32_t note) { return (int32_t)tun_pitch(&tun_now, note); }

/* a voice's string struck. A melody sounds where the instrument does (the oud an octave under the keys); the drone and the
 * accompaniment are written where they sound */
static void voice_string(uint32_t v, const fm_patch_t *p, int32_t note, uint32_t vel, int melody)
{
    const int32_t o = melody ? p->octave : 0;
    voices[v].shift = o * 65536;
    note += 12 * o;
    string_start(v, &STRINGS[p->string - 1u], note, (uint32_t)clamp_pitch((int32_t)tun_pitch(&tun_now, note - 12 * o) + o * 65536), vel > 127u ? 127u : vel);
}

/* ------------------------------------------------------- the band's voices --- */
static uint8_t sg_role[2] = {ROLE_MELODY, ROLE_ANSWER};      /* whose the song's two voices are now (sg_phrase) */
static void sg_nobody(void) { role_song[ROLE_MELODY] = role_song[ROLE_ANSWER] = 0; }
static uint32_t band_start(uint32_t part, uint32_t patch, int32_t note, uint32_t vel, uint32_t role)
{
    uint32_t i, pick = JE_NVOICE, oldest = 0xFFFFFFFFu;
    const uint32_t end = JE_NLIVE + band_cap;
    while (note > 108)
        note -= 12;
    while (note < 29)
        note += 12;
    patch = patch < JE_NPATCH ? patch : 0u;
    for (i = JE_NLIVE; i < end; i++) {
        if (!voices[i].on) {
            pick = i;
            break;
        }
        if ((vpart[i] != PT_DRONE || !voices[i].gate) && voices[i].age < oldest)
            oldest = voices[i].age, pick = i;
    }
    if (pick >= JE_NVOICE)
        return pick;
    voice_start(&voices[pick], &PATCHES[patch], note, vel, ++note_age);
    if (PATCHES[patch].string)
        voice_string(pick, &PATCHES[patch], note, vel, part != PT_DRONE && part != PT_COMP);
    vpart[pick] = (uint8_t)part;
    voice_shape(pick, role);
#ifdef JALSA_TEST
    if (rh_log)
        rh_log(1000u * part + (uint32_t)note, vel);
#endif
    return pick;                                         /* JE_NVOICE: there was no room */
}

static uint32_t band_on(uint32_t part, uint32_t patch, int32_t note, uint32_t vel)
{
    return band_start(part, patch, note, vel, part == PT_DRONE ? NROLE : part == PT_COMP ? ROLE_BACKING : ROLE_KEYS);
}

/* A melody on a bowed or blown instrument: the voice that is singing takes the next note itself. */
static uint32_t band_join(uint32_t part, uint32_t patch, int32_t note, uint32_t vel, uint32_t who)
{
    uint32_t i;
    if (PATCHES[patch].glide)
        for (i = JE_NLIVE; i < JE_NVOICE; i++)
            if (voices[i].on && voices[i].gate && vpart[i] == part && voices[i].src == (int16_t)who && voices[i].p == &PATCHES[patch] && voices[i].ticks > 40u) {
                const int32_t from = part_pitch(voices[i].note) + voices[i].shift - part_pitch(note);
                voice_join(&voices[i], note, vel, from, ++note_age);
                voices[i].shift = 0;
                voice_slides(i, sg_role[who != 0u]);
#ifdef JALSA_TEST
                if (rh_log)
                    rh_log(1000u * part + (uint32_t)note, vel);
#endif
                return i;
            }
    i = band_start(part, patch, note, vel, sg_role[who != 0u]);
    if (i < JE_NVOICE)
        voices[i].src = (int16_t)who;
    return i;
}

static void band_off(uint32_t part, int32_t note)        /* note < 0: all of that part's */
{
    uint32_t i;
    for (i = JE_NLIVE; i < JE_NVOICE; i++)
        if (voices[i].on && voices[i].gate && vpart[i] == part && (note < 0 || voices[i].note == note))
            voice_release(&voices[i]);
}

/* ------------------------------------------------------------- the clock --- */
static struct {
    uint32_t t, frac;                      /* where we are, in 1/256ths of a pulse */
    uint8_t free;                          /* runs without the rhythm (a loop recorded with no drums) */
    uint8_t last_live;                     /* the last note played by hand, for the accompaniment to answer */
} tp;

static uint32_t cyc_pulses(void) { const rhythm_t *r = &RHYTHMS[rh.playing ? rh.rhythm : rh_want]; return (uint32_t)r->cycle / r->steps; }

/* when a place of the pattern falls, in 1/256ths of a pulse from the start: the feel is in it */
static uint32_t place_time(const rhythm_t *r, uint32_t place)
{
    const uint32_t pulse = place / r->steps, in = place - pulse * r->steps;
    uint32_t k, sum = 0;
    for (k = 0; k < in; k++)
        sum += r->dur[k];
    return pulse * 256u + 2u * sum / r->steps;
}

/* ------------------------------------------------------------- the lines --- */
/* A line is a list of notes against the clock: a loop, or a phrase of the song. Bit 7 of a note picks the line's
 * second voice. */
#define LINE_MAX 192u
typedef struct {
    uint16_t t;
    uint8_t note, vel;                     /* vel 0: the note ends */
} lev_t;
typedef struct {
    lev_t ev[LINE_MAX];
    uint16_t n, at;
    uint32_t org, len;
    uint8_t state, patch, patch2, muted;
} line_t;
enum { LP_EMPTY, LP_WAIT, LP_REC, LP_PLAY };
static line_t lps[2], sng;

static void line_put(line_t *l, uint32_t t, uint32_t note, uint32_t vel)   /* kept in order of time, ends before starts */
{
    uint32_t i;
    if (l->n >= LINE_MAX)
        return;
    for (i = l->n; i && (l->ev[i - 1u].t > t || (l->ev[i - 1u].t == t && !vel && l->ev[i - 1u].vel && l->ev[i - 1u].note != note)); i--)
        l->ev[i] = l->ev[i - 1u];
    l->ev[i].t = (uint16_t)t;
    l->ev[i].note = (uint8_t)note;
    l->ev[i].vel = (uint8_t)vel;
    l->n++;
}

static int32_t visit_shift(int32_t note);
/* the note that ends here leads straight on to another of the same voice's, on an instrument that joins them */
static int line_goes_on(const line_t *l, const lev_t *e)
{
    uint32_t i;
    if (!PATCHES[e->note & 128u ? l->patch2 : l->patch].glide)
        return 0;
    for (i = l->at; i < l->n && l->ev[i].t <= e->t + 24u; i++)
        if (l->ev[i].vel && !((l->ev[i].note ^ e->note) & 128u))
            return 1;
    return 0;
}
static int line_play(line_t *l, uint32_t part)           /* 1: it has come round to its start again */
{
    uint32_t pos = tp.t - l->org;
    int round = 0;
    if (pos >= l->len) {
        band_off(part, -1);
        l->org += l->len;
        pos -= l->len;
        l->at = 0;
        round = 1;
        if (pos >= l->len)                               /* (the clock was moved: start again from here) */
            l->org = tp.t, pos = 0;
    }
    if (part == PT_SONG && round)
        return 1;                                        /* the composer writes the next phrase first */
    while (l->at < l->n && l->ev[l->at].t <= pos) {
        const lev_t *e = &l->ev[l->at++];
        if (!e->vel) {
            if (part != PT_SONG || !line_goes_on(l, e))
                band_off(part, e->note & 127);
        } else if (!l->muted) {
            const uint32_t v = part == PT_SONG ? band_join(part, e->note & 128u ? l->patch2 : l->patch, e->note & 127, e->vel & 127u, e->note & 128u)
                                                : band_on(part, e->note & 128u ? l->patch2 : l->patch, e->note & 127, e->vel & 127u);
            if ((e->vel & 128u) && v < JE_NVOICE)        /* a note of the maqam a song visits: not where the panel's tuning has it */
{
                const int32_t s = visit_shift(e->note & 127);
                voices[v].shift += s;
                if (voices[v].bow)                       /* (it slides from where it was, not from there) */
                    voices[v].join -= s;
            }
        }
    }
    return round;
}

/* -------------------------------------------------------------- the loops --- */
static uint8_t lp_down[128 / 8];                         /* notes that started while recording and have not ended ... */
static uint16_t lp_on[128];                              /* ... where each was put (past the loop's end: it wrapped), */
static int16_t lp_moved[128];                            /* ... and how far that is from where it was played */
static uint32_t lp_held;                                 /* ... and how many: each has a place kept for its end */
#define LP_SHORT 24u                                     /* no note is shorter than this, a tenth of a pulse */

static int lp_recording(void) { return lps[0].state == LP_REC ? 0 : lps[1].state == LP_REC ? 1 : -1; }

/* a recorded note ends: as long after its start as it was held, wherever the start was put */
static void lp_end(line_t *l, uint32_t note, uint32_t t)
{
    const uint32_t on = lp_on[note];
    int32_t end = (int32_t)t + lp_moved[note];
    if (end < (int32_t)(on + LP_SHORT))
        end = (int32_t)(on + LP_SHORT);
    if (on >= l->len)                                    /* put on the next round's first place: so is its end */
        end -= (int32_t)l->len;
    if (end >= (int32_t)l->len)
        end = (int32_t)l->len - 1;
    lp_down[note >> 3] &= (uint8_t)~(1u << (note & 7u));
    lp_held--;
    line_put(l, (uint32_t)end, note, 0);
}

static void lp_begin(line_t *l, uint32_t at)
{
    uint32_t i;
    l->state = LP_REC;
    l->n = l->at = 0;
    l->org = at;
    l->patch = (uint8_t)live_patch;
    l->muted = 0;
    l->len = (256u * cyc_pulses()) << (uint32_t)ep[EP_LOOP_LEN];
    lp_held = 0;
    for (i = 0; i < sizeof lp_down; i++)
        lp_down[i] = 0;
}

static void lp_note(int32_t note, uint32_t vel)          /* a live note, or its end (vel 0), while a loop listens */
{
    int32_t i = lp_recording();
    uint32_t t;
    line_t *l;
    if (i < 0 && vel)                                    /* waiting: with no rhythm the first note starts it; with one,
                                                          * a note just ahead of the bar belongs to the bar */
        for (i = 1; i >= 0; i--)
            if (lps[i].state == LP_WAIT) {
                if (!rh.playing) {
                    if (!tp.free)
                        tp.t = tp.frac = 0, tp.free = 1;
                    lp_begin(&lps[i], tp.t);
                } else {
                    const uint32_t c = 256u * cyc_pulses(), in = (tp.t - rh.bar_t) % c;
                    if (c - in > 80u)
                        return;
                    lp_begin(&lps[i], tp.t + c - in);
                }
                break;
            }
    if (i < 0)
        return;
    l = &lps[i];
    t = tp.t - l->org;
    if ((int32_t)t < 0)
        t = 0;
    if (lp_down[note >> 3] >> (note & 7) & 1u)           /* its end, or the same note again before it ended */
        lp_end(l, (uint32_t)note, t);
    if (vel && l->n + lp_held + 2u <= LINE_MAX) {
        const uint32_t played = t;
        if (ep[EP_LOOP_Q]) {                             /* onto the pattern's own places, feel and all */
            const rhythm_t *r = &RHYTHMS[rh.playing ? rh.rhythm : rh_want];
            const uint32_t pl = (t * r->steps) >> 8;
            uint32_t k, best = t, d = 0xFFFFFFFFu;
            for (k = pl ? pl - 1u : 0u; k <= pl + 2u; k++) {
                const uint32_t p = place_time(r, k), e = p > t ? p - t : t - p;
                if (e < d)
                    d = e, best = p;
            }
            t = best;
        }
        lp_on[note] = (uint16_t)t;
        lp_moved[note] = (int16_t)((int32_t)t - (int32_t)played);
        lp_down[note >> 3] |= (uint8_t)(1u << (note & 7));
        lp_held++;
        line_put(l, t >= l->len ? t - l->len : t, (uint32_t)note, vel);
    }
}

static void lp_tick(void)
{
    uint32_t i, k;
    for (i = 0; i < 2u; i++) {
        line_t *l = &lps[i];
        if (l->state == LP_REC && (int32_t)(tp.t - l->org) >= (int32_t)l->len) {
            for (k = 0; k < 128u; k++)                   /* what is still held ends with the loop */
                if (lp_down[k >> 3] >> (k & 7u) & 1u)
                    lp_end(l, k, l->len);
            l->state = l->n ? LP_PLAY : LP_EMPTY;
            l->org += l->len;
            l->at = 0;
        }
        if (l->state == LP_PLAY && (rh.playing || tp.free))
            line_play(l, PT_LOOP1 + i);
    }
}

static void lp_tap(void)                                 /* REC: record the next empty loop, end a take, or both on and off */
{
    uint32_t i;
    for (i = 0; i < 2u; i++) {
        if (lps[i].state == LP_WAIT) {
            lps[i].state = LP_EMPTY;
            return;
        }
        if (lps[i].state == LP_REC) {                    /* the take ends with this cycle */
            const uint32_t c = 256u * cyc_pulses();
            uint32_t len = c;
            while (len < lps[i].len && (int32_t)(tp.t - lps[i].org) >= (int32_t)len)
                len += c;
            lps[i].len = len;
            return;
        }
    }
    for (i = 0; i < 2u; i++)
        if (lps[i].state == LP_EMPTY) {
            lps[i].state = LP_WAIT;
            return;
        }
    lps[0].muted = lps[1].muted = !lps[0].muted;
    if (lps[0].muted)
        band_off(PT_LOOP1, -1), band_off(PT_LOOP2, -1);
}

static void lp_erase(void)                               /* REC held: the last one goes, then the one before it */
{
    uint32_t i = lps[1].state != LP_EMPTY ? 1u : 0u;
    band_off(PT_LOOP1 + i, -1);
    lps[i].state = LP_EMPTY;
    lps[i].n = 0;
    lps[0].muted = lps[1].muted = 0;
}

/* ------------------------------------------------------- drone, backing --- */
static struct {
    uint8_t drone, tonic, low;             /* the drone sounds, on this tonic */
    uint16_t comp_off;                     /* ticks until the accompaniment's strings are stopped */
    uint8_t flip;
    struct { uint8_t wait, patch, vel; int8_t note; } next[3];   /* strings a human hand has not reached yet */
} bk;

static int has_fifth(void)
{
    const uint32_t pc = JT_NOTE_PC[tun_now.tonic + 7u];
    return (tun_scale_mask(&tun_now) >> pc & 1u) && !(tun_now.low >> pc & 1u);
}

/* The drone's sounds: one made here, two saws a little apart on every note, and the eight instruments. Those that die away
 * are struck again as a cycle begins, or every two seconds when nothing plays. */
#define DR_SAW 255u
static const struct { uint8_t patch, struck, vel, trim; } DRONES[NDRONE] = {           /* trim: as loud as the strings, of 32 */
    {VC_STRINGS, 0, 74, 63}, {DR_SAW, 0, 74, 32}, {VC_ORG, 0, 74, 28}, {VC_NEY, 0, 74, 32}, {VC_KAMAN, 0, 74, 56}, {VC_RABABA, 0, 74, 42},
    {VC_OUD, 1, 92, 52}, {VC_QANUN, 1, 92, 72}, {VC_JARAS, 1, 74, 30},
};
static struct {
    uint8_t sound, notes, n;               /* what is sounding now, and how many notes of it */
    uint8_t restrike;                      /* a cycle has begun */
    uint16_t age;                          /* ticks since it was struck */
    uint32_t inc[3], ph[3][2], gain[3];    /* the saws: Q15 x a sixteenth of the pitch's own scale (saw_next) */
    int32_t sq[3][2];
    int32_t env;                           /* Q15 */
    uint32_t lfo;
    svf_t s;
    int32_t f, wet;
} drn;

static uint32_t drone_notes(int32_t *note)               /* tonic; and its true fifth, its octave, or both */
{
    const int32_t t = 48 + (int32_t)tun_now.tonic, how = ep[EP_DRONE_NOTES];
    uint32_t n = 0;
    note[n++] = t;
    if ((how == 1 || how == 3) && has_fifth())
        note[n++] = t + 7;
    if (how >= 2 || (how == 1 && !has_fifth()))
        note[n++] = t + 12;
    return n;
}

static uint32_t drone_vel(uint32_t k)
{
    static const uint8_t VEL[3] = {128, 100, 84};
    return ((uint32_t)DRONES[drn.sound].vel * VEL[k]) >> 7;
}

static void drone_strike(void)                           /* struck again, on the strings that still ring */
{
    int32_t note[3];
    uint32_t i, k, n = drone_notes(note);
    for (k = 0; k < n; k++) {
        for (i = JE_NLIVE; i < JE_NVOICE; i++)
            if (voices[i].on && voices[i].gate && vpart[i] == PT_DRONE && voices[i].note == note[k])
                break;
        if (i < JE_NVOICE && voices[i].p->string)
            string_next(i, &STRINGS[voices[i].p->string - 1u], note[k], tun_pitch(&tun_now, note[k]), drone_vel(k));
        else {
            if (i < JE_NVOICE)
                voice_release(&voices[i]);
            band_on(PT_DRONE, DRONES[drn.sound].patch, note[k], drone_vel(k));
        }
    }
    drn.age = 0;
}

static void drone_tick(void)
{
    const uint8_t want = (uint8_t)(ep[EP_BAND] & 1), sound = (uint32_t)ep[EP_DRONE_SOUND] < NDRONE ? (uint8_t)ep[EP_DRONE_SOUND] : 0u;
    const uint8_t how = (uint8_t)ep[EP_DRONE_NOTES];
    int32_t note[3];
    uint32_t k;
    if (want == bk.drone && (!want || (bk.tonic == tun_now.tonic && drn.sound == sound && drn.notes == how && bk.low == has_fifth()))) {
        drn.age += drn.age < 65535u;
        if (want && DRONES[drn.sound].struck && (rh.playing ? drn.restrike && drn.age > 3300u : drn.age > 5512u))
            drone_strike();
        drn.restrike = 0;
        return;
    }
    band_off(PT_DRONE, -1);
    bk.drone = want, bk.tonic = tun_now.tonic, bk.low = (uint8_t)has_fifth();
    if (!want)
        return;
    drn.sound = sound, drn.notes = how, drn.age = 0, drn.restrike = 0;
    drn.n = (uint8_t)drone_notes(note);
    for (k = 0; k < drn.n; k++) {
        if (DRONES[sound].patch != DR_SAW) {
            band_on(PT_DRONE, DRONES[sound].patch, note[k], drone_vel(k));
            continue;
        }
        if (!drn.env)                                    /* (from silence: always the same way) */
            drn.ph[k][0] = 0, drn.ph[k][1] = 0x40000000u, drn.sq[k][0] = 0, drn.sq[k][1] = 0x4000 * 0x4000;
        drn.inc[k] = tun_inc(tun_pitch(&tun_now, note[k]));
        drn.gain[k] = drone_vel(k) * (0x08000000u / (drn.inc[k] >> 6)) >> 6;
    }
}

/* A saw without the harsh fold-over a plain one has: the slope of a parabola, which at a low note leaves next to none. */
static int32_t saw_next(uint32_t k, uint32_t side)
{
    const uint32_t ph = drn.ph[k][side] += drn.inc[k] + (side ? drn.inc[k] >> 8 : 0u) - (side ? 0u : drn.inc[k] >> 9);
    const int32_t x = (int32_t)ph >> 16, sq = x * x, d = (sq - drn.sq[k][side]) >> 6;
    drn.sq[k][side] = sq;
    return (d * (int32_t)drn.gain[k]) >> 12;
}

/* the drone's own line: its saws, its level, its filter, and the filter's slow breath */
static void drone_line(int32_t *x, int32_t lv)
{
    static const int32_t OPEN[15] = {19421, 25377, 33160, 43328, 56614, 73970, 96642, 126250, 164899, 215315, 280999, 366396, 477024, 619446, 800820};
    const int32_t motion = ep[EP_DRONE_MOTION], set = ep[EP_DRONE_FILTER] < 0 ? 0 : ep[EP_DRONE_FILTER];
    const int32_t trim = DRONES[drn.sound].trim;
    const int saws = bk.drone && DRONES[drn.sound].patch == DR_SAW;
    uint32_t i, k;
    int32_t f;
    if (trim != 32)
        for (i = 0; i < JT_CTRL; i++)
            x[i] = (x[i] >> 5) * trim;
    if (saws || drn.env) {
        drn.env += saws ? (32768 - drn.env + 700) >> 10 : -((drn.env >> 9) + 1);
        for (i = 0; i < JT_CTRL; i++) {
            int32_t y = 0;
            for (k = 0; k < drn.n; k++)
                y += saw_next(k, 0) + saw_next(k, 1);
            x[i] += ((((y * (drn.env >> 8)) >> 7) * lv) >> 5) * 5;
        }
    }
    drn.lfo += 187000u;                                  /* a breath of eight seconds */
    f = OPEN[set > 14 ? 14 : motion && set > 12 ? 12 : set];
    f += muls20(f, (sine_q15(drn.lfo) >> 2) * motion * 6);     /* at 15: down to a third, up to 1.7 times */
    f = f > 943718 ? 943718 : f;
    drn.f += (f - drn.f) >> 5;
    drn.wet += set < 15 || motion ? 8 : -8;
    drn.wet = drn.wet > 256 ? 256 : drn.wet < 0 ? 0 : drn.wet;
    if (!drn.wet) {
        drn.s.lo = drn.s.ba = 0;
        return;
    }
    for (i = 0; i < JT_CTRL; i++)
        x[i] += ((svf(&drn.s, x[i], drn.f, 734003, 0) - x[i]) >> 8) * drn.wet;
}

/* The accompaniment follows the drums' own strokes: the low tonic with the dum; with the tak the last note the player
 * touched, in the middle of the instrument, over the tonic. That is how a second oud keeps company. */
static void comp_note(uint32_t patch, int32_t note, uint32_t vel, uint32_t second)       /* with a human hand: late, and strummed */
{
    const uint32_t h = (uint32_t)ep[EP_BACK_HUMAN], a = h ? rh_rand() : 0u;
    const uint32_t wait = ((((a & 31u) + (a >> 5 & 31u)) * h) >> 4) + (second ? h * 2u : 0u);      /* up to 21 ms, and 11 between two strings */
    uint32_t i;
    vel -= (vel * (a >> 10 & 7u) * h) >> 8;
    if (!wait) {
        band_on(PT_COMP, patch, note, vel);
        return;
    }
    for (i = 0; i < 3u; i++)
        if (!bk.next[i].wait) {
            bk.next[i].wait = (uint8_t)wait, bk.next[i].patch = (uint8_t)patch, bk.next[i].note = (int8_t)note, bk.next[i].vel = (uint8_t)vel;
            return;
        }
}
static void comp_hands(void)
{
    uint32_t i;
    for (i = 0; i < 3u; i++)
        if (bk.next[i].wait && !--bk.next[i].wait)
            band_on(PT_COMP, bk.next[i].patch, bk.next[i].note, bk.next[i].vel);
}
static void comp_place(uint32_t stroke, uint32_t odd)
{
    const uint32_t mine = (uint32_t)ep[EP_BACK_VOICE], patch = mine && mine <= JE_NPATCH ? mine - 1u : live_patch == VC_OUD ? VC_QANUN : VC_OUD, busy = (uint32_t)ep[EP_BUSY];
    const int32_t t = 48 + (int32_t)tun_now.tonic;
    int32_t a = tp.last_live;
    if (!(ep[EP_BAND] & 2))
        return;
    while (a > t + 16)
        a -= 12;
    while (a && a < t + 5)
        a += 12;
    if (!a)
        a = t + 12;
    if (stroke == 1u) {
        band_off(PT_COMP, -1);
        comp_note(patch, t, 84u, 0);
    } else if (stroke == 2u) {
        band_off(PT_COMP, -1);
        comp_note(patch, a, 76u, 0);
        comp_note(patch, a == t + 12 ? t + (has_fifth() ? 7 : 5) : t + 12, 60u, 1);
    } else if ((stroke && busy >= 1u) || (busy >= 2u && odd) || busy >= 3u) {
        bk.flip = !bk.flip;
        comp_note(patch, bk.flip ? t + 12 : a, 48u, 0);
    } else {
        return;
    }
    bk.comp_off = 760u;
}

/* ------------------------------------------------------------ the composer --- */
/* A song in the form a Gulf song has: the madhhab, the lazima (the players' answer between the parts), the kubleh
 * that climbs, the lazima again, back to the madhhab, and a qafla that comes home to the tonic. A phrase is a question
 * and an answer. The maqam says which notes (assets/songs.toml: where its phrases begin, rest and come home), the rhythm
 * says when (its `song_` rows: where the melody leans, and the gap the lazima fills). Nothing is drawn by lot but which of
 * the maqam's phrases a song takes, and it keeps them to its end. The phrases are ours: none is a known melody. */
enum { SC_OFF, SC_MADHHAB, SC_LAZIMA, SC_KUBLEH, SC_QAFLA, SC_SOLO };
/* Short and middle are written out. The long one is made of rounds, each the interlude, a verse of two couplets and the chorus:
 * as many as fill about four minutes at the tempo it starts at, with the players alone (SC_SOLO) in the middle of it, and the
 * visit to the second maqam in the last. The endless one is the same rounds and never comes to the last: the players have their
 * turn, and the other maqam its visit, in every third, and after three rounds the chorus itself is another. */
static const uint8_t FORMS[2][12] = {
    {SC_LAZIMA, SC_MADHHAB, SC_LAZIMA, SC_KUBLEH, SC_QAFLA},
    {SC_LAZIMA, SC_MADHHAB, SC_LAZIMA, SC_KUBLEH, SC_LAZIMA, SC_KUBLEH, SC_MADHHAB, SC_QAFLA},
};
#define SG_NOTES 24u
static void sg_make(uint32_t number);
static volatile uint8_t song_want;         /* the number asked for while one plays */
static struct {
    uint16_t step;
    uint8_t on, phrase, sec, start, last;
    uint8_t cycles, half;                  /* a phrase's length, and the half of it that is written */
    uint8_t alt;                           /* this phrase answers with another of the maqam's answers (Variation) */
    uint8_t open, answer, verse, theme, close, turn, land;     /* the song's own choice among the maqam's phrases */
    uint32_t seed, rng;
} song;

static uint8_t sg_rounds;                  /* of the long form */
static song_line_t sg_heard;               /* the player's last notes, as degrees: the endless form's next verse asks with them */
static struct { uint8_t note[8], n, now; } sg_ear;       /* the last keys played, not yet taken */

static uint32_t sg_rand(uint32_t n) { song.rng = song.rng * 1664525u + 1013904223u; return ((song.rng >> 16) * n) >> 16; }

static int32_t deg_note(int32_t d)         /* the maqam's degree d (0 the tonic, 7 its octave, below 0 under it) */
{
    const maqam_t *m = &MAQAMAT[tun_now.maqam < JE_NMAQAM ? tun_now.maqam : 0u];
    int32_t n = tun_now.tonic > 5u ? 48 : 60;
    while (d < 0)
        d += 7, n -= 12;
    while (d > 6)
        d -= 7, n += 12;
    return n + (int32_t)tun_now.tonic + m->semis[d];
}

#define SG_LONG 2
#define SG_ENDLESS 3
static uint32_t sg_many(uint32_t sec)      /* a part's phrases */
{
    return sec == SC_LAZIMA || sec == SC_QAFLA ? 1u : sec == SC_SOLO || (sec == SC_KUBLEH && ep[EP_SONG_FORM] >= SG_LONG) ? 4u : 2u;
}

/* The parts, by their place in the form. A round is four places: the interlude, the verse, the chorus, and the players alone or nothing. */
static int sg_solo_in(uint32_t round)
{
    return ep[EP_SONG_FORM] >= SG_ENDLESS ? round % 3u == 1u : round == (sg_rounds - 1u) >> 1 && round + 1u < sg_rounds;
}
static uint32_t sg_sec(uint32_t step)
{
    static const uint8_t ROUND[4] = {SC_LAZIMA, SC_KUBLEH, SC_MADHHAB, SC_SOLO};
    uint32_t round, in;
    if (ep[EP_SONG_FORM] < SG_LONG)
        return step < 12u ? FORMS[ep[EP_SONG_FORM] == 1][step] : 0u;
    if (step < 2u)
        return step ? SC_MADHHAB : SC_LAZIMA;
    round = (step - 2u) >> 2, in = (step - 2u) & 3u;
    if (ep[EP_SONG_FORM] == SG_LONG && round + 1u >= sg_rounds && in == 3u)
        return round + 1u == sg_rounds ? SC_MADHHAB : 0u;             /* the chorus once more ... */
    if (ep[EP_SONG_FORM] == SG_LONG && round >= sg_rounds)
        return step == 2u + 4u * sg_rounds ? SC_QAFLA : 0u;           /* ... and the ending */
    return ROUND[in];
}
static uint32_t sg_after(uint32_t step)    /* the place that follows; the players' turn is passed over in most rounds */
{
    step++;
    if (sg_sec(step) == SC_SOLO && !sg_solo_in((step - 2u) >> 2))
        step++;
    return step;
}
static uint32_t sg_verse(uint32_t step)    /* which verse it is, from 0 */
{
    uint32_t i, n = 0;
    if (ep[EP_SONG_FORM] >= SG_LONG)
        return step < 2u ? 0u : (step - 2u) >> 2;
    for (i = 0; i < step; i++)
        n += sg_sec(i) == SC_KUBLEH;
    return n;
}
static const song_maqam_t *sg_maqam(void) { return &SONGS[tun_now.maqam < JE_NMAQAM ? tun_now.maqam : 0u]; }
static int sg_away(uint32_t step, uint32_t phrase, uint32_t half)      /* this half is in the maqam that is visited */
{
    uint32_t i;
    if (!ep[EP_SONG_VISIT] || sg_sec(step) != SC_KUBLEH || (phrase + 1u == sg_many(SC_KUBLEH) && half))
        return 0;
    if (ep[EP_SONG_FORM] >= SG_LONG)       /* (of a verse of two couplets, the second) */
        return phrase >= 2u && (ep[EP_SONG_FORM] == SG_LONG ? sg_verse(step) + 1u == sg_rounds : sg_verse(step) % 3u == 2u);
    for (i = step + 1u; sg_sec(i); i++)
        if (sg_sec(i) == SC_KUBLEH)
            return 0;
    return 1;
}
static uint32_t visit_semis(int32_t d) { while (d < 0) d += 7; while (d > 6) d -= 7; return sg_maqam()->visit[d]; }
static int32_t visit_note(int32_t d)       /* its degree as a note; + 256: not where the panel's tuning has that note */
{
    const maqam_t *m = &MAQAMAT[tun_now.maqam < JE_NMAQAM ? tun_now.maqam : 0u];
    const uint32_t s = visit_semis(d), low = sg_maqam()->visit_low >> s & 1u;
    int32_t home = d, note;
    while (home < 0)
        home += 7;
    while (home > 6)
        home -= 7;
    if (s == m->semis[home] && low == (uint32_t)(m->low >> s & 1u))
        return deg_note(d);                              /* the two maqamat share it: as the player has it */
    note = deg_note(d) + (int32_t)s - (int32_t)m->semis[home];
    return note + 256;
}
static int32_t visit_shift(int32_t note)   /* from where the tuning has it to where the visited maqam wants it, 1/65536 octave */
{
    uint32_t s = (uint32_t)(note + 120 - (int32_t)tun_now.tonic);
    while (s > 11u)
        s -= 12u;
    return cents_to_oct((sg_maqam()->visit_low >> s & 1u ? tun_now.depth : 0) - (tun_cents(&tun_now, note) - 100 * note - tun_now.master));
}

/* What a half of a phrase passes through. The chorus asks, and is left waiting a step from home; asks again, and is answered.
 * The interlude asks and answers in one breath; the verse climbs and comes back to rest, climbs again and comes home; the
 * last phrase is the chorus's question and the way to the tonic by the note below it. */
/* Another line out of one of the maqam's: where it starts and where it rests are kept, so that it still belongs to the maqam, and
 * the notes on the way go up or down a step, or the way is walked from the other side. `which` always makes the same one. */
static song_line_t sg_grow(const song_line_t *from, uint32_t which)
{
    song_line_t l = *from;
    uint32_t i, again, other = 0, r = (song.seed * 40503u + which) * 2654435761u;
    int32_t top = -9;
    for (i = 0; i < (uint32_t)l.n; i++)
        top = l.d[i] > top ? l.d[i] : top;
    for (again = 0; again < 6u && other < 2u; again++) for (i = 1; i + 1u < (uint32_t)l.n; i++) {        /* (two notes at least, if they can) */
        const int32_t was = l.d[i - 1u], to = l.d[i + 1u];
        int32_t d;
        r = r * 1664525u + 1013904223u;
        d = l.d[i] + (int32_t)((r >> 16) % 3u) - 1;
        if (d > top + 1 || d > 9 || d < -1 || d == was || d == to || d - was > 4 || was - d > 4 || d - to > 4 || to - d > 4)
            continue;
        other += d != l.d[i];
        l.d[i] = (int8_t)d;
    }
    return l;
}

/* the song's own choice among the maqam's phrases; the endless form chooses its chorus again every three rounds */
static uint32_t sg_pick(uint32_t step, uint32_t first, uint32_t of, uint32_t salt)
{
    const uint32_t era = ep[EP_SONG_FORM] >= SG_ENDLESS ? sg_verse(step) / 3u : 0u;
    if (!era)
        return first;
    return (first + 1u + (((song.seed + 7u * era + salt) * 2654435761u) >> 24) % (of > 1u ? of - 1u : 1u) * (era & 1u) + (era >> 1)) % of;
}

static song_line_t sg_line(uint32_t step, uint32_t phrase, uint32_t half)
{
    const song_line_t *l = sg_maqam()->line;
    const uint32_t sec = sg_sec(step), at = sg_verse(step), verse = (song.verse + at) & 1u, second = phrase & 1u;
    const uint32_t open = SP_OPEN + sg_pick(step, song.open, 4u, 1u), answer = sg_pick(step, song.answer, 3u, 2u), old = at < 2u && phrase < 2u;
    if (sec == SC_LAZIMA)
        return l[half ? (uint32_t)SP_CLOSE + song.close : SP_THEME + ((song.theme + (ep[EP_SONG_FORM] >= SG_LONG ? at >> 1 : 0u)) & 1u)];
    if (sec == SC_KUBLEH && !half) {
        if (sg_heard.n && !second && ep[EP_SONG_FORM] >= SG_ENDLESS)
            return sg_heard;                             /* what the player just said */
        return old ? l[SP_VERSE + verse] : sg_grow(&l[SP_VERSE + ((verse + (phrase >> 1)) & 1u)], 8u * at + phrase);
    }
    if (sec == SC_KUBLEH && !second)
        return old ? l[SP_BACK + verse] : sg_grow(&l[SP_BACK + ((verse + (phrase >> 1)) & 1u)], 8u * at + phrase + 4u);
    if (sec == SC_SOLO)                                  /* the players: the theme taken apart, from low to high and home */
        return phrase == 3u ? half ? l[SP_CLOSE + (song.close ^ 1u)] : sg_grow(&l[SP_THEME + song.theme], 77u + at)
             : phrase == 0u ? half ? l[SP_THEME + (song.theme ^ 1u)] : sg_grow(&l[SP_OPEN + ((song.open + 1u) & 3u)], 99u + at)
             : half ? sg_grow(&l[SP_BACK + (phrase & 1u)], 55u + 8u * at + phrase) : sg_grow(&l[SP_VERSE + (phrase & 1u)], 33u + 8u * at + phrase);
    if (sec == SC_QAFLA && half)
        return l[SP_ENDING];
    if (sec == SC_MADHHAB && half && !phrase)
        return l[SP_WAIT + (answer & 1u)];
    if (half)
        return l[SP_ANSWER + (answer + (second ? song.alt : 0u)) % 3u];
    return l[open];
}

/* What the player played last, as a question for the next verse: on the maqam's nearest notes, inside the verse's own octave, no
 * note twice running, six at most, and at its end a step to where the maqam rests. */
static int32_t far_of(int32_t a, int32_t b) { return a > b ? a - b : b - a; }
static void sg_listen(void)
{
    const song_maqam_t *m = sg_maqam();
    int8_t d[8];
    uint32_t i, n = 0, from;
    if (sg_ear.n < 3u)
        return;                                          /* (what was heard before stays) */
    for (i = 0; i < sg_ear.n; i++) {
        const int32_t note = sg_ear.note[(sg_ear.now + 8u - sg_ear.n + i) & 7u];
        int32_t k, best = 0, off = 99;
        for (k = -1; k < 10; k++) {
            int32_t x = note - deg_note(k);
            while (x > 6)
                x -= 12;
            while (x < -6)
                x += 12;
            x = x < 0 ? -x : x;
            if (x < off || (x == off && n && far_of(k, d[n - 1u]) < far_of(best, d[n - 1u])))
                off = x, best = k;
        }
        if (!n || d[n - 1u] != best)
            d[n++] = (int8_t)best;
    }
    sg_ear.n = 0;
    if (n < 2u)
        return;
    from = n > 5u ? n - 5u : 0u;
    for (i = from; i < n; i++)
        sg_heard.d[i - from] = d[i];
    n -= from;
    if (sg_heard.d[n - 1u] != m->rest && sg_heard.d[n - 1u] != 7)
        sg_heard.d[n++] = (int8_t)m->rest;
    sg_heard.n = (int8_t)n;
}

/* From one note to another in `n` places between them: by step. With room to spare it says the first one again before it goes,
 * as singers do with the syllables of a line (four notes in ten repeat the one before them on the recordings measured:
 * docs/SONG.md), and turns about it once if there is much of it; with too little it takes the steps it can. */
static void sg_way(int32_t a, int32_t b, uint32_t n, int32_t turn, int8_t *out)
{
    const int32_t by = b > a ? 1 : -1;
    const uint32_t far = (uint32_t)(b > a ? b - a : a - b), steps = far ? far - 1u : 0u;
    uint32_t k, spare = n > steps ? n - steps : 0u;
    for (k = 0; k < spare; k++)
        out[k] = (int8_t)(k + (far ? 2u : 1u) == spare && (spare > 2u || !far) ? a + turn : a);
    for (; k < n; k++)
        out[k] = (int8_t)(a + by * (int32_t)(spare ? k - spare + 1u : ((k + 1u) * far + (n + 1u) / 2u) / (n + 1u)));
}

/* One note, on one voice of the song or on both. */
static void sg_put(uint32_t t, uint32_t end, int32_t d, int away, uint32_t voices, uint32_t vel)
{
    const int32_t at = away ? visit_note(d) : deg_note(d);
    uint32_t k;
    for (k = 0; k < 2u; k++)
        if (voices >> k & 1u && sng.n + 2u <= LINE_MAX) {
            const uint32_t note = ((uint32_t)at & 127u) | k << 7;
            line_put(&sng, t, note, (k && voices == 3u ? vel - 14u : vel) | (at > 255 ? 128u : 0u));
            line_put(&sng, end, note, 0);
        }
}

/* Half a phrase. The rhythm's row says where the notes fall; the line's notes are spread over the places it leans on, the
 * last one on the last of them, and the rest go between by step. What is left of the half is the other voice's: it answers
 * with a short run (al-lazima) that hands over to the note the next half begins on.
 *
 * Variation, 0 to 15, never touches the line's own notes. It dresses the ones between, never two running and
 * always on the way to the next, makes one late or leaves it out, answers with another of the maqam's answers, and lets the runs and the rhythm's row be others than last time: at 0 every phrase comes back note for note. */
static void sg_half(uint32_t half, uint32_t from, uint32_t voices, uint32_t vel)
{
    const rhythm_t *r = &RHYTHMS[rh.rhythm];
    const uint32_t vary = (uint32_t)ep[EP_SONG_VARY], busy = (uint32_t)ep[EP_SONG_BUSY], places = SONG_HALF[rh.rhythm];
    uint32_t least = busy < 3u ? 3u : busy < 10u ? 2u : 1u;
    const song_line_t line = sg_line(song.step, song.phrase, half), *const l = &line;
    song_line_t next;
    const int away = sg_away(song.step, song.phrase, half);
    int then;
    const uint8_t *row;
    uint8_t at[SG_NOTES + 1u], lean[SG_NOTES];
    int8_t deg[SG_NOTES] = {0};
    uint32_t p, i, k, n = 0, sung, land, set, which = song.sec == SC_LAZIMA || song.sec == SC_QAFLA || song.sec == SC_SOLO ? 2u : song.sec == SC_KUBLEH ? 1u - (song.turn & 1u) : song.turn & 1u;
    if (which < 2u && song.phrase && sg_rand(24) < vary)
        which ^= 1u;
    row = SONG_PLACES[rh.rhythm][which];
    if (song.sec == SC_KUBLEH && busy < 10u)             /* the verse is sung wider: fewer notes, longer */
        least = 3u;
    for (;; least--) {                                   /* the places of the line: as many as it has notes, or more */
        for (p = n = 0; p < places && n < SG_NOTES; p++)
            if ((row[p] & 3u) >= least && !(row[p] & 4u))
                lean[n] = row[p] == 3u, at[n++] = (uint8_t)p;
        if (n >= (uint32_t)l->n || least == 1u)
            break;
    }
    sung = n;
    /* every other phrase lands a place early and says its last note again (on the recordings, four in ten do) */
    land = sung > (uint32_t)l->n && ((song.phrase + half + song.land) & 1u) ? sung - 1u : sung;
    for (i = 0, set = 0; i < (uint32_t)l->n; i++) {      /* its notes, each on a place that leans if one is near */
        const uint32_t left = (uint32_t)l->n - 1u - i, last = land - 1u - left;
        uint32_t to = i ? left ? (i * (land - 1u) + ((uint32_t)l->n - 1u) / 2u) / ((uint32_t)l->n - 1u) : land - 1u : 0u;
        if (i && left) {
            if (!lean[to] && to + 1u < land && lean[to + 1u])
                to++;
            else if (!lean[to] && to && lean[to - 1u])
                to--;
            to = to < set + 1u ? set + 1u : to > last ? last : to;
        }
        deg[to] = l->d[i];
        if (i)
            sg_way(l->d[i - 1u], l->d[i], to - set - 1u, song.turn & 2u ? 1 : -1, &deg[set + 1u]);
        for (k = set + 1u; k < to; k++)
            lean[k] = 0;
        lean[to] = 2;
        set = to;
    }
    if (land < sung)
        deg[sung - 1u] = deg[land - 1u], lean[sung - 1u] = 2;
    {                                                    /* the answer in the gap: from above the note it rests on, to a step from the next */
        uint32_t step = song.step, phrase = song.phrase, many = 0;
        int32_t to, rest = deg[sung - 1u], a;
        for (p = at[sung - 1u] + 1u; p < places && n < SG_NOTES; p++)
            if (row[p] & 4u && (row[p] & 3u) >= (busy < 3u ? 3u : busy < 10u ? 2u : 1u))
                lean[n] = (row[p] & 3u) == 3u, at[n++] = (uint8_t)p;
        many = n - sung;
        if (!half && many > 2u && busy < 10u && song.sec != SC_LAZIMA) {      /* after a question the band breathes: two notes lead on */
            at[sung] = at[n - 2u], at[sung + 1u] = at[n - 1u];
            lean[sung] = lean[n - 2u], lean[sung + 1u] = lean[n - 1u];
            n = sung + 2u, many = 2;
        }
        if (half && ++phrase >= sg_many(song.sec))
            phrase = 0, step = sg_after(step);
        next = sg_line(step, phrase, !half);
        then = sg_away(step, phrase, !half);
        to = next.d[0];
        a = rest + (rest > 6 ? -2 : sg_rand(24) < vary ? 4 : 2);
        if (song.sec == SC_QAFLA && half)
            many = 0, n = sung;                          /* the last word is the tonic */
        if (many) {
            const int32_t b = to + (a > to ? 1 : -1);
            if (many > 1u) {
                if (a == b)
                    a = to;
                deg[sung] = (int8_t)a, deg[n - 1u] = (int8_t)b;
                sg_way(a, b, many - 2u, 1, &deg[sung + 1u]);
            } else {
                deg[sung] = (int8_t)b;
            }
        }
    }
    at[n] = (uint8_t)places;
    for (i = 0, set = 0; i < n; i++) {                   /* set: the note before was dressed, and this one is left plain */
        const int32_t was = i ? deg[i - 1u] : deg[i], to = i + 1u < n ? deg[i + 1u] : next.d[0], far = to > deg[i] ? to - deg[i] : deg[i] - to;
        const uint32_t reply = i >= sung, who = reply && voices != 3u ? 2u : voices, here = place_time(r, from + at[i]);
        uint32_t t = here, end = place_time(r, from + at[i + 1u]), act = 9;
        const uint32_t v = vel + (lean[i] ? 10u : 0u) - (reply ? 6u : 0u);
        if (at[i + 1u] == places)
            end -= 24u;
        if (i == sung && reply && song.turn & 2u)        /* the answer starts with two quick notes, in the songs that have it so */
            act = 0;
        else if (lean[i] != 2u && i && sg_rand(24) < 2u * vary)
            act = sg_rand(4);
        else if (lean[i] == 2u && i && i + 1u != sung && sg_rand(24) < vary)
            act = sg_rand(3);
        if (set && act < 2u)
            act = 9;
        set = act < 2u;
        if (act == 3u && !reply)                         /* a breath in its place */
            continue;
        if (act == 2u && end - t > 100u)                 /* late, after the beat */
            t += (end - t) >> 2;
        if (act < 2u && end - t <= 100u && lean[i] != 2u)       /* too short to split: the last note again, or the next one early */
            deg[i] = (int8_t)(act ? to : was);
        end = end > t + 30u ? end - 10u : t + 20u;
        if (act < 2u && end - t > 90u) {                 /* on the way to a note further off, one between; else struck again, or turned */
            const uint32_t many = act && far < 2 && end - t > 200u ? 3u : 2u, each = (end - t) >> (many - 1u);      /* (halves and quarters:
                                                          * a triplet stumbles over a straight drum) */
            const int32_t by = far > 1 ? (to > deg[i] ? 1 : -1) : many == 3u;
            for (k = 0; k < many; k++)
                sg_put(t + k * each, (k + 1u < many ? t + (k + 1u) * each : end) - 6u, deg[i] + (k & 1u ? by : 0), reply ? then : away, who, k ? v - 14u : v);
            continue;
        }
        sg_put(t, end, deg[i], reply ? then : away, who, v);
    }
}

/* A phrase is written half by half, each just before it is heard, so that the page's knobs are heard within half a phrase. */
static void sg_write(uint32_t half)
{
    song.half = (uint8_t)half;
    sg_half(half, half ? SONG_HALF[rh.rhythm] : 0u, song.sec == SC_LAZIMA || song.sec == SC_QAFLA ? 3u : 1u,
            song.sec == SC_QAFLA && half ? 98u : song.sec == SC_LAZIMA ? 86u : 90u);
}

static void sg_phrase(void)
{
    const rhythm_t *r = &RHYTHMS[rh.rhythm];
    if (song_want && song_want != song.seed)             /* another one was asked for: from this phrase on */
        sg_make(song_want);
    song_want = 0;
    song.alt = sg_rand(20) < (uint32_t)ep[EP_SONG_VARY];
    sng.n = sng.at = 0;
    sng.len = 256u * ((uint32_t)r->cycle / r->steps) * song.cycles;
    {   /* who sings: the voice you play, or the page's; who answers: the qanun, or the page's; the interlude is the answerer's
         * and the strings' together, and in the players' own turn the answerer leads and the singer answers */
        const uint32_t s = (uint32_t)ep[EP_SONG_SINGER], a = (uint32_t)ep[EP_SONG_ANSWER], who = s && s <= JE_NPATCH ? s - 1u : live_patch;
        const uint32_t mine = a && a <= JE_NPATCH ? a - 1u : JE_NPATCH, lead = mine < JE_NPATCH ? mine : who == VC_QANUN ? VC_NEY : VC_QANUN;
        const uint32_t reply = mine < JE_NPATCH ? mine : who == VC_QANUN ? VC_KAMAN : VC_QANUN;
        sng.patch = (uint8_t)(song.sec == SC_LAZIMA || song.sec == SC_SOLO ? lead : who);
        sng.patch2 = (uint8_t)(song.sec == SC_LAZIMA || song.sec == SC_QAFLA ? ((who == VC_STRINGS && mine >= JE_NPATCH) || sng.patch == VC_STRINGS ? VC_OUD : VC_STRINGS)
                               : song.sec == SC_SOLO ? who : reply);
        sg_role[0] = song.sec == SC_LAZIMA || song.sec == SC_SOLO ? ROLE_ANSWER : ROLE_MELODY;
        sg_role[1] = song.sec == SC_SOLO ? ROLE_MELODY : song.sec == SC_LAZIMA ? ROLE_ANSWER | ROLE_SECOND : ROLE_ANSWER;
        role_song[ROLE_MELODY] = role_song[ROLE_ANSWER] = 0;
        role_song[sg_role[1] & 3u] = (uint8_t)(sng.patch2 + 1u);
        role_song[sg_role[0]] = (uint8_t)(sng.patch + 1u);
    }
    sg_write(0);
}

static void sg_next(void)                                /* the next phrase, the next part, or the end */
{
    const uint32_t many = sg_many(song.sec);
    if (song.start) {
        song.start = 0;
        song.step = song.phrase = 0;
    } else if (++song.phrase >= many) {
        song.phrase = 0;
        song.step = (uint16_t)sg_after(song.step);
        if (song.sec == SC_KUBLEH)                       /* what the player said has had its verse */
            sg_heard.n = 0;
        sg_listen();
    }
    song.sec = (uint8_t)sg_sec(song.step);
    if (!song.sec) {
        song.on = 0, sg_nobody();
        band_off(PT_SONG, -1);
        return;
    }
    sg_phrase();
}

static void sg_stop(void)
{
    song.on = song.sec = 0, sg_nobody();
    bass.root = 0;                                       /* the bass is the player's tonic's again */
    band_off(PT_SONG, -1);
}

/* Every song has a number, 1 to 99: with the same rhythm and maqam, the same number is the same song */
static void sg_make(uint32_t number)
{
    song.seed = number;
    song.rng = number * 2654435761u + 7u;
    sg_rand(2);
    song.open = (uint8_t)sg_rand(4), song.answer = (uint8_t)sg_rand(3);
    song.verse = (uint8_t)sg_rand(2), song.theme = (uint8_t)sg_rand(2), song.close = (uint8_t)sg_rand(2), song.turn = (uint8_t)sg_rand(4), song.land = (uint8_t)sg_rand(2);
}

static void sg_start(uint32_t number)
{
    sg_make(number && number < 100u ? number : 1u);
    song.on = 1;
    song.start = 1;
    song.sec = 0;
    sg_heard.n = 0;
    sg_ear.n = 0;
}


static void sg_bar(uint32_t pulses)                      /* called as each cycle begins */
{
    uint32_t bar;
    if (!song.on)
        return;
    if (song.start) {                                    /* the first phrase starts with a cycle */
        song.cycles = 0;
        while ((uint32_t)song.cycles * RHYTHMS[rh.rhythm].cycle < 2u * SONG_HALF[rh.rhythm])
            song.cycles++;
        /* the long form's rounds: ten phrases and seven a round (sg_sec), as many as end by four minutes and a little */
        for (sg_rounds = 2; sg_rounds < 9u; sg_rounds++) {
            const rhythm_t *r = &RHYTHMS[rh.rhythm];
            if ((17u + 7u * sg_rounds) * 60u * song.cycles * pulses * r->steps > 255u * (uint32_t)rh_tempo * r->beat)
                break;
        }
        sng.org = tp.t;
        song.last = rh.rhythm;
        sg_next();
    }
    if (tp.t - sng.org >= sng.len)
        return;                                          /* (the next phrase is written this same tick: sg_tick) */
    bar = (tp.t - sng.org) / (256u * pulses);
    if (song.sec && !song.half && 2u * bar >= song.cycles)
        sg_write(1);
    bass.root = 0;                                       /* the climbing part's first answer rests higher up, and the bass
                                                          * goes there with it */
    if (song.sec == SC_KUBLEH && ((!(song.phrase & 1u) && 2u * bar >= song.cycles) || sg_away(song.step, song.phrase, 2u * bar >= song.cycles)))
        bass.root = (int8_t)bass_leans(SONGS[tun_now.maqam < JE_NMAQAM ? tun_now.maqam : 0u].rest);
    if (bar + 1u == song.cycles) {
        if (song.sec == SC_QAFLA)
            rh.ending = 1;                               /* the drums end with it */
        else if (song.phrase & 1u || song.sec == SC_LAZIMA)
            rh.fill = 1;                                 /* a fill leads into the next part */
    }
}

static void sg_tick(void)
{
    if (!song.on || !song.sec)
        return;
    if (!rh.playing || song.last != rh.rhythm) {         /* the drums stopped, or the tape changed: a phrase of the old
                                                          * rhythm does not fit the new one */
        const int stopped = !rh.playing;
        band_off(PT_SONG, -1);
        if (stopped)
            song.on = song.sec = 0, sg_nobody();
        else
            song.start = 1, song.sec = 0;
        song.last = rh.rhythm;
        return;
    }
    if (line_play(&sng, PT_SONG)) {
        sg_next();
        if (song.on)
            line_play(&sng, PT_SONG);
    }
}

static void seq_pulse(void)                              /* the rhythm is on a pulse: so is the clock */
{
    tp.t = (tp.t + 128u) & ~255u;
    tp.frac = 0;
}

static void seq_at(uint32_t t)                           /* from the middle: what the loops had before it is not played now */
{
    uint32_t i;
    tp.t = t;
    for (i = 0; i < 2u; i++)
        if (lps[i].state == LP_PLAY && lps[i].len) {
            while (t - lps[i].org >= lps[i].len)
                lps[i].org += lps[i].len;
            while (lps[i].at < lps[i].n && lps[i].ev[lps[i].at].t < t - lps[i].org)
                lps[i].at++;
        }
}
static void seq_bar(void)                                /* a cycle begins */
{
    uint32_t i;
    rh.bar_t = tp.t;
    drn.restrike = 1;
    for (i = 0; i < 2u; i++)
        if (lps[i].state == LP_WAIT) {                   /* REC was waiting for it */
            lp_begin(&lps[i], tp.t);
            break;
        }
    if (!rh.intro && !rh.ending)
        sg_bar(cyc_pulses());
}

/* one tick of all of it, after the rhythm's clock */
static void seq_tick(void)
{
    if (rh.playing || tp.free) {
        const rhythm_t *r = &RHYTHMS[rh.playing ? rh.rhythm : rh_want];
        tp.frac += (uint32_t)rh_tempo * 1623u * r->beat / r->steps;      /* 2^20 x 256 x 16 / (60 x 44100): a 1/256th of a pulse */
        while (tp.frac >= 1u << 20)
            tp.frac -= 1u << 20, tp.t++;
    }
    lp_tick();
    sg_tick();
    drone_tick();
    comp_hands();
    if (bk.comp_off && !--bk.comp_off)
        band_off(PT_COMP, -1);
}

static void seq_play(void)                               /* the rhythm starts: everything from the top, together */
{
    uint32_t i;
    tp.t = tp.frac = 0;
    tp.free = 0;
    for (i = 0; i < 2u; i++) {
        if (lps[i].state == LP_REC)
            lps[i].state = LP_EMPTY;
        lps[i].org = lps[i].at = 0;
        band_off(PT_LOOP1 + i, -1);
    }
}

static void seq_stop(void)                               /* ... and stops: the loops and the song with it */
{
    uint32_t i;
    tp.free = 0;
    bk.next[0].wait = bk.next[1].wait = bk.next[2].wait = 0;
    sg_stop();
    for (i = 0; i < 2u; i++)
        if (lps[i].state == LP_REC || lps[i].state == LP_WAIT)
            lps[i].state = LP_EMPTY;
    band_off(PT_LOOP1, -1);
    band_off(PT_LOOP2, -1);
}

static void seq_last(void)                               /* the last stroke of an ending: a song's tonic falls with it */
{
    if (!song.on)
        return;
    band_off(PT_SONG, -1);
    band_on(PT_COMP, live_patch, deg_note(0), 100u);
    band_on(PT_COMP, VC_OUD, deg_note(-7), 90u);
    bk.comp_off = 2600u;
}

static void seq_reset(void)
{
    uint32_t i;
    for (i = 0; i < 2u; i++)
        lps[i].state = lps[i].muted = 0, lps[i].n = 0;
    song.on = song.sec = 0;
    shape_reset();
    tp.t = tp.frac = 0;
    tp.free = tp.last_live = 0;
    bk.drone = 0;
    drn.env = drn.wet = 0;
    bk.comp_off = 0;
    bk.next[0].wait = bk.next[1].wait = bk.next[2].wait = 0;
}
