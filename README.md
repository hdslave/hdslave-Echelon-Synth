# hdslave Echelon

> **Work in progress: Phase 3's two pages are built.** 0.4.0 added the MPC Sample's page and the SP-16's to 0.3.0's
> engine (all eight models, the eight-step sequencer, the four lineage changes); 0.4.1 gives the MPC page a way to
> Copy, Paste, Undo and Ping without Shift+Push. The sound is 0.3.0's to the bit. No
> desktop build yet. **Not yet run on the MPC Sample or the SP-16 hardware** (the pages were checked in hdslaveOS's
> CLAP host and in a DriftOS preview), and not yet judged by ear.

**An eight-oscillator paraphonic synthesizer as a CLAP plug-in for the Akai MPC Sample (and, later, the SP-16 and
desktops).** It is modelled on the signal flow of Eowave's Quadrantid Swarm: eight oscillators of one model played
as a stack (Mono) or as eight notes (Chord), a percussion voice, two filters, one VCA, a Drone latch, and a spring
reverb whose return feeds back into the mixer. Hosts list it as **hdslave Echelon** (id `com.hdslave.echelon`,
version 0.4.1). The hardware's name appears only in this README; the plug-in's names, presets and texts are its own.
Echelon is not made or endorsed by Eowave and contains none of its code or artwork.

The full list of synths and drum machines is [hdslave Synths & Drum Machines](https://github.com/hdslave/hdslave-Synths-and-Drum-Machines).

## Donate

If you'd like to support the work on these plug-ins, you can donate at [ko-fi.com/hdslave](https://ko-fi.com/hdslave).

## hdslave plug-in license

You may use these plug-ins to make, perform, record and sell music, including paid client work, without royalties or credit to hdslave. You may share complete, unchanged official releases for free with their notices intact. Selling the software, including it in a paid product or subscription, or distributing a modified version requires prior written permission from hdslave. Third-party components keep their own licenses. [Full plug-in license](LICENSE.txt).

## Signal flow

```
Model (one of eight) ×8 ───────────► Osc Level ─┐
                                                ├─► Mixer Drive ─► F1 (LP/HP) ─► F2 (LP) ─► VCA ─┬─► dry ─┐
Percussion (thump + click/noise) ──► Perc Level ┤                                               │        ├─► Output ─► limiter
                                                │       Spring Return ◄── spring (mono sum) ◄───┴─► wet ─┘
                                                └───────────────────────┘ (dies away up to 75 %; past it the loop
                                                                           may run away, held by a limiter)
VCA gain = max (amplitude envelope, percussion gate): a Perc hit sounds on its own with the oscillators shut.
Notes (Mono, Chord) or the eight steps (Sequence, on the host's clock or its own) play the oscillators and the
percussion.
```

The spring sits after the VCA and returns into the mixer ahead of the filters, as the manual's signal-flow diagram
draws it (its prose gives the other order; the plan follows the diagram).

## What it plays (0.3.0)

- **Models**, all eight, each eight oscillators (Reed's eight pairs):
  - **Organ**: sines, folded with anti-aliasing (first-order antiderivative).
  - **Strings**: band-limited saws (two-sample PolyBLEP), folded the same way.
  - **Drone**: triangles, folded the same way.
  - **Reed**: a pair of triangles 14 cents apart (7 either side of the note), folded.
  - **Metal**: FM from one shared modulator at √2 of the root.
  - **Chiptune**: band-limited pulses (PolyBLEP at both edges). Each pulse's width swings round 50 % on a slow
    sine (0.5 Hz), the eight an eighth of its turn apart, by up to ±42 % at Character 100 %; each pulse has the mean its
    width gives it taken away, so moving the width moves no level under the sound.
  - **Grain**: sine bursts. Each oscillator's sine comes through a smooth window, (4u(1 − u))², that repeats at its
    own rate (6 Hz × 1.15 to the oscillator's number, 6–16 Hz), the eight starting 0.37 of a window apart, then
    through the short delay.
  - **Noise**: a 7-bit shift register clocked at 127 times the note's frequency, so it is pitched, with the short
    delay mixed in.
- **Character** is each model's own control, and its text says which: Fold (Organ, Strings, Drone, Reed), FM Depth
  (Metal), PWM Depth (Chiptune), Short Delay (Grain, Noise). A host reads the texts again when Model changes.
- **Play Mode** is Mono, Chord or Sequence (below). **Mono** plays the eight oscillators as one stack. **Spread** opens it. On Organ and Strings (harmonic, as the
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
  the first latch switches Play Mode to Chord and reports it (from Sequence that stops the sequencer); a preset load,
  a mode change or a sound-off clears them; a latched key follows its Step Pitch live. Latched keys and held MIDI notes
  share Chord's eight slots and steal from each other by its rule.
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
- **Steps** (eight Pitch, Gate Type and Velocity): the sequencer plays them (below); Step CV and the key plates read
  the pitches too.
- **MIDI**: notes from the CLAP and MIDI dialects, pitch bend ±2 semitones, the mod wheel, CC 120, 121 and 123. In
  Sequence a note auditions a step instead (below).
- **Presets** (12): Init, Folded Stack, Metal Rhythm, Reed Chord, Step CV Sweep, Spring Drone, Noise Comb, and 0.3.0's
  Folded Strings, Drone Fifths, Chip Sequence (a swung minor-pentatonic Chiptune line in sixteenths), Grain Cloud and
  Metal Steps (Perc-only hits with Both on the accents). A preset restores the sound and its pattern together.

### The sequencer (0.3.0)

Play Mode **Sequence** plays the eight steps as the Mono stack, one step a clock. Its parameters (ids 39–47, after
the steps' 48–71):

- **Seq Run** (Off, On) starts and stops it. **Seq Sync** Host follows the host's place while the host plays; Free
  runs Echelon's own clock at **Seq Rate** (30–300 BPM), from step 1 whenever it starts.
- **Clock Div**: a step is 1/2, 1/4, 1/4T, 1/8, 1/8T, 1/16, 1/16T, 1/32, 1/32T or 1/64 of a whole note. **Swing**
  (50–75 %) delays every second clock to that share of the pair (66 %: a triplet shuffle). **Length** 1–8 steps.
  **Direction** Forward, Reverse, Ping-Pong (its ends once) or Random. **Chance** lets each step sound with that
  likelihood. **Quantize** snaps each Step Pitch to Semitones, Major, Minor, Minor Pent, Phrygian, Fifths or Octaves
  (Off: as set; a tie goes up); a step's pitch text then shows the snapped pitch beside it ("+1.0 st (+2)").
- **Gate Type**: Rest (the playhead moves on), Voice (the oscillators), Perc (the percussion alone through the VCA)
  or Both. A voiced step in AR holds for half of the swung interval to the next; AD and Perc run their own course.
  Steps play at C4 plus their Pitch, with their Velocity.
- **On the host's clock** the sequence lines up with the song: step 1 at the song's top, the steps counted on the
  grid from there. A Play from mid-song plays the step the song is in, at once if it began less than 128 frames
  before (one hdslaveOS block, whatever the host's blocks are), else from the next clock. A locate or a loop
  lines it up again. A loop whose wrap falls inside a block (the host tells it a block late) is recognised: the step
  that played at the loop's end stands for its start and is not played twice. A place that moves by less than a
  block, or by less than a sixteenth of a beat without passing a clock, is followed as it is (jitter). Stop releases the steps' gates (a Drone latch
  stays). Seq Run, Seq Sync Host or Sequence chosen while the song plays wait for the next clock on the grid.
- **Chance and Random are drawn from the clock's number**, so the same place in a song plays the same steps every
  time, at any block size.
- **The page's Play, Stop and Reset** (for Phase 3's pages; in the engine and its tests now): in Host sync with the
  host standing still, Play previews the sequence on Echelon's own clock at the host's tempo, from step 1, whether
  Seq Run is on or not. When the host plays, it takes the clock over at its place with one hit on that frame and the
  sequence plays on with the song; the host's Stop or the page's Stop ends it. Reset makes the next step step 1.
- **Audition**: in Sequence a MIDI note plays a step as the MPC lays its pads out: 16 keys a bank from note 36, pads
  1–8 and 9–16 both steps 1–8, each bank an octave (banks −2 to +3). It plays the step's Pitch, Gate Type and
  Velocity (times the note's), a Rest as a Voice, and leaves the playhead and the pattern as they are.
- **Drone and the sequencer** (L3): in Env Mode Drone the first voiced step latches the drone; each step after it
  retunes the latch and restarts the envelope (moving F1, Character and Spread), while the level holds. Seq Run off
  keeps the latch.
- **Copy Step, Paste and Undo** (`src/steps.h`, for the pages) take a step's three values and write them to another;
  Undo restores the pasted step once, until another edit to it (a host echoing the pasted values back is not one) or
  a load.
- **Keeping awake**: while its own clock runs (Free, a preview), the plug-in asks the host for every next block, so
  hdslaveOS's idle gate does not put it to sleep between hits.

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
which none of 0.2.0's models makes (a saw or an asymmetric fold would; 0.3.0's Strings is a saw, but its Spread is
harmonic, and Chiptune's pulses away from 50 % have even harmonics; neither has been compared with the demo yet); the
tone's odd harmonics
are weaker (third −20 dB against −13, fifth −42 against −29); and the stack under it must be quiet (Osc Level 0.15)
for the tone to stay put, or it pulls the tone toward the stack's harmonics.

## The pages (0.4.0, 0.4.1)

Both pages share one look: obsidian black, Acid Volt for what plays now, Ultraviolet for what is stored, crimson for
what is held or struck, text in Departure Mono, and the eight strands of the chamber in eight hues (a strand a slot,
folded by Character, spaced by Spread). They animate only while the song plays, while a sequence runs on its own
clock, and for 4 seconds after an input, a pot or encoder move or a note (decision D5); at rest they draw nothing.
The pages show what the plug-in does: nothing on them changes the sound.

### MPC Sample (melodee.screen/1, 320 × 218)

Ten pages. **Minus** and **Plus** move between them and stop at both ends: PLAY, STEPS, KEYS, then VOICE, MIX,
FILTER, ENV, MOD, SPRING and SEQ (while a value is being edited they step it by a sixteenth of its range instead).
**K1–K3** turn what the dock at the bottom names.

| Page | Wheel | Push | Shift+Push (where the host passes it) | K1–K3 |
|---|---|---|---|---|
| PLAY | picks a chip: Model, Play Mode, Env, then PING | the chip's next choice, auditioned; on PING, Ping | lets go of a held Drone, else Ping | Spread, Character, F1 Cutoff |
| STEPS | picks a step; one detent past step 8, the MENU stop | auditions the step as the sequencer plays it; on MENU, opens its menu | opens Copy / Paste / Undo for the step picked | the step's Pitch, Gate, Velocity (step 8's on MENU) |
| KEYS | picks a key plate | latches it or lets go | lets go of a held Drone, else clears the keys | the plate's pitch (its step's), Character, F1 Cutoff |
| VOICE to SEQ | picks a row | edits it (the wheel turns it; Push again ends), or acts on a button row: Ping Tank on SPRING, Preview and Reset on SEQ | lets go of a held Drone | the row and the two under it |

- **The audition** plays C4 for a quarter second; in Sequence the picked step as the sequencer would; with Env on
  Drone it latches the Drone instead. While a Drone is held, a new model is heard on the Drone itself, where it is (a
  note would move it). A first key plate puts Play Mode on Chord; the host is told and the project marked changed.
- **SEQ's Preview row** plays and stops the preview, or says why it cannot: Seq only, Own clock (Seq Sync on Free),
  Song runs.
- **In Sequence** PLAY shows the eight steps under the strands, the playhead in Acid Volt, rests as a dash and the
  steps past Length hatched.
- **hdslaveOS 0.11 keeps Shift+Push for Back** (unless the device's stock controls are set). There the printed
  **ERASE** key does decision D3's two removals: it lets go of a held Drone on any page, and clears the keys on KEYS.
  Echelon takes ERASE through `melodee.screen-host/2` only while there is something to remove, so ERASE lights then
  and keeps its own job otherwise. The hints name ERASE on hdslaveOS 0.11 and Shift+Push on older hosts. PLAY's
  wheel goes on past ENV to a **PING** chip, and Ping stays on SPRING's button row too (0.4.1).
- **STEPS' MENU stop** (0.4.1, the way to Copy / Paste / Undo without Shift+Push): turning past step 8 always passes
  step 8, so the step comes after the choice. MENU's menu offers **Copy a Step**, **Paste to a Step**, **Undo Paste**
  and **Close**. Copy or Paste arms the next Push on a step: the header says *Push a step to copy* (or *to paste*),
  the cursor's brackets turn Acid Volt, the cursor comes back on step 8 and the stop reads **CANCEL**. Turn to the
  step and Push: it is copied, or pasted onto, once, without an audition; the next Push auditions again. CANCEL, another
  page or a preset loaded lets go of an armed Push. An Ultraviolet pip on MENU says a step is copied. Undo Paste puts
  the last pasted step back, as long as nothing else changed it since. Rows with nothing to do stay dim and do
  nothing.

### SP-16 (org.sixteen.screen/2, and /1 for older hosts; 780 × 285)

A rail of four tabs (PERFORM, STEPS, KEYS, SOUND) with **PING**, **PREVIEW** (STOP while it plays; dim where no
preview can play: outside Sequence, on its own clock, or while the song runs it) and, while a Drone is held,
**REL DRONE**; the tab's task area; a status row (the page, the step in edit and
SHIFT's two encoders, the clock and tempo, the slots sounding, the output, the Drone). A tap acts when the finger lets
go on what it went down on.

| Tab | Touch | SELECT turn / push | E1–E6 (SHIFT + E1, E2) |
|---|---|---|---|
| PERFORM | four modules: MODEL, PLAY MODE, ENV (a tap takes the next choice and auditions it), AUDITION; the XY field: Spread across, Character up, held to the field while the finger drags | the module / its action | Spread, Character, F1 Cutoff, F2 Cutoff, Spring Return, Perc Level (F1 Resonance, Spring Mix) |
| STEPS | a step's column picks it; COPY, PASTE, UNDO | the step / auditions it | the step's Pitch, Gate, Velocity, Seq Rate, Swing, Chance (Length, Direction) |
| KEYS | a plate latches or lets go; CLEAR | the plate / latches it | the plate's pitch, Attack, Decay/Release, F1 Cutoff, F2 Cutoff, Spring Mix (Spread, Character) |
| SOUND | eight banks: VOICE, MIX / PERC, FILTERS, ENVELOPE, LFO, SPRING, CLOCK, MOD / PATTERN; each with its scope | the bank / auditions | the bank's six |

The encoders' pages are CLAP remote controls: eleven of them (PERFORM, the step in edit, the key plate in tune, the
eight banks). The page shows the host the one for its tab (`suggest_page`) and tells it when the step or plate they
follow changes (`changed`). They are offered only to a host of `org.sixteen.screen-host/2`, so the MPC's Edit list
keeps the parameter modules. Every value the page sets goes to the host inside its own gesture; an XY drag holds
Spread's and Character's gestures open from finger down to finger up, and the host's state is marked changed once
the edit is complete. The page keeps the picture it gave the host and reports only the rectangles that changed.


From the manual ([Quadrantid Swarm User Manual v2, printed pages 3–7](https://www.rawvoltage.wien/pdf-attachments/swarm%20manual%20online%20v2.pdf#page=2)):
the eight models, their waveforms (Organ sines; Strings saws; Drone triangles; Reed eight pairs, the second slightly
detuned; Metal sines with a ninth modulating them; Chiptune squares with PWM from a modulating LFO; Grain granular
generators based on sine wavelets; Noise digital pitched noise) and their Character functions, Mono Spread (harmonic on Organ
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
start at ten times its pitch (the demo's kicks start at 340–470 Hz over a key near 40 Hz). In 0.3.0: PolyBLEP for
the saws and pulses; Chiptune's PWM (a 0.5 Hz sine, the eight an eighth of a turn apart, ±42 % at full Character, the
pulse's mean removed); Grain's window, its rates (6 Hz × 1.15ⁿ) and its phases (0.37 of a window apart); the
Chiptune and Grain trims (below); the sequencer's details where the plan gives none: Seq Rate as a tempo in BPM
(30–300), the Clock Div list and Swing's range (as Anvil's), the Quantize scales, Run On mid-song waiting for the
next clock, the preview's tempo (the host's) and its running whatever Seq Run is, MIDI auditioning steps in
Sequence by the MPC's pad layout, a Rest auditioned as a Voice, the steps playing at C4, Drone's latch taken by the
first voiced step, and that a Reset pressed before a Play or a jump is dropped (the later of the two lines the
sequence up with the song's place; the plan gives both rules and not their order).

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
- **Several clocks due at once play once.** If the place moves on past more than one clock without counting as a
  jump (a place that crept on by less than a block in large blocks), only the latest plays, as Echelon never plays
  a burst; the steps still count every clock, so the pattern stays on the bar. Anvil plays each one.
- **A loop told a block late, with Random or Chance**: the step that played at the loop's end stands for its start,
  so that one step was drawn from the end's clock number, not the start's; played straight through, the start's
  number would have drawn it. Every later step is drawn as it would be.
- **From rest, levels jump.** After 4,096 silent frames (the spring cleared), Osc Level, Perc Level, Spring Mix,
  Spring Return and Output take a new value at once instead of ramping, so settings sent with a note from silence
  are in place for it.

## Levels (measured, not judged)

Every model at the same knob setting is not the same loudness, and the difference follows Character. RMS of a held
note (C2, C3, C4, C5 averaged), Spread 0, spring off, 1–3 s (Phase 1's four models; measured for 0.1.0):

| Character | Organ | Reed | Metal | Noise |
|---|---|---|---|---|
| 0 | −8.6 dB | −13.4 dB | −8.6 dB | −14.3 dB |
| 0.15 (Init) | −13.5 dB | −10.6 dB | −8.6 dB | −18.2 dB |
| 0.5 | −17.6 dB | −12.8 dB | −8.6 dB | −19.0 dB |

The folds lose level as they rise; FM keeps it. No single trim levels them, so Phase 1's four trims are left at 1
until the owner decides how level should follow Character. The table is the same in 0.2.0 and 0.3.0: at Spread 0
those models play as before.

The four models 0.3.0 adds were set by measurement to Phase 1's four in a chord: RMS of eight held notes (C3 to C5)
at Init, spring off, 0.5–1.5 s (`build/unit levels`). Before trimming, Strings and Drone sat among the four
(−13.4 dBFS each, against −11.9 to −14.4), so they are left at 1; Chiptune came 4.25 dB over the four's mean
(−13.35) and Grain 5.65 dB under, and are trimmed to it (× 0.6131, × 1.9165). Now, Chord and then Mono (a held C3):

| | Organ | Strings | Drone | Reed | Metal | Chiptune | Grain | Noise |
|---|---|---|---|---|---|---|---|---|
| Chord | −14.4 | −13.4 | −13.4 | −13.6 | −11.9 | −13.2 | −13.4 | −13.5 dBFS |
| Mono | −22.0 | **−28.3** | −18.3 | −18.3 | −16.7 | −18.0 | −16.2 | −17.9 dBFS |

In Mono at Init, Strings plays 6.3 dB under Organ and about 10 dB under the rest: at Init's Spread its eight saws sit
in the beating zone, started a little apart in phase, and their upper harmonics partly cancel. Chord is matched; how
Mono should be is for the ear. Eight notes in Chord play 2.8 (Grain) to 7.6 dB (Organ) louder than a Mono stack of
the same model, Strings 14.9 dB.
The previews as played span 12 LU: Kicks −14.0, Interval Stack −15.0, Stack Under a Filter Tone −16.7, Reed Chord
−17.0, Sequence Over a Drone −18.4, Drone Fifths −19.1, Folded Stack −19.3, Folded Strings −20.7, Spring Drone −22.0,
Grain Cloud −23.0, Metal Steps −23.2, Chip Sequence −25.9, Metal Rhythm −26.1 LUFS (its hits peaking 23.8 dB over its
loudness). Chip Sequence's Output is 0.85 (the others' 0.6–0.62): at 0.6 it played at −32.0 LUFS.

## Previews

`../Previews/Echelon/` (on the author's machine), thirteen as `.wav` and `.m4a`, each matched to −24.9 LUFS with
peaks at or under −1 dBFS: a folded stack, a Metal rhythm from a scripted pattern with Perc-only hits, an eight-note
chord, a spring-fed drone, three of the demo's patches recreated (an interval stack, a held stack under a
self-oscillating filter's tone, kicks), and 0.3.0's six: Folded Strings, Drone Fifths, Grain Cloud, the two sequence
presets on a song's clock (Chip Sequence, Metal Steps), and a sequence moving a Drone latch. 01–07 are 0.2.0's takes,
the same to within 0.1 dB of level and 16-bit rounding. 0.1.0's four are kept in `0.1.0/` beside them. Its README
lists what each plays. They are rendered by `make render` (`tests/render.cpp`) and have not been listened to by the
agent that made them. They are still 0.4.1's: rendered again on 2026-12-15, each is the same to within 16-bit rounding.

The matching hides the levels, so `make render-ear` writes four level checks (`Level checks/` beside the previews),
each at one gain for the whole file:

- the thirteen takes as played, back to back;
- each model in Mono and then in Chord, at Init;
- each model with Character moving from 0 to 1;
- a runaway Return with three springs.

`Listening guide.md` beside them has their cue sheets, what each preview is for, and the questions left to the ear.

## Cost

**MPC Sample** (`tools/bench.sh`: callgrind, 48 kHz, 128-frame blocks; a block is about 4.8 M cycles of one
1.8 GHz Cortex-A55). Hot modes: every part busy, both resonances high, Spring Return 0.7, every modulation moving, a
retrigger every quarter second; Mono with all eight oscillators, Chord with eight notes held. Hot sequence: the hot
Organ patch played by the sequencer on the song's clock in 32nd notes, swung, every step Both.

| Mode | Instructions a block | Share at 1 IPC |
|---|---|---|
| hot Organ, Mono / Chord | 121,215 / 133,969 | 2.5 % / 2.8 % |
| hot Strings, Mono / Chord | 111,101 / 123,312 | 2.3 % / 2.6 % |
| hot Drone, Mono / Chord | 109,741 / 122,997 | 2.3 % / 2.6 % |
| hot Reed, Mono / Chord | 124,475 / 139,677 | 2.6 % / 2.9 % |
| hot Metal, Mono / Chord | 104,166 / 118,624 | 2.2 % / 2.5 % |
| hot Chiptune, Mono / Chord | 98,536 / 108,631 | 2.1 % / 2.3 % |
| hot Grain, Mono / Chord | 104,025 / 117,682 | 2.2 % / 2.5 % |
| hot Noise, Mono / Chord | **241,991** / 134,908 | **5.0 %** / 2.8 % |
| hot sequence | 126,700 | 2.6 % |
| feedback: the hot modes with both resonances and Spring Return at 100 % (0.3.0's figures) | 101,329–**244,493** | 2.1–**5.1 %** |
| typical (an Organ line at Init) | 120,670 | 2.5 % |
| stopped | 8,466 | 0.2 % |

The pages add about 2,150 instructions to every block in every mode (0.4.0): the output's peak for the meter and
what the page shows, published from the audio side whether a page is open or not. Without that, against 0.2.0 the
hot modes cost 1–5 % less (Reed in Mono 1 % more), typical 2.5 % less and stopped 4 % more (the sequencer's checks). Each oscillator loop is now compiled once a model, so a slot's samples no longer pass the choice
of model each time: before that change, with eight models in the choice, hot Organ in Mono measured 129,473 (6 % over
0.2.0). The new models cost no more than Phase 1's. Hot Noise in Mono stays the dearest: at full Spread the interval puts the
upper oscillators 4–7 octaves over the root, where Noise's register runs at its cap. Past 80 % Resonance each filter
takes a divide a sample.

**SP-16** (`tools/bench-sp16.sh`: guest instructions under qemu-arm as a Cortex-A9, 44.1 kHz, 64-frame callbacks;
a callback is about 1.445 M cycles of the 996 MHz A9). Guest instructions are not cycles: soft-float libm, cache
misses and stalls are not counted, so the share at one instruction a cycle is a floor.

| Mode | Average a callback | Largest | Share (average / largest) |
|---|---|---|---|
| hot Organ, Mono / Chord | 83,553 / 88,828 | 88,859 / 94,637 | 5.8 / 6.1 %, 6.1 / 6.5 % |
| hot Strings, Mono / Chord | 72,882 / 77,891 | 78,548 / 83,618 | 5.0 / 5.4 %, 5.4 / 5.8 % |
| hot Drone, Mono / Chord | 72,899 / 78,740 | 78,380 / 84,714 | 5.0 / 5.4 %, 5.4 / 5.9 % |
| hot Reed, Mono / Chord | 80,058 / 87,394 | 84,948 / 92,426 | 5.5 / 6.0 %, 5.9 / 6.4 % |
| hot Metal, Mono / Chord | 66,474 / 73,643 | 71,299 / 78,874 | 4.6 / 5.1 %, 4.9 / 5.5 % |
| hot Chiptune, Mono / Chord | 64,748 / 69,093 | 71,171 / 74,932 | 4.5 / 4.8 %, 4.9 / 5.2 % |
| hot Grain, Mono / Chord | 66,649 / 73,536 | 71,329 / 79,197 | 4.6 / 5.1 %, 4.9 / 5.5 % |
| hot Noise, Mono / Chord | 134,421 / 79,661 | **163,740** / 86,475 | 9.3 / 5.5 %, **11.3** / 6.0 % |
| hot sequence | 87,584 | 92,463 | 6.1 %, 6.4 % |
| feedback (0.3.0's figures): Organ Chord, Reed Chord, Noise Mono, Grain Chord | 90,385 / 89,027 / 136,030 / 75,504 | 95,629 / 93,973 / **165,718** / 80,863 | 6.3 / 6.2 / 9.4 / 5.2 %, 6.6 / 6.5 / **11.5** / 5.6 % |
| typical | 83,258 | 88,129 | 5.8 %, 6.1 % |
| stopped | 5,371 | 5,401 | 0.4 % |

On the SP-16 the pages add about 1,480 guest instructions to every callback (0.4.0). Without that, the hot modes are
2–10 % under 0.2.0 (Reed the most) and typical 5 %, for the same reason; stopped is 3 % over. The first callback, where a patch's values all arrive at once, is counted apart: 85k–184k in the playing
modes (12.7 % at most).

**The pages.** A frame of each page's paint, as its host paints it. MPC (`tools/bench.sh`, callgrind, a frame every
40 ms; 72 M cycles of one A55 core between frames):

| PLAY moving (Sequence, the song playing) | PLAY, K1 turning | PLAY at rest | STEPS playing | KEYS, K1 turning | FILTER, a value edited | a whole repaint |
|---|---|---|---|---|---|---|
| 785,002 | 860,901 | 1,704 | 146,398 | 503,725 | 438,925 | 829,689 |

SP-16 (`tools/bench-sp16.sh`, guest instructions under qemu-arm as a Cortex-A9, a frame every 33 ms, DriftOS's
fastest: 32.9 M cycles of the 996 MHz A9 between frames; average / largest):

| PERFORM moving | PERFORM, an XY drag | PERFORM at rest | STEPS playing | KEYS, E1 turning | SOUND, F1 Cutoff turning | a whole repaint |
|---|---|---|---|---|---|---|
| 1,964,776 / 2,775,943 | 2,363,256 / 2,754,701 | 1,236 | 390,908 / 1,713,485 | 1,660,032 / 1,804,470 | 1,243,078 / 1,387,028 | 1,779,290 / 1,882,844 |

At one instruction a cycle the busiest SP-16 frame is 8.4 % of the time between frames, on the host's UI thread,
beside the audio on the same cores. At rest both pages find nothing to draw.

**The strands (decision D5).** `tests/strands.cpp` draws the eight strands over the whole page, in three tiers, each
including the one before. It is a stand-in for measuring, not the page: plain anti-aliased strands folded by
Character; plus a halo; plus folds travelling every frame, a hue per strand and three light pulses on each. Per
frame:

| Tier | MPC, 320 × 218 (callgrind, instructions) | SP-16, 780 × 285 (qemu, guest instructions, average / largest) |
|---|---|---|
| clear the chamber only | 55,221 | 170,735 / 170,735 |
| plain strands | 455,526 | 1,191,284 / 1,473,126 |
| with a halo | 607,037 | 1,412,084 / 1,693,926 |
| kinetic | 706,186 | 1,655,118 / 1,979,616 |

The family's MPC pages cost 70k–560k instructions a frame. The owner chose (D5, 2026-12-09) kinetic strands on both
devices, only while playing or for 4 seconds after an input: the pages above draw them that way.

## Building and testing

`./build.sh` builds `build/Echelon.clap` in the `melodee-builder` image (Colima VM `melodee`) and runs `make test`:

- `tests/unit.cpp`: the engine on its own: the Drone latch and its hold, the key plates (with held MIDI notes),
  Chord's slots, the Perc-only VCA, Spring Ping, the eight models (harmonics, Chiptune's offset, Grain's bursts, all
  eight at their extremes), Spread's interval, the filters' own tone (pitch, level, rest), the runaway's level and
  the limiter's start, the percussion's fall; the sequencer: its clock, swing, Seq Rate, Perc from silence, the step
  gate's length, Reset, Run off and on, the four directions and Chance (the same song, the same steps), the host's
  Play mid-song, Stop, locate, a late loop wrap at 44.1 kHz, jitter of 0.002 and 0.03 beats, Clock Div on and off
  the grid, the preview and its hand-over, Audition, Drone under steps, Copy/Paste/Undo, the three random LFO shapes,
  and the second review's cases (a key plate in Sequence, Seq Sync to Host between transport calls, the own clock's
  place at any block size, the preview outside Sequence, Reset then Play, clocks passed at once, Clock Div mid-run).
- `tests/host.cpp`: the built plug-in loaded from its file and played as hdslaveOS plays it: parameters and their
  texts (Spread's "st" and "%"), no hardware names, state and presets, block sizes 1/37/64/128/4096 alike, same-frame
  notes and on-on-off, the host's silence storm, loads taken whole or not at all, settings sent with a note, the
  feedback (dies away up to 75 %, runs away and holds past it, silent after CC 120), Width, pitch at 44.1/48/96 kHz,
  the tail; all 72 parameters at their fixed ids and their texts, the state (72 pairs) and twelve presets; the
  sequence through the process call alike at blocks 1/37/64/128/4096 on both clocks, its own clock asking for every
  block (and none on the host's clock stopped), a flush that starts it asking too, a CC storm.
  The two pages (0.4.0), each through its own extension as its host calls it: every page's K1–K3 or encoder page,
  a partial repaint equal to a whole one pixel for pixel (between two animation poses too, and at rest after a
  tail), the rest after 4 s with nothing drawn or asked for, each input's values told to the host (on the SP-16 inside
  their gestures, the XY drag in one pair, a drag longer than the queue's room still in order, a refused report waiting
  in order), the state marked changed once an edit is complete (a key plate's Play Mode too), the Drone held through an
  audition, Ping's pulse after a rest, ERASE through both hosts' keys(), a later SP-16 surface version. The MPC
  page's ways in without Shift+Push (0.4.1): PING past ENV rings the spring and moves no chip; the MENU stop (where
  the wheel stops and turns back, K1–K3 on step 8), Copy and Paste armed for one Push and silent, the next Push an
  audition again, Undo Paste, an empty Undo that does nothing, CANCEL and another page letting go of an armed Push.
- `tests/fingerprint.cpp`: 107 scenarios hashed to the bit against `tests/fingerprint.txt`; each block-size twin must
  match its 128-frame scenario. 0.3.0 added 43 (the five presets, the sequencer on the host's clock with Stop and a
  jump, the song straight through, Free, a late wrap at 44.1 kHz, jitter, eight random patches over all 72
  parameters, block twins and 44.1/96 kHz twins) and changed 25, all of them by the new models: the eight
  `model-<new model>` scenarios, which played Organ's sound before, and 17 random ones whose drawn Model is one of the
  four (a build in which those four still play Organ, with their trims at 1, changes none of the 64). Reed Chord's
  hashes did not move.

`./build.sh sanitize` runs them under AddressSanitizer and UBSan. `make sp16 sp16-test` in `sp16-toolchain:gcc11-egl`
builds the ARMv7-A object (`build/Echelon-sp16.clap`, glibc 2.13 symbols) and runs the host tests on it under
qemu-arm. Each of five deliberately broken builds (the Drone gate, CC 123 clearing the plates, no rest snap, ramps
restarted per segment, a tripled Return) fails at least one test or fingerprint scenario, and so does each of
thirteen that undo one part of the lineage changes (the interval; the filter's saturation, its negative damping, its
seed, 0.2.0's first saturation level; Phase 1's Return top, no return limiter, a limiter not scaled by the filters, a
limiter below 75 %, no loop seed; the envelope opening the VCA in Drone, no restart when latched; Phase 1's fall),
and each of sixteen for the sequencer and the new models (a late wrap replayed, swing ignored, Chance by frame,
jitter taken as jumps, no keep-awake, the preview not handed over, a gate the whole interval, Chiptune's offset kept,
Quantize ties down, a host echo ending Undo, Audition moving the playhead, Stop keeping the gate, a regrid skipping
the due step, Reset ignored, Free ignoring Seq Rate, the step gate not held). Each test for the second review's
findings failed on the build before its fix, and the Clock Div one fails when the regrid keeps the old grid's count.

## Install

Not staged. Once released, the MPC build goes to `Melodee/Plugins/hdslave/hdslave Echelon.clap` on the card, and the
SP-16 build (`build/Echelon-sp16.clap`) to `Plugins/` at the root of DriftOS's stick.
