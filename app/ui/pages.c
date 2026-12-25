/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* The pages: HOME held and a button pressed opens that button's page in the window, KNOB1 to KNOB4 turn its four lines,
 * SELECT turns its leaves where it has more than one, HOME alone closes it. The keys play all the while. One level, no
 * menus inside menus. What a line turns is a setting of the engine (engine.h EP_*) or one of the panel's own (AP_*,
 * app.c). Part of app.c's unity build, after screen.c. */

enum { AP_DEPTH = 100, AP_TUNE, AP_TONIC, AP_OWN, AP_TOUCH, AP_GLOW, AP_SPLIT, AP_LANG, AP_VERSION, AP_SYNC, AP_CHAN, AP_BANDOUT, AP_ST_A, AP_ST_B, AP_ST_C, AP_ST_D, AP_SH0, AP_SH1, AP_SH2, AP_SH3, AP_SH4, AP_SH5, AP_SH6, AP_SH7, AP_NONE = 255 };      /* (AP_ST: a held step's lines, steps.c) */
enum { KD_NUM, KD_SIGNED, KD_WORDS, KD_TIME, KD_VOICE, KD_NOTE, KD_LEN, KD_AUTO, KD_OFTEN, KD_DEGREE, KD_CHAN };          /* KD_AUTO: a voice, or 0 for the band's own choice */
typedef struct {
    uint8_t id, label, kind;
    int8_t lo, hi;
    const uint8_t *words;                   /* KD_WORDS: one a value */
    const char *say;                        /* its name for a screen reader */
} knob_t;

static const uint8_t W_FILL[3] = {LW_SHORT, LW_MIDDLE, LW_LONG}, W_FORM[4] = {LW_SHORT, LW_MIDDLE, LW_LONG, LW_ENDLESS}, W_LINE[4] = {LW_LIGHT, LW_MAIN, LW_FULL, LW_FOLLOW},
                     W_BASS[7] = {LW_SYNTH, LW_DEEP, LW_CLEAR, LW_FRETLESS, LW_ANALOG, LW_SLAP, LW_FIRST_VOICE},   /* (the last: the oud's own name) */
                     W_ONOFF[2] = {LW_OFF, LW_ON}, W_SYNC[3] = {LW_AUTO, LW_INTERNAL, LW_EXTERNAL}, W_LANG[2] = {LW_ENGLISH, LW_ARABIC}, W_VERSION[1] = {LW_VERSION_NAME},
                     W_DRONE[9] = {LW_FIRST_VOICE + 4, LW_ANALOG, LW_FIRST_VOICE + 7, LW_FIRST_VOICE + 2, LW_FIRST_VOICE + 3, LW_FIRST_VOICE + 5, LW_FIRST_VOICE,
                                   LW_FIRST_VOICE + 1, LW_FIRST_VOICE + 6},      /* (seq.c's DRONES) */
                     W_NOTES[4] = {LW_TONIC, LW_WITH_FIFTH, LW_WITH_OCTAVE, LW_WHOLE}, W_OVER[2] = {LW_WHOLE, LW_BAND}, W_TOUCH[3] = {LW_OFF, LW_MAIN, LW_LIGHT}, W_GLOW[3] = {LW_OFF, LW_LIGHT, LW_FULL};
#define K_NONE {AP_NONE, 0, 0, 0, 0, 0, 0}

#define LEAVES 5u                           /* at most: beyond that a player loses his place */
typedef struct {
    uint8_t button, title, leaves;
    const char *say;
    knob_t k[LEAVES][4];
    uint8_t sub[LEAVES];                    /* a leaf's own name after the page's, where it needs one */
} page_t;

#define PAGE_SETUPS 9u
#define NPAGE 11u
static const page_t PAGES[NPAGE] = {
    {B_FX, LW_EFFECTS, 3, "EFFECTS", {
        {{EP_ECHO, LW_ECHO, KD_NUM, 0, 15, 0, "ECHO"}, {EP_ECHO_TIME, LW_ECHO_TIME, KD_TIME, 0, 5, 0, "TIME"},
         {EP_ROOM, LW_ROOM, KD_NUM, 0, 15, 0, "ROOM"}, {EP_CHORUS, LW_CHORUS, KD_NUM, 0, 15, 0, "CHORUS"}},
        {{EP_ECHO_FB, LW_REPEATS, KD_NUM, 0, 15, 0, "REPEATS"}, {EP_ROOM_SIZE, LW_SIZE, KD_NUM, 0, 15, 0, "SIZE"},
         {EP_CLAP_ROOM, LW_CLAP_ROOM, KD_NUM, 0, 15, 0, "CLAPS ROOM"}, {EP_BAND_ECHO, LW_BAND_ECHO, KD_NUM, 0, 15, 0, "DRUMS ECHO"}},
        {{EP_FILTER, LW_FILTER, KD_SIGNED, -15, 15, 0, "FILTER"}, {EP_FILTER_RES, LW_RESONANCE, KD_NUM, 0, 15, 0, "RESONANCE"},
         {EP_FILTER_ON, LW_FILTER_ON, KD_WORDS, 0, 1, W_OVER, "FILTER ON"}, K_NONE}}, {0, 0, LW_FILTER}},
    {B_SEL, LW_MIXER, 2, "MIXER", {
        {{EP_LV_KEYS, LW_KEYS, KD_NUM, 0, 15, 0, "KEYS"}, {EP_LV_DRUM, LW_DRUMS, KD_NUM, 0, 15, 0, "DRUMS"},
         {EP_LV_LOW, LW_LOW_DRUMS, KD_NUM, 0, 15, 0, "LOW DRUMS"}, {EP_LV_BASS, LW_BASS, KD_NUM, 0, 15, 0, "BASS"}},
        {{EP_LV_CLAP, LW_CLAPS, KD_NUM, 0, 15, 0, "CLAPS"}, {EP_LV_BACK, LW_BACKING, KD_NUM, 0, 15, 0, "BACKING"},
         {EP_LV_DRONE, LW_DRONE, KD_NUM, 0, 15, 0, "DRONE"}, {EP_LV_SONG, LW_SONG, KD_NUM, 0, 15, 0, "SONG"}}}, {0}},
    {B_SEQ, LW_PERCUSSION, 1, "RHYTHM", {
        {{EP_FEEL, LW_FEEL, KD_NUM, 0, 16, 0, "FEEL"}, {EP_HUMAN, LW_HUMAN, KD_NUM, 0, 15, 0, "HUMAN"},
         {EP_VARY, LW_VARY, KD_NUM, 0, 15, 0, "VARY"}, {EP_FILL_LEN, LW_FILL_LEN, KD_WORDS, 0, 2, W_FILL, "FILL"}}, {K_NONE, K_NONE, K_NONE, K_NONE}}, {0}},
    {B_ENV, LW_BAND, 5, "ENVELOPE AND BAND", {              /* its first two are one role's at a time (ui/shape.c): ENV goes to the next */
        {{AP_SH0, LW_ATTACK, KD_SIGNED, -8, 8, 0, "ATTACK"}, {AP_SH1, LW_DECAY, KD_SIGNED, -8, 8, 0, "DECAY"},
         {AP_SH2, LW_SUSTAIN, KD_SIGNED, -8, 8, 0, "SUSTAIN"}, {AP_SH3, LW_RELEASE, KD_SIGNED, -8, 8, 0, "RELEASE"}},
        {{AP_SH4, LW_GLIDE, KD_SIGNED, -8, 8, 0, "GLIDE"}, {AP_SH5, LW_BITE, KD_SIGNED, -8, 8, 0, "BITE"},
         {AP_SH6, LW_VIBRATO, KD_SIGNED, -8, 8, 0, "VIBRATO DEPTH"}, {AP_SH7, LW_VIB_SPEED, KD_SIGNED, -8, 8, 0, "VIBRATO SPEED"}},
        {{EP_BASS_SOUND, LW_BASS_SOUND, KD_WORDS, 0, 6, W_BASS, "BASS SOUND"}, {EP_BASS_TONE, LW_BASS_TONE, KD_SIGNED, -8, 8, 0, "BASS TONE"},
         {EP_BASS_LINE, LW_BASS_LINE, KD_WORDS, 0, 3, W_LINE, "BASS LINE"}, {EP_BASS_OCT, LW_BASS_OCT, KD_SIGNED, -1, 1, 0, "BASS OCTAVE"}},
        {{EP_BUSY, LW_BUSY, KD_NUM, 0, 3, 0, "BUSY"}, {EP_BACK_HUMAN, LW_BACK_HUMAN, KD_NUM, 0, 15, 0, "BACKING HUMAN"},
         {EP_BASS_HUMAN, LW_BASS_HUMAN, KD_NUM, 0, 15, 0, "BASS HUMAN"}, {EP_BACK_VOICE, LW_BACK_VOICE, KD_AUTO, 0, 8, 0, "BACKING VOICE"}},
        {{EP_DRONE_SOUND, LW_DRONE_SOUND, KD_WORDS, 0, 8, W_DRONE, "DRONE SOUND"}, {EP_DRONE_FILTER, LW_DRONE_FILTER, KD_NUM, 0, 15, 0, "DRONE FILTER"},
         {EP_DRONE_MOTION, LW_DRONE_MOTION, KD_NUM, 0, 15, 0, "DRONE MOTION"}, {EP_DRONE_NOTES, LW_DRONE_NOTES, KD_WORDS, 0, 3, W_NOTES, "DRONE NOTES"}}},
        {0, 0, LW_BASS, LW_BACKING, LW_DRONE}},
    {B_LFO, LW_VOICE, 2, "SOUND", {
        {{EP_BRIGHT, LW_BRIGHT, KD_SIGNED, -8, 8, 0, "BRIGHT"}, {EP_SHAPE(ROLE_KEYS, SHP_ATTACK), LW_ATTACK, KD_SIGNED, -8, 8, 0, "ATTACK"},
         {EP_SHAPE(ROLE_KEYS, SHP_RELEASE), LW_RELEASE, KD_SIGNED, -8, 8, 0, "RELEASE"}, {EP_ORN_SPEED, LW_SPEED, KD_NUM, 0, 15, 0, "ORNAMENT SPEED"}},
        {{EP_LAYER, LW_LAYER, KD_VOICE, 0, 8, 0, "LAYER"}, {EP_LV_LAYER, LW_BALANCE, KD_NUM, 0, 15, 0, "LAYER LEVEL"},
         {EP_LAYER_OCT, LW_LAYER_OCT, KD_SIGNED, -1, 1, 0, "LAYER OCTAVE"}, K_NONE}}, {0, LW_LAYER}},
    {B_REC, LW_LOOP, 1, "LOOPS", {
        {{EP_LV_LOOP1, LW_LOOP1, KD_NUM, 0, 15, 0, "LOOP 1"}, {EP_LV_LOOP2, LW_LOOP2, KD_NUM, 0, 15, 0, "LOOP 2"},
         {EP_LOOP_LEN, LW_LENGTH, KD_LEN, 0, 3, 0, "LENGTH"}, {EP_LOOP_Q, LW_QUANTISE, KD_WORDS, 0, 1, W_ONOFF, "QUANTISE"}}, {K_NONE, K_NONE, K_NONE, K_NONE}}, {0}},
    {B_ARP, LW_SONG, 2, "SONG", {
        {{EP_SONG_FORM, LW_FORM, KD_WORDS, 0, 3, W_FORM, "FORM"}, {EP_SONG_SEED, LW_MOTIF, KD_NUM, 0, 99, 0, "MOTIF"},
         {EP_SONG_BUSY, LW_BUSY, KD_NUM, 0, 15, 0, "BUSY"}, {EP_SONG_VARY, LW_VARY, KD_NUM, 0, 15, 0, "VARY"}},
        {{EP_SONG_VISIT, LW_VISIT, KD_WORDS, 0, 1, W_ONOFF, "SECOND MAQAM"}, {EP_SONG_SINGER, LW_MELODY, KD_AUTO, 0, 8, 0, "MELODY"},
         {EP_SONG_ANSWER, LW_REPLIES, KD_AUTO, 0, 8, 0, "ANSWER"}, K_NONE}}, {0}},
    {B_EDIT, LW_MAQAM, 1, "MAQAM", {
        {{AP_DEPTH, LW_QUARTER, KD_SIGNED, -70, -30, 0, "QUARTER"}, {AP_TUNE, LW_TUNE, KD_SIGNED, -50, 50, 0, "TUNE"},
         {AP_TONIC, LW_TONIC, KD_NOTE, 0, 11, 0, "TONIC"}, K_NONE}, {K_NONE, K_NONE, K_NONE, K_NONE}}, {0}},
    {B_PLAY, LW_TAPE, 1, "TAPE", {
        {{EP_WARMTH, LW_WARMTH, KD_NUM, 0, 15, 0, "WARMTH"}, {EP_WOBBLE, LW_WOBBLE, KD_NUM, 0, 15, 0, "WOBBLE"},
         {EP_TONE, LW_TONE, KD_SIGNED, -8, 8, 0, "TONE"}, {EP_HISS, LW_HISS, KD_NUM, 0, 15, 0, "HISS"}}, {K_NONE, K_NONE, K_NONE, K_NONE}}, {0}},
    {B_SAVE, LW_SETUPS, 1, "SETUPS", {{K_NONE, K_NONE, K_NONE, K_NONE}, {K_NONE, K_NONE, K_NONE, K_NONE}}, {0}},
    {B_GLO, LW_GLOBAL, 3, "SETTINGS", {
        {{AP_OWN, LW_OWN_TEMPO, KD_WORDS, 0, 1, W_ONOFF, "TAPES TEMPO"}, {AP_TOUCH, LW_TOUCH, KD_WORDS, 0, 2, W_TOUCH, "TOUCH"},
         {AP_GLOW, LW_GLOW, KD_WORDS, 0, 2, W_GLOW, "LIGHTS"}, {AP_SPLIT, LW_SPLIT, KD_WORDS, 0, 1, W_ONOFF, "SPLIT"}}, {{AP_SYNC, LW_SYNC, KD_WORDS, 0, 2, W_SYNC, "CLOCK SYNC"},
         {AP_CHAN, LW_CHANNEL, KD_CHAN, 0, 16, 0, "MIDI CHANNEL"}, {AP_BANDOUT, LW_BAND_MIDI, KD_WORDS, 0, 1, W_ONOFF, "BAND TO MIDI"}, K_NONE},
        {{AP_LANG, LW_LANGUAGE, KD_WORDS, 0, 1, W_LANG, "LANGUAGE"}, K_NONE, K_NONE,
         {AP_VERSION, LW_VERSION, KD_WORDS, 0, 0, W_VERSION, "VERSION"}}}, {0, 0, LW_LANGUAGE}},
};

static uint32_t sh_role(void);              /* ui/shape.c: whose the Envelope and Motion pages are */
static uint32_t ROLE_WORD_OF(uint32_t role);
static int32_t p_get(uint32_t id);          /* app.c: a line's value, wherever it lives */
static uint32_t setups_used(void);          /* bit k: the setup on key k holds something */

static void g_text5x2(int32_t x, int32_t y, const char *s, uint16_t c)      /* the small face at twice its size */
{
    for (; *s; s++, x += 12) {
        uint32_t i, r, b;
        for (i = 0; T5_CHARS[i] && T5_CHARS[i] != *s; i++)
            ;
        if (T5_CHARS[i])
            for (r = 0; r < 7u; r++)
                for (b = 0; b < 5u; b++)
                    if (T5_ROWS[i][r] >> (4u - b) & 1u)
                        g_rect(x + 2 * (int32_t)b, y + 2 * (int32_t)r, x + 2 * (int32_t)b + 2, y + 2 * (int32_t)r + 2, c);
    }
}

static int32_t text5x2_w(const char *s)       /* its width, the gap after the last letter included */
{
    int32_t w = 0;
    while (*s++)
        w += 12;
    return w;
}

static void num_text(char *t, int32_t v, int sign)
{
    uint32_t a = (uint32_t)(v < 0 ? -v : v), n = a > 99u ? 3u : a > 9u ? 2u : 1u;
    if (sign && v)
        *t++ = v < 0 ? '-' : '+';
    digits(t, a, n);
}

static void page_line(const tape_t *t, const knob_t *k, int32_t y, int touched)
{
    static const char *const TIMES[6] = {"1/4", "1/3", "1/2", "3/4", "1", "3/2"};
    const int32_t v = p_get(k->id), ltr = lw_lang == LANG_EN, left = 8, bar = ltr ? 116 : 66, wide = 72;       /* English: mirrored */
    const uint16_t bg = touched ? t->card_b : C_PAPER;
    char txt[6];
    g_rect(0, y, 240, y + 21, bg);
    g_rect(0, y + 21, 240, y + 22, C_INK);
    lw_text(k->label, ltr ? left + LW[k->label].w : 233, y + 15, C_INK, bg);
    txt[0] = 0;
    if (k->kind == KD_CHAN && !v)                /* every channel */
        lw_text(LW_WHOLE, ltr ? 232 : left + LW[LW_WHOLE].w, y + 15, C_INK, bg);
    else if (k->kind == KD_WORDS)
        lw_text(k->words[v], ltr ? 232 : left + LW[k->words[v]].w, y + 15, C_INK, bg);
    else if (k->kind == KD_VOICE || k->kind == KD_AUTO) {
        const uint32_t id = v ? (uint32_t)(LW_FIRST_VOICE + v - 1) : k->kind == KD_AUTO ? (uint32_t)LW_AUTO : (uint32_t)LW_OFF;
        lw_text(id, ltr ? 232 : left + LW[id].w, y + 15, C_INK, bg);
    } else if (k->kind == KD_NOTE) {
        const uint32_t id = LW_FIRST_TONIC + 2u * LW_NSYLLABLE + LW_TONIC_SYLLABLE[v % 12];
        lw_sign(LW_TONIC_SIGN[v % 12], ltr ? 227 : left, y + 5, C_INK);
        lw_text(id, ltr ? 224 : left + 9 + LW[id].w, y + 15, C_INK, bg);
    } else if (k->kind == KD_TIME)
        g_text5x2(ltr ? 234 - text5x2_w(TIMES[v % 6]) : left, y + 4, TIMES[v % 6], C_INK);
    else if (k->kind == KD_OFTEN) {              /* by chance; or the first or second time of two, the first or fourth of four */
        static const char *const OFTEN[8] = {"100%", "75%", "50%", "25%", "1:2", "2:2", "1:4", "4:4"};
        g_text5x2(ltr ? 234 - text5x2_w(OFTEN[v & 7]) : left, y + 4, OFTEN[v & 7], C_INK);
    } else if (k->kind == KD_DEGREE) {           /* a degree of the maqam, as its note */
        const uint32_t pc = eng_degree_pc(v), id = LW_FIRST_TONIC + 2u * LW_NSYLLABLE + LW_TONIC_SYLLABLE[pc];
        lw_sign(scr.low >> pc & 1u ? 3u : LW_TONIC_SIGN[pc], ltr ? 227 : left, y + 5, C_INK);
        lw_text(id, ltr ? 224 : left + 9 + LW[id].w, y + 15, C_INK, bg);
    } else if (k->id == AP_SH2 && eng_role_plucked(sh_role())) {     /* a plucked string is not held */
        g_rect(ltr ? 222 : left, y + 10, ltr ? 232 : left + 10, y + 12, C_INK);
        return;
    } else {
        num_text(txt, k->kind == KD_LEN ? 1 << v : v, k->kind == KD_SIGNED);
        g_text5x2(ltr ? 234 - text5x2_w(txt) : left, y + 4, txt, C_INK);
    }
    if (k->kind != KD_WORDS && k->kind != KD_CHAN && k->kind != KD_VOICE && k->kind != KD_AUTO && k->kind != KD_NOTE && k->kind != KD_OFTEN) {   /* how far it is turned */
        const int32_t span = k->hi - k->lo, at = (v - k->lo) * wide / (span ? span : 1);
        const int32_t zero = k->lo < 0 && k->hi > 0 ? -k->lo * wide / span : 0;
        const int32_t a = at < zero ? at : zero, b = at < zero ? zero : at;
        g_rect(bar - 1, y + 7, bar + wide + 1, y + 15, C_INK);
        g_rect(bar + a, y + 8, bar + b, y + 14, C_AMBER);
        g_rect(bar + at - 1, y + 5, bar + at + 2, y + 17, HEX(0xe4472b));
        if (zero)
            g_rect(bar + zero, y + 16, bar + zero + 1, y + 19, C_INK);
    }
}

static void page_draw(const tape_t *t, uint32_t page, uint32_t leaf, uint32_t touched)
{
    const page_t *p = &PAGES[page % NPAGE];
    int32_t i;
    g_begin(BAND_WINDOW_Y, BAND_WINDOW_H, C_PAPER);
    g_rect(0, 24, 240, 43, t->card_a);
    g_rect(0, 43, 240, 44, C_INK);
    const int32_t ltr = lw_lang == LANG_EN, dots = ltr ? 240 - 14 * (int32_t)p->leaves : 14;
    {
        const int shapes = p->button == B_ENV && leaf < 2u;
        const uint32_t name = shapes ? leaf ? LW_MOTION : LW_ENVELOPE : p->title, sub = shapes ? ROLE_WORD_OF(sh_role()) : p->sub[leaf % LEAVES];
        int32_t x = ltr ? 8 + LW[name].w : 233 - LW[name].w;
        lw_text(name, ltr ? x : 233, 38, C_PAPER, t->card_a);
        if (sub) {                                            /* and the leaf's own name, or whose it is */
            g_rect(ltr ? x + 4 : x - 6, 30, ltr ? x + 6 : x - 4, 32, C_PAPER);
            g_rect(ltr ? x + 4 : x - 6, 35, ltr ? x + 6 : x - 4, 37, C_PAPER);
            lw_text(sub, ltr ? x + 11 + LW[sub].w : x - 11, 38, shapes ? C_AMBER : C_PAPER, t->card_a);
        }
    }
    for (i = 0; p->leaves > 1u && i < (int32_t)p->leaves; i++) {     /* which leaf, of how many */
        g_disc(dots + 14 * i, 33, 4, C_PAPER);
        if ((uint32_t)i != leaf)
            g_disc(dots + 14 * i, 33, 3, t->card_a);
    }
    if (page == PAGE_SETUPS) {                                /* a drawer for each key: full ones are painted */
        const uint32_t used = setups_used();
        for (i = 0; i < NKEYS; i++) {
            const int32_t x = 8 + (i % 9) * 25, y = 50 + (i / 9) * 27, full = (int32_t)(used >> i & 1u);
            char txt[4];
            g_rect(x + 1, y + 1, x + 24, y + 24, C_INK);
            g_rect(x, y, x + 22, y + 22, C_INK);
            g_rect(x + 1, y + 1, x + 21, y + 21, full ? t->card_b : C_PAPER);
            digits(txt, (uint32_t)i + 1u, i > 8 ? 2u : 1u);
            g_text5(x + (i > 8 ? 6 : 9), y + 8, txt, C_INK);
        }
    } else {
        for (i = 0; i < 4; i++)
            if (p->k[leaf % LEAVES][i].id != AP_NONE)
                page_line(t, &p->k[leaf % LEAVES][i], 44 + 22 * i, (uint32_t)i == touched);
    }
    g_end();
}

static void scr_page(const tape_t *t) { page_draw(t, scr.page - 1u, scr.leaf, scr.line); }
