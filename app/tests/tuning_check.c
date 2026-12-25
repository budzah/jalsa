/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* The tuning core, checked on its own (run_tests.sh builds and runs this; no hardware, no simulator).
 *   - every maqam on all twelve tonics lowers exactly the pitch classes its table says, by the depth
 *   - every note's phase increment is within 0.05 cents of the exact value, with the master tune at -50, 0 and +50
 *     and the depth at its ends (1 cent is allowed for the whole path; test fm_check measures the sound)
 *   - a flip changes exactly one pitch class, and a maqam's own cents value is used where the table gives one
 *   - the neighbours the grace note and the trill use are the maqam's own notes */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../engine/engine.c"

static int fails, checks;
#define OK(cond, ...) do { checks++; if (!(cond)) { fails++; printf("FAIL " __VA_ARGS__); printf("\n"); } } while (0)

static double cents_of_inc(uint32_t inc)
{
    double hz = (double)inc / 4294967296.0 * JE_SR;
    return 1200.0 * log2(hz / 440.0) + 6900.0;
}

int main(void)
{
    tuning_t t;
    uint32_t m, tonic, pc, k;
    int32_t note, master;
    double worst = 0.0;

    /* 1. the table, on every tonic */
    for (m = 0; m < JE_NMAQAM; m++)
        for (tonic = 0; tonic < 12u; tonic++) {
            uint32_t want = 0;
            tun_default(&t);
            tun_set_maqam(&t, m, tonic);
            for (k = 0; k < 12u; k++)
                if (MAQAMAT[m].low >> k & 1u)
                    want |= 1u << ((tonic + k) % 12u);
            OK(t.low == want, "%s on tonic %u: lowered mask %03x, the table says %03x", MAQAM_LATIN[m], tonic, t.low, want);
            for (k = 0; k < 7u; k++) {             /* each degree above the tonic, in cents */
                uint32_t s = MAQAMAT[m].semis[k];
                int32_t tn = 60 + (int32_t)tonic, got = tun_cents(&t, tn + (int32_t)s) - tn * 100;
                int32_t exp = (int32_t)s * 100 + ((MAQAMAT[m].low >> s & 1u) ? TUN_DEPTH_DEFAULT : 0);
                OK(got == exp, "%s on tonic %u: degree %u is %d cents above the tonic's semitone, expected %d",
                   MAQAM_LATIN[m], tonic, k + 1u, got, exp);
            }
            for (pc = 0; pc < 12u; pc++)           /* and nothing else moved */
                OK(tun_offset(&t, pc) == ((want >> pc & 1u) ? TUN_DEPTH_DEFAULT : 0), "%s on tonic %u: pitch class %u offset %d",
                   MAQAM_LATIN[m], tonic, pc, tun_offset(&t, pc));
        }

    /* some examples */
    tun_default(&t);
    OK(t.maqam == MQ_BAYATI && t.tonic == 2u, "default is Bayati on D");
    OK(tun_cents(&t, 64) - tun_cents(&t, 62) == 150, "Bayati's second is 1.5 semitones above the tonic");
    tun_set_maqam(&t, MQ_SIKAH, 4u);
    OK(tun_cents(&t, 64) == 6400 - 50, "Sikah on E: the tonic itself sounds E half-flat");
    OK(tun_offset(&t, 11u) == -50, "Sikah on E: B is half-flat");
    tun_set_maqam(&t, MQ_RAST, 0u);
    OK(tun_offset(&t, 4u) == -50 && tun_offset(&t, 11u) == -50 && t.low == ((1u << 4) | (1u << 11)),
       "Rast on C lowers E and B only");

    /* 2. pitch to phase increment, everywhere the instrument can reach */
    for (master = -50; master <= 50; master += 50) {
        int32_t depth;
        for (depth = TUN_DEPTH_MIN; depth <= TUN_DEPTH_MAX; depth += 20) {
            tun_default(&t);
            tun_set_master(&t, master);
            tun_set_depth(&t, depth);
            for (m = 0; m < JE_NMAQAM; m++) {
                tun_set_maqam(&t, m, 2u);
                for (note = 12; note <= 120; note++) {
                    int32_t c = tun_cents(&t, note);
                    double err = fabs(cents_of_inc(tun_inc(tun_pitch(&t, note))) - (double)c);
                    if (err > worst)
                        worst = err;
                    OK(err < 0.05, "note %d, %s, master %d, depth %d: %.4f cents off", note, MAQAM_LATIN[m], master, depth, err);
                }
            }
        }
    }
    for (k = 0; k < 65536u * 9u; k += 257u) {      /* every place in between too: bends and vibrato pass through here */
        uint32_t q = (2u << 16) + k;
        double err = fabs(cents_of_inc(tun_inc(q)) - q * 1200.0 / 65536.0);
        OK(err < 0.05, "pitch %u/65536 octave: %.4f cents off", q, err);
        if (err > worst)
            worst = err;
    }
    /* above the table's octave, through Nyquist: a note's operators sound up to half the sample rate (the bell's
     * modulator is 14 times its note), and past it the increment says so by reaching 2^31 */
    for (k = 0; k < 65536u * 2u; k += 61u) {
        uint32_t q = (11u << 16) + k, inc = tun_inc(q);
        double hz = 440.0 * pow(2.0, (q * 12.0 / 65536.0 - 69.0) / 12.0);
        if (hz < JE_SR / 2.0 - 1.0) {
            double err = fabs(cents_of_inc(inc) - q * 1200.0 / 65536.0);
            OK(inc < 0x80000000u && err < 0.05, "pitch %u/65536 octave (%.0f Hz, under Nyquist): %.4f cents off", q, hz, err);
            if (err > worst)
                worst = err;
        } else if (hz > JE_SR / 2.0 + 1.0)
            OK(inc >= 0x80000000u, "pitch %u/65536 octave (%.0f Hz) is past Nyquist and must say so", q, hz);
    }
    OK(tun_inc(13u << 16) == 0xFFFFFFFFu && tun_inc(0xFFFFFFFFu) == 0xFFFFFFFFu, "far out of range answers 0xFFFFFFFF");
    tun_default(&t);
    OK(fabs(cents_of_inc(tun_inc(tun_pitch(&t, 69))) - 6900.0) < 0.01, "A4 is 440 Hz");

    /* 3. flips, depth, master tune, a maqam's own cents */
    tun_default(&t);
    for (pc = 0; pc < 12u; pc++) {
        tuning_t u = t;
        tun_flip(&u, pc);
        OK((u.low ^ t.low) == (1u << pc), "a flip of pitch class %u changed mask %03x to %03x", pc, t.low, u.low);
        for (k = 0; k < 12u; k++)
            OK(k == pc || tun_offset(&u, k) == tun_offset(&t, k), "a flip of %u moved pitch class %u", pc, k);
        tun_flip(&u, pc);
        OK(u.low == t.low, "two flips of %u come back", pc);
    }
    tun_set_depth(&t, -99);
    OK(t.depth == TUN_DEPTH_MIN, "depth is held at %d", TUN_DEPTH_MIN);
    tun_set_depth(&t, 0);
    OK(t.depth == TUN_DEPTH_MAX, "depth is held at %d", TUN_DEPTH_MAX);
    OK(tun_offset(&t, 4u) == TUN_DEPTH_MAX, "a lowered note follows the depth");
    tun_set_master(&t, 99);
    OK(t.master == TUN_MASTER_MAX, "master tune is held at +%d", TUN_MASTER_MAX);
    tun_set_master(&t, -99);
    OK(t.master == -TUN_MASTER_MAX, "master tune is held at -%d", TUN_MASTER_MAX);
    tun_default(&t);
    tun_flip(&t, 4u);                              /* E back to plain, by hand */
    tun_set_maqam(&t, MQ_BAYATI, 2u);
    OK(tun_offset(&t, 4u) == -50, "choosing the maqam again restores its lowered note");
    tun_flip(&t, 9u);
    tun_set_maqam(&t, MQ_HIJAZ, 2u);
    OK(t.low == 0u, "a maqam change clears manual flips");

    /* 4. neighbours */
    tun_default(&t);                               /* Bayati on D: D E(low) F G A Bb C */
    OK(tun_neighbour(&t, 62, -1) == 60 && tun_neighbour(&t, 62, 1) == 64, "Bayati on D: D's neighbours are C and E");
    OK(tun_neighbour(&t, 64, 1) == 65 && tun_neighbour(&t, 65, -1) == 64, "Bayati on D: E and F are neighbours");
    OK(tun_neighbour(&t, 63, -1) == 62 && tun_neighbour(&t, 63, 1) == 64, "a note outside the maqam takes its nearest notes");
    tun_set_maqam(&t, MQ_HIJAZ, 2u);               /* D Eb F# G A Bb C */
    OK(tun_neighbour(&t, 63, 1) == 66 && tun_neighbour(&t, 66, -1) == 63, "Hijaz on D: Eb and F# are neighbours");
    for (m = 0; m < JE_NMAQAM; m++)
        for (tonic = 0; tonic < 12u; tonic++) {
            tun_set_maqam(&t, m, tonic);
            for (note = JE_KEY0; note < JE_KEY0 + 27; note++) {
                int32_t lo = tun_neighbour(&t, note, -1), hi = tun_neighbour(&t, note, 1);
                uint32_t mask = tun_scale_mask(&t);
                OK(lo < note && note - lo <= 3 && (mask >> (lo % 12) & 1u), "%s/%u: lower neighbour of %d is %d", MAQAM_LATIN[m], tonic, note, lo);
                OK(hi > note && hi - note <= 3 && (mask >> (hi % 12) & 1u), "%s/%u: upper neighbour of %d is %d", MAQAM_LATIN[m], tonic, note, hi);
            }
        }

    printf("tuning_check: %d checks, %d failed; worst pitch error %.4f cents\n", checks, fails, worst);
    if (!fails)
        printf("tuning_check ok\n");
    return fails ? 1 : 0;
}
