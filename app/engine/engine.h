/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* JALSA's sound engine: the tuning core and the FM voices. Plain C with no platform calls, so the same file runs in
 * the firmware, the host simulator, the browser emulator and the stand-alone tests (app/tests/ *_check.c).
 * Fixed point throughout: no float, no double, no division by a constant, and every 64-bit multiply in a call of its
 * own (the FM-1's processor faults on one beside a load: base/bsp/docs/CPU.md, and engine/fm.c). */
#pragma once
#include <stdint.h>

#define JE_SR 44100u           /* the platform's audio rate */
#define JE_NLIVE 6u            /* live notes; the oldest is stolen */
#define JE_NBAND 8u            /* the band's own voices: the layer, the drone, the accompaniment, the loops, the song */
#define JE_NVOICE (JE_NLIVE + JE_NBAND)
#define JE_NRHYTHM_MAX 9u      /* the tapes (assets/rhythms/, tools/gen_data.py) */
#define JE_KEY0 53             /* the FM-1's lowest key, F3 */

/* ---------------------------------------------------------------- tuning --- */
/* Twelve offsets, one per pitch class, plus a master tune. A maqam is a preset that fills them from its tonic.
 * The keys stay chromatic and nothing is locked out. */
typedef struct {
    uint16_t low;          /* bit pc: that pitch class sounds a quarter tone low (0 = C) */
    int8_t cents[12];      /* an exact value for a lowered pitch class, 0 = the quarter-tone depth */
    int8_t depth;          /* quarter-tone depth in cents, -30 .. -70 */
    int8_t master;         /* master tune in cents, -50 .. +50, around A = 440 */
    uint8_t maqam;         /* index into MAQAMAT */
    uint8_t tonic;         /* pitch class of the tonic, 0 = C */
} tuning_t;

#define TUN_DEPTH_DEFAULT (-50)
#define TUN_DEPTH_MIN (-70)
#define TUN_DEPTH_MAX (-30)
#define TUN_MASTER_MAX 50

void tun_default(tuning_t *t);                                   /* Bayati on D, -50 cents, A = 440 */
void tun_set_maqam(tuning_t *t, uint32_t maqam, uint32_t tonic);  /* rebuilds the offsets; manual flips are lost */
void tun_flip(tuning_t *t, uint32_t pc);                         /* one pitch class between plain and lowered */
void tun_set_depth(tuning_t *t, int32_t cents);
void tun_set_master(tuning_t *t, int32_t cents);
int32_t tun_offset(const tuning_t *t, uint32_t pc);              /* that pitch class's offset in cents, 0 or below */
int32_t tun_cents(const tuning_t *t, int32_t note);              /* a MIDI note's pitch in cents above note 0, all in */
uint32_t tun_pitch(const tuning_t *t, int32_t note);             /* the same pitch in 1/65536 octave above note 0 */
uint32_t tun_inc(uint32_t pitch);                                /* that pitch -> phase increment a sample (2^32 a cycle) */
int32_t tun_neighbour(const tuning_t *t, int32_t note, int32_t dir);   /* the maqam's next note below (-1) or above (+1) */
uint32_t tun_scale_mask(const tuning_t *t);                      /* bit pc: that pitch class belongs to the maqam */

/* ---------------------------------------------------------------- engine --- */
/* The main loop's side. Each call is queued and takes effect at the next audio block. */
void eng_init(void);
void eng_note_on(int32_t note, uint32_t vel);     /* a MIDI note through the tuning, on the live voice */
void eng_note_off(int32_t note);
void eng_all_off(void);                           /* every note released */
void eng_set_patch(uint32_t patch);               /* the live voice, 0 .. JE_NPATCH-1 */
void eng_set_tuning(const tuning_t *t);           /* sounding notes follow at once */
void eng_set_bend(int32_t cents);                 /* the panel's wheel: every sounding note bent by this much,
                                                   * -JE_BEND .. +JE_BEND; the sound glides there, so steps from a knob
                                                   * are heard as a slide. A keyboard's wheel (eng_au_bend) adds to it */
void eng_bend_home(void);                         /* no bend from either: the panel's and a keyboard's both at rest */
#define JE_BEND 200

/* The rhythm (engine/rhythm.c). Play, stop, fill and ending are queued like notes; the rest are settings. */
void eng_rh_play(int on);                         /* 1: from the first stroke, at once; 0: silence, at once */
void eng_rh_fill(void);                           /* the second half of this cycle becomes a fill */
void eng_rh_end(void);                            /* one last stroke at the end of the cycle, then it stops */
void eng_rh_rhythm(uint32_t i);                   /* the tape; while playing it changes at the end of the cycle */
void eng_rh_level(uint32_t level);                /* 0 light, 1 main, 2 full: at the end of the cycle */
void eng_rh_tempo(uint32_t bpm);                  /* counted pulses a minute, 40 .. 240 */
void eng_rh_claps(uint32_t step);                 /* KNOB3: 0 nobody .. 4 two rows with doubles */
void eng_rh_balance(int32_t b);                   /* -8 only the keys .. 0 both .. +8 only the band */
void eng_rh_bass(int on);
enum { RH_DUM = 1, RH_TAK = 2, RH_CLAP = 4, RH_BASS = 8 };
void eng_rh_mute(uint32_t mask);                  /* RH_ bits: those are silent */

void eng_rh_intro(void);                          /* play, but the first cycle is drums alone, with a fill: the intro */
void eng_rh_sync(int on);                         /* 1: the rhythm starts with the next live note */
int eng_rh_synced(void);

/* The player's own pattern for a tape (engine/steps.c): a step is one 16-bit number, 0 nothing. */
enum { ST_DUM, ST_TAK, ST_KA, ST_LOW, ST_MID, ST_RIQ, ST_CLAP, ST_BASS, ST_NPART };
#define ST_PLACES 24u
void eng_st_copy(uint32_t r, uint32_t level);     /* it starts again as what the tape plays at that level */
void eng_st_use(uint32_t r, int on);              /* 1: the tape plays it; 0: as written. It is kept either way */
int eng_st_used(uint32_t r);
int eng_st_has(uint32_t r);
uint32_t eng_st_get(uint32_t r, uint32_t part, uint32_t place);      /* the player's, or while it is not used the written one */
uint32_t eng_st_mine(uint32_t r, uint32_t part, uint32_t place);     /* the player's, used or not */
void eng_st_set(uint32_t r, uint32_t part, uint32_t place, uint32_t step);
void eng_st_load(uint32_t r, uint32_t part, uint32_t place, uint32_t step);   /* one kept by the flash, used or not */
void eng_st_mark(uint32_t r, int has, int used);
void eng_st_hand(uint32_t part, uint32_t deg, uint32_t vel, int keep);     /* that part struck now (the bass on this note, as a step
                                                  * has it: 7 the tonic); keep: and put into the pattern */
uint32_t eng_bass_note(void);                    /* the bass's last note */
int32_t eng_st_degree(uint32_t s);               /* the degree a bass step sounds, 0 the tonic */
uint32_t eng_st_hits(uint32_t part);              /* its strokes so far, modulo 256 */
uint32_t eng_rh_pos(void);                        /* the place being played */
uint32_t eng_rh_cycle(uint32_t r);                /* a tape's places a cycle, a pulse, a counted beat */
uint32_t eng_rh_steps(uint32_t r);
uint32_t eng_degree_pc(int32_t d);                /* the maqam's degree d as a pitch class: 0 the tonic, 7 its octave */

/* The settings a page's knobs turn (ui/pages.c), one small number each. All are 0 after eng_init(): the plain sound
 * the tests measure. The app gives them their first values. */
enum {
    EP_ECHO, EP_ECHO_TIME, EP_ECHO_FB, EP_ROOM, EP_ROOM_SIZE, EP_CHORUS, EP_CLAP_ROOM, EP_BAND_ECHO,   /* 0..15; time 0..5 */
    EP_WARMTH, EP_WOBBLE, EP_TONE, EP_HISS,                                       /* 0..15; the tone -8..8 */
    EP_LV_DRUM, EP_LV_CLAP, EP_LV_BASS, EP_LV_BACK, EP_LV_LAYER, EP_LV_DRONE,     /* levels, 0..15, 12 as recorded */
    EP_LV_LOOP1, EP_LV_LOOP2, EP_LV_SONG,
    EP_FEEL, EP_HUMAN, EP_VARY, EP_FILL_LEN,         /* 0..16, 8 as measured; 0..15; 0..15; 0 short 1 half 2 whole */
    EP_BASS_LINE, EP_BASS_OCT, EP_BASS_TONE, EP_BUSY, EP_BAND,   /* 0 light 1 main 2 full 3 with the band; -1..1; -8..8; 0..3; bit 0 drone, 1 backing */
    EP_BRIGHT, EP_ATTACK_WAS, EP_RELEASE_WAS, EP_ORN, EP_ORN_SPEED,   /* -8..8; two that are EP_SHAPE now; 0 none 1 grace 2 trill 3 tremolo; 0..15 */
    EP_LAYER, EP_LAYER_OCT,                          /* 0 none, else a voice + 1; -1..1 */
    EP_LOOP_LEN, EP_LOOP_Q,                          /* 1 << it cycles, 0..3; 0 as played, 1 onto the pattern's places */
    EP_SONG_FORM, EP_SONG_SEED, EP_SONG_BUSY, EP_SONG_VARY,   /* 0 short 1 middle 2 long 3 endless; 0 a new song each time, else its number; 0..15 */
    EP_LV_KEYS, EP_BASS_SOUND, EP_BASS_HUMAN, EP_BACK_HUMAN,  /* the player's own level; a bass of rhythm.c's BASSES; 0..15 both */
    EP_LV_LOW, EP_BACK_VOICE,                        /* the low drums among the drums; 0 the one you do not play, else a voice + 1 */
    EP_DRONE_SOUND, EP_DRONE_FILTER, EP_DRONE_MOTION, EP_DRONE_NOTES,   /* seq.c's DRONES; 0..15, 15 open; 0..15; 0 tonic 1 fifth 2 octave 3 all */
    EP_FILTER, EP_FILTER_RES, EP_FILTER_ON,          /* -15..-1 the lows alone, 1..15 the highs alone; 0..15; 0 over everything, 1 the band */
    EP_SONG_VISIT,                                   /* the last verse of a song visits another maqam */
    EP_SONG_SINGER, EP_SONG_ANSWER,                  /* 0 the voice you play, 0 the band's choice; else a voice + 1 */
    EP_SHAPES, EP_SHAPES_END = EP_SHAPES + 31,       /* four roles' eight settings each, -8..8: EP_SHAPE(role, SHP_) */
    EP_N                                             /* (a new one goes last: app.c brings older setups along) */
};
enum { ROLE_KEYS, ROLE_MELODY, ROLE_ANSWER, ROLE_BACKING, NROLE };
enum { SHP_ATTACK, SHP_DECAY, SHP_SUSTAIN, SHP_RELEASE, SHP_GLIDE, SHP_BITE, SHP_VIB, SHP_RATE, NSHP };
#define EP_SHAPE(role, i) (EP_SHAPES + NSHP * (role) + (i))
uint32_t eng_song_role(void);                     /* whose turn it is in a song: the melody's, or the answer's (who leads the interlude) */
uint32_t eng_role_patch(uint32_t role);           /* the instrument that plays it now */
int eng_role_plucked(uint32_t role);              /* it is a plucked string: nothing is held */
void eng_shape_curve(uint32_t role, int natural, uint8_t *c);     /* 4: the attack's, decay's width, the height held, the release's; 0..100 */
void eng_shape_motion(uint32_t role, int natural, uint16_t *c);   /* 4: the slide, ms; the vibrato's cents, Hz x 16, delay in ms */
uint32_t eng_shape_now(uint32_t role, uint32_t *at, int32_t *cents, uint32_t *ms);    /* where its last note is (engine/shape.c) */
enum { BASS_SYNTH, BASS_DEEP, BASS_CLEAR, BASS_FRETLESS, BASS_ANALOG, BASS_SLAP, BASS_OUD, NBASS };        /* EP_BASS_SOUND */
#define NDRONE 9u                                /* EP_DRONE_SOUND */
void eng_set_param(uint32_t id, int32_t v);
int32_t eng_get_param(uint32_t id);
void eng_fx(int on);                              /* the FX button: 0 everything dry (the tails ring out), 1 back */

/* The clock shared with other machines (engine/sync.c): 24 to a counted beat. */
enum { SYNC_AUTO, SYNC_SEND, SYNC_FOLLOW, SYNC_OFF };   /* auto: leads until somebody else does */
void eng_sync_mode(uint32_t mode);
int eng_sync_led(void);                           /* 1: a clock from outside leads */
uint32_t eng_rh_tempo_now(void);                  /* the tempo in force: the leader's, when there is one */
void eng_au_sync(uint32_t status, uint32_t value);     /* from the render's own context: 0xF8, FA, FB, FC; F2 with its position */
void eng_band_out(int on);                       /* the band's own notes are told to other machines (eng_au_band_out) */
int eng_au_band_out(uint32_t *msg, uint32_t *tick);     /* the next of them: status | first << 8 | second << 16 */
int eng_au_sync_out(uint32_t *status, uint32_t *tick);   /* what the block just made has to tell, and on which of its control ticks */

/* The two loops and the song. */
void eng_loop_tap(void);                          /* REC: record the next empty loop, end a take, or both on and off */
void eng_loop_erase(void);                        /* the last loop goes */
enum { LOOP_EMPTY, LOOP_WAIT, LOOP_REC, LOOP_PLAY, LOOP_MUTED };
uint32_t eng_loop_state(uint32_t i);
void eng_song(int on, uint32_t number);           /* a song from the top (the drums start with it), or it stops; 1 to 99, unless the
                                                  * page has a number */
uint32_t eng_song_number(void);                   /* the one that plays, or was asked for */
void eng_song_pick(uint32_t number);              /* while one plays: that one, from the next phrase on */
uint32_t eng_seq_notes(void);                      /* bit k: the loops or the song sound the note of key k, octaves folded in */
uint32_t eng_song_part(void);                     /* 0 none, 1 madhhab, 2 lazima, 3 kubleh, 4 qafla, 5 the way in */
int eng_song_on(void);
void eng_guard(uint32_t level);                   /* the load's guard: 0 all of it, 1 fewer band voices, 2 and no room */

/* The audio interrupt's side. */
void eng_render(int32_t *lr, uint32_t n, uint32_t gain_q12);   /* n stereo frames of 24-bit audio; n a multiple of 16 */
void eng_au_note_on(int32_t note, uint32_t vel);               /* from the render's own context: MIDI in */
void eng_au_note_off(int32_t note);
void eng_au_bend(int32_t cents);                               /* a keyboard's own wheel, kept apart from the panel's */
void eng_panic(void);                                          /* silence at once */

/* Read-outs for the screen and the tests. */
uint32_t eng_voices(void);                        /* live notes sounding now */
uint32_t eng_band_voices(void);                   /* and the band's */
int eng_rh_playing(void);
int eng_rh_has(uint32_t i);                       /* 1: that tape has a rhythm; 0: none has been found for it yet */
uint32_t eng_rh_start_tempo(uint32_t i);          /* the tempo that tape starts at */
uint32_t eng_rh_nclap(void);                      /* claps so far, and pulses so far: the screen watches them change */
uint32_t eng_rh_npulse(void);
uint32_t eng_rh_now(void);                        /* the rhythm being played (it lags the choice until the cycle ends) */
uint32_t eng_patch(void);
uint32_t eng_limit_q12(void);                     /* the limiter's gain now, 4096 = not limiting */
int32_t eng_bend_now(void);                       /* the bend the sound has reached, to the nearest cent */
const tuning_t *eng_tuning(void);                 /* the tuning the audio side is using */
uint32_t eng_nmaqam(void);                        /* how many maqamat and voices the data holds, and their names */
uint32_t eng_npatch(void);
const char *eng_maqam_name(uint32_t i);           /* Latin, for a screen reader and the tests */
const char *eng_patch_name(uint32_t i);
