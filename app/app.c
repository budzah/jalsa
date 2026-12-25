/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* JALSA: the panel, the model and the screen. Part of the platform's unity build (base/device/unity.c,
 * base/host/plat_host.c), after the platform: gfx.c, announce.c and lib/touch are in scope. The sound engine is its
 * own unit (engine/engine.c).
 *
 * A button tapped does its playing job; HOME held and the button pressed opens its page (ui/pages.c), where KNOB1 to
 * KNOB4 turn four lines. The keys always play notes unless a modifier button is physically held. Every control that is
 * touched says so on the screen (its sticker). docs/CONTROLS.md is the map. */
#include "engine/engine.h"
#include "ui/draw.c"
#include "ui/letter.c"
#include "ui/scene.c"
#include "ui/screen.c"
#include "ui/pages.c"
#include "ui/shape.c"
#include "ui/boot.c"

#define NRHYTHM JE_NRHYTHM_MAX
#define TEMPO_MIN 40
#define TEMPO_MAX 240
#define MAQAM_COMMIT_MS 400u             /* ALGORITHM's choice takes effect this long after the last click */
#define SEL_HOLD_MS 600u                 /* SEL held this long alone steps the intensity down */
#define SEQ_HOLD_MS 600u                 /* SEQ held this long while the rhythm plays: the ending */
#define ARP_HOLD_MS 600u                 /* ARP held: a song, or its end */
#define ENV_HOLD_MS 700u                 /* ENV held on its first two leaves: that role as it was */
#define REC_HOLD_MS 700u                 /* REC held: the last loop goes */
#define TAP_MS 2000u                     /* GLO tapped again within this: the tempo */
#define BOOT_MS 1500u                    /* the power-on card stays this long, or until the first touch */
#define STICKER_MS 1200u                 /* a touched control's sticker stays this long over the title */
#define FLASH_MS 260u                    /* a button stays lit this long after it goes down: a tap is seen, not only
                                          * felt under the finger */

static struct {
    tuning_t tun;                        /* the tuning in force (the engine has a copy) */
    uint8_t rhythm, voice, pick;         /* pick: the maqam ALGORITHM is on, shown at once, committed after a pause */
    int8_t octave;                       /* of the live voice, -2 .. +2 */
    uint16_t tempos[NRHYTHM];            /* each tape's: as measured, until the player turns it or a setup brings one */
    uint8_t rh_was;                      /* the rhythm that was being played */
    uint16_t tempo_due;                  /* a setup's tempo, waiting for its rhythm to begin; 0: none */
    uint16_t tempo;                      /* counted pulses a minute (shown; the rhythm engine will run on it) */
    uint32_t pick_at;                    /* when ALGORITHM last moved; 0: nothing pending */
    uint32_t keys, btn;                  /* held at the last input */
    uint32_t used;                       /* modifiers that did something with a key or a knob while held */
    uint32_t turn_at;                    /* KNOB1's last click, for its fast step */
    uint8_t heat, claps;                 /* the intensity (0 Light, 1 Main, 2 Full) and KNOB3's step (0..4) */
    uint32_t sel_at, seq_at;             /* when SEL and SEQ went down, for their holds */
    uint32_t tap_at, tap_sum, tap_n;     /* GLO's taps: the last one, and the time between them so far */
    int8_t balance;                      /* KNOB2: -8 only the keys .. +8 only the band */
    uint8_t bass, mute;                  /* the bass plays; RH_ bits of what SEL + key has silenced */
    uint32_t nclap, npulse;              /* the engine's counts as last seen */
    uint32_t clap_until, beat_until;     /* the hands stay together, and the lamp lit, until then */
    uint32_t lit, mid, dim;              /* the key lights as last set */
    uint32_t blit;                       /* the lit buttons as last set (bit B_PLAY: its green light) */
    uint32_t down_at[NB];                /* when each button last went down, for its flash */
    uint32_t flash;                      /* bit b: button b went down a moment ago (a bit of its own: a time needs no
                                          * value that means "never") */
    int16_t key_note[NKEYS];             /* the note each held key started, -1: none (a silent press) */
    uint32_t st_until;                   /* when the sticker comes off; 0: none is up */
    uint32_t boot_until;                 /* when the power-on card gives way; 0: it has */
    uint8_t booted;                      /* the power-on card has had its turn */
    uint8_t fx;                          /* the effects are on (FX) */
    uint8_t sync;                        /* SYNC_: whose clock (kept with the language) */
    uint8_t song_no;                     /* the song last made: its number */
    uint8_t chan, bandout;               /* the melody's MIDI channel, 0 for all; the band's notes go out too (kept likewise) */
    uint8_t leaf_was[16];                /* the leaf each page was left on */
    uint32_t glow_at;                    /* when the lights' line was turned; 0: a while ago */
    uint8_t own, touch, glow, split;     /* the panel's own lines of the pages (AP_*): each tape's own
                                          * tempo, the keys' touch, the lights' glow, a keyboard's left hand sets the tonic */
    uint8_t loop_was[2], part_was, sync_was;   /* the loops', the song's and sync start's state as last shown */
    uint32_t arp_at, rec_at;             /* when ARP and REC went down, for their holds */
    uint8_t guard;                       /* the load's guard (eng_guard), and when it was last needed */
    uint32_t guard_at;
    uint32_t load_at, load_max, xruns;   /* the counter: the second being measured, its busiest block, late blocks */
} m;

static const char *const NOTE_NAME[12] = {"C", "C SHARP", "D", "E FLAT", "E", "F", "F SHARP", "G", "A FLAT", "A", "B FLAT", "B"};

static volatile int32_t split_tonic = -1;    /* a tonic a keyboard's left hand asked for (audio side -> main loop) */
static volatile uint8_t split_on;
static volatile uint8_t chan_in;             /* the only channel that plays the melody; 0: any */
/* Who holds a pitch. The engine has one voice for it, whoever plays it, so it ends when the last one lets go: a key of the
 * panel, or a key outside on the channel it was let in on, whatever the settings have become since. */
static volatile uint32_t in_held[16][4];
static volatile uint8_t in_forget;           /* HOME has silenced everything: nobody holds anything */
static int pitch_held(uint32_t note)
{
    uint32_t i;
    for (i = 0; i < 16u; i++)
        if (in_held[i][note >> 5] >> (note & 31u) & 1u)
            return 1;
    for (i = 0; i < NKEYS; i++)
        if (m.key_note[i] == (int16_t)note)
            return 1;
    return 0;
}

/* the player has a note down, here or on a keyboard outside: not merely a key, which with SAVE, HOME, EDIT, GLO or SEL held, or as a
 * step, starts none */
static int notes_down(void)
{
    uint32_t i;
    for (i = 0; i < NKEYS; i++)
        if (m.key_note[i] >= 0)
            return 1;
    for (i = 0; i < 64u; i++)
        if (in_held[i >> 2][i & 3u] && !in_forget)
            return 1;
    return 0;
}

/* ------------------------------------------------------------------ sound --- */
/* what the rhythm's clock tells other machines: the render says when, the timer sends it then */
#define TELL 128u
static struct { uint32_t due, what; } tell[TELL];      /* a message as it is sent; from the band, its notes */
static uint32_t drum_down[2][16];            /* the band's drums sounding at the other end, and when each is let go */
static uint32_t drum_n, band_told;
static volatile uint32_t tell_w, tell_r, tell_ms, tell_told[3];
static uint32_t notes_out;                   /* note messages sent, for the tests */

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    static uint8_t chan_was;
    const uint32_t begun = tell_ms;
    uint32_t pkt, st_tick;
    int port;
    if (in_forget) {
        uint32_t i;
        for (i = 0; i < 64u; i++)
            in_held[i >> 2][i & 3u] = 0;
        in_forget = 0;
    }
    while (plat_midi_in(&pkt, &port)) {      /* notes in, from USB or the TRS jack, play through JALSA's tuning */
        uint32_t st = (pkt >> 8) & 0xF0u, d1 = (pkt >> 16) & 0x7Fu, d2 = (pkt >> 24) & 0x7Fu;
        if (st == 0xF0u) {                   /* another machine's clock, and what it says to do (engine/sync.c) */
            const uint32_t what = pkt >> 8 & 0xFFu;
            if (what >= 0xF8u || what == 0xF2u)
                eng_au_sync(what, d1 | d2 << 7);
            continue;
        }
        {
            volatile uint32_t *held = &in_held[pkt >> 8 & 15u][d1 >> 5];
            const uint32_t bit = 1u << (d1 & 31u);
            if ((st == 0x80u || (st == 0x90u && !d2)) && (*held & bit)) {      /* a note that was let in: before any of the filters below */
                *held &= ~bit;
                if (!pitch_held(d1))
                    eng_au_note_off((int32_t)d1);
                continue;
            }
        }
        if (chan_was != chan_in)             /* another channel is listened to: the old one's wheel is let go */
            chan_was = chan_in, eng_au_bend(0);
        if (chan_in && (pkt >> 8 & 15u) != chan_in - 1u)      /* somebody else's channel */
            continue;
        if (split_on && (st == 0x90u || st == 0x80u) && d1 < 60u) {     /* the left hand: one finger, the band's tonic */
            if (st == 0x90u && d2)
                split_tonic = (int32_t)(d1 % 12u);
            continue;
        }
        if (st == 0x90u && d2)
            in_held[pkt >> 8 & 15u][d1 >> 5] |= 1u << (d1 & 31u), eng_au_note_on((int32_t)d1, d2);
        else if ((st == 0x80u || st == 0x90u) && !pitch_held(d1))
            eng_au_note_off((int32_t)d1);
        else if (st == 0xE0u)                /* a keyboard's own wheel: its full throw is a whole tone */
            eng_au_bend((((int32_t)(d2 << 7 | d1) - 8192) * JE_BEND) >> 13);
    }
    eng_render(lr, n, master_q12);
    while (eng_au_sync_out(&pkt, &st_tick))  /* the clock out: each at its moment, by the timer */
        if (tell_w - tell_r < TELL) {
            tell[tell_w % TELL].due = begun + 1u + ((st_tick * 372u) >> 10);     /* (a control tick is 0.363 ms) */
            tell[tell_w % TELL].what = 0x0Fu | pkt << 8;
            tell_w++;
        }
    while (eng_au_band_out(&pkt, &st_tick))  /* the band's own notes, if they are wanted (Settings) */
        if (tell_w - tell_r < TELL) {
            tell[tell_w % TELL].due = begun + 1u + ((st_tick * 372u) >> 10);
            tell[tell_w % TELL].what = (pkt >> 4 & 15u) | pkt << 8;
            tell_w++;
        }
}

void app_tick(void)                          /* 1 kHz, in the timer's interrupt */
{
    tell_ms++;
    while (tell_r != tell_w && (int32_t)(tell_ms - tell[tell_r % TELL].due) >= 0) {
        const uint32_t pkt = tell[tell_r % TELL].what, st = pkt >> 8 & 0xFFu;
        plat_midi_send(pkt, st >= 0xF0u ? TO_USB | TO_BLE : TO_USB);
        if (st >= 0xF0u)
            tell_told[st == 0xF8u ? 0 : st == 0xFAu ? 1 : 2]++;
        else
            band_told++;
        if (st == 0x99u && drum_n < 16u)     /* a drum is let go 30 ms after it was struck */
            drum_down[0][drum_n] = pkt >> 16 & 127u, drum_down[1][drum_n++] = tell_ms + 30u;
        tell_r++;
    }
    while (drum_n && (int32_t)(tell_ms - drum_down[1][0]) >= 0) {
        uint32_t i;
        plat_midi_send(0x08u | 0x89u << 8 | drum_down[0][0] << 16, TO_USB);
        for (i = 1; i < drum_n; i++)
            drum_down[0][i - 1u] = drum_down[0][i], drum_down[1][i - 1u] = drum_down[1][i];
        drum_n--;
    }
}

void app_panic(void) { eng_panic(), in_forget = 1; }

/* the first values of the pages' settings: a band in one room, a little echo on the pulse, a warm tape */
static void params_default(void)
{
    static const int8_t FIRST[][2] = {
        {EP_ECHO, 4}, {EP_ECHO_TIME, 3}, {EP_ECHO_FB, 5}, {EP_ROOM, 5}, {EP_ROOM_SIZE, 6}, {EP_CHORUS, 3}, {EP_CLAP_ROOM, 8}, {EP_BAND_ECHO, 0},
        {EP_WARMTH, 4}, {EP_WOBBLE, 2}, {EP_TONE, 0}, {EP_HISS, 0}, {EP_FEEL, 8}, {EP_HUMAN, 12}, {EP_VARY, 5}, {EP_FILL_LEN, 1},
        {EP_BASS_LINE, 3}, {EP_BASS_OCT, 0}, {EP_BASS_TONE, 0}, {EP_BASS_SOUND, 0}, {EP_BASS_HUMAN, 12}, {EP_BACK_HUMAN, 0}, {EP_BACK_VOICE, 0}, {EP_BUSY, 1},
        {EP_DRONE_SOUND, 0}, {EP_DRONE_FILTER, 15}, {EP_DRONE_MOTION, 0}, {EP_DRONE_NOTES, 1}, {EP_FILTER, 0}, {EP_FILTER_RES, 4}, {EP_FILTER_ON, 0}, {EP_BAND, 0}, {EP_BRIGHT, 0}, {EP_ORN, 0},
        {EP_ORN_SPEED, 8}, {EP_LAYER, 0}, {EP_LAYER_OCT, 0}, {EP_LOOP_LEN, 1}, {EP_LOOP_Q, 1}, {EP_SONG_FORM, 2}, {EP_SONG_SEED, 0},
        {EP_SONG_BUSY, 7}, {EP_SONG_VARY, 6}, {EP_SONG_VISIT, 1}, {EP_SONG_SINGER, 0}, {EP_SONG_ANSWER, 0},
    };
    uint32_t i;
    for (i = 0; i < sizeof FIRST / sizeof *FIRST; i++)
        eng_set_param((uint32_t)FIRST[i][0], FIRST[i][1]);
    for (i = EP_LV_DRUM; i <= EP_LV_SONG; i++)
        eng_set_param(i, 12);
    for (i = 0; i < NROLE * NSHP; i++)
        eng_set_param(EP_SHAPES + i, 0);
    eng_set_param(EP_LV_BACK, 8);
    eng_set_param(EP_LV_DRONE, 5);
}

static void setups_boot(void);
static void prefs_boot(void);
static void sq_boot(void);
static int sq_save(void);

void app_init(void)
{
    uint32_t k;
    eng_init();
    params_default();
    m.fx = 1;
    m.own = 1;
    m.touch = 1;
    m.glow = 2;
    sh.role = ROLE_KEYS, sh.fixed = 0;
    sh.turned = sh.played = plat_ms() - SH_HOLD_MS;
    for (k = 0; k < sizeof m.leaf_was; k++)
        m.leaf_was[k] = 0;
    tun_default(&m.tun);                     /* Bayati on D */
    m.pick = m.tun.maqam;
    m.rhythm = 0;
    m.voice = 0;
    m.heat = 1;                              /* Main */
    m.claps = 3;                             /* two rows */
    m.octave = 0;
    for (k = 0; k < NRHYTHM; k++)
        m.tempos[k] = (uint16_t)eng_rh_start_tempo(k);
    m.tempo = m.tempos[0];
    m.bass = 1;
    for (k = 0; k < NKEYS; k++)
        m.key_note[k] = -1;
    eng_set_tuning(&m.tun);
    eng_set_patch(m.voice);
    eng_rh_rhythm(m.rhythm);
    eng_rh_level(m.heat);
    eng_rh_claps(m.claps);
    eng_rh_tempo(m.tempo);
    prefs_boot();
    sq_boot();
    setups_boot();                           /* what SAVE last kept, if anything */
}

/* ---------------------------------------------------------- screen reader --- */
void app_say(const char *a, const char *b)
{
    char t[48];
    uint32_t n = 0;
    if (!ann_on())
        return;
    for (; a && *a && n < 30u; a++)
        t[n++] = *a;
    if (b && *b)
        t[n++] = ' ';
    for (; b && *b && n < 47u; b++)
        t[n++] = *b;
    t[n] = 0;
    ann_say(t, 0, ANN_NOW);
}

static void say_tuning(void)
{
    char t[48];
    uint32_t n = 0;
    const char *s;
    for (s = eng_maqam_name(m.pick); *s && n < 24u; s++)
        t[n++] = *s;
    t[n++] = ' ';
    for (s = NOTE_NAME[m.tun.tonic % 12u]; *s && n < 46u; s++)
        t[n++] = *s;
    t[n] = 0;
    app_say("MAQAM", t);
}

/* --------------------------------------------------------------- stickers --- */
/* A control that has just been touched shows its name and its value over the title for a moment (screen.c). */
static void sticker(uint32_t label, uint32_t kind, int32_t val, uint32_t sign)
{
    scr.st_label = (uint8_t)label;
    scr.st_kind = (uint8_t)kind;
    scr.st_val = (int16_t)val;
    scr.st_sign = (uint8_t)sign;
    m.st_until = (plat_ms() + STICKER_MS) | 1u;
    scr_dirty |= SD_TITLE;
}

static void sticker_off(void)
{
    m.st_until = 0;
    if (scr.st_kind != ST_NONE) {
        scr.st_kind = ST_NONE;
        scr_dirty |= SD_TITLE;
    }
}

static uint32_t note_sign(uint32_t pc)       /* a note's sign as the screen writes it: half-flat when it is lowered */
{
    return m.tun.low >> pc & 1u ? 3u : LW_TONIC_SIGN[pc];
}

/* ------------------------------------------------------------------ input --- */
static uint32_t chan_out(void) { return m.chan ? m.chan - 1u : 0u; }

static void tuning_changed(void)
{
    eng_set_tuning(&m.tun);
    scr_dirty |= SD_SECOND | SD_LEVERS;
}

/* SEL with one of the four lowest white keys silences a part of the band, or brings it back: dum, tak, claps, bass. */
static const uint8_t MUTE_KEY[4] = {0, 2, 4, 6};         /* F G A B */
static const uint8_t MUTE_WORD[4] = {LW_DUM, LW_TAK, LW_CLAPS, LW_BASS};

static void tempo_set(int32_t bpm)
{
    if (eng_sync_led())                      /* another machine leads: the tempo is its own */
        return;
    m.tempo = (uint16_t)clamp(bpm, TEMPO_MIN, TEMPO_MAX);
    m.tempos[(eng_rh_playing() ? eng_rh_now() : m.rhythm) % NRHYTHM] = m.tempo;
    eng_rh_tempo(m.tempo);
}

/* ------------------------------------------------------------------ pages --- */
static int32_t sq_get(uint32_t line);        /* ui/steps.c */
static int32_t p_get(uint32_t id)
{
    switch (id) {
    case AP_ST_A: case AP_ST_B: case AP_ST_C: case AP_ST_D: return sq_get(id - AP_ST_A);
    case AP_DEPTH: return m.tun.depth;
    case AP_TUNE: return m.tun.master;
    case AP_TONIC: return m.tun.tonic;
    case AP_OWN: return m.own;
    case AP_TOUCH: return m.touch;
    case AP_GLOW: return m.glow;
    case AP_SPLIT: return m.split;
    case AP_LANG: return lw_lang;
    case AP_SYNC: return m.sync;
    case AP_CHAN: return m.chan;
    case AP_BANDOUT: return m.bandout;
    case AP_VERSION: return 0;               /* only to be read */
    case AP_SH0: case AP_SH1: case AP_SH2: case AP_SH3: case AP_SH4: case AP_SH5: case AP_SH6: case AP_SH7:
        return eng_get_param(EP_SHAPE(sh.role, id - AP_SH0));
    default: return eng_get_param(id);
    }
}

/* The language: English, until the Settings page says Arabic. It belongs to the instrument, not to a setup, and is kept by
 * itself, a moment after the knob has come to rest. */
#define PREFS_MAGIC 0x4A4C5031u
#define PREFS_MS 700u
static struct { uint32_t magic; uint8_t lang, sync, chan, bandout; } prefs;
static uint32_t prefs_at;                    /* when to write them, if prefs_due */
static uint8_t prefs_due;

static void lang_set(uint32_t lang)
{
    lang = lang ? LANG_AR : LANG_EN;
    if (lang == lw_lang)
        return;
    lw_lang = (uint8_t)lang;
    prefs_at = plat_ms() + PREFS_MS, prefs_due = 1;
    scr_dirty |= SD_ALL;
}

static void sync_set(uint32_t mode)          /* who leads: the cables on the table, not a setup, decide that */
{
    if (mode == m.sync)
        return;
    m.sync = (uint8_t)mode;
    eng_sync_mode(mode);
    prefs_at = plat_ms() + PREFS_MS, prefs_due = 1;
}

static void midi_set(uint32_t chan, uint32_t band)   /* the melody's channel (0: hears them all, speaks on 1), and the band's own notes out */
{
    if (chan != m.chan) {                    /* what sounds on the old one is ended there */
        uint32_t k;
        for (k = 0; k < NKEYS; k++)
            if (m.key_note[k] >= 0)
                plat_midi_send(0x08u | (0x80u | chan_out()) << 8 | (uint32_t)m.key_note[k] << 16, TO_USB);
        m.chan = chan_in = (uint8_t)chan;
    }
    if (band != m.bandout)
        m.bandout = (uint8_t)band, eng_band_out((int)band);
    prefs_at = plat_ms() + PREFS_MS, prefs_due = 1;
}

static void prefs_boot(void)
{
    lw_lang = LANG_EN, prefs_due = 0;
    if (plat_store_load(OBJ_PREFS, &prefs, sizeof prefs) == (int)sizeof prefs && prefs.magic == PREFS_MAGIC) {
        lw_lang = prefs.lang == LANG_AR ? LANG_AR : LANG_EN;
        m.sync = prefs.sync <= SYNC_FOLLOW ? prefs.sync : SYNC_SEND;      /* (an earlier build had an Off) */
        m.chan = chan_in = prefs.chan <= 16u ? prefs.chan : 0;
        m.bandout = prefs.bandout == 1u;
        eng_band_out(m.bandout);
        eng_sync_mode(m.sync);
    }
}

static void prefs_tick(void)
{
    if (!prefs_due || (int32_t)(plat_ms() - prefs_at) < 0)
        return;
    prefs_due = 0;
    prefs.magic = PREFS_MAGIC, prefs.lang = lw_lang, prefs.sync = m.sync;
    prefs.chan = m.chan, prefs.bandout = m.bandout;
    if (plat_store_save(OBJ_PREFS, &prefs, sizeof prefs) != 0) {
        sticker(LW_FAILED, ST_NAME, 0, 0);
        app_say("SETTINGS", "NOT SAVED");
    }
}

static void p_set(uint32_t id, int32_t v)
{
    switch (id) {
    case AP_DEPTH: tun_set_depth(&m.tun, v); tuning_changed(); break;
    case AP_TUNE: tun_set_master(&m.tun, v); tuning_changed(); break;
    case AP_TONIC: tun_set_maqam(&m.tun, m.tun.maqam, (uint32_t)v); tuning_changed(); break;
    case AP_OWN: m.own = (uint8_t)v; break;
    case AP_TOUCH: m.touch = (uint8_t)v; break;
    case AP_GLOW: m.glow = (uint8_t)v; m.glow_at = plat_ms() | 1u; break;      /* (and all of them show it: lights()) */
    case AP_SPLIT: m.split = split_on = (uint8_t)v; break;
    case AP_LANG: lang_set((uint32_t)v); break;
    case AP_SYNC: sync_set((uint32_t)v); break;
    case AP_CHAN: midi_set((uint32_t)v, m.bandout); break;
    case AP_BANDOUT: midi_set(m.chan, (uint32_t)v); break;
    case AP_VERSION: break;
    case AP_SH0: case AP_SH1: case AP_SH2: case AP_SH3: case AP_SH4: case AP_SH5: case AP_SH6: case AP_SH7:
        eng_set_param(EP_SHAPE(sh.role, id - AP_SH0), v);
        sh.turned = plat_ms();
        scr_dirty |= SD_TITLE;
        break;
    case EP_SONG_SEED:                       /* the song's number: while one plays, that one from its next phrase on */
        eng_set_param(id, v);
        if (v && eng_song_on())
            m.song_no = (uint8_t)v, eng_song_pick((uint32_t)v);
        break;
    default: eng_set_param(id, v); break;
    }
}

static void page_set(uint32_t page)          /* 0 closes it */
{
    if (scr.page)
        m.leaf_was[scr.page - 1u] = scr.leaf;
    sh.fixed = 0, sh.turned = plat_ms() - SH_HOLD_MS, sh.at = 0;     /* the envelope's page follows who plays, from the start */
    scr.page = (uint8_t)page;
    scr.leaf = page ? m.leaf_was[page - 1u] : 0u;            /* where it was left */
    scr.line = 255;
    scr_dirty |= SD_WINDOW | SD_TITLE;
    app_say(page ? PAGES[page - 1u].say : "HOME", page ? "PAGE" : "");
}

/* a knob with a page open: 1 when the page took it */
static int page_turn(uint32_t knob, int32_t e)
{
    const knob_t *k;
    int32_t v;
    char t[6];
    if (!scr.page)
        return 0;
    k = &PAGES[scr.page - 1u].k[scr.leaf % LEAVES][knob];
    if (k->id == AP_SH2 && eng_role_plucked(sh.role))
        return 1;                            /* nothing to hold */
    if (k->id == AP_NONE || k->id == AP_VERSION)
        return 1;
    v = p_get(k->id) + ((e > 1 || e < -1) && k->hi - k->lo > 40 ? e * 3 : e);
    v = k->kind == KD_NOTE ? ((v % 12) + 12) % 12 : clamp(v, k->lo, k->hi);
    p_set(k->id, v);
    scr.line = (uint8_t)knob;
    scr_dirty |= SD_WINDOW;
    num_text(t, v, k->kind == KD_SIGNED);
    app_say(k->say, t);
    return 1;
}

/* a knob with FX held: the four effects by hand, whatever is on the screen */
static int fx_turn(uint32_t knob, int32_t e)
{
    static const uint8_t ID[4] = {EP_ECHO, EP_ROOM, EP_CHORUS, EP_FILTER}, WORD[4] = {LW_ECHO, LW_ROOM, LW_CHORUS, LW_FILTER};
    int32_t v;
    if (!(m.btn >> B_FX & 1u))
        return 0;
    v = clamp(eng_get_param(ID[knob]) + e, knob == 3u ? -15 : 0, 15);
    eng_set_param(ID[knob], v);
    m.used |= 1u << B_FX;
    sticker(WORD[knob], knob == 3u ? ST_SIGNED : ST_NUMBER, v, 0);
    if (scr.page)
        scr_dirty |= SD_WINDOW;
    return 1;
}

/* ----------------------------------------------------------------- setups --- */
/* A setup is everything the panel holds: the tape, the voice, the maqam with its flipped notes, the tempo, the pages.
 * One for each key, and one that SAVE by itself keeps for the next power-on. The loops are not in it. */
#define SETUP_MAGIC (0x4A4C0100u + EP_N)
typedef struct {
    uint8_t used, rhythm, voice, heat, claps, bass, mute, fx;
    int8_t octave, balance;
    uint8_t own, touch, glow, split;
    uint16_t tempo, low;
    int8_t depth, master;
    uint8_t maqam, tonic;
    int8_t cents[12];
    int8_t par[EP_N];                        /* last, so that a longer list only adds to it */
} setup_t;
static struct {
    uint32_t magic;
    setup_t boot, key[NKEYS];
} setups;
typedef char setups_fit[sizeof setups <= PLAT_STORE_MAX ? 1 : -1];

static uint32_t setups_used(void)
{
    uint32_t k, b = 0;
    for (k = 0; k < NKEYS; k++)
        b |= (uint32_t)(setups.key[k].used != 0) << k;
    return b;
}

static void setup_take(setup_t *s)
{
    uint32_t i;
    s->used = 1;
    s->rhythm = m.rhythm, s->voice = m.voice, s->heat = m.heat, s->claps = m.claps, s->bass = m.bass, s->mute = m.mute, s->fx = m.fx;
    s->octave = m.octave, s->balance = m.balance;
    s->own = m.own, s->touch = m.touch, s->glow = m.glow, s->split = m.split;
    s->tempo = m.tempo, s->low = m.tun.low;
    s->depth = m.tun.depth, s->master = m.tun.master, s->maqam = m.tun.maqam, s->tonic = m.tun.tonic;
    for (i = 0; i < 12u; i++)
        s->cents[i] = m.tun.cents[i];
    for (i = 0; i < EP_N; i++)
        s->par[i] = (int8_t)eng_get_param(i);
    if (eng_song_on() && !s->par[EP_SONG_SEED])          /* kept while a song plays: that song is kept with it */
        s->par[EP_SONG_SEED] = (int8_t)m.song_no;
}

static void setup_give(const setup_t *s)
{
    uint32_t i;
    m.rhythm = s->rhythm % NRHYTHM, m.voice = (uint8_t)(s->voice % eng_npatch()), m.heat = s->heat % 3u, m.claps = s->claps % 5u;
    m.bass = s->bass != 0, m.mute = s->mute & 15u, m.fx = s->fx != 0;
    m.octave = (int8_t)clamp(s->octave, -2, 2), m.balance = (int8_t)clamp(s->balance, -8, 8);
    m.own = s->own != 0, m.touch = s->touch % 3u, m.glow = s->glow % 3u;
    m.split = split_on = s->split != 0;
    m.tun.low = s->low & 0xFFFu, m.tun.maqam = (uint8_t)(s->maqam % eng_nmaqam()), m.tun.tonic = s->tonic % 12u;
    tun_set_depth(&m.tun, s->depth);
    tun_set_master(&m.tun, s->master);
    for (i = 0; i < 12u; i++)
        m.tun.cents[i] = s->cents[i];
    for (i = 0; i < NROLE * NSHP; i++)
        eng_set_param(EP_SHAPES + i, clamp(s->par[EP_SHAPES + i], -8, 8));
    for (i = 0; i < NPAGE * LEAVES * 4u; i++) {      /* each setting held to its line's range: a bad copy cannot do harm */
        const knob_t *k = &PAGES[(i >> 2) / LEAVES].k[(i >> 2) % LEAVES][i & 3u];
        if (k->id < EP_N && k->label)
            eng_set_param(k->id, clamp(s->par[k->id], k->lo, k->hi));
    }
    eng_set_param(EP_BAND, s->par[EP_BAND] & 3);
    eng_set_param(EP_ORN, s->par[EP_ORN] & 3);
    m.pick = m.tun.maqam;
    m.pick_at = 0;
    m.tempo = (uint16_t)clamp(s->tempo, TEMPO_MIN, TEMPO_MAX);
    m.tempos[m.rhythm] = m.tempo;
    if (!eng_rh_playing() || eng_rh_now() == m.rhythm)
        eng_rh_tempo(m.tempo), m.tempo_due = 0;
    else
        m.tempo_due = m.tempo;                     /* with the tape, at the end of the cycle (app_frame) */
    eng_set_tuning(&m.tun);
    eng_set_patch(m.voice);
    eng_rh_rhythm(m.rhythm);
    eng_rh_level(m.heat);
    eng_rh_claps(m.claps);
    eng_rh_bass(m.bass);
    eng_rh_mute(m.mute);
    eng_rh_balance(m.balance);
    eng_fx(m.fx);
    scr_dirty = SD_ALL;
}

/* Setups kept by an earlier build have fewer settings: they are brought along, in place, last one first. Its number of
 * settings is in the magic. What it did not know starts as it does for everybody. */
static int setups_older(int got)
{
    const uint32_t n = setups.magic - (SETUP_MAGIC - EP_N), was = (uint32_t)(((char *)setups.boot.par - (char *)&setups.boot) + n + 1u) & ~1u;
    uint32_t k, i;
    if (n < EP_LV_KEYS || n >= EP_N || got != (int)(((char *)&setups.boot - (char *)&setups) + (((NKEYS + 1u) * was + 3u) & ~3u)))
        return 0;
    for (k = NKEYS + 1u; k--;) {
        uint8_t *to = (uint8_t *)(&setups.boot + k);
        const uint8_t *from = (const uint8_t *)&setups.boot + k * was;
        setup_t s;
        for (i = 0; i < sizeof s; i++)
            ((uint8_t *)&s)[i] = i < was ? from[i] : 0;
        for (i = n; i < EP_N; i++)
            s.par[i] = (int8_t)eng_get_param(i);
        if (n == EP_LV_KEYS && s.par[EP_BASS_LINE] == 1)       /* what was the middle line is "with the band" now */
            s.par[EP_BASS_LINE] = 3;
        if (n < EP_DRONE_SOUND && s.par[EP_HUMAN] == 3 && s.par[EP_VARY] == 2)       /* never touched: as it starts for everybody now */
            s.par[EP_HUMAN] = eng_get_param(EP_HUMAN), s.par[EP_VARY] = eng_get_param(EP_VARY);
        if (s.par[EP_VARY] == 10)                              /* (what 10 was is 5 now; every older build started at one or the other) */
            s.par[EP_VARY] = (int8_t)eng_get_param(EP_VARY);
        if (n <= EP_SONG_SINGER && s.par[EP_SONG_FORM] == 1)   /* never touched: songs start long now */
            s.par[EP_SONG_FORM] = (int8_t)eng_get_param(EP_SONG_FORM);
        if (n <= EP_SHAPES)                                    /* the keys' attack and release were on the Sound page alone */
            s.par[EP_SHAPE(ROLE_KEYS, SHP_ATTACK)] = (int8_t)((s.par[EP_ATTACK_WAS] + 1) >> 1), s.par[EP_SHAPE(ROLE_KEYS, SHP_RELEASE)] = s.par[EP_RELEASE_WAS];
        if (n == EP_LV_LOW && s.par[EP_BASS_HUMAN] == 4)
            s.par[EP_BASS_HUMAN] = (int8_t)eng_get_param(EP_BASS_HUMAN);
        if (n == EP_LV_LOW) {                                  /* the first five basses: warm, clear (the first one), slap, synth, oud */
            static const uint8_t NOW[5] = {BASS_DEEP, BASS_CLEAR, BASS_SLAP, BASS_SYNTH, BASS_OUD};
            if (s.par[EP_BASS_SOUND] == 1 && !s.par[EP_BASS_TONE])
                s.par[EP_BASS_SOUND] = 3;                      /* never touched */
            s.par[EP_BASS_SOUND] = (int8_t)NOW[(uint32_t)s.par[EP_BASS_SOUND] < 5u ? s.par[EP_BASS_SOUND] : 0];
        }
        for (i = 0; i < sizeof s; i++)
            to[i] = ((const uint8_t *)&s)[i];
    }
    setups.magic = SETUP_MAGIC;
    return 1;
}

static void setups_boot(void)
{
    uint32_t i;
    const int got = plat_store_load(OBJ_SETTINGS, &setups, sizeof setups);
    if ((got != (int)sizeof setups || setups.magic != SETUP_MAGIC) && !setups_older(got)) {
        for (i = 0; i < sizeof setups; i++)
            ((uint8_t *)&setups)[i] = 0;
        setups.magic = SETUP_MAGIC;
    }
    if (setups.boot.used)
        setup_give(&setups.boot);
}

static void setup_keep(uint32_t k)           /* k: a key, or NKEYS for the power-on one */
{
    char t[4];
    setup_take(k < NKEYS ? &setups.key[k] : &setups.boot);
    if (plat_store_save(OBJ_SETTINGS, &setups, sizeof setups) != 0 || sq_save() != 0) {      /* (the patterns with it) */
        sticker(LW_FAILED, ST_NAME, 0, 0);
        app_say("SAVE", "FAILED");
        return;
    }
    if (k < NKEYS)
        sticker(LW_SAVE, ST_NUMBER, (int32_t)k + 1, 0);
    else
        sticker(LW_SAVE, ST_NAME, 0, 0);
    digits(t, k + 1u, 2u);
    app_say("SAVED", k < NKEYS ? t : "");
    if (scr.page)
        scr_dirty |= SD_WINDOW;
}

#include "ui/steps.c"

static void key_down(uint32_t k, uint32_t vel)
{
    uint32_t pc = (uint32_t)(JE_KEY0 + (int32_t)k) % 12u;
    m.key_note[k] = -1;
    if (m.btn >> B_SAVE & 1u) {              /* SAVE with a key: keep everything on it */
        m.used |= 1u << B_SAVE;
        setup_keep(k);
        return;
    }
    if (m.btn >> B_HOME & 1u) {              /* HOME with a key: call it back */
        m.used |= 1u << B_HOME;
        if (setups.key[k].used) {
            setup_give(&setups.key[k]);
            sticker(LW_RECALL, ST_NUMBER, (int32_t)k + 1, 0);
        } else {
            sticker(LW_RECALL, ST_WORD, LW_EMPTY, 0);
        }
        return;
    }
    vel = m.touch == 0u ? 100u : m.touch == 2u ? (vel + 127u) >> 1 : vel;
    if (m.btn >> B_EDIT & 1u) {              /* EDIT with a key: that note's quarter tone, silently */
        tun_flip(&m.tun, pc);
        m.used |= 1u << B_EDIT;
        tuning_changed();
        sticker(LW_QUARTER, ST_NOTE, (int32_t)pc, note_sign(pc));
        app_say(NOTE_NAME[pc], m.tun.low >> pc & 1u ? "QUARTER TONE" : "PLAIN");
    } else if (m.btn >> B_GLO & 1u) {        /* GLO with a key: the tonic, silently */
        tun_set_maqam(&m.tun, m.tun.maqam, pc);
        m.used |= 1u << B_GLO;
        tuning_changed();
        sticker(LW_TONIC, ST_NOTE, (int32_t)pc, note_sign(pc));
        say_tuning();
    } else if (m.btn >> B_SEL & 1u) {        /* SEL with a key: a part of the band out or in, silently */
        uint32_t i;
        m.used |= 1u << B_SEL;
        for (i = 0; i < 4u; i++)
            if (MUTE_KEY[i] == k) {
                m.mute ^= (uint8_t)(1u << i);
                eng_rh_mute(m.mute);
                sticker(MUTE_WORD[i], ST_WORD, m.mute >> i & 1u ? LW_OFF : LW_ON, 0);
                app_say(m.mute >> i & 1u ? "MUTE" : "PLAY", i == 0u ? "DUM" : i == 1u ? "TAK" : i == 2u ? "CLAPS" : "BASS");
            }
    } else if (m.btn >> B_SEQ & 1u) {        /* SEQ with a black key: that drum rolls, in time, while both are held */
        m.used |= 1u << B_SEQ;
        sq_roll(k, vel);
    } else if (sq.on) {
        sq_key_down(k, vel);
    } else {
        int32_t note = JE_KEY0 + (int32_t)k + 12 * m.octave;
        m.key_note[k] = (int16_t)note;
        eng_note_on(note, vel);
        plat_midi_send(0x09u | (0x90u | chan_out()) << 8 | (uint32_t)note << 16 | vel << 24, TO_USB), notes_out++;
    }
}

static void key_up(uint32_t k)
{
    int32_t note = m.key_note[k];
    if (note < 0) {
        if (sq.on)
            sq_key_up(k);
        return;
    }
    m.key_note[k] = -1;
    if (note > 127 || !pitch_held((uint32_t)note))
        eng_note_off(note);
    plat_midi_send(0x08u | (0x80u | chan_out()) << 8 | (uint32_t)note << 16, TO_USB), notes_out++;
}

static void octave_set(int32_t o)
{
    char t[4];
    o = clamp(o, -2, 2);
    sticker(LW_OCTAVE, ST_SIGNED, o, 0);     /* also at the end of its range: the press was seen */
    if (o == m.octave)
        return;
    m.octave = (int8_t)o;                    /* held keys keep the notes they started: nothing hangs */
    t[0] = o < 0 ? '-' : '+';
    t[1] = (char)('0' + (o < 0 ? -o : o));
    t[2] = 0;
    scr_dirty |= SD_LABEL;                   /* the badge keeps saying so */
    app_say("OCTAVE", t);
}

static const char *const HEAT_NAME[3] = {"LIGHT", "MAIN", "FULL"};

static void heat_set(int32_t h)              /* the intensity: the picture at once, the rhythm at the end of its cycle */
{
    h = clamp(h, 0, 2);
    sticker(ST_NOLABEL, ST_WORD, LW_LIGHT + h, 0);   /* also at the end of its range */
    if ((uint8_t)h == m.heat)
        return;
    m.heat = (uint8_t)h;
    eng_rh_level(m.heat);
    scr_dirty |= SD_WINDOW;
    app_say("INTENSITY", HEAT_NAME[h]);
}

static void fill_tap(void);
static void button_down(uint32_t b)
{
    m.used &= ~(1u << b);
    m.down_at[b] = plat_ms();
    m.flash |= 1u << b;
    if ((m.btn >> B_HOME & 1u) && b != B_HOME && b != B_OCTDN && b != B_OCTUP) {      /* HOME with a button: its page */
        uint32_t i;
        m.used |= 1u << B_HOME | 1u << b;
        for (i = 0; i < NPAGE; i++)
            if (PAGES[i].button == b)
                page_set(scr.page == i + 1u ? 0u : i + 1u);
        return;
    }
    if (b == B_REC && sq.on) {               /* with the steps open: what is struck is kept, or only heard */
        m.used |= 1u << B_REC;
        sq.live = !sq.live;
        scr_dirty |= SD_WINDOW;
        sticker(LW_RECORD, ST_WORD, sq.live ? LW_ON : LW_OFF, 0);
        app_say("RECORD", sq.live ? "ON" : "OFF");
    }
    if (b == B_ARP)
        m.arp_at = plat_ms();
    if (b == B_REC)
        m.rec_at = plat_ms();
    if (b == B_SEL)
        m.sel_at = plat_ms();
    if (b == B_SEQ)
        m.seq_at = plat_ms();
    if (b == B_PLAY) {                       /* PLAY acts when it goes down: the first stroke is under the finger */
        int on = !eng_rh_playing();
        if (!eng_rh_has(m.rhythm) && on) {
            sticker(LW_PERCUSSION, ST_WORD, LW_SOON, 0);   /* no notation found for this tape yet */
        } else if (on && (m.btn >> B_EDIT & 1u)) {
            m.used |= 1u << B_EDIT;
            fill_tap();
        } else {
            eng_rh_play(on);
            sticker(LW_PERCUSSION, ST_WORD, on ? LW_PLAY : LW_STOP, 0);
            app_say("RHYTHM", on ? "PLAY" : "STOP");
        }
    }
    if (b == B_GLO) {                        /* GLO's taps are timed as it goes down, and count if no key came with them */
        uint32_t now = plat_ms(), gap = now - m.tap_at;
        if (!m.tap_at || gap > TAP_MS)
            m.tap_n = m.tap_sum = 0;
        else if (m.tap_n < 4u)
            m.tap_n++, m.tap_sum += gap;
        else
            m.tap_sum += gap - ((m.tap_sum + 2u) >> 2);
        m.tap_at = now ? now : 1u;
    }
    if (b == B_OCTDN || b == B_OCTUP) {
        if ((m.btn >> B_OCTDN & 1u) && (m.btn >> B_OCTUP & 1u))
            octave_set(0);                   /* both together: reset */
        else
            octave_set(m.octave + (b == B_OCTUP ? 1 : -1));
    }
}

/* EDIT tapped while the rhythm plays: a fill. With PLAY, stopped: the intro, then the band */
static void fill_tap(void)
{
    if (eng_rh_playing()) {
        eng_rh_fill();
        sticker(LW_FILL, ST_NAME, 0, 0);
    } else {
        eng_rh_intro();
        sticker(LW_INTRO, ST_NAME, 0, 0);
        app_say("RHYTHM", "INTRO");
    }
}

static void env_tap(void)                    /* ENV: nothing, the drone, the accompaniment, both */
{
    static const uint8_t WORD[4] = {LW_OFF, LW_DRONE, LW_BACKING, LW_BOTH};
    static const char *const SAY[4] = {"OFF", "DRONE", "BACKING", "BOTH"};
    const int32_t v = (eng_get_param(EP_BAND) + 1) & 3;
    eng_set_param(EP_BAND, v);
    sticker(LW_BAND, ST_WORD, WORD[v], 0);
    app_say("BAND", SAY[v]);
}

static void lfo_tap(void)                    /* LFO: plain notes, a grace note, a trill, the risha's tremolo */
{
    static const uint8_t WORD[4] = {LW_OFF, LW_GRACE, LW_TRILL, LW_TREMOLO};
    static const char *const SAY[4] = {"OFF", "GRACE", "TRILL", "TREMOLO"};
    const int32_t v = (eng_get_param(EP_ORN) + 1) & 3;
    eng_set_param(EP_ORN, v);
    sticker(LW_ORNAMENT, ST_WORD, WORD[v], 0);
    app_say("ORNAMENT", SAY[v]);
}

static void button_up(uint32_t b)            /* a modifier acts on release, unless it was used while down */
{
    uint32_t k;
    if (m.used >> b & 1u) {
        if (b == B_GLO)
            m.tap_at = 0;                    /* GLO set a tonic: that press was no tap */
        return;
    }
    if (b == B_SEQ) {                        /* SEQ: the steps, open and closed; held, the ending (input()) */
        page_set(0);
        sq_on(!sq.on);
    }
    if (b == B_EDIT && eng_rh_playing()) {   /* EDIT tapped while the band plays: a fill */
        fill_tap();
        return;
    }
    if (b == B_FX) {                         /* FX: everything dry, or the effects back */
        m.fx = !m.fx;
        eng_fx(m.fx);
        sticker(LW_EFFECTS, ST_WORD, m.fx ? LW_ON : LW_OFF, 0);
        app_say("EFFECTS", m.fx ? "ON" : "OFF");
    }
    if (b == B_ENV && page_shapes(scr.page, scr.leaf)) {      /* the envelope of the next: the keys, the melody, the answer, the backing */
        sh.role = (uint8_t)((sh.role + 1u) % NROLE), sh.fixed = 1;
        scr.line = 255;
        scr_dirty |= SD_WINDOW | SD_TITLE;
        app_say("ENVELOPE", ROLE_SAY[sh.role]);
    } else if (b == B_ENV)
        env_tap();
    if (b == B_LFO)
        lfo_tap();
    if (b == B_REC)                          /* REC: what the loops then do is said when they do it (app_frame) */
        eng_loop_tap();
    if (b == B_SAVE)
        setup_keep(NKEYS);
    if (b == B_ARP) {                        /* ARP: the bass with the rhythm, or the rhythm alone */
        m.bass = !m.bass;
        eng_rh_bass(m.bass);
        sticker(LW_BASS, ST_WORD, m.bass ? LW_ON : LW_OFF, 0);
        app_say("BASS", m.bass ? "PLAY" : "STOP");
    }
    if (b == B_GLO && m.tap_n) {             /* GLO tapped in time: the tempo, from the last taps' mean */
        tempo_set((int32_t)((60000u * m.tap_n + m.tap_sum / 2u) / (m.tap_sum ? m.tap_sum : 1u)));
        sticker(LW_TEMPO, ST_NUMBER, m.tempo, 0);
        return;
    }
    if (b == B_SEL)                          /* SEL: the intensity one step up; held alone, one step down (input()) */
        heat_set((int32_t)m.heat + 1);
    if (b == B_EDIT || b == B_GLO)           /* these two work with a key or a knob: they say what they are for */
        sticker(b == B_EDIT ? LW_QUARTER : LW_TONIC, ST_NAME, 0, 0);
    if (b == B_HOME && scr.page) {           /* HOME closes a page first */
        page_set(0);
        return;
    }
    if (b == B_HOME && sq.on) {              /* ... and the steps */
        sq_on(0);
        return;
    }
    if (b == B_HOME) {                       /* HOME: cancel anything pending and silence stuck notes */
        eng_all_off();
        in_forget = 1;
        eng_rh_sync(0);
        eng_bend_home();                     /* a bend a keyboard's wheel left behind */
        sticker_off();
        for (k = 0; k < NKEYS; k++)
            m.key_note[k] = -1;
        if (m.pick_at) {
            m.pick_at = 0;
            m.pick = m.tun.maqam;
            scr_dirty |= SD_SECOND;
        }
    }
}

static uint32_t song_any(uint32_t now) { return 1u + ((now ^ now >> 5 ^ (uint32_t)m.nclap * 77u) & 0xFFFFu) % 99u; }

/* a song and its number, shown: the one the page holds, or this one */
static void song_new(uint32_t number)
{
    char t[4];
    if (eng_get_param(EP_SONG_SEED))
        number = (uint32_t)eng_get_param(EP_SONG_SEED);
    eng_song(1, number);
    m.song_no = (uint8_t)number;
    sticker(LW_SONG, ST_NUMBER, (int32_t)number, 0);
    digits(t, number, number > 9u ? 2u : 1u);
    app_say("SONG", t);
}

static void encoders(uint32_t now)
{
    int32_t e;
    if ((e = plat_enc(EN_PRESET)) != 0) {    /* PRESETS: the live voice */
        if (m.btn >> B_LFO & 1u) {           /* with LFO: a second voice under it, or none */
            const int32_t v = clamp(eng_get_param(EP_LAYER) + e, 0, (int32_t)eng_npatch());
            m.used |= 1u << B_LFO;
            eng_set_param(EP_LAYER, v);
            sticker(LW_LAYER, ST_WORD, v ? (int32_t)LW_FIRST_VOICE + v - 1 : (int32_t)LW_OFF, 0);
            app_say("LAYER", v ? eng_patch_name((uint32_t)v - 1u) : "OFF");
            goto presets_done;
        }
        m.voice = (uint8_t)(((int32_t)m.voice + e % (int32_t)eng_npatch() + (int32_t)eng_npatch()) % (int32_t)eng_npatch());
        eng_set_patch(m.voice);
        scr_dirty |= SD_SECOND;
        sticker(LW_VOICE, ST_WORD, (int32_t)(LW_FIRST_VOICE + m.voice), 0);
        app_say("VOICE", eng_patch_name(m.voice));
    }
presets_done:
    if ((e = plat_enc(EN_ALGO)) != 0) {      /* ALGORITHM: the maqam, committed after a pause */
        int32_t n = (int32_t)eng_nmaqam();
        m.pick = (uint8_t)(((int32_t)m.pick + e % n + n) % n);
        m.pick_at = now ? now : 1u;
        scr_dirty |= SD_SECOND;
        sticker(LW_MAQAM, ST_WORD, (int32_t)(LW_FIRST_MAQAM + m.pick), 0);
    }
    e = plat_enc(EN_SELECT);
    if (e && (m.btn >> B_ARP & 1u)) {        /* ARP with SELECT: another song, the next number or the one before */
        /* counted from the one that plays; stopped, from the page's number or the song made last */
        const int32_t from = !eng_song_on() && eng_get_param(EP_SONG_SEED) ? eng_get_param(EP_SONG_SEED) : (int32_t)m.song_no;
        const int32_t n = from ? ((from - 1 + e) % 99 + 99) % 99 + 1 : (int32_t)song_any(now);
        m.used |= 1u << B_ARP;
        if (eng_get_param(EP_SONG_SEED))
            eng_set_param(EP_SONG_SEED, n);
        if (!eng_song_on()) {
            song_new((uint32_t)n);
        } else {                             /* from its next phrase on */
            m.song_no = (uint8_t)n;
            eng_song_pick((uint32_t)n);
            sticker(LW_SONG, ST_NUMBER, n, 0);
        }
        e = 0;
    }
    if (e && scr.page && PAGES[scr.page - 1u].leaves > 1u) {   /* a page with leaves: SELECT turns them */
        const int32_t many = PAGES[scr.page - 1u].leaves;
        scr.leaf = (uint8_t)(((int32_t)scr.leaf + e % many + many) % many);
        scr.line = 255;
        scr_dirty |= SD_WINDOW | SD_TITLE;
    } else if (e) {    /* SELECT: the rhythm (its tape) */
        m.rhythm = (uint8_t)(((int32_t)m.rhythm + e % (int32_t)NRHYTHM + (int32_t)NRHYTHM) % (int32_t)NRHYTHM);
        sticker_off();                       /* the title is the rhythm's name: nothing over it */
        eng_rh_rhythm(m.rhythm);             /* while it plays, from the next cycle */
        /* a rhythm that is changed to starts at its own tempo, as measured, not where it was left; while one plays, the next
         * brings it along (app_frame). The Settings page can hold one tempo for all */
        m.tempos[m.rhythm] = eng_rh_playing() && eng_rh_now() == m.rhythm ? m.tempo : (uint16_t)eng_rh_start_tempo(m.rhythm);
        if (m.own && !eng_rh_playing())
            tempo_set(m.tempos[m.rhythm]);
        scr_dirty |= SD_ALL;
    }
    if ((e = plat_enc(EN_K1)) != 0 && !sq_turn(0, e) && !fx_turn(0, e) && ((m.btn >> B_EDIT & 1u) || !page_turn(0, e))) {
        if (m.btn >> B_EDIT & 1u) {          /* with EDIT: master tune */
            tun_set_master(&m.tun, m.tun.master + e);
            m.used |= 1u << B_EDIT;
            tuning_changed();
            sticker(LW_TUNE, ST_SIGNED, m.tun.master, 0);
        } else {                             /* tempo: 1 a click turned slowly, 5 when spun */
            int32_t step = (e > 1 || e < -1 || now - m.turn_at < 60u) ? 5 : 1;
            tempo_set((int32_t)m.tempo + e * step);
            m.turn_at = now;
            if (eng_sync_led())
                sticker(LW_SYNC, ST_WORD, LW_EXTERNAL, 0);
            else
                sticker(LW_TEMPO, ST_NUMBER, m.tempo, 0);
        }
    }
    if ((e = plat_enc(EN_K2)) != 0 && !sq_turn(1, e) && !fx_turn(1, e) && ((m.btn >> B_EDIT & 1u) || !page_turn(1, e))) {
        if (m.btn >> B_EDIT & 1u) {          /* with EDIT: quarter-tone depth, clockwise deeper */
            tun_set_depth(&m.tun, m.tun.depth - e);
            m.used |= 1u << B_EDIT;
            tuning_changed();
            sticker(LW_QUARTER, ST_SIGNED, m.tun.depth, 0);
        } else {                             /* the balance: clockwise the band comes forward, the other way the keys */
            m.balance = (int8_t)clamp((int32_t)m.balance + e, -8, 8);
            eng_rh_balance(m.balance);
            sticker(LW_BALANCE, ST_SIGNED, m.balance, 0);
        }
    }
    if ((e = plat_enc(EN_K3)) != 0 && !sq_turn(2, e) && !fx_turn(2, e) && !page_turn(2, e)) {        /* KNOB3: the clappers, five steps, seen and heard */
        int32_t c = clamp((int32_t)m.claps + e, 0, 4);
        if ((uint8_t)c != m.claps) {
            char t[2] = {(char)('0' + c), 0};
            m.claps = (uint8_t)c;
            eng_rh_claps(m.claps);
            scr_dirty |= SD_WINDOW;
            app_say("CLAPS", t);
        }
        sticker(LW_CLAPS, ST_NUMBER, c, 0);
    }
    if ((e = plat_enc(EN_K4)) != 0 && !sq_turn(3, e) && !fx_turn(3, e) && !page_turn(3, e)) {
        const int32_t v = clamp(eng_get_param(EP_ECHO) + e, 0, 15);          /* KNOB4: the echo */
        eng_set_param(EP_ECHO, v);
        if (!m.fx)                           /* (turning it is asking for it) */
            m.fx = 1, eng_fx(1);
        sticker(LW_ECHO, ST_NUMBER, v, 0);
    }
}

/* The buttons: all of them glow, so the panel is never dark; one that is pressed lights, and stays lit for a moment
 * after a tap; one whose work is on stays lit until it is off. PLAY's light is green while the rhythm runs. */
static uint32_t buttons_on(void)
{
    uint32_t on = 0;
    if (eng_rh_playing())
        on |= 1u << B_PLAY;
    if (m.bass)
        on |= 1u << B_ARP;
    if (m.fx)
        on |= 1u << B_FX;
    if (eng_get_param(EP_BAND))
        on |= 1u << B_ENV;
    if (eng_get_param(EP_ORN))
        on |= 1u << B_LFO;
    if (eng_rh_playing() && scr.beat)
        on |= 1u << B_SEQ;                   /* SEQ beats with the rhythm; with the steps open it stays lit */
    if (sq.on)
        on |= 1u << B_SEQ;
    if (scr.page)
        on |= 1u << B_HOME | 1u << PAGES[scr.page - 1u].button;
    {
        const uint32_t a = eng_loop_state(0), b = eng_loop_state(1), blink = plat_ms() >> 7 & 1u;
        if (sq.on)
            on |= (uint32_t)sq.live << B_REC;
        else if (a == LOOP_WAIT || b == LOOP_WAIT)
            on |= blink << B_REC;            /* waiting: it blinks; recording or playing: it is lit */
        else if (a == LOOP_REC || b == LOOP_REC || a == LOOP_PLAY || b == LOOP_PLAY)
            on |= 1u << B_REC;
        if (eng_rh_synced())
            on |= blink << B_PLAY;           /* sync start: PLAY blinks until the first note */
        if (eng_song_on())
            on = (on & ~(1u << B_ARP)) | (uint32_t)scr.beat << B_ARP;        /* a song: ARP beats with it */
    }
    return on;
}

static void lights(void)
{
    const uint32_t all = (1u << NB) - 1u, play = 1u << B_PLAY, now = plat_ms();
    const uint32_t plain = !(m.btn & (1u << B_EDIT | 1u << B_SEL | 1u << B_SAVE | 1u << B_HOME));
    uint32_t k, lit = 0, dim = 0, mid = 0, b = m.btn | buttons_on(), glow;
    sq_poll(m.keys, now);
    if (sq.on && plain && !(m.btn >> B_GLO & 1u))
        lit = sq.lit, mid = sq.mid, dim = sq.dim;            /* the steps, and the hands (ui/steps.c) */
    else for (k = 0; k < NKEYS; k++) {
        uint32_t pc = (uint32_t)(JE_KEY0 + (int32_t)k) % 12u, low = m.tun.low >> pc & 1u;
        if (m.btn >> B_EDIT & 1u) {          /* while EDIT is held: lit where a note is lowered */
            if (low)
                lit |= 1u << k;
        } else if (m.btn >> B_SEL & 1u) {    /* while SEL is held: the parts of the band that play */
            uint32_t i;
            for (i = 0; i < 4u; i++)
                if (MUTE_KEY[i] == k && !(m.mute >> i & 1u))
                    lit |= 1u << k;
        } else if (m.btn & (1u << B_SAVE | 1u << B_HOME)) {   /* while SAVE or HOME is held: the keys with a setup */
            if (setups.key[k].used)
                lit |= 1u << k;
        } else if (pc == m.tun.tonic || (m.keys >> k & 1u)) {
            lit |= 1u << k;                  /* the tonic, or a key being played */
        } else if (low) {
            dim |= 1u << k;                  /* a note lowered by a quarter tone */
        }
    }
    if (!sq.on && plain)
        mid = eng_seq_notes() & ~lit, dim &= ~mid;           /* what the loops and the song play, on the keys they play it on */
    if (!sq.on && plain && m.glow == 2u)
        lit ^= sq_runner(now), mid &= ~lit, dim &= ~lit;     /* the running light; over a key that is lit it blinks */
    if (m.glow_at && (int32_t)(now - m.glow_at) < 1500)                /* the lights' own line was turned: every key shows what it chose */
        lit = m.glow == 2u ? (1u << NKEYS) - 1u : 0u, mid = m.glow == 1u ? (1u << NKEYS) - 1u : 0u, dim = 0;
    else
        m.glow_at = 0;
    m.lit = lit;
    m.mid = mid;
    m.dim = dim;
    for (k = 0; k < NB; k++)
        if (m.flash >> k & 1u) {
            if (now - m.down_at[k] < FLASH_MS)
                b |= 1u << k;
            else
                m.flash &= ~(1u << k);
        }
    m.blit = b;
    glow = all & ~b;
    if (b & play)
        b = (b & ~play) | LED_PLAY_GREEN;
    if (glow & play)
        glow = (glow & ~play) | LED_PLAY_GREEN;
    plat_lights(b, lit, m.glow ? glow : 0u, dim, m.glow == 1u ? 1 : 2);
    plat_lights_mid(0, mid);
}

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k, now = plat_ms();
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NB; k++) {               /* buttons first: a modifier pressed in this pass counts for its keys */
        uint32_t bit = 1u << k;
        if ((btn & bit) && !(m.btn & bit)) {
            m.btn |= bit;
            button_down(k);
        }
    }
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(m.keys & bit))
            key_down(k, clamp((int32_t)touch_vel(k), 1, 127));
        else if (!(keys & bit) && (m.keys & bit))
            key_up(k);
    }
    encoders(now);
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if (!(btn & bit) && (m.btn & bit)) {
            m.btn &= ~bit;
            button_up(k);
        }
    }
    m.keys = keys;
    m.btn = btn;
    if ((btn >> B_ENV & 1u) && !(m.used >> B_ENV & 1u) && page_shapes(scr.page, scr.leaf) && now - m.down_at[B_ENV] >= ENV_HOLD_MS) {
        uint32_t i;                          /* ENV held: this role as its instrument is, the others as they are */
        m.used |= 1u << B_ENV;
        for (i = 0; i < NSHP; i++)
            eng_set_param(EP_SHAPE(sh.role, i), 0);
        scr.line = 255;
        scr_dirty |= SD_WINDOW | SD_TITLE;
        app_say(ROLE_SAY[sh.role], "RESET");
    }
    if ((btn >> B_SEL & 1u) && !(m.used >> B_SEL & 1u) && now - m.sel_at >= SEL_HOLD_MS) {
        m.used |= 1u << B_SEL;               /* held alone: one step down, and the release does nothing */
        heat_set((int32_t)m.heat - 1);
    }
    if ((btn >> B_SEQ & 1u) && !(m.used >> B_SEQ & 1u) && now - m.seq_at >= SEQ_HOLD_MS && eng_rh_playing()) {
        m.used |= 1u << B_SEQ;
        eng_rh_end();
        sticker(LW_ENDING, ST_NAME, 0, 0);
        app_say("RHYTHM", "ENDING");
    } else if ((btn >> B_SEQ & 1u) && !(m.used >> B_SEQ & 1u) && now - m.seq_at >= SEQ_HOLD_MS) {
        m.used |= 1u << B_SEQ;               /* held while nothing plays: the first note starts the band */
        eng_rh_sync(!eng_rh_synced());
        sticker(LW_PERCUSSION, ST_WORD, eng_rh_synced() ? LW_WAITING : LW_STOP, 0);
        app_say("SYNC START", eng_rh_synced() ? "ON" : "OFF");
    }
    if ((btn >> B_ARP & 1u) && !(m.used >> B_ARP & 1u) && now - m.arp_at >= ARP_HOLD_MS) {
        m.used |= 1u << B_ARP;               /* ARP held: a song from the top, or its end */
        if (eng_song_on())
            eng_song(0, 0), sticker(LW_SONG, ST_WORD, LW_STOP, 0);
        else
            song_new(song_any(now));
    }
    if ((btn >> B_REC & 1u) && !(m.used >> B_REC & 1u) && now - m.rec_at >= REC_HOLD_MS) {
        m.used |= 1u << B_REC;
        eng_loop_erase();
        sticker(LW_LOOP, ST_WORD, LW_ERASED, 0);
        app_say("LOOP", "ERASED");
    }
    if (split_tonic >= 0) {                  /* a keyboard's left hand */
        const uint32_t pc = (uint32_t)split_tonic;
        split_tonic = -1;
        if (pc != m.tun.tonic) {
            tun_set_maqam(&m.tun, m.tun.maqam, pc);
            tuning_changed();
            sticker(LW_TONIC, ST_NOTE, (int32_t)pc, note_sign(pc));
        }
    }
    if (m.pick_at && now - m.pick_at >= MAQAM_COMMIT_MS) {   /* the maqam ALGORITHM stopped on */
        m.pick_at = 0;
        tun_set_maqam(&m.tun, m.pick, m.tun.tonic);
        tuning_changed();
        say_tuning();
    }
    lights();
}

void app_input_only(void) { input(); }

/* ----------------------------------------------------------------- screen --- */
void app_splash(void) { boot_card(); }       /* the first thing on the screen at power-on */

void app_ui_init(void)
{
    touch_on(1);
    if (!m.booted) {                         /* the first time: the power-on card again (the platform may have cleared
                                              * the screen since) and a moment for it, or until the first touch */
        m.booted = 1;
        boot_card();
        m.boot_until = (plat_ms() + BOOT_MS) | 1u;
        scr_dirty = 0;
        return;
    }
    lcd_fill(0, 0, 240, 240, C_INK);
    scr_dirty = SD_ALL;
}

/* The counter in the label strip: until the rhythm runs the tape it shows the sound engine's busiest moment in the
 * last second, in percent of the time it has, and turns amber at 85 or when a block came late. */
static void load_poll(uint32_t now)
{
#ifdef PLAT_HOST
    uint32_t p = 0;                          /* (the simulator's load is the computer's: left out, so its pictures repeat) */
#else
    uint32_t p = plat_cpu_pct();
#endif
    if (p > m.load_max)
        m.load_max = p;
    if (now - m.load_at >= 1000u) {
        uint32_t x = plat_xruns(), hot = m.load_max >= 85u || x != m.xruns, v = m.load_max > 999u ? 999u : m.load_max;
        if (v != scr.counter || hot != scr.hot) {
            scr.counter = (uint16_t)v;
            scr.hot = (uint8_t)hot;
            scr_dirty |= SD_LABEL;
        }
        if ((m.load_max >= 90u || x != m.xruns) && m.guard < 2u) {      /* too near the edge: the band gives way, the
                                                                         * player's own notes never do */
            eng_guard(++m.guard);
            m.guard_at = now;
        } else if (m.guard && m.load_max < 70u && now - m.guard_at > 10000u) {
            eng_guard(--m.guard);
            m.guard_at = now;
        }
        m.xruns = x;
        m.load_max = 0;
        m.load_at = now;
    }
}

void app_frame(void)
{
    uint32_t now;
    input();
    if (ann_on() && ann_where())             /* a screen reader that has just started listening hears the screen */
        say_tuning();
    now = plat_ms();
    ann_tick(now);
    prefs_tick();
    if (m.boot_until) {                      /* the power-on card: until its time is up or something is touched */
        if ((int32_t)(now - m.boot_until) < 0 && !m.keys && !m.btn && !scr_dirty)
            return;
        m.boot_until = 0;
        lcd_fill(0, 0, 240, 240, C_INK);
        scr_dirty = SD_ALL;
    }
    if (m.st_until && (int32_t)(now - m.st_until) >= 0)
        sticker_off();
    load_poll(now);
    if (page_shapes(scr.page, scr.leaf) && notes_down())
        sh.played = now;
    sh_poll(now);
    scr.octave = m.octave;
    scr.rhythm = m.rhythm;
    scr.voice = m.voice;
    scr.maqam = m.pick;
    scr.tonic = m.tun.tonic;
    scr.low = m.tun.low;
    if (eng_rh_playing() && eng_rh_now() != m.rh_was) {          /* a new tape has begun, at its own tempo */
        m.rh_was = (uint8_t)eng_rh_now();
        if (m.own || m.tempo_due)
            tempo_set(m.own ? m.tempos[m.rh_was % NRHYTHM] : m.tempo_due);
        m.tempo_due = 0;
    } else if (!eng_rh_playing()) {
        if (m.rh_was != m.rhythm && (m.own || m.tempo_due))      /* stopped before the new tape had begun */
            tempo_set(m.own ? m.tempos[m.rhythm] : m.tempo_due);
        m.tempo_due = 0;
        m.rh_was = m.rhythm;
    }
    if (eng_sync_led() != scr.led) {         /* somebody else leads, or no more: the display's own word for it */
        scr.led = !scr.led;
        scr_dirty |= SD_TITLE;
        if (!scr.led)
            tempo_set((int32_t)eng_rh_tempo_now());              /* the band goes on as it was led */
        app_say("CLOCK SYNC", scr.led ? "ON" : "OFF");
    }
    if (scr.led && m.tempo != eng_rh_tempo_now())
        m.tempo = (uint16_t)eng_rh_tempo_now(), scr_dirty |= SD_TITLE;
    scr.tempo = m.tempo;
    {   /* the loops and the song say what they are doing when it changes */
        const uint32_t a = eng_loop_state(0), b = eng_loop_state(1), part = eng_song_part();
        static const uint8_t PART[6] = {LW_STOP, LW_MADHHAB, LW_LAZIMA, LW_KUBLEH, LW_ENDING, LW_INTRO};
        static const uint8_t DOES[5] = {LW_ERASED, LW_WAITING, LW_RECORD, LW_PLAY, LW_STOP};
        const uint8_t rec = a == LOOP_REC || b == LOOP_REC;
        if (a != m.loop_was[0] || b != m.loop_was[1]) {
            const uint32_t i = b != m.loop_was[1] ? 1u : 0u, s = i ? b : a;
            sticker(i ? LW_LOOP2 : LW_LOOP1, ST_WORD, DOES[s < 5u ? s : 0u], 0);
            m.loop_was[0] = (uint8_t)a;
            m.loop_was[1] = (uint8_t)b;
        }
        /* (a song's number is read to the end first: the part is said after it) */
        if (part != m.part_was && !(m.st_until && scr.st_label == LW_SONG && scr.st_kind == ST_NUMBER)) {
            sticker(LW_SONG, ST_WORD, PART[part < 6u ? part : 0u], 0);
            m.part_was = (uint8_t)part;
        }
        if (rec != scr.recording) {
            scr.recording = rec;
            scr_dirty |= SD_LABEL;
        }
    }
    scr.heat = m.heat;
    scr.claps = m.claps;
    if (scene_flickers(m.rhythm, m.heat)) {  /* a fire moves by itself, about six times a second */
        uint8_t ph = (uint8_t)((plat_ms() >> 7) & 3u);
        if (ph != scr.phase) {
            scr.phase = ph;
            if (!scr.page)
                scr_dirty |= SD_WINDOW;
        }
    }
    {                                        /* the pulse on the tempo's lamp, and the clappers' hands */
        uint32_t c = eng_rh_nclap(), p = eng_rh_npulse(), run = eng_rh_playing() != 0;
        uint8_t beat, hands;
        if (c != m.nclap)
            m.clap_until = now + 110u;
        if (p != m.npulse)
            m.beat_until = now + 90u;
        m.nclap = c;
        m.npulse = p;
        beat = run && (int32_t)(now - m.beat_until) < 0;
        hands = (uint8_t)(!run ? 0u : (int32_t)(now - m.clap_until) < 0 ? 2u : 1u);
        if (beat != scr.beat)
            scr.beat = beat, scr_dirty |= SD_TITLE;
        if (hands != scr.hands)
            scr.hands = hands, scr_dirty |= scr.page ? 0 : SD_WINDOW;
    }
    if (scr_dirty)
        scr_draw();
}

/* ------------------------------------------------------------ host checks --- */
#ifdef PLAT_HOST
/* expect NAME VALUE in a simulator script (app/tests/ *.txt) */
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "octave"))
        *got = m.octave;
    else if (!strcmp(what, "voice"))
        *got = m.voice;
    else if (!strcmp(what, "maqam"))         /* the maqam in force */
        *got = m.tun.maqam;
    else if (!strcmp(what, "pick"))          /* the maqam ALGORITHM is on */
        *got = m.pick;
    else if (!strcmp(what, "tonic"))
        *got = m.tun.tonic;
    else if (!strcmp(what, "low"))           /* lowered pitch classes, bit 0 = C */
        *got = m.tun.low;
    else if (!strcmp(what, "depth"))
        *got = m.tun.depth;
    else if (!strcmp(what, "tune"))
        *got = m.tun.master;
    else if (!strcmp(what, "rhythm"))
        *got = m.rhythm;
    else if (!strcmp(what, "tempo"))
        *got = m.tempo;
    else if (!strcmp(what, "heat"))          /* the intensity: 0 Light, 1 Main, 2 Full */
        *got = m.heat;
    else if (!strcmp(what, "claps"))         /* KNOB3's step */
        *got = m.claps;
    else if (!strcmp(what, "notes"))         /* notes sounding in the engine */
        *got = (int)eng_voices();
    else if (!strcmp(what, "engine_low"))    /* the tuning the audio side is using */
        *got = eng_tuning()->low;
    else if (!strcmp(what, "engine_voice"))
        *got = (int)eng_patch();
    else if (!strcmp(what, "limit"))         /* the limiter's gain, 4096 = not limiting */
        *got = (int)eng_limit_q12();
    else if (!strcmp(what, "lit_keys"))      /* the key lights: bit 0 = the lowest key */
        *got = (int)m.lit;
    else if (!strcmp(what, "dim_keys"))
        *got = (int)m.dim;
    else if (!strcmp(what, "mid_keys"))
        *got = (int)m.mid;
    else if (!strcmp(what, "steps"))         /* the step sequencer is open */
        *got = sq.on;
    else if (!strcmp(what, "steps_part"))
        *got = sq.part;
    else if (!strcmp(what, "steps_live"))
        *got = sq.live;
    else if (!strcmp(what, "steps_own"))     /* bit r: that tape plays the player's own pattern */
        *got = (int)(eng_st_used(0) | eng_st_used(1) << 1 | eng_st_used(2) << 2 | eng_st_used(3) << 3 | eng_st_used(4) << 4 | eng_st_used(5) << 5 |
                     eng_st_used(6) << 6 | eng_st_used(7) << 7);
    else if (!strcmp(what, "step_row")) {    /* bit p: the chosen part has a stroke at place p */
        uint32_t p;
        for (p = 0, *got = 0; p < ST_PLACES; p++)
            *got |= (int)((eng_st_get(sq_tape(), sq.part, p) & 15u) != 0u) << p;
    } else if (!strcmp(what, "step_held"))   /* the held step, as its number */
        *got = (int)sq_held_step();
    else if (!strcmp(what, "band_told"))     /* the band's notes have gone out */
        *got = band_told > 20u;
    else if (!strcmp(what, "rolling"))
        *got = sq.roll != 0u;
    else if (!strcmp(what, "midi_chan"))
        *got = m.chan;
    else if (!strcmp(what, "bass_note"))
        *got = (int)eng_bass_note();
    else if (!strcmp(what, "place"))
        *got = (int)eng_rh_pos();
    else if (!strcmp(what, "lit_buttons"))   /* the lit buttons: bit 0 = FX, in the panel's order (plat.h B_*) */
        *got = (int)m.blit;
    else if (!strcmp(what, "boot"))          /* 1 while the power-on card is up */
        *got = m.boot_until != 0u;
    else if (!strcmp(what, "sticker"))       /* the sticker's name: its place among the labels (assets/lettering/words.toml),
                                              * -1 when none is up, -2 a sticker without a name */
        *got = scr.st_kind == ST_NONE ? -1 : scr.st_label == ST_NOLABEL ? -2 : (int)scr.st_label - LW_FIRST_LABEL;
    else if (!strcmp(what, "sticker_val"))   /* its number, or its word's place among the labels */
        *got = scr.st_kind == ST_WORD && scr.st_val >= LW_FIRST_LABEL ? scr.st_val - LW_FIRST_LABEL : scr.st_val;
    else if (!strcmp(what, "tempo_near"))    /* the tempo to the nearest 5: for one that was tapped */
        *got = ((int)m.tempo + 2) / 5 * 5;
    else if (!strcmp(what, "playing"))       /* the rhythm runs */
        *got = eng_rh_playing();
    else if (!strcmp(what, "rhythm_now"))    /* the one being played */
        *got = (int)eng_rh_now();
    else if (!strcmp(what, "npulse"))        /* pulses, and claps, since power-on */
        *got = (int)eng_rh_npulse();
    else if (!strcmp(what, "nclap"))
        *got = (int)eng_rh_nclap();
    else if (!strcmp(what, "balance"))
        *got = m.balance;
    else if (!strcmp(what, "mute"))
        *got = m.mute;
    else if (!strcmp(what, "bass"))
        *got = m.bass;
    else if (!strcmp(what, "fx"))
        *got = m.fx;
    else if (!strcmp(what, "language"))      /* 0 English, 1 Arabic */
        *got = lw_lang;
    else if (!strcmp(what, "page"))          /* the open page + 1, 0: the scene */
        *got = scr.page;
    else if (!strcmp(what, "leaf"))
        *got = scr.leaf;
    else if (!strcmp(what, "band"))          /* bit 0 the drone, bit 1 the accompaniment */
        *got = eng_get_param(EP_BAND);
    else if (!strcmp(what, "ornament"))
        *got = eng_get_param(EP_ORN);
    else if (!strcmp(what, "layer"))
        *got = eng_get_param(EP_LAYER);
    else if (!strcmp(what, "echo"))
        *got = eng_get_param(EP_ECHO);
    else if (!strcmp(what, "room"))
        *got = eng_get_param(EP_ROOM);
    else if (!strcmp(what, "chorus"))
        *got = eng_get_param(EP_CHORUS);
    else if (!strcmp(what, "filter"))
        *got = eng_get_param(EP_FILTER);
    else if (!strcmp(what, "notes_out"))
        *got = (int)notes_out;
    else if (!strcmp(what, "sync_led"))
        *got = eng_sync_led();
    else if (!strcmp(what, "sync_mode"))
        *got = m.sync;
    else if (!strcmp(what, "clocks_out") || !strcmp(what, "starts_out") || !strcmp(what, "stops_out"))    /* told so far */
        *got = (int)tell_told[*what == 'c' ? 0 : what[2] == 'a' ? 1 : 2];
    else if (!strcmp(what, "vary"))
        *got = eng_get_param(EP_VARY);
    else if (!strcmp(what, "drone_sound"))
        *got = eng_get_param(EP_DRONE_SOUND);
    else if (!strcmp(what, "warmth"))
        *got = eng_get_param(EP_WARMTH);
    else if (!strcmp(what, "band_notes"))    /* the band's own voices sounding */
        *got = (int)eng_band_voices();
    else if (!strcmp(what, "loop1"))         /* 0 empty 1 waiting 2 recording 3 playing 4 silenced */
        *got = (int)eng_loop_state(0);
    else if (!strcmp(what, "loop2"))
        *got = (int)eng_loop_state(1);
    else if (!strcmp(what, "song_no"))
        *got = eng_song_on() ? (int)eng_song_number() : 0;
    else if (!strcmp(what, "role"))
        *got = sh.role;
    else if (!strcmp(what, "role_fixed"))
        *got = sh.fixed;
    else if (!strcmp(what, "role_is_the_songs"))
        *got = eng_song_on() && sh.role == eng_song_role();
    else if (!strcmp(what, "lights_seen")) {  /* the light has been somewhere else since this was last asked */
        *got = sh.moved > 10u;
        sh.moved = 0;
    } else if (!strcmp(what, "light"))         /* the light on the curve */
        *got = sh.on;
    else if (what[0] == 's' && what[1] == 'h' && what[2] == 'a' && what[3] == 'p' && what[4] == 'e' && what[5] == '_') {
        uint32_t i = 0;
        for (what += 6; *what; what++)
            i = i * 10u + (uint32_t)(*what - '0');
        *got = i < NROLE * NSHP ? eng_get_param(EP_SHAPES + i) : 99;
    } else if (!strcmp(what, "form"))
        *got = eng_get_param(EP_SONG_FORM);
    else if (!strcmp(what, "singer"))
        *got = eng_get_param(EP_SONG_SINGER);
    else if (!strcmp(what, "motif"))
        *got = eng_get_param(EP_SONG_SEED);
    else if (!strcmp(what, "song_kept"))     /* the setup on the 21st key holds the song that plays */
        *got = setups.key[20].par[EP_SONG_SEED] == (int8_t)m.song_no;
    else if (!strcmp(what, "song_step"))     /* another number was asked for, and it is the one shown */
        *got = eng_song_number() == m.song_no;
    else if (!strcmp(what, "song"))          /* its part: 1 madhhab 2 lazima 3 kubleh 4 qafla 5 the way in */
        *got = (int)eng_song_part();
    else if (!strcmp(what, "sync"))
        *got = eng_rh_synced();
    else if (!strcmp(what, "setups"))        /* bit k: key k holds one */
        *got = (int)setups_used();
    else if (!strcmp(what, "engine_bend"))   /* the bend the sound has reached */
        *got = (int)eng_bend_now();
    else
        return 0;
    return 1;
}
#endif
