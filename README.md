# hdslave Echelon

> **Work in progress: Phase 2 begun.** 0.2.0 is Phase 1's sound prototype with the four lineage changes (below). No
> screen page, no sequencer, four of the eight models and no desktop build yet. **Not yet run on the MPC Sample or the
> SP-16**, and not yet judged by ear.

**An eight-oscillator paraphonic synthesizer as a CLAP plug-in for the Akai MPC Sample (and, later, the SP-16 and
desktops).** It is modelled on the signal flow of Eowave's Quadrantid Swarm: eight oscillators of one model played
as a stack (Mono) or as eight notes (Chord), a percussion voice, two filters, one VCA, a Drone latch, and a spring
reverb whose return feeds back into the mixer. Hosts list it as **hdslave Echelon** (id `com.hdslave.echelon`,
version 0.2.0). The hardware's name appears only in this README; the plug-in's names, presets and texts are its own.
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
                                                    └───────────────────────┘ (dies away up to 75 %; past it the loop
                                                                               may run away, held by a limiter)
VCA gain = max (amplitude envelope, percussion gate): a Perc hit sounds on its own with the oscillators shut.
```

The spring sits after the VCA and returns into the mixer ahead of the filters, as the manual's signal-flow diagram
draws it (its prose gives the other order; the plan follows the diagram).

## What it plays (0.2.0)

- **Models.** Four of the eight are built: **Organ** (sines, folded with anti-aliasing), **Reed** (a pair of
  triangles 7 cents apart, folded), **Metal** (FM from one shared modulator at √2 of the root) and **Noise** (a 7-bit
  shift register clocked at 127 times the note's frequency, so it is pitched, with a short delay mixed in). Strings,
  Drone, Chiptune and Grain are listed with "(soon)" and play Organ's sound until Phase 2; in Mono, Drone, Chiptune
  and Grain already take Spread as an interval, as their own models will (at Spread 0 they match Organ to the bit).
- **Character** is each model's own control, and its text says which: Fold (Organ, Reed), FM Depth (Metal), Short
  Delay (Noise). A host reads the texts again when Model changes.
- **Mono** plays the eight oscillators as one stack. **Spread** opens it. On Organ and Strings (harmonic, as the
  manual has it) the first 15 % of the knob spreads unison into ±30 cents of beating and the rest moves the eight on
  to harmonics 1–8; its text is a percentage. On the other six it sets **one interval between neighbouring
  oscillators**, 0–12 semitones (oscillator k at the root × 2^(k × interval / 12)), and reads in semitones ("7.06 st";
  typing "7.06 st" or "42 %" both work). Oscillators that would pass 0.45 × the sample rate are held there, as
  Phase 1 held its ratios. Glide, a 16-key last-note stack, and a re-pressed key restarts the envelope.
- **Chord** gives each held note one oscillator, up to eight. A ninth takes a released slot first, then the oldest
  held one, with a 3 ms fade. Spread plays no part in Chord (its value is kept for Mono). **Chord Retrig** Single
  restarts the shared envelope only from silence; Multi on every note.
- **Env Mode** AD, AR or **Drone** (decision D1). In Mono, choosing Drone arms a latch: the next note latches the
  voice open, later notes retune it and note-offs do nothing. The latch holds the VCA at the latching note's level;
  the envelope runs on as AD, so each new note starts it again (moving F1, Character and Spread through their Env
  routes) and strikes the percussion, and the level stays the latch's. The
  latch lets go on a Play Mode or Env Mode change (the dry voice releases, the spring rings on), on a choke of its
  key, on CC 120 or a host sound-off, and on a preset or state load. CC 123 (All Notes Off) leaves it. Choosing Drone
  with a key held latches that key at once. In Chord, Drone behaves as AR.
- **Key plates** (decision D2) exist in the engine and its tests; the host cannot press them until the pages come
  (Phase 3). Each press latches or lets go of one key at the root plus its **Step Pitch**, held like a played note;
  the first latch switches Play Mode to Chord and reports it; a preset load, a mode change or a sound-off clears them;
  a latched key follows its Step Pitch live.
- **Percussion**: a pitched thump whose pitch starts at ten times its note and falls back to it, the excess
  shrinking with a 40 ms time constant (2.7 times every 40 ms), and a click and noise transient, blended by
  **Perc Tone**, pitched by **Perc Pitch** from the note, with its own **Perc Decay**.
- **Filters**: F1 a 12 dB state-variable low or high pass, F2 a 12 dB low pass. Up to 80 % of Resonance as in
  Phase 1 (to a Q of 50); past it the filter saturates more and more and its damping falls below zero, so from about
  87 % it holds a tone of its own at its cutoff (within −18 to +5 cents from 60 Hz to 15 kHz), with nothing playing
  into it, at about the same level whatever the cutoff. Key Track, Env to F1 (±7 octaves), LFO to F2 (±5 octaves)
  and the mod wheel (F1, up to an octave).
- **LFO**: eight shapes (Sine, Triangle, Ramps, S&H, Smooth, Walk, **Step CV**, which walks the eight Step Pitch
  values), free 0.02–40 Hz or synced to the host's beats (8 bars to 1/32, triplets), with Slew; to Pitch, F2,
  Spread and Character. Envelope to F1, Character and Spread.
- **Spring**: a dispersive loop (37 ms, ten stretched allpasses for the chirp, damping by **Spring Tone**, soft
  asymmetric saturation, decay to −60 dB in **Spring Decay**), two taps for **Spring Width**, **Spring Mix**, and
  **Spring Return** into the mixer. Up to 75 % the loop always dies away (Phase 1's bound). Past it the Return rises
  toward a loop gain over unity, and near the top the loop runs away and holds a tone, kept at a set level by a
  limiter on the return (see "Deliberate choices"). Spring Ping (an impulse into the tank) is in the engine for the
  pages.
- **Steps** (eight Pitch, Gate Type and Velocity) are stored and saved; Step CV and the key plates read the pitches.
  The sequencer that plays them is Phase 2.
- **MIDI**: notes from the CLAP and MIDI dialects, pitch bend ±2 semitones, the mod wheel, CC 120, 121 and 123.
- **Presets**: Init, Folded Stack, Metal Rhythm, Reed Chord, Step CV Sweep, Spring Drone, Noise Comb.

### The lineage changes (0.2.0)

A check against the manual and a recorded demo of the hardware (2026-12-09, `../Plans/echelon-lineage-check.md`)
found four places where Phase 1 departed from it. 0.2.0 changes them, and recreates three of the demo's patches to
compare by measurement (the previews' 05–07; the numbers are in the lineage check):

| | Change | The demo, measured | Echelon 0.2.0, measured |
|---|---|---|---|
| L1 | Spread as one interval between neighbours (not Organ, Strings) | Patch 5: eight partials 1.503 × apart (7.06 st) | 1.5035 × (7.06 st); every ratio within 34 cents of the demo's |
| L2 | Filters that self-oscillate; a Return that can pass unity | Patches 5, 7: a 241.5 Hz tone, ~85 % of the power, steady to ±0.5 dB, unmoved by retunes | 239.5–240.6 Hz across three retunes, 85–92 %, ±0.17 dB |
| L3 | Drone holds the VCA; the envelope runs on | A drone is a patch holding the VCA open; the envelope, pre-patched to F1, keeps running (manual) | A new note leaves the level within 3 % and moves F1 |
| L4 | A deeper, slower percussion fall | Patch 9: the excess over its pitch shrinks about 2.7 × every 40 ms; 10 dB down at 150 ms | 2.69 × every 40 ms; 8.6 dB down from +25 to +155 ms (Perc Decay 0.85, a 0.9 s fall to −60 dB) |

Where they still differ: patch 5's partials each have a component at twice their frequency, at about the same level,
which none of 0.2.0's models makes (a saw or an asymmetric fold would; Strings is Phase 2); the tone's odd harmonics
are weaker (third −20 dB against −13, fifth −42 against −29); and the stack under it must be quiet (Osc Level 0.15)
for the tone to stay put, or it pulls the tone toward the stack's harmonics.

## Documented and inferred

From the manual ([Quadrantid Swarm User Manual v2, printed pages 3–7](https://www.rawvoltage.wien/pdf-attachments/swarm%20manual%20online%20v2.pdf#page=2)):
the eight models, their waveforms (Organ sines; Reed eight pairs, the second slightly detuned; Metal sines with a
ninth modulating them; Noise digital pitched noise) and their Character functions, Mono Spread (harmonic on Organ
and Strings, inharmonic on the others), the separate percussion source and its decay, the filter pair, the AD and AR
envelope, the eight touch keys, the spring with its return, the step controls, and the signal-flow diagram (the
panel agrees with it: VCA OUT feeds the spring's input). The manual's envelope has no Drone mode: there a drone is
a patch that holds the VCA open with a constant voltage, and the envelope, pre-patched to F1, keeps running (L3).

Measured from the demo (`../Plans/echelon-lineage-check.md`; the audio was not kept): patch 5's constant 7.06-semitone
interval between partials (L1); patches 5 and 7's steady 241.5 Hz tone (L2); patch 9's percussion fall, about 2.7
times every 40 ms and 10 dB down at 150 ms (L4); and that the demo's patches run 0.9–6.9 dB louder while a
self-sustaining tone sounds than while it does not, which sets the levels of L2's tones.

Inferred or chosen for the prototype (none of these is from the hardware): Drone as an Env Mode that latches the
envelope; Reed's waveform (triangles; the manual gives none) and every fold curve; the Spread tables and its
±30-cent beating zone; Metal's √2 modulator and index; Noise's 127-step register clocked at 127 × the
note's pitch, and its 0.25–12 ms comb (feedback 0.78); the percussion's waveform; the filters (state-variable, 12 dB,
Q up to 50) and every range (cutoff 20 Hz–20 kHz, Attack 0.5 ms–10 s, Release 5 ms–20 s, Perc Decay 10 ms–2 s,
Spring Decay 0.3–8 s, Spring Tone 1–12 kHz, Glide 5 ms–2 s); the spring's topology and lengths; the mixer drive;
the output limiter (unity to −1.9 dBFS, then a soft clip to 0 dBFS); Chord's level (0.62 / √notes). In 0.2.0: the
interval's range (0–12 semitones) and which models take it (all but Organ and Strings; one patch showed it, on a
model that cannot be told); that the 241.5 Hz tone is a filter or the loop sustaining itself (one oscillator held at
a pot-set pitch fits the audio too); the saturating filter (a damping that grows with the square of the band-pass
state, a Van der Pol oscillator) and where it starts (80 %); the return's limiter and its levels; the percussion's
start at ten times its pitch (the demo's kicks start at 340–470 Hz over a key near 40 Hz).

## Deliberate choices

- **The Return is bounded up to 75 %.** There Spring Return is scaled as in Phase 1, so that the loop through the
  mixer, both filters, the VCA and the tank stays under 0.8 at its worst: every part's highest gain multiplied (the
  drive's small-signal gain, both filters' resonant peaks, the tank's peak). Feedback always dies away, and 0.2.0
  plays Phase 1's Return to the bit up to 75 %. Past it the gain moves, with the square of the way, to 1.3 times the
  loop with the filters at their passband gain and the tank at its mean gain, so near the top the loop passes unity
  in the passband and sooner at a resonant peak. A limiter on the return, in only past 75 %, holds a runaway tone:
  its knee and ceiling are divided by the most the drive and the filters can amplify, so a loop running away at a
  resonant peak holds no louder than one in the passband (at the VCA). Measured as the demo was: with Init's spring a
  runaway raises a held note 2.5 dB (0.9–6.9 dB in the demo). The limit is on the loop, so a wetter, longer spring
  raises it more: about 8 dB with Spring Mix and Decay at 0.5, about 12 dB with Decay at 1.0. With both cutoffs at the
  top a loop can run away near 20 kHz (about 2 dB under the note it rose from with Init's spring); a gentler or
  band-limited return is for the ear.
- **The self-oscillating filters' level** is set the same way: alone, the tone sits 2–4 dB over Init's held note
  (unit test: 0.9–6.9 dB), whatever the cutoff.
- **Oscillators past 0.45 × the rate are held there**, so at a wide interval and a high note several stack just under
  the Nyquist frequency (Noise: its register then runs at its cap of 32 steps a sample, which is why hot Noise in Mono
  costs more). Whether they should fall silent instead is open.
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
the owner decides how level should follow Character. The table is the same in 0.2.0: at Spread 0 every model plays
as before. In Chord, eight notes play about 7 dB louder than a Mono stack of the same model (Organ at Init: −14.4
against −22.0 dB over 0.5–1.5 s). The previews as played differ by about 12 LU: Interval Stack −15.0, Stack Under a
Filter Tone −16.7, Reed Chord −17.0, Folded Stack −19.3, Spring Drone −22.0, Metal Rhythm −26.1 LUFS (its hits
peaking 23.8 dB over its loudness), Kicks −14.0.

## Previews

`../Previews/Echelon/` (on the author's machine): a folded stack, a Metal rhythm from a scripted pattern with
Perc-only hits, an eight-note chord, a spring-fed drone, and three of the demo's patches recreated (an interval
stack, a held stack under a self-oscillating filter's tone, kicks), as `.wav` and `.m4a`, each matched to −24.8 LUFS
with peaks at or under −1 dBFS. 0.1.0's four are kept in `0.1.0/` beside them. Its README lists what each plays.
They are rendered by `make render` (`tests/render.cpp`) and have not been listened to by the agent that made them.

## Cost

**MPC Sample** (`tools/bench.sh`: callgrind, 48 kHz, 128-frame blocks; a block is about 4.8 M cycles of one
1.8 GHz Cortex-A55). Hot modes: every part busy, both resonances high, Spring Return 0.7, every modulation moving, a
retrigger every quarter second; Mono with all eight oscillators, Chord with eight notes held.

| Mode | Instructions a block | Share at 1 IPC |
|---|---|---|
| hot Organ, Mono / Chord | 122,025 / 134,713 | 2.5 % / 2.8 % |
| hot Reed, Mono / Chord | 120,925 / 140,393 | 2.5 % / 2.9 % |
| hot Metal, Mono / Chord | 103,034 / 119,593 | 2.1 % / 2.5 % |
| hot Noise, Mono / Chord | **243,942** / 140,057 | **5.1 %** / 2.9 % |
| feedback: the hot modes with both resonances and Spring Return at 100 % | 103,034–**248,617** | 2.2–**5.2 %** |
| typical (an Organ line at Init) | 121,477 | 2.5 % |
| stopped | 6,090 | 0.1 % |

0.2.0 costs 2–4 % more than 0.1.0 in most modes (the latch's own envelope, the percussion's fall, the interval's
pitches). Hot Noise in Mono costs 55 % more: at full Spread the interval puts the upper oscillators 4–7 octaves over
the root, where Noise's register runs at its cap. Past 80 % Resonance each filter takes a divide a sample.

**SP-16** (`tools/bench-sp16.sh`: guest instructions under qemu-arm as a Cortex-A9, 44.1 kHz, 64-frame callbacks;
a callback is about 1.445 M cycles of the 996 MHz A9). Guest instructions are not cycles: soft-float libm, cache
misses and stalls are not counted, so the share at one instruction a cycle is a floor.

| Mode | Average a callback | Largest | Share (average / largest) |
|---|---|---|---|
| hot Organ, Mono / Chord | 86,257 / 91,450 | 91,394 / 97,093 | 6.0 / 6.3 %, 6.3 / 6.7 % |
| hot Reed, Mono / Chord | 87,118 / 95,065 | 91,999 / 100,163 | 6.0 / 6.6 %, 6.4 / 6.9 % |
| hot Metal, Mono / Chord | 69,038 / 74,985 | 73,599 / 80,039 | 4.8 / 5.2 %, 5.1 / 5.5 % |
| hot Noise, Mono / Chord | 135,675 / 81,023 | **164,762** / 87,653 | 9.4 / 5.6 %, **11.4** / 6.1 % |
| feedback: Organ Chord, Reed Chord, Noise Mono | 94,458 / 98,150 / 138,765 | 99,600 / 103,147 / **168,236** | 6.5 / 6.8 / 9.6 %, 6.9 / 7.1 / **11.6** % |
| typical | 85,982 | 90,681 | 6.0 %, 6.3 % |
| stopped | 3,767 | 3,796 | 0.3 % |

The first callback, where a patch's values all arrive at once, is counted apart: 89k–186k in the playing modes
(12.9 % at most).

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

- `tests/unit.cpp`: the engine on its own: the Drone latch and its hold, the key plates, Chord's slots, the
  Perc-only VCA, Spring Ping, the fallback models, Spread's interval, the filters' own tone (pitch, level, rest),
  the runaway's level and the limiter's start, the percussion's fall.
- `tests/host.cpp`: the built plug-in loaded from its file and played as hdslaveOS plays it: parameters and their
  texts (Spread's "st" and "%"), no hardware names, state and presets, block sizes 1/37/64/128/4096 alike, same-frame
  notes and on-on-off, the host's silence storm, loads taken whole or not at all, settings sent with a note, the
  feedback (dies away up to 75 %, runs away and holds past it, silent after CC 120), Width, pitch at 44.1/48/96 kHz,
  the tail.
- `tests/fingerprint.cpp`: 64 scenarios hashed to the bit against `tests/fingerprint.txt`; each block-size twin must
  match its 128-frame scenario.

`./build.sh sanitize` runs them under AddressSanitizer and UBSan. `make sp16 sp16-test` in `sp16-toolchain:gcc11-egl`
builds the ARMv7-A object (`build/Echelon-sp16.clap`, glibc 2.13 symbols) and runs the host tests on it under
qemu-arm. Each of five deliberately broken builds (the Drone gate, CC 123 clearing the plates, no rest snap, ramps
restarted per segment, a tripled Return) fails at least one test or fingerprint scenario, and so does each of
thirteen that undo one part of the lineage changes (the interval; the filter's saturation, its negative damping, its
seed, 0.2.0's first saturation level; Phase 1's Return top, no return limiter, a limiter not scaled by the filters, a
limiter below 75 %, no loop seed; the envelope opening the VCA in Drone, no restart when latched; Phase 1's fall).

## Install

Not staged. Once released, the MPC build goes to `Melodee/Plugins/hdslave/hdslave Echelon.clap` on the card. The
SP-16 build is for measurement only until it has a page.
