# WOODSHED for the M-VAVE FM-1

[![License: GPL-3.0-only](https://img.shields.io/badge/license-GPL--3.0--only-blue.svg)](LICENSE)

WOODSHED is a guitar practice mode for the FM-1, built on [Felucca](https://github.com/hugelton/Felucca) by
Leo Kuroshita (Hügelton Instruments). It turns the $60 pocket synth into a practice partner that sits next to your
amp: it plays drums, backing chords and a drone for you to play over, and it has tools to tighten your timing.

> **Beta: not tested on FM-1 hardware yet. Install at your own risk.** This is an unofficial modification. Please
> report problems here, not to the Felucca project. M-VAVE's own updater takes you back to the official firmware.

## Features

**Drums**
- 14 grooves: Metronome, Rock, Halftime, Funk, Metal, Nu-metal, Disco, Reggae, Shuffle, 12/8, Ambient, Punk,
  Pop punk, D-beat
- Fills every 2, 4 or 8 bars, or at the end of the progression, with a crash on the bar after
- Adjustable swing, 6 drum kits and a light humanize
- A white key picks a groove

**Backing tracks in any key**
- 9 progressions: Rock, Vamp, Dorian, 12-Bar Blues, Minor Blues, Pop, Spanish, Power chords, and your own
- Build your own from the keys, up to 16 chords: major, minor, 7, m7 or power chord
- 5 bass styles (Root, Root-5th, Octave, Walking, off) and 5 keys styles (Pad, Stab, Pulse, Arpeggio, off)
- The key LEDs light the notes of the chord that's playing

**Trainer**
- **Tempo ramp:** a set number of BPM faster every few bars, then back to your starting tempo when you stop
- **Gap bars:** the band drops out and you keep time until it comes back in
- **Practice timer:** 5 to 60 minutes, and it stops for you when time's up
- **Count-in:** one or two bars of clicks before it starts
- **Scale on screen:** a 12-fret neck with the root and the current chord's notes highlighted

**Drone**
- A sustained root, or root plus fifth, in any key and octave
- Sine, Organ, Pad or Strings sounds
- Keeps playing with the transport stopped

**More**
- One page per button: DRUMS (FX), BACKING (SCL), TRAINER (ENV), DRONE (LFO)
- Tap tempo on REC, and the tempo is always on the SELECT knob
- Sends MIDI clock over USB so a DAW stays locked to the drums
- The full Felucca synth is still there: hold HOME to switch to it, and press GLO + HOME to come back

The full control reference is in [docs/WOODSHED.md](docs/WOODSHED.md).

## Build

- **FM-1 firmware:** `./build.sh`. It needs the JieLi toolchain; see [BUILDING.md](BUILDING.md).
- **Browser version:** `web/emu/build_clang.sh`. It needs plain clang (LLVM 15 or later) and makes `build/emu`.
- **Host simulator:** `tests/woodshed_sim.c` runs a scripted session and saves screens and WAVs. The build command is
  at the top of the file.

## Credits and license

GPL-3.0-only, as Felucca. Felucca's own README is in [README_FELUCCA.md](README_FELUCCA.md). Felucca uses
[Felucca-Engines](https://github.com/hugelton/Felucca-Engines) (MIT) and
[felucca-bsp](https://github.com/hugelton/felucca-bsp) (MPL-2.0).
