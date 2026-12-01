# WOODSHED

A guitar practice mode for the M-VAVE FM-1, built on [Felucca](https://github.com/hugelton/Felucca)
by Leo Kuroshita (Hügelton Instruments). It gives you drums to play over, a chord progression with bass and keys,
a trainer (tempo ramp, gap bars, a practice timer, the scale on a fretboard) and a drone for tuning by ear and modal
practice. The whole Felucca synth is still there: hold **HOME** to get to it, and press **GLO + HOME** to come back.

> Beta. Tested on an FM-1 with the newer UC25HQ80 flash. Install it from the
> [web installer](https://donkthelonk.github.io/woodshed-fm1/).

## Pages

| Button | Page | KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 | PRESETS |
| --- | --- | --- | --- | --- | --- | --- |
| FX | DRUMS | GROOVE | FILL (OFF, 2, 4, 8 bars, END of the progression) | SWING | KIT | drum level |
| SCL | BACKING | PROG | KEY | BASS (OFF, ROOT, ROOT-5, OCTAVE, WALK) | KEYS (OFF, PAD, STAB, PULSE, ARP) | backing level |
| ENV | TRAINER | RAMP (+BPM) | EVERY (1 to 16 bars) | GAP (1 in 2, 1 in 4, 2 in 4, random) | TIMER (5 to 60 min) | COUNT-IN |
| LFO | DRONE | DRONE (OFF, ROOT, ROOT+5) | NOTE (the KEY, or C to B) | SOUND (SINE, ORGAN, PAD, STRINGS) | OCTAVE | drone level |

**ALGORITHM** also steps through the pages.

- **Grooves:** METRO, ROCK, HALFTIME, FUNK, METAL, NUMETAL, DISCO, REGGAE (one drop), SHUFFLE, 12/8, AMBIENT,
  PUNK, POP PUNK, D-BEAT.
  Each groove has fills, a crash on the bar after a fill, and a light humanize.
- **Progressions:** ROCK (i bVII bVI bVII), VAMP (one chord), DORIAN (i7 IV7), 12 BAR, MIN 12 (minor blues),
  POP (I V vi IV), SPANISH (i bVII bVI V), POWER (power chords), USER (up to 16 chords from the keys).

## Controls

- **PLAY:** starts and stops. With COUNT-IN on, you hear a bar or two of clicks first. Stopping puts back the tempo
  you started at.
- **SELECT:** sets the BPM. **REC:** tap tempo.
- **Keys**
  - DRUMS: a white key picks a groove.
  - BACKING and TRAINER: a key sets the KEY.
  - DRONE: a key sets the drone note.
  - BACKING with PROG set to USER: each key adds a chord built on that note. Press the same key again within
    1.5 s to cycle the chord type (m, 7, m7, 5, major). EDIT clears the chords and OCT- removes the last one.
- **EDIT:** on TRAINER it resets the timer; on DRONE it turns the drone on or off.
- **The screen:** shows the bar and chord that are playing, the progression, and the drum grid. On TRAINER and DRONE
  it shows the scale on a 12-fret neck. The key's root is in the accent colour and the current chord's tones in the
  theme colour.
- **The key LEDs:** light the tones of the chord that's playing.
- **MIDI clock out over USB:** 24 PPQN with Start and Stop, so a DAW can follow the drums. The FM-1's TRS jack is
  MIDI in only, so it can't send clock to pedals.

## How it works

WOODSHED owns the panel and the four tracks while it's on:

| Track | Engine | Plays |
| --- | --- | --- |
| T1 | DRUM | the groove |
| T2 | ANALOG | the bass |
| T3 | FM6 | the keys |
| T4 | ANALOG or FM6 | the drone, as held notes |

T1 to T3 each run two bars of steps as two halves. While one half plays, WOODSHED writes the next bar into the
other, so every bar can be different: the chord, a fill, a gap, the crash. Felucca's sequencer and engines are
unchanged. When you leave WOODSHED, the music you had before comes back.

Source: `firmware/src/woodshed.c` (UI and music) and `firmware/src/woodshed_isr.c` (drone and MIDI clock in the
audio ISR). The changes to Felucca are the hooks in `seq.c`, `ui.c`, `ui_input.c`, `ui_draw.c` and `project.c`.

## Build and test

- `./build.sh`: the FM-1 package. It needs the JieLi toolchain; see BUILDING.md.
- `web/emu/build_clang.sh`: the browser build with plain clang. Emscripten isn't needed.
- `tests/woodshed_sim.c`: the whole firmware on the host, run through a scripted session. It saves screens and WAVs
  to `build/woodshed`, and `tests/woodshed_sim.py` turns the screens into PNGs.
- `web/emu/woodshed_emu_test.mjs`: the browser build in Node.

GPL-3.0, as Felucca.
