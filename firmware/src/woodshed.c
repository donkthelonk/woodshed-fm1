/* SPDX-License-Identifier: GPL-3.0-only
 * WOODSHED: a guitar practice mode for Felucca (built on Felucca by Leo Kuroshita, Hügelton Instruments).
 *
 * A practice box: drums to play over, a chord progression with bass and keys, a trainer (tempo ramp, gap bars, a
 * practice timer, the scale on a fretboard) and a drone for tuning by ear and modal practice. It owns the panel and
 * the four tracks while it is on; the music from before comes back when it closes.
 *
 *   T1 DRUM engine   the groove, fills, the crash after a fill, light humanize (the matrix's RAND -> TIME / VEL)
 *   T2 ANALOG        the bass line of the chord playing
 *   T3 FM6           the keys / pad part of the chord playing
 *   T4 ANALOG / FM6  the drone (held notes, woodshed_isr.c), playing with the transport stopped too
 *
 * Bars, one bar ahead: T1..T3 play LEN = 2 bars (32 steps of 1/16, or 24 of 8T for the shuffle grooves) as two halves.
 * While one half plays, ws_poll writes the next bar into the other one, so every bar can be its own: the chord of the
 * progression (any length, 12-bar blues included), a fill, a gap bar, the bar after a fill. The sequencer itself is
 * Felucca's, untouched; WOODSHED only writes steps the audio ISR is not playing.
 *
 * PANEL
 *   FX SCL ENV LFO   the pages DRUMS BACKING TRAINER DRONE (ALGORITHM steps through them too)
 *   KNOB 1..4        the page's four values; PRESETS: the page's fifth (a level, or COUNT-IN)
 *   SELECT           BPM (playing with a RAMP: the start tempo and the tempo now, together)
 *   PLAY             start / stop (with COUNT-IN: the bars of clicks first); stop puts the start tempo back
 *   REC              tap tempo
 *   keys             DRUMS: the white keys pick the groove. BACKING / TRAINER: a key sets the KEY. BACKING with PROG
 *                    USER: a key adds its chord (the same key again within 1.5 s: the next chord type). DRONE: the note
 *   EDIT             BACKING USER: clear the chords; TRAINER: the timer from 0; DRONE: drone on / off
 *   OCT-             BACKING USER: the last chord out
 *   HOME held        leave WOODSHED (the synth as it was). GLO + HOME, in the synth: WOODSHED again
 */

/* ---------------------------------------------------------- tables --- */
#define ENGI_ANALOG_ID 0u        /* engines.c ENGINES[0] */
enum { WP_DRUMS, WP_BACK, WP_TRAIN, WP_DRONE, WP_N };
static const char *const WP_NAME[WP_N] = {"DRUMS", "BACKING", "TRAINER", "DRONE"};
static const uint8_t WP_BTN[WP_N] = {B_FX, B_SCL, B_ENV, B_LFO};

enum { L_K, L_S, L_C, L_H, L_O, L_T, L_R, L_B };   /* the DRUM lanes: KICK SNARE CLAP HATCL HATOP TOM RIM BELL */
typedef struct { const char *name; uint8_t trip; const char *lane[NLANE]; } ws_groove_t;
/* 'X' an accented hit, 'x' a hit, '.' none; 16 steps of 1/16 (trip: 12 of 8T) */
static const ws_groove_t WS_GROOVES[] = {
    {"METRO", 0, {0, 0, 0, 0, 0, 0, "X...x...x...x...", 0}},
    {"ROCK", 0, {"X.......X.X.....", "....X.......X...", 0, "x.x.x.x.x.x.x.x.", 0, 0, 0, 0}},
    {"HALFTIME", 0, {"X.........X.....", "........X.......", 0, "x.x.x.x.x.x.x.x.", 0, 0, 0, 0}},
    {"FUNK", 0, {"X..x..X...X..x..", "....X..x.x..X..x", 0, "XxxxXxxxXxxxXxxx", 0, 0, 0, 0}},
    {"METAL", 0, {"xxxxxxxxxxxxxxxx", "....X.......X...", 0, "X...X...X...X...", 0, 0, 0, 0}},
    {"NUMETAL", 0, {"X..X..X...X.X...", "........X.......", 0, "x.x.x.x.x.x.x.x.", 0, 0, 0, 0}},
    {"DISCO", 0, {"X...X...X...X...", "....X.......X...", 0, "x...x...x...x...", "..x...x...x...x.", 0, 0, 0}},
    {"REGGAE", 0, {"........X.......", 0, 0, "x.x.x.x.x.x.x.x.", 0, 0, "........X.......", 0}},
    {"SHUFFLE", 1, {"X.....X.....", "...X.....X..", 0, "X.xX.xX.xX.x", 0, 0, 0, 0}},
    {"12/8", 1, {"X.....X..x..", "...X.....X..", 0, "Xxxxxxxxxxxx", 0, 0, 0, 0}},
    {"AMBIENT", 0, {"X.......x.......", 0, 0, 0, 0, 0, "............x...", "......x......x.."}},
    {"PUNK", 0, {"X...x...X...x...", "..X...X...X...X.", 0, "x.x.x.x.x.x.x.x.", 0, 0, 0, 0}},
    {"POP PUNK", 0, {"X.....x.X.......", "....X.......X...", 0, 0, "x.x.x.x.x.x.x.x.", 0, 0, 0}},
    {"D-BEAT", 0, {"X.x.....X.x.....", "....X.......X...", 0, "x.x.x.x.x.x.x.x.", 0, 0, 0, 0}},
};
#define WS_NG (sizeof WS_GROOVES / sizeof WS_GROOVES[0])
/* the fills: over the second half of the bar (straight) or its last two beats (trip); the kick of beat 3 stays */
static const char *const WS_FILL_S[2][NLANE] = {
    {"X.......x.......", "........x.x.xxXX", 0, 0, 0, 0, 0, 0},
    {"X.......x.......", "............x.XX", 0, 0, 0, "........X.x.X.x.", 0, 0},
};
static const char *const WS_FILL_T[2][NLANE] = {
    {"X.....x.....", "......x.xxxX", 0, 0, 0, 0, 0, 0},
    {"X.....x.....", ".........x.X", 0, 0, 0, "......X.x.x.", 0, 0},
};

enum { Q_MAJ, Q_MIN, Q_7, Q_M7, Q_5, Q_N };
static const char *const Q_SUF[Q_N] = {"", "m", "7", "m7", "5"};
static const int8_t Q_IV[Q_N][4] = {{0, 4, 7, -1}, {0, 3, 7, -1}, {0, 4, 7, 10}, {0, 3, 7, 10}, {0, 7, 12, -1}};
enum { SC_MINPENT, SC_MAJPENT, SC_BLUES, SC_DORIAN, SC_MINOR, SC_MAJOR, SC_MIXO, SC_N };
static const char *const SC_NAME[SC_N] = {"MINOR PENT", "MAJOR PENT", "BLUES", "DORIAN", "MINOR", "MAJOR", "MIXOLYDIAN"};
static const uint16_t SC_MASK[SC_N] = {0x4A9, 0x295, 0x4E9, 0x6AD, 0x5AD, 0xAB5, 0x6B5};   /* bit i: i semitones up */
typedef struct { uint8_t off, q; } ws_chord_t;
typedef struct { const char *name; uint8_t scale, n; ws_chord_t c[12]; } ws_prog_t;
static const ws_prog_t WS_PROGS[] = {
    {"ROCK", SC_MINPENT, 4, {{0, Q_MIN}, {10, Q_MAJ}, {8, Q_MAJ}, {10, Q_MAJ}}},
    {"VAMP", SC_MINPENT, 1, {{0, Q_M7}}},
    {"DORIAN", SC_DORIAN, 2, {{0, Q_M7}, {5, Q_7}}},
    {"12 BAR", SC_BLUES, 12, {{0, Q_7}, {0, Q_7}, {0, Q_7}, {0, Q_7}, {5, Q_7}, {5, Q_7},
                              {0, Q_7}, {0, Q_7}, {7, Q_7}, {5, Q_7}, {0, Q_7}, {7, Q_7}}},
    {"MIN 12", SC_BLUES, 12, {{0, Q_M7}, {0, Q_M7}, {0, Q_M7}, {0, Q_M7}, {5, Q_M7}, {5, Q_M7},
                                 {0, Q_M7}, {0, Q_M7}, {8, Q_7}, {7, Q_7}, {0, Q_M7}, {7, Q_7}}},
    {"POP", SC_MAJPENT, 4, {{0, Q_MAJ}, {7, Q_MAJ}, {9, Q_MIN}, {5, Q_MAJ}}},
    {"SPANISH", SC_MINOR, 4, {{0, Q_MIN}, {10, Q_MAJ}, {8, Q_MAJ}, {7, Q_MAJ}}},
    {"POWER", SC_MINPENT, 4, {{0, Q_5}, {8, Q_5}, {10, Q_5}, {0, Q_5}}},
    {"USER", SC_MINPENT, 0, {{0, Q_MIN}}},
};
#define WS_NPROG (sizeof WS_PROGS / sizeof WS_PROGS[0])
#define WS_USER (WS_NPROG - 1u)
#define WS_UMAX 16u
static const char *const NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};

static const char *const N_FILL[] = {"OFF", "2 BARS", "4 BARS", "8 BARS", "END"};
static const uint8_t FILL_LEN[] = {0, 2, 4, 8, 0};
static const char *const N_KIT[] = {"STD", "80", "77", "DEEP", "TIGHT", "PERC"};
static const uint8_t KIT_E[] = {0, 4, 3, 9, 10, 11};      /* eng_drum.c N_DRUM_KIT */
static const char *const N_BASS[] = {"OFF", "ROOT", "ROOT-5", "OCTAVE", "WALK"};
static const char *const N_KEYS[] = {"OFF", "PAD", "STAB", "PULSE", "ARP"};
static const char *const N_EVERY[] = {"1 BAR", "2 BARS", "4 BARS", "8 BARS", "16 BARS"};
static const char *const N_GAP[] = {"OFF", "1 IN 2", "1 IN 4", "2 IN 4", "RANDOM"};
static const char *const N_TIMER[] = {"OFF", "5 MIN", "10 MIN", "15 MIN", "20 MIN", "30 MIN", "45 MIN", "60 MIN"};
static const uint8_t TIMER_MIN[] = {0, 5, 10, 15, 20, 30, 45, 60};
static const char *const N_DRONE[] = {"OFF", "ROOT", "ROOT+5"};
static const char *const N_DSND[] = {"SINE", "ORGAN", "PAD", "STRINGS"};
static const char *const N_CIN[] = {"OFF", "1 BAR", "2 BARS"};

/* ----------------------------------------------------------- state --- */
enum { WK_GROOVE, WK_FILL, WK_SWING, WK_KIT, WK_LDRUM,
       WK_PROG, WK_KEY, WK_BASS, WK_KEYS, WK_LBACK,
       WK_RAMP, WK_EVERY, WK_GAP, WK_TIMER, WK_CIN,
       WK_DRONE, WK_DNOTE, WK_DSND, WK_DOCT, WK_LDRONE, WK_N };
static const char *const WK_LABEL[WK_N] = {"GROOVE", "FILL", "SWING", "KIT", "DRUM LEVEL",
                                           "PROG", "KEY", "BASS", "KEYS", "BACKING LEVEL",
                                           "RAMP BPM", "EVERY", "GAP", "TIMER", "COUNT-IN",
                                           "DRONE", "NOTE", "SOUND", "OCTAVE", "DRONE LEVEL"};
static const uint8_t WK_MAX[WK_N] = {WS_NG - 1, 4, 60, 5, 127,
                                     WS_NPROG - 1, 11, 4, 4, 127,
                                     10, 4, 4, 7, 2,
                                     2, 12, 3, 5, 127};
static const uint8_t WK_MIN[WK_N] = {[WK_DOCT] = 2};
static const uint8_t WK_DEF[WK_N] = {1, 2, 0, 0, 104,
                                     0, 9, 1, 1, 96,
                                     0, 2, 0, 0, 1,
                                     0, 0, 0, 3, 100};

static struct {
    uint8_t on, page;
    uint8_t v[WK_N];
    ws_chord_t user[WS_UMAX];
    uint8_t un;
    uint32_t user_ms;            /* the last USER key: the same key again soon cycles its chord type */
    int32_t bar;                 /* the bar playing (from 0), -1 stopped */
    uint8_t half, sb, was;       /* the half playing; steps a bar (16 or 12); playing last pass */
    int16_t bpm_start;
    uint32_t elapsed, last_ms;   /* the practice timer (ms, while the transport runs) */
    uint8_t done;
    uint32_t tap[4];
    uint8_t ntap;
    char msg[24];
    uint32_t msg_until;
    uint32_t sig_top, sig_bot;
    uint8_t snd[4][2];           /* the engine / preset each track was given (reloaded only on a change) */
    uint8_t prev_proj, prev_changed;
} ws;
static project_t ws_saved __attribute__((section(".pool")));   /* the music from before WOODSHED */

static void ws_msg(const char *s)
{
    str_cpy(ws.msg, s, sizeof ws.msg);
    ws.msg_until = fm1_ms + 1400u;
}

/* ------------------------------------------------------ the music --- */
static const ws_groove_t *ws_groove(void) { return &WS_GROOVES[ws.v[WK_GROOVE] % WS_NG]; }
static uint32_t ws_prog_len(void)
{
    uint32_t p = ws.v[WK_PROG];
    return p == WS_USER ? (ws.un ? ws.un : 1u) : WS_PROGS[p].n;
}
static ws_chord_t ws_chord(int32_t bar)
{
    uint32_t p = ws.v[WK_PROG], n = ws_prog_len(), i = (uint32_t)(bar < 0 ? 0 : bar) % n;
    if (p == WS_USER)
        return ws.un ? ws.user[i] : WS_PROGS[WS_USER].c[0];
    return WS_PROGS[p].c[i];
}
static uint32_t ws_scale(void)
{
    uint32_t p = ws.v[WK_PROG];
    if (p != WS_USER)
        return WS_PROGS[p].scale;
    return ws.un && (ws.user[0].q == Q_MAJ || ws.user[0].q == Q_7) ? SC_MAJPENT : SC_MINPENT;
}
static uint32_t ws_pc(ws_chord_t c) { return (ws.v[WK_KEY] + c.off) % 12u; }
static void ws_chord_name(char *b, ws_chord_t c)
{
    str_cpy(b, NOTE_NAME[ws_pc(c)], 4);
    str_cpy(b + str_len(b), Q_SUF[c.q % Q_N], 4);
}
static uint32_t ws_hash(uint32_t x)
{
    x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; x ^= x >> 16;
    return x;
}
static int ws_gap(int32_t bar)
{
    if (bar <= 0)
        return 0;
    switch (ws.v[WK_GAP]) {
    case 1: return bar % 2 == 1;
    case 2: return bar % 4 == 3;
    case 3: return bar % 4 >= 2;
    case 4: return bar % 2 == 1 && (ws_hash((uint32_t)bar * 2654435761u) & 1u);
    default: return 0;
    }
}
static uint32_t ws_phrase(void)
{
    uint32_t f = ws.v[WK_FILL];
    if (f == 4u) {
        uint32_t n = ws_prog_len();
        return n >= 2u ? n : 4u;
    }
    return FILL_LEN[f % 5u];
}
static int ws_fill(int32_t bar)
{
    uint32_t p = ws_phrase();
    return bar >= 0 && p && ((uint32_t)bar + 1u) % p == 0u && !ws_gap(bar);
}

static void ws_lane(step_t *s, uint32_t sb, uint32_t lane, const char *pat)
{
    uint32_t i;
    for (i = 0; pat && i < sb && pat[i]; i++)
        if (pat[i] == 'x' || pat[i] == 'X') {
            s[i].hit |= (uint8_t)(1u << lane);
            if (pat[i] == 'X')
                s[i].acc |= (uint8_t)(1u << lane);
            s[i].time = ST_NOTE;
        }
}
static void ws_clear(step_t *s, uint32_t sb)
{
    uint32_t i;
    for (i = 0; i < sb; i++) {
        memset(&s[i], 0, sizeof s[i]);
        s[i].time = ST_REST;
        s[i].vel = 96;
    }
}
static void ws_drum_bar(step_t *s, int32_t bar)
{
    const ws_groove_t *g = ws_groove();
    uint32_t sb = ws.sb, l, from = g->trip ? 6u : 8u;
    ws_clear(s, sb);
    if (ws_gap(bar))
        return;
    for (l = 0; l < NLANE; l++)
        ws_lane(s, sb, l, g->lane[l]);
    if (ws_fill(bar) && ws.v[WK_GROOVE]) {             /* (METRO: no fills) */
        const char *const *f = (g->trip ? WS_FILL_T : WS_FILL_S)[(uint32_t)bar / ws_phrase() & 1u];
        uint32_t i;
        for (i = from; i < sb; i++) {                   /* the groove out of the fill's half */
            s[i].hit = s[i].acc = 0;
            s[i].time = ST_REST;
        }
        for (l = 0; l < NLANE; l++)
            if (f[l]) {
                char part[17];
                for (i = 0; i < sb; i++)
                    part[i] = i >= from ? f[l][i] : '.';
                part[sb] = 0;
                ws_lane(s, sb, l, part);
            }
    }
    if (bar > 0 && ws_fill(bar - 1) && ws.v[WK_GROOVE]) {   /* the crash after a fill (an open hat, accented) */
        s[0].hit |= (uint8_t)(1u << L_O | 1u << L_K);
        s[0].acc |= (uint8_t)(1u << L_O | 1u << L_K);
        s[0].time = ST_NOTE;
    }
}
static void ws_note(step_t *s, uint32_t n) { s->time = ST_NOTE; s->note[0] = (uint8_t)n; s->n = 1; }
static void ws_chord_at(step_t *s, const uint8_t *nt, uint32_t n)
{
    uint32_t i;
    s->time = ST_NOTE;
    for (i = 0; i < n && i < 4u; i++)
        s->note[i] = nt[i];
    s->n = (uint8_t)(n < 4u ? n : 4u);
}
static void ws_tie(step_t *s, uint32_t a, uint32_t b)   /* steps a..b-1: TIE */
{
    for (; a < b; a++)
        s[a].time = ST_TIE;
}
static uint32_t ws_bass_note(ws_chord_t c) { return 36u + ws_pc(c); }     /* C2..B2 */
static uint32_t ws_voicing(ws_chord_t c, uint8_t *nt)                     /* the keys' chord, round D4 */
{
    uint32_t i, n = 0, base = c.q == Q_5 ? 48u : 55u;
    uint32_t r = base + (ws_pc(c) + 12u - base % 12u) % 12u;
    for (i = 0; i < 4u && Q_IV[c.q][i] >= 0; i++)
        nt[n++] = (uint8_t)(r + (uint32_t)Q_IV[c.q][i]);
    return n;
}
static void ws_bass_bar(step_t *s, int32_t bar)
{
    ws_chord_t c = ws_chord(bar), nx = ws_chord(bar + 1);
    uint32_t sb = ws.sb, bs = sb / 4u, r = ws_bass_note(c), k, third = Q_IV[c.q][1] == 3 ? 3u : Q_IV[c.q][1] == 7 ? 7u : 4u;
    uint32_t nr = ws_bass_note(nx);
    ws_clear(s, sb);
    if (ws_gap(bar))
        return;
    switch (ws.v[WK_BASS]) {
    case 1:                                              /* ROOT: eighths */
        for (k = 0; k < 4u; k++) {
            ws_note(&s[k * bs], r);
            ws_note(&s[k * bs + 2u], r);
        }
        break;
    case 2:                                              /* ROOT-5: half notes */
        ws_note(&s[0], r);
        ws_tie(s, 1, 2u * bs - 1u);
        ws_note(&s[2u * bs], r + 7u);
        ws_tie(s, 2u * bs + 1u, sb - 1u);
        break;
    case 3:                                              /* OCTAVE: root, octave up */
        for (k = 0; k < 4u; k++) {
            ws_note(&s[k * bs], r);
            ws_note(&s[k * bs + 2u], r + 12u);
        }
        break;
    case 4:                                              /* WALK: root, third, fifth, a step into the next root */
        ws_note(&s[0], r);
        ws_note(&s[bs], r + third);
        ws_note(&s[2u * bs], r + 7u);
        ws_note(&s[3u * bs], nr > r ? nr - 1u : nr == r ? r + 7u - 2u : nr + 1u);
        for (k = 0; k < 4u; k++)
            ws_tie(s, k * bs + 1u, k * bs + bs - 1u);
        break;
    default:
        break;
    }
}
static void ws_keys_bar(step_t *s, int32_t bar)
{
    ws_chord_t c = ws_chord(bar);
    uint8_t nt[4];
    uint32_t sb = ws.sb, bs = sb / 4u, n = ws_voicing(c, nt), k;
    ws_clear(s, sb);
    if (ws_gap(bar))
        return;
    switch (ws.v[WK_KEYS]) {
    case 1:                                              /* PAD: the whole bar */
        ws_chord_at(&s[0], nt, n);
        ws_tie(s, 1, sb);
        break;
    case 2:                                              /* STAB: the offbeats */
        for (k = 0; k < 4u; k++)
            ws_chord_at(&s[k * bs + 2u], nt, n);
        break;
    case 3:                                              /* PULSE: eighths */
        for (k = 0; k < 4u; k++) {
            ws_chord_at(&s[k * bs], nt, n);
            ws_chord_at(&s[k * bs + 2u], nt, n);
        }
        break;
    case 4:                                              /* ARP: up the chord, every step */
        for (k = 0; k < sb; k++)
            ws_note(&s[k], nt[k % n] + (k / n % 2u ? 12u : 0u));
        break;
    default:
        break;
    }
}
/* bar `bar` into half h of T1..T3 (the half the audio ISR is not playing, or the transport stopped) */
static void ws_write(uint32_t h, int32_t bar)
{
    uint32_t o = (h & 1u) * ws.sb;
    ws_drum_bar(&trk[0].step[o], bar);
    ws_bass_bar(&trk[1].step[o], bar);
    ws_keys_bar(&trk[2].step[o], bar);
    trk[0].seq_active = trk[1].seq_active = trk[2].seq_active = 1;
}
/* a value changed while playing: the bar after this one again */
static void ws_refresh(void)
{
    if (song.playing && ws.bar >= 0)
        ws_write(ws.half ^ 1u, ws.bar + 1);
    else if (!song.playing) {
        ws_write(0, 0);
        ws_write(1, 1);
    }
}

/* --------------------------------------------------------- sounds --- */
static void ws_sound(uint32_t i, uint32_t eng, uint32_t pre)
{
    track_t *t = &trk[i];
    if (ws.snd[i][0] == eng + 1u && ws.snd[i][1] == pre)
        return;
    ws.snd[i][0] = (uint8_t)(eng + 1u);
    ws.snd[i][1] = (uint8_t)pre;
    if (t->eng_req != eng)
        set_engine_of(t, eng);
    apply_preset_to(t, pre);
}
static void ws_humanize(track_t *t)
{
    t->p[P_M1SRC] = MS_RAND; t->p[P_M1DST] = MD_TIME; t->p[P_M1AMT] = 10;
    t->p[P_M2SRC] = MS_RAND; t->p[P_M2DST] = MD_VEL; t->p[P_M2AMT] = 14;
}
static void ws_levels(void)
{
    trk[0].p[P_LEVEL] = ws.v[WK_LDRUM];
    trk[1].p[P_LEVEL] = (int16_t)(ws.v[WK_LBACK] + 8 > 127 ? 127 : ws.v[WK_LBACK] + 8);
    trk[2].p[P_LEVEL] = ws.v[WK_LBACK];
    trk[3].p[P_LEVEL] = ws.v[WK_LDRONE];
}
static void ws_drone_notes(void)
{
    uint32_t pc = ws.v[WK_DNOTE] ? ws.v[WK_DNOTE] - 1u : ws.v[WK_KEY], n = 12u * (ws.v[WK_DOCT] + 1u) + pc;
    wsi.dnote[0] = (uint8_t)n;
    wsi.dnote[1] = (uint8_t)(n + 7u);
    wsi.dn = ws.v[WK_DRONE];
    wsi.dgen++;
}
static void ws_sounds(void)
{
    static const uint8_t DS[4][2] = {{ENGI_ANALOG_ID, 5}, {ENGI_FM6, 6}, {ENGI_ANALOG_ID, 1}, {ENGI_ANALOG_ID, 11}};
    static const uint8_t KS[5] = {4, 4, 0, 0, 7};        /* FM6: PAD PAD TINE EP TINE EP PLUCK */
    uint32_t i, d = ws.v[WK_DSND] % 4u, redrone = 0;
    track_t *t;
    ws_sound(0, ENGI_DRUM, 0);
    ws_sound(1, ENGI_ANALOG_ID, 2);                      /* ANALOG SQR BASS */
    ws_sound(2, ENGI_FM6, KS[ws.v[WK_KEYS] % 5u]);
    redrone = ws.snd[3][0] != DS[d][0] + 1u || ws.snd[3][1] != DS[d][1];
    ws_sound(3, DS[d][0], DS[d][1]);
    trk[0].p[P_E0] = KIT_E[ws.v[WK_KIT] % 6u];
    ws_humanize(&trk[0]);
    t = &trk[1];
    t->p[P_SGATE] = 70;
    t = &trk[2];
    t->p[P_SGATE] = ws.v[WK_KEYS] == 4u ? 40 : 60;
    t->p[P_VOICE] = V_POLY;
    t = &trk[3];                                         /* the drone: held, no decay */
    t->p[P_VOICE] = V_POLY;
    t->p[P_ATK] = 40;
    t->p[P_SUS] = 127;
    t->p[P_REL] = 50;
    t->p[P_REV] = 30;
    for (i = 0; i < 3u; i++) {
        trk[i].p[P_SLEN] = (int16_t)(2u * ws.sb);
        trk[i].p[P_SDIV] = ws.sb == 12u ? 4 : 2;         /* 1/16, or 8T */
        trk[i].p[P_SSWING] = 0;
        trk[i].p[P_AMODE] = 0;
        trk[i].p[P_CHRD] = 0;
    }
    song.g[G_SWING] = ws.sb == 12u ? 0 : ws.v[WK_SWING];
    ws_levels();
    if (redrone)
        ws_drone_notes();
}

/* ------------------------------------------------------- transport --- */
static void ws_play(void)
{
    if (song.playing || seq_counting()) {
        transport_req = 2;
        return;
    }
    ws.bar = -1;
    ws.half = 1;
    ws.done = 0;
    ws.bpm_start = song.g[G_BPM];
    ws_write(0, 0);
    ws_write(1, 1);
    wsi.cin = ws.v[WK_CIN];
    cin_bars = wsi.cin;
    transport_req = 1;
}
/* the groove's feel changed (straight <-> 8T): the tracks' LEN / DIV, from bar 0 again if playing */
static void ws_feel(void)
{
    uint32_t sb = ws_groove()->trip ? 12u : 16u, i;
    if (sb == ws.sb)
        return;
    fm1_irq_off();
    ws.sb = (uint8_t)sb;
    for (i = 0; i < 3u; i++) {
        trk[i].p[P_SLEN] = (int16_t)(2u * sb);
        trk[i].p[P_SDIV] = sb == 12u ? 4 : 2;
    }
    song.g[G_SWING] = sb == 12u ? 0 : ws.v[WK_SWING];
    ws.bar = -1;
    ws.half = 1;
    ws_write(0, 0);
    ws_write(1, 1);
    if (song.playing)
        transport_req = 3;                               /* from the top, without stopping */
    fm1_irq_on();
}
static void ws_bar_started(void)
{
    static const uint8_t EV[5] = {1, 2, 4, 8, 16};
    uint32_t every = EV[ws.v[WK_EVERY] % 5u];
    if (ws.bar > 0 && ws.v[WK_RAMP] && (uint32_t)ws.bar % every == 0u) {
        int32_t b = song.g[G_BPM] + ws.v[WK_RAMP];
        song.g[G_BPM] = (int16_t)(b > 240 ? 240 : b);
    }
}
static void ws_poll(void)
{
    uint32_t playing = song.playing, now = fm1_ms;
    if (playing) {
        uint32_t half = trk[0].seq_idx >= ws.sb;
        if (half != ws.half) {
            ws.half = (uint8_t)half;
            ws.bar++;
            ws_bar_started();
            ws_write(half ^ 1u, ws.bar + 1);
        }
        ws.elapsed += now - ws.last_ms;
        if (TIMER_MIN[ws.v[WK_TIMER] % 8u] && !ws.done &&
            ws.elapsed >= TIMER_MIN[ws.v[WK_TIMER] % 8u] * 60000u) {
            ws.done = 1;
            transport_req = 2;
            ws_msg("TIME'S UP. NICE WORK");
        }
    } else if (ws.was && !seq_counting()) {              /* stopped: the start tempo back */
        song.g[G_BPM] = ws.bpm_start;
        ws.bar = -1;
    }
    ws.was = (uint8_t)playing;
    ws.last_ms = now;
}

/* -------------------------------------------------------- open / close --- */
static void ws_defaults(void)
{
    uint32_t i;
    for (i = 0; i < WK_N; i++)
        ws.v[i] = WK_DEF[i];
}
static void ws_enter(void)
{
    uint32_t i;
    if (wsi.on)
        return;
    if (!ws.v[WK_DOCT])
        ws_defaults();
    if (song.playing || seq_counting()) {
        fm1_irq_off();
        seq_stop();
        cin_left = 0;
        transport_req = 0;
        fm1_irq_on();
    }
    ws.prev_proj = proj_cur;
    ws.prev_changed = (uint8_t)proj_changed();
    project_capture(&ws_saved);                          /* the music now, back when WOODSHED closes */
    ui.menu = 0;
    ui.confirm = 0;
    name_close();
    layer_let_go(0);
    ui.layer = 0;
    kb_mask = 0;
    perf_mask = 0;
    kb_lock = 0;
    wsi.on = 1;                                          /* (before project_new: no autosave of what follows) */
    project_new();
    memset(ws.snd, 0, sizeof ws.snd);
    for (i = 0; i < NTRK; i++)
        memset(trk[i].step, 0, sizeof trk[i].step);
    for (i = 0; i < NTRK; i++)
        for (uint32_t k = 0; k < NSTEP; k++)
            trk[i].step[k].time = ST_REST;
    ws.sb = ws_groove()->trip ? 12u : 16u;
    ws_sounds();
    ws_refresh();
    ws_drone_notes();
    ws.bar = -1;
    ws.half = 1;
    ws.was = 0;
    ws.last_ms = fm1_ms;
    ws.sig_top = ws.sig_bot = ~0u;
    song.sel = 0;
    ws_msg("WOODSHED");
}
static void ws_leave(void)
{
    if (song.playing || seq_counting())
        transport_req = 2;
    wsi.dn = 0;
    wsi.dgen++;
    wsi.on = 0;                                          /* (the drone's voices: the load's panic ends them) */
    song.g[G_BPM] = ws.bpm_start ? ws.bpm_start : song.g[G_BPM];
    project_restore_runtime(&ws_saved);
    if (ws.prev_proj < 4u) {
        proj_cur = ws.prev_proj;
        pat_from_set(ws.prev_proj + 1u);
    }
    if (ws.prev_changed)
        proj_kept = ~autosave_sig();
    ui.force = 1;
    ui_message("SYNTH");
}

/* ----------------------------------------------------------- input --- */
static uint32_t ws_page_k(uint32_t page, uint32_t k) { return page * 5u + k; }   /* the page's value k (4: PRESETS) */
static void ws_changed(uint32_t id)
{
    switch (id) {
    case WK_GROOVE:
        ws_feel();
        ws_refresh();
        break;
    case WK_SWING:
        song.g[G_SWING] = ws.sb == 12u ? 0 : ws.v[WK_SWING];
        break;
    case WK_KIT:
        trk[0].p[P_E0] = KIT_E[ws.v[WK_KIT] % 6u];
        break;
    case WK_LDRUM: case WK_LBACK: case WK_LDRONE:
        ws_levels();
        break;
    case WK_KEYS:
        ws_sounds();
        ws_refresh();
        break;
    case WK_KEY:
        ws_refresh();
        if (!ws.v[WK_DNOTE])
            ws_drone_notes();
        break;
    case WK_DRONE: case WK_DNOTE: case WK_DOCT:
        ws_drone_notes();
        break;
    case WK_DSND:
        ws_sounds();
        ws_drone_notes();
        break;
    case WK_CIN:
        wsi.cin = ws.v[WK_CIN];
        break;
    default:
        ws_refresh();
        break;
    }
}
static void ws_turn(uint32_t id, int32_t s)
{
    int32_t v = (int32_t)ws.v[id] + s, lo = WK_MIN[id], hi = WK_MAX[id];
    if (id == WK_GROOVE || id == WK_PROG || id == WK_KEY || id == WK_DNOTE) {   /* lists that go round */
        int32_t n = hi - lo + 1;
        v = lo + ((v - lo) % n + n) % n;
    } else
        v = v < lo ? lo : v > hi ? hi : v;
    if (v == ws.v[id])
        return;
    ws.v[id] = (uint8_t)v;
    ws_changed(id);
}
static uint32_t ws_white_place(uint32_t k) { return key_black(k) ? 0xFFu : key_place(k); }
static void ws_user_key(uint32_t pc)
{
    static const uint8_t DIA[12] = {Q_MIN, Q_MAJ, Q_MIN, Q_MAJ, Q_MAJ, Q_MIN, Q_MAJ, Q_MIN, Q_MAJ, Q_MAJ, Q_MAJ, Q_MAJ};
    uint32_t off = (pc + 12u - ws.v[WK_KEY]) % 12u;
    char b[8];
    if (ws.un && ws.user[ws.un - 1u].off == off && fm1_ms - ws.user_ms < 1500u) {
        ws.user[ws.un - 1u].q = (uint8_t)((ws.user[ws.un - 1u].q + 1u) % Q_N);
    } else if (ws.un < WS_UMAX) {
        ws.user[ws.un].off = (uint8_t)off;
        ws.user[ws.un].q = DIA[off];
        ws.un++;
    } else {
        ws_msg("16 CHORDS: FULL");
        return;
    }
    ws.user_ms = fm1_ms;
    ws_chord_name(b, ws.user[ws.un - 1u]);
    ws_msg(b);
    ws_refresh();
}
static void ws_keys_in(uint32_t notes)
{
    uint32_t k;
    for (k = 0; k < 27u; k++) {
        uint32_t pc = (k + 5u) % 12u;
        if (!((notes >> k) & 1u))
            continue;
        if (ws.page == WP_DRUMS) {
            uint32_t w = ws_white_place(k);
            if (w < WS_NG && w != ws.v[WK_GROOVE]) {
                ws.v[WK_GROOVE] = (uint8_t)w;
                ws_changed(WK_GROOVE);
            }
        } else if (ws.page == WP_BACK && ws.v[WK_PROG] == WS_USER) {
            ws_user_key(pc);
        } else if (ws.page == WP_DRONE) {
            ws.v[WK_DNOTE] = (uint8_t)(pc + 1u);
            if (!ws.v[WK_DRONE])
                ws.v[WK_DRONE] = 1;
            ws_drone_notes();
        } else {
            ws.v[WK_KEY] = (uint8_t)pc;
            ws_changed(WK_KEY);
        }
    }
}
static void ws_tap(void)
{
    uint32_t now = fm1_ms, i, sum = 0;
    char b[16] = "TAP ";
    if (ws.ntap && now - ws.tap[ws.ntap - 1u] > 2000u)
        ws.ntap = 0;
    if (ws.ntap == 4u) {
        for (i = 0; i < 3u; i++)
            ws.tap[i] = ws.tap[i + 1u];
        ws.ntap = 3;
    }
    ws.tap[ws.ntap++] = now;
    if (ws.ntap < 2u) {
        ws_msg("TAP");
        return;
    }
    for (i = 1; i < ws.ntap; i++)
        sum += ws.tap[i] - ws.tap[i - 1u];
    sum /= ws.ntap - 1u;
    if (sum) {
        int32_t bpm = (int32_t)((60000u + sum / 2u) / sum);
        bpm = bpm < 40 ? 40 : bpm > 240 ? 240 : bpm;
        song.g[G_BPM] = (int16_t)bpm;
        ws.bpm_start = (int16_t)bpm;
        fmt_int(b + 4, bpm);
        ws_msg(b);
    }
}
static int ws_btn(uint32_t pressed, uint32_t b) { return (int)((pressed >> panel.btn[b]) & 1u); }
static void ws_input(uint32_t pressed, uint32_t notes)
{
    uint32_t now = fm1_ticks(), k;
    int32_t s;
    song.grid = 2;                                       /* the keys are WOODSHED's: none plays the tracks */
    song.sel = 0;
    if (btn_hold(&ui.home_t0, B_HOME, now, 1) == BT_HOLD) {
        ws_leave();
        return;
    }
    ws_poll();
    for (k = 0; k < WP_N; k++)
        if (ws_btn(pressed, WP_BTN[k]))
            ws.page = (uint8_t)k;
    if ((s = panel_enc(EN_ALGO)) != 0)
        ws.page = (uint8_t)(((int32_t)ws.page + (s > 0 ? 1 : -1) + WP_N) % WP_N);
    for (k = 0; k < 4u; k++)
        if ((s = panel_enc(EN_K1 + k)) != 0)
            ws_turn(ws_page_k(ws.page, k), s);
    if ((s = panel_enc(EN_PRESET)) != 0)
        ws_turn(ws_page_k(ws.page, 4), ws.page == WP_TRAIN ? (s > 0 ? 1 : -1) : s * 2);
    if ((s = panel_enc(EN_SELECT)) != 0) {
        int32_t b = song.g[G_BPM] + s;
        b = b < 40 ? 40 : b > 240 ? 240 : b;
        if (song.playing)
            ws.bpm_start = (int16_t)clamp(ws.bpm_start + (b - song.g[G_BPM]), 40, 240);
        else
            ws.bpm_start = (int16_t)b;
        song.g[G_BPM] = (int16_t)b;
    }
    if (ws_btn(pressed, B_PLAY))
        ws_play();
    if (ws_btn(pressed, B_REC))
        ws_tap();
    if (ws_btn(pressed, B_EDIT)) {
        if (ws.page == WP_BACK && ws.v[WK_PROG] == WS_USER) {
            ws.un = 0;
            ws_msg("CHORDS CLEARED");
            ws_refresh();
        } else if (ws.page == WP_TRAIN) {
            ws.elapsed = 0;
            ws.done = 0;
            ws_msg("TIMER RESET");
        } else if (ws.page == WP_DRONE) {
            ws.v[WK_DRONE] = ws.v[WK_DRONE] ? 0 : 1;
            ws_drone_notes();
        }
    }
    if (ws_btn(pressed, B_OCTDN) && ws.page == WP_BACK && ws.v[WK_PROG] == WS_USER && ws.un) {
        ws.un--;
        ws_msg("CHORD OUT");
        ws_refresh();
    }
    ws_keys_in(notes);
    if (ws.msg_until && (int32_t)(fm1_ms - ws.msg_until) >= 0) {
        ws.msg_until = 0;
        ws.msg[0] = 0;
    }
}

/* ------------------------------------------------------------ LEDs --- */
static void ws_leds(void)
{
    uint8_t nl[FM1_NCOL] = {0}, nd[FM1_NCOL] = {0};
    uint32_t k, c, keys = 0;
    led_put(nl, panel.btn[WP_BTN[ws.page % WP_N]], 1);
    if (ws.msg_until && ws.msg[0] == 'T' && ws.msg[1] == 'A')
        led_put(nl, panel.btn[B_REC], 1);                /* (a tap) */
    if (ws.page == WP_DRUMS) {
        for (k = 0; k < 27u; k++)
            if (ws_white_place(k) == ws.v[WK_GROOVE])
                keys |= 1u << k;
    } else if (ws.page == WP_DRONE) {
        uint32_t pc = ws.v[WK_DNOTE] ? ws.v[WK_DNOTE] - 1u : ws.v[WK_KEY];
        for (k = 0; ws.v[WK_DRONE] && k < 27u; k++)
            if ((k + 5u) % 12u == pc || (ws.v[WK_DRONE] == 2u && (k + 5u) % 12u == (pc + 7u) % 12u))
                keys |= 1u << k;
    } else {                                             /* the chord playing (stopped: the first) */
        ws_chord_t ch = ws_chord(ws.bar < 0 ? 0 : ws.bar);
        uint32_t i, pc = ws_pc(ch);
        for (k = 0; k < 27u; k++)
            for (i = 0; i < 4u && Q_IV[ch.q][i] >= 0; i++)
                if ((k + 5u) % 12u == (pc + (uint32_t)Q_IV[ch.q][i]) % 12u)
                    keys |= 1u << k;
    }
    for (k = 0; k < 27u; k++) {
        led_put(nl, 14u + k, (int)((keys >> k) & 1u));
        led_put(nd, 14u + k, 1);
    }
    for (k = 0; k < NB; k++)
        led_put(nd, panel.btn[k], 1);
    if (song.playing || seq_counting())
        led_clear(nd, panel.btn[B_PLAY]);
    if ((song.playing && (trk[0].seq_idx % ws.sb) < ws.sb / 8u) ||
        (seq_counting() && cin_pos < click_beat_len() / 4u))   /* green on the bar's first beat, each count-in beat */
        nl[LED_PLAY_GREEN >> 3] |= (uint8_t)(1u << (LED_PLAY_GREEN & 7u));
    else if (song.playing && (trk[0].seq_idx % (ws.sb / 4u)) == 0u)
        nl[LED_PLAY_GREEN >> 3] |= (uint8_t)(1u << (LED_PLAY_GREEN & 7u));
    fm1_led_dim_level(0);
    for (c = 0; c < FM1_NCOL; c++) {
        fm1_led_dim[c] = (uint8_t)(nd[c] & ~nl[c]);
        fm1_led_breath[c] = 0;
        fm1_led_mid[c] = 0;
        fm1_led[c] = nl[c];
    }
}

/* ---------------------------------------------------------- screen --- */
static void ws_val(uint32_t id, char *b)
{
    uint32_t v = ws.v[id];
    b[0] = 0;
    switch (id) {
    case WK_GROOVE: str_cpy(b, WS_GROOVES[v % WS_NG].name, 12); break;
    case WK_FILL: str_cpy(b, N_FILL[v % 5u], 12); break;
    case WK_KIT: str_cpy(b, N_KIT[v % 6u], 12); break;
    case WK_PROG: str_cpy(b, WS_PROGS[v % WS_NPROG].name, 12); break;
    case WK_KEY: str_cpy(b, NOTE_NAME[v % 12u], 12); break;
    case WK_BASS: str_cpy(b, N_BASS[v % 5u], 12); break;
    case WK_KEYS: str_cpy(b, N_KEYS[v % 5u], 12); break;
    case WK_EVERY: str_cpy(b, N_EVERY[v % 5u], 12); break;
    case WK_GAP: str_cpy(b, N_GAP[v % 5u], 12); break;
    case WK_TIMER: str_cpy(b, N_TIMER[v % 8u], 12); break;
    case WK_CIN: str_cpy(b, N_CIN[v % 3u], 12); break;
    case WK_DRONE: str_cpy(b, N_DRONE[v % 3u], 12); break;
    case WK_DNOTE: str_cpy(b, v ? NOTE_NAME[(v - 1u) % 12u] : "KEY", 12); break;
    case WK_DSND: str_cpy(b, N_DSND[v % 4u], 12); break;
    case WK_RAMP:
        if (!v) { str_cpy(b, "OFF", 12); break; }
        b[0] = '+'; fmt_int(b + 1, (int32_t)v);
        break;
    case WK_SWING:
        if (ws.sb == 12u) { str_cpy(b, "8T", 12); break; }
        fmt_int(b, (int32_t)v); str_cpy(b + str_len(b), "%", 2);
        break;
    default: fmt_int(b, (int32_t)v); break;
    }
}
static void ws_mmss(char *b, uint32_t ms)
{
    uint32_t s = ms / 1000u, m = s / 60u;
    s %= 60u;
    b[0] = (char)('0' + m / 10u % 10u); b[1] = (char)('0' + m % 10u); b[2] = ':';
    b[3] = (char)('0' + s / 10u); b[4] = (char)('0' + s % 10u); b[5] = 0;
}
static int32_t ws_beat(void)                             /* 0..3 the beat playing, -1 stopped */
{
    if (seq_counting())
        return (int32_t)((uint32_t)(cin_total - cin_left) % 4u);
    if (!song.playing || ws.bar < 0)
        return -1;
    return (int32_t)((trk[0].seq_idx % ws.sb) / (ws.sb / 4u));
}
static const char *ws_status(void)
{
    if (ws.msg_until && ws.msg[0])
        return ws.msg;
    if (seq_counting())
        return "COUNT-IN";
    if (ws.done)
        return "TIME'S UP";
    if (!song.playing)
        return "STOPPED";
    if (ws_gap(ws.bar))
        return "GAP: KEEP TIME";
    return ws_fill(ws.bar) ? "FILL" : "PLAYING";
}

/* the fretboard: frets 0..12, the six strings high E on top; the scale's notes dots, the chord's tones in the theme
 * colour, the key's root the accent */
static void ws_fretboard(int32_t x0, int32_t y0, ws_chord_t ch)
{
    static const uint8_t OPEN[6] = {4, 11, 7, 2, 9, 4};   /* high E B G D A low E */
    uint32_t mask = SC_MASK[ws_scale()], key = ws.v[WK_KEY], cpc = ws_pc(ch), s, f, i;
    const int32_t fw = 17, sh = 6, nx = x0 + 9;          /* nx: the nut */
    for (f = 1; f <= 12u; f++)
        cv_rect(nx + (int32_t)f * fw, y0, 1, 5 * sh + 1, f == 12u ? T_MID : T_LINE);
    cv_rect(nx - 1, y0, 2, 5 * sh + 1, T_TEXT);
    for (s = 0; s < 6u; s++)
        cv_rect(x0, y0 + (int32_t)s * sh, nx - x0 + 12 * fw, 1, T_DIM);
    for (f = 3; f <= 12u; f += 2u) {                     /* the inlays: 3 5 7 9, 12 */
        if (f == 11u) f = 12u;
        cv_rrect(nx + (int32_t)f * fw - fw / 2 - 1, y0 + 5 * sh + 5, 3, 3, 1, T_MID, T_BG);
    }
    for (s = 0; s < 6u; s++)
        for (f = 0; f <= 12u; f++) {
            uint32_t pc = (OPEN[s] + f) % 12u, rel = (pc + 12u - key) % 12u, tone = 0;
            int32_t cx = f ? nx + (int32_t)f * fw - fw / 2 : x0 + 3, cy = y0 + (int32_t)s * sh;
            for (i = 0; i < 4u && Q_IV[ch.q][i] >= 0; i++)
                tone |= pc == (cpc + (uint32_t)Q_IV[ch.q][i]) % 12u;
            if (!((mask >> rel) & 1u) && !tone)
                continue;
            if (rel == 0u)
                cv_rrect(cx - 3, cy - 3, 6, 6, 3, T_ACCENT, T_BG);
            else if (tone)
                cv_rrect(cx - 3, cy - 3, 6, 6, 3, T_THEME, T_BG);
            else
                cv_rrect(cx - 2, cy - 2, 5, 5, 2, T_MID, T_BG);
        }
}
static void ws_draw_view(int32_t y0)
{
    int32_t beat = ws_beat();
    ws_chord_t ch = ws_chord(ws.bar < 0 ? 0 : ws.bar);
    char b[24];
    uint32_t i;
    if (ws.page == WP_DRUMS) {                           /* the groove's grid (this bar as it will play) */
        step_t s[16];
        static const uint8_t ROW[4] = {1u << L_K, 1u << L_S, 1u << L_H | 1u << L_O,
                                       1u << L_C | 1u << L_T | 1u << L_R | 1u << L_B};
        static const char *const RN[4] = {"KICK", "SNARE", "HATS", "PERC"};
        uint32_t sb = ws.sb, cw = sb == 12u ? 14u : 10u, r;
        int32_t gx = 56;
        ws_drum_bar(s, ws.bar < 0 ? 0 : ws.bar);
        for (r = 0; r < 4u; r++) {
            int32_t y = y0 + (int32_t)r * 11;
            cv_text(8, y + CAP_IN(S, 9), &AF_S, RN[r], T_MID);
            for (i = 0; i < sb; i++) {
                int on = (s[i].hit & ROW[r]) != 0, acc = (s[i].acc & ROW[r]) != 0;
                int hot = beat >= 0 && (int32_t)(i / (sb / 4u)) == beat;
                uint16_t c = on ? (acc ? T_ACCENT : T_THEME) : hot ? T_RAISE : T_SURF;
                cv_rrect(gx + (int32_t)(i * (cw + 1u)) + (int32_t)(i / (sb / 4u)) * 2, y, (int32_t)cw, 9, 2, c, T_BG);
            }
        }
    } else if (ws.page == WP_BACK) {                     /* the progression, the chord playing lit */
        uint32_t n = ws_prog_len(), cur = ws.bar < 0 ? 0u : (uint32_t)ws.bar % n, per = n > 8u ? (n + 1u) / 2u : n;
        int32_t cw = per ? (224 - (int32_t)(per - 1u) * 3) / (int32_t)per : 224;
        if (cw > 52) cw = 52;
        for (i = 0; i < n; i++) {
            int32_t x = 8 + (int32_t)(i % per) * (cw + 3), y = y0 + (int32_t)(i / per) * 22;
            int on = i == cur;
            ws_chord_t c = ws_chord((int32_t)i);
            ws_chord_name(b, c);
            if (ws.v[WK_PROG] == WS_USER && !ws.un)
                str_cpy(b, "-", 4);
            cv_rrect(x, y, cw, 19, 5, on ? T_SEL : T_SURF, T_BG);
            cv_text_in(x, y + CAP_IN(S, 19), cw, &AF_S, b, on ? T_INK : T_TEXT, on ? T_SEL : T_SURF);
        }
        str_cpy(b, "SCALE: ", 24);
        str_cpy(b + str_len(b), NOTE_NAME[ws.v[WK_KEY] % 12u], 4);
        str_cpy(b + str_len(b), " ", 2);
        str_cpy(b + str_len(b), SC_NAME[ws_scale()], 14);
        cv_text(8, y0 + (n > 8u ? 44 : 24), &AF_S, b, T_MID);

    } else {                                             /* TRAINER, DRONE: the scale on the neck */
        ws_fretboard(10, y0 + 4, ch);
    }
}
static void ws_draw_top(void)
{
    char b[24];
    int32_t beat = ws_beat(), i, x;
    ws_chord_t ch = ws_chord(ws.bar < 0 ? 0 : ws.bar);
    cv_begin(240, 120, T_BG);
    for (i = 0; i < WP_N; i++) {                         /* the pages */
        int on = i == ws.page;
        cv_rrect(i * 60 + 2, 2, 56, 18, 6, on ? T_SEL : T_SURF, T_BG);
        cv_text_in(i * 60 + 2, 2 + CAP_IN(S, 18), 56, &AF_S, WP_NAME[i], on ? T_INK : T_MID, on ? T_SEL : T_SURF);
    }
    fmt_int(b, song.g[G_BPM]);                           /* the tempo */
    x = cv_text(8, 24, &AF_L, b, T_TEXT);
    cv_text(x + 4, 28, &AF_S, "BPM", T_MID);
    if (ws.v[WK_RAMP] && song.playing && song.g[G_BPM] != ws.bpm_start) {
        str_cpy(b, "FROM ", 8);
        fmt_int(b + 5, ws.bpm_start);
        cv_text(x + 4, 42, &AF_S, b, T_DIM);
    }
    ws_chord_name(b, ch);                                /* the chord, the bar */
    if (ws.v[WK_PROG] == WS_USER && !ws.un)
        str_cpy(b, "-", 4);
    cv_text_r(232, 22, &AF_M, b, ws_gap(ws.bar) ? T_DIM : T_THEME, T_BG);
    if (ws.bar >= 0) {
        str_cpy(b, "BAR ", 8);
        fmt_int(b + 4, ws.bar % (int32_t)ws_prog_len() + 1);
        str_cpy(b + str_len(b), "/", 2);
        fmt_int(b + str_len(b), (int32_t)ws_prog_len());
    } else
        str_cpy(b, "READY", 8);
    cv_text_r(232, 42, &AF_S, b, T_MID, T_BG);
    for (i = 0; i < 4; i++) {                            /* the beats */
        int on = i == beat;
        uint16_t c = on ? (seq_counting() ? T_REC : i == 0 ? T_ACCENT : T_THEME) : T_SURF;
        cv_rrect(8 + i * 18, 60, 14, 8, 3, c, T_BG);
    }
    {   /* the status, the timer */
        const char *st = ws_status();
        uint32_t lim = TIMER_MIN[ws.v[WK_TIMER] % 8u] * 60000u;
        cv_text(84, 56, &AF_S, st, (ws_gap(ws.bar) && song.playing) || seq_counting() ? T_WARN : T_TEXT);
        ws_mmss(b, lim ? (ws.elapsed < lim ? lim - ws.elapsed : 0u) : ws.elapsed);
        cv_text_r(232, 56, &AF_S, b, lim ? T_TEXT : T_MID, T_BG);
    }
    ws_draw_view(76);
    cv_blit(0, 0);
}
static void ws_draw_bottom(void)
{
    char b[24];
    uint32_t k, p = ws.page;
    cv_begin(240, 120, T_BG);
    for (k = 0; k < 4u; k++) {                           /* KNOB 1..4 */
        uint32_t id = ws_page_k(p, k);
        int32_t x = 2 + (int32_t)k * 59;
        cv_rrect(x, 2, 57, 48, 7, T_SURF, T_BG);
        cv_text_in(x, 6, 57, &AF_S, WK_LABEL[id], T_MID, T_SURF);
        ws_val(id, b);
        if (text_w(&AF_M, b) <= 53)                      /* a long value: the small face, whole */
            cv_text_in(x, 24, 57, &AF_M, b, T_TEXT, T_SURF);
        else {
            char fit[16];
            text_fit(fit, sizeof fit, b, &AF_S, 55);
            cv_text_in(x, 27, 57, &AF_S, fit, T_TEXT, T_SURF);
        }
    }
    {   /* PRESETS: the fifth */
        uint32_t id = ws_page_k(p, 4);
        cv_rrect(4, 56, 232, 24, 7, T_RAISE, T_BG);
        cv_text(12, 56 + CAP_IN(S, 24), &AF_S, "PRESETS", T_MID);
        cv_text(70, 56 + CAP_IN(S, 24), &AF_S, WK_LABEL[id], T_TEXT);
        ws_val(id, b);
        cv_text_r(228, 56 + CAP_IN(S, 24), &AF_S, b, T_THEME, T_RAISE);
    }
    if (p == WP_BACK && ws.v[WK_PROG] == WS_USER)
        cv_text_in(0, 86, 240, &AF_S, "KEYS ADD   EDIT CLEAR   OCT- UNDO", T_THEME, T_BG);
    else if (p == WP_DRUMS)
        cv_text_in(0, 86, 240, &AF_S, "WHITE KEYS PICK THE GROOVE   REC TAP", T_MID, T_BG);
    else if (p == WP_DRONE)
        cv_text_in(0, 86, 240, &AF_S, "KEYS SET THE NOTE   EDIT ON / OFF", T_MID, T_BG);
    else
        cv_text_in(0, 86, 240, &AF_S, p == WP_TRAIN ? "KEYS SET THE KEY   EDIT TIMER RESET" :
                   "KEYS SET THE KEY   REC TAP   SELECT BPM", T_MID, T_BG);
    cv_text_in(0, 102, 240, &AF_S, song.playing || seq_counting() ? "PLAY STOP   HOLD HOME: SYNTH" :
               "PLAY START   HOLD HOME: SYNTH", T_DIM, T_BG);
    cv_blit(0, 120);
}
static void ws_draw(void)
{
    uint32_t top, bot, k;
    top = ws_hash((uint32_t)song.g[G_BPM] * 7u + (uint32_t)ws.page * 131u + (uint32_t)(ws.bar + 1) * 977u +
                  (uint32_t)(ws_beat() + 1) * 31u + (uint32_t)seq_counting() * 3u + (uint32_t)song.playing * 5u +
                  str_hash(11u, ws_status()) + (ws.elapsed / 1000u) * 13u + ws.un * 101u + ws.done);
    for (k = 0; k < WK_N; k++)
        top = ws_hash(top + ws.v[k]);
    for (k = 0; k < ws.un; k++)
        top = ws_hash(top + ws.user[k].off * 16u + ws.user[k].q);
    bot = ws_hash((uint32_t)ws.page * 3u + (uint32_t)song.playing + (uint32_t)seq_counting() * 2u);
    for (k = 0; k < 5u; k++)
        bot = ws_hash(bot + ws.v[ws_page_k(ws.page, k)] + (ws.sb == 12u ? 999u : 0u));
    if (ui.force) {
        ws.sig_top = ws.sig_bot = ~0u;
        ui.force = 0;
    }
    if (top != ws.sig_top) {
        ws.sig_top = top;
        ws_draw_top();
    }
    if (bot != ws.sig_bot) {
        ws.sig_bot = bot;
        ws_draw_bottom();
    }
    lcd_sync();
}
