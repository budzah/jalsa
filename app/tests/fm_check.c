/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* The FM voices and the mix, checked on the sound itself (run_tests.sh builds and runs this; no hardware).
 *   - every key sounds within 1 cent of its target, with the master tune at -50, 0 and +50 (measured on a plain sine
 *     played through the whole path: note on, tuning, oscillator, mix, limiter)
 *   - the eight voices are equally loud at D4, within +-1.5 dB(A)
 *   - every voice has energy above 300 Hz on the lowest key, so it survives the FM-1's small speaker
 *   - six notes at full velocity on every voice stay at or under -1 dBFS
 *   - a seventh note takes the oldest voice; released notes fall silent and free their voices
 * `fm_check report` prints each voice's level instead, for setting the gains in assets/patches/. */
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

#define BLOCK 128
#define TARGET_DBA (-28.0)       /* where `fm_check report` aims every voice's loudest moment at D4 */
static double *render(double seconds, uint32_t *count)   /* the left channel, 1.0 = full scale */
{
    uint32_t n = (uint32_t)(seconds * JE_SR) / BLOCK * BLOCK, i, k;
    double *out = malloc(n * sizeof *out);
    int32_t lr[2 * BLOCK];
    for (i = 0; i < n; i += BLOCK) {
        eng_render(lr, BLOCK, 4096u);
        for (k = 0; k < BLOCK; k++)
            out[i + k] = lr[2 * k] / 8388608.0;
    }
    *count = n;
    return out;
}

static void skip(double seconds)
{
    uint32_t n;
    free(render(seconds, &n));
}

/* the frequency of a clean tone: the mean spacing of its upward zero crossings, each placed between two samples */
static double measure_hz(const double *x, uint32_t n)
{
    double first = -1.0, last = -1.0;
    uint32_t i, crossings = 0;
    for (i = 1; i < n; i++)
        if (x[i - 1] < 0.0 && x[i] >= 0.0) {
            double t = (double)(i - 1) + x[i - 1] / (x[i - 1] - x[i]);
            if (first < 0.0)
                first = t;
            last = t;
            crossings++;
        }
    return crossings > 1 ? (double)(crossings - 1) * JE_SR / (last - first) : 0.0;
}

/* a plain radix-2 FFT, in place */
static void fft(double *re, double *im, uint32_t n)
{
    uint32_t i, j = 0, len;
    for (i = 1; i < n; i++) {
        uint32_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) {
            double t = re[i]; re[i] = re[j]; re[j] = t;
            t = im[i]; im[i] = im[j]; im[j] = t;
        }
    }
    for (len = 2; len <= n; len <<= 1) {
        double ang = -2.0 * M_PI / len;
        for (i = 0; i < n; i += len)
            for (j = 0; j < len / 2; j++) {
                double wr = cos(ang * j), wi = sin(ang * j);
                double ur = re[i + j], ui = im[i + j];
                double vr = re[i + j + len / 2] * wr - im[i + j + len / 2] * wi;
                double vi = re[i + j + len / 2] * wi + im[i + j + len / 2] * wr;
                re[i + j] = ur + vr; im[i + j] = ui + vi;
                re[i + j + len / 2] = ur - vr; im[i + j + len / 2] = ui - vi;
            }
    }
}

static double a_weight(double f)          /* the A curve as a power gain (IEC 61672), 1.0 at 1 kHz */
{
    double f2 = f * f;
    double ra = 12194.0 * 12194.0 * f2 * f2 /
                ((f2 + 20.6 * 20.6) * sqrt((f2 + 107.7 * 107.7) * (f2 + 737.9 * 737.9)) * (f2 + 12194.0 * 12194.0));
    return ra * ra * 1.2589 * 1.2589;     /* +2.0 dB puts 1 kHz at 0 dB */
}

#define NFFT 8192u
/* the level of NFFT samples (186 ms, Hann): A-weighted dB re full scale, plain dB, the share of the power above split_hz */
static void spectrum(const double *x, double *dba, double *db, double split_hz, double *above)
{
    static double re[NFFT], im[NFFT];
    double pa = 0.0, p = 0.0, hi = 0.0, wsum = 0.0;
    uint32_t i;
    for (i = 0; i < NFFT; i++) {
        double w = 0.5 - 0.5 * cos(2.0 * M_PI * i / NFFT);
        re[i] = x[i] * w;
        im[i] = 0.0;
        wsum += w * w;
    }
    fft(re, im, NFFT);
    for (i = 1; i < NFFT / 2; i++) {
        double f = (double)i * JE_SR / NFFT, pw = 2.0 * (re[i] * re[i] + im[i] * im[i]) / (wsum * NFFT);
        p += pw;
        pa += pw * a_weight(f);
        if (f > split_hz)
            hi += pw;
    }
    *db = 10.0 * log10(p + 1e-30);
    *dba = 10.0 * log10(pa + 1e-30);
    *above = p > 0.0 ? hi / p : 0.0;
}

/* How loud a note is: its loudest 186 ms, A-weighted, looked for every 46 ms through the first second. A plucked
 * voice is judged at its attack and a slow one once it has arrived, as a listener judges them. */
static void loudest(const double *x, uint32_t n, double *dba, double *above)
{
    uint32_t at;
    *dba = -200.0;
    *above = 0.0;
    for (at = 0; at + NFFT <= n; at += NFFT / 4u) {
        double a, d, hi;
        spectrum(x + at, &a, &d, 300.0, &hi);
        if (a > *dba) {
            *dba = a;
            *above = hi;
        }
    }
}

static const fm_patch_t SINE = {        /* operator 1 alone, no envelope to speak of */
    {{0, 0, 127, 0, 127, 127, 127, 30, 0, 0, 0}, {0, 0, 0, 0, 127, 127, 127, 30, 0, 0, 0},
     {0, 0, 0, 0, 127, 127, 127, 30, 0, 0, 0}, {0, 0, 0, 0, 127, 127, 127, 30, 0, 0, 0}},
    7, 0, 4096, 0, 0, 80, 0, 0, 0, 40, 128, 0, 0, 0, 0, 0, 0, 0, 0};

/* operator 1 at 14 times the note, as the bell's modulator, driving operator 2 hard: a tone with sidebands while
 * 14 times the note is under Nyquist, a plain sine once it is over */
static const fm_patch_t MOD14 = {
    {{249523, 0, 127, 0, 127, 127, 127, 30, 0, 0, 0}, {0, 0, 127, 0, 127, 127, 127, 30, 0, 0, 0},
     {0, 0, 0, 0, 127, 127, 127, 30, 0, 0, 0}, {0, 0, 0, 0, 127, 127, 127, 30, 0, 0, 0}},
    5, 0, 4096, 0, 0, 80, 0, 0, 0, 40, 128, 0, 0, 0, 0, 0, 0, 0, 0};

int main(int argc, char **argv)
{
    int report = argc > 1 && !strcmp(argv[1], "report");
    uint32_t n, v, k;
    double *x, dba[JE_NPATCH], peak1[JE_NPATCH], mean = 0.0, worst_cents = 0.0;
    tuning_t t;

    /* 1. pitch, on the sound */
    eng_test_patch = &SINE;
    for (k = 0; k < 3u && !report; k++) {
        int32_t master = (int32_t)k * 50 - 50, note;
        eng_init();
        tun_default(&t);                           /* Bayati on D: the E keys are lowered */
        tun_set_master(&t, master);
        eng_set_tuning(&t);
        for (note = JE_KEY0; note < JE_KEY0 + 27; note++) {
            double want = 440.0 * pow(2.0, (tun_cents(&t, note) - 6900) / 1200.0), got, err;
            eng_note_on(note, 100u);
            skip(0.05);
            x = render(1.0, &n);
            got = measure_hz(x, n);
            err = 1200.0 * log2(got / want);
            OK(fabs(err) < 1.0, "key %d at master tune %+d: %.3f Hz, target %.3f Hz, %.3f cents off", note - JE_KEY0, master, got, want, err);
            if (fabs(err) > worst_cents)
                worst_cents = fabs(err);
            free(x);
            eng_note_off(note);
            skip(0.1);
        }
    }
    if (!report) {                                 /* the quarter tone itself, heard: E against D in Bayati */
        double d, e;
        eng_init();
        eng_note_on(62, 100u);
        skip(0.05);
        x = render(1.0, &n);
        d = measure_hz(x, n);
        free(x);
        eng_note_off(62);
        skip(0.1);
        eng_note_on(64, 100u);
        skip(0.05);
        x = render(1.0, &n);
        e = measure_hz(x, n);
        free(x);
        OK(fabs(1200.0 * log2(e / d) - 150.0) < 1.0, "Bayati on D: E sounds %.2f cents above D, expected 150", 1200.0 * log2(e / d));
        /* and a flip made while the note sounds retunes it without a new note */
        tun_default(&t);
        tun_flip(&t, 4u);
        eng_set_tuning(&t);
        skip(0.05);
        x = render(1.0, &n);
        e = measure_hz(x, n);
        free(x);
        OK(fabs(1200.0 * log2(e / d) - 200.0) < 1.0, "E flipped back while held: %.2f cents above D, expected 200", 1200.0 * log2(e / d));
        OK(eng_voices() == 1u, "the flip started no note (%u sounding)", eng_voices());
        /* the bend moves the held note, by what it says, and brings it back */
        eng_set_bend(100);
        skip(0.3);
        x = render(1.0, &n);
        OK(fabs(1200.0 * log2(measure_hz(x, n) / e) - 100.0) < 1.0, "bent up 100: %.2f cents above the note", 1200.0 * log2(measure_hz(x, n) / e));
        free(x);
        OK(eng_bend_now() == 100, "the engine says its bend is %d cents, expected 100", (int)eng_bend_now());
        eng_set_bend(-JE_BEND - 500);                  /* past the end of its range: held at the end */
        skip(0.3);
        x = render(1.0, &n);
        OK(fabs(1200.0 * log2(measure_hz(x, n) / e) + JE_BEND) < 1.0, "bent down past the end: %.2f cents, expected -%d", 1200.0 * log2(measure_hz(x, n) / e), JE_BEND);
        free(x);
        eng_set_bend(0);
        skip(0.01);                                    /* on its way home it is between the two: a slide, not a jump */
        OK(eng_bend_now() < 0 && eng_bend_now() > -JE_BEND, "10 ms after letting go the bend is on its way home (%d cents)", (int)eng_bend_now());
        skip(0.3);
        x = render(1.0, &n);
        OK(fabs(1200.0 * log2(measure_hz(x, n) / e)) < 1.0, "let go: %.2f cents from the note", 1200.0 * log2(measure_hz(x, n) / e));
        free(x);
        /* a keyboard's wheel and the panel's add up, neither undoes the other, and home is home for both */
        eng_au_bend(50);
        eng_set_bend(100);
        skip(0.3);
        OK(eng_bend_now() == 150, "50 from a keyboard and 100 from the panel: %d cents, expected 150", (int)eng_bend_now());
        eng_set_bend(0);
        skip(0.3);
        OK(eng_bend_now() == 50, "the panel's wheel at rest leaves the keyboard's: %d cents, expected 50", (int)eng_bend_now());
        eng_au_bend(JE_BEND);
        eng_set_bend(JE_BEND);
        skip(0.3);
        OK(eng_bend_now() == JE_BEND, "both at the end: %d cents, expected %d", (int)eng_bend_now(), JE_BEND);
        eng_set_bend(0);
        eng_bend_home();
        skip(0.3);
        OK(eng_bend_now() == 0, "home with the keyboard's wheel still up: %d cents, expected 0", (int)eng_bend_now());
        OK(eng_voices() == 1u, "the bend started no note (%u sounding)", eng_voices());
    }
    if (!report) {                                 /* an operator sounds until it passes Nyquist, not until the note does */
        static const int32_t NOTES[4] = {87, 90, 92, 100};
        eng_test_patch = &MOD14;
        for (k = 0; k < 4u; k++) {
            double hz = 440.0 * pow(2.0, (NOTES[k] - 69) / 12.0), a, d, hi;
            eng_init();
            tun_set_maqam(&t, MQ_AJAM, 0u);        /* nothing lowered */
            eng_set_tuning(&t);
            eng_note_on(NOTES[k], 100u);
            skip(0.1);
            x = render(0.5, &n);
            spectrum(x, &a, &d, 8000.0, &hi);
            free(x);
            eng_note_off(NOTES[k]);
            if (hz * 14.0 < JE_SR / 2.0)
                OK(hi > 0.02, "note %d: its 14x operator is at %.0f Hz, under Nyquist, and must modulate (%.4f of the power above 8 kHz)", NOTES[k], hz * 14.0, hi);
            else
                OK(hi < 0.0005, "note %d: its 14x operator is at %.0f Hz, past Nyquist, and must be silent (%.4f of the power above 8 kHz)", NOTES[k], hz * 14.0, hi);
        }
    }
    eng_test_patch = 0;

    /* 2. loudness at D4, and 3. energy above 300 Hz on the lowest key */
    for (v = 0; v < JE_NPATCH; v++) {
        double above;
        eng_init();
        eng_set_patch(v);
        eng_note_on(62, 100u);
        x = render(1.2, &n);
        loudest(x, n, &dba[v], &above);
        for (peak1[v] = 0.0, k = 0; k < n; k++)
            if (fabs(x[k]) > peak1[v])
                peak1[v] = fabs(x[k]);
        free(x);
        mean += dba[v] / JE_NPATCH;
    }
    for (v = 0; v < JE_NPATCH; v++) {
        double la, above;
        if (report) {
            printf("%-8s D4 %7.2f dB(A), one note peaks at %6.2f dBFS   gain = %+5.1f reaches %.0f dB(A)\n", PATCH_LATIN[v], dba[v],
                   20.0 * log10(peak1[v] + 1e-12), TARGET_DBA - dba[v] + 20.0 * log10(PATCHES[v].gain_q12 / 4096.0), TARGET_DBA);
            continue;
        }
        OK(fabs(dba[v] - mean) <= 1.5, "%s is %.2f dB(A) from the mean of the eight at D4 (limit 1.5)", PATCH_LATIN[v], dba[v] - mean);
        eng_init();
        eng_set_patch(v);
        eng_note_on(JE_KEY0, 100u);
        x = render(1.2, &n);
        loudest(x, n, &la, &above);
        free(x);
        OK(above >= 0.10, "%s on F3: %.1f %% of its power is above 300 Hz (at least 10)", PATCH_LATIN[v], above * 100.0);
        if (argc > 1 && !strcmp(argv[1], "show"))
            printf("%-8s D4 %+.2f dB(A) from the mean; F3 has %.0f %% of its power above 300 Hz\n", PATCH_LATIN[v], dba[v] - mean, above * 100.0);
    }
    if (report)
        return 0;

    /* 4. the limiter: six notes at full velocity, every voice */
    for (v = 0; v < JE_NPATCH; v++) {
        static const int32_t chord[JE_NLIVE] = {53, 57, 60, 64, 67, 72};
        double peak = 0.0;
        eng_init();
        eng_set_patch(v);
        for (k = 0; k < JE_NLIVE; k++)
            eng_note_on(chord[k], 127u);
        x = render(1.5, &n);
        for (k = 0; k < n; k++)
            if (fabs(x[k]) > peak)
                peak = fabs(x[k]);
        free(x);
        OK(peak <= 7476000.0 / 8388608.0 + 1e-9, "%s, six notes at full velocity: peak %.2f dBFS (limit -1)", PATCH_LATIN[v], 20.0 * log10(peak));
        OK(peak > 0.05, "%s, six notes: it sounds (peak %.2f dBFS)", PATCH_LATIN[v], 20.0 * log10(peak + 1e-12));
    }

    /* 5. voices: the oldest is stolen, released notes end */
    eng_init();
    eng_set_patch(7u);                             /* the organ: it holds */
    for (k = 0; k < JE_NLIVE; k++)
        eng_note_on(60 + (int32_t)k, 100u);
    skip(0.05);
    OK(eng_voices() == JE_NLIVE, "six notes use six voices (%u)", eng_voices());
    eng_note_on(72, 100u);
    skip(0.05);
    OK(eng_voices() == JE_NLIVE, "a seventh note steals one (%u sounding)", eng_voices());
    eng_note_off(60);                              /* the stolen note: nothing to release */
    eng_all_off();
    skip(1.0);
    OK(eng_voices() == 0u, "all notes off: every voice is free after its release (%u sounding)", eng_voices());
    x = render(0.1, &n);
    for (k = 0; k < n; k++)
        if (x[k] != 0.0)
            break;
    OK(k == n, "and the output is digital silence");
    free(x);

    printf("fm_check: %d checks, %d failed; worst pitch error on the sound %.3f cents\n", checks, fails, worst_cents);
    if (!fails)
        printf("fm_check ok\n");
    return fails ? 1 : 0;
}
