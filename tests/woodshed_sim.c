/* SPDX-License-Identifier: GPL-3.0-only */
/* WOODSHED on the host: web/emu/felucca_web.c (the whole firmware against a simulated FM-1) built natively, driven
 * through a scripted session; screens as PPM (tests/woodshed_sim.py makes PNGs), the audio as WAV, and checks.
 *   cc -O2 -w -Ibuild/gen -Ifirmware/src -Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 \
 *      -o build/host/woodshed_sim tests/woodshed_sim.c -lm
 *   build/host/woodshed_sim OUTDIR */
#include "../web/emu/felucca_web.c"

static const char *outdir = "build/woodshed";
static FILE *wav;
static uint32_t wav_frames;
static int fails;

static void check(int ok, const char *what)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    fails += !ok;
}
static void render(double ms)
{
    uint32_t n = (uint32_t)(ms * 44.1 + 0.5), k, i;
    for (k = 0; k < n; k += 128u) {
        uint32_t m = n - k < 128u ? n - k : 128u;
        web_render(m);
        for (i = 0; wav && i < m; i++) {
            float l = out_l[i] * 32767.0f, r = out_r[i] * 32767.0f;
            int16_t s[2] = {(int16_t)(l > 32767 ? 32767 : l < -32768 ? -32768 : l),
                            (int16_t)(r > 32767 ? 32767 : r < -32768 ? -32768 : r)};
            fwrite(s, sizeof s, 1, wav);
            wav_frames++;
        }
    }
}
static void wav_open(const char *name)
{
    char p[256];
    snprintf(p, sizeof p, "%s/%s", outdir, name);
    wav = fopen(p, "wb");
    wav_frames = 0;
    fseek(wav, 44, SEEK_SET);
}
static void wav_close(void)
{
    uint32_t v, sr = 44100, br = 44100 * 4;
    uint16_t a = 1, ch = 2, ba = 4, bits = 16;
    fseek(wav, 0, SEEK_SET);
    fwrite("RIFF", 1, 4, wav); v = 36 + wav_frames * 4; fwrite(&v, 4, 1, wav);
    fwrite("WAVEfmt ", 1, 8, wav); v = 16; fwrite(&v, 4, 1, wav);
    fwrite(&a, 2, 1, wav); fwrite(&ch, 2, 1, wav); fwrite(&sr, 4, 1, wav); fwrite(&br, 4, 1, wav);
    fwrite(&ba, 2, 1, wav); fwrite(&bits, 2, 1, wav);
    fwrite("data", 1, 4, wav); v = wav_frames * 4; fwrite(&v, 4, 1, wav);
    fclose(wav);
    wav = 0;
}
static void shot(const char *name)
{
    char p[256];
    uint32_t i;
    FILE *f;
    render(40);                                          /* (a frame drawn) */
    snprintf(p, sizeof p, "%s/%s.ppm", outdir, name);
    f = fopen(p, "wb");
    fprintf(f, "P6\n240 240\n255\n");
    for (i = 0; i < 240u * 240u; i++) {
        uint16_t c = (uint16_t)(web_fb[i] >> 8 | web_fb[i] << 8);   /* (the panel's byte order) */
        uint8_t rgb[3] = {(uint8_t)((c >> 11) << 3), (uint8_t)(((c >> 5) & 63u) << 2), (uint8_t)((c & 31u) << 3)};
        fwrite(rgb, 3, 1, f);
    }
    fclose(f);
}
static void press(uint32_t b) { web_buttons(1u << b); render(40); web_buttons(0); render(40); }
static void hold(uint32_t b, double ms) { web_buttons(1u << b); render(ms); web_buttons(0); render(40); }
static void turn(uint32_t role, int32_t n) { web_enc(role, n); render(30); }
static void key(uint32_t k) { web_keys(1u << k); render(40); web_keys(0); render(40); }
static uint32_t lit_keys(void) { return led_keys(fm1_led); }

int main(int argc, char **argv)
{
    uint32_t i, hits;
    if (argc > 1)
        outdir = argv[1];
    web_nor_erase();
    web_boot();
    render(800);
    check(wsi.on, "WOODSHED opens at power-on");
    check(trk[0].eng_req == ENGI_DRUM && trk[1].eng_req == 0 && trk[2].eng_req == ENGI_FM6, "tracks: DRUM, ANALOG, FM6");
    check(trk[0].p[P_SLEN] == 32 && trk[0].p[P_SDIV] == 2, "T1 plays 2 bars of 1/16 (double buffer)");
    shot("01_drums_stopped");

    /* ROCK at 100 BPM, a bar of count-in */
    turn(EN_SELECT, -20);
    check(song.g[G_BPM] == 100, "SELECT sets the BPM");
    wav_open("woodshed_demo.wav");
    press(B_PLAY);
    render(300);
    check(seq_counting(), "PLAY: the count-in first");
    shot("02_countin");
    render(2400);
    check(song.playing, "then the transport runs");
    hits = 0;
    for (i = 0; i < 16; i++)
        hits += (trk[0].step[i].hit != 0) + (trk[0].step[16 + i].hit != 0) * 32u;
    check(hits % 32u >= 8 && hits / 32u >= 8, "the groove is written into both halves");
    render(2000);
    shot("03_drums_playing");
    /* BACKING: the 12 BAR in A, WALK bass, STAB keys */
    press(B_SCL);
    turn(EN_K1, 3);
    check(ws.v[WK_PROG] == 3, "PROG 12 BAR");
    turn(EN_K3, 3);
    turn(EN_K4, 1);
    render(2500);
    shot("04_backing_12bar");
    {
        int notes = 0;
        for (i = 0; i < 32; i++)
            notes += trk[1].step[i].time == ST_NOTE;
        check(notes >= 4, "the bass is written");
    }
    {   /* the keys LEDs light the chord playing */
        uint32_t k = lit_keys();
        check(k != 0, "keys LEDs: the chord's tones");
    }
    render(6000);
    check(ws.bar >= 4, "bars count on");
    shot("05_backing_later");
    /* shuffle groove: 8T, LEN 24 */
    press(B_FX);
    turn(EN_K1, 7);
    check(ws.v[WK_GROOVE] == 8 && ws.sb == 12 && trk[0].p[P_SLEN] == 24 && trk[0].p[P_SDIV] == 4, "SHUFFLE: 8T, 2 x 12 steps");
    render(5000);
    shot("06_shuffle");
    /* TRAINER: RAMP +5 every 1 bar, GAP 1 IN 4 */
    press(B_ENV);
    turn(EN_K1, 5);
    turn(EN_K2, -2);
    turn(EN_K3, 2);
    {
        int16_t b0 = song.g[G_BPM];
        render(4500);
        check(song.g[G_BPM] > b0, "RAMP: the tempo climbs");
    }
    shot("07_trainer");
    {
        int seen = 0;
        for (i = 0; i < 60 && !seen; i++) {
            render(100);
            seen = ws_gap(ws.bar);
        }
        check(seen, "GAP: a silent bar comes");
        shot("08_gap");
    }
    press(B_PLAY);
    render(300);
    check(!song.playing && song.g[G_BPM] == ws.bpm_start, "STOP: the start tempo back");
    wav_close();

    /* DRONE: A, ROOT+5, ORGAN */
    press(B_LFO);
    turn(EN_K1, 2);
    turn(EN_K3, 1);
    wav_open("woodshed_drone.wav");
    render(1500);
    check(wsi.pn == 2, "DRONE: two notes held, transport stopped");
    shot("09_drone");
    key(7);                                               /* (C4) */
    render(800);
    check(ws.v[WK_DNOTE] == 1 && wsi.pnote[0] % 12u == 0u, "a key moves the drone");
    wav_close();

    /* USER progression from the keys */
    press(B_SCL);
    turn(EN_K1, 5);                                       /* 12 BAR -> USER */
    check(ws.v[WK_PROG] == WS_USER, "PROG USER");
    key(4);                                               /* A3: Am */
    render(1600);
    key(2);                                               /* G3 */
    render(1600);
    key(0);                                               /* F3 */
    render(100);
    key(0);                                               /* F again soon: Fm */
    render(1600);
    key(9);                                               /* D4 */
    check(ws.un == 4 && ws.user[2].q == Q_MIN, "USER: 4 chords, the same key again: the next chord type");
    shot("10_user_prog");
    press(B_OCTDN);
    check(ws.un == 3, "OCT-: the last chord out");

    /* MIDI clock out over USB: Start, 24 a quarter, Stop (a host attached: usb.config) */
    {
        uint32_t fa = 0, f8 = 0, fc = 0, other = 0, k;
        double t;
        usb.config = 1;
        song.g[G_BPM] = 120;
        press(B_PLAY);
        for (t = 0; t < 4000 && !fa; t += 3) {            /* (through the count-in) */
            render(3);
            while (mo_r != mo_w) {
                uint32_t pk = midi_out_q[mo_r++ % MQ], st = pk >> 8 & 0xFFu;
                fa += st == 0xFAu;
            }
        }
        for (k = 0; k < 2000; k += 3) {                   /* 2 s at 120 BPM: 4 beats, 96 pulses */
            render(3);
            while (mo_r != mo_w) {
                uint32_t pk = midi_out_q[mo_r++ % MQ], st = pk >> 8 & 0xFFu;
                f8 += st == 0xF8u;
                other += st != 0xF8u;
            }
        }
        press(B_PLAY);
        render(100);
        while (mo_r != mo_w) {
            uint32_t pk = midi_out_q[mo_r++ % MQ], st = pk >> 8 & 0xFFu;
            fc += st == 0xFCu;
        }
        printf("      clock: Start %u, %u pulses in 2 s, Stop %u\n", fa, f8, fc);
        check(fa == 1 && f8 >= 94 && f8 <= 98 && fc == 1 && !other, "MIDI clock out: Start, 24 PPQN, Stop");
        usb.config = 0;
    }

    /* tap tempo */
    for (i = 0; i < 4; i++) {
        press(B_REC);
        render(500 - 80);
    }
    check(song.g[G_BPM] >= 115 && song.g[G_BPM] <= 125, "REC: tap tempo ~120");

    /* leave: the synth as it was */
    hold(B_HOME, 900);
    render(200);
    check(!wsi.on && trk[0].eng_req != ENGI_DRUM, "HOME held: the synth back");
    shot("11_synth");
    /* GLO + HOME: back in */
    web_buttons(1u << B_GLO);
    render(400);
    web_buttons(1u << B_GLO | 1u << B_HOME);
    render(60);
    web_buttons(0);
    render(300);
    check(wsi.on, "GLO + HOME: WOODSHED again");
    press(B_ENV);
    shot("12_trainer_fretboard");
    printf("%s\n", fails ? "FAILED" : "all passed");
    return fails != 0;
}
