/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* The player's own patterns: cc -O2 -std=c99 -o steps_check app/tests/steps_check.c -lm && ./steps_check
 *   - a copy of any tape at any level plays the same strokes at the same moments as the tape does, the bass with it
 *   - one step put, moved in loudness or taken out changes that stroke and no other; the written pattern is never touched
 *   - how often, strokes more and how late do what they say; a part struck by hand is kept at the nearest place, and heard once
 *   - the mutes, the claps, Light, the fill and the ending work on it as they do on a written one */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define JALSA_TEST
#include "../engine/engine.c"

static int fails, checks;
#define OK(cond, ...) do { checks++; if (!(cond)) { fails++; printf("FAIL " __VA_ARGS__); printf("\n"); } } while (0)

typedef struct { uint32_t tick, kind, vel, place, cycle; } hit_t;
static hit_t hits[20000], was[20000];
static uint32_t nhits, nwas, now, cyc, last_place;
static void hear(uint32_t kind, uint32_t vel)
{
    if (nhits < 20000u)
        hits[nhits++] = (hit_t){now, kind, vel, eng_rh_pos(), cyc + (eng_rh_pos() < last_place)};
}
/* the bass's note is the one the step says, in every maqam, played from the pattern or by hand */
static void test_bass(void);
static void run(uint32_t ticks)
{
    int32_t lr[2 * JT_CTRL];
    while (ticks--) {
        eng_render(lr, JT_CTRL, 4096u);
        now++;
        cyc += eng_rh_pos() < last_place;
        last_place = eng_rh_pos();
    }
}
static void begin(uint32_t r, uint32_t level)          /* everything exact, nothing playing yet */
{
    eng_init();
    rh_log = hear;
    nhits = now = cyc = last_place = 0;
    eng_set_param(EP_HUMAN, 0);
    eng_set_param(EP_BASS_HUMAN, 0);
    eng_rh_rhythm(r);
    eng_rh_level(level);
    eng_rh_tempo(200);
    run(4);
    nhits = now = cyc = last_place = 0;
}
static uint32_t of(uint32_t kind, uint32_t place)      /* strokes of a kind at a place; 99: anywhere */
{
    uint32_t i, n = 0;
    for (i = 0; i < nhits; i++)
        n += hits[i].kind == kind && (place == 99u || hits[i].place == place);
    return n;
}

/* the page's Bass line is heard on every rhythm: on the written pattern, on one whose drum the player changed, and on one whose
 * bass he changed; "with the band" is then his own bass again */
static void test_bass_line(void)
{
    uint32_t r, how, line, i;
    for (r = 0; r < JE_NRHYTHM; r++)
        for (how = 0; how < 3u; how++) {
            uint32_t sum[4], n[4], same = 0;
            for (line = 0; line < 4u; line++) {
                begin(r, 1);
                if (how == 1u)
                    eng_st_set(r, ST_TAK, 1, 9);
                if (how == 2u)
                    eng_st_set(r, ST_BASS, 1, 12u | 1u << 7 | 9u << 10);
                eng_set_param(EP_BASS_LINE, (int32_t)line);
                eng_rh_play(1);
                sum[line] = n[line] = 0;
                while (cyc < 8u)
                    run(8);
                for (i = 0; i < nhits; i++)
                    if (hits[i].kind >= 100u && hits[i].kind < 1000u)
                        n[line]++, sum[line] = sum[line] * 31u + hits[i].kind * 64u + hits[i].place;
                eng_rh_play(0);
            }
            same = (sum[0] == sum[1]) + (sum[1] == sum[2]) + (sum[0] == sum[2]) + 0u;
            OK(!same && n[0] && n[0] < n[2], "rhythm %u, case %u: the bass line's choices sound alike (%u %u %u notes)", r, how, n[0], n[1], n[2]);
            OK(how == 2u ? sum[3] != sum[1] : sum[3] == sum[1], "rhythm %u, case %u: with the band is not the band's", r, how);
        }
}

static void test_bass(void)
{
    uint32_t q, tonic, d;
    for (q = 0; q < JE_NMAQAM; q++)
        for (tonic = 0; tonic < 12u; tonic += 5u) {
            uint32_t off = 0, hand = 0, same = 0, before = 0;
            for (d = 0; d < 22u; d++) {
                tuning_t t;
                begin(7, 1);
                tun_default(&t);
                tun_set_maqam(&t, q, tonic);
                eng_set_tuning(&t);
                eng_st_set(7, ST_BASS, 0, 12u | 1u << 7 | d << 10);
                eng_st_use(7, 1);
                run(2);
                eng_st_hand(ST_BASS, d, 100, 0);
                run(2);
                hand += eng_bass_note() % 12u != eng_degree_pc((int32_t)d - 7);
                eng_rh_play(1);
                run(4);
                off += eng_bass_note() % 12u != eng_degree_pc((int32_t)d - 7);
                same += d && eng_bass_note() == before;
                before = eng_bass_note();
            }
            OK(!off && !hand && !same, "maqam %u on %u: of 22 bass notes %u are others in the pattern, %u by hand, %u do not change", q, tonic, off, hand, same);
        }
}

int main(void)
{
    uint32_t r, l, i, k;
    test_bass();
    test_bass_line();
    for (r = 0; r < JE_NRHYTHM; r++)
        for (l = 0; l < 3u; l++) {
            uint32_t off = 0, loud = 0, low = 0;
            begin(r, l);
            eng_rh_play(1);
            run(16000);
            memcpy(was, hits, sizeof was);
            nwas = nhits;
            begin(r, l);
            eng_st_copy(r, l);
            eng_st_use(r, 1);
            eng_rh_play(1);
            run(16000);
            for (i = 0; i < nwas; i++) {               /* the drums: each has its fellow, within a tick and a decibel */
                if (was[i].kind >= 100u) {
                    low += was[i].cycle == 0u;
                    continue;
                }
                for (k = 0; k < nhits && !(hits[k].kind == was[i].kind && hits[k].tick + 1u >= was[i].tick && hits[k].tick <= was[i].tick + 1u); k++)
                    ;
                off += k == nhits;
                if (k < nhits && abs((int)hits[k].vel - (int)was[i].vel) > 26)
                    loud++;
            }
            for (i = 0, k = 0; i < nhits; i++)
                k += hits[i].kind < 100u;
            for (i = 0; i < nwas; i++)
                k -= was[i].kind < 100u;
            OK(!off && !k, "tape %u, level %u: %u strokes of its copy are missing, %d too many", r, l, off, (int)k);
            OK(!loud, "tape %u, level %u: %u strokes of its copy are not as loud", r, l, loud);
            for (i = 0, k = 0; i < nhits; i++)
                k += hits[i].kind >= 100u && hits[i].cycle == 0u;
            OK(k == low, "tape %u, level %u: the copy's bass plays %u notes in the first cycle, not %u", r, l, k, low);
        }
    /* one step */
    begin(7, 1);
    OK(!eng_st_has(7) && !eng_st_used(7), "a tape has a pattern of the player's before one is made");
    k = eng_st_get(7, ST_CLAP, 5);
    eng_st_set(7, ST_RIQ, 5, 15u);
    OK(eng_st_has(7) && eng_st_used(7) && eng_st_get(7, ST_RIQ, 5) == 15u && eng_st_get(7, ST_CLAP, 5) == k, "the first step does not make the copy it is made in");
    eng_st_set(7, ST_DUM, 0, 0);
    eng_rh_play(1);
    run(20000);
    OK(of(DR_RIQ, 5) >= 4u && !of(DR_DUM, 0) && of(DR_LOW, 0) >= 4u, "a step put or taken out is not heard (%u, %u, %u)", of(DR_RIQ, 5), of(DR_DUM, 0), of(DR_LOW, 0));
    eng_st_use(7, 0);
    run(200);
    nhits = 0;
    run(20000);
    OK(!of(DR_RIQ, 5) && of(DR_DUM, 0) >= 4u, "the written pattern is not what it was");
    eng_st_use(7, 1);
    OK(eng_st_get(7, ST_RIQ, 5) == 15u, "going back to the tape's own loses the player's");
    eng_st_set(7, ST_KA, 1, 9u);
    OK(eng_st_get(7, ST_RIQ, 5) == 15u, "a change after that begins a new copy");
    /* how often */
    for (i = 0; i < 8u; i++) {
        static const uint8_t LO[8] = {99, 60, 35, 12, 48, 48, 23, 23}, HI[8] = {100, 90, 65, 40, 52, 52, 27, 27};
        uint32_t n;
        begin(7, 1);
        eng_st_copy(7, 1);
        eng_st_use(7, 1);
        eng_st_set(7, ST_KA, 1, 12u | i << 4);
        eng_rh_play(1);
        while (cyc < 100u)
            run(16);
        n = of(DR_KA, 1);
        OK(n >= LO[i] && n <= HI[i], "'how often' %u: %u of 100", i, n);
        if (i >= 4u) {
            static const uint8_t AT[8] = {0, 0, 0, 0, 0, 1, 0, 3};
            uint32_t bad = 0, m = i < 6u ? 2u : 4u;
            for (k = 0; k < nhits; k++)
                bad += hits[k].kind == DR_KA && hits[k].place == 1u && hits[k].cycle % m != AT[i];
            OK(!bad, "'how often' %u: %u in the wrong cycle", i, bad);
        }
    }
    /* strokes more, and how late */
    for (i = 0; i < 4u; i++) {
        uint32_t first[2] = {0, 0}, n = 0, place;
        begin(5, 1);
        eng_st_copy(5, 1);
        eng_st_use(5, 1);
        for (k = 0; k < 16u; k++)
            eng_st_set(5, ST_RIQ, k, 0);
        eng_st_set(5, ST_RIQ, 4, 12u | i << 7);
        eng_rh_play(1);
        run(6000);
        for (k = 0, n = 0; k < nhits; k++)
            if (hits[k].kind == DR_RIQ && hits[k].cycle == 1u)
                n++, first[0] = first[0] ? first[0] : hits[k].tick;
        OK(n == i + 1u, "a step of %u strokes plays %u", i + 1u, n);
        place = 44100u * 60u / (JT_CTRL * 200u * RHYTHMS[5].beat);
        eng_st_set(5, ST_RIQ, 4, 12u | 5u << 9);
        begin(5, 1);
        eng_st_copy(5, 1);
        eng_st_use(5, 1);
        for (k = 0; k < 16u; k++)
            eng_st_set(5, ST_RIQ, k, 0);
        eng_st_set(5, ST_RIQ, 4, 12u | i << 7 | 5u << 9);
        eng_rh_play(1);
        run(6000);
        for (k = 0; k < nhits; k++)
            if (hits[k].kind == DR_RIQ && hits[k].cycle == 1u && !first[1])
                first[1] = hits[k].tick;
        OK(first[1] > first[0] + place * 2u / 5u && first[1] < first[0] + place * 3u / 5u, "half a place late comes %d ticks late of %u", (int)(first[1] - first[0]), place);
    }
    /* by hand: every moment of the cycle, one stroke a cycle later at the nearest place, and never two at once */
    for (i = 0; i < 40u; i++) {
        uint32_t n = 0, at = 99, twice = 0;
        begin(5, 1);
        eng_st_copy(5, 1);
        eng_st_use(5, 1);
        for (k = 0; k < 16u; k++)
            eng_st_set(5, ST_RIQ, k, 0);
        eng_rh_play(1);
        run(900u + i * 37u);
        nhits = 0;
        eng_st_hand(ST_RIQ, 7, 100, 1);
        run(2);
        OK(of(DR_RIQ, 99) == 1u, "a part struck by hand is not heard");
        for (k = 0; k < 16u; k++)
            if (eng_st_get(5, ST_RIQ, k))
                n++, at = k;
        OK(n == 1u, "a stroke by hand puts %u steps", n);
        run(700);
        for (k = 0; k < nhits; k++)
            twice += hits[k].kind == DR_RIQ;
        OK(twice == 1u, "a stroke by hand is heard %u times before its cycle is over", twice);
        run(7000);
        OK(of(DR_RIQ, at) >= 2u, "a stroke by hand does not come round again");
    }
    /* the rest of the band's controls */
    begin(7, 1);
    eng_st_copy(7, 1);
    eng_st_use(7, 1);
    eng_rh_mute(RH_DUM | RH_CLAP | RH_BASS);
    eng_rh_play(1);
    run(6000);
    for (i = 0, k = 0; i < nhits; i++)
        k += hits[i].kind >= 100u;
    OK(!of(DR_DUM, 99) && !of(DR_LOW, 99) && !of(DR_CLAP, 99) && !k && of(DR_TAK, 99) > 4u, "the mutes do not hold on the player's pattern");
    eng_rh_mute(0);
    eng_rh_claps(0);
    nhits = 0;
    run(6000);
    OK(!of(DR_CLAP, 99) && of(DR_DUM, 99), "the clappers do not leave");
    eng_rh_level(0);
    run(3000);
    nhits = 0;
    run(6000);
    OK(!of(DR_RIQ, 99) && of(DR_DUM, 99), "Light keeps the riq");
    eng_rh_fill();
    nhits = 0;
    run(3000);
    OK(of(DR_KA, 99) >= 2u, "no fill on the player's pattern");
    eng_rh_end();
    run(6000);
    OK(!eng_rh_playing(), "the ending does not end");
    printf("steps_check: %d checks, %d failed\n", checks, fails);
    if (!fails)
        printf("steps_check ok\n");
    return fails != 0;
}
