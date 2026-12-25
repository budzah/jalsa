/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* The FM voice: four sine operators, eight algorithms, feedback on operator 1, an envelope and a level per operator,
 * key scaling, one pitch envelope, vibrato, and a filtered-noise source for breath and pick. Written for this
 * project; fixed point. Part of engine.c's build.
 *
 * The eight algorithms (operators numbered 1 to 4, -> is "modulates", + is "mixed"):
 *   0  1 -> 2 -> 3 -> 4            4  (1 -> 2) + (3 -> 4)
 *   1  (1 + 2) -> 3 -> 4           5  1 -> 2, 1 -> 3, 1 -> 4
 *   2  (1 + (2 -> 3)) -> 4         6  (1 -> 2) + 3 + 4
 *   3  ((1 -> 2) + 3) -> 4         7  1 + 2 + 3 + 4
 *
 * Envelopes and pitch move once a control tick (JT_CTRL samples, 0.36 ms); amplitudes glide between ticks.
 *
 * The FM-1's processor now and then faults on a 32 x 32 -> 64-bit multiply with a load beside it
 * (base/bsp/docs/CPU.md). So every 64-bit product here is made in a helper of its own that is never inlined and
 * uses the product at once, the sample loop multiplies 32 bits only, and nothing divides by a constant (the
 * compiler would make that a 64-bit multiply). The build lists any function that slips: tools/build.py's note on
 * "64-bit multiplies inlined beside loads" must stay empty. */

#if defined(__GNUC__) || defined(__clang__)
#define JE_NOINLINE __attribute__((noinline))
#else
#define JE_NOINLINE
#endif
static JE_NOINLINE uint32_t mulu16(uint32_t a, uint32_t k) { return (uint32_t)(((uint64_t)a * k) >> 16); }
static JE_NOINLINE uint32_t mulu22(uint32_t a, uint32_t b) { return (uint32_t)(((uint64_t)a * b) >> 22); }
static JE_NOINLINE int32_t muls20(int32_t a, int32_t b) { return (int32_t)(((int64_t)a * b) >> 20); }

#define NOP 4
#define MODSH 18                /* an operator at full level bends the next one's phase by 4 pi */
#define ENV_ONE (1u << 30)
enum { ST_OFF, ST_ATTACK, ST_DECAY, ST_HOLD, ST_RELEASE };

static const uint8_t ALG_MA[8][NOP] = {{4, 0, 1, 2}, {4, 4, 0, 2}, {4, 4, 1, 0}, {4, 0, 4, 1},
                                       {4, 0, 4, 2}, {4, 0, 0, 0}, {4, 0, 4, 4}, {4, 4, 4, 4}};
static const uint8_t ALG_MB[8][NOP] = {{4, 4, 4, 4}, {4, 4, 1, 4}, {4, 4, 4, 2}, {4, 4, 4, 2},
                                       {4, 4, 4, 4}, {4, 4, 4, 4}, {4, 4, 4, 4}, {4, 4, 4, 4}};
static const uint8_t ALG_CAR[8] = {0x8, 0x8, 0x8, 0x8, 0xA, 0xE, 0xE, 0xF};   /* bit k: operator k+1 is heard */

typedef struct {
    uint32_t phase[NOP], inc[NOP];
    int32_t pofs[NOP];                    /* the operator's ratio and detune as a pitch offset, 1/65536 octave */
    int32_t amp[NOP], damp[NOP];          /* Q23, and its step a sample */
    uint32_t env[NOP], sus[NOP];          /* Q30 */
    uint32_t astep[NOP], kd[NOP], kh[NOP], kr[NOP];
    uint16_t peak[NOP];                   /* Q15: the operator's amplitude at the top of its envelope */
    uint8_t stage[NOP];
    int32_t fbp[2];                       /* operator 1's last two outputs, for its feedback */
    int32_t penv;                         /* pitch envelope now, cents x 256 */
    uint32_t vib_ph, ticks;
    uint32_t nz_env, nz_sus;              /* Q30 */
    int32_t nz_lp, nz_amp, nz_damp;       /* the noise filter's state; its amplitude, Q23 */
    uint32_t rng, rng0;                   /* the noise's; the drift's */
    uint32_t age;                         /* when the note started: the oldest is stolen */
    const fm_patch_t *p;
    int32_t ofs;                          /* the voice's pitch moved by this much now: the bend, an ornament (1/65536 octave) */
    int32_t shift;                        /* where the instrument sounds against the keys: whole octaves */
    int32_t slide, swing;                 /* an ornament's own move, and where a trill is going */
    uint16_t orn_t;                       /* ticks to its next step */
    int16_t note, src;                    /* src: the live note a layer's voice belongs to */
    uint8_t vel, gate, on, orn;
    int32_t join, vib;                    /* what is left of the slide from the note before; the vibrato now (1/65536 octave) */
    int32_t dr[2], drs[2];                /* the pitch's own wandering, cents x 256: one for each half of the operators; its step */
    uint16_t dr_t;                        /* ticks to where it turns */
    uint16_t bow_k;                       /* how fast a changing bow lets go, Q16 a tick */
    uint8_t vib_d, vib_q;                 /* the vibrato's depth in cents and its speed, Hz x 16: the instrument's, or shape.c's */
    uint8_t bite;                         /* the noise a joined note begins with, 0..127 */
    uint8_t soft;                         /* the noise comes in with the note */
    uint16_t join_k, fade_k;              /* how fast a slide arrives, Q16 a tick; how fast a string swells in */
    uint32_t fade;                        /* the string's own gain while it swells, 0 .. 65535 */
    uint8_t bow, fast;                    /* ticks left of it; this slide is a quick one */
    uint16_t vg_q4;                       /* the voice's gain into the mix */
} voice_t;

static uint32_t rate_index(int32_t i, int32_t krs, int32_t note)   /* higher notes run their envelopes faster */
{
    if (i >= 127)
        return 127u;
    i -= (krs * (note - 62) * 5461) >> 16;       /* a twelfth, without a division */
    return (uint32_t)(i < 0 ? 0 : i > 126 ? 126 : i);
}

/* how loud each operator is for this note and touch */
static void voice_peaks(voice_t *v, const fm_patch_t *p, int32_t note)
{
    uint32_t k;
    for (k = 0; k < NOP; k++) {
        const fm_op_t *o = &p->op[k];
        int32_t lv = (int32_t)o->level + (o->level ? (o->kls * (note - 62) * 7282) >> 16 : 0);   /* a ninth */
        uint32_t scale = 256u - (((uint32_t)o->vel * (127u - v->vel) * 18872u) >> 16);            /* x 256 / 889 */
        lv = lv < 0 ? 0 : lv > 127 ? 127 : lv;
        v->peak[k] = (uint16_t)((JT_LEVEL[lv] * scale) >> 8);
    }
}

/* how its operators, its noise and its vibrato move: the instrument's own, before a role's settings (shape.c) */
static void voice_rates(voice_t *v, const fm_patch_t *p, int32_t note)
{
    uint32_t k;
    v->vib_d = p->vib_depth, v->vib_q = p->vib_rate_q4;
    v->join_k = p->glide;
    v->bite = p->bite;
    v->soft = 0;
    for (k = 0; k < NOP; k++) {
        const fm_op_t *o = &p->op[k];
        v->astep[k] = JT_ATTACK[o->attack > 127u ? 127u : o->attack];
        v->kd[k] = JT_DECAY[rate_index(o->decay, o->krs, note)];
        v->kh[k] = JT_DECAY[rate_index(o->hold, o->krs, note)];
        v->kr[k] = JT_DECAY[rate_index(o->release, o->krs, note)];
        v->sus[k] = (uint32_t)JT_LEVEL[o->sustain > 127u ? 127u : o->sustain] << 15;   /* Q15 -> Q30 */
        if (o->sustain >= 127u)
            v->sus[k] = ENV_ONE;
    }
    v->nz_sus = (uint32_t)JT_LEVEL[p->nz_sustain > 127u ? 127u : p->nz_sustain] << 15;
}

static void voice_start(voice_t *v, const fm_patch_t *p, int32_t note, uint32_t vel, uint32_t age)
{
    uint32_t k;
    uint32_t seed = v->rng;
    for (k = 0; k < sizeof *v; k++)
        ((uint8_t *)v)[k] = 0;
    v->p = p;
    v->note = (int16_t)note;
    v->vel = (uint8_t)(vel > 127u ? 127u : vel);
    v->gate = 1;
    v->on = 1;
    v->age = age;
    v->rng = seed * 1664525u + 1013904223u + (uint32_t)note;
    v->rng0 = v->rng ^ (v->rng >> 13);
    v->fade = 65535u;
    v->vg_q4 = (uint16_t)(((p->string ? 256u : 733u) * p->gain_q12) >> 12);   /* one carrier at full level lands near -15 dBFS */
    v->penv = (int32_t)p->penv_cents * 256;
    voice_peaks(v, p, note);
    voice_rates(v, p, note);
    for (k = 0; k < NOP; k++) {
        v->pofs[k] = p->op[k].ratio_oct + (((int32_t)p->op[k].detune * 3579139) >> 16);
        v->stage[k] = ST_ATTACK;
    }
    v->nz_env = (uint32_t)JT_LEVEL[p->nz_level > 127u ? 127u : p->nz_level] << 15;
    if (v->nz_sus > v->nz_env)
        v->nz_sus = v->nz_env;
}

static void voice_release(voice_t *v)
{
    uint32_t k;
    v->gate = 0;
    for (k = 0; k < NOP; k++)
        if (v->stage[k] != ST_OFF)
            v->stage[k] = ST_RELEASE;
}

/* A bowed or blown melody goes on: the same voice takes the next note, `from` away in pitch. The pitch slides there, the bow
 * eases for a moment and bites again; the sound never starts from silence. On recordings of violins played the Arab way the
 * sound falls 1 to 3 dB between two notes and a slide takes 40 to 70 ms (docs/SOUND.md). The same note again is a new bow:
 * it eases further, or it would not be heard. */
static void voice_join(voice_t *v, int32_t note, uint32_t vel, int32_t from, uint32_t age)
{
    const int again = v->note == note;
    v->vel = (uint8_t)(vel > 127u ? 127u : vel);
    v->note = (int16_t)note;
    v->age = age;
    v->gate = 1;
    v->join = from + v->join + v->vib;                     /* (from wherever the pitch was at this moment, vibrato and all) */
    v->ticks = 0;
    v->vib = 0;
    v->rng = v->rng * 1664525u + 1013904223u;
    v->fast = (uint8_t)(v->rng >> 30 != 0u);               /* one note in four is reached by a slide that is heard */
    voice_peaks(v, v->p, note);
    voice_rates(v, v->p, note);                            /* (its role may have been changed since the last note) */
    v->bow = 14;                                           /* 5 ms */
    v->bow_k = again ? 61000u : 64200u;                    /* -9 dB, -2.5 dB */
}

static int32_t fm_bend;                   /* every live voice's pitch moved by this much, 1/65536 octave (the engine's bend) */

/* What moves a note's pitch by itself, one control tick of it: the vibrato, the hand's own unsteadiness, and what is left of the
 * slide from the note before. The drift is each half of the operators' own (v->dr); the rest comes back, in 1/65536 octave. */
static int32_t voice_moves(voice_t *v)
{
    const fm_patch_t *p = v->p;
    uint32_t k;
    if (v->vib_d) {
        uint32_t wait = ((uint32_t)p->vib_delay * (JE_SR / 100u)) >> 4;          /* x 10 ms, in ticks of 16 samples */
        uint32_t gone = v->ticks <= wait ? 0u : v->ticks - wait;
        uint32_t fade = gone >= 414u ? 256u : (gone * 40527u) >> 16;              /* in over 150 ms: x 256 / 414 */
        uint32_t ph = v->vib_ph >> 16;                                        /* a triangle, -32768 .. 32767 */
        int32_t tri = (int32_t)(ph < 32768u ? ph * 2u : (65535u - ph) * 2u) - 32768;
        if (fade > 256u)
            fade = 256u;
        v->vib = ((((tri * (int32_t)v->vib_d * (int32_t)fade) >> 15) * 13981) >> 16);   /* cents x 256, then octaves */
        v->vib_ph += (uint32_t)v->vib_q * (p->drift ? 92000u + (v->rng0 & 0x2FFFu) : 97392u);   /* Hz/16 x 2^32 x tick; a bow is never quite even */
    }
    /* what no hand holds still: every sixteenth of a second or so another small way off, and straight on towards it */
    if (p->drift) {
        if (!v->dr_t) {
            v->dr_t = 176;
            for (k = 0; k < 2u; k++) {
                int32_t to;
                v->rng0 = v->rng0 * 1664525u + 1013904223u;
                to = (((int32_t)(v->rng0 >> 16) - 32768) * (int32_t)p->drift) >> 7;        /* cents x 256 */
                v->drs[k] = ((to - v->dr[k]) * 93) >> 6;                                   /* / 176, x 256 */
            }
        }
        v->dr_t--;
        v->dr[0] += v->drs[0] >> 8, v->dr[1] += v->drs[1] >> 8;
    }
    if (v->join) {
        const int32_t by = (v->join >> 2) * (int32_t)(v->join_k * (v->fast ? 3u : 1u)) >> 14;
        v->join -= by ? by : v->join > 0 ? 1 : -1;
    }
    v->ticks++;
    return v->join + v->vib;
}

/* One control tick of one voice, added into mix[JT_CTRL]. */
static void voice_tick(voice_t *v, const tuning_t *tun, int32_t *mix)
{
    const fm_patch_t *p = v->p;
    const uint8_t *ma = ALG_MA[p->alg & 7u], *mb = ALG_MB[p->alg & 7u];
    uint32_t car = ALG_CAR[p->alg & 7u], k, s, alive = 0;
    uint32_t c[NOP];
    int32_t pitch = (int32_t)tun_pitch(tun, v->note) + ((v->penv * 13981) >> 16) + v->ofs;   /* cents x 256 -> 1/65536 octave */
    int32_t f1 = v->fbp[0], f2 = v->fbp[1];
    const uint32_t fbs = 8u - (p->fb & 7u);          /* feedback 7 is the mean of the last two outputs, 1 is 1/64 of it */

    /* pitch: the envelope falls to nothing, the vibrato fades in after its delay */
    v->penv = (v->penv * (int32_t)(JT_DECAY[p->penv_time > 127u ? 127u : p->penv_time] >> 1)) >> 15;   /* 32 bits: under 2^31 */
    pitch += voice_moves(v);
    if (v->bow && !--v->bow)
        for (k = 0; k < NOP; k++)
            v->stage[k] = ST_ATTACK;

    for (k = 0; k < NOP; k++) {
        int32_t op_pitch = pitch + v->pofs[k] + ((v->dr[k >> 1] * 13981) >> 16);
        uint32_t inc = tun_inc(op_pitch < 0 ? 0u : (uint32_t)op_pitch);
        uint32_t env = v->env[k];
        int32_t target;
        if (v->bow)
            env = mulu16(env, v->bow_k);
        else switch (v->stage[k]) {
        case ST_ATTACK:
            env += v->astep[k];
            if (env >= ENV_ONE) {
                env = ENV_ONE;
                v->stage[k] = ST_DECAY;
            }
            break;
        case ST_DECAY:
            if (env > v->sus[k])
                env = v->sus[k] + mulu16(env - v->sus[k], v->kd[k]);
            if (env <= v->sus[k] + (ENV_ONE >> 12)) {
                v->stage[k] = ST_HOLD;
            }
            break;
        case ST_HOLD:
            env = mulu16(env, v->kh[k]);
            break;
        case ST_RELEASE:
            env = mulu16(env, v->kr[k]);
            if (env < 4096u) {
                env = 0;
                v->stage[k] = ST_OFF;
            }
            break;
        default:
            env = 0;
            break;
        }
        v->env[k] = env;
        v->inc[k] = inc < 0x80000000u ? inc : 0u;
        target = inc < 0x80000000u ? (int32_t)mulu22(env, v->peak[k]) : 0;        /* past Nyquist: silent */
        v->damp[k] = (target - v->amp[k]) / (int32_t)JT_CTRL;
        c[k] = car >> k & 1u ? k : 4u;
        if ((car >> k & 1u) && (v->stage[k] != ST_OFF || v->amp[k] > 256))
            alive = 1;
    }

    /* the noise: falls to its sustain while the key is down, then goes with the release */
    if (p->nz_level) {
        int32_t target;
        if (v->bow == 1u && v->bite && v->nz_env < (uint32_t)JT_LEVEL[v->bite & 127u] << 15)
            v->nz_env = (uint32_t)JT_LEVEL[v->bite & 127u] << 15;
        if (v->gate)
            v->nz_env = v->nz_sus + mulu16(v->nz_env > v->nz_sus ? v->nz_env - v->nz_sus : 0u,
                                           JT_DECAY[p->nz_decay > 127u ? 127u : p->nz_decay]);
        else
            v->nz_env = mulu16(v->nz_env, v->kr[NOP - 1]);
        target = (int32_t)(v->nz_env >> 7);                                   /* Q30 -> Q23 */
        if (v->soft)
            target = (target >> 8) * (int32_t)(v->env[NOP - 1] >> 22);
        v->nz_damp = (target - v->nz_amp) / (int32_t)JT_CTRL;
        if (v->nz_env > 65536u)
            alive = 1;
    }

    for (s = 0; s < JT_CTRL; s++) {
        int32_t o[NOP + 1], out;
        o[4] = 0;
        for (k = 0; k < NOP; k++) {
            int32_t m = k ? o[ma[k]] + o[mb[k]] : p->fb ? (f1 + f2) >> fbs : 0;
            uint32_t ph = v->phase[k] + ((uint32_t)m << MODSH);
            uint32_t i = ph >> 22;
            int32_t a = JT_SINE[i];
            int32_t sv = a + (((JT_SINE[i + 1u] - a) * (int32_t)((ph >> 6) & 0xFFFFu)) >> 16);
            v->amp[k] += v->damp[k];
            o[k] = (sv * (v->amp[k] >> 8)) >> 15;
            v->phase[k] += v->inc[k];
        }
        f2 = f1;
        f1 = o[0];
        out = o[c[0]] + o[c[1]] + o[c[2]] + o[c[3]];
        if (p->nz_level) {
            int32_t nz;
            v->rng = v->rng * 1664525u + 1013904223u;
            nz = (int32_t)(v->rng >> 16) - 32768;
            v->nz_lp += ((nz - v->nz_lp) * (int32_t)p->nz_colour) >> 8;
            v->nz_amp += v->nz_damp;
            out += (v->nz_lp * (v->nz_amp >> 8)) >> 15;
        }
        mix[s] += (out * (int32_t)v->vg_q4) >> 4;
    }
    v->fbp[0] = f1;
    v->fbp[1] = f2;
    if (!v->gate && !alive)
        v->on = 0;
}
