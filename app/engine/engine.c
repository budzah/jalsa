/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* JALSA's sound engine, one unit: the tuning core, the FM voices, the mix and the limiter. Compiled on its own at -O2
 * (app/fm1.toml: o2) and included whole by the stand-alone tests. See engine.h for the two sides it has: the main
 * loop queues changes, the audio interrupt applies them at the start of its next block. */
#include "engine.h"
#include "../data/tables.h"
#include "../data/maqamat.h"
#include "../data/patches.h"
#include "../data/rhythms.h"
#include "../data/songs.h"
#include "../data/kit.h"
#include "../data/strings.h"

static volatile int8_t ep[EP_N];         /* the pages' settings (engine.h EP_*): the main loop writes, the audio reads */
static volatile uint8_t fx_want = 1, fx_lite;

#include "tuning.c"
#include "fm.c"
#include "string.c"
#include "fx.c"

/* ----------------------------------------------------------- main -> audio --- */
/* A ring the main loop writes and the audio interrupt reads; neither waits for the other. A full ring drops the
 * newest change, which 64 places make a thing of tests only. */
enum { EV_ON, EV_OFF, EV_ALL_OFF, EV_PATCH, EV_RH_PLAY, EV_RH_STOP, EV_RH_FILL, EV_RH_END, EV_RH_INTRO, EV_LOOP, EV_ERASE,
       EV_SONG, EV_SONG_OFF, EV_HAND, EV_HAND_KEEP };
typedef struct {
    uint8_t type, a, b, rsv;
} event_t;
#define EVQ 64u
static event_t evq[EVQ];
static volatile uint32_t ev_w, ev_r;

static void post(uint32_t type, uint32_t a, uint32_t b)
{
    uint32_t w = ev_w;
    if (w - ev_r >= EVQ)
        return;
    evq[w % EVQ].type = (uint8_t)type;
    evq[w % EVQ].a = (uint8_t)a;
    evq[w % EVQ].b = (uint8_t)b;
    ev_w = w + 1u;
}

/* The tuning crosses whole: the main loop fills a staging copy and raises its number, and the audio side takes the
 * copy at a block's start unless the main loop was in the middle of writing it. */
static tuning_t tun_stage, tun_now;
static volatile uint32_t tun_seq, tun_busy;
static uint32_t tun_seen;

/* The bend has two hands on it: the panel's wheel (the main loop) and a keyboard's own (MIDI in, the audio side).
 * Each keeps its own word, written whole, so neither undoes the other; the sound goes to their sum, held at the end
 * of the range, a 64th of the way each control tick (about 23 ms to get two thirds there). All in 1/65536 octave. */
static volatile int32_t bend_panel, bend_midi;   /* (where the sound is now: fm_bend, in fm.c) */
#define BEND_OCT ((JE_BEND * 3579139) >> 16)

static int32_t bend_oct(int32_t cents)
{
    if (cents > JE_BEND)
        cents = JE_BEND;
    if (cents < -JE_BEND)
        cents = -JE_BEND;
    return cents_to_oct(cents);
}

#include "rhythm.c"

/* ------------------------------------------------------------------ state --- */
static voice_t voices[JE_NVOICE];
static uint32_t note_age, live_patch;
#include "shape.c"
#include "seq.c"
static int32_t lim_dly[2][JT_CTRL];         /* the limiter looks one control tick ahead */
static uint32_t lim_req = 4096u, lim_gain = 4096u, master_now;

#define LIM_THR 7476000                   /* -1 dBFS of 24 bits */
#ifdef JALSA_TEST
static const fm_patch_t *eng_test_patch;
#endif
#define LIM_RELEASE 3u                    /* gain regained a tick, of 4096: about 0.5 s from silence */

void eng_init(void)
{
    uint32_t i;
    for (i = 0; i < JE_NVOICE; i++) {
        voices[i].on = 0;
        voices[i].rng = 0x9E3779B9u * (i + 1u);
    }
    for (i = 0; i < JT_CTRL; i++)
        lim_dly[0][i] = lim_dly[1][i] = 0;
    for (i = 0; i < EP_N; i++)
        ep[i] = 0;
    for (i = EP_LV_DRUM; i <= EP_LV_SONG; i++)
        ep[i] = 12;
    ep[EP_FEEL] = 8;
    ep[EP_FILL_LEN] = 1;
    ep[EP_BASS_LINE] = 3;
    ep[EP_LV_KEYS] = ep[EP_LV_LOW] = 12;
    ep[EP_DRONE_FILTER] = 15;
    ep[EP_DRONE_NOTES] = 1;
    ep[EP_HUMAN] = ep[EP_BASS_HUMAN] = 4;
    fx_want = 1;
    fx_lite = 0;
    band_cap = JE_NBAND;
    fx_reset();
    body_reset();
    seq_reset();
    ev_w = ev_r = 0;
    bend_panel = bend_midi = 0;
    fm_bend = 0;
    note_age = 0;
    live_patch = 0;
    lim_req = lim_gain = 4096u;
    rh_reset();
    rh.g_rhythm = rh.g_live = 128;
    rh.rng = 0x1F2E3D4Cu;
    rh_want = 0;
    rh_level = 1;
    rh_claps = 3;
    rh_mute = 0;
    rh_bass = 1;
    rh_balance = 0;
    rh_tempo = RHYTHMS[0].tempo;
    rh_nclap = rh_npulse = 0;
    ck_mode = SYNC_AUTO;
    ck_w = ck_r = 0;
    ck_reset();
    for (i = 0; i < JE_NRHYTHM; i++)
        own_has[i] = own_use[i] = 0;
    master_now = 0;
    tun_default(&tun_now);
    tun_stage = tun_now;
    tun_seq = tun_seen = 0;
    tun_busy = 0;
}

/* ------------------------------------------------------------- main loop --- */
void eng_note_on(int32_t note, uint32_t vel)
{
    if (note >= 0 && note <= 127)
        post(EV_ON, (uint32_t)note, vel > 127u ? 127u : vel ? vel : 1u);
}

void eng_note_off(int32_t note)
{
    if (note >= 0 && note <= 127)
        post(EV_OFF, (uint32_t)note, 0);
}

void eng_all_off(void) { post(EV_ALL_OFF, 0, 0); }

void eng_set_patch(uint32_t patch) { post(EV_PATCH, patch % JE_NPATCH, 0); }

void eng_set_bend(int32_t cents) { bend_panel = bend_oct(cents); }

void eng_bend_home(void)                     /* both hands off: also a bend a keyboard left behind */
{
    bend_panel = 0;
    bend_midi = 0;
}

int32_t eng_bend_now(void)
{
    int32_t b = fm_bend, a = b < 0 ? -b : b;
    a = (int32_t)(((uint32_t)a * 1200u + 32768u) >> 16);       /* 1/65536 octave -> cents, to the nearest */
    return b < 0 ? -a : a;
}

void eng_set_tuning(const tuning_t *t)
{
    tun_busy = 1;
    tun_stage = *t;
    tun_seq++;
    tun_busy = 0;
}

void eng_rh_play(int on) { post(on ? EV_RH_PLAY : EV_RH_STOP, 0, 0); }
void eng_rh_fill(void) { post(EV_RH_FILL, 0, 0); }
void eng_rh_end(void) { post(EV_RH_END, 0, 0); }
void eng_rh_rhythm(uint32_t i) { rh_want = (uint8_t)(i < JE_NRHYTHM ? i : 0u); }
void eng_rh_level(uint32_t level) { rh_level = (uint8_t)(level > 2u ? 2u : level); }
void eng_rh_tempo(uint32_t bpm) { rh_tempo = (uint16_t)(bpm < 40u ? 40u : bpm > 240u ? 240u : bpm); }
void eng_rh_claps(uint32_t step) { rh_claps = (uint8_t)(step > 4u ? 4u : step); }
void eng_rh_balance(int32_t b) { rh_balance = (int8_t)(b < -8 ? -8 : b > 8 ? 8 : b); }
void eng_rh_bass(int on) { rh_bass = on != 0; }
void eng_rh_mute(uint32_t mask) { rh_mute = (uint8_t)(mask & 15u); }
void eng_rh_intro(void) { post(EV_RH_INTRO, 0, 0); }
void eng_rh_sync(int on) { rh_sync = on != 0; }
int eng_rh_synced(void) { return rh_sync; }
void eng_set_param(uint32_t id, int32_t v)
{
    if (id < EP_N)
        ep[id] = (int8_t)v;
}
int32_t eng_get_param(uint32_t id) { return id < EP_N ? ep[id] : 0; }
void eng_fx(int on) { fx_want = on != 0; }
void eng_loop_tap(void) { post(EV_LOOP, 0, 0); }
void eng_loop_erase(void) { post(EV_ERASE, 0, 0); }
uint32_t eng_loop_state(uint32_t i) { return i > 1u ? LOOP_EMPTY : lps[i].state == LP_PLAY && lps[i].muted ? (uint32_t)LOOP_MUTED : lps[i].state; }
void eng_song(int on, uint32_t number)     /* the number: the page's, or the caller's */
{
    if (on && ep[EP_SONG_SEED])
        number = (uint32_t)ep[EP_SONG_SEED];
    post(on ? EV_SONG : EV_SONG_OFF, number, 0);
}
uint32_t eng_song_number(void) { return song_want ? song_want : song.seed; }
void eng_song_pick(uint32_t number) { if (number && number < 100u) song_want = (uint8_t)number; }
uint32_t eng_song_part(void) { return !song.on ? 0u : song.sec == SC_LAZIMA && !song.step ? 5u : song.sec == SC_SOLO ? 2u : song.sec; }     /* 5: the way in */
int eng_song_on(void) { return song.on; }
uint32_t eng_song_role(void) { return song.on && song.sec ? sg_role[0] & 3u : (uint32_t)ROLE_MELODY; }
void eng_guard(uint32_t level)
{
    band_cap = (uint8_t)(level ? 4u : JE_NBAND);
    fx_lite = level > 1u;
}
int eng_rh_playing(void) { return rh.playing; }
int eng_rh_has(uint32_t i) { return i < JE_NRHYTHM && RHYTHMS[i].len[0] != 0u; }
uint32_t eng_rh_start_tempo(uint32_t i) { return RHYTHMS[i < JE_NRHYTHM ? i : 0u].tempo; }
uint32_t eng_rh_nclap(void) { return rh_nclap; }
uint32_t eng_rh_npulse(void) { return rh_npulse; }
uint32_t eng_rh_now(void) { return rh.rhythm; }
void eng_sync_mode(uint32_t mode) { ck_mode = (uint8_t)(mode <= SYNC_OFF ? mode : SYNC_AUTO); }
int eng_sync_led(void) { return ck_ext; }
uint32_t eng_rh_tempo_now(void) { return rh_tempo; }
void eng_au_sync(uint32_t status, uint32_t value) { ck_msg(status, value); }
void eng_band_out(int on) { mo_on = on != 0; }
int eng_au_band_out(uint32_t *msg, uint32_t *tick)
{
    if (mo_r == mo_w)
        return 0;
    *msg = mo[mo_r % MO_N].msg, *tick = mo[mo_r % MO_N].tick;
    mo_r++;
    return 1;
}
int eng_au_sync_out(uint32_t *status, uint32_t *tick)
{
    if (ck_r == ck_w)
        return 0;
    *status = ck_out[ck_r % CK_OUT].what, *tick = ck_out[ck_r % CK_OUT].tick;
    ck_r++;
    return 1;
}
uint32_t eng_rh_pos(void)
{
    const uint32_t p = rh.pos, c = RHYTHMS[rh.rhythm].cycle;
    return p % c;
}
uint32_t eng_rh_cycle(uint32_t r) { return RHYTHMS[r % JE_NRHYTHM].cycle; }
uint32_t eng_bass_note(void) { return (uint32_t)bass.note; }      /* the last one played */
int32_t eng_st_degree(uint32_t s)                /* the degree a bass step sounds, 0 the tonic */
{
    int leant;
    const int32_t d = st_deg(s, &leant);
    return leant ? leans(0, d) : d;
}
uint32_t eng_degree_pc(int32_t d) { return (uint32_t)deg_note(d) % 12u; }
uint32_t eng_rh_steps(uint32_t r) { return RHYTHMS[r % JE_NRHYTHM].steps; }

/* the player's own pattern (steps.c): the main loop writes it a step at a time, each whole */
void eng_st_copy(uint32_t r, uint32_t level)
{
    uint32_t i, k;
    r %= JE_NRHYTHM;
    for (i = 0; i < ST_NPART; i++)
        for (k = 0; k < ST_PLACES; k++)
            own[r][i][k] = (uint16_t)(k < RHYTHMS[r].cycle ? st_written(r, level < 3u ? level : 1u, i, k) : 0u);
    own_has[r] = 1;
}
void eng_st_use(uint32_t r, int on) { r %= JE_NRHYTHM, own_use[r] = own_has[r] && on, st_look(r); }
int eng_st_used(uint32_t r) { return own_use[r % JE_NRHYTHM]; }
int eng_st_has(uint32_t r) { return own_has[r % JE_NRHYTHM]; }
uint32_t eng_st_get(uint32_t r, uint32_t part, uint32_t place)
{
    r %= JE_NRHYTHM;
    if (part >= ST_NPART || place >= RHYTHMS[r].cycle)
        return 0;
    return own_use[r] ? own[r][part][place] : st_written(r, rh_level, part, place);
}
uint32_t eng_st_mine(uint32_t r, uint32_t part, uint32_t place) { return own[r % JE_NRHYTHM][part % ST_NPART][place % ST_PLACES]; }
void eng_st_load(uint32_t r, uint32_t part, uint32_t place, uint32_t step)
{
    if (part < ST_NPART && place < ST_PLACES)
        own[r % JE_NRHYTHM][part][place] = (uint16_t)step;
}
void eng_st_mark(uint32_t r, int has, int used) { r %= JE_NRHYTHM, own_has[r] = has != 0, own_use[r] = has && used, st_look(r); }
void eng_st_set(uint32_t r, uint32_t part, uint32_t place, uint32_t step)      /* (the first change makes the copy it is made in) */
{
    if (!own_has[r % JE_NRHYTHM])
        eng_st_copy(r, rh_level);
    eng_st_load(r, part, place, step);
    eng_st_use(r, 1);
    if (part == ST_BASS)                                 /* what is written now is heard: "with the band" */
        ep[EP_BASS_LINE] = 3;
}
void eng_st_hand(uint32_t part, uint32_t deg, uint32_t vel, int keep) { post(keep ? EV_HAND_KEEP : EV_HAND, part % ST_NPART + ST_NPART * (deg < 28u ? deg : 7u), vel > 127u ? 127u : vel); }
uint32_t eng_st_hits(uint32_t part) { return part == ST_BASS ? bass_nhit : part < ST_BASS ? st_hit[part] : 0u; }
uint32_t eng_seq_notes(void)                      /* what the loops and the song sound, for the keys' lights */
{
    uint32_t i, on = 0;
    for (i = JE_NLIVE; i < JE_NVOICE; i++)
        if (voices[i].on && voices[i].gate && vpart[i] >= PT_LOOP1) {
            int32_t n = voices[i].note;
            while (n < JE_KEY0)
                n += 12;
            while (n > JE_KEY0 + 26)
                n -= 12;
            on |= 1u << (n - JE_KEY0);
        }
    return on;
}

/* ------------------------------------------------------------ audio side --- */
void eng_au_bend(int32_t cents) { bend_midi = bend_oct(cents); }

/* a live note's own layer ends with it, wherever it sounds (an octave away, or folded into the band's range) */
static void layer_off(int32_t note)
{
    uint32_t i;
    for (i = JE_NLIVE; i < JE_NVOICE; i++)
        if (voices[i].on && voices[i].gate && vpart[i] == PT_LAYER && voices[i].src == note)
            voice_release(&voices[i]);
}

/* how bright the Sound page makes a voice that has just started (its envelope: shape.c) */
static void live_shape(uint32_t v)
{
    static const uint16_t BRIGHT[17] = {64, 76, 91, 108, 128, 152, 181, 215, 256, 304, 362, 431, 512, 609, 724, 861, 1024};
    voice_t *o = &voices[v];
    const uint32_t car = ALG_CAR[o->p->alg & 7u];
    uint32_t k, x;
    if (o->p->string) {
        x = ((uint32_t)strs[v].exb * BRIGHT[ep[EP_BRIGHT] + 8]) >> 8;
        strs[v].exb = (int32_t)(x > 1024u ? 1024u : x < 40u ? 40u : x);
        return;
    }
    for (k = 0; k < NOP; k++) {
        if (!(car >> k & 1u)) {
            x = ((uint32_t)o->peak[k] * BRIGHT[ep[EP_BRIGHT] + 8]) >> 8;
            o->peak[k] = (uint16_t)(x > 60000u ? 60000u : x);
        }
    }
}

/* the ornament a live note starts with */
static const uint16_t ORN_T[16] = {600, 540, 490, 440, 400, 360, 330, 300, 270, 245, 225, 205, 190, 175, 160, 150};   /* ticks */
static const uint16_t TREM_T[16] = {606, 553, 504, 460, 419, 382, 348, 318, 289, 264, 241, 219, 200, 182, 166, 152};       /* the tremolo's strokes: 4.5 a second to 18, as a hand can */
static void live_ornament(uint32_t v, int32_t note)
{
    voice_t *o = &voices[v];
    o->orn = (uint8_t)ep[EP_ORN];
    o->orn_t = o->orn == 3u ? TREM_T[ep[EP_ORN_SPEED] & 15] : ORN_T[ep[EP_ORN_SPEED] & 15];
    if (o->orn == 1u || o->orn == 2u)
        o->swing = part_pitch(tun_neighbour(&tun_now, note, 1)) - part_pitch(note);
    if (o->orn == 1u) {                       /* the grace note: the note above, for a moment, then down to it */
        o->slide = o->swing;
        o->orn_t = (uint16_t)(o->orn_t >> 1);
    }
}

static void ornament_tick(uint32_t v)
{
    voice_t *o = &voices[v];
    uint32_t k;
    int32_t d;
    if (o->orn_t)
        o->orn_t--;
    if (o->orn == 1u && !o->orn_t) {
        o->slide -= o->slide > 31 || o->slide < -31 ? o->slide >> 5 : o->slide;
    } else if (o->orn == 2u && o->gate) {     /* the trill: to the note above and back while the key is down */
        const int up = o->orn_t < ORN_T[ep[EP_ORN_SPEED] & 15] >> 1;
        d = (up ? o->swing : 0) - o->slide;
        o->slide += d > 15 || d < -15 ? d >> 4 : d;
        if (!o->orn_t)
            o->orn_t = ORN_T[ep[EP_ORN_SPEED] & 15];
    } else if (o->orn == 2u) {
        o->slide -= o->slide > 15 || o->slide < -15 ? o->slide >> 4 : o->slide;
    } else if (o->orn == 3u && o->gate && !o->orn_t) {        /* the risha's tremolo: the same note struck again */
        o->orn_t = TREM_T[ep[EP_ORN_SPEED] & 15];
        if (o->p->string)
            string_again(v, &STRINGS[o->p->string - 1u], o->vel);
        else
            for (k = 0; k < NOP; k++) {
                o->env[k] >>= 1;
                o->stage[k] = ST_ATTACK;
            }
    }
}

void eng_au_note_on(int32_t note, uint32_t vel)
{
    uint32_t i, pick = 0, oldest = 0xFFFFFFFFu;
    if (note < 0 || note > 127)
        return;
    if (rh_sync)                              /* the rhythm was waiting for this note */
        rh_play();
    tp.last_live = (uint8_t)note;
    sg_ear.note[sg_ear.now & 7u] = (uint8_t)note;        /* (the endless song listens: seq.c, sg_listen) */
    sg_ear.now = (uint8_t)((sg_ear.now + 1u) & 7u);
    sg_ear.n = (uint8_t)(sg_ear.n < 8u ? sg_ear.n + 1u : 8u);
    lp_note(note, vel);
    layer_off(note);                          /* (the same note again: its layer starts again too) */
    if (ep[EP_LAYER]) {
        const uint32_t v = band_on(PT_LAYER, (uint32_t)ep[EP_LAYER] - 1u, note + 12 * ep[EP_LAYER_OCT], vel);
        if (v < JE_NVOICE)
            voices[v].src = (int16_t)note;
    }
    for (i = 0; i < JE_NLIVE; i++) {          /* the same note again takes its own voice back */
        if (voices[i].on && voices[i].note == note && voices[i].gate) {
            pick = i;
            goto start;
        }
    }
    for (i = 0; i < JE_NLIVE; i++) {          /* a free voice, else the oldest note */
        if (!voices[i].on) {
            pick = i;
            goto start;
        }
        if (voices[i].age < oldest) {
            oldest = voices[i].age;
            pick = i;
        }
    }
start:
#ifdef JALSA_TEST
    if (eng_test_patch) {                     /* a test's own voice (app/tests/fm_check.c: a plain sine to measure) */
        voice_start(&voices[pick], eng_test_patch, note, vel, ++note_age);
        return;
    }
#endif
    voice_start(&voices[pick], &PATCHES[live_patch], note, vel, ++note_age);
    if (PATCHES[live_patch].string)
        voice_string(pick, &PATCHES[live_patch], note, vel, 1);
    vpart[pick] = PT_LIVE;
    voice_shape(pick, ROLE_KEYS);
    if (ep[EP_BRIGHT])
        live_shape(pick);
    if (ep[EP_ORN])
        live_ornament(pick, note);
}

void eng_au_note_off(int32_t note)
{
    uint32_t i;
    for (i = 0; i < JE_NLIVE; i++)
        if (voices[i].on && voices[i].gate && voices[i].note == note)
            voice_release(&voices[i]);
    if (note < 0 || note > 127)
        return;
    lp_note(note, 0);
    layer_off(note);
}

void eng_panic(void)
{
    uint32_t i;
    for (i = 0; i < JE_NVOICE; i++)
        voices[i].on = 0;
    rh_reset();
    seq_reset();
    fx_reset();
    body_reset();
    for (i = 0; i < JT_CTRL; i++)
        lim_dly[0][i] = lim_dly[1][i] = 0;
    ev_r = ev_w;
}

static void drain(void)
{
    uint32_t i;
    if (tun_seq != tun_seen && !tun_busy) {
        uint32_t seq = tun_seq;
        tun_now = tun_stage;
        if (!tun_busy && seq == tun_seq)      /* (taken whole: the main loop did not write meanwhile) */
            tun_seen = seq;
    }
    while (ev_r != ev_w) {
        event_t e = evq[ev_r % EVQ];
        ev_r++;
        switch (e.type) {
        case EV_ON:
            eng_au_note_on(e.a, e.b);
            break;
        case EV_OFF:
            eng_au_note_off(e.a);
            break;
        case EV_ALL_OFF:
            for (i = 0; i < JE_NVOICE; i++)       /* the player's notes; and if no rhythm runs, all there is but the drone */
                if (voices[i].on && voices[i].gate && (vpart[i] <= PT_LAYER || (!rh.playing && vpart[i] != PT_DRONE)))
                    voice_release(&voices[i]);
            if (!rh.playing)
                seq_stop();
            break;
        case EV_PATCH:
            live_patch = e.a % JE_NPATCH;     /* notes already sounding keep the voice they started with */
            break;
        case EV_RH_PLAY:
            rh_play();
            break;
        case EV_RH_STOP:
            rh_stop();
            break;
        case EV_RH_FILL:
            rh_fill();
            break;
        case EV_RH_END:
            rh.ending = rh.playing;
            break;
        case EV_RH_INTRO:
            rh_play_as(1);
            break;
        case EV_LOOP:
            lp_tap();
            break;
        case EV_ERASE:
            lp_erase();
            break;
        case EV_SONG:                         /* with no drums yet, an intro first */
            if (!rh.playing)
                rh_play_as(1);
            song_want = 0;
            sg_start(e.a);
            break;
        case EV_SONG_OFF:
            sg_stop();
            break;
        case EV_HAND:
        case EV_HAND_KEEP:
            st_hand(e.a % ST_NPART, e.a / ST_NPART, e.b, e.type == EV_HAND_KEEP);
            break;
        default:
            break;
        }
    }
}

static uint32_t lim_need(const int32_t *x)    /* the gain (of 4096) that keeps this tick under the threshold */
{
    uint32_t i, peak = 0;
    for (i = 0; i < JT_CTRL; i++) {
        uint32_t a = (uint32_t)(x[i] < 0 ? -x[i] : x[i]);
        if (a > peak)
            peak = a;
    }
    if (peak <= (uint32_t)LIM_THR)
        return 4096u;
    return (((uint32_t)LIM_THR >> 4) << 12) / ((peak >> 4) + 1u);
}

/* one tick of one voice, by whichever way it makes its sound */
static void voice_any(uint32_t v, int32_t *mix)
{
    voice_t *o = &voices[v];
    int32_t pitch;
    if (vpart[v] == PT_LIVE && o->orn)
        ornament_tick(v);
    o->ofs = (vpart[v] <= PT_LAYER ? fm_bend + o->slide : 0) + o->shift;
    if (!o->p->string) {
        voice_tick(o, &tun_now, mix);
        return;
    }
    o->penv = (o->penv * (int32_t)(JT_DECAY[o->p->penv_time > 127u ? 127u : o->p->penv_time] >> 1)) >> 15;
    pitch = (int32_t)tun_pitch(&tun_now, o->note) + ((o->penv * 13981) >> 16) + o->ofs + voice_moves(o);
    if (o->fade < 65535u)
        o->fade = o->fade + o->fade_k > 65535u ? 65535u : o->fade + o->fade_k;
    if (!string_tick(v, &STRINGS[o->p->string - 1u], pitch < 0 ? 0u : (uint32_t)pitch, o->gate, o->fade < 65535u ? (o->vg_q4 * (o->fade + 1u)) >> 16 : o->vg_q4, mix) && !(vpart[v] == PT_LIVE && o->orn == 3u && o->gate))
        o->on = 0;                            /* (a tremolo's string may fall silent between two strokes) */
}

/* what a part sends, Q7: the panel's amount, faded out by the FX button */
static int32_t fx_amount(uint32_t id) { return ep[id] * fx.on * 2; }        /* 0..15 -> Q8 x 30 */

/* one tick of the whole band into mix[2][]: the parts, what they send to the effects, the tape */
static void band_tick(int32_t (*mix)[JT_CTRL])
{
    static const uint8_t LVL[PT_N] = {0, EP_LV_LAYER, EP_LV_DRONE, EP_LV_BACK, EP_LV_LOOP1, EP_LV_LOOP2, EP_LV_SONG};
    int32_t live[JT_CTRL], back[JT_CTRL], drum[2][JT_CTRL], clap[2][JT_CTRL], low[JT_CTRL], tmp[JT_CTRL];
    int32_t es[JT_CTRL], rs[JT_CTRL], cs[JT_CTRL], own[JT_CTRL], dr[JT_CTRL], bowed[3][JT_CTRL];   /* the player's, the band's, the layer's */
    int bows[2] = {0, 0};
    uint32_t i, v;
    int32_t gr, gl;
    for (i = 0; i < JT_CTRL; i++)
        bowed[0][i] = bowed[1][i] = bowed[2][i] = dr[i] = own[i] = live[i] = back[i] = drum[0][i] = drum[1][i] = clap[0][i] = clap[1][i] = low[i] = 0;
    shape_tick++;
    rhythm_tick(drum, clap, low);
    seq_tick();
    for (v = 0; v < JE_NVOICE; v++) {
        int32_t lv, *to;
        if (!voices[v].on)
            continue;
        if (v < JE_NLIVE) {
            const int bow = voices[v].p->flags >> 1 & 1;
            voice_any(v, bow ? bowed[0] : own);
            bows[0] |= bow;
            continue;
        }
        for (i = 0; i < JT_CTRL; i++)
            tmp[i] = 0;
        voice_any(v, tmp);
        lv = (int32_t)lv_q7(LVL[vpart[v]]);
        to = vpart[v] == PT_LAYER ? live : vpart[v] == PT_DRONE ? dr : back;
        if (voices[v].p->flags & 2u && vpart[v] != PT_DRONE)       /* (the drone stays behind: without the wood's brightness) */
            i = vpart[v] == PT_LAYER ? 2u : 1u, to = bowed[i], bows[i & 1u] = 1;      /* (the layer is the player's: it stays with the keys) */
        for (i = 0; i < JT_CTRL; i++)
            to[i] += (tmp[i] >> 7) * lv;
    }
    drone_line(dr, (int32_t)lv_q7(EP_LV_DRONE));
    for (i = 0; i < JT_CTRL; i++)
        back[i] += dr[i];
    gl = (int32_t)lv_q7(EP_LV_KEYS);          /* the player's own notes, at the mixer's level */
    for (i = 0; i < JT_CTRL; i++)
        bowed[0][i] = (gl == 128 ? bowed[0][i] : (bowed[0][i] >> 7) * gl) + bowed[2][i];
    body_tick(0, bowed[0], bows[0]);
    body_tick(1, bowed[1], bows[1]);
    for (i = 0; i < JT_CTRL; i++)
        live[i] += bowed[0][i], back[i] += bowed[1][i];
    for (i = 0; i < JT_CTRL; i++)
        live[i] += gl == 128 ? own[i] : (own[i] >> 7) * gl;
    for (v = 0; v < 2u; v++)                  /* the claps' share for the room is kept; then the drums and they are one sound */
        for (i = 0; i < JT_CTRL; i++)
            drum[v][i] += clap[v][i];
    glue_tick(drum);
    gr = rh.g_rhythm;
    gl = rh.g_live;
    if (gl != 128)
        for (i = 0; i < JT_CTRL; i++)
            live[i] = ((live[i] >> 4) * gl) >> 3;
    if (gr != 128)
        for (i = 0; i < JT_CTRL; i++) {
            for (v = 0; v < 2u; v++) {
                drum[v][i] = ((drum[v][i] >> 4) * gr) >> 3;
                clap[v][i] = ((clap[v][i] >> 4) * gr) >> 3;
            }
            low[i] = ((low[i] >> 4) * gr) >> 3;
            back[i] = ((back[i] >> 4) * gr) >> 3;
        }
    flt_set();
    if (flt.wet && flt.band)
        flt_line(0, drum[0]), flt_line(1, drum[1]), flt_line(2, low), flt_line(3, back);
    for (i = 0; i < JT_CTRL; i++)
        for (v = 0; v < 2u; v++)
            mix[v][i] = live[i] + back[i] + low[i] + drum[v][i];
    fx.on = fx_to(fx.on, fx_want ? 256 : 0);
    fx.echo += (fx_amount(EP_ECHO) - fx.echo) >> 6;
    fx.room += (fx_amount(EP_ROOM) - fx.room) >> 6;
    fx.cho += (fx_amount(EP_CHORUS) - fx.cho) >> 6;
    fx.warm = fx_to(fx.warm, (ep[EP_WARMTH] * fx.on) >> 4);
    fx.wob = fx_to(fx.wob, (ep[EP_WOBBLE] * fx.on) >> 4);
    fx.hiss = fx_to(fx.hiss, (ep[EP_HISS] * fx.on) >> 4);
    {
        const int32_t e = fx.echo >> 6, r = fx.room >> 6, c = fx.cho >> 6;         /* 0..120: Q7 */
        const int32_t be = fx.on > 0 ? (fx_amount(EP_BAND_ECHO) >> 6) : 0, cr = (r * (4 + 2 * ep[EP_CLAP_ROOM])) >> 4;
        for (i = 0; i < JT_CTRL; i++) {
            const int32_t play = (live[i] >> 7) + (back[i] >> 8), hits = (drum[0][i] >> 8) + (drum[1][i] >> 8);
            const int32_t hands = flt.band && flt.wet ? 0 : (clap[0][i] >> 8) + (clap[1][i] >> 8);    /* (a filtered band's claps stay out of the room) */
            es[i] = play * e + hits * be;
            rs[i] = play * r + hands * cr + (hits >> 2) * r;
            cs[i] = play * c;
        }
        fx_tick(es, rs, cs, mix, rh_tempo);
    }
    if (flt.wet && !flt.band)
        flt_line(0, mix[0]), flt_line(1, mix[1]);
    tape_tick(mix);
}

/* n stereo frames, n a multiple of JT_CTRL; the effects make the two sides different. One limiter for both holds
 * one tick back so its gain is already down when a peak arrives, and never lets a sample past -1 dBFS. */
/* what the band has begun and ended since the last look (rhythm.c: mo_) */
static void mo_look(void)
{
    static const uint8_t CHAN[PT_N] = {0, 0, 4, 3, 6, 7, 5};       /* the drone, the accompaniment, the loops, the song: 1 to 16 */
    static struct { uint8_t chan, note; uint32_t age; } told[JE_NVOICE - JE_NLIVE + 1u];
    uint32_t i;
    if (!mo_on && !told[0].chan) {
        for (i = 1; i < JE_NVOICE - JE_NLIVE + 1u && !told[i].chan; i++)
            ;
        if (i > JE_NVOICE - JE_NLIVE)
            return;
    }
    for (i = 0; i < JE_NVOICE - JE_NLIVE + 1u; i++) {
        const voice_t *v = i ? &voices[JE_NLIVE + i - 1u] : 0;
        const uint32_t age = v ? v->age : bass.born, vel = v ? v->vel : bass.vel;
        uint32_t chan = 0;
        if (mo_on && (v ? v->on && v->gate : bass.on && bass.gate && !bass.dead))
            chan = v ? CHAN[vpart[JE_NLIVE + i - 1u] % PT_N] : 2u;
        if (told[i].chan && (chan != told[i].chan || age != told[i].age)) {
            if (mo_w - mo_r >= MO_N - 8u)                 /* (no room: next time) */
                continue;
            mo_put(0x80u | (told[i].chan - 1u), told[i].note, 0, 0);
            told[i].chan = 0;
        }
        if (chan && !told[i].chan && mo_w - mo_r < MO_N - 8u) {
            told[i].chan = (uint8_t)chan, told[i].age = age;
            told[i].note = (uint8_t)(v ? v->note : bass.note);
            mo_put(0x90u | (chan - 1u), told[i].note, vel < 1u ? 1u : vel > 127u ? 127u : vel, 0);
        }
    }
}

void eng_render(int32_t *lr, uint32_t n, uint32_t gain_q12)
{
    uint32_t off, i, v;
    const int32_t mstep = n ? ((int32_t)gain_q12 - (int32_t)master_now) * 256 / (int32_t)n : 0;
    int32_t master_q20 = (int32_t)master_now << 8;
    ck_in_block = 0;
    drain();
    for (off = 0; off + JT_CTRL <= n; off += JT_CTRL) {
        int32_t mix[2][JT_CTRL];
        uint32_t need, g_end, g = lim_gain;
        int32_t gstep;
        {                                                 /* the bend glides to where the two wheels put it */
            int32_t want = bend_panel + bend_midi, d;
            if (want > BEND_OCT)
                want = BEND_OCT;
            if (want < -BEND_OCT)
                want = -BEND_OCT;
            d = want - fm_bend;
            fm_bend = d > -64 && d < 64 ? fm_bend + d : fm_bend + (d >> 6);
        }
        ck_in_block = off / JT_CTRL;
        band_tick(mix);
        need = lim_need(mix[0]);
        g_end = lim_need(mix[1]);
        need = need < g_end ? need : g_end;
        g_end = lim_req < need ? lim_req : need;          /* what the held tick needs, and the one behind it */
        if (g_end > g + LIM_RELEASE)
            g_end = g + LIM_RELEASE;
        gstep = ((int32_t)g_end - (int32_t)g) * 256 / (int32_t)JT_CTRL;
        for (i = 0; i < JT_CTRL; i++) {
            int32_t gq = ((int32_t)g << 8) + gstep * (int32_t)(i + 1u);          /* limiter gain, Q20 */
            int32_t s, o;
            master_q20 += mstep;
            for (v = 0; v < 2u; v++) {
                s = muls20(muls20(lim_dly[v][i], gq), master_q20);      /* 64-bit products, each in its own call (fm.c) */
                o = s > 8388607 ? 8388607 : s < -8388607 ? -8388607 : s;
                lr[2u * (off + i) + v] = o;
                lim_dly[v][i] = mix[v][i];
            }
        }
        lim_gain = g_end;
        lim_req = need;
    }
    for (i = off; i < n; i++)                             /* (a block that is not a multiple of the tick: silence) */
        lr[2u * i] = lr[2u * i + 1u] = 0;
    master_now = gain_q12;
    mo_look();
}

/* ---------------------------------------------------------------- read-outs --- */
uint32_t eng_voices(void)
{
    uint32_t i, n = 0;
    for (i = 0; i < JE_NLIVE; i++)
        n += voices[i].on;
    return n;
}

uint32_t eng_band_voices(void)
{
    uint32_t i, n = 0;
    for (i = JE_NLIVE; i < JE_NVOICE; i++)
        n += voices[i].on;
    return n;
}

uint32_t eng_patch(void) { return live_patch; }
uint32_t eng_limit_q12(void) { return lim_gain; }
const tuning_t *eng_tuning(void) { return &tun_now; }
uint32_t eng_nmaqam(void) { return JE_NMAQAM; }
uint32_t eng_npatch(void) { return JE_NPATCH; }
const char *eng_maqam_name(uint32_t i) { return MAQAM_LATIN[i % JE_NMAQAM]; }
const char *eng_patch_name(uint32_t i) { return PATCH_LATIN[i % JE_NPATCH]; }
