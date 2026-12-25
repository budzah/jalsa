/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* The envelope and the motion of four roles: the player's keys (with their second voice and loops), the song's melody, its
 * answer, and the backing. Each role has its own eight settings, -8 to 8 (engine.h, EP_SHAPE), and 0 is the instrument as it is:
 * a role's settings move away from whatever plays it, so an oud stays an oud. They are taken by each note as it starts.
 *
 * What they do depends on how the instrument makes its sound (fm.c, string.c):
 *              bowed, blown, struck (FM)                          plucked (the oud, the qanun)
 *   attack     how long it takes to come in                       a softer pick, then a string that swells in; - a harder one
 *   decay      from its edge down to where it is held             how long the string rings
 *   sustain    where it is held                                   nothing: a plucked string is not held
 *   release    after the key                                      how the hand stops the string
 *   glide      a note is reached from the one before it
 *   bite       the edge and the noise as it begins                how hard the pick strikes
 *   vibrato    its depth and its speed, on a plucked string too
 * Fixed point, by the rules at the top of fm.c. Part of engine.c's build, after fx.c and before the band. */

static int32_t shape_of(uint32_t role, uint32_t i) { return role < NROLE ? ep[EP_SHAPE(role, i)] : 0; }
static int32_t cap(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

/* where the last note of each role was, for the next to come from */
static struct { int32_t pitch, prev; uint32_t age; uint8_t voice, was; } role_last[NROLE];
static uint32_t shape_tick;                             /* control ticks, for how long ago that was */
static uint32_t role_at[NROLE];
#define ROLE_SECOND 8u                                  /* a role's second instrument, in unison with its first: it has the settings, */
                                                        /* and the page follows the first */
/* the instruments the song's section has its two roles on, + 1; 0: it has none for that role, or there is no song (seq.c, sg_phrase) */
static uint8_t role_song[NROLE];

static void shape_reset(void)
{
    uint32_t i;
    for (i = 0; i < NROLE; i++)
        role_last[i].was = 0, role_song[i] = 0, role_at[i] = shape_tick - 100000u;
}

/* the attack, decay and release of an operator, as time indexes, with the role's settings in them */
static uint32_t shape_attack(const fm_op_t *o, int32_t a) { return (uint32_t)cap((int32_t)o->attack + (a > 0 ? 6 : 5) * a, 0, 127); }
static int shape_decays(const fm_op_t *o) { return o->sustain < 127u && o->decay < 127u; }
static uint32_t shape_decay(const fm_op_t *o, int32_t d) { return (uint32_t)cap((shape_decays(o) ? (int32_t)o->decay : 84) + (d > 0 ? 3 : 5) * d, 30, 124); }
static uint32_t shape_sustain(const fm_op_t *o, int32_t s) { return s <= -8 ? 0u : (uint32_t)cap((int32_t)o->sustain + 6 * s, 0, 127); }

static const uint16_t SHAPE_X[17] = {16, 23, 32, 45, 64, 91, 128, 181, 256, 362, 512, 724, 1024, 1448, 2048, 2896, 4096};     /* Q8: twice for every two steps */
static const uint16_t SHAPE_SWELL[9] = {65535, 5945, 2972, 1486, 850, 486, 283, 167, 98};     /* the string's fade in, Q16 a tick: 4 ms to a quarter second */
static const uint16_t SHAPE_GLIDE[9] = {0, 2378, 1400, 850, 540, 340, 215, 136, 86};          /* what is left of a slide goes, Q16 a tick: 20 ms to half a second */
static const uint16_t SHAPE_RATE[17] = {128, 140, 152, 166, 181, 197, 215, 235, 256, 279, 304, 332, 362, 395, 431, 470, 512};   /* Q8 */

/* the role's settings on an FM voice that has the instrument's own (fm.c, voice_rates). `joined`: it goes on from the note before, so
 * its envelopes are where they are, and only where they go is set */
static void shape_fm(voice_t *o, uint32_t role, int joined)
{
    const fm_patch_t *p = o->p;
    const int32_t a = shape_of(role, SHP_ATTACK), d = shape_of(role, SHP_DECAY), s = shape_of(role, SHP_SUSTAIN), r = shape_of(role, SHP_RELEASE),
                  b = shape_of(role, SHP_BITE);
    const uint32_t car = ALG_CAR[p->alg & 7u];
    uint32_t k, x;
    if (!(a | d | s | r | b))
        return;
    for (k = 0; k < NOP; k++) {
        const fm_op_t *op = &p->op[k];
        const int edge = !(car >> k & 1u);
        x = shape_attack(op, a);
        if (edge && b < 0)
            x = (uint32_t)cap((int32_t)x - 4 * b, 0, 127);          /* the edge comes after the note */
        o->astep[k] = JT_ATTACK[x];
        if (d || s) {
            const uint32_t to = shape_sustain(op, edge ? s / 2 : s);
            o->kd[k] = JT_DECAY[rate_index((int32_t)shape_decay(op, d), op->krs, o->note)];
            o->sus[k] = to >= 127u ? ENV_ONE : to ? (uint32_t)JT_LEVEL[to] << 15 : 0u;
        }
        if (r)
            o->kr[k] = JT_DECAY[cap((int32_t)rate_index(op->release, op->krs, o->note) + 5 * r, 0, 110)];
        if (edge && b > 0) {                            /* brighter, and soon where it would have been */
            x = ((uint32_t)o->peak[k] * SHAPE_RATE[8 + b]) >> 8;
            o->peak[k] = (uint16_t)(x > 60000u ? 60000u : x);
            o->sus[k] = (o->sus[k] >> 8) * SHAPE_RATE[8 - b];
            if (!d && !shape_decays(op))
                o->kd[k] = JT_DECAY[62];
        }
    }
    o->bite = (uint8_t)(p->bite ? cap((int32_t)p->bite + 4 * b, 0, 127) : 0);
    if (!p->nz_level)
        return;
    if (s < 0)                                          /* the breath goes with it */
        o->nz_sus = s <= -8 ? 0u : (uint32_t)JT_LEVEL[cap((int32_t)p->nz_sustain + 6 * s, 0, 127)] << 15;
    o->soft = a > 0;                                    /* the breath and the bow's noise come in with the note */
    if (!joined && (a > 0 || b)) {
        o->nz_env = (uint32_t)JT_LEVEL[cap((int32_t)p->nz_level + 4 * b, 0, 127)] << 15;
        if (o->nz_env < o->nz_sus)
            o->nz_env = o->nz_sus;
    }
}
static void shape_vibrato(voice_t *o, uint32_t role)
{
    const fm_patch_t *p = o->p;
    const int32_t w = shape_of(role, SHP_VIB), q = shape_of(role, SHP_RATE);
    if (w)
        o->vib_d = (uint8_t)cap((int32_t)p->vib_depth + (w > 0 ? 6 * w : ((int32_t)p->vib_depth * w) / 8), 0, 100);
    if (q)
        o->vib_q = (uint8_t)cap(((int32_t)(p->vib_rate_q4 ? p->vib_rate_q4 : 80u) * SHAPE_RATE[q + 8]) >> 8, 8, 200);
}
static void shape_last(uint32_t v, uint32_t role, int32_t here)
{
    role_last[role].pitch = here, role_last[role].voice = (uint8_t)v, role_last[role].was = 1, role_last[role].age = voices[v].age;
    role_at[role] = shape_tick;
}

/* a note has just been started on voice v: its role's settings, and where it comes from */
static void voice_shape(uint32_t v, uint32_t who)
{
    voice_t *o = &voices[v];
    const uint32_t role = who & 7u, since = role < NROLE ? shape_tick - role_at[role] : 0u;
    const int32_t g = shape_of(role, SHP_GLIDE);
    const voice_t *last;
    int32_t here;
    if (role >= NROLE)
        return;
    last = &voices[role_last[role].voice % JE_NVOICE];
    here = (int32_t)tun_pitch(&tun_now, o->note) + o->shift;
    if (since >= 70u)                                   /* (the notes of a chord all come from the note before the chord) */
        role_last[role].prev = role_last[role].pitch;
    if (g > 0) {                                        /* from the note before, if it was only just there; the backing from a tone under */
        const int32_t from = role == ROLE_BACKING ? -10923
                             : role_last[role].was && (since < 700u || (last->on && last->age == role_last[role].age)) ? role_last[role].prev - here : 0;
        o->join = cap(from, -131072, 131072);
        o->join_k = SHAPE_GLIDE[g];
    }
    if (!(who & ROLE_SECOND))
        shape_last(v, role, here);
    shape_vibrato(o, role);
    if (o->p->string) {
        const int32_t a = shape_of(role, SHP_ATTACK), d = shape_of(role, SHP_DECAY), r = shape_of(role, SHP_RELEASE), b = shape_of(role, SHP_BITE);
        string_t *t = &strs[v];
        if (a > 0) {
            o->fade = 0, o->fade_k = SHAPE_SWELL[a];
            t->exb = (t->exb * (14 - a)) / 14;
        } else if (a < 0) {
            t->exb = cap((t->exb * (8 - a)) >> 3, 40, 1024);
        }
        if (d)
            t->ring = SHAPE_X[8 - (d < 0 ? (5 * d) / 8 : d)];           /* the loss: less of it rings longer */
        if (r)
            t->stop = cap((int32_t)(((uint32_t)STRINGS[o->p->string - 1u].damp * SHAPE_X[8 - (r < 0 ? r / 2 : r)]) >> 8), 200, 130000);
        if (b) {
            t->exb = cap((t->exb * SHAPE_RATE[8 + b]) >> 8, 40, 1024);
            t->exgain = (t->exgain * (24 + b)) / 24;
        }
        return;
    }
    shape_fm(o, role, 0);
}

/* the same voice has taken the melody's next note (fm.c, voice_join) with the instrument's own ways: the role's again, as they are now,
 * and how far and how fast it slides */
static void voice_slides(uint32_t v, uint32_t who)
{
    voice_t *o = &voices[v];
    const uint32_t role = who & 7u;
    const int32_t g = shape_of(role, SHP_GLIDE);
    if (role >= NROLE)
        return;
    shape_vibrato(o, role);
    shape_fm(o, role, 1);
    if (g > 0)
        o->fast = 0, o->join_k = (uint16_t)(((uint32_t)o->p->glide * SHAPE_RATE[8 - g]) >> 9);
    else if (g <= -8)
        o->join = 0;
    else if (g < 0)
        o->fast = 1, o->join_k = (uint16_t)cap((int32_t)(((uint32_t)o->p->glide * SHAPE_RATE[8 - g]) >> 8), 1, 12000);
    if (!(who & ROLE_SECOND))
        shape_last(v, role, (int32_t)tun_pitch(&tun_now, o->note) + o->shift);
}

/* ---- what the page draws (ui/shape.c) */
/* where the role's last note is on its way: 0 nothing sounds, else 1 + the part (attack, decay, held, release); how far through
 * it, 0 to 255; its pitch against its note, in cents; and its age in ms */
uint32_t eng_shape_now(uint32_t role, uint32_t *at, int32_t *cents, uint32_t *ms)
{
    const uint32_t v = role < NROLE ? role_last[role].voice : 0u;
    const voice_t *o = &voices[v % JE_NVOICE];
    uint32_t e;
    *at = *ms = 0, *cents = 0;
    if (role >= NROLE || !role_last[role].was || !o->on || o->age != role_last[role].age)
        return 0;
    *cents = ((o->join + o->vib) * 75) >> 12;           /* x 1200 / 65536 */
    *ms = (o->ticks * 93u) >> 8;
    if (o->p->string) {
        const string_t *t = &strs[v];
        const uint32_t top = t->top > 256u ? t->top >> 8 : 1u, now = t->loud >> 8;
        if (o->fade < 65535u) {
            *at = o->fade >> 8;
            return 1;
        }
        e = now >= top ? 255u : (now * 255u) / top;
        *at = o->gate ? 255u - e : t->left ? 255u - ((now >= t->left ? 255u : (now * 255u) / t->left)) : 255u;
        return o->gate ? 2u : 4u;
    }
    e = o->env[NOP - 1] >> 22;                          /* the last operator is always heard */
    if (o->bow || o->stage[NOP - 1] == ST_ATTACK) {
        *at = e > 255u ? 255u : e;
        return 1;
    }
    if (o->stage[NOP - 1] == ST_DECAY) {
        const uint32_t to = o->sus[NOP - 1] >> 22;
        *at = to >= 255u ? 255u : e <= to ? 255u : ((256u - e) * 255u) / (256u - to);
        return 2;
    }
    if (o->gate) {
        *at = (o->ticks * 255u) / (o->ticks + 2000u);
        return 3;
    }
    {
        const uint32_t from = (o->sus[NOP - 1] >> 22) + 1u;
        *at = e >= from ? 0u : 255u - (e * 255u) / from;
        return 4;
    }
}

/* the instrument a role is played on: in a song the one that plays it in this section (the interlude's leader is not always who answers
 * the verse), else the one that will */
static uint32_t role_patch(uint32_t role)
{
    const int32_t s = ep[EP_SONG_SINGER], a = ep[EP_SONG_ANSWER], b = ep[EP_BACK_VOICE];
    const uint32_t who = s > 0 && s <= (int32_t)JE_NPATCH ? (uint32_t)s - 1u : live_patch;
    if (role < NROLE && role_song[role])
        return role_song[role] - 1u;
    if (role == ROLE_MELODY)
        return who;
    if (role == ROLE_ANSWER)
        return a > 0 && a <= (int32_t)JE_NPATCH ? (uint32_t)a - 1u : who == 1u ? 3u : 1u;        /* (seq.c's: the qanun, or the violin) */
    if (role == ROLE_BACKING)
        return b > 0 && b <= (int32_t)JE_NPATCH ? (uint32_t)b - 1u : live_patch == 0u ? 1u : 0u;
    return live_patch;
}
uint32_t eng_role_patch(uint32_t role) { return role_patch(role); }
int eng_role_plucked(uint32_t role) { return PATCHES[role_patch(role)].string != 0u; }

/* the curve: the widths of the attack, the decay and the release, and the height it is held at, 0 to 100 */
void eng_shape_curve(uint32_t role, int natural, uint8_t *c)
{
    const fm_patch_t *p = &PATCHES[role_patch(role)];
    const fm_op_t *o = &p->op[NOP - 1];
    const int32_t a = natural ? 0 : shape_of(role, SHP_ATTACK), d = natural ? 0 : shape_of(role, SHP_DECAY), s = natural ? 0 : shape_of(role, SHP_SUSTAIN),
                  r = natural ? 0 : shape_of(role, SHP_RELEASE);
    if (p->string) {
        c[0] = (uint8_t)(a > 0 ? 8 + 11 * a : a < 0 ? 2 : 5);
        c[1] = (uint8_t)(52 + 6 * d);
        c[2] = 0;
        c[3] = (uint8_t)(26 + (r > 0 ? 9 : 3) * r);
        return;
    }
    c[0] = (uint8_t)((shape_attack(o, a) * 100u) >> 7);
    c[2] = (uint8_t)(shape_sustain(o, s) < 63u ? 0u : ((shape_sustain(o, s) - 63u) * 100u) >> 6);
    c[1] = (uint8_t)(c[2] >= 99u ? 0u : ((shape_decay(o, d) - 30u) * 100u) >> 7);
    c[3] = (uint8_t)((uint32_t)(cap((int32_t)o->release + 5 * r, 0, 110) * 100) >> 7);
}
/* the motion: a slide's length in ms, the vibrato's depth in cents, its speed in sixteenths of a Hz, and when it begins, in ms */
void eng_shape_motion(uint32_t role, int natural, uint16_t *c)
{
    const fm_patch_t *p = &PATCHES[role_patch(role)];
    const int32_t g = natural ? 0 : shape_of(role, SHP_GLIDE), w = natural ? 0 : shape_of(role, SHP_VIB), q = natural ? 0 : shape_of(role, SHP_RATE);
    const int joined = p->glide && (role == ROLE_MELODY || role == ROLE_ANSWER);
    const uint32_t k = joined ? g <= -8 ? 0u : ((uint32_t)p->glide * SHAPE_RATE[8 - g]) >> (g > 0 ? 9 : 8) : g > 0 ? SHAPE_GLIDE[g] : 0u;
    c[0] = (uint16_t)(k ? 45000u / k : 0u);
    c[1] = (uint16_t)cap((int32_t)p->vib_depth + (w > 0 ? 6 * w : ((int32_t)p->vib_depth * w) / 8), 0, 100);
    c[2] = (uint16_t)(((uint32_t)(p->vib_rate_q4 ? p->vib_rate_q4 : 80u) * SHAPE_RATE[q + 8]) >> 8);
    c[3] = (uint16_t)(p->vib_delay * 10u);
}
