/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* The rhythm engine on its own: cc -O2 -std=c99 -o rhythm_check app/tests/rhythm_check.c -lm && ./rhythm_check
 *   - every stroke of every tape and level falls where its line in assets/rhythms/ puts it, at three tempos, and has
 *     not drifted after a minute
 *   - PLAY's first stroke is in the first tick; the tapes without a source stay silent
 *   - the level, the tape, the fill and the ending wait for the cycle; the mutes, the claps and the bass do as told
 *   - the band alone stays under the limiter's ceiling, and dies away after it stops
 * `rhythm_check wav DIR` writes each tape as a WAV to listen to. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define JALSA_TEST
#include "../engine/engine.c"

static int fails, checks;
#define OK(cond, ...) do { checks++; if (!(cond)) { fails++; printf("FAIL " __VA_ARGS__); printf("\n"); } } while (0)

typedef struct { uint32_t tick, kind, vel; } hit_t;
static hit_t hits[40000];
static uint32_t nhits, now_tick;
static void hear(uint32_t kind, uint32_t vel)
{
    if (nhits < 40000u)
        hits[nhits++] = (hit_t){now_tick, kind, vel};
}

static double peak;
static FILE *wav;
static uint32_t wav_n;
static void run(uint32_t ticks)
{
    int32_t lr[2 * JT_CTRL];
    uint32_t i;
    while (ticks--) {
        eng_render(lr, JT_CTRL, 4096u);
        now_tick++;
        for (i = 0; i < JT_CTRL; i++) {
            double x = fabs(lr[2 * i] / 8388608.0);
            if (x > peak)
                peak = x;
            if (wav) {
                int16_t s = (int16_t)(lr[2 * i] >> 8);
                fwrite(&s, 2, 1, wav);
                wav_n++;
            }
        }
    }
}

static double place_ticks(uint32_t r, uint32_t bpm) { return 60.0 * 44100.0 / JT_CTRL / bpm / RHYTHMS[r].beat; }

/* where place p of the line falls, in ticks: the feel moves it inside its pulse */
static double place_at(uint32_t r, uint32_t p, double pt)
{
    uint32_t i, in = p % RHYTHMS[r].steps;
    double t = p - in;
    for (i = 0; i < in; i++)
        t += RHYTHMS[r].dur[i] / 128.0;
    return t * pt;
}

static void start(uint32_t r, uint32_t level, uint32_t bpm)
{
    eng_init();
    rh_log = hear;
    nhits = now_tick = 0;
    peak = 0.0;
    eng_set_param(EP_HUMAN, 0);                              /* exact: the human hand has its own test */
    eng_set_param(EP_BASS_HUMAN, 0);
    eng_rh_rhythm(r);
    eng_rh_level(level);
    eng_rh_tempo(bpm);
    eng_rh_play(1);
}

static uint32_t count(uint32_t kind, uint32_t from, uint32_t to)
{
    uint32_t i, n = 0;
    for (i = 0; i < nhits; i++)
        n += hits[i].kind == kind && hits[i].tick >= from && hits[i].tick < to;
    return n;
}

static void wav_header(FILE *f, uint32_t n)
{
    uint32_t v;
    uint16_t h;
    fseek(f, 0, SEEK_SET);
    fwrite("RIFF", 4, 1, f); v = 36u + 2u * n; fwrite(&v, 4, 1, f); fwrite("WAVEfmt ", 8, 1, f);
    v = 16; fwrite(&v, 4, 1, f); h = 1; fwrite(&h, 2, 1, f); fwrite(&h, 2, 1, f);
    v = 44100; fwrite(&v, 4, 1, f); v = 88200; fwrite(&v, 4, 1, f); h = 2; fwrite(&h, 2, 1, f); h = 16; fwrite(&h, 2, 1, f);
    fwrite("data", 4, 1, f); v = 2u * n; fwrite(&v, 4, 1, f);
}

int main(int argc, char **argv)
{
    static const uint32_t BPM[3] = {60, 0, 240};
    uint32_t r, l, t, i;
    if (argc > 2 && !strcmp(argv[1], "wav")) {              /* two cycles or more of each level, a fill, the ending */
        for (r = 0; r < JE_NRHYTHM; r++) {
            char path[512];
            uint32_t cyc, n;
            if (!eng_rh_has(r))
                continue;
            snprintf(path, sizeof path, "%s/rhythm_%u.wav", argv[2], (unsigned)r + 1u);
            wav = fopen(path, "wb");
            wav_n = 0;
            fseek(wav, 44, SEEK_SET);
            start(r, 0, RHYTHMS[r].tempo);
            cyc = (uint32_t)(place_ticks(r, RHYTHMS[r].tempo) * RHYTHMS[r].cycle);
            n = 4u * 44100u / JT_CTRL / cyc + 1u;
            n += n & 1u;
            run(n * cyc - 40u);
            eng_rh_level(1);
            run((n + 2u) * cyc);
            eng_rh_level(2);
            run(n * cyc);
            eng_rh_fill();
            run(cyc / 2u);
            eng_rh_end();
            run(cyc + 3000u);
            wav_header(wav, wav_n);
            fclose(wav);
            wav = 0;
        }
        return 0;
    }
    for (r = 0; r < JE_NRHYTHM; r++) {
        if (!eng_rh_has(r)) {
            start(r, 1, 120);
            run(6000);
            OK(!nhits && !eng_rh_playing() && peak == 0.0, "tape %u has no source and is not silent", r + 1u);
            OK(RHYTHMS[r].status == 0, "tape %u has no line and says it has a source", r + 1u);
            continue;
        }
        OK(RHYTHMS[r].status != 0, "tape %u plays without a source", r + 1u);
        for (l = 0; l < 3u; l++)
            for (t = 0; t < 3u; t++) {
                uint32_t bpm = BPM[t] ? BPM[t] : RHYTHMS[r].tempo, len = RHYTHMS[r].len[l], bad = 0, seen = 0, want = 0;
                const uint8_t *line = RHY_STEPS + RHYTHMS[r].at[l];
                double pt = place_ticks(r, bpm), worst = 0.0;
                uint32_t places = (uint32_t)(60.0 * 44100.0 / JT_CTRL / pt);      /* a minute of it */
                start(r, l, bpm);
                eng_rh_claps(0);
                eng_rh_bass(0);
                run((uint32_t)(places * pt) - 2u);
                for (i = 0; i < places; i++) {              /* the main hand, the low drums, the riq */
                    const uint32_t p = i % RHYTHMS[r].cycle, lo = RHY_LOW[r][p];
                    want += line[i % len] != 0;
                    want += lo == 4u ? 2u : (uint32_t)(lo == 1u || lo == 2u || (lo && l));
                    want += l && RHY_RIQ[r][p];
                }
                for (i = 0; i < nhits; i++) {
                    uint32_t p = (uint32_t)(hits[i].tick / pt + 0.5), c = line[p % len];
                    double off = fabs(hits[i].tick - place_at(r, p, pt));
                    uint32_t kind = c == 1u || c == 3u ? DR_DUM : c == 2u || c == 4u ? DR_TAK : DR_KA;
                    seen++;
                    if (hits[i].kind >= DR_LOW) {
                        const uint32_t q = p % RHYTHMS[r].cycle, lo = RHY_LOW[r][q];
                        bad += off > 4.0 || (hits[i].kind == DR_RIQ ? !RHY_RIQ[r][q] : (lo != 4u && hits[i].kind != (lo == 1u ? DR_LOW : DR_MID)) || !lo);
                    } else if (!c || kind != hits[i].kind || off > 4.0)
                        bad++;
                    if (off > worst)
                        worst = off;
                }
                OK(!bad && seen == want, "tape %u level %u at %u: %u strokes of %u, %u out of place, worst %.1f ticks", r + 1u, l, bpm, seen, want, bad, worst);
                OK(nhits && hits[0].tick == 0, "tape %u: the first stroke is not in PLAY's first tick", r + 1u);
            }
        {                                                   /* with everything on: under the ceiling, and it dies away */
            start(r, 2, RHYTHMS[r].tempo);
            eng_rh_claps(4);
            run(16000);
            OK(peak > 0.05 && peak < 0.892, "tape %u, everybody: the peak is %.3f", r + 1u, peak);
            eng_rh_play(0);
            run(8000);
            peak = 0.0;
            run(500);
            OK(!eng_rh_playing() && peak < 0.0005, "tape %u stopped, and 3 s later still sounds (%.5f)", r + 1u, peak);
        }
    }
    {                                                       /* Khaliji, light: D..T ..D. ...T ..D. ; the claps and the bass */
        double pt = place_ticks(7, 100);
        uint32_t cyc = (uint32_t)(16.0 * pt);
        start(7, 0, 100);
        eng_rh_claps(1);
        run(cyc * 4u - 4u);
        OK(count(DR_CLAP, 0, now_tick) == 8u, "one pair of hands claps twice a cycle: %u in four", count(DR_CLAP, 0, now_tick));
        OK(count(100 + 38, 0, now_tick) == 8u && count(100 + 33, 0, now_tick) == 4u, "the light bass: D twice and the A under it, each cycle (%u, %u)",
           count(100 + 38, 0, now_tick), count(100 + 33, 0, now_tick));
        OK(eng_rh_nclap() == 8u && eng_rh_npulse() == 8u, "the screen's counts: %u claps, %u pulses", eng_rh_nclap(), eng_rh_npulse());
        eng_rh_claps(0);
        eng_rh_bass(0);
        eng_rh_mute(RH_DUM);
        nhits = 0;
        run(cyc * 2u);
        OK(count(DR_CLAP, 0, now_tick) == 0u && count(DR_DUM, 0, now_tick) == 0u && count(DR_TAK, 0, now_tick) == 4u && !count(DR_LOW, 0, now_tick) && !count(DR_MID, 0, now_tick), "dum muted, nobody claps, no bass: only the tak");
        eng_rh_mute(0);
        /* a new level and a new tape wait for the cycle */
        start(7, 0, 100);
        run(cyc / 2u);
        eng_rh_level(2);
        run(cyc / 2u - 20u);
        OK(count(DR_KA, 0, now_tick) == 0u, "the level changed inside the cycle");
        run(cyc / 2u);
        OK(count(DR_KA, 0, now_tick) > 0u, "the level did not change at the cycle's end");
        eng_rh_rhythm(6);
        OK(eng_rh_now() == 7u, "the tape changed at once");
        run(cyc);
        OK(eng_rh_now() == 6u && eng_rh_playing(), "the tape did not change at the cycle's end");
        {   /* wherever in the cycle it is asked for, on every rhythm, a fill comes: at the end of this one or of the next, whole or nearly */
            uint32_t r, place;
            for (r = 0; r < JE_NRHYTHM; r++)
                for (place = 0; place < RHYTHMS[r].cycle; place++) {
                    uint32_t was = place, crossed = 0;
                    start(r, 0, 100);                    /* (light: its line has no light strokes of its own) */
                    while (eng_rh_pos() != place)
                        run(1);
                    eng_rh_fill();
                    nhits = 0;
                    while (crossed < 3u) {
                        run(1);
                        crossed += eng_rh_pos() < was;
                        was = eng_rh_pos();
                    }
                    OK(count(DR_KA, 0, now_tick) >= 1u, "rhythm %u: a fill asked for at place %u is lost", r, place);
                }
        }
        {   /* everybody lands once on the dum after a fill, and never on a start: stopped in the cycle after one, or in the fill itself,
             * and started again, the band begins as it always does */
            uint32_t r, how;
            for (r = 0; r < JE_NRHYTHM; r++) {
                uint32_t plain[3] = {0}, got[3];
                for (how = 0; how < 4u; how++) {
                    start(r, 1, 100);
                    if (how) {
                        uint32_t was = 0, crossed = 0, landed;
                        run(20);
                        eng_rh_fill();
                        while (crossed < (how == 3u ? 0u : 1u) || (how == 3u && eng_rh_pos() + 2u < RHYTHMS[r].cycle)) {
                            nhits = 0;
                            run(1);
                            crossed += eng_rh_pos() < was;
                            was = eng_rh_pos();
                        }
                        landed = count(DR_MID, 0, now_tick + 1u);
                        OK(how == 3u || landed, "rhythm %u: nobody lands after the fill", r);
                        run(how == 2u ? 400u : 20u);
                        eng_rh_play(0);
                        run(50);
                        nhits = 0;
                        eng_rh_play(1);
                    }
                    run(20);
                    got[0] = count(DR_MID, 0, now_tick + 1u), got[1] = count(DR_CLAP, 0, now_tick + 1u), got[2] = count(DR_DUM, 0, now_tick + 1u);
                    if (!how)
                        plain[0] = got[0], plain[1] = got[1], plain[2] = got[2];
                    OK(!memcmp(plain, got, sizeof got), "rhythm %u, case %u: started again after a fill, the band begins with %u low, %u claps, %u dums, not %u, %u, %u", r,
                       how, got[0], got[1], got[2], plain[0], plain[1], plain[2]);
                }
            }
        }
        /* the fill adds strokes to the second half, and only to this cycle; the ending is one stroke on the first place */
        start(7, 0, 100);
        eng_rh_claps(0);
        run(20);
        eng_rh_fill();
        run(cyc - 40u);
        OK(count(DR_KA, 0, now_tick) + count(DR_TAK, 0, now_tick) >= 3u, "the fill is not there");
        nhits = 0;
        run(cyc);
        OK(count(DR_KA, 0, now_tick) == 0u, "the fill went on into the next cycle");
        eng_rh_end();
        nhits = 0;
        i = now_tick;
        run(cyc);
        OK(!eng_rh_playing() && nhits >= 2u && hits[nhits - 1u].kind == 138u && hits[nhits - 2u].kind == DR_LOW &&
           fabs((double)hits[nhits - 1u].tick - 2.0 * 16.0 * pt) < 4.0, "the ending is not one stroke and the tonic on the first place");
        nhits = 0;
        run(cyc);
        OK(!nhits, "strokes after the ending");
    }
    {                                                       /* the bass is in the key: every line, maqam, tonic and flip */
        uint32_t q, l, mq, k, off = 0, unlike = 0, high = 0, n = 0, flips;
        for (q = 0; q < JE_NRHYTHM; q++)
            for (l = 0; l < 3u; l++) {
                const uint8_t *p = BASS_STEPS + BASS_LINES[q].at[l];
                const uint32_t len = BASS_LINES[q].len[l];
                uint32_t rests = 0, notes = 0;
                OK(len % RHYTHMS[q].cycle == 0u && len >= RHYTHMS[q].cycle, "rhythm %u: a bass line of %u places", q, len);
                OK(p[0] >= 16u && bass_leans((int32_t)(p[0] & 63u) - 23) == 0, "rhythm %u, line %u: the bass does not start on the tonic", q, l);
                for (k = 0; k < len; k++)
                    notes += p[k] >= 16u, rests += p[k] == 0u || p[k] == 2u;
                OK(notes >= 2u && (l == 2u || rests), "rhythm %u, line %u: %u notes and no air", q, l, notes);
                for (mq = 0; mq < JE_NMAQAM; mq++)
                    for (k = 0; k < 12u; k++)
                        for (flips = 0; flips < 2u; flips++) {
                            uint32_t j, mask;
                            tuning_t tt;
                            tun_default(&tt);
                            tun_set_maqam(&tt, mq, k);
                            if (flips)
                                tun_flip(&tt, (k + 7u) % 12u);          /* the player takes the fifth a quarter tone down, or back */
                            tun_now = tt;
                            mask = tun_scale_mask(&tt);
                            bass.root = 0;
                            for (j = 0; j < len; j++) {
                                int32_t d, note, c;
                                if (p[j] < 16u)
                                    continue;
                                d = bass_leans((int32_t)(p[j] & 63u) - 23);
                                note = bass_degree(d);
                                n++;
                                off += !(mask >> (uint32_t)(note % 12) & 1u);
                                high += note < 29 || note > 64;
                                c = tun_cents(&tt, note) - tun_cents(&tt, 36 + (int32_t)k);     /* against the tonic, as it sounds */
                                c = ((c % 1200) + 1200) % 1200;
                                d = ((int32_t)(p[j] & 63u) - 23 + 14) % 7;
                                if (d == 3 || d == 4)
                                    unlike += !(c < 1 || c > 1199 || (c > 480 && c < 520) || (c > 680 && c < 720));
                            }
                        }
            }
        OK(n > 40000u && !off && !high, "the bass: %u of %u notes outside the maqam, %u outside its strings", off, n, high);
        OK(!unlike, "the bass leans %u times on a note that does not agree with the tonic", unlike);
        eng_init();
    }
    {                                                       /* and heard: with another tonic, the line moves with it */
        tuning_t t2;
        start(7, 1, 100);
        run(400);
        OK(count(100 + 38, 0, now_tick) == 1u, "on D the bass does not start on D");
        tun_default(&t2);
        tun_set_maqam(&t2, MQ_BAYATI, 9u);
        eng_set_tuning(&t2);
        nhits = 0;
        run(12000);
        OK(count(100 + 33, 0, now_tick) >= 2u && !count(100 + 38 + 12, 0, now_tick), "the tonic is A now, and the bass is not on A");
    }
    {                                                       /* the bass muted in the middle of a cycle comes back in its place */
        uint32_t k, was = 0;
        start(7, 1, 165);
        for (k = 0; k < 3000u; k++) {
            run(1);
            if (k == 200u)
                eng_rh_bass(0);
            if (k == 700u)
                eng_rh_bass(1);
            was += bass.pos % RHYTHMS[7].cycle != (rh.pos + 1u) % RHYTHMS[7].cycle;
        }
        OK(!was, "the bass lost its place while it was off (%u ticks)", was);
    }
    {                                                       /* the low drums ring on the tonic or its true fifth or fourth, near their own pitch */
        uint32_t mq, tonic, k, j, off = 0, far = 0, n = 0;
        const tuning_t was = tun_now;
        double worst = 0.0, most = 0.0;
        for (mq = 0; mq < JE_NMAQAM; mq++)
            for (tonic = 0; tonic < 12u; tonic++) {
                tun_default(&tun_now);
                tun_set_maqam(&tun_now, mq, tonic);
                bass.root = 0;
                for (k = 0; k < 3u; k++)
                    for (j = 0; j < 2u; j++) {
                        const drum_sound_t *d = &LOWS[k][j];
                        const double hz = (d->take == KIT_LOW ? 72.0 : 151.0) * low_speed(d) / 4096.0;
                        const double c = 6900.0 + 1200.0 * log2(hz / 440.0), moved = fabs(1200.0 * log2((double)low_speed(d) / d->speed));
                        const double e1 = fabs(remainder(c - tun_cents(&tun_now, 60 + (int32_t)tonic), 1200.0));
                        const double e5 = fabs(remainder(c - tun_cents(&tun_now, 60 + (int32_t)tonic) - 700.0, 1200.0));
                        const double e4 = fabs(remainder(c - tun_cents(&tun_now, 60 + (int32_t)tonic) - 500.0, 1200.0));
                        const double e = e1 < e5 ? (e1 < e4 ? e1 : e4) : (e5 < e4 ? e5 : e4);
                        off += e > 25.0, far += moved > 620.0, n++;
                        worst = e > worst ? e : worst, most = moved > most ? moved : most;
                    }
            }
        tun_now = was;
        OK(!off && !far, "%u of %u low drums out of the maqam (worst %.0f cents), %u too far from their own pitch (%.0f)", off, n, worst, far, most);
        printf("the low drums: at worst %.0f cents from the note, moved by %.0f at most\n", worst, most);
    }
    {                                                       /* a song stopped in its high part leaves the bass on the tonic */
        uint32_t k, raised = 0;
        start(7, 1, 240);
        eng_set_param(EP_SONG_SEED, 3);
        eng_song(1, 0);
        for (k = 0; k < 60000u && !raised; k++)
            run(1), raised = bass.root != 0;
        OK(raised, "the song never moved the bass's root");
        eng_song(0, 0);
        run(200);
        OK(!bass.root && eng_rh_playing(), "the song is over and the bass still stands on degree %d", bass.root);
    }
    {                                                       /* the accents: a full stroke is as loud as its place says */
        uint32_t q, k, loud = 0;
        for (q = 0; q < JE_NRHYTHM; q++)
            for (k = 0; k < RHYTHMS[q].cycle; k++) {
                OK(RHY_ACC[q][k] >= 64u && RHY_ACC[q][k] <= 256u, "rhythm %u, place %u: an accent of %u", q, k, RHY_ACC[q][k]);
                loud += RHY_ACC[q][k] == 256u;
            }
        OK(RHY_ACC[1][11] == 256u && RHY_ACC[1][14] < 190u, "the Khobeiti's first high stroke of its second half is not its strongest");
        for (q = 0; q < JE_NRHYTHM; q++) {                  /* two low drums in every rhythm, never one alone (the reference) */
            uint32_t big = 0, answer = 0;
            for (k = 0; k < RHYTHMS[q].cycle; k++)
                big += RHY_LOW[q][k] == 1u || RHY_LOW[q][k] == 4u, answer += RHY_LOW[q][k] > 1u;
            OK(answer && (big || RHYTHMS[q].kit == 2u), "rhythm %u: %u strokes of the big drum, %u of the other", q, big, answer);
        }
        OK(RHY_LOW[3][14] == 1u && RHY_LOW[3][12] == 2u && RHY_LOW[3][10] == 2u, "the rumba's low drums are not where the reference has them");
        {   /* the two zirs of Dag Alzeer: together, or the smaller one, never the same note; and the bright stroke is off the beat */
            uint32_t m, t, big, small, near = 0;
            tuning_t tn;
            for (m = 0; m < JE_NMAQAM; m++)
                for (t = 0; t < 12u; t++) {
                    tun_default(&tn);
                    tun_set_maqam(&tn, m, t);
                    tun_now = tn;
                    big = low_speed(&LOWS[3][0]), small = low_speed(&LOWS[3][1]);
                    near += small * 8u < big * 9u || small > big * 2u || big < 2900u || big > 5800u;
                }
            OK(!near, "Dag Alzeer: in %u tunings the two zirs are too near or too far", near);
            for (k = 0, near = 0; k < 12u; k++)
                near += (RHY_STEPS[RHYTHMS[8].at[1] + k] == 2u) != (k % 3u == 1u);
            OK(!near, "Dag Alzeer: %u bright strokes are not on the second of three", near);
        }
        OK(RHY_ACC[2][11] == 256u && RHY_ACC[2][14] < 190u, "the Dosari's accent is not on the third place of its second half");
        OK(loud > 60u, "too few full strokes");
    }
    {                                                       /* the balance: the keys alone, the band alone */
        start(7, 1, 100);
        eng_rh_balance(-8);
        run(3000);
        peak = 0.0;
        run(6000);
        OK(peak < 0.0005, "the band is heard with the balance all the way to the keys (%.5f)", peak);
        eng_rh_balance(8);
        eng_rh_play(0);
        run(9000);
        eng_note_on(62, 100);
        peak = 0.0;
        run(2000);
        OK(peak < 0.0005, "the keys are heard with the balance all the way to the band (%.5f)", peak);
    }
    printf("rhythm_check: %d checks, %d failed\n", checks, fails);
    if (!fails)
        printf("rhythm_check ok\n");
    return fails != 0;
}
