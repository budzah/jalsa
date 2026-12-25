/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* The effects and what plays by itself: cc -O2 -std=c99 -o seq_check app/tests/seq_check.c -lm && ./seq_check
 *   - the echo comes back when the tempo says, the room dies away, the FX button leaves the dry sound alone, and with
 *     everything at its most nothing runs away and the ceiling holds
 *   - a loop plays back what was played, at its own length, in its own voice, with no note left hanging
 *   - a song's phrases rest where the maqam rests, go by step, and fall on the rhythm's own places
 *   - the band's notes sent out all end
 *   - a song is in the maqam, has its parts in order, is the same for the same number, and ends on the tonic
 *   - drone, accompaniment, ornaments, layer, intro and sync start do what they say */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define JALSA_TEST
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#include "../engine/engine.c"

static int fails, checks;
#define OK(cond, ...) do { checks++; if (!(cond)) { fails++; printf("FAIL " __VA_ARGS__); printf("\n"); } } while (0)

static double *buf[2];
static uint32_t nbuf;
static double peak;
static void render(uint32_t n)                    /* n samples, kept from the start of buf */
{
    int32_t lr[256];
    uint32_t i, k;
    peak = 0.0;
    nbuf = 0;
    for (i = 0; i < n; i += 128) {
        eng_render(lr, 128, 4096u);
        for (k = 0; k < 256u; k++) {
            double x = lr[k] / 8388608.0;
            if (nbuf + k / 2u < 44100u * 12u)
                buf[k & 1u][nbuf + k / 2u] = x;
            if (fabs(x) > peak)
                peak = fabs(x);
        }
        nbuf += 128;
    }
}
static double rms(uint32_t side, uint32_t at, uint32_t n)
{
    double s = 0.0;
    uint32_t i;
    for (i = 0; i < n; i++)
        s += buf[side][at + i] * buf[side][at + i];
    return sqrt(s / n);
}

static struct { uint32_t t, kind, vel; } hits[8192];
static uint32_t nhits, tick0;
static void ear(uint32_t kind, uint32_t vel)
{
    if (nhits < 8192u)
        hits[nhits].t = tp.t, hits[nhits].kind = kind, hits[nhits++].vel = vel;
}
static uint32_t heard(uint32_t part) { uint32_t i, n = 0; for (i = 0; i < nhits; i++) n += hits[i].kind / 1000u == part; return n; }

static void fresh(uint32_t patch)
{
    tuning_t t;
    eng_init();
    tun_default(&t);
    eng_set_tuning(&t);
    eng_set_patch(patch);
    rh_log = ear;
    nhits = 0;
    (void)tick0;
}

static void test_fx(void)
{
    static double dry[44100 * 2];
    uint32_t i, k, best = 0;
    double top = 0.0, a, b;
    /* the echo: a claps-free pluck, then silence, then the pluck again after 3/4 of a pulse at 120: 375 ms */
    fresh(1);
    eng_rh_tempo(120);
    eng_set_param(EP_SHAPE(ROLE_KEYS, SHP_RELEASE), 0);
    eng_note_on(74, 110);
    render(1280);
    eng_note_off(74);
    render(44100 * 2);
    for (i = 0; i < 44100u * 2u; i++)
        dry[i] = buf[0][i];
    fresh(1);
    eng_rh_tempo(120);
    eng_set_param(EP_ECHO, 15);
    eng_set_param(EP_ECHO_TIME, 3);
    eng_set_param(EP_ECHO_FB, 6);
    render(44100);                                /* the tape winds to its place first */
    eng_note_on(74, 110);
    render(1280);
    eng_note_off(74);
    render(44100 * 2);
    for (i = 2000; i < 60000u; i++)               /* what is not in the dry sound: where it begins */
        if (fabs(buf[0][i] - dry[i]) > top)
            top = fabs(buf[0][i] - dry[i]);
    for (best = 0; best < 60000u && fabs(buf[0][best] - dry[best]) < top * 0.1; best++)
        ;
    best += 1280u;                                /* (the buffer begins when the key was let go) */
    OK(best > 16400u && best < 16800u, "the echo of 3/4 of a pulse at 120 comes after %.0f ms, not 375", best / 44.1);
    /* the room: louder tail than dry, dies, and the sides differ */
    fresh(0);
    eng_set_param(EP_ROOM, 15);
    eng_set_param(EP_ROOM_SIZE, 8);
    render(4096);
    eng_note_on(62, 120);
    render(4410);
    eng_note_off(62);
    render(44100 * 6);
    a = rms(0, 30000, 4000);
    b = rms(0, 44100 * 5, 4000);
    OK(a > 0.0004 && b < a * 0.05, "the room: %.5f after 0.7 s, %.6f after 5 s", a, b);
    for (i = 0, top = 0.0; i < 20000u; i++)
        top += fabs(buf[0][10000 + i] - buf[1][10000 + i]);
    OK(top / 20000.0 > 0.0002, "the room is the same in both ears");
    /* the FX button: dry again, to the bit, once the tails are over */
    fresh(1);
    for (i = EP_ECHO; i <= EP_HISS; i++)
        eng_set_param(i, i == EP_ECHO_TIME ? 3 : 8);
    render(44100);
    eng_fx(0);
    render(44100 * 8);
    OK(peak < 0.02 && fx.on == 0 && rms(0, 44100 * 7, 4000) == 0.0, "FX off, and something is still heard (%.6f)", rms(0, 44100 * 7, 4000));
    eng_note_on(74, 110);
    render(8000);
    for (i = 0, top = 0.0; i < 8000u; i++)
        top += fabs(buf[0][i] - buf[1][i]);
    OK(peak > 0.02 && top == 0.0, "FX off: the sides differ");
    /* the echo time in range for every tempo */
    for (i = 40; i <= 240u; i++)
        for (k = 0; k < 6u; k++)
            OK(echo_len(k, i) > 300u && echo_len(k, i) <= EC_LEN - 600u, "echo %u at %u: %u samples", k, i, echo_len(k, i));
    /* each voice's level stays within 3 dB through the tape at its warmest */
    for (k = 0; k < 8u; k++) {
        fresh(k);
        eng_note_on(62, 100);
        render(20480);
        a = rms(0, 4000, 16000);
        fresh(k);
        eng_set_param(EP_WARMTH, 15);
        render(12800);
        eng_note_on(62, 100);
        render(20480);
        b = rms(0, 4000, 16000);
        OK(b > a * 0.7 && b < a * 1.45, "voice %u through the tape: %.4f, dry %.4f", k, b, a);
    }
}

static void test_all_at_once(void)                /* everything on, everything moving, for two minutes */
{
    uint32_t i, r = 1;
    fresh(0);
    for (i = 0; i < EP_N; i++)
        if (i != EP_TONE && i != EP_BASS_OCT && i != EP_LAYER_OCT)
            eng_set_param(i, i == EP_ECHO_TIME ? 4 : i <= EP_LV_SONG ? 15 : i == EP_FILL_LEN ? 2 : i == EP_BASS_LINE ? 2 : i == EP_BASS_SOUND ? 0 : i == EP_BAND || i == EP_BUSY || i == EP_ORN ? 3 : 8);
    eng_set_param(EP_LOOP_LEN, 0);
    eng_set_param(EP_LOOP_Q, 1);
    eng_set_param(EP_SONG_FORM, 1);
    eng_rh_play(1);
    for (i = 0; i < 6000u; i++) {
        r = r * 1664525u + 1013904223u;
        switch (r >> 27) {
        case 0: eng_note_on(40 + (int32_t)(r >> 8 & 63u), 127); break;
        case 1: eng_note_off(40 + (int32_t)(r >> 8 & 63u)); break;
        case 2: eng_rh_rhythm(r >> 9 & 7u); break;
        case 3: eng_rh_tempo(40 + (r >> 9 & 127u)); break;
        case 4: eng_loop_tap(); break;
        case 5: if (r >> 9 & 1u) eng_loop_erase(); break;
        case 6: eng_song(1, r); break;
        case 7: eng_set_param(EP_ORN, (int32_t)(r >> 9 & 3u)); break;
        case 8: eng_set_patch(r >> 9 & 7u); break;
        case 9: if (r >> 12 & 1u) eng_fx((int)(r >> 9 & 1u)); break;
        case 10: eng_set_param(EP_ECHO_TIME, (int32_t)(r >> 9) % 6); break;
        case 11: eng_set_param(EP_LAYER, (int32_t)((r >> 9) % 9u)); break;
        case 12: if (!(r >> 9 & 7u)) eng_rh_play(0); break;
        case 13: eng_rh_play(1); break;
        case 14: eng_set_bend((int32_t)(r >> 9 & 255u) - 128); break;
        case 15: eng_rh_level(r >> 9 & 3u); break;
        case 16: eng_guard((r >> 9) % 3u); break;
        case 18: eng_set_param(EP_BASS_SOUND, (int32_t)((r >> 9) % NBASS)); break;
        case 17: eng_set_param(EP_BRIGHT, (int32_t)((r >> 9) % 17u) - 8); break;
        default: break;
        }
        render(896);
        if (peak > 0.8913)
            break;
    }
    OK(i == 6000u, "everything at once: %.4f at step %u", peak, i);
    eng_rh_play(0);
    eng_all_off();
    eng_set_param(EP_BAND, 0);
    eng_set_param(EP_HISS, 0);
    eng_set_param(EP_ORN, 0);
    eng_fx(0);
    render(44100 * 25);
    render(4410);
    OK(!eng_voices() && !eng_band_voices(), "%u and %u voices hang", eng_voices(), eng_band_voices());
    OK(peak < 0.0002, "it does not fall silent (%.5f)", peak);
}

static void test_loops(void)
{
    uint32_t i, n;
    /* with the rhythm: Khaliji at 240, one cycle is four beats, 1 s; two cycles long */
    fresh(1);
    eng_rh_rhythm(7);
    eng_rh_tempo(240);
    eng_set_param(EP_LOOP_LEN, 1);
    eng_rh_play(1);
    render(22050);
    eng_loop_tap();
    render(128);
    OK(eng_loop_state(0) == LOOP_WAIT, "REC does not wait for the cycle (%u)", eng_loop_state(0));
    render(26000);
    OK(eng_loop_state(0) == LOOP_REC, "the take has not begun (%u)", eng_loop_state(0));
    eng_note_on(62, 100);
    render(11008);
    eng_note_off(62);
    eng_note_on(65, 90);
    render(11008);
    eng_set_patch(3);                             /* the loop keeps the voice it was played on */
    render(66048);                                /* 65 is still held when the take ends */
    OK(eng_loop_state(0) == LOOP_PLAY, "the loop does not play (%u)", eng_loop_state(0));
    nhits = 0;
    render(44100 * 8);
    n = heard(PT_LOOP1);
    OK(n >= 7u && n <= 9u, "in four rounds of a two-note loop %u notes are heard", n);
    for (i = 0; i < nhits; i++)
        if (hits[i].kind / 1000u == PT_LOOP1)
            OK(hits[i].kind % 1000u == 62u || hits[i].kind % 1000u == 65u, "the loop plays %u", hits[i].kind % 1000u);
    for (i = JE_NLIVE; i < JE_NVOICE; i++)
        if (voices[i].on && vpart[i] == PT_LOOP1)
            OK(voices[i].p == &PATCHES[1], "the loop changed its voice");
    eng_loop_tap();                               /* the second loop waits and records over the first */
    render(44100);
    eng_note_on(69, 100);
    render(5120);
    eng_note_off(69);
    render(44100 * 3);
    OK(eng_loop_state(1) == LOOP_PLAY, "the second loop: %u", eng_loop_state(1));
    eng_loop_tap();
    render(1280);
    OK(eng_loop_state(0) == LOOP_MUTED && eng_loop_state(1) == LOOP_MUTED, "REC with two loops does not silence them");
    nhits = 0;
    render(44100 * 3);
    OK(!heard(PT_LOOP1) && !heard(PT_LOOP2), "silenced loops play");
    eng_loop_tap();
    eng_loop_erase();
    render(1280);
    OK(eng_loop_state(0) == LOOP_PLAY && eng_loop_state(1) == LOOP_EMPTY, "REC held does not erase the last loop");
    eng_rh_play(0);
    nhits = 0;
    render(44100 * 4);
    OK(!heard(PT_LOOP1) && !eng_band_voices(), "PLAY stopped, the loop did not");
    /* with no rhythm: it starts with the first note, and comes round in time */
    fresh(2);
    eng_rh_rhythm(7);
    eng_rh_tempo(240);
    eng_loop_tap();
    render(30000);
    eng_note_on(62, 100);
    render(8000);
    eng_note_off(62);
    render(44100);
    nhits = 0;
    render(44100 * 4);
    OK(heard(PT_LOOP1) == 4u, "a free loop of a second, four seconds: %u notes", heard(PT_LOOP1));
    eng_all_off();
    render(44100);
    nhits = 0;
    render(44100 * 2);
    OK(!heard(PT_LOOP1), "HOME does not stop a free loop");
}

/* a recorded line's notes as pairs: every start has its end after it, inside the loop. Returns the pairs' count */
static uint32_t pairs(const line_t *l, uint32_t *first, uint32_t *length)
{
    uint32_t i, k, n = 0;
    for (i = 0; i < l->n; i++) {
        if (!l->ev[i].vel)
            continue;
        for (k = i + 1u; k < l->n && !(l->ev[k].note == l->ev[i].note && !l->ev[k].vel); k++)
            ;
        OK(k < l->n && l->ev[k].t > l->ev[i].t && l->ev[k].t < l->len, "a note at %u has no end after it", l->ev[i].t);
        if (k < l->n && !n++)
            *first = l->ev[i].t, *length = l->ev[k].t - l->ev[i].t;
    }
    return n;
}

static void test_loop_places(void)                /* short notes, put onto the pattern's places, keep their length */
{
    static const uint16_t AT[7][2] = {{40, 45}, {20, 23}, {70, 120}, {120, 126}, {250, 300}, {500, 505}, {490, 511}};   /* played, let go */
    uint32_t i, q, rhythm, r = 7;
    for (q = 0; q < 2u; q++)
        for (i = 0; i < 7u; i++) {
            uint32_t first = 0, length = 0, want;
            fresh(1);
            eng_rh_rhythm(7);
            eng_set_param(EP_LOOP_Q, (int32_t)q);
            eng_rh_play(1);
            render(128);
            lp_begin(&lps[0], tp.t);
            tp.t = lps[0].org + AT[i][0];
            lp_note(62, 100);
            tp.t = lps[0].org + AT[i][1];
            lp_note(62, 0);
            OK(pairs(&lps[0], &first, &length) == 1u, "one note recorded is not one note");
            want = AT[i][0];
            if (q) {                              /* the nearest place of the pattern, feel and all; past the end is the start */
                uint32_t k, d = 9999u;
                for (k = 0; k <= 16u; k++) {
                    const uint32_t at = place_time(&RHYTHMS[7], k), e = at > AT[i][0] ? at - AT[i][0] : AT[i][0] - at;
                    if (e < d)
                        d = e, want = at % 512u;
                }
            }
            OK(first == want, "a note at %u is put at %u, not %u", AT[i][0], first, want);
            want = (uint32_t)(AT[i][1] - AT[i][0]);
            want = want > LP_SHORT ? want : LP_SHORT;
            OK(length == want || first + want >= 512u, "a note of %u held %u is %u long", AT[i][0], AT[i][1] - AT[i][0], length);
        }
    for (rhythm = 0; rhythm < JE_NRHYTHM; rhythm++)       /* many notes on every rhythm, some held past the end, more than fit */
        for (i = 0; i < 12u; i++) {
            uint32_t a = 0, b = 0, s, down = 0;
            fresh(1);
            eng_rh_rhythm(rhythm);
            eng_set_param(EP_LOOP_Q, 1);
            eng_set_param(EP_LOOP_LEN, (int32_t)(i & 3u));
            eng_rh_play(1);
            render(128);
            lp_begin(&lps[0], tp.t);
            for (s = 0; s < lps[0].len; s += 1u + (r >> 28)) {
                r = r * 1664525u + 1013904223u;
                tp.t = lps[0].org + s;
                lp_note(50 + (int32_t)(r >> 20 & 15u), r >> 18 & 1u ? 90u : 0u);
                down++;
            }
            tp.t = lps[0].org + lps[0].len;
            lp_tick();
            OK(lps[0].state == LP_PLAY && lps[0].n <= LINE_MAX && !lp_held && down > 20u, "rhythm %u: the take did not end well", rhythm);
            {   /* as many ends as starts, and none sounds for the whole loop by mistake */
                int32_t open = 0;
                for (s = 0; s < lps[0].n; s++)
                    open += lps[0].ev[s].vel ? 1 : -1;
                OK(!open, "rhythm %u: %d notes without an end", rhythm, open);
            }
            (void)a, (void)b;
        }
}

/* the four roles' envelopes (engine/shape.c): each setting does its work at both ends on what is bowed and what is plucked, and a
 * role's settings reach its own notes and nobody else's */
static double sh_at(double part)                  /* when buf first reaches that part of its loudest, ms */
{
    double top = 0.0, e;
    uint32_t i;
    for (i = 0; i + 441u < nbuf; i += 110u)
        top = fmax(top, rms(0, i, 441));
    for (i = 0; i + 441u < nbuf; i += 110u)
        if ((e = rms(0, i, 441)) >= part * top)
            break;
    return i / 44.1;
}
static void sh_note(uint32_t voice, uint32_t set, int32_t v, uint32_t held)
{
    fresh(voice);
    eng_fx(0);
    eng_set_param(EP_SHAPE(ROLE_KEYS, set), v);
    eng_note_on(62, 100);
    render(held);
}
static void test_shape(void)
{
    static const uint8_t WHO[4] = {VC_KAMAN, VC_NEY, VC_OUD, VC_QANUN};
    uint32_t i, k, r;
    for (i = 0; i < 4u; i++) {
        const uint32_t v = WHO[i], plucked = PATCHES[v].string != 0u;
        double a, b, c;
        sh_note(v, SHP_ATTACK, 0, 88200), a = sh_at(0.8);
        sh_note(v, SHP_ATTACK, 4, 88200), b = sh_at(0.8);
        sh_note(v, SHP_ATTACK, 8, 88200), c = sh_at(0.8);
        OK(b > a + 8.0 && c > b * 2.0 && c < 2500.0, "voice %u: the attack takes %.0f, %.0f, %.0f ms", v, a, b, c);
        if (plucked) {
            sh_note(v, SHP_DECAY, -6, 66150), a = rms(0, 22050, 4410);
            sh_note(v, SHP_DECAY, 0, 66150), b = rms(0, 22050, 4410);
            sh_note(v, SHP_DECAY, 6, 66150), c = rms(0, 22050, 4410);
            OK(a < 0.5 * b && c > 1.3 * b, "voice %u: after half a second it rings at %.4f, %.4f, %.4f", v, a, b, c);
        } else {
            sh_note(v, SHP_SUSTAIN, -8, 132300), a = rms(0, 110250, 8820);
            sh_note(v, SHP_SUSTAIN, -4, 132300), b = rms(0, 110250, 8820);
            sh_note(v, SHP_SUSTAIN, 0, 132300), c = rms(0, 110250, 8820);
            OK(a < 0.05 * c && b > 0.02 * c && b < 0.5 * c, "voice %u: held at %.4f, %.4f, %.4f", v, a, b, c);
        }
        for (k = 0; k < 3u; k++) {
            sh_note(v, SHP_RELEASE, (int32_t)k * 6 - 6, 22050);
            eng_note_off(62);
            render(22050);
            c = rms(0, 3300, 2205);
            OK(k == 0u || c > 1.15 * a, "voice %u: the release at %d leaves %.5f, a step before %.5f", v, (int)k * 6 - 6, c, a);
            a = c;
        }
        sh_note(v, SHP_VIB, 8, 128);
        r = 0;
        for (k = 0; k < (plucked ? 180u : 400u); k++) {              /* its pitch goes up and down, by what the page says */
            uint32_t at, ms;
            int32_t cents;
            render(256);
            OK(eng_shape_now(ROLE_KEYS, &at, &cents, &ms), "voice %u: the light has lost its note", v);
            r = (uint32_t)abs(cents) > r ? (uint32_t)abs(cents) : r;
        }
        OK(r > 35u && r < 110u, "voice %u: the deepest vibrato is %u cents", v, r);
        fresh(v);                                 /* a slide starts where the note before was, and arrives */
        eng_fx(0);
        eng_set_param(EP_SHAPE(ROLE_KEYS, SHP_GLIDE), 6);
        eng_note_on(62, 100);
        render(13230);
        eng_note_off(62);
        eng_note_on(69, 100);
        render(128);
        {
            uint32_t at, ms;
            int32_t first, last;
            eng_shape_now(ROLE_KEYS, &at, &first, &ms);
            render(44100 * 2);
            eng_shape_now(ROLE_KEYS, &at, &last, &ms);
            OK(first < -400 && abs(last) < 40, "voice %u: a slide of a fifth starts %d cents off and ends %d off", v, (int)first, (int)last);
        }
    }
    for (r = 0; r < NROLE; r++) {                /* whose they are: a slow attack is heard in the notes of its own role alone */
        uint32_t slow[NROLE] = {0}, all[NROLE] = {0}, seen[JE_NVOICE] = {0};
        fresh(VC_KAMAN);
        eng_set_param(EP_SONG_FORM, 1);
        eng_set_param(EP_SONG_BUSY, 7);
        eng_set_param(EP_SONG_SINGER, 1 + VC_RABABA);
        eng_set_param(EP_SONG_ANSWER, 1 + VC_NEY);
        eng_set_param(EP_BACK_VOICE, 1 + VC_ORG);
        eng_set_param(EP_BAND, 3);
        eng_set_param(EP_BUSY, 2);
        eng_set_param(EP_SHAPE(r, SHP_ATTACK), 8);
        eng_rh_rhythm(7);
        eng_song(1, 5);
        for (i = 0; i < 345u * 70u; i++) {
            int32_t lr[256];
            if (i % 200u == 0u)
                eng_note_on(65, 100);
            if (i % 200u == 100u)
                eng_note_off(65);
            eng_render(lr, 128, 4096u);
            for (k = 0; k < JE_NVOICE; k++)
                if (voices[k].on && voices[k].age != seen[k]) {
                    const uint32_t who = vpart[k] == PT_LIVE ? ROLE_KEYS : vpart[k] == PT_COMP ? ROLE_BACKING : vpart[k] == PT_SONG ? sg_role[voices[k].src != 0] & 3u : NROLE;
                    const fm_op_t *o = &voices[k].p->op[3];
                    seen[k] = voices[k].age;
                    if (who < NROLE && !voices[k].bow)
                        all[who]++, slow[who] += voices[k].astep[3] < JT_ATTACK[o->attack];
                    OK(vpart[k] != PT_DRONE || voices[k].astep[3] == JT_ATTACK[o->attack], "the drone has role %u's envelope", r);
                }
        }
        for (k = 0; k < NROLE; k++)
            OK(all[k] > 3u && slow[k] == (k == r ? all[k] : 0u), "role %u is slow: %u of %u notes of role %u are", r, slow[k], all[k], k);
    }
}

/* a melody's joined notes take their role's settings as they are at each note, and the instrument's own again at 0; and the page is told
 * the instrument that plays in every part of a song, whoever sings */
static void test_shape_joined(void)
{
    uint32_t set, who, i, k;
    for (who = 0; who < 2u; who++)
        for (set = 0; set < NSHP; set++) {
            const uint32_t p = who ? VC_NEY : VC_KAMAN;
            uint32_t checked = 0, stale = 0, left = 0, seen = 0, on = 0;
            fresh(0);
            eng_rh_rhythm(4);
            eng_set_param(EP_SONG_FORM, 2);
            eng_set_param(EP_SONG_BUSY, 7);
            eng_set_param(EP_SONG_SINGER, (int32_t)p + 1);
            eng_song(1, 5);
            for (i = 0; i < 345u * 80u; i++) {
                int32_t lr[256];
                eng_render(lr, 128, 4096u);
                for (k = JE_NLIVE; k < JE_NVOICE; k++) {
                    voice_t *v = &voices[k], own;
                    uint32_t q;
                    int same;
                    if (vpart[k] != PT_SONG || !v->on || v->src || v->p != &PATCHES[p] || v->age == seen || !v->bow || sg_role[0] != ROLE_MELODY)
                        continue;
                    seen = v->age;
                    own = *v;                            /* what the instrument would have here */
                    voice_peaks(&own, own.p, own.note);
                    voice_rates(&own, own.p, own.note);
                    same = own.vib_d == v->vib_d && own.vib_q == v->vib_q && own.bite == v->bite && own.nz_sus == v->nz_sus && own.soft == v->soft;
                    if (set != SHP_GLIDE)
                        same &= own.join_k == v->join_k;
                    for (q = 0; q < NOP; q++)
                        same &= own.astep[q] == v->astep[q] && own.kd[q] == v->kd[q] && own.sus[q] == v->sus[q] && own.kr[q] == v->kr[q] && own.peak[q] == v->peak[q];
                    if (set == SHP_GLIDE)
                        same = own.join_k == v->join_k;
                    checked++;
                    stale += on && same, left += !on && !same;
                    on = !on;                            /* turned, or back at 0, before the next note */
                    eng_set_param(EP_SHAPE(ROLE_MELODY, set), on ? 6 : 0);
                }
            }
            if (set != SHP_SUSTAIN && set != SHP_DECAY)       /* (raised, these two leave a violin that is held at its loudest as it is) */
                OK(!stale, "voice %u, setting %u: %u of %u joined notes did not take it", p, set, stale, checked);
            OK(checked > 20u && !left, "voice %u, setting %u: %u of %u joined notes kept it at 0", p, set, left, checked);
        }
    for (who = 0; who < JE_NPATCH; who++)
        for (set = 0; set < 3u; set++) {                 /* the answer by itself, and two chosen ones */
            uint32_t bad = 0, notes = 0, parts = 0, seen[JE_NVOICE] = {0};
            fresh(0);
            eng_rh_rhythm(2);
            eng_rh_tempo(200);
            eng_set_param(EP_SONG_FORM, 2);
            eng_set_param(EP_SONG_BUSY, 7);
            eng_set_param(EP_SONG_SINGER, (int32_t)who + 1);
            eng_set_param(EP_SONG_ANSWER, set == 0u ? 0 : set == 1u ? 1 + VC_STRINGS : 1 + VC_RABABA);
            eng_song(1, 7);
            for (i = 0; i < 345u * 100u; i++) {
                int32_t lr[256];
                eng_render(lr, 128, 4096u);
                for (k = JE_NLIVE; k < JE_NVOICE; k++)
                    if (vpart[k] == PT_SONG && voices[k].on && voices[k].gate && voices[k].age != seen[k]) {
                        const uint32_t r = sg_role[voices[k].src != 0];
                        seen[k] = voices[k].age;
                        if (r & ROLE_SECOND)
                            continue;
                        notes++;
                        bad += &PATCHES[eng_role_patch(r)] != voices[k].p;
                        parts |= 1u << song.sec;
                    }
            }
            OK(!bad && notes > 60u && parts == (1u << SC_MADHHAB | 1u << SC_LAZIMA | 1u << SC_KUBLEH | 1u << SC_SOLO), "melody %u, answer %u: %u of %u notes are not on the page's instrument (parts %x)",
               who, set, bad, notes, parts);
        }
}

/* the second voice is the player's, whatever instrument it is: the balance turned to the player, or a filter on the band, leaves it */
static void test_layer_side(void)
{
    uint32_t who, how;
    for (who = 0; who < JE_NPATCH; who++) {
        double e[3];
        for (how = 0; how < 3u; how++) {
            fresh(2);
            eng_fx(1);
            eng_set_param(EP_LV_KEYS, 0);                /* the layer alone */
            eng_set_param(EP_LAYER, (int32_t)who + 1);
            eng_rh_balance(how == 1u ? -8 : 0);
            eng_set_param(EP_FILTER, how == 2u ? -15 : 0);
            eng_set_param(EP_FILTER_ON, 1);
            render(44100);
            eng_note_on(74, 100);
            render(44100);
            e[how] = rms(0, 4410, 30000);
        }
        OK(e[0] > 1e-4 && e[1] > 0.7 * e[0] && fabs(e[2] / e[0] - 1.0) < 0.1, "layer %u: %.5f, with the balance on the player %.5f, the band filtered %.5f", who, e[0], e[1], e[2]);
    }
}

static void test_layer_keys(void)                 /* each key's layer is its own: octaves held together, and folded ones */
{
    static const int8_t OCT[3] = {0, 1, -1};
    static const int32_t PAIR[4][2] = {{60, 72}, {62, 86}, {98, 110}, {29, 41}};
    uint32_t i, k, v, gates;
    for (i = 0; i < 3u; i++)
        for (k = 0; k < 4u; k++) {
            fresh(2);
            eng_set_param(EP_LAYER, 5);
            eng_set_param(EP_LAYER_OCT, OCT[i]);
            eng_note_on(PAIR[k][0], 100);
            eng_note_on(PAIR[k][1], 100);
            render(4096);
            eng_note_off(PAIR[k][0]);
            render(4096);
            for (v = JE_NLIVE, gates = 0; v < JE_NVOICE; v++)
                if (voices[v].on && voices[v].gate && vpart[v] == PT_LAYER) {
                    gates++;
                    OK(voices[v].src == PAIR[k][1], "the layer of %d was left, not of %d", voices[v].src, PAIR[k][1]);
                }
            OK(gates == 1u, "%d let go, %d held, octave %d: %u layer notes are held", PAIR[k][0], PAIR[k][1], OCT[i], gates);
            eng_note_on(PAIR[k][1], 100);         /* again without letting go: still one */
            render(4096);
            for (v = JE_NLIVE, gates = 0; v < JE_NVOICE; v++)
                gates += voices[v].on && voices[v].gate && vpart[v] == PT_LAYER;
            OK(gates == 1u, "the same key again: %u layer notes are held", gates);
            eng_note_off(PAIR[k][1]);
            render(44100 * 5);
            OK(!eng_band_voices(), "the layer hangs");
        }
}

static void test_song(void)
{
    static uint32_t kept[2][2048];
    uint32_t rhythm, form, m, i, n[2] = {0, 0}, seen, last = 0;
    for (rhythm = 0; rhythm < JE_NRHYTHM; rhythm++)
        for (form = 0; form < 2u; form++) {
            tuning_t t;
            uint32_t mask, bad = 0, notes, s;
            int32_t lo = 127, hi = 0;
            fresh(rhythm % 8u);
            tun_default(&t);
            tun_set_maqam(&t, (rhythm * 3u + form) % JE_NMAQAM, (rhythm * 5u + form) % 12u);
            eng_set_tuning(&t);
            mask = tun_scale_mask(&t);
            eng_rh_rhythm(rhythm);
            eng_rh_tempo(240);
            eng_set_param(EP_SONG_FORM, (int32_t)form);
            eng_set_param(EP_SONG_SEED, (int32_t)(1u + rhythm));
            eng_set_param(EP_SONG_BUSY, 7);
            eng_set_param(EP_SONG_VARY, 5);
            eng_song(1, 0);
            seen = 0;
            for (s = 0; s < 60u * 10u; s++) {
                render(8832);
                if (eng_song_part() != last && eng_song_part())
                    seen = seen * 10u + eng_song_part();
                last = eng_song_part();
                if (s > 5u && !eng_rh_playing())
                    break;
            }
            OK(s < 600u, "rhythm %u, form %u: the song does not end", rhythm, form);
            OK(seen == (form == 0u ? 51234u : 51232314u), "rhythm %u, form %u: its parts are %u", rhythm, form, seen);
            for (i = 0, notes = 0; i < nhits; i++) {
                const int32_t note = (int32_t)(hits[i].kind % 1000u);
                if (hits[i].kind / 1000u != PT_SONG)
                    continue;
                notes++;
                bad += !(mask >> (uint32_t)(note % 12) & 1u);
                lo = note < lo ? note : lo;
                hi = note > hi ? note : hi;
                s = (uint32_t)note;
            }
            OK(!bad, "rhythm %u, form %u: %u notes outside the maqam", rhythm, form, bad);
            OK(notes > 20u && lo >= 45 && hi <= 84, "rhythm %u, form %u: %u notes from %d to %d", rhythm, form, notes, lo, hi);
            OK(s % 12u == t.tonic, "rhythm %u, form %u: it ends on %u, not the tonic", rhythm, form, s % 12u);
            eng_all_off();
            render(44100 * 6);
            OK(!eng_band_voices(), "rhythm %u, form %u: %u voices hang after the song", rhythm, form, eng_band_voices());
        }
    for (m = 0; m < 3u; m++) {                    /* the same number the same madhhab; no number, another each time */
        uint32_t k = m < 2u ? m : 1u, j = 0;
        fresh(1);
        eng_rh_rhythm(7);
        eng_set_param(EP_SONG_SEED, m < 2u ? 5 : 0);
        eng_set_param(EP_SONG_BUSY, 7);
        eng_song(1, 777u * m);
        render(44100 * 20);
        for (i = 0; i < nhits && j < 2048u; i++)
            if (hits[i].kind / 1000u == PT_SONG)
                kept[k][j++] = hits[i].kind * 7u + hits[i].t * 65536u;
        n[k] = j;
        if (m == 1u)
            OK(n[0] == n[1] && n[0] > 6u && !memcmp(kept[0], kept[1], n[0] * 4u), "the same number does not give the same song (%u, %u notes)", n[0], n[1]);
    }
    OK(n[0] != n[1] || memcmp(kept[0], kept[1], n[0] * 4u), "a new song is the old one");
    for (rhythm = 0; rhythm < JE_NRHYTHM; rhythm++) {         /* the song's Variation: how many of the madhhab's notes are others */
        static const uint8_t AT[3] = {0, 5, 15};
        uint32_t off[3] = {0, 0, 0}, many = 0, j;
        for (m = 0; m < 3u; m++)
            for (form = 0; form < 4u; form++) {               /* (four songs of each) */
                fresh(1);
                eng_rh_rhythm(rhythm);
                eng_rh_tempo(240);
                eng_set_param(EP_SONG_SEED, 5 + (int32_t)form);
                eng_set_param(EP_SONG_BUSY, 7);
                eng_set_param(EP_SONG_VARY, AT[m]);
                eng_song(1, 0);
                render(44100 * 14);
                {
                    static uint32_t as[4][1024], ns[4];
                    uint32_t mine = 0;
                    for (i = 0; i < nhits; i++) {
                        const uint32_t x = hits[i].kind + hits[i].t * 65536u;
                        if (hits[i].kind / 1000u != PT_SONG)
                            continue;
                        if (!m && mine < 1024u)
                            as[form][mine] = x, ns[form] = mine + 1u, many++;
                        for (j = 0; j < ns[form] && as[form][j] != x; j++)
                            ;
                        off[m] += j == ns[form];
                        mine++;
                    }
                }
            }
        OK(!off[0] && off[1] * 12u > many && off[2] * 5u > many && off[2] > off[1], "rhythm %u: the song's Variation changes %u, %u and %u notes of %u",
           rhythm, off[0], off[1], off[2], many);
    }
}

/* The song against the maqam and the rhythm: every phrase rests where the maqam rests and comes home to the tonic, the melody
 * goes by step, nothing is struck on a place the rhythm's rows do not have, and two maqamat do not get one tune */
static int32_t degree_of(int32_t note)
{
    int32_t d;
    for (d = -9; d < 18; d++)
        if (deg_note(d) == note)
            return d;
    return 99;
}
/* The long form and the endless one. The long one: about four minutes at every rhythm's own tempo, no verse with the melody of
 * another, the players' own turn once, and home. The endless one goes on, its chorus becomes another, and it says back what it
 * was played. The page's singer and answerer are heard, whatever the player holds. */
static void test_song_long(void)
{
    static int8_t said[16][64];
    uint32_t r, i, k;
    for (r = 0; r < JE_NRHYTHM; r++) {
        tuning_t t;
        uint32_t bad = 0, mask, solo = 0, verses = 0, alike = 0, was = 0, last_note = 0, n[16] = {0}, blocks;
        fresh(r % 8u);
        tun_default(&t);
        tun_set_maqam(&t, (r * 4u + 1u) % JE_NMAQAM, (r * 5u) % 12u);
        eng_set_tuning(&t);
        mask = tun_scale_mask(&t);
        eng_rh_rhythm(r);
        eng_rh_tempo(RHYTHMS[r].tempo);
        eng_set_param(EP_SONG_FORM, 2);
        eng_set_param(EP_SONG_BUSY, 7);
        eng_set_param(EP_SONG_VARY, 0);
        eng_song(1, 3u + r);
        for (blocks = 0; blocks < 345u * 330u && (blocks < 2000u || eng_rh_playing()); blocks++) {
            int32_t lr[256];
            nhits = 0;
            eng_render(lr, 128, 4096u);
            if (song.sec != was) {
                solo += song.sec == SC_SOLO, verses += song.sec == SC_KUBLEH;
                was = song.sec;
            }
            for (i = 0; i < nhits; i++)
                if (hits[i].kind / 1000u == PT_SONG) {
                    last_note = hits[i].kind % 1000u;
                    bad += !(mask >> last_note % 12u & 1u);
                    if (song.sec == SC_KUBLEH && verses && verses < 16u && n[verses] < 64u)
                        said[verses][n[verses]++] = (int8_t)last_note;
                }
        }
        for (i = 1; i <= verses && i < 16u; i++)
            for (k = i + 1u; k <= verses && k < 16u; k++)
                alike += n[i] == n[k] && !memcmp(said[i], said[k], n[i]);
        OK(blocks > 345u * 195u && blocks < 345u * 285u, "rhythm %u: a long song lasts %u seconds", r, blocks / 345u);
        OK(solo == 1u && verses >= 2u && !alike, "rhythm %u: %u turns of the players, %u verses, %u pairs of them alike", r, solo, verses, alike);
        OK(!bad && last_note % 12u == t.tonic, "rhythm %u: %u notes outside the maqam, the last is %u", r, bad, last_note);
    }
    for (r = 0; r < JE_NMAQAM; r++) {                    /* endless */
        static int8_t chorus[4][64];
        static const int8_t PLAY[5] = {4, 2, 3, 1, 5};
        tuning_t t;
        uint32_t n[4] = {0}, was = 0, seen = 0, heard = 0, asked = 0, ran = 0, wrong = 0;
        int8_t line[6] = {0};
        fresh(0);
        tun_default(&t);
        tun_set_maqam(&t, r, r % 5u);
        eng_set_tuning(&t);
        eng_rh_rhythm(2);
        eng_rh_tempo(240);
        eng_set_param(EP_SONG_FORM, 3);
        eng_set_param(EP_SONG_BUSY, 7);
        eng_set_param(EP_SONG_VARY, 0);
        eng_set_param(EP_SONG_SINGER, 1 + VC_KAMAN);
        eng_set_param(EP_SONG_ANSWER, 1 + VC_NEY);
        eng_song(1, 9u + r);
        for (i = 0; i < 345u * 170u; i++) {
            int32_t lr[256];
            nhits = 0;
            if (seen == 4u && song.sec == SC_LAZIMA && asked < 5u && i % 20u == 0u) {     /* the player, in the interlude */
                eng_au_note_on(deg_note(PLAY[asked]), 90);
                eng_au_note_off(deg_note(PLAY[asked++]));
            }
            eng_render(lr, 128, 4096u);
            if (song.sec != was) {
                seen += song.sec == SC_MADHHAB;
                if (song.sec == SC_KUBLEH && asked == 5u && !heard) {
                    const song_line_t l = sg_line(song.step, 0, 0);
                    heard = 1;
                    for (k = 0; k < 6u; k++)
                        line[k] = l.d[k];
                    wrong = (uint32_t)l.n < 5u;
                    for (k = 0; k < 5u; k++)
                        wrong += line[k] != PLAY[k];
                }
                was = song.sec;
            }
            for (k = JE_NLIVE; k < JE_NVOICE; k++)
                if (voices[k].on && voices[k].gate && vpart[k] == PT_SONG && song.sec == SC_KUBLEH)
                    ran |= voices[k].p == &PATCHES[VC_KAMAN] ? 1u : voices[k].p == &PATCHES[VC_NEY] ? 2u : 4u;
            for (k = 0; k < nhits; k++)
                if (hits[k].kind / 1000u == PT_SONG && song.sec == SC_MADHHAB && (seen == 1u || seen == 5u) && n[seen > 1u] < 64u)
                    chorus[seen > 1u][n[seen > 1u]++] = (int8_t)(hits[k].kind % 1000u);
        }
        OK(eng_song_on() && seen > 8u, "maqam %u: the endless song has ended, after %u choruses", r, seen);
        OK(heard && !wrong, "maqam %u: it was played 5 3 4 2 6 and says %d %d %d %d %d", r, line[0] + 1, line[1] + 1, line[2] + 1, line[3] + 1, line[4] + 1);
        OK(ran == 3u, "maqam %u: the page's singer and answerer are not the ones who play (%u)", r, ran);
        OK(n[0] && (n[0] != n[1] || memcmp(chorus[0], chorus[1], n[0])), "maqam %u: the chorus never changes", r);
        eng_rh_end();
        for (i = 0; i < 345u * 20u && eng_rh_playing(); i++) {
            int32_t lr[256];
            eng_render(lr, 128, 4096u);
        }
        OK(!eng_rh_playing(), "maqam %u: the ending does not end an endless song", r);
    }
}

/* A bowed instrument's melody is one bow: its notes are joined, the sound does not fall silent between them, and a repeated note
 * is still told apart. A plucked one's are struck. */
static void test_joined(void)
{
    uint32_t who, i, k;
    for (who = 0; who < JE_NPATCH; who++) {
        uint32_t notes = 0, joined = 0, stuck = 0, was[JE_NVOICE] = {0};
        fresh(0);
        eng_rh_rhythm(4);
        eng_rh_tempo(80);
        eng_set_param(EP_SONG_FORM, 0);
        eng_set_param(EP_SONG_BUSY, 7);
        eng_set_param(EP_SONG_SINGER, (int32_t)who + 1);
        eng_set_param(EP_SONG_ANSWER, 1 + VC_QANUN);
        eng_song(1, 5);
        for (i = 0; i < 345u * 45u; i++) {
            int32_t lr[256];
            eng_render(lr, 128, 4096u);
            for (k = JE_NLIVE; k < JE_NVOICE; k++)
                if (vpart[k] == PT_SONG && voices[k].on && voices[k].p == &PATCHES[who] && !voices[k].src && voices[k].age != was[k]) {
                    was[k] = voices[k].age;
                    notes++;
                    joined += voices[k].bow > 0u;
                }
        }
        if (who == VC_QANUN)
            continue;
        OK(PATCHES[who].glide ? joined * 2u > notes : !joined, "voice %u: %u of %u notes joined", who, joined, notes);
        for (k = JE_NLIVE; k < JE_NVOICE; k++)
            stuck += voices[k].on && voices[k].join && voices[k].ticks > 2000u;
        OK(notes > 20u && !stuck, "voice %u: %u notes, %u slides that never arrive", who, notes, stuck);
    }
}

static void test_song_rules(void)
{
    static int8_t tune[JE_NMAQAM][64];
    uint32_t r, q, s, i, same = 0;
    for (r = 0; r < JE_NRHYTHM; r++)
        for (q = 0; q < JE_NMAQAM; q++) {
            uint32_t steps = 0, all = 0, wide = 0, off = 0, rests = 0, wrong = 0;
            for (s = 1; s < 4u; s++) {
                tuning_t t;
                int32_t was = 99;
                fresh(0);
                tun_default(&t);
                tun_set_maqam(&t, q, 2);
                eng_set_tuning(&t);
                eng_rh_rhythm(r);
                eng_rh_tempo(240);
                eng_set_param(EP_FEEL, 0);
                eng_set_param(EP_SONG_FORM, 0);
                eng_set_param(EP_SONG_SEED, (int32_t)s);
                eng_set_param(EP_SONG_BUSY, 7);
                eng_set_param(EP_SONG_VARY, 0);
                eng_song(1, 0);
                for (i = 0; i < 24000u && (i < 2000u || eng_rh_playing()); i++) {
                    const uint32_t from = nhits;
                    uint32_t k;
                    int32_t lr[256];
                    eng_render(lr, 128, 4096u);
                    for (k = from; k < nhits; k++)
                        if (hits[k].kind / 1000u == PT_SONG) {
                            const int32_t d = degree_of((int32_t)(hits[k].kind % 1000u));
                            const uint32_t half = 256u * SONG_HALF[r] / RHYTHMS[r].steps, in = (hits[k].t - sng.org + 8u) % half;
                            uint32_t last = 0, p, has = 0, place = 0;
                            const uint32_t row = song.sec == SC_LAZIMA || song.sec == SC_QAFLA ? 2u : song.sec == SC_KUBLEH ? 1u - (song.turn & 1u) : song.turn & 1u;
                            while (place + 1u < SONG_HALF[r] && place_time(&RHYTHMS[r], place + 1u) <= in)
                                place++;
                            if (k && hits[k - 1u].kind == hits[k].kind && hits[k - 1u].t == hits[k].t)
                                continue;                /* (the second voice, in unison) */
                            for (p = 0; p < 3u; p++)
                                has |= SONG_PLACES[r][p][place] != 0u;
                            off += !has && !(song.turn & 2u);        /* (the second of an answer's two quick notes is between) */
                            for (p = place + 1u; p < SONG_HALF[r]; p++)
                                last |= SONG_PLACES[r][row][p] & 4u ? 0u
                                        : SONG_PLACES[r][row][p];
                            if (!last && !(SONG_PLACES[r][row][place] & 4u) && song.sec && SONG_PLACES[r][row][place]) {
                                rests++;                 /* the phrase's last note: the tonic, the maqam's own rest, or in the verse above it */
                                wrong += !(d == 0 || (d == 1 && song.sec == SC_MADHHAB && !song.phrase) || d == SONGS[q].rest || (song.sec == SC_KUBLEH && d > SONGS[q].rest));
                            }
                            if (was != 99) {
                                const int32_t l = d > was ? d - was : was - d;
                                all++, steps += l < 2, wide += l > 5;
                            }
                            was = d;
                            if (s == 1u && r == 0u && all < 64u)
                                tune[q][all] = (int8_t)d;
                        }
                }
            }
            OK(!off && rests > 10u && !wrong && steps * 5u > all * 3u && wide * 50u < all, "rhythm %u, maqam %u: %u notes off the rhythm's rows, %u of %u rests wrong, %u of %u by step, %u wide",
               r, q, off, wrong, rests, steps, all, wide);
        }
    for (q = 0; q < JE_NMAQAM; q++)
        for (i = 0; i < q; i++)
            same += !memcmp(tune[q], tune[i], sizeof tune[0]);
    OK(same < 4u, "%u pairs of maqamat have one tune", same);
}

/* The last verse visits another maqam: every note of it sounds where that maqam has it, quarter tones too, on the strings and on
 * the others; the rest of the song is at home; and off, nobody goes anywhere */
static void test_song_visit(void)
{
    uint32_t q, tonic, on;
    for (q = 0; q < JE_NMAQAM; q++)
        for (tonic = 0; tonic < 12u; tonic += 7u)
            for (on = 0; on < 2u; on++) {
                tuning_t t;
                uint32_t i, k, off = 0, away = 0, strange = 0;
                fresh(q % 3u * 2u);
                tun_default(&t);
                tun_set_maqam(&t, q, tonic);
                eng_set_tuning(&t);
                eng_rh_rhythm(q % JE_NRHYTHM);
                eng_rh_tempo(240);
                eng_set_param(EP_SONG_FORM, 1);
                eng_set_param(EP_SONG_BUSY, 7);
                eng_set_param(EP_SONG_VARY, 6);
                eng_set_param(EP_SONG_VISIT, (int32_t)on);
                eng_song(1, 1u + q);
                for (i = 0; i < 40000u && (i < 2000u || eng_rh_playing()); i++) {
                    int32_t lr[256];
                    const uint32_t from = nhits;
                    eng_render(lr, 128, 4096u);
                    for (k = JE_NLIVE; k < JE_NVOICE && nhits > from; k++)
                        if (voices[k].on && voices[k].gate && vpart[k] == PT_SONG) {
                            const int32_t pitch = (int32_t)tun_pitch(&tun_now, voices[k].note) + voices[k].shift, base = (int32_t)JT_NOTE_OCT[60 + tonic] + 8 * 65536;
                            const maqam_t *m = &MAQAMAT[q];
                            uint32_t d, here = 0, there = 0;
                            for (d = 0; d < 7u; d++) {
                                int32_t a = base + m->semis[d] * 65536 / 12 + (m->low >> m->semis[d] & 1u ? cents_to_oct(tun_now.depth) : 0);
                                int32_t b = base + SONGS[q].visit[d] * 65536 / 12 + (SONGS[q].visit_low >> SONGS[q].visit[d] & 1u ? cents_to_oct(tun_now.depth) : 0);
                                a = (a - pitch) & 65535, b = (b - pitch) & 65535;
                                here |= a < 120 || a > 65416, there |= b < 120 || b > 65416;
                            }
                            off += !here && !there;
                            away += there && !here;
                            strange += there && !here && song.sec != SC_KUBLEH && song.sec != SC_LAZIMA;
                        }
                }
                OK(!off && !strange && (on ? away > 0u : !away), "maqam %u on %u, visits %u: %u notes in neither maqam, %u away, %u of them in the wrong part", q, tonic, on, off, away, strange);
            }
}

/* the band's notes told to other machines: each that begins ends, whatever stops it, and off means silence */
static void test_band_out(void)
{
    static uint8_t down[16][128];
    uint32_t i, k, msg, tick, n[16] = {0}, bad = 0, left = 0;
    fresh(0);
    eng_set_param(EP_SONG_VISIT, 1);
    eng_band_out(1);
    eng_rh_rhythm(7);
    eng_set_param(EP_BAND, 3);
    eng_song(1, 5);
    for (i = 0; i < 9000u; i++) {
        int32_t lr[256];
        if (i == 7000u)
            eng_song(0, 0);
        if (i == 7400u)
            eng_rh_play(0), eng_set_param(EP_BAND, 0);
        if (i == 8000u)
            eng_band_out(0);
        eng_render(lr, 128, 4096u);
        while (eng_au_band_out(&msg, &tick)) {
            const uint32_t c = msg & 15u, a = msg >> 8 & 127u;
            if (c == 9u) {
                n[9]++;
            } else if ((msg & 0xF0u) == 0x90u) {
                n[c]++, down[c][a]++;
            } else {
                bad += !down[c][a];
                down[c][a] -= down[c][a] != 0u;
            }
        }
    }
    for (i = 0; i < 16u; i++)
        for (k = 0; k < 128u; k++)
            left += down[i][k];
    OK(!bad && !left && n[9] > 100u && n[1] > 20u && n[2] > 20u && n[3] && n[4] > 20u, "the band's notes out: %u ends without a beginning, %u left on; drums %u bass %u backing %u drone %u song %u",
       bad, left, n[9], n[1], n[2], n[3], n[4]);
}

static double loud(double hz, uint32_t at, uint32_t n)
{
    double re = 0.0, im = 0.0;
    uint32_t i;
    for (i = 0; i < n; i++) {
        double w = 0.5 - 0.5 * cos(2.0 * M_PI * i / n), p = 2.0 * M_PI * hz * i / 44100.0;
        re += buf[0][at + i] * w * cos(p);
        im += buf[0][at + i] * w * sin(p);
    }
    return 4.0 * sqrt(re * re + im * im) / n;
}

static void test_band(void)
{
    uint32_t i, n;
    double a, b, d4 = 293.665, up = 440.0 * pow(2.0, (6400.0 - 50.0 - 6900.0) / 1200.0);
    tuning_t t;
    fresh(2);                                     /* the drone: tonic and fifth, moves with the tonic, goes when told */
    eng_set_param(EP_BAND, 1);
    render(44100);
    OK(heard(PT_DRONE) == 2u && hits[0].kind % 1000u == 50u && hits[1].kind % 1000u == 57u, "the drone on D is not D and A");
    render(44100 * 10);
    OK(eng_band_voices() == 2u && peak > 0.005, "the drone does not hold");
    tun_default(&t);
    tun_set_maqam(&t, MQ_BAYATI, 7);
    eng_set_tuning(&t);
    render(44100 * 4);
    OK(eng_band_voices() == 2u && hits[2].kind % 1000u == 55u, "the drone does not follow the tonic");
    eng_set_param(EP_BAND, 0);
    render(44100 * 6);
    OK(!eng_band_voices(), "the drone does not end");
    fresh(2);                                     /* the accompaniment: Khaliji, three dums and two taks a cycle */
    eng_rh_rhythm(7);
    eng_rh_level(0);
    eng_rh_tempo(240);
    eng_set_param(EP_BAND, 2);
    eng_rh_play(1);
    render(44100 * 4 - 2000);
    n = heard(PT_COMP);
    OK(n == 28u, "the accompaniment plays %u notes in four cycles, not 28", n);
    eng_rh_play(0);
    render(44100 * 6);
    OK(!eng_band_voices(), "the accompaniment hangs");
    fresh(6);                                     /* the grace note: E half flat first, then D */
    eng_set_param(EP_ORN, 1);
    eng_set_param(EP_ORN_SPEED, 0);
    render(1280);
    eng_note_on(62, 100);
    render(44100);
    a = loud(up, 400, 4000);
    b = loud(d4, 400, 4000);
    OK(a > 2.0 * b, "the grace note is not heard first (%.4f, %.4f)", a, b);
    OK(loud(d4, 20000, 8000) > 4.0 * loud(up, 20000, 8000), "the grace note does not come down");
    fresh(6);                                     /* the trill: both */
    eng_set_param(EP_ORN, 2);
    eng_set_param(EP_ORN_SPEED, 0);
    eng_note_on(62, 100);
    render(44100);
    a = loud(up, 10000, 24000);
    b = loud(d4, 10000, 24000);
    OK(a > 0.2 * b && b > 0.2 * a, "the trill: %.4f and %.4f", a, b);
    fresh(0);                                     /* the tremolo keeps an oud sounding */
    eng_note_on(62, 100);
    render(44100 * 3);
    a = rms(0, 44100 * 2, 20000);
    fresh(0);
    eng_set_param(EP_ORN, 3);
    eng_set_param(EP_ORN_SPEED, 8);
    eng_note_on(62, 100);
    render(44100 * 3);
    b = rms(0, 44100 * 2, 20000);
    OK(b > 1.6 * a && peak < 0.8, "the tremolo: %.4f after two seconds, %.4f without", b, a);
    fresh(2);                                     /* the layer: a second voice, an octave down, and its end */
    eng_set_param(EP_LAYER, 5);
    eng_set_param(EP_LAYER_OCT, -1);
    eng_note_on(62, 100);
    render(8820);
    OK(eng_band_voices() == 1u && hits[0].kind == 1000u * PT_LAYER + 50u, "the layer is not there");
    eng_note_off(62);
    render(44100 * 5);
    OK(!eng_band_voices() && !eng_voices(), "the layer hangs");
    fresh(2);                                     /* sync start: silence, then the rhythm with the first note */
    eng_rh_sync(1);
    render(44100);
    OK(!eng_rh_playing() && eng_rh_synced(), "sync start starts by itself");
    eng_note_on(62, 100);
    render(1280);
    OK(eng_rh_playing() && !eng_rh_synced() && nhits, "sync start does not start");
    fresh(2);                                     /* the intro: drums for a cycle, then the claps and the bass */
    eng_rh_rhythm(7);
    eng_rh_tempo(240);
    eng_rh_intro();
    render(43000);
    for (i = 0, n = 0; i < nhits; i++)
        n += hits[i].kind == DR_CLAP || hits[i].kind >= 100u;
    OK(nhits > 5u && !n, "the intro: %u strokes, %u of them not drums", nhits, n);
    render(44100);
    for (i = 0, n = 0; i < nhits; i++)
        n += hits[i].kind == DR_CLAP || hits[i].kind >= 100u;
    OK(n >= 3u, "after the intro the band does not come in");
}

/* ---- every line of the Rhythm and Band pages, and the mixer's own keys: each has to be heard, at both its ends */
/* how loud buf is between two frequencies, dB: a sum of sines a twelfth of an octave apart */
static double between(double lo, double hi, uint32_t at)
{
    double e = 0.0, f;
    for (f = lo; f < hi; f *= pow(2.0, 1.0 / 12.0)) {
        double x = loud(f, at, 8192);
        e += x * x;
    }
    return 10.0 * log10(e + 1e-12);
}

static void test_drone(void)
{
    double first = 0.0, a, b;
    uint32_t i, k;
    for (i = 0; i < NDRONE; i++) {                /* each of its sounds: heard, as loud as the strings, held, and it ends */
        double e = 0.0;
        fresh(2);
        eng_fx(0);
        eng_set_param(EP_LV_DRONE, 12);
        eng_set_param(EP_DRONE_SOUND, (int32_t)i);
        eng_set_param(EP_BAND, 1);
        render(44100 * 3);
        render(44100 * 6);
        for (k = 0; k < 44100u * 4u; k++)
            e += buf[0][k] * buf[0][k];
        e = 10.0 * log10(e / (44100.0 * 4.0) + 1e-12);
        first = i ? first : e;
        OK(e > first - 7.0 && e < first + 7.0, "drone %u is %.1f dB, the strings %.1f", i, e, first);
        a = between(1500.0, 8000.0, 30000);
        eng_set_param(EP_DRONE_FILTER, 2);
        render(44100 * 3);
        b = between(1500.0, 8000.0, 30000);
        OK(b < a - 8.0 || a < -75.0, "drone %u: its filter takes %.1f dB of the highs", i, a - b);
        eng_set_param(EP_BAND, 0);
        render(44100 * 8);
        render(4410);
        OK(!eng_band_voices() && peak < 1e-4, "drone %u does not end (%.5f)", i, peak);
    }
    for (i = 0; i < 4u; i++) {                    /* its notes: the tonic, and what is chosen over it */
        static const uint8_t N[4] = {1, 2, 2, 3};
        fresh(2);
        eng_set_param(EP_DRONE_NOTES, (int32_t)i);
        eng_set_param(EP_BAND, 1);
        render(22050);
        OK(heard(PT_DRONE) == N[i], "drone notes %u: %u of them", i, heard(PT_DRONE));
    }
}

static void test_filter(void)
{
    double lo[4], hi[4], step = 0.0;
    uint32_t i, k;
    static const int8_t AT[4] = {0, -9, 12, 0};
    for (i = 0; i < 4u; i++) {                    /* a saw under everything: left keeps the lows, right the highs, the middle all */
        fresh(4);
        eng_fx(1);
        eng_set_param(EP_BAND, 1);
        eng_set_param(EP_DRONE_SOUND, 1);
        eng_set_param(EP_LV_DRONE, 12);
        eng_set_param(EP_FILTER, i == 3u ? -9 : AT[i]);
        render(44100 * 2);
        if (i == 3u)
            eng_fx(0);                            /* the FX button lets go of it */
        render(44100 * 2);
        lo[i] = between(80.0, 250.0, 60000), hi[i] = between(1500.0, 8000.0, 60000);
    }
    OK(hi[1] < hi[0] - 20.0 && lo[1] > lo[0] - 6.0, "the filter to the left: lows %.1f, highs %.1f dB", lo[1] - lo[0], hi[1] - hi[0]);
    OK(lo[2] < lo[0] - 15.0 && hi[2] > hi[0] - 6.0, "the filter to the right: lows %.1f, highs %.1f dB", lo[2] - lo[0], hi[2] - hi[0]);
    OK(fabs(lo[3] - lo[0]) < 1.5 && fabs(hi[3] - hi[0]) < 1.5, "FX off keeps the filter (%.1f, %.1f dB)", lo[3] - lo[0], hi[3] - hi[0]);
    for (i = 0; i < 2u; i++) {                    /* over the band alone, the player's own note is not touched */
        fresh(4);
        eng_set_param(EP_FILTER, -15);
        eng_set_param(EP_FILTER_ON, (int32_t)i);
        eng_note_on(74, 100);
        render(44100 * 2);
        hi[i] = between(560.0, 3000.0, 60000);
    }
    OK(hi[1] > hi[0] + 20.0, "over the band alone it still takes the player's note (%.1f, %.1f dB)", hi[1], hi[0]);
    fresh(4);                                     /* swept from end to end while it sounds: no jump between two samples */
    eng_set_param(EP_BAND, 1);
    eng_set_param(EP_LV_DRONE, 12);
    eng_set_param(EP_FILTER_RES, 15);
    render(44100 * 2);
    for (i = 0; i < 62u; i++) {
        eng_set_param(EP_FILTER, i < 31u ? (int32_t)i - 15 : 46 - (int32_t)i);
        render(1280);
        for (k = 1; k < 1280u; k++)
            step = fabs(buf[0][k] - buf[0][k - 1u]) > step ? fabs(buf[0][k] - buf[0][k - 1u]) : step;
    }
    OK(step < 0.05 && peak < 0.9, "the filter clicks as it is swept: a step of %.3f", step);
}

static double balance(double *level)              /* how far what is over 700 Hz is above what is under it, dB; and the level */
{
    double lo = 0.0, l2 = 0.0, l3 = 0.0, a = 0.0, b = 0.0, e = 0.0;
    uint32_t i;
    for (i = 0; i < 44100u * 5u; i++) {
        const double x = buf[0][i];
        double h;
        lo += 0.095 * (x - lo);
        h = x - lo;
        l2 += 0.095 * (h - l2), h -= l2;
        l3 += 0.095 * (h - l3), h -= l3;
        a += lo * lo, b += h * h, e += x * x;
    }
    *level = 10.0 * log10(e / (44100.0 * 5.0) + 1e-12);
    return 10.0 * log10((b + 1e-14) / (a + 1e-14));
}
static void bass_alone(uint32_t rhythm, int32_t sound, int32_t tone)
{
    fresh(0);
    eng_fx(0);
    eng_set_param(EP_LV_DRUM, 0);
    eng_set_param(EP_LV_CLAP, 0);
    eng_set_param(EP_HUMAN, 0);
    eng_set_param(EP_BASS_HUMAN, 0);
    eng_set_param(EP_BASS_SOUND, sound);
    eng_set_param(EP_BASS_TONE, tone);
    eng_rh_rhythm(rhythm);
    eng_rh_play(1);
}
static uint32_t of_drums(void)                    /* strokes heard: every drum, not the claps */
{
    uint32_t i, n = 0;
    for (i = 0; i < nhits; i++)
        n += hits[i].kind < DR_N && hits[i].kind != DR_CLAP;
    return n;
}
static uint32_t of_bass(void)
{
    uint32_t i, n = 0;
    for (i = 0; i < nhits; i++)
        n += hits[i].kind >= 100u && hits[i].kind < 1000u;
    return n;
}
static void test_settings(void)
{
    uint32_t i, k, r;
    double mid[NBASS], lv[NBASS], a, b, x, y, top = -99.0, least = 99.0;
    for (i = 0; i < NBASS; i++) {                 /* the tone knob is far from the middle at both ends, on every bass */
        bass_alone(7, (int32_t)i, 0);
        render(44100 * 5);
        mid[i] = balance(&lv[i]);
        OK(peak < 0.9, "bass %u is too loud (%.2f)", i, peak);
        bass_alone(7, (int32_t)i, -8);
        render(44100 * 5);
        a = balance(&x);
        bass_alone(7, (int32_t)i, 8);
        render(44100 * 5);
        b = balance(&y);
        OK(a < mid[i] - 2.5 && b > mid[i] + 3.5, "bass %u: the tone knob moves the highs from %.1f to %.1f and %.1f dB", i, mid[i], a, b);
        top = lv[i] > top ? lv[i] : top, least = lv[i] < least ? lv[i] : least;
    }
    OK(top - least < 5.0, "the basses are %.1f dB apart", top - least);
    OK(mid[BASS_CLEAR] > mid[BASS_DEEP] + 6.0, "the clear bass is not clearer than the deep one (%.1f, %.1f)", mid[BASS_CLEAR], mid[BASS_DEEP]);
    for (i = 0; i < NBASS; i++) {                 /* and each is in tune: its first note is the tonic, D */
        bass_alone(7, (int32_t)i, 0);
        eng_rh_tempo(60);
        render(44100);
        a = loud(146.83, 2000, 22000);
        b = loud(155.56, 2000, 22000) + loud(138.59, 2000, 22000);
        OK(a > 2.5 * b, "bass %u does not start on the tonic (%.4f, %.4f)", i, a, b);
    }
    for (r = 0; r < JE_NRHYTHM; r++) {            /* the line: three of them whatever SEL says, and the fourth goes with SEL */
        uint32_t n[3], w[3];
        for (k = 0; k < 3u; k++) {
            bass_alone(r, BASS_CLEAR, 0);
            eng_rh_level(2);
            eng_set_param(EP_BASS_LINE, (int32_t)k);
            render(44100 * 11);
            n[k] = of_bass();
            bass_alone(r, BASS_CLEAR, 0);
            eng_rh_level(k);
            render(44100 * 11);
            w[k] = of_bass();
        }
        OK(n[0] < n[2] && n[1] != n[0] && n[1] != n[2], "rhythm %u: the bass lines have %u, %u and %u notes", r, n[0], n[1], n[2]);
        OK(w[0] == n[0] && w[1] == n[1] && w[2] == n[2], "rhythm %u: the bass does not go with the band", r);
    }
    for (r = 0; r < JE_NRHYTHM; r++) {            /* Feel moves strokes the ear can tell apart; Variation adds some */
        uint32_t late[3] = {0, 0, 0}, moved = 0;
        static uint32_t was[3000];
        uint32_t nwas = 0;
        for (k = 0; k < 3u; k++) {
            bass_alone(r, BASS_CLEAR, 0);
            eng_rh_level(1);
            eng_set_param(EP_FEEL, k == 0u ? 8 : k == 1u ? 0 : 16);
            render(44100 * 6);
            if (!k) {
                nwas = nhits < 3000u ? nhits : 3000u;
                for (i = 0; i < nwas; i++)
                    was[i] = hits[i].t;
            }
            for (i = 0; k && i < nwas && i < nhits; i++) {
                const uint32_t d = hits[i].t > was[i] ? hits[i].t - was[i] : was[i] - hits[i].t;
                late[k] = d > late[k] ? d : late[k];
            }
        }
        moved = late[1] < late[2] ? late[1] : late[2];
        OK(moved >= 8u, "rhythm %u: Feel moves no stroke more than %u of a pulse's 256", r, moved);
        {   /* Variation: strokes that are not where they were, from none at 0 to a good part of them at 15; at every level */
            static struct { uint32_t t, kind; } as[4096];
            static const uint8_t AT[4] = {0, 0, 5, 15};
            uint32_t lv, many = 0;
            for (lv = 0; lv < 3u; lv++) {
                uint32_t off[4] = {0, 0, 0, 0};
                for (k = 0; k < 4u; k++) {
                    uint32_t j;
                    bass_alone(r, BASS_CLEAR, 0);
                    eng_rh_level(lv);
                    eng_rh_play(0);
                    eng_rh_play(1);
                    eng_set_param(EP_VARY, AT[k]);
                    render(44100 * 11);
                    if (!k)
                        for (many = 0; many < nhits && many < 4096u; many++)
                            as[many].t = hits[many].t, as[many].kind = hits[many].kind;
                    for (i = 0; i < nhits; i++) {                      /* those that are new, and those that are gone */
                        for (j = 0; j < many && !(as[j].kind == hits[i].kind && as[j].t == hits[i].t); j++)
                            ;
                        off[k] += j == many && hits[i].kind < 100u;
                    }
                    for (j = 0; j < many; j++) {
                        for (i = 0; i < nhits && !(as[j].kind == hits[i].kind && as[j].t == hits[i].t); i++)
                            ;
                        off[k] += i == nhits && as[j].kind < 100u;
                    }
                }
                OK(!off[1], "rhythm %u, level %u: with no Variation %u strokes move", r, lv, off[1]);
                OK(off[2] > (lv ? 3u : 1u) && off[3] > off[2] && off[3] * 8u > many, "rhythm %u, level %u: Variation moves %u and %u strokes of %u", r, lv, off[2], off[3], many);
            }
        }
    }
    for (k = 0; k < 2u; k++) {                    /* a human hand: never the same twice, and no note of the band is lost by it */
        static double one[44100 * 5];
        double d = 0.0, e = 0.0;
        for (i = 0; i < 2u; i++) {
            uint32_t j;
            bass_alone(7, BASS_CLEAR, 0);
            if (!k)
                eng_set_param(EP_LV_BASS, 0), eng_set_param(EP_LV_DRUM, 12);
            eng_set_param(k ? EP_BASS_HUMAN : EP_HUMAN, i ? 15 : 0);
            render(44100 * 5);
            for (j = 0; j < 44100u * 5u; j++)
                if (!i)
                    one[j] = buf[0][j], e += buf[0][j] * buf[0][j];
                else
                    d += (buf[0][j] - one[j]) * (buf[0][j] - one[j]);
        }
        OK(d > 0.3 * e, "%s: Humanize is not heard (%.2f)", k ? "the bass" : "the drums", d / e);
    }
    for (k = 0; k < 2u; k++) {
        uint32_t n[2];
        for (i = 0; i < 2u; i++) {
            bass_alone(1, BASS_CLEAR, 0);
            eng_rh_level(2);
            eng_set_param(EP_BAND, 2);
            eng_rh_tempo(240);
            eng_set_param(k ? EP_BASS_HUMAN : EP_BACK_HUMAN, i ? 15 : 0);
            render(44100 * 9);
            n[i] = k ? of_bass() : heard(PT_COMP);
        }
        OK(n[1] + 2u >= n[0] && n[0] > 20u, "%s: %u notes by a human hand, %u without", k ? "the bass" : "the accompaniment", n[1], n[0]);
    }
    for (k = 0; k < 3u; k++) {                    /* the low drums have a level of their own, inside the drums' */
        bass_alone(0, BASS_CLEAR, 0);
        eng_set_param(EP_LV_BASS, 0);
        eng_set_param(EP_LV_DRUM, k == 2u ? 0 : 12);
        eng_set_param(EP_LV_LOW, k == 1u ? 0 : 12);
        render(44100 * 5);
        b = balance(&x);
        a = k ? a : b;
        OK(k == 0u ? x > -50.0 : k == 1u ? b > a + 3.0 && x > -50.0 : x < -90.0, "the low drums' level, step %u: %.1f dB, highs %.1f, before %.1f", k, x, b, a);
    }
    for (k = 0; k <= JE_NPATCH; k++) {            /* the accompaniment's instrument: 0 is the one not played, else the one named */
        uint32_t v, n = 0, other = 0;
        const uint32_t want = k ? k - 1u : VC_QANUN;
        fresh(VC_OUD);
        eng_rh_rhythm(7);
        eng_set_param(EP_BAND, 2);
        eng_set_param(EP_BACK_VOICE, (int32_t)k);
        eng_rh_play(1);
        for (i = 0; i < 40u; i++) {
            render(4410);
            for (v = JE_NLIVE; v < JE_NVOICE; v++)
                if (voices[v].on && vpart[v] == PT_COMP)
                    n += voices[v].p == &PATCHES[want], other += voices[v].p != &PATCHES[want];
        }
        OK(n > 10u && !other, "the accompaniment on instrument %u: %u times that one, %u times another", k, n, other);
    }
    for (k = 0; k < 3u; k++) {                    /* the mixer's keys: the player's notes alone, down to nothing */
        fresh(0);
        eng_fx(0);
        eng_set_param(EP_LV_KEYS, k == 0u ? 12 : k == 1u ? 0 : 6);
        eng_note_on(62, 100);
        render(44100);
        a = k ? a : peak;
        OK(k == 0u ? peak > 0.02 : k == 1u ? peak < 1e-4 : peak > a * 0.2 && peak < a * 0.6, "the keys at level %u: %.4f", k, peak);
        if (k == 1u) {
            eng_rh_play(1);
            render(44100);
            OK(peak > 0.05, "the band went with the keys");
        }
    }
}

static void cost(void)                            /* not a check: how much more the fullest band costs than six oud notes */
{
    static int32_t lr[256];
    clock_t t0;
    double a, b;
    uint32_t i, k;
    fresh(0);
    for (i = 0; i < 6u; i++)
        eng_note_on(50 + (int32_t)i * 4, 100);
    for (k = 0, t0 = clock(); k < 4000u; k++)
        eng_render(lr, 128, 4096u);
    a = (double)(clock() - t0);
    fresh(0);
    for (i = EP_ECHO; i <= EP_HISS; i++)
        eng_set_param(i, i == EP_ECHO_TIME ? 3 : 8);
    eng_set_param(EP_BAND, 3);
    eng_set_param(EP_LAYER, 5);
    eng_rh_play(1);
    eng_song(1, 3);
    for (i = 0; i < 6u; i++)
        eng_note_on(50 + (int32_t)i * 4, 100);
    for (k = 0, t0 = clock(); k < 4000u; k++)
        eng_render(lr, 128, 4096u);
    b = (double)(clock() - t0);
    printf("the fullest band costs %.1f times six oud notes (on this computer)\n", b / (a > 0.0 ? a : 1.0));
}

int main(int argc, char **argv)
{
    buf[0] = malloc(sizeof(double) * 44100 * 12);
    buf[1] = malloc(sizeof(double) * 44100 * 12);
    if (!buf[0] || !buf[1])
        return 1;
    test_fx();
    test_loops();
    test_loop_places();
    test_layer_keys();
    test_layer_side();
    test_shape();
    test_shape_joined();
    test_song();
    test_song_rules();
    test_song_long();
    test_joined();
    test_song_visit();
    test_band_out();
    test_band();
    test_settings();
    test_drone();
    test_filter();
    test_all_at_once();
    if (argc > 1 && !strcmp(argv[1], "cost"))
        cost();
    printf("seq_check: %d checks, %d failed\n", checks, fails);
    if (!fails)
        printf("seq_check ok\n");
    return fails != 0;
}
