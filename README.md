# hdslave Echelon

> **Work in progress: Phase 1, the sound prototype.** The engine, its tests and its costs. No screen page, no
> sequencer and no desktop build yet. **Not yet run on the MPC Sample or the SP-16**, and not yet judged by ear.

**An eight-oscillator paraphonic synthesizer as a CLAP plug-in for the Akai MPC Sample (and, later, the SP-16 and
desktops).** It is modelled on the signal flow of Eowave's Quadrantid Swarm: eight oscillators of one model played
as a stack (Mono) or as eight notes (Chord), a percussion voice, two filters, one VCA, a Drone latch, and a spring
reverb whose return feeds back into the mixer. Hosts list it as **hdslave Echelon** (id `com.hdslave.echelon`,
version 0.1.0). The hardware's name appears only in this README; the plug-in's names, presets and texts are its own.
Echelon is not made or endorsed by Eowave and contains none of its code or artwork.

The full list of synths and drum machines is [hdslave Synths & Drum Machines](https://github.com/hdslave/hdslave-Synths-and-Drum-Machines).

## Donate

If you'd like to support the work on these plug-ins, you can donate at [ko-fi.com/hdslave](https://ko-fi.com/hdslave).

## hdslave plug-in license

You may use these plug-ins to make, perform, record and sell music, including paid client work, without royalties or credit to hdslave. You may share complete, unchanged official releases for free with their notices intact. Selling the software, including it in a paid product or subscription, or distributing a modified version requires prior written permission from hdslave. Third-party components keep their own licenses. [Full plug-in license](LICENSE.txt).

## Signal flow

```
Model (Organ, Reed, Metal, Noise) ×8 ──► Osc Level ─┐
                                                    ├─► Mixer Drive ─► F1 (LP/HP) ─► F2 (LP) ─► VCA ─┬─► dry ─┐
Percussion (thump + click/noise) ──► Perc Level ────┤                                               │        ├─► Output ─► limiter
                                                    │       Spring Return ◄── spring (mono sum) ◄───┴─► wet ─┘
                                                    └───────────────────────┘ (bounded loop)
VCA gain = max (amplitude envelope, percussion gate): a Perc hit sounds on its own with the oscillators shut.
```

The spring sits after the VCA and returns into the mixer ahead of the filters, as the manual's signal-flow diagram
draws it (its prose gives the other order; the plan follows the diagram).

## What Phase 1 plays

- **Models.** Four of the eight are built: **Organ** (sines, folded with anti-aliasing), **Reed** (a pair of
  triangles 7 cents apart, folded), **Metal** (FM from one shared modulator at √2 of the root) and **Noise** (a 7-bit
  shift register clocked at 127 times the note's frequency, so it is pitched, with a short delay mixed in). Strings,
  Drone, Chiptune and Grain are listed with "(soon)" and play Organ, to the bit, until Phase 2.
- **Character** is each model's own control, and its text says which: Fold (Organ, Reed), FM Depth (Metal), Short
  Delay (Noise). A host reads the texts again when Model changes.
- **Mono** plays the eight oscillators as one stack. **Spread** opens it: the first 15 % of the knob spreads unison
  into ±30 cents of beating, the rest moves the eight on to the model's ratios (Organ's harmonics 1–8, inharmonic
  sets for the others). Glide, a 16-key last-note stack, and a re-pressed key restarts the envelope.
- **Chord** gives each held note one oscillator, up to eight. A ninth takes a released slot first, then the oldest
  held one, with a 3 ms fade. Spread plays no part in Chord (its value is kept for Mono). **Chord Retrig** Single
  restarts the shared envelope only from silence; Multi on every note.
- **Env Mode** AD, AR or **Drone** (decision D1). In Mono, choosing Drone arms a latch: the next note latches the
  voice open, later notes retune it (and strike the percussion) without a new attack, and note-offs do nothing. The
  latch lets go on a Play Mode or Env Mode change (the dry voice releases, the spring rings on), on a choke of its
  key, on CC 120 or a host sound-off, and on a preset or state load. CC 123 (All Notes Off) leaves it. Choosing Drone
  with a key held latches that key at once. In Chord, Drone behaves as AR.
- **Key plates** (decision D2) exist in the engine and its tests; the host cannot press them until the pages come
  (Phase 3). Each press latches or lets go of one key at the root plus its **Step Pitch**, held like a played note;
  the first latch switches Play Mode to Chord and reports it; a preset load, a mode change or a sound-off clears them;
  a latched key follows its Step Pitch live.
- **Percussion**: a pitched thump with a falling pitch, and a click and noise transient, blended by **Perc Tone**,
  pitched by **Perc Pitch** from the note, with its own **Perc Decay**.
- **Filters**: F1 a 12 dB state-variable low or high pass, F2 a 12 dB low pass, resonance up to a Q of 50. Key Track,
  Env to F1 (±7 octaves), LFO to F2 (±5 octaves) and the mod wheel (F1, up to an octave).
- **LFO**: eight shapes (Sine, Triangle, Ramps, S&H, Smooth, Walk, **Step CV**, which walks the eight Step Pitch
  values), free 0.02–40 Hz or synced to the host's beats (8 bars to 1/32, triplets), with Slew; to Pitch, F2,
  Spread and Character. Envelope to F1, Character and Spread.
- **Spring**: a dispersive loop (37 ms, ten stretched allpasses for the chirp, damping by **Spring Tone**, soft
  asymmetric saturation, decay to −60 dB in **Spring Decay**), two taps for **Spring Width**, **Spring Mix**, and
  **Spring Return** into the mixer. Spring Ping (an impulse into the tank) is in the engine for the pages.
- **Steps** (eight Pitch, Gate Type and Velocity) are stored and saved; Step CV and the key plates read the pitches.
  The sequencer that plays them is Phase 2.
- **MIDI**: notes from the CLAP and MIDI dialects, pitch bend ±2 semitones, the mod wheel, CC 120, 121 and 123.
- **Presets**: Init, Folded Stack, Metal Rhythm, Reed Chord, Step CV Sweep, Spring Drone, Noise Comb.

A check against the manual and a recorded demo of the hardware (2026-12-09) found four places where Phase 1
departs from it, and Phase 2 changes them: on the inharmonic models Spread will set one interval between
neighbouring oscillators; the filters and the Spring Return will be able to sustain a tone of their own; Drone will
hold the VCA open while the envelope keeps moving Filter 1; the percussion's pitch will fall further and slower.

## Documented and inferred

From the manual ([Quadrantid Swarm User Manual v2, printed pages 3–7](https://www.rawvoltage.wien/pdf-attachments/swarm%20manual%20online%20v2.pdf#page=2)):
the eight models, their waveforms (Organ sines; Reed eight pairs, the second slightly detuned; Metal sines with a
ninth modulating them; Noise digital pitched noise) and their Character functions, Mono Spread (harmonic on Organ
and Strings, inharmonic on the others), the separate percussion source and its decay, the filter pair, the AD and AR
envelope, the eight touch keys, the spring with its return, the step controls, and the signal-flow diagram (the
panel agrees with it: VCA OUT feeds the spring's input). The manual's envelope has no Drone mode: there a drone is
a patch that holds the VCA open with a constant voltage.

Inferred or chosen for the prototype (none of these is from the hardware): Drone as an Env Mode that latches the
envelope; Reed's waveform (triangles; the manual gives none) and every fold curve; the Spread tables and its
±30-cent beating zone; Metal's √2 modulator and index; Noise's 127-step register clocked at 127 × the
note's pitch, and its 0.25–12 ms comb (feedback 0.78); the percussion's waveform; the filters (state-variable, 12 dB,
Q up to 50) and every range (cutoff 20 Hz–20 kHz, Attack 0.5 ms–10 s, Release 5 ms–20 s, Perc Decay 10 ms–2 s,
Spring Decay 0.3–8 s, Spring Tone 1–12 kHz, Glide 5 ms–2 s); the spring's topology and lengths; the mixer drive;
the output limiter (unity to −1.9 dBFS, then a soft clip to 0 dBFS); Chord's level (0.62 / √notes).

## Deliberate choices

- **The Return is bounded.** Spring Return is scaled so that the loop through the mixer, both filters, the VCA and
  the tank stays under 0.8 at its worst: every part's highest gain multiplied (the drive's small-signal gain, both
  filters' resonant peaks, the tank's peak). Feedback therefore always dies away, whatever the knobs. The bound
  assumes both resonant peaks land on one of the tank's resonances, so at high Resonance the Return becomes small:
  in the tests, a held patch at full Resonance still died away with the Return gain raised tenfold. How strong the
  Return should be there is for the ear (it may want a gentler bound).
- **CC 123 releases MIDI notes only**; the Drone latch and the key plates stay (the plan: they end by their own
  Release or a sound-off path). CC 120, a choke of every key and a host sound-off fade everything out in 1.5 ms and
  clear the spring.
- **From rest, levels jump.** After 4,096 silent frames (the spring cleared), Osc Level, Perc Level, Spring Mix,
  Spring Return and Output take a new value at once instead of ramping, so settings sent with a note from silence
  are in place for it.

## Levels (measured, not judged)

Every model at the same knob setting is not the same loudness, and the difference follows Character. RMS of a held
note (C2, C3, C4, C5 averaged), Spread 0, spring off, 1–3 s:

| Character | Organ | Reed | Metal | Noise |
|---|---|---|---|---|
| 0 | −8.6 dB | −13.4 dB | −8.6 dB | −14.3 dB |
| 0.15 (Init) | −13.5 dB | −10.6 dB | −8.6 dB | −18.2 dB |
| 0.5 | −17.6 dB | −12.8 dB | −8.6 dB | −19.0 dB |

The folds lose level as they rise; FM keeps it. No single trim levels them, so the model trims are left at 1 until
the owner decides how level should follow Character. In Chord, eight notes play about 7 dB louder than a Mono stack
of the same model (Organ at Init: −14.4 against −22.0 dB over 0.5–1.5 s). The presets as played in the previews
differ by about 10 LU: Reed Chord −17.0, Folded Stack −19.2, Spring Drone −22.9 and Metal Rhythm −27.1 LUFS, Metal
Rhythm's hits peaking 26 dB over its loudness.

## Previews

`../Previews/Echelon/` (on the author's machine): a folded stack, a Metal rhythm from a scripted pattern with
Perc-only hits, an eight-note chord, and a spring-fed drone, as `.wav` and `.m4a`, each matched to −25.2 LUFS with
peaks at or under −1 dBFS. Its README lists what each plays. They are rendered by `make render` (`tests/render.cpp`)
and have not been listened to by the agent that made them.

## Cost

**MPC Sample** (`tools/bench.sh`: callgrind, 48 kHz, 128-frame blocks; a block is about 4.8 M cycles of one
1.8 GHz Cortex-A55). Hot modes: every part busy, both resonances high, Spring Return 0.7, every modulation moving, a
retrigger every quarter second; Mono with all eight oscillators, Chord with eight notes held.

| Mode | Instructions a block | Share at 1 IPC |
|---|---|---|
| hot Organ, Mono / Chord | 118,169 / 130,660 | 2.5 % / 2.7 % |
| hot Reed, Mono / Chord | 123,111 / 136,330 | 2.6 % / 2.8 % |
| hot Metal, Mono / Chord | 102,256 / 115,536 | 2.1 % / 2.4 % |
| hot Noise, Mono / Chord | **156,942** / 136,023 | **3.3 %** / 2.8 % |
| typical (an Organ line at Init) | 117,699 | 2.5 % |
| stopped | 5,614 | 0.1 % |

**SP-16** (`tools/bench-sp16.sh`: guest instructions under qemu-arm as a Cortex-A9, 44.1 kHz, 64-frame callbacks;
a callback is about 1.445 M cycles of the 996 MHz A9). Guest instructions are not cycles: soft-float libm, cache
misses and stalls are not counted, so the share at one instruction a cycle is a floor.

| Mode | Average a callback | Largest | Share (average / largest) |
|---|---|---|---|
| hot Organ, Mono / Chord | 83,492 / 88,461 | 88,540 / 94,191 | 5.8 / 6.1 %, 6.1 / 6.5 % |
| hot Reed, Mono / Chord | 86,532 / 92,072 | 92,619 / 97,080 | 6.0 / 6.4 %, 6.4 / 6.7 % |
| hot Metal, Mono / Chord | 66,604 / 71,990 | 71,236 / 77,200 | 4.6 / 5.0 %, 4.9 / 5.3 % |
| hot Noise, Mono / Chord | 90,800 / 78,059 | **147,056** / 84,467 | 6.3 / 5.4 %, **10.2** / 5.8 % |
| typical | 83,245 | 87,855 | 5.8 %, 6.1 % |
| stopped | 3,495 | 3,524 | 0.2 % |

The first callback, where a patch's values all arrive at once, is counted apart: 86k–167k in the playing modes
(11.5 % at most).

**The strands (decision D5, still open).** `tests/strands.cpp` draws the eight strands of the planned pages over the
whole page, in three tiers, each including the one before. It is a stand-in for measuring, not the page: plain
anti-aliased strands folded by Character; plus a halo; plus folds travelling every frame, a hue per strand and three
light pulses on each. Per frame:

| Tier | MPC, 320 × 218 (callgrind, instructions) | SP-16, 780 × 285 (qemu, guest instructions, average / largest) |
|---|---|---|
| clear the chamber only | 55,221 | 170,735 / 170,735 |
| plain strands | 455,526 | 1,191,284 / 1,473,126 |
| with a halo | 607,037 | 1,412,084 / 1,693,926 |
| kinetic | 706,186 | 1,655,118 / 1,979,616 |

The family's MPC pages cost 70k–560k instructions a frame. On the SP-16 a kinetic frame is about 1.15 times one audio
callback's whole budget at one instruction a cycle, drawn beside the audio on the same cores. Which tier each device
runs, and how often, is the owner's choice.

## Building and testing

`./build.sh` builds `build/Echelon.clap` in the `melodee-builder` image (Colima VM `melodee`) and runs `make test`:

- `tests/unit.cpp`: the engine on its own: the Drone latch, the key plates, Chord's slots, the Perc-only VCA,
  Spring Ping, the fallback models.
- `tests/host.cpp`: the built plug-in loaded from its file and played as hdslaveOS plays it: parameters and their
  texts, no hardware names, state and presets, block sizes 1/37/64/128/4096 alike, same-frame notes and on-on-off,
  the host's silence storm, loads taken whole or not at all, settings sent with a note, the bounded spring, Width,
  pitch at 44.1/48/96 kHz, the tail.
- `tests/fingerprint.cpp`: 54 scenarios hashed to the bit against `tests/fingerprint.txt`; each block-size twin must
  match its 128-frame scenario.

`./build.sh sanitize` runs them under AddressSanitizer and UBSan. `make sp16 sp16-test` in `sp16-toolchain:gcc11-egl`
builds the ARMv7-A object (`build/Echelon-sp16.clap`, glibc 2.13 symbols) and runs the host tests on it under
qemu-arm. Each of five deliberately broken builds (the Drone gate, CC 123 clearing the plates, no rest snap, ramps
restarted per segment, a tripled Return) fails at least one test or fingerprint scenario.

## Install

Not staged. Once released, the MPC build goes to `Melodee/Plugins/hdslave/hdslave Echelon.clap` on the card. The
SP-16 build is for measurement only until it has a page.
