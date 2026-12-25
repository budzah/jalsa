/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* The tuning core. Part of engine.c's build.
 *
 * Nothing here divides or takes a remainder by a constant: the compiler turns those into 64-bit multiplies, and the
 * FM-1's processor now and then faults on a 64-bit multiply beside a load (base/bsp/docs/CPU.md). Pitch classes come
 * from a table or a short subtraction, and pitch is counted in 1/65536 of an octave, so an octave is a shift. */

static uint32_t pc_wrap(uint32_t x)      /* a small number onto the twelve pitch classes */
{
    while (x >= 12u)
        x -= 12u;
    return x;
}

static int32_t note_clamp(int32_t note) { return note < 0 ? 0 : note > 127 ? 127 : note; }

void tun_default(tuning_t *t)
{
    t->depth = TUN_DEPTH_DEFAULT;
    t->master = 0;
    tun_set_maqam(t, MQ_BAYATI, 2u);
}

/* A maqam fills the offsets from its tonic: each lowered position becomes a lowered pitch class. Manual flips are
 * gone after it. */
void tun_set_maqam(tuning_t *t, uint32_t maqam, uint32_t tonic)
{
    const maqam_t *m;
    uint32_t s;
    if (maqam >= JE_NMAQAM)
        maqam = 0;
    m = &MAQAMAT[maqam];
    t->maqam = (uint8_t)maqam;
    t->tonic = (uint8_t)pc_wrap(tonic & 0xFFu);
    t->low = 0;
    for (s = 0; s < 12u; s++)
        t->cents[s] = 0;
    for (s = 0; s < 12u; s++)
        if (m->low >> s & 1u) {
            uint32_t pc = pc_wrap(t->tonic + s);
            t->low |= (uint16_t)(1u << pc);
            t->cents[pc] = m->cents[s];
        }
}

void tun_flip(tuning_t *t, uint32_t pc)
{
    pc = pc_wrap(pc & 0xFFu);
    t->low ^= (uint16_t)(1u << pc);
    t->cents[pc] = 0;                    /* a note flipped by hand takes the depth, not a maqam's own value */
}

void tun_set_depth(tuning_t *t, int32_t cents)
{
    t->depth = (int8_t)(cents < TUN_DEPTH_MIN ? TUN_DEPTH_MIN : cents > TUN_DEPTH_MAX ? TUN_DEPTH_MAX : cents);
}

void tun_set_master(tuning_t *t, int32_t cents)
{
    t->master = (int8_t)(cents < -TUN_MASTER_MAX ? -TUN_MASTER_MAX : cents > TUN_MASTER_MAX ? TUN_MASTER_MAX : cents);
}

int32_t tun_offset(const tuning_t *t, uint32_t pc)
{
    pc = pc_wrap(pc & 0xFFu);
    if (!(t->low >> pc & 1u))
        return 0;
    return t->cents[pc] ? t->cents[pc] : t->depth;
}

int32_t tun_cents(const tuning_t *t, int32_t note)
{
    note = note_clamp(note);
    return note * 100 + tun_offset(t, JT_NOTE_PC[note]) + t->master;
}

/* Cents to 1/65536 octave: x 65536 / 1200, as a multiply and a shift (good for a few hundred cents either way). */
static int32_t cents_to_oct(int32_t cents) { return (cents * 3579139) >> 16; }

/* A MIDI note's pitch through the tuning, in 1/65536 octave above note 0. */
uint32_t tun_pitch(const tuning_t *t, int32_t note)
{
    int32_t p;
    note = note_clamp(note);
    p = (int32_t)JT_NOTE_OCT[note] + cents_to_oct(tun_offset(t, JT_NOTE_PC[note]) + t->master);
    return p < 0 ? 0u : (uint32_t)p;
}

/* Pitch to a phase increment. The octave is split in 128 steps with a line between them, within 0.03 cents of the
 * exact value; the octave itself is a shift.
 *
 * The range runs through Nyquist and past it: a note's operators reach far above the note (the bell's modulator
 * is 14 times its pitch), and each one sounds until it passes half the sample rate, where the caller silences it.
 * The table's octave starts at MIDI 120 (8.4 kHz); the octave above it holds Nyquist, and its increments still fit
 * 32 bits. Anything higher answers 0xFFFFFFFF, which is past Nyquist too. */
uint32_t tun_inc(uint32_t pitch)
{
    uint32_t oct = pitch >> 16, x = pitch & 0xFFFFu, i = x >> 9, f = (x >> 1) & 255u;
    uint32_t a = JT_EXP2[i], b = JT_EXP2[i + 1u];
    uint32_t v = a + (((b - a) * f) >> 8);       /* (b - a) is under 2^24: the product fits 32 bits */
    if (oct > 11u)
        return 0xFFFFFFFFu;
    if (oct == 11u)
        return v << 1;                   /* MIDI 132 to 144, 16.7 to 33.5 kHz: v is under 2^31 */
    return v >> (10u - oct);
}

uint32_t tun_scale_mask(const tuning_t *t)
{
    const maqam_t *m = &MAQAMAT[t->maqam < JE_NMAQAM ? t->maqam : 0];
    uint32_t mask = 0, k;
    for (k = 0; k < 7u; k++)
        mask |= 1u << pc_wrap((uint32_t)t->tonic + m->semis[k]);
    return mask;
}

/* The maqam's next note below or above a played note, for the grace note and the trill. A played note outside the
 * maqam gets its nearest maqam note in that direction. Never more than a fourth away (the widest gap is three). */
int32_t tun_neighbour(const tuning_t *t, int32_t note, int32_t dir)
{
    uint32_t mask = tun_scale_mask(t);
    int32_t n = note, k;
    for (k = 0; k < 5; k++) {
        n += dir < 0 ? -1 : 1;
        if (n < 0 || n > 127)
            break;
        if (mask >> JT_NOTE_PC[n] & 1u)
            return n;
    }
    return note;
}
