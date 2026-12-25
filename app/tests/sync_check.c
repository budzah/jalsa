/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* The clock shared with other machines: cc -O2 -std=c99 -o sync_check app/tests/sync_check.c -lm && ./sync_check
 *   - leading: Start with the first stroke, 24 clocks a counted beat on every tape, one on every cycle's first place, Stop
 *   - following: a leader read in blocks of 2.9 ms, at any tempo, changing its tempo, from its Start or from the middle:
 *     the rhythm stands on its beats, a stroke within a few milliseconds, and has not drifted after two minutes
 *   - a clock that arrives while the band plays by itself takes it over without a jolt, whatever was played before
 *   - from any song position every stroke falls on its own place in time, the first one too: none before its clock
 *   - the leader gone, the band goes on at its tempo; the four modes do what they say */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define JALSA_TEST
#include "../engine/engine.c"

static int fails, checks;
#define OK(cond, ...) do { checks++; if (!(cond)) { fails++; printf("FAIL " __VA_ARGS__); printf("\n"); } } while (0)

static double now;                                       /* ms */
static double begins[4000], pulses[8000], told[60000];   /* when cycles and pulses began, and what went out */
static uint8_t what_told[60000];
static uint32_t nbegin, npulse, ntold, last_pulse;
#define BLOCK_MS (128.0 * 1000.0 / 44100.0)

static double lead_next, lead_ms;                        /* the leader: its next clock, and the time between two */
static uint32_t lead_sent;
static int leading;
static double lead_at[60000];

static void block(void)
{
    int32_t lr[256];
    uint32_t s, t, p = eng_rh_pos();
    while (leading && lead_next < now + BLOCK_MS) {      /* read at the start of the block after the one it came in */
        lead_at[lead_sent % 60000u] = lead_next;
        eng_au_sync(0xF8u, 0);
        lead_sent++;
        lead_next += lead_ms;
    }
    eng_render(lr, 128, 4096u);
    while (eng_au_sync_out(&s, &t))
        if (ntold < 60000u)
            told[ntold] = now + t * 16000.0 / 44100.0, what_told[ntold++] = (uint8_t)s;
    now += BLOCK_MS;
    if (eng_rh_npulse() != last_pulse && npulse < 8000u)
        pulses[npulse++] = now;
    last_pulse = eng_rh_npulse();
    if (eng_rh_pos() < p && nbegin < 4000u)
        begins[nbegin++] = now;
}
static void run(double ms) { const double end = now + ms; while (now < end) block(); }
static void begin(uint32_t r, uint32_t bpm)
{
    eng_init();
    now = 0, nbegin = npulse = ntold = last_pulse = lead_sent = 0, leading = 0;
    eng_rh_rhythm(r);
    eng_rh_tempo(bpm);
}
static uint32_t count(uint32_t s) { uint32_t i, n = 0; for (i = 0; i < ntold; i++) n += what_told[i] == s; return n; }

/* how far the pulses, from the one after `after` ms, stand from the leader's grid: the worst, ms */
static double apart(uint32_t r, double after, double *mean)
{
    const double every = (double)CK_BEAT * RHYTHMS[r].steps / RHYTHMS[r].beat;        /* clocks a pulse */
    double worst = 0.0, sum = 0.0;
    uint32_t i, n = 0;
    for (i = 0; i < npulse; i++) {
        double best = 1e9;
        uint32_t k;
        if (pulses[i] < after)
            continue;
        for (k = 0; k * every < lead_sent; k++) {
            const double d = pulses[i] - lead_at[(uint32_t)(k * every)];
            best = fabs(d) < fabs(best) ? d : best;
        }
        sum += best, n++;
        worst = fabs(best) > fabs(worst) ? best : worst;
    }
    *mean = n ? sum / n : 99.0;
    return n ? fabs(worst) : 99.0;
}

/* every stroke's place and moment */
static struct { double at; uint32_t place, kind; } struck[4000];
static uint32_t nstruck;
static void hear(uint32_t kind, uint32_t vel)
{
    (void)vel;
    if (nstruck < 4000u && kind < DR_N)
        struck[nstruck].at = now + ck_in_block * 16000.0 / 44100.0, struck[nstruck].place = eng_rh_pos(), struck[nstruck++].kind = kind;
}

static void test_takeover(void)
{
    static const uint32_t FOR[4] = {700, 3300, 10000, 47000}, LOCAL[3] = {120, 118, 90};
    uint32_t r, k, q, i;
    for (r = 0; r < JE_NRHYTHM; r++)
        for (k = 0; k < 4u; k++)
            for (q = 0; q < 3u; q++) {
                double worst = 0.0, mean, w;
                const double pulse = 60000.0 / 120.0 * RHYTHMS[r].steps / RHYTHMS[r].beat;
                uint32_t want;
                begin(r, LOCAL[q]);
                eng_rh_play(1);
                run(FOR[k] + 37.0 * r);
                leading = 1, lead_ms = 60000.0 / 120.0 / 24.0, lead_next = now + 3.1 * k;       /* its clock only: no Start */
                run(1500);
                npulse = 0;
                run(10000);
                want = (uint32_t)(10000.0 / pulse);
                OK(eng_sync_led() && npulse + 1u >= want && npulse <= want + 1u, "tape %u, alone at %u for %u ms, then led at 120: %u pulses in ten seconds, not %u",
                   r, LOCAL[q], FOR[k], npulse, want);
                for (i = 1; i < npulse; i++)
                    worst = fabs(pulses[i] - pulses[i - 1u] - pulse) > worst ? fabs(pulses[i] - pulses[i - 1u] - pulse) : worst;
                OK(worst < 0.03 * pulse + 3.0, "tape %u, alone at %u for %u ms, then led: a pulse is %.0f ms out", r, LOCAL[q], FOR[k], worst);
                (void)w, (void)mean;
            }
}

static void test_positions(void)
{
    uint32_t r, t, i;
    double worst = 0.0, early = 0.0;
    for (r = 0; r < JE_NRHYTHM; r++) {
        const rhythm_t *y = &RHYTHMS[r];
        const uint32_t each = CK_BEAT / y->beat, cyc = each * y->cycle;
        for (t = 0; t < 40u; t++) {
            double start, clock = 60000.0 / 120.0 / 24.0;
            uint32_t off = 0;
            begin(r, 120);
            rh_log = hear;
            eng_set_param(EP_HUMAN, 0);
            leading = 1, lead_ms = clock, lead_next = now + 0.01;
            start = lead_next;
            eng_au_sync(0xF2u, t);
            eng_au_sync(0xFBu, 0);
            nstruck = 0;
            run(6000);
            for (i = 0; i < nstruck; i++) {              /* where the leader is as it sounds, and where its place is, in clocks */
                const uint32_t p = struck[i].place, in = p % y->steps;
                double here = fmod((struck[i].at - start) / clock + t * 6.0, cyc), at = p - in, d;
                uint32_t q;
                for (q = 0; q < in; q++)
                    at += y->dur[q] / 128.0;
                d = (here - at * each) * clock;
                d = d > cyc * clock / 2.0 ? d - cyc * clock : d < -(double)cyc * clock / 2.0 ? d + cyc * clock : d;
                worst = fabs(d) > worst ? fabs(d) : worst;
                early = d < early ? d : early;
                off += fabs(d) > 12.0;
            }
            OK(nstruck > 4u && !off, "tape %u from position %u: %u strokes of %u are not at their moment", r, t, off, nstruck);
        }
    }
    printf("from any position: a stroke at worst %.1f ms from its moment, %.1f early\n", worst, -early);
}

int main(void)
{
    static const uint32_t BPM[4] = {60, 97, 125, 200};
    uint32_t r, t, i;
    double mean, w, worst = 0.0;
    for (r = 0; r < JE_NRHYTHM; r++) {                   /* leading */
        const uint32_t bpm = 60u + 17u * r, cyc = CK_BEAT * RHYTHMS[r].cycle / RHYTHMS[r].beat;
        uint32_t k, n = 0, off = 0;
        begin(r, bpm);
        run(3000);
        OK(count(0xF8) > 24u * bpm / 20u - 3u && !count(0xFA), "tape %u: stopped, %u clocks in three seconds", r, count(0xF8));
        ntold = nbegin = 0;
        w = now;
        eng_rh_play(1);
        run(60000);
        OK(what_told[0] == 0xFAu && what_told[1] == 0xF8u && told[0] - w < 6.0, "tape %u: Start does not come first, with a clock on it", r);
        n = count(0xF8);
        OK(n + 1u >= 24u * bpm && n <= 24u * bpm + 2u, "tape %u at %u: %u clocks a minute, not %u", r, bpm, n, 24u * bpm);
        for (i = 0; i < nbegin; i++) {                   /* the clock that falls on each new cycle is one of its own */
            const uint32_t want = (i + 1u) * cyc;
            for (k = 0, n = 0; k < ntold; k++)
                if (what_told[k] == 0xF8u && n++ == want)
                    off += fabs(told[k] - begins[i]) > 5.0;
        }
        OK(!off, "tape %u: %u cycles do not begin on their clock", r, off);
        ntold = 0;
        eng_rh_play(0);
        run(100);
        OK(count(0xFC) == 1u, "tape %u: Stop is told %u times", r, count(0xFC));
    }
    for (r = 0; r < JE_NRHYTHM; r++)                     /* following, from a Start */
        for (t = 0; t < 4u; t++) {
            begin(r, 80);
            run(200);
            leading = 1, lead_ms = 60000.0 / BPM[t] / 24.0, lead_next = now + 0.7;
            eng_au_sync(0xFAu, 0);
            run(120000);
            OK(eng_sync_led() && eng_rh_playing() && eng_rh_tempo_now() == BPM[t], "tape %u: led at %u it plays at %u", r, BPM[t], eng_rh_tempo_now());
            w = apart(r, 4000.0, &mean);
            worst = w > worst ? w : worst;
            OK(w < 9.0 && fabs(mean) < 5.0, "tape %u led at %u: a pulse %.1f ms off the leader's, %.1f on the whole", r, BPM[t], w, mean);
            i = (uint32_t)(120.0 * BPM[t] / 60.0 * RHYTHMS[r].beat / RHYTHMS[r].steps);
            OK(npulse + 1u >= i && npulse <= i + 1u, "tape %u led at %u: %u pulses in two minutes, not %u", r, BPM[t], npulse, i);
            OK(!ntold || told[ntold - 1u] < 400.0, "tape %u: it tells its leader the time", r);
        }
    printf("following: at worst %.1f ms from the leader's beat, read 2.9 ms at a time\n", worst);
    {                                                    /* a leader that goes from 90 to 150 in ten seconds, and back at once */
        begin(7, 90);
        leading = 1, lead_ms = 60000.0 / 90.0 / 24.0, lead_next = now;
        eng_au_sync(0xFAu, 0);
        run(5000);
        for (i = 0; i < 100u; i++)
            lead_ms = 60000.0 / (90.0 + 0.6 * i) / 24.0, run(100);
        run(3000);
        w = apart(7, now - 2500.0, &mean);
        OK(w < 9.0, "after a tempo that climbed it is %.1f ms off", w);
        lead_ms = 60000.0 / 90.0 / 24.0;
        run(6000);
        w = apart(7, now - 3000.0, &mean);
        OK(w < 9.0 && eng_rh_tempo_now() == 90u, "after a sudden change of tempo it is %.1f ms off, at %u", w, eng_rh_tempo_now());
        for (i = 1, w = 0.0; i < npulse; i++)            /* and it never jumped: no two pulses nearer than they should be */
            w = pulses[i] - pulses[i - 1u] < 700.0 ? w + 1.0 : w;
        OK(w < 1.0, "%.0f pulses came too soon", w);
        eng_au_sync(0xFCu, 0);                           /* Stop is at once; the clock may go on */
        run(50);
        OK(!eng_rh_playing(), "Stop does not stop");
        run(2000);
        OK(!eng_rh_playing() && eng_sync_led(), "it does not wait for the leader");
        eng_au_sync(0xFBu, 0);                           /* Continue */
        run(1000);
        OK(eng_rh_playing(), "Continue does not go on");
    }
    for (r = 0; r < JE_NRHYTHM; r++)                     /* from the middle: the song's position, in sixteenths */
        for (t = 0; t < 40u; t += 3u) {
            const uint32_t each = CK_BEAT / RHYTHMS[r].beat, cyc = each * RHYTHMS[r].cycle;
            uint32_t at, off;
            begin(r, 120);
            leading = 1, lead_ms = 60000.0 / 120.0 / 24.0, lead_next = now;
            eng_au_sync(0xF2u, t);
            eng_au_sync(0xFBu, 0);
            run(9000);
            at = eng_rh_pos() * each;                    /* where it is, against where the leader is */
            off = (t * 6u + lead_sent - 1u) % cyc;
            off = (off + cyc - at) % cyc;
            OK(off <= 2u * each || off >= cyc - each, "tape %u from position %u: it stands %u clocks from its leader, of %u", r, t, off, cyc);
        }
    test_takeover();
    test_positions();
    begin(7, 100);                                       /* Stop, and Continue with no position: from where it stopped */
    rh_log = 0;
    leading = 1, lead_ms = 20, lead_next = now;
    eng_au_sync(0xFAu, 0);
    run(20.0 * 24.0 * 5.0 + 10.0);                       /* five beats and a little: clocks 0 to 120 */
    leading = 0;
    eng_au_sync(0xFCu, 0);
    run(700);
    leading = 1, lead_next = now, lead_sent = 0;
    eng_au_sync(0xFBu, 0);
    run(300);
    {
        const uint32_t is = eng_rh_pos() * 6u, want = (121u + lead_sent - 1u) % 96u;
        OK(is <= want && want < is + 8u, "stopped at clock 120 and continued, it is at %u, not %u", is, want);
    }
    begin(7, 100);                                       /* the leader's cable comes out */
    leading = 1, lead_ms = 60000.0 / 140.0 / 24.0, lead_next = now;
    eng_au_sync(0xFAu, 0);
    run(4000);
    leading = 0;
    run(3000);
    npulse = 0;
    run(12000);
    OK(!eng_sync_led() && eng_rh_playing() && eng_rh_tempo_now() == 140u && npulse >= 13u && npulse <= 15u, "alone, it plays at %u (%u pulses)", eng_rh_tempo_now(), npulse);
    for (i = 0; i < 4u; i++) {                           /* who leads whom */
        begin(7, 100);
        eng_sync_mode(i);
        run(1000);
        OK((count(0xF8) > 20u) == (i == SYNC_AUTO || i == SYNC_SEND), "mode %u tells %u clocks", i, count(0xF8));
        leading = 1, lead_ms = 60000.0 / 140.0 / 24.0, lead_next = now;
        eng_au_sync(0xFAu, 0);
        run(3000);
        OK(eng_rh_playing() == (i == SYNC_AUTO || i == SYNC_FOLLOW), "mode %u: a Start is %staken", i, eng_rh_playing() ? "" : "not ");
    }
    begin(7, 100);                                       /* a stray clock or two is nobody */
    leading = 1, lead_ms = 20, lead_next = now;
    run(90);
    leading = 0;
    OK(!eng_sync_led(), "five clocks are taken for a leader");
    printf("sync_check: %d checks, %d failed\n", checks, fails);
    if (!fails)
        printf("sync_check ok\n");
    return fails != 0;
}
