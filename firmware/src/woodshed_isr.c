/* SPDX-License-Identifier: GPL-3.0-only
 * WOODSHED, a guitar practice mode for Felucca: the audio ISR's side (included by seq.c, before events_block).
 * The UI side is woodshed.c (included at the end of project.c). While WOODSHED is on it owns the panel and the four
 * tracks: T1 drums, T2 bass, T3 keys / pad, T4 the drone. The sequencer plays T1..T3 as usual; WOODSHED writes their
 * steps one bar ahead (woodshed.c ws_poll). Here, per block:
 *   - the drone: T4's held notes follow what the UI asked for (wsi.dgen bumps on every change)
 *   - MIDI clock out over USB (24 PPQN, Start / Stop) while the transport runs on the internal clock, so a DAW (or
 *     anything that follows USB MIDI clock) stays locked to the drums. The FM-1's TRS jack is MIDI IN only. */
#ifndef WS_BOOT
#define WS_BOOT 0                /* 1: WOODSHED opens at power-on (src/felucca.c, web/emu/felucca_web.c); host tests 0 */
#endif
#define WS_DRONE_TRK 3u
typedef struct {
    volatile uint8_t on;         /* WOODSHED owns the panel and the tracks */
    volatile uint8_t cin;        /* count-in bars when PLAY starts (0, 1, 2): seq.c events_block, ui.c rp_apply */
    volatile uint8_t dn, dnote[2];   /* the drone notes the UI wants (dn of them) */
    volatile uint8_t dgen;       /* bumped by the UI after writing dn / dnote (or a new drone sound) */
    uint8_t dseen;               /* the ISR's copy of dgen */
    uint8_t pn, pnote[2];        /* the drone notes sounding */
    uint8_t clk_run;             /* MIDI clock: Start sent, the transport running */
    uint32_t clk_acc;            /* samples x 24 into the current clock pulse */
} ws_isr_t;
static ws_isr_t wsi;

static void ws_midi_rt(uint32_t status) { (void)midi_out_try(0x0Fu | status << 8); }   /* USB-MIDI CIN F: one byte */

static __attribute__((noinline)) void ws_block(uint32_t n)
{
    uint32_t i;
    track_t *t = &trk[WS_DRONE_TRK];
    if (wsi.dgen != wsi.dseen) {                 /* the drone: off what sounds, on what is wanted */
        wsi.dseen = wsi.dgen;
        for (i = 0; i < wsi.pn; i++)
            trk_note_off(t, wsi.pnote[i]);
        wsi.pn = 0;
        for (i = 0; wsi.on && i < wsi.dn && i < 2u; i++) {
            wsi.pnote[i] = wsi.dnote[i];
            trk_note_on(t, wsi.pnote[i], 100);
            wsi.pn = (uint8_t)(i + 1u);
        }
    }
    if (!wsi.on || song.g[G_CLOCK]) {            /* the clock: WOODSHED only, never echoing an external one */
        wsi.clk_run = 0;
        return;
    }
    if (song.playing && !wsi.clk_run) {          /* Start, then the first pulse with step 0 */
        wsi.clk_run = 1;
        wsi.clk_acc = 0;
        ws_midi_rt(0xFAu);
        ws_midi_rt(0xF8u);
    } else if (song.playing) {
        uint32_t beat = beat_samples();
        wsi.clk_acc += n * 24u;
        while (wsi.clk_acc >= beat) {
            wsi.clk_acc -= beat;
            ws_midi_rt(0xF8u);
        }
    } else if (wsi.clk_run) {
        wsi.clk_run = 0;
        ws_midi_rt(0xFCu);
    }
}

/* the UI side (woodshed.c) */
static void ws_input(uint32_t pressed, uint32_t notes);
static void ws_draw(void);
static void ws_leds(void);
static void ws_enter(void);
