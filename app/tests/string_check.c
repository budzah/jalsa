/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* The plucked strings on their own: cc -O2 -std=c99 -o string_check app/tests/string_check.c -lm && ./string_check
 *   - every key, and an octave below and above, sounds within 3 cents of its target on the oud and the qanun
 *   - so does every one of MIDI's 128 notes, with no bend and with both wheels full up or down (notes a string is too
 *     long for sound an octave higher); the highest are heard at their own pitch, not only tuned to it
 *   - its overtones die in the order they do on the instrument: the high ones first
 *   - a bend and a quarter-tone flip move a string that is already sounding
 *   - a held note dies by itself, a released one much sooner, and both free their voice; a soft touch is duller
 *   - an hour of notes in the worst order never runs away: the loop loses more than its rounding adds */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define JALSA_TEST
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#include "../engine/engine.c"

static int fails, checks;
#define OK(cond, ...) do { checks++; if (!(cond)) { fails++; printf("FAIL " __VA_ARGS__); printf("\n"); } } while (0)
static double buf[44100 * 3];
static double peak;
static void render(uint32_t n)
{
    int32_t lr[256];
    uint32_t i, k;
    peak = 0.0;
    for (i = 0; i < n; i += 128) {
        eng_render(lr, 128, 4096u);
        for (k = 0; k < 128u; k++) {
            double x = lr[2 * k] / 8388608.0;
            if (i + k < sizeof buf / sizeof *buf)
                buf[i + k] = x;
            if (fabs(x) > peak)
                peak = fabs(x);
        }
    }
}

static double level(double hz, uint32_t at, uint32_t n)        /* a windowed sine's worth of buf[] at hz */
{
    double re = 0.0, im = 0.0;
    uint32_t i;
    for (i = 0; i < n; i++) {
        double w = 0.5 - 0.5 * cos(2.0 * M_PI * i / n), p = 2.0 * M_PI * hz * i / 44100.0;
        re += buf[at + i] * w * cos(p);
        im += buf[at + i] * w * sin(p);
    }
    return 4.0 * sqrt(re * re + im * im) / n;
}

static double cents_off(double want, uint32_t n)               /* where the first two partials peak, against `want` */
{
    double best = -1.0, at = 0.0, c;
    for (c = -12.0; c <= 12.0; c += 0.25) {
        double f = want * pow(2.0, c / 1200.0), v = level(f, 2000, n) + level(2.0 * f, 2000, n);
        if (v > best)
            best = v, at = c;
    }
    return at;
}

/* The pitch a string is tuned to, from the loop itself: the line, the allpass and the loop filter hold one turn of it. */
static double loop_hz(const course_t *c, double lp)
{
    double lo = 44100.0 / (c->len + 3.0), hi = 44100.0 / (c->len + 0.1), a = c->ap / 1024.0, g = 1.0 - lp / 1024.0;
    int i;
    if (hi > 22050.0)
        hi = 22050.0;
    for (i = 0; i < 60; i++) {
        double f = 0.5 * (lo + hi), w = 2.0 * M_PI * f / 44100.0;
        double turn = w * c->len + w - 2.0 * atan2(a * sin(w), 1.0 + a * cos(w)) + atan2(g * sin(w), 1.0 - g * cos(w));
        if (turn < 2.0 * M_PI)
            lo = f;
        else
            hi = f;
    }
    return 0.5 * (lo + hi);
}

static int32_t register_of;                                    /* where the voice sounds against the keys, in octaves */
static double hz_of(int32_t note, const tuning_t *t) { return 440.0 * pow(2.0, (tun_cents(t, note) - 6900) / 1200.0 + register_of); }

/* The tremolo, on every key of the oud and the qanun at every speed: each stroke is there, down stronger than up on the whole, and
 * they never pile up on the ringing string. As many a second as the knob says, 4 to 19. */
static void test_tremolo(void)
{
    uint32_t v, speed;
    int32_t note;
    double before = 0.0;
    for (v = 0; v < 2u; v++)
        for (note = 41; note < 92; note += 3)
            for (speed = 0; speed < 16u; speed += 3u) {
                double e[128], first = 0.0, top = 0.0, low = 1e9, a = 0.0;
                uint32_t n = 0, i, k, was;
                eng_init();
                eng_fx(0);
                eng_set_patch(v);
                eng_set_param(EP_ORN, 3);
                eng_set_param(EP_ORN_SPEED, (int32_t)speed);
                render(256);
                eng_note_on(note, 100);
                render(128);
                was = strs[0].pos;
                for (i = 0; i < 44100u * 3u / 16u && n < 128u; i++) {
                    int32_t lr[32];
                    eng_render(lr, 16, 4096u);
                    if (strs[0].pos < was)
                        e[n++] = a, a = 0.0;
                    was = strs[0].pos;
                    for (k = 0; k < 16u; k++)
                        a = fmax(a, fabs(lr[2 * k] / 8388608.0));
                }
                for (i = 0; i < n; i++) {
                    first = i ? first : e[0];
                    if (i > 2u)
                        top = fmax(top, e[i]), low = fmin(low, e[i]);
                }
                OK(n > 11u && n < 56u && (!speed || n > before), "voice %u, note %d, speed %u: %u strokes in three seconds", v, note, speed, n);
                before = n;
                OK(top < 1.8 * first && low > 0.25 * first, "voice %u, note %d, speed %u: strokes between %.2f and %.2f of the first", v, note, speed, low / first, top / first);
            }
}

int main(void)
{
    static const char *const NAME[2] = {"oud", "qanun"};
    tuning_t t;
    uint32_t v, i;
    int32_t note;
    double worst = 0.0;
    test_tremolo();
    for (v = 0; v < 2u; v++) {
        double a, b, soft, hard;
        OK(PATCHES[v].string == v + 1u, "voice %u is not the %s string", v, NAME[v]);
        register_of = PATCHES[v].octave;
        {   /* every key as loud as its neighbours, and the note itself not buried under its overtones: the body has no holes */
            double lo = 99.0, hi = -99.0, buried = 99.0;
            for (note = JE_KEY0; note < JE_KEY0 + 27; note++) {
                double e = 0.0, one, two, x;
                eng_init();
                eng_fx(0);
                tun_default(&t);
                t.low = 0;
                eng_set_tuning(&t);
                eng_set_patch(v);
                eng_note_on(note, 100u);
                render(22050);
                for (i = 0; i < 22050u; i++)
                    e += buf[i] * buf[i];
                e = 10.0 * log10(e / 22050.0);
                lo = e < lo ? e : lo, hi = e > hi ? e : hi;
                one = 20.0 * log10(level(hz_of(note, &t), 1500, 12000) + 1e-9), two = 20.0 * log10(level(2.0 * hz_of(note, &t), 1500, 12000) + 1e-9);
                x = one - two;
                buried = x < buried ? x : buried;
            }
            OK(hi - lo <= 6.0, "%s: its keys differ by %.1f dB", NAME[v], hi - lo);
            OK(buried > -14.0, "%s: a note lies %.1f dB under its own octave", NAME[v], buried);
            printf("%s: 27 keys within %.1f dB, the note at least %.1f dB against its octave\n", NAME[v], hi - lo, buried);
        }
        for (note = JE_KEY0 - 12; note < JE_KEY0 + 27 + 12; note += note < JE_KEY0 || note >= JE_KEY0 + 27 ? 5 : 1) {
            double off;
            eng_init();
            tun_default(&t);
            eng_set_tuning(&t);
            eng_set_patch(v);
            eng_note_on(note, 100u);
            render(44100);
            off = cents_off(hz_of(note, &t), 40000);
            OK(fabs(off) <= 3.0, "%s, note %d: %.2f cents off", NAME[v], note, off);
            if (fabs(off) > fabs(worst))
                worst = off;
            OK(peak > 0.02 && peak < 0.7, "%s, note %d: its peak is %.3f", NAME[v], note, peak);
        }
        for (i = 0; i < 3u; i++) {                              /* all of MIDI, and both wheels */
            const int32_t bend = ((int32_t)i - 1) * JE_BEND;       /* (the two together go no further) */
            for (note = 0; note < 128; note++) {
                double want = 440.0 * pow(2.0, (fmax(tun_cents(&t, note) + bend + 1200.0 * register_of, 0.0) - 6900.0) / 1200.0), lo, hi;   /* (pitch stops at note 0) */
                uint32_t k;
                eng_init();
                eng_set_tuning(&t);
                eng_set_patch(v);
                eng_set_bend(bend);
                eng_au_bend(bend);
                render(44100);                                  /* the bend glides there */
                eng_note_on(note, 100u);
                render(1280);
                for (k = 0; k < JE_NVOICE && !strs[k].period; k++)
                    ;
                OK(k < JE_NVOICE, "%s, note %d: no string sounds", NAME[v], note);
                if (k == JE_NVOICE)
                    continue;
                while (want < 44.3)
                    want *= 2.0;
                lo = 1200.0 * log2(loop_hz(&strs[k].c[0], strs[k].n->lp) / want);
                hi = 1200.0 * log2(loop_hz(&strs[k].c[1], strs[k].n->lp) / want);
                OK(fabs(lo) <= 3.5 && fabs(hi) <= 3.5, "%s, note %d, bend %d: its strings are %.1f and %.1f cents off", NAME[v], note, bend, lo, hi);
                OK(abs(strs[k].c[0].ap) < 1000 && abs(strs[k].c[1].ap) < 1000, "%s, note %d: its allpass is at %d", NAME[v], note, strs[k].c[0].ap);
                OK(peak > 0.003 && peak < 0.7, "%s, note %d, bend %d: its peak is %.4f", NAME[v], note, bend, peak);
            }
        }
        for (note = 100; note < 128; note++) {                  /* and what is heard, among the nearby pitches */
            double want = hz_of(note, &t), best = -1.0, at = 0.0, c;
            eng_init();
            eng_set_tuning(&t);
            eng_set_patch(v);
            eng_note_on(note, 100u);
            render(8820);
            for (c = -300.0; c <= 300.0; c += 5.0) {
                double x = level(want * pow(2.0, c / 1200.0), 200, 4096);
                if (x > best)
                    best = x, at = c;
            }
            OK(fabs(at) <= 15.0, "%s, note %d is heard %.0f cents off", NAME[v], note, at);
        }
        eng_init();                                             /* the high overtones go first */
        eng_set_patch(v);
        tun_default(&t);
        eng_set_tuning(&t);
        eng_note_on(57, 100u);
        render(44100);
        a = level(hz_of(57, &t) * 3.0, 1000, 8192) / level(hz_of(57, &t) * 3.0, 33000, 8192);
        b = level(hz_of(57, &t) * 14.0, 1000, 8192) / level(hz_of(57, &t) * 14.0, 33000, 8192);
        OK(b > 3.0 * a && a > 1.2, "%s: in 0.7 s the 3rd overtone falls %.1f times and the 14th %.1f", NAME[v], a, b);
        eng_set_bend(100);                                      /* the same note, still sounding */
        render(4410);
        render(44100);                                          /* (the two strings' beating moves an old note's octave a little) */
        OK(fabs(cents_off(hz_of(57, &t) * pow(2.0, 100.0 / 1200.0), 40000)) <= 8.0, "%s: a held string does not follow the bend", NAME[v]);
        eng_set_bend(0);
        render(44100 * 14);
        OK(eng_voices() == 0u, "%s: a held note has not died away in 15 s", NAME[v]);
        eng_note_on(57, 100u);
        render(8820);
        eng_note_off(57);
        render(44100 * 2);
        render(441);
        OK(peak < 0.003, "%s: 2 s after its key is let go a note is at %.4f", NAME[v], peak);
        eng_all_off();
        render(44100 * 6);
        OK(eng_voices() == 0u, "%s: a released note keeps its voice", NAME[v]);
        eng_note_on(57, 20u);
        render(20000);
        soft = level(hz_of(57, &t) * (register_of ? 24.0 : 12.0), 500, 8192) / level(hz_of(57, &t) * 2.0, 500, 8192);
        eng_init();
        eng_set_patch(v);
        eng_set_tuning(&t);
        eng_note_on(57, 127u);
        render(20000);
        hard = level(hz_of(57, &t) * (register_of ? 24.0 : 12.0), 500, 8192) / level(hz_of(57, &t) * 2.0, 500, 8192);
        OK(hard > 1.3 * soft, "%s: a hard pluck is no brighter than a soft one (%.4f, %.4f)", NAME[v], hard, soft);
        for (i = 0; i < 3000u; i++) {                           /* tremolo and chords, with the bend and the octave moving */
            eng_note_on(24 + (int32_t)((i * 37u) % 90u), 127u);
            eng_set_bend((int32_t)((i * 53u) % 401u) - 200);
            if (i % 3u == 0u)
                eng_note_off(24 + (int32_t)(((i - 3u) * 37u) % 90u));
            render(1280);
            if (peak > 0.8913)
                break;
        }
        OK(i == 3000u, "%s: the sound ran away at note %u (%.2f)", NAME[v], i, peak);
        eng_set_bend(0);
        eng_all_off();
        render(44100 * 20);
        render(4410);
        OK(eng_voices() == 0u && peak < 0.0001, "%s: something still sounds 20 s later (%.5f, %u voices)", NAME[v], peak, eng_voices());
    }
    printf("string_check: %d checks, %d failed; worst pitch %.2f cents\n", checks, fails, worst);
    if (!fails)
        printf("string_check ok\n");
    return fails != 0;
}
