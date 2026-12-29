# hdslave Echelon

**Downloads** · [SP-16 0.4.13](https://github.com/hdslave/hdslave-Echelon-Synth/releases/download/sp16-v0.4.13/Echelon-0.4.13-SP-16.zip) · [MPC Sample 0.4.13](https://github.com/hdslave/hdslave-Echelon-Synth/releases/download/v0.4.13/hdslave-Echelon-MPC-Sample-v0.4.13.zip)

**SP-16 0.4.14 (unreleased)** smooths Character edits on Organ and stabilizes the attack of repeated
notes in Mono at zero Spread. A fresh activation restarts the spring modulation with its delay line.
The [Organ checks](#organ-on-the-sp-16) cover both regular and uneven touch updates.

**0.4.13** glides Character, so dragging the SP-16's XY field no longer crackles in Grain and Noise or
steps the other models; shows Spread and Character while you drag; keeps a tap on the control your finger went down
on when it drifts; and follows the SP-16 track's transpose in Sequence, where a key picks a step. A held note
whose Env Mode moves from AR to AD decays; it could sound until another note came. Presets and saved projects sound as
before, except that a Character moved under a sounding note now glides (10 ms) where it stepped.
[SP-16 guide](docs/control-guides/sp16/README.md).

**0.4.12** (not yet run on the MPC) fixes the filters running away to silence with Filter Drive and a
Resonance both high, brings the Mono stack back to its full level at Spread 0 after a chord, a moved Spread or
another preset (it stayed 5 to 13 dB quieter until the project was opened again; the full level comes back at the first
note or step that starts once the oscillators' last note has ended, so a held note, or a pattern whose release runs into
its next step, stays quieter until then), keeps the host's knob on its own
value when a pot and the page move one parameter at once, plays a note whose velocity is not a number at velocity 0 (it
silenced the instrument for good), and has the page's SHIFT hints name what hdslaveOS passes on.
No preset or fingerprint scenario changed. It also has a picture for hdslaveOS's plug-in picker.

**0.4.11** tracks overlapping notes by their CLAP note IDs. Releasing one note leaves
other held notes of the same pitch sounding.

**0.4.10** adds Wire Strike, a sustained metallic FM hit.

> **Work in progress: Phase 3's two pages are built.** 0.4.0 added the MPC Sample's page and the SP-16's to 0.3.0's
> engine (all eight models, the eight-step sequencer, the four lineage changes); 0.4.1 gives the MPC page a way to
> Copy, Paste, Undo and Ping without Shift+Push. 0.4.2 cleans the sound where it measured dirty: clicks when a switch
> or a knob jumps, zipper noise, aliasing near the top and Noise's offset ("Sound quality"). Ten of the twelve presets,
> Init and Reed Chord among them, play as before to the bit; Noise Comb and Drone Fifths changed. 0.4.3 glides Tune
> and Spread over 3 ms, so a jump in either no longer clicks; no preset or fingerprint scenario changed. 0.4.4 runs
> the folding models (Organ, Strings, Drone) at twice the rate, each fold's corner band-limited, and a half-band filter
> brings them back: at full Spread, Character 0.5–1 and C7 their aliasing falls from −3 to −19 dB of the band to −57 to −85 dB, and the
> top of the band, which 0.4.3 took off by up to 10 dB, matches a 192 kHz reference within 0.6 dB. That costs: about
> twice 0.4.3 on those models' busiest patches and 1.34 times on typical on the MPC; on the SP-16 hot Organ's largest
> callback is 22 % of one at one instruction a cycle, three times 0.4.3's dearest ("Cost"). The six presets on
> those models changed; Reed Chord and the five others play as before to the bit. 0.4.5 changes no sound: on the
> SP-16 Organ's corners are worked four at a time with NEON, to the bit, and hot Organ's largest callback falls from
> 21.8 % of one to 16.3 %; the MPC build is 0.4.4's. 0.4.6 changes no sound either: more of the SP-16's work goes four
> at a time, every folder's wave, Strings' and Drone's corners and the spring's dispersion among it, and hot Organ's
> largest callback falls to 10.5 %; the MPC build is 0.4.5's. 0.4.7 changes no sound: the folders' steps and
> Strings' and Drone's corners and waves are written by hand for the SP-16, and hot Drone in Mono costs a fifth less
> (its largest callback 9.3 % of one to 7.3 %); the MPC build is 0.4.6's. 0.4.8 adds a row of three filter controls:
> **Filter Style** (Digital, Analog, Hot) saturates both filters inside, as an analog filter's stage does, so a loud
> resonance rounds off and the low end under it carries more of the sound; **Filter Drive** drives that harder;
> **Reso Comp** lifts the low end as Resonance rises and takes as much off the top. At their defaults (Digital, 0, 0)
> every sound, preset and saved state plays as in 0.4.7 to the bit on both builds, for 0.4–0.8 % more a callback on
> the SP-16; Analog costs 6–9 % more there, Hot driven with Reso Comp 8–12 % ("Cost"). No desktop build yet. **Not yet run on the MPC Sample or the SP-16 hardware** (the pages were checked in hdslaveOS's
> CLAP host and in a DriftOS preview), and not yet judged by ear.

**An eight-oscillator paraphonic synthesizer as a CLAP plug-in for the Akai MPC Sample (and, later, the SP-16 and
desktops).** It is modelled on the signal flow of Eowave's Quadrantid Swarm: eight oscillators of one model played
as a stack (Mono) or as eight notes (Chord), a percussion voice, two filters, one VCA, a Drone latch, and a spring
reverb whose return feeds back into the mixer. Hosts list it as **hdslave Echelon** (id `com.hdslave.echelon`,
version 0.4.8). The hardware's name appears only in this README; the plug-in's names, presets and texts are its own.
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
  - **Organ**: sines, folded, at twice the rate with each fold's corner band-limited (0.4.4; "Sound quality").
  - **Strings**: saws, folded the same way, the saw's own step band-limited with the same smoothing.
  - **Drone**: triangles, folded the same way, their own corners with the folds'.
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
  Phase 1 held its ratios. Glide and a 16-note last-note stack. Retriggering the same note restarts the envelope.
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
- **Filter Style** (0.4.8), on both filters. **Digital** is the filter above, to the bit. **Analog** puts a soft
  saturation inside each filter, where its band pass feeds its low pass, as an analog filter's stage does: small
  signals pass as before, a loud resonance rounds off and darkens where it is loud, and the low end under it carries
  more of the sound. **Hot** saturates twice as hard. **Filter Drive** drives the saturation harder, as an input up to
  four times (12 dB) louder with its level taken back after. Past 80 % Resonance it also drives the saturation that
  holds the filters' own tone, in every style, so that tone plays up to 12 dB quieter; in Digital that is all it does.
  The style fades out over 80–90 % Resonance, so from 90 % every style holds the same tone, and it is held back at
  higher cutoffs, where it would alias ("Deliberate choices"). **Reso Comp**: as Resonance rises, more of a filter's
  level goes into its peak, and the low end under it sounds thinner. Reso Comp tilts F2's output by up to half the
  louder filter's peak in dB (at most 12 dB): the low end, from about an octave under the lower low pass down, up by
  half of that and the top down by half (with F1 on high pass, F2's cutoff). At 0 it does nothing. A sound that sits
  under the cutoff plays louder with it: an acid line at Resonance 70 % 5.0 dB at 100 %, a driven bass 3.0 dB.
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
- **Presets** (13): Init, Folded Stack, Metal Rhythm, Reed Chord, Step CV Sweep, Spring Drone, Noise Comb, and 0.3.0's
  Folded Strings, Drone Fifths, Chip Sequence (a swung minor-pentatonic Chiptune line in sixteenths), Grain Cloud and
  Metal Steps (Perc-only hits with Both on the accents). **Wire Strike** adds a dry Metal hit. Play C3 (MIDI 48)
  for the reference register. The low thump and FM stack share a slower onset than Metal Rhythm, with very little
  spring behind them. The envelope and band levels were fitted to one recorded metallic percussion hit. Every
  hit comes from the oscillators and percussion circuit. A preset restores the sound and its pattern together.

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
  Velocity (times the note's), a Rest as a Voice, and leaves the playhead and the pattern as they are. The SP-16
  guide has [the keys in a table](docs/control-guides/sp16/README.md#what-the-notes-play).
- **The host's transpose** (0.4.13, `org.sixteen.transpose/1`, the SP-16's hosts): a host that knows it leaves the
  track's transpose out of the keys it sends, and tells Echelon the semitones instead. They are added to every note,
  chord, latched key and step that starts from then on: the same key still picks the same step, and the sequence moves
  with the track. In Mono and Chord a key sounds as the transposed key would. What sounds keeps its pitch, a held Mono
  note come back to included; a latched key plate keeps the transpose it was latched with and goes on following its
  Step Pitch. Pitches are held within the keys' 0 to 127. It is no parameter: never saved, 0 until a host sets it, and
  at 0 every sound is as before to the bit.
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
**K1–K3** turn what the dock at the bottom names. FILTER has nine rows from 0.4.8: Filter Style, Filter Drive and
Reso Comp follow Key Track.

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
  and keeps its own job otherwise. Holding SHIFT names these ways in on hdslaveOS (ERASE, the PING chip, the MENU
  stop) and Shift+Push on older hosts. PLAY's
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
SHIFT's two encoders, the clock and tempo, the slots sounding, the output, the Drone). A tap acts on what the finger
went down on when it lets go there, or (0.4.13) within 25 pixels of where it went down: a finger's place drifts during
a tap, and near an edge the tap was lost. The control beside it never acts; sliding off the
control and further away cancels.

| Tab | Touch | SELECT turn / push | E1–E6 (SHIFT + E1, E2) |
|---|---|---|---|
| PERFORM | four modules: MODEL, PLAY MODE, ENV (a tap takes the next choice and auditions it), AUDITION; the XY field: Spread across, Character up, held to the field while the finger drags, with both values in the corner away from it (0.4.13) | the module / its action | Spread, Character, F1 Cutoff, F2 Cutoff, Spring Return, Perc Level (F1 Resonance, Spring Mix) |
| STEPS | a step's column picks it; COPY, PASTE, UNDO | the step / auditions it | the step's Pitch, Gate, Velocity, Seq Rate, Swing, Chance (Length, Direction) |
| KEYS | a plate latches or lets go; CLEAR | the plate / latches it | the plate's pitch, Attack, Decay/Release, F1 Cutoff, F2 Cutoff, Spring Mix (Spread, Character) |
| SOUND | nine banks: VOICE, MIX / PERC, FILTERS, ENVELOPE, LFO, SPRING, CLOCK, MOD / PATTERN and (0.4.8) FILTER STYLE (Filter Style, Filter Drive, Reso Comp, Mixer Drive, both Resonances); each with its scope | the bank / auditions | the bank's six |

The encoders' pages are CLAP remote controls: twelve of them (PERFORM, the step in edit, the key plate in tune, the
nine banks). The page shows the host the one for its tab (`suggest_page`: when it opens, when the tab or bank moves and,
from 0.4.13, at every tap on a tab or bank, the one in view included) and tells it when the step or plate they
follow changes (`changed`). They are offered only to a host of `org.sixteen.screen-host/2`, so the MPC's Edit list
keeps the parameter modules. Every value the page sets goes to the host inside its own gesture; an XY drag holds
Spread's and Character's gestures open from finger down to finger up, and the host's state is marked changed once
the edit is complete. The page keeps the picture it gave the host and reports only the rectangles that changed. From
0.4.13 it also draws only the parts that show a value that moved (a drag in the XY field left the modules, the tags and
the status row to be drawn again each frame, for the same picture), and the field's background is stored, not worked
out a row at a time.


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
sequence up with the song's place; the plan gives both rules and not their order). In 0.4.8: Filter Style, Filter
Drive and Reso Comp are the plug-in's own (the hardware's filters have one sound), with every value in them: where
the saturation sits and its curve, the knees (Analog 2, Hot 4), Drive's range (×4), the fade over Resonance, the
ceiling over the cutoff, and Reso Comp's share of the peak (half), its top (12 dB) and its corner (an octave under).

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
- **Oscillators near the top fade out** (0.4.2). Over 15 kHz an oscillator fades, and over 19 kHz it is not played
  (both limits come down to keep under 0.42 × the rate at low rates). A slot that crosses the band (a legato jump, a
  glide, the pitch wheel) ramps there over 1 ms, so its gain never steps. Up there an oscillator added mostly alias
  tones folded back into the band: at a wide interval and a high note several stacked just under the Nyquist
  frequency. Their pitch is still held at 0.45 × the rate. The fade goes by the note's pitch, so it takes Noise's
  slots too, though their register stops at 32 steps a sample from about 12.1 kHz (at 48 kHz): its 127-step sequence
  then repeats about every four samples, a tone near 12.1 kHz with its aliases, and that is what the fade takes out.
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
  are in place for it. So do the glides of 0.4.2, 0.4.3 and 0.4.13: both cutoff knobs, Mixer Drive, Tune, Spread and
  Character. Those
  glides, a Model, Play Mode or F1 Mode change and the top fade also take effect at once whenever the voice has
  ended, while the spring's tail still rings (nothing before the spring sounds then): what the host sends with a note
  is in place for it in whatever order it comes, decided by whether the voice was silent before the events, not by
  which came first.
- **Filter Style stays out of the top of Resonance and the top of the band** (0.4.8). Its saturation fades out over
  80–90 % Resonance, where the filters' own saturation holds their tone: from 90 % up every style plays the same tone
  (carried on to the top, Hot flattened it by 28 cents at 90 %). And the knee is held under a ceiling that falls as the
  cutoff rises, set by measure so that the aliasing stays at the linear filter's or under −60 dB (the exceptions
  are under "Sound quality"): all of Hot's Drive up to 453 Hz, Analog's whole knee from 1.8 to 3.6 kHz, half as much each half octave over that, and nothing
  from 16 kHz. Drive therefore does more under a low cutoff than under a high one, and Hot sounds like Analog above
  about 4 kHz.
- **Filter Drive in Digital** moves only the filters' own saturation, which acts from 80 % Resonance: under that,
  Digital at any Drive is Digital at 0, to the bit.
- **Reso Comp is counted in the return's bound, and not in its limiter.** The bound that keeps feedback dying away up
  to 75 % Return counts Reso Comp's lift, so with it on the loop is turned down as much as the lift. The limiter past
  75 % is left as it was, so a runaway tone with Reso Comp at the top plays at its own level within 4.5 dB (measured
  at Resonance 70 %: 3.1 dB quieter, Hot driven 3.7 dB louder; taking the lift off in the limiter too made it 8.6 dB
  quieter).
- **With Reso Comp on, the filters run through Filter Style's code even in Digital,** so a filter at Digital rounds
  its last bits differently there (the same filter, in a different order of operations). At Reso Comp 0 that code
  does not run and Digital is 0.4.7's filter to the bit. Set back to 0 while a note sounds, Reso Comp glides out and
  the plain filters take over within 0.5 s (unit test); Hot set back to Digital plays Digital's level within 0.05 dB.

- **An LFO or the envelope on Character moves the Short Delay a control tick at a time** (0.4.13 changes only the
  knob). Its time then steps every 16 frames, as it always has: ramping it too would change how saved patches with that
  route sound.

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
those models play as before. 0.4.2 plays Noise 0.4–0.5 dB quieter (a held C3 at Character 0, 0.5 and 1: −14.6,
−19.4 and −18.7 dBFS, against −14.1, −19.0 and −18.2): averaged over each sample, it loses the aliased power the
point samples carried. The other three are as before.

The four models 0.3.0 adds were set by measurement to Phase 1's four in a chord: RMS of eight held notes (C3 to C5)
at Init, spring off, 0.5–1.5 s (`build/unit levels`). Before trimming, Strings and Drone sat among the four
(−13.4 dBFS each, against −11.9 to −14.4), so they are left at 1; Chiptune came 4.25 dB over the four's mean
(−13.35) and Grain 5.65 dB under, and are trimmed to it (× 0.6131, × 1.9165). Now, Chord and then Mono (a held C3):

| | Organ | Strings | Drone | Reed | Metal | Chiptune | Grain | Noise |
|---|---|---|---|---|---|---|---|---|
| Chord | −14.4 | −13.4 | −13.4 | −13.6 | −11.9 | −13.2 | −13.4 | −14.5 dBFS |
| Mono | −22.0 | **−28.4** | −18.3 | −18.3 | −16.7 | −18.0 | −16.2 | −18.5 dBFS |

Noise is 0.4.2's: in 0.3.0 and 0.4.1 it read −13.5 in Chord and −17.9 in Mono, so the four's mean in Chord is now
−13.6. Strings' Mono is 0.4.4's (0.4.3: −28.3). In Mono at Init, Strings plays 6.4 dB under Organ and about 10 dB under the rest: at Init's Spread its eight saws sit
in the beating zone, started a little apart in phase, and their upper harmonics partly cancel. Chord is matched; how
Mono should be is for the ear. Eight notes in Chord play 2.8 (Grain) to 7.6 dB (Organ) louder than a Mono stack of
the same model, Strings 15.0 dB.
The previews as played span 12 LU: Kicks −14.0, Interval Stack −15.0, Stack Under a Filter Tone −16.7, Reed Chord
−17.0, Sequence Over a Drone −18.4, Drone Fifths −19.1, Folded Stack −19.2 (0.4.4; −19.3 in 0.4.3), Folded Strings −20.7, Spring Drone −22.0,
Grain Cloud −23.0, Metal Steps −23.2, Chip Sequence −25.9, Metal Rhythm −26.1 LUFS (its hits peaking 23.8 dB over its
loudness). Chip Sequence's Output is 0.85 (the others' 0.6–0.62): at 0.6 it played at −32.0 LUFS.

## Sound quality (measured, 0.4.2 to 0.4.4, 0.4.8 and 0.4.13)

Nothing here was judged by ear. `make quality` (`tests/quality.cpp`) measures what an ear tends to catch first,
and `make test` runs `quality check`: 53 limits (0.4.8 added 11, "Filter Style" below, and 0.4.13 nine, "Character"
below, all of which 0.4.11 fails). 0.4.1 fails each of the first 23, and 0.4.3 ten of 0.4.4's: the nine
new on aliasing and the top of the band, and Drone's at Spread 1 tightened (the tenth new one, a state loaded while a
note sounds, it passes).

- **Clicks and zipper noise.** A pure sine voice (Organ, Character 0, Spread 0, the spring off) has nothing over 4 kHz,
  so a high pass there shows what an event adds: its peak, in dB under the note's own peak. For a stepped knob (a CC
  sweep, 1/127 every 5 ms), the excess over the same sweep made smooth (set every 16 frames).
- **Aliasing.** Each patch is played at 48 kHz and again at 192 kHz, whose own aliasing lands far above the band.
  What the 48 kHz spectrum holds in 20 Hz–20 kHz that the reference does not, more than 10 dB over the reference's
  loudest bin within two bins either side, is aliasing: its share of the band's power, all of it or the part under
  6 kHz.
- **DC:** the mean of a held C3 against its RMS.
- **The top of the band** (0.4.4): the same two plays (F1 set out of the way, a high pass at its lowest), and the
  harmonics' power over 10–18 kHz as a share of theirs over the band, the 48 kHz play's against the reference's, in
  dB: under 0 the play is darker there, over 0 brighter (aliasing that lands by the harmonics counts too).

What changed:

- **Model and Play Mode** while the voice sounds: the oscillators fade out over 2 ms, switch at the next control tick
  (at most 16 frames on) and fade back in, both fades S-shaped. Before, the model jumped mid-waveform. Chord notes
  that come during the fade-out wait for the switch and start on Chord's slots, and latching key plates from Mono
  switches the same way.
- **F1's Mode** crosses from one output to the other over 3 ms, S-shaped. Before, it jumped from low pass to high
  pass.
- **F1 and F2 Cutoff** glide as the levels do (10 ms); the envelope, LFO, key tracking and pitch wheel still move them
  at once. **Mixer Drive's** two gains (into the clip and after it) ramp a sample at a time.
- **Tune and Spread** (0.4.3) glide over 3 ms, so a jump no longer changes every oscillator's slope at once. An octave
  is within a semitone of its place in about 8 ms, short enough to land as a jump, not a slide: 10 ms took 25 ms and
  measured quieter still (Spread −72.5 dB, Tune −77.7 dB), 5 ms in between (−66.6, −71.7). Notes still move at once
  (Glide is the knob for a slide), and so do the pitch wheel and the LFO.
- **Noise** plays its register's mean over each sample, not its value at one point (its steps fall between samples),
  less the mean of its 127-step sequence (64 highs and 63 lows).
- **The top fade** (15–19 kHz), above.
- **Triangle corners** (Drone's triangle, both of Reed's) are band-limited (two-point polyBLAMP) on oscillators over
  1 kHz, fully from 2 kHz. Under 1 kHz they are as they were, which keeps Reed Chord to the bit. (Drone's go with
  the folder's corners from 0.4.4.)
- **The folders** (0.4.4): Organ, Strings and Drone play their eight slots at twice the rate, and a half-band filter
  (two chains of three allpasses, flat to 20 kHz at 48 kHz and 96 dB down from 28 kHz) brings their sum back. The
  folder reflects a wave at every odd multiple of 1 over the fold gain, where the wave's slope turns at a corner;
  each control tick lists where those corners fall in a turn, and as a slot's phase passes one it adds, on the six
  steps around it, what band-limits it: a six-point smoothing (the cubic B-spline sharpened so that what lies well
  under the rate passes as it is), on the slope's turn and, on Organ's sine, on its second and third derivatives'
  turns too. Drone's own corners and Strings' saw step take the same smoothing. Where a corner lies is taken from the
  phase at the step that passes it, and what falls past the end of a stretch of samples carries into the next, so the
  output is the same at any block size. 0.4.3 smoothed the fold by its first antiderivative at the
  rate and averaged each sample with the one before: that left the folds' aliasing at high Character and took the
  top of the band off at low Character. A switch now also starts the half-band filter clean: it would ring on the
  slots it was fed stopping at once, and the fade in brought that up (Mono to Chord with no chord: −48.7 dB until it
  did). A state loaded while a folder sounds, which switches nothing at once, leaves it running: clearing it there
  clicked at −29.1 dB (the 0.4.4 review).

| Click (dB under the note) | 0.4.1 | 0.4.3 | 0.4.4 |
|---|---|---|---|
| Model Organ to Reed / Metal / Grain while held | −20.0 / −48.6 / −26.4 | −56.3 / −83.0 / −79.9 | −56.3 / −83.0 / −80.0 |
| Play Mode Mono to Chord while held | −32.0 | −70.9 | −70.9 |
| Play Mode Mono to Chord while held, a chord with it | −31.8 | −39.8 | −44.8 |
| Key plates latched while a Mono note is held | −31.9 | −41.2 | −47.6 |
| F1 Low to High pass | −4.0 | −73.1 | −73.1 |
| F1 Cutoff 0.5 to 0.8 at once, Resonance 0.6 | −18.8 | −68.3 | −68.3 |
| F1 Cutoff 1 to 0.3 at once | −45.5 | −59.5 | −59.5 |
| Mixer Drive 0 to 1 at once | −22.5 | −52.2 | −52.3 |
| Spread 0 to 1 at once (0.4.2: as 0.4.1) | −34.4 | −62.3 | −62.1 |
| Tune +12 at once (0.4.2: as 0.4.1) | −44.9 | −67.4 | −66.9 |

Reed's own highs read −48.9 dB in the same window: its switch adds nothing over them. With Drive at 1 from the
start, the drive's own highs read about the same as after the jump. What the two chord rows keep is the new notes'
own onsets (a note from silence at Attack 0 reads −34 dB).

**The review.** An independent review of the first 0.4.2 build found four faults in these fixes, each confirmed in
the code and now held by a test that fails on that build:

- Latching key plates from Mono never switched the oscillators to Chord: the plates played on the Mono stack.
- Settings sent with a note after the voice had ended were not in place for it: Model applied at once if it came
  before the note and faded in if it came after, and F1 Mode, both cutoffs and Drive crossed or glided onto the note
  in either order.
- Chord notes that came during a Mono-to-Chord fade restarted slots the Mono stack was still playing: −25.4 dB on
  both chord rows above, worse than 0.4.1.
- The top fade stepped a slot's gain at each control tick: a slot coming into the band from over the top went from
  0 to 0.56 in one sample.

A fifth point, that a Noise slot over 15 kHz is faded though its register has stopped rising, is kept by choice
(above).

| Zipper: excess over a smooth sweep | 0.4.1 | 0.4.2 |
|---|---|---|
| F1 Cutoff 1 to 0.2, F2 Cutoff 1 to 0.2 | 22.1 dB | 1.6 dB |
| Mixer Drive 0 to 1 | 22.3 dB | 0.0 dB |

A resonant sweep (F1 Cutoff 0.2 to 0.8, Resonance 0.6) reads −29 dB stepped or smooth alike: its highs are the
sound itself, not zipper. Resonance, the levels, Tune and Key Track keep an excess of 20–25 dB, at −84 dB or lower.

| Aliasing (share of the band) | 0.4.1 | 0.4.2 |
|---|---|---|
| Noise, Spread 0, C3 / C5 / C7 | −13.0 / −4.5 / −1.2 dB | −26.1 / −12.7 / −8.4 dB |
| Noise under 6 kHz, C3 / C5 / C7 | −18.6 / −10.7 / −8.2 dB | −40.3 / −33.7 / −30.1 dB |
| Drone or Reed, Spread 1, Character 0, C3 / C5 / C7 | −27 / −22 / −18 dB | −59 / −58 / −58 dB |
| Metal, Spread 1, Character 0.5, C3 / C5 / C7 | −69.5 / −9.8 / −1.2 dB | −76.8 / −72.2 / −22.8 dB |
| Grain, Spread 1, Character 0, C3 / C5 / C7 | −66.3 / −47.0 / −40.0 dB | −75.3 / −70.4 / −70.4 dB |
| Drone or Reed, Spread 0, Character 0, C7 | −62 dB | −85 dB |

Noise's DC, against its RMS: −32 dB at Character 0 and −22 dB at 0.5 and 1 (the register's mean, the same in every
slot and raised by the comb), now −53 to −58 dB like the other models.

**0.4.4's folders**, against 0.4.3 (the whole band; at C3 on Spread 1, Organ's and Strings' slots sit on the
harmonics, where their partials coincide and beat, and the measure counts some of that as aliasing, so those rows
are left out):

| Aliasing (share of the band) | 0.4.3 | 0.4.4 |
|---|---|---|
| Organ, Spread 0, Character 0.5, C3 / C5 / C7 | −68.7 / −49.4 / −44.0 dB | −101.5 / −98.6 / −86.6 dB |
| Organ, Spread 0, Character 1, C3 / C5 / C7 | −64.2 / −44.4 / −35.4 dB | −101.9 / −97.9 / −74.3 dB |
| Organ, Spread 1, Character 0.5 / 1, C5 | −24.7 / −14.6 dB | −59.6 / −59.8 dB |
| Organ, Spread 1, Character 0.5 / 1, C7 | −5.1 / −5.8 dB | −60.1 / −57.5 dB |
| Strings, Spread 0, Character 0.5, C3 / C5 / C7 | −33.3 / −28.0 / −27.3 dB | −125.9 / −132.3 / −88.8 dB |
| Strings, Spread 0, Character 1, C3 / C5 / C7 | −29.5 / −25.1 / −22.0 dB | −86.4 / −78.5 / −81.5 dB |
| Strings, Spread 1, Character 0.5 / 1, C7 | −2.8 / −5.8 dB | −61.9 / −71.7 dB |
| Drone, Spread 0, Character 1, C3 / C5 / C7 | −49.8 / −31.2 / −5.8 dB | −90.7 / −96.6 / −79.6 dB |
| Drone, Spread 1, Character 1, C3 / C5 / C7 | −11.3 / −9.1 / −4.7 dB | −75.0 / −74.6 / −84.9 dB |

| Top of the band (dB against the reference) | 0.4.3 | 0.4.4 |
|---|---|---|
| Strings, Character 0, C3 / C5 / C7 | −6.2 / −8.8 / −4.5 | +0.2 / +0.6 / 0.0 |
| Drone, Character 0, C3 / C5 / C7 | −3.6 / −5.2 / −3.7 | +0.1 / +0.6 / −0.1 |
| Organ, Spread 1, Character 0 / 0.5, C7 | −1.6 / −1.8 | +0.2 / +0.4 |
| Strings, Character 0.5, C3 / C5 | +18.5 / +12.4 | +0.1 / +0.6 |
| Strings, Character 1, C7 | −10.2 | 0.0 |

Every row of `quality top` (27) is within 0.6 dB of the reference in 0.4.4; 0.4.3's ran from −10.2 to +18.5 dB,
darker where its smoothing took the top off and brighter where its aliasing landed by the harmonics. So at low
Character 0.4.4 is brighter over 10–18 kHz than 0.4.3: Strings' saw by 4.5–9.4 dB, Drone's triangle by 3.6–5.8 dB,
Organ's top slots by about 2 dB on this measure. That is the folders' own tone, as the reference plays it.

Every click and zipper row reads within 2.5 dB of 0.4.3's but the two in the click table that gain 5–6 dB (Mono
to Chord with a chord, the key plates). A new row, the same state loaded again while a note sounds, reads −128.8 dB,
the held note's own floor (0.4.3: −130.4).

What is left:

- **Organ at Spread 1, Character 0.5–1, C7** keeps −58 to −60 dB of the folds' own (it does not move with Osc
  Level). **The mixer's soft clip** runs at the rate, after the oscillators, and adds its own over the brighter top:
  Organ at Spread 1, Character 0, C7 reads −52.8 dB at Osc Level 0.7 (0.4.3: −59.4) and −98.6 dB at 0.05; at
  Character 1, C5, −59.8 and −83.9 dB.
- **At 44.1 kHz**, the SP-16's rate (the aliasing measure run on the Mac build against a 176.4 kHz reference), the
  rows of 0.4.4's aliasing table above read −52.8 to −135.6 dB (0.4.3: −2.4 to −67.7), each from 18 dB under to 18 dB
  over its 48 kHz figure; the worst is Organ at Spread 1, Character 1, C7 (−57.5 dB at 48 kHz). `quality check` runs
  at 48 kHz only.
- **Notes move at once, by design:** a legato key reads −51.0 dB and Attack 0 from silence −34 dB.
- **The runaway's DC:** at Spring Mix 0.5 and Decay 1.0 the self-sustaining return sits 31 dB under its RMS (the
  return limiter is asymmetric after the loop's DC blocker). Changing it moves every spring and Reed Chord's with it.

### Character (0.4.13)

Dragging the SP-16's XY field crackled in Grain and Noise. Character followed the knob at once, and in those two models
it is the Short Delay: the delay was read from a new place every 16 frames while it moved, about 3,000 jumps a second,
and its feedback repeated each of them. The knob now glides as the levels do (10 ms), and while it moves the delay's
time and mix go from sample to sample, until the delay has arrived (its own 30 ms glide; half a second at most). Metal's FM depth
goes from sample to sample too: its steps were a step in the phase of every oscillator. In 0.4.13 the folds and
Chiptune's pulse width follow the glide once per control tick.

| Peak over 4 kHz, dB under the note's own | 0.4.11 | 0.4.13 | the knob still |
|---|---|---|---|
| Grain, Character 0 to 1 at once / 1 to 0 | −12.2 / −19.5 | −54.6 / −68.8 | −99.9 (at 1) |
| Grain, Character 0.3 to 0.9 at once | −36.7 | −100.0 | |
| Grain, a sweep 0 to 1 / 0 to 0.25 / 0.3 to 0.9 | −37.2 / −49.1 / −50.4 | −93.1 / −104.9 / −98.5 | |
| Metal, Character 0 to 1 at once / 0 to 0.3 | −21.1 / −31.7 | −45.7 / −78.4 | −45.5 (at 1) |
| Metal, a sweep 0 to 1 | −31.3 | −45.6 | |

Grain is held to these figures themselves, not to an excess over a smooth sweep as the other knobs are: the smooth
sweep stepped the delay every 16 frames as well (−41.1 dB, 0 to 1), so an excess would have hidden the fault. Noise's,
the folds' and Chiptune's own highs at the value reached are as loud as anything a move adds (−1.8 to −36.7 dB), so
no limit is set for them.

With the knob still, every model plays as before, to the bit, and the 156 fingerprint scenarios from before have not
moved. A move that comes with a note after silence is in place for the note, as before. In Grain and Noise so is the
short delay then: it starts empty. It had kept the last note's sound and read it from another place, a click a delay
after every note of a pattern while Character was dragged between them (Grain, Attack 0: 5.3 dB over the note's own peak
over 4 kHz, −16.7 dB now, the note's own onset).

### Organ on the SP-16

On the SP-16 the Organ slots share one fold ramp at twice the sample rate during a Character drag.
With Spread at zero in Mono and no modulation routed to Spread or Character, moving the knob between
control ticks redirects the remainder of the ramp at the event frame. The 10 ms glide time stays the same.
In that mode the anti-aliasing corrections follow the moving fold corners. Each slot remembers the next
corner across a tick boundary so a crossing near the boundary is counted once.

After silence, the unspread Mono Organ starts at its original phases. With Glide off it starts at the
new key's pitch immediately. Silent frames left at the end of a tick used to shift the next attack,
and the previous key could sound until the next tick. This restart clears the fold and downsampling
history while the spring rings on. It skips overlapping voices and a held Drone.

Moving only Spread and Character now reuses the envelope, filter and spring coefficients. A change to
another control at the same frame still takes effect in either order. At zero effective Spread, the
eight Mono Organ slots share one pitch calculation and keep their separate phases. The ARM waveform
check compares the vector and scalar results at 65,536 phases, including the peaks at full fold gain.

The Organ check in `make sp16-test` aligns two renders started at different offsets within a 16-frame tick.
It measures the peak above 4 kHz in the difference relative to the note before the drag. At 44.1 and
48 kHz the limits are −80 dB for a held C4 and −76 dB across repeated C4s with regular or uneven touch
updates. Four bars cover 125 and 500 ms gates, 120 and 137 BPM and different host block sizes.
With Character still, repeated C3, C4 and C5 notes must cancel exactly. A held Drone with C5 retriggers
and five edits in eight frames must stay below −70 dB. These checks measure sensitivity to the control
clock. Audibility still needs a listening test.

### Filter Style, Filter Drive and Reso Comp (0.4.8)

Measured on the MPC build (`quality style`, `clicks`, `zipper`); `quality check` holds the 11 new limits.

| Aliasing, F1 Resonance 60 %, Spread and Character 50 % (dB of the band's power) | Digital | Analog | Hot | Hot, Drive 100 |
|---|---|---|---|---|
| Chiptune C3, F1 1.8 kHz | −97.8 | none | none | none |
| Organ C3, F1 2.5 kHz | −145.7 | none | none | none |
| Strings C5, F1 3.6 kHz | −138.0 | none | none | none |
| Chiptune C7, F1 3.6 kHz | −59.7 | −61.0 | −61.0 | −61.0 |
| Organ C5, F1 5 kHz | none | none | none | none |

"None" is nothing counted (each is a case where the ceiling over the cutoff bites; without it, Hot at all of Drive
read −21.5 to −56.8 dB and Analog −52.0). A wider grid, outside `make test` (a scratch program run on the Mac
build): Organ, Strings and Chiptune at C3, C5 and C7, Resonance 10 % and 60 %, 19 cutoffs from 159 Hz to 14 kHz,
Analog, Hot, Analog at Drive 100, Hot at Drive 50 and 100, 1,710 measures against the higher of the linear filter's
own figure and −60 dB:

- 1,626 at or under it (or within 0.05 dB), and 60 between 0.1 and 1 dB over, where the linear filter's own aliasing
  is already −31 to −60 dB (Chiptune and Organ at C7 most).
- 18 more than 1 dB over: C3 at Resonance 60 % with the cutoff at 1.1–1.5 kHz, in Hot or driven harder (2–16 dB
  over; Analog undriven is within). Looked at bin by bin at 1.1 and 1.5 kHz they are not foldover but partials the
  saturation makes between Spread's detuned slots, in the 192 kHz reference as well, about 10 dB louder at 48 kHz.
- 6 more: Chiptune C5 at 159 Hz under all of Hot's Drive (−46.5 dB against −49.1), and Organ C5 at 6.1 kHz in every
  style (−57.9 dB against −59.9).

| Switched or swept while a note sounds | dB |
|---|---|
| Strings, F1 630 Hz Resonance 70 %, Hot at Drive 100 from the start: its own highs | −50.3 |
| Filter Style Digital to Hot at once | −56.1 |
| Filter Drive 0 to 100 at once, Hot | −47.7 |
| Reso Comp 0 to 100 at once, Resonance 80 % | −80.7 |
| Reso Comp 100 to 0 at once | −73.8 |
| Zipper excess, Filter Drive 0 to 100 as a CC sweep, Hot / Reso Comp | 0.1 / 0.0 |

Filter Style switches at once and reads under Hot's own highs; Filter Drive at once reads 2.6 dB over them (a step
in the saturation's level, which is taken back after the filters); Reso Comp glides in and out over a few ms, so
neither way reads as a click. The A/B renders (`Previews/Echelon/0.4.8 Filter Style/`) give each style's share of
the power over 2 kHz and under 250 Hz.

## Previews

`../Previews/Echelon/` (on the author's machine), thirteen as `.wav` and `.m4a`, each matched to −24.9 LUFS with
peaks at or under −1 dBFS: a folded stack, a Metal rhythm from a scripted pattern with Perc-only hits, an eight-note
chord, a spring-fed drone, three of the demo's patches recreated (an interval stack, a held stack under a
self-oscillating filter's tone, kicks), and 0.3.0's six: Folded Strings, Drone Fifths, Grain Cloud, the two sequence
presets on a song's clock (Chip Sequence, Metal Steps), and a sequence moving a Drone latch. 01–07 are 0.2.0's takes,
the same to within 0.1 dB of level and 16-bit rounding. 0.1.0's four are kept in `0.1.0/` beside them. Its README
lists what each plays. They are rendered by `make render` (`tests/render.cpp`) and have not been listened to by the
agent that made them. They are 0.4.2's, rendered on 2026-12-15 at the same gains: only Drone Fifths changed (57 dB
under the file, its triangle corners); Folded Stack and Folded Strings moved by 2–3 LSB of rounding, and the rest by
at most 1 LSB. Rendered again after the review's fixes, the previews and the level checks came out the same. In
0.4.3, Folded Stack, Folded Strings and Grain Cloud were rendered again: each sweeps Spread, now glided between the
sweep's values, and matches 0.4.2's sample for sample up to its sweep and within 0.3 dB of its level after. In 0.4.4
the five that play the folders (Folded Stack, Spring-Fed Drone, Stack Under a Filter Tone, Folded Strings, Drone
Fifths) and all four level checks were rendered again, at levels within 0.1 dB of 0.4.3's; the other eight previews
are the same to the sample. 0.4.3's copies are kept in `0.4.3/` and `Level checks/0.4.3/`, and `0.4.4 A-B/` holds
five short passages from both versions at one gain, where 0.4.3 aliased most or dulled the top. 0.4.8 changes none
of the thirteen (they play at the defaults). `0.4.8 Filter Style/` holds six takes (an acid line, a resonant sweep, a
driven bass, filter envelope stabs, Metal Steps and Sequence Over a Drone) each in Digital, Analog, Hot, Hot at Drive
100 and Digital at Reso Comp 100, each take's five at one loudness, and back to back.

The matching hides the levels, so `make render-ear` writes four level checks (`Level checks/` beside the previews),
each at one gain for the whole file:

- the thirteen takes as played, back to back;
- each model in Mono and then in Chord, at Init;
- each model with Character moving from 0 to 1;
- a runaway Return with three springs.

In 0.4.2 only the Noise parts of the second and third changed (Noise averaged over each sample, 0.4–1.0 dB quieter);
0.4.1's two files are kept in `Level checks/0.4.1/`.

`Listening guide.md` beside them has their cue sheets, what each preview is for, and the questions left to the ear.

## Cost

**MPC Sample** (`tools/bench.sh`: callgrind, 48 kHz, 128-frame blocks; a block is about 4.8 M cycles of one
1.8 GHz Cortex-A55). Hot modes: every part busy, both resonances high, Spring Return 0.7, every modulation moving, a
retrigger every quarter second; Mono with all eight oscillators, Chord with eight notes held. Hot sequence: the hot
Organ patch played by the sequencer on the song's clock in 32nd notes, swung, every step Both.

| Mode | Instructions a block | Share at 1 IPC |
|---|---|---|
| hot Organ, Mono / Chord | 248,899 / 219,526 | 5.2 % / 4.6 % |
| hot Strings, Mono / Chord | 160,273 / 175,876 | 3.3 % / 3.7 % |
| hot Drone, Mono / Chord | 246,440 / 186,554 | 5.1 % / 3.9 % |
| hot Reed, Mono / Chord | 145,020 / 146,421 | 3.0 % / 3.1 % |
| hot Metal, Mono / Chord | 104,749 / 122,472 | 2.2 % / 2.6 % |
| hot Chiptune, Mono / Chord | 98,455 / 112,309 | 2.1 % / 2.3 % |
| hot Grain, Mono / Chord | 104,661 / 121,664 | 2.2 % / 2.5 % |
| hot Noise, Mono / Chord | 97,054 / 124,173 | 2.0 % / 2.6 % |
| hot sequence | 260,255 | 5.4 % |
| feedback: the hot modes with both resonances and Spring Return at 100 % | 101,507 (Noise, Mono; 0.4.3's, not run again)–**253,247** (Organ, Mono) | 2.1–**5.3 %** |
| typical (an Organ line at Init) | 164,838 | 3.4 % |
| stopped | 9,294 | 0.2 % |
| 0.4.8 in Analog: Organ / Drone in Mono, Reed in Chord | 259,729 / 257,460 / 157,094 | 5.4 % / 5.4 % / 3.3 % |
| the same, Hot with Filter Drive and Reso Comp at 100 % | 262,144 / 259,767 / 160,230 | 5.5 % / 5.4 % / 3.3 % |
| hot Organ in Mono with feedback, Hot, Drive and Reso Comp at 100 % | 268,444 | 5.6 % |

The pages add about 2,150 instructions to every block in every mode (0.4.0): the output's peak for the meter and
what the page shows, published from the audio side whether a page is open or not. Without that, against 0.2.0 the
hot modes cost 1–5 % less (Reed in Mono 1 % more), typical 2.5 % less and stopped 4 % more (the sequencer's checks). Each oscillator loop is now compiled once a model, so a slot's samples no longer pass the choice
of model each time: before that change, with eight models in the choice, hot Organ in Mono measured 129,473 (6 % over
0.2.0). The new models cost no more than Phase 1's. Past 80 % Resonance each filter takes a divide a sample.

0.4.3 against 0.4.1: Noise reads its register's running sum from a table, two lookups a sample however many steps it
takes, so hot Noise in Mono, the dearest until then (at full Spread the upper oscillators run 4–7 octaves over the
root, where the register runs at its cap), costs 60 % less, and in Chord 8.5 % less. The band-limited corners cost
Reed 16 % more in Mono and 4 % in Chord (two triangles a slot), Drone 11 % and 5 %. Organ, Strings, the other Chord
modes, the sequence and typical cost 1.9–2.8 % more (the glides, the switch checks and the top fade's ramp), Metal,
Chiptune and Grain in Mono are within 0.7 % of 0.4.1, stopped costs 760 instructions more. Hot Reed with feedback is
now the dearest. Of that, 0.4.2's review fixes cost 0.4–1.1 % (Noise 2.2–2.7 %): the top fade's ramp runs a sample
at a time on a slot in the band whose pitch moves, and which slots sit out is decided at each tick. 0.4.3's two
glides cost nothing measurable: the hot modes came out 420 instructions a block under 0.4.2, the same sound compiled
differently.

0.4.4 against 0.4.3: the folders run at twice the rate and smooth their corners. Organ, Drone and the sequence in Mono
cost 2.0 times as much, Organ in Chord 1.6 times, Strings 1.4, Drone in Chord 1.44 and typical 1.34, their feedback
modes the same; hot Organ with feedback is now the dearest. Reed, Metal, Chiptune, Grain, Noise and stopped are
within 0.4 % of 0.4.3. About a third of typical is now the folded wave itself, its sine and fold at twice the rate;
the smoothing grows with the corners passed, so with Character and pitch. The first working form cost 2.1 times on
typical, 3.0 on hot Organ and 2.7 on hot Drone: it looked for corners at every step.

**SP-16** (`tools/bench-sp16.sh`: guest instructions under qemu-arm as a Cortex-A9, 44.1 kHz, 64-frame callbacks;
a callback is about 1.445 M cycles of the 996 MHz A9). Guest instructions are not cycles: soft-float libm, cache
misses and stalls are not counted, so the share at one instruction a cycle is a floor.

| Mode | Average a callback | Largest | Share (average / largest) |
|---|---|---|---|
| hot Organ, Mono / Chord | 95,108 / 87,286 | 145,016 / 98,950 | 6.6 / 6.0 %, 10.0 / 6.8 % |
| hot Strings, Mono / Chord | 69,985 / 69,644 | 96,435 / 79,690 | 4.8 / 4.8 %, 6.7 / 5.5 % |
| hot Drone, Mono / Chord | 90,332 / 73,434 | 106,519 / 84,757 | 6.2 / 5.1 %, 7.4 / 5.9 % |
| hot Reed, Mono / Chord | 86,537 / 85,385 | 97,628 / 91,569 | 6.0 / 5.9 %, 6.8 / 6.3 % |
| hot Metal, Mono / Chord | 59,567 / 68,647 | 67,234 / 74,440 | 4.1 / 4.7 %, 4.7 / 5.1 % |
| hot Chiptune, Mono / Chord | 57,481 / 63,985 | 64,983 / 70,087 | 4.0 / 4.4 %, 4.5 / 4.8 % |
| hot Grain, Mono / Chord | 59,687 / 68,524 | 67,426 / 74,518 | 4.1 / 4.7 %, 4.7 / 5.2 % |
| hot Noise, Mono / Chord | 50,842 / 63,220 | 58,392 / 70,048 | 3.5 / 4.4 %, 4.0 / 4.8 % |
| hot sequence | 101,366 | 121,643 | 7.0 %, 8.4 % |
| feedback: the sixteen hot modes | 54,203 (Noise, Mono)–98,103 (Organ, Mono) | 60,826 (Noise, Mono)–**147,954** (Organ, Mono) | 3.7–6.8 %, 4.2–**10.2 %** |
| typical | 71,602 | 79,923 | 5.0 %, 5.5 % |
| stopped | 5,859 | 5,889 | 0.4 % |
| 0.4.8, nine hot modes in Analog: Organ and Drone in Mono, every other model in Chord | 67,198 (Noise, Chord)–100,565 (Organ, Mono) | 74,080 (Noise, Chord)–150,899 (Organ, Mono) | 4.6–7.0 %, 5.1–10.4 % |
| the same, Hot with Filter Drive and Reso Comp at 100 % | 70,358 (Noise, Chord)–102,354 (Organ, Mono) | 77,599 (Noise, Chord)–152,633 (Organ, Mono) | 4.9–7.1 %, 5.4–10.6 % |
| hot Organ in Mono with feedback, Hot, Drive and Reso Comp at 100 % | 108,727 | **158,703** | 7.5 %, **11.0 %** |

On the SP-16 the pages add about 1,480 guest instructions to every callback (0.4.0). Without that, the hot modes are
2–10 % under 0.2.0 (Reed the most) and typical 5 %, for the same reason; stopped is 3 % over. The first callback, where a patch's values all arrive at once, is counted apart: 72k (typical) to 171k (the hot
sequence), 11.8 % at most (0.4.6: 74k to 191k, hot Drone in Mono, 13.2 %; 0.4.5: 118k to 243k, 16.8 %; 0.4.4: 119k to 249k, the hot sequence, 17.3 %; 0.4.3: 89k to 174k, 12.0 %). 0.4.3 against 0.4.1, as on the MPC: hot Noise 56 % less in Mono and 9 % less in
Chord, Reed 18 % more in Mono and 7 % in Chord, Drone 11 % and 6 %, the rest within 3.1 %, stopped 6 % more (330
guest instructions). 0.4.2's review fixes account for 0.2–1.1 % of it, and 0.4.3's glides for 190 guest instructions
a callback.

0.4.4 against 0.4.3, average and largest callback: hot Organ in Mono 2.1 and 3.4 times (21.8 % at its largest, 22.0 %
with feedback), now the dearest; Drone in Mono 2.0 and 2.1, the sequence 2.1 and 2.4, Strings in Mono 1.4 and 1.8,
Organ in Chord 1.6, Strings and Drone in Chord 1.3–1.4, typical 1.38 and 1.40. The other five models are within
0.6 %, stopped 1.9 % (110 guest instructions). hot Organ's largest callbacks are most likely where the most corners
pass at once, with Character's envelope and LFO both near the top and a full Spread's upper strands high: a corner
costs the same wherever it falls, and the corners a step passes grow with Character and pitch (inferred, not
measured callback by callback).

0.4.5 against 0.4.4, the same sound: on the SP-16, Organ's corners, three residuals each (the ramp, the curve and the
jerk), are worked four at a time in NEON's four lanes. Each lane does the scalar form's operations in the same order,
and NEON rounds to nearest and flushes denormals to zero, so a lane gives the scalar bits wherever the scalar unit
does the same; the build checks the FPSCR at each of Organ's stretches and takes the NEON path only then (the
plug-in sets flush-to-zero for each block). Hot Organ in Mono costs 13.3 % less on average and 25.4 % less at its
largest callback (315,615 to 235,297 guest instructions, 21.8 to 16.3 %), with feedback 13.1 and 25.2 % (318,550 to
238,232); the sequence 13.4 and 17.0 %, Organ in Chord 3.0 and 1.8 % (with feedback 2.9 and 2.8 %), typical 1.1 and
0.9 %. Compared callback by callback (1,378 a mode: hot Organ, Strings and Drone in Mono and Chord, the sequence,
typical, and the feedback modes of Organ, Strings, Drone and Reed in Mono), none costs more than in 0.4.4. Strings',
Drone's and the other models' modes, stopped and the SP-16 pages cost the same to the instruction. Hot Drone in Mono
is now the dearest on average (162,584), hot Organ in Mono at its largest. Baseline `build/Echelon-sp16.clap` 0.4.4
SHA-256 `6a574b36…13b1`, 0.4.5 `06da6111…e8e0`. Strings' and Drone's corners need one residual each and keep the
scalar form. The MPC build is 0.4.4's byte for byte but for the version and the build id.

0.4.6 against 0.4.5, the same sound: on the SP-16 more of the work goes four at a time in NEON, each lane the scalar
form's operations in the same order, and only where the FPSCR rounds as NEON does, as in 0.4.5. Every folder's steps
work out their wave four at a time; Strings' and Drone's corners go four at a time as Organ's do; Organ's residuals
are written by hand in NEON (the compiler's form spilled about half of its 420 instructions). The spring's loop runs
once a segment, after its samples: all it reads lies at least 170 samples back, past anything a segment of 16 writes,
so only its two taps are read sample by sample, and its dispersion runs a stage a NEON register. Smaller cuts: scratch
buffers cleared by NEON stores instead of `memset` through the library, the FPSCR read before a folder's loop sets up,
and Noise's and Reed's per-sample state held in registers. Average and largest callback against 0.4.5: hot Organ in
Mono 36.7 and 35.4 % less (235,297 to 152,011 guest instructions at its largest, 16.3 to 10.5 %), with feedback 36.0
and 35.0 % (238,232 to 154,946); Organ in Chord 35.9 and 32.8 %, Drone in Mono 30.7 and 31.1 %, in Chord 26.4 and 23.4
%, Strings 27–28 and 24–25 %, the sequence 35.5 and 34.0 %, typical 38.0 and 35.8 %; the other five models 9–15 % on
average and 8–13 % at their largest (about 7,500 a callback of it the spring's, in every mode that plays), stopped 8
guest instructions. The first callback is 5–37 % less (the folders' modes 15–37 %). Compared callback by callback
(1,378 a mode, all 35 modes of `tests/bench.cpp`), none costs more than in 0.4.5. The SP-16 pages cost the same to the
instruction and their 28 pictures are 0.4.5's byte for byte. Baseline `build/Echelon-sp16.clap` 0.4.5 SHA-256
`06da6111…e8e0`, 0.4.6 `665a12da…86a4`. The MPC build is 0.4.5's byte for byte but for the version and the build id.

0.4.7 against 0.4.6, the same sound: on the SP-16 the folders' busiest code is written by hand in asm, the same
operations on the same values in the same order. Every folder's steps (each step's phase and the corners it passes)
go two a turn, each step of the pair with its own copy of what follows a crossing. Strings' and Drone's corners are
worked out in one kernel that adds each corner's residuals straight into their sums, Drone's four or more in one loop
and its two or three with none, and their waves go into the twice-rate sum as they are made. Average and largest
callback against 0.4.6: hot Drone in Mono 20.3 and 20.8 % less (133,720 to 105,842 guest instructions at its largest,
9.3 to 7.3 %), with feedback 19.7 and 20.9 %; Drone in Chord 11.6 and 10.2 %, with feedback 11.2 and 10.0 %; Strings
9.7–10.2 % on average and 8.8–12.7 % at their largest; Organ 2.2–3.7 % and 1.8–5.0 %; the sequence 3.6 and 3.9 %,
typical 2.2 and 1.9 %. Reed, Metal, Chiptune, Grain, Noise and stopped cost the same to the instruction. Compared
callback by callback (1,378 a mode, all 35 modes), none costs more than in 0.4.6. Hot Organ in Mono is again the
dearest of the models on average (94,606) and at its largest (144,462). The SP-16 pages cost the same to the
instruction and their 28 pictures are 0.4.6's byte for byte. Baseline `build/Echelon-sp16.clap` 0.4.6 SHA-256
`665a12da…86a4`, 0.4.7 `9f2783ae…60c5`. The MPC build is 0.4.6's byte for byte but for the version and the build id.

0.4.8 against 0.4.7, at the new controls' defaults (the same sound): Filter Style, Filter Drive and Reso Comp at
Digital, 0 and 0 keep their code out of the loop, but the checks that keep it out (one a segment, a few a control
tick) and what the compiler lays out around them cost more in every mode. On the SP-16, the average callback 374
(Reed, Metal, Chiptune, Grain, Noise) to 598 (Drone in Chord) guest instructions more, 0.4–0.8 %; the largest 394 to
677 more; stopped 54. Compared callback by callback (1,378 a mode, all 35 modes), every callback costs more, by at
most 677. On the MPC, 368–393 instructions a block more in every hot mode and typical (0.15–0.41 %), stopped 56. The
styles' own cost, against Digital at the same settings: on the SP-16, Analog 3,978–5,549 guest instructions a
callback more on average (5.7–8.7 %), Hot with Filter Drive and Reso Comp at 100 % 7,137–7,894 (7.6–12.0 %), at most
10,624 (hot Organ in Mono with feedback, whose largest callback is then 11.0 % of the A9 at one instruction a cycle,
from 10.2 %); on the MPC 4.4–7.3 % and 5.3–9.4 %. With both resonances at 100 % Analog costs nothing more (its
saturation has faded out there), but Reso Comp at 100 % still runs Filter Style's code. Baseline `build/Echelon-sp16.clap`
0.4.7 SHA-256 `9f2783ae…60c5`, 0.4.8 `b58c151d…ec6a`; the first callback was not measured again.

**0.4.13** costs 178–882 guest instructions a callback more on the SP-16 (0.3–1.2 %) with Character still, 49 stopped,
for the glide and the transpose; the largest 189 to 1,099. While Character moves, Metal, Grain and Noise take
1.8–2.0 % more than 0.4.11 did for the same drag, at most 1,735 at their largest (0.1 % of a callback's time).

**The pages.** A frame of each page's paint, as its host paints it. MPC (`tools/bench.sh`, callgrind, a frame every
40 ms; 72 M cycles of one A55 core between frames):

| PLAY moving (Sequence, the song playing) | PLAY, K1 turning | PLAY at rest | STEPS playing | KEYS, K1 turning | FILTER, a value edited | a whole repaint |
|---|---|---|---|---|---|---|
| 785,012 | 860,886 | 1,742 | 147,132 | 503,838 | 458,475 | 829,716 |

(0.4.8: FILTER with a value edited 4.5 % more than in 0.4.7, for its nine rows; the rest within 734 instructions.)

SP-16 (`tools/bench-sp16.sh`, guest instructions under qemu-arm as a Cortex-A9, a frame every 33 ms, DriftOS's
fastest: 32.9 M cycles of the 996 MHz A9 between frames; average / largest; measured on 0.4.8, and 0.4.7 within
31–882 guest instructions a frame):

| PERFORM moving | PERFORM, an XY drag | PERFORM at rest | STEPS playing | KEYS, E1 turning | SOUND, F1 Cutoff turning | a whole repaint |
|---|---|---|---|---|---|---|
| 1,742,002 / 2,279,556 | 1,470,174 / 1,930,510 | 1,581 | 374,616 / 1,694,795 | 1,230,633 / 1,454,382 | 843,545 / 1,063,160 | 1,770,284 / 1,873,843 |

These are 0.4.13's: PERFORM moving 11.3 % less on average and 17.9 % less at its largest than 0.4.11, an XY drag 37.8
and 29.9 % less, KEYS 25.9 and 19.5 %, SOUND 32.2 and 23.4 %. A drag with a finger down, its lines and its two values
drawn too, takes 1,458,864 / 1,853,491. The strands are drawn as they were, at the same times.

At one instruction a cycle the busiest SP-16 frame is 6.9 % of the time between frames, on the host's UI thread,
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
  0.4.2's switches: a Model change while idle takes effect at once, a note from rest starts in the new Model and F1
  Mode, a change in the release tail or while held fades through and is done 7 ms on (Play Mode too), F1's crossover
  ends within 4 ms, reset and settle finish both; Noise's table against its register from every state. The review's
  cases: key plates latched from Mono play as from Chord and fade through to Chord's slots; Model, F1 Mode, both
  cutoffs and Drive (and in 0.4.3 Tune and Spread) sent with a note after the voice ended are in place for it in
  either order; a slot coming into the band from over the top ramps in. 0.4.4's folder: each of the six-point
  residuals is the derivative of the next, continuous, and falls to 0 three samples out, the kernel's moments 1 to 3
  are 0, the six-step forms the folder evaluates give the residuals' own values, its branch-free fold is the folder's
  to the bit and its asin (no libm call) within 1e-7 of a turn, and the half-band filter passes 1, 10, 15 and 20 kHz
  within 0.01 dB and holds every 500 Hz from 28 to 47.5 kHz 90 dB down. 0.4.8's Filter Style row: Analog and Hot
  lower a resonant note's peak against its root (Hot by more) at the same level within 0.2 dB, Reso Comp lifts the
  root over 3 dB and takes the peak down over 5; Drive is the level into the saturation (Analog at Drive 50 % is Hot
  to the sample, Hot at 50 % Analog at 100 %) and raises Analog's third harmonic; at Resonance 0 Reso Comp moves
  nothing; F2 alone (F1 open) takes the style; Hot switched back to Digital while a note sounds plays Digital's peak
  again (within 0.05 dB), and Reso Comp set back to 0 stops its shelf within 0.5 s; a quiet note in Analog plays as in
  Digital, the difference over 80 dB under it; Digital's Drive moves nothing at 80 % Resonance; from 90 % every style's
  self-oscillating tone is Digital's (within 1 cent and 0.1 dB at 90 %, to the sample at 100 %), and Drive at its top
  lowers it 11–13 dB at the same pitch; the runaway's bound
  and its limiter hold with Reso Comp at 100 % (Digital, and Hot driven), its level within 4.5 dB of its own.
  0.4.13: Character's glide (a drag plays the same in blocks of 1 to 4,096 frames, in place at once for a load and
  from silence, the ramps ended half a second after the knob, no click in the next note after a move in a rest); the
  host's transpose in every Play Mode, on held notes, latched keys and the Drone, and at the ends of the keys; and the
  sequence taking its place from the song's when the transport stops and starts again in the middle of a pattern, in
  all four directions.
- `tests/quality.cpp` (0.4.2): `make quality` prints the clicks, the zipper sweeps, the DC, the aliasing table and
  (0.4.4) the top of the band ("Sound quality"), `quality alias Organ Reed` only those models. `make test` runs
  `quality check`, its 53 limits.
- `tests/host.cpp`: the built plug-in loaded from its file and played as hdslaveOS plays it: parameters and their
  texts (Spread's "st" and "%"), no hardware names, state and presets, block sizes 1/37/64/128/4096 alike (and in
  0.4.4 a passage through the folders: Spread moved while a note sounds, Play Mode and Model switches, out to Reed
  and back into Organ while a note sounds), same-frame
  notes and on-on-off, the host's silence storm, loads taken whole or not at all, settings sent with a note, the
  feedback (dies away up to 75 %, runs away and holds past it, silent after CC 120), Width, pitch at 44.1/48/96 kHz,
  the tail; all 75 parameters at their fixed ids and their texts, the state (75 pairs; a 0.4.7 state of 72 pairs
  loads, with Filter Style's row at Digital, 0 and 0) and thirteen presets; the
  sequence through the process call alike at blocks 1/37/64/128/4096 on both clocks, its own clock asking for every
  block (and none on the host's clock stopped), a flush that starts it asking too, a CC storm.
  The two pages (0.4.0), each through its own extension as its host calls it (0.4.8: the FILTER page's cursor to
  Filter Style and back, twelve encoder pages and no thirteenth, the ninth bank by a tap and by SELECT): every page's K1–K3 or encoder page,
  a partial repaint equal to a whole one pixel for pixel (between two animation poses too, and at rest after a
  tail), the rest after 4 s with nothing drawn or asked for, each input's values told to the host (on the SP-16 inside
  their gestures, the XY drag in one pair, a drag longer than the queue's room still in order, a refused report waiting
  in order), the state marked changed once an edit is complete (a key plate's Play Mode too), the Drone held through an
  audition, Ping's pulse after a rest, ERASE through both hosts' keys(), a later SP-16 surface version. The MPC
  page's ways in without Shift+Push (0.4.1): PING past ENV rings the spring and moves no chip; the MENU stop (where
  the wheel stops and turns back, K1–K3 on step 8), Copy and Paste armed for one Push and silent, the next Push an
  audition again, Undo Paste, an empty Undo that does nothing, CANCEL and another page letting go of an armed Push.
  0.4.13: `org.sixteen.transpose/1` (0 to the bit as without the call, a key as the transposed key in Mono and Chord,
  the sequence and the auditioned steps moved, nothing saved or told to the host); on the SP-16's page, taps that drift
  (over the neighbour too), the encoders' page shown at every tap on a tab or bank, the two values of an XY drag, and
  every parameter moved on every tab in every Play Mode, what is drawn again and what is left making the whole page. In
  the SP-16 build there is no MPC page to test: its tests are left out, and it must not offer one.
- `tests/fingerprint.cpp`: 161 scenarios hashed to the bit against `tests/fingerprint.txt`; each block-size twin must
  match its 128-frame scenario. 0.4.13 added five and moved none (`character-drag`, Character dragged up and down on
  six models, and four block sizes of it). 0.4.6 added five and 0.4.7 ten, each with the previous version's hashes (below).
  0.4.8 added 33 and moved none of the 122 before them, on the MPC build or the SP-16's (against 0.4.7's own ARM
  build): Analog on a resonant phrase; Hot with both filters resonant, the cutoff swept bottom to top and F1's
  Resonance through its top fifth; Digital's Drive on a self-oscillating filter; Hot driven on a low chord; Reso Comp
  on a Drone through the spring's return, moved, taken off and put back; eight random patches over all 75 parameters
  (`random08-*`); and block-size twins of five of them. 0.3.0 added 43 (the five presets, the sequencer on the host's clock with Stop and a
  jump, the song straight through, Free, a late wrap at 44.1 kHz, jitter, eight random patches over all 72
  parameters, block twins and 44.1/96 kHz twins) and changed 25, all of them by the new models: the eight
  `model-<new model>` scenarios, which played Organ's sound before, and 17 random ones whose drawn Model is one of the
  four (a build in which those four still play Organ, with their trims at 1, changes none of the 64). Reed Chord's
  hashes did not move. The first 0.4.2 build changed 46, each traced to its fix by a build with only that fix in: the Noise mean 9
  (the Noise scenarios and six random ones), the triangle corners 9 (Drone Fifths, Drone and Reed in Mono, six random
  ones), the top fade 11 (six models in Mono at the top of their Spread, five random ones), the cutoff glide 36
  (self-oscillation's cutoff jump and the random ones, with their block twins), the Model and Play Mode fades 31 (the
  random ones, which change both mid-note); the Drive ramp and F1's crossover none. A build with every fix off
  matches all 107 of 0.4.1's hashes. Ten presets (all but Noise Comb and Drone Fifths) and the five sequencer
  scenarios did not move. The review's fixes moved 24 of the same 46 again, all by the top fade's ramp (26 with the
  ramp alone; with the snap, two of them start in place as before); the other three fixes move none, and a build with
  all four off matches every hash of the first 0.4.2 build. Against 0.4.1 the same 46 have moved. 0.4.3's glides
  moved none: no scenario moves Tune or Spread while a note sounds. 0.4.4's folders moved 55, every scenario that
  sounds Organ, Strings or Drone with the oscillators open: the six presets on them (Init, Folded Stack, Step CV
  Sweep, Spring Drone, Folded Strings, Drone Fifths), their six model scenarios, `drone-latch`, `midi`, `lfo-sync`,
  `return-runaway`, `seq-host`, `seq-free`, the 13 random ones whose Model is one of the three at either end, 20
  block twins and four rate twins. None of the other 52 moved: the other six presets, Reed Chord's scenarios and
  their twins among them, and the two that play Organ with Osc Level at 0 (`perc-only`, `self-oscillation`). Of
  the 55, starting the half-band filter clean at every switch (not only at a Model change) accounts for nine on its
  own (five random ones and `random-0`'s block twins), all moved by the folder anyway. Reworking the folder for speed
  (each corner smoothed once, as the phase passes it, not looked for at every step) moved the same 55 and no other.

`./build.sh sanitize` runs them under AddressSanitizer and UBSan. `make sp16 sp16-test` in `sp16-toolchain:gcc11-egl`
builds the ARMv7-A object (`build/Echelon-sp16.clap`, glibc 2.13 symbols) and runs the host tests on it under
qemu-arm. From 0.4.5 it also builds the same plug-in without its NEON path (`-DECHELON_NO_NEON`, never shipped), from
0.4.6 one with its NEON paths compiled but none taken (`-DECHELON_NEON_FALLBACK`, as where the FPSCR does not round as
NEON does), and runs the fingerprint scenarios on all three builds under qemu-arm as a Cortex-A9. Every hash
must match across the builds. The 163 SP-16 scenarios include the 161 from 0.4.13 and a zero-Spread Organ
drag rendered in both 128-frame and 37-frame blocks. The two block sizes must also match each other.
A NEON coefficient off (7/181 for 7/180), the NEON residuals added as 0, or each corner given its neighbour lane's
residuals each moves 14 of them; the unchanged copy moves none. Each of thirteen builds broken in 0.4.6's paths moves
at least five: a residual constant off, one of its sums added for subtracted, its stores swapped, Strings' and Drone's
middle residual taken from the wrong side, a sine coefficient changed in its last digit, the spring's filter state not
written back, its taps a sample late, each of the three scratch buffers cleared short, Noise's or Reed's held state not
written back, and the spring's wobble left behind after a clear inside a segment. That last one only `sound-off-replay` and its four
block-size twins catch (All Sound Off between a tick's frames, then notes through the spring again), added in 0.4.6
for it with 0.4.5's hashes. Of 21 builds broken in 0.4.7's new code (each built from the
commit's tree), 20 move at least one hash or stop the run: a corner constant off, k1 from the wrong lane, the
corners' lanes turned wrongly, a sum in the four-corner loop subtracted, a corner's slope or step read from its
neighbour's record, the loop ending early, three corners taken as two, four taken as two, a step's j or its return to
the wrong step of the pair, the stop past the last corner never set to 1 or set at the wrong corners, Strings' saw
step marked as a corner, the wave's shape, fold, gains or sum, and a corner exactly at the phase passed a step late,
at a step's first test (23 scenarios: 18 of the earlier ones, and `fold-corner-step` with its twins) or after another corner in the same step. That
one moves only `fold-corner-tie` and its four block-size twins, added in 0.4.7 for it, with `fold-corner-step` and its
twins, all with 0.4.6's hashes: Drone at
Character 0.5 (corners at 0, at the odd sixteenths and at 0.5) at 14,080 Hz, one note whose phase steps exactly an
eighth (passing a corner and landing on the next) or a sixteenth (landing on every corner). The 21st, a two-step tail
that loads the next Chord gain into the lane it never stores, is the same sound by construction. Each of five deliberately broken builds (the Drone gate, CC 123 clearing the plates, no rest snap, ramps
restarted per segment, a tripled Return) fails at least one test or fingerprint scenario, and so does each of
thirteen that undo one part of the lineage changes (the interval; the filter's saturation, its negative damping, its
seed, 0.2.0's first saturation level; Phase 1's Return top, no return limiter, a limiter not scaled by the filters, a
limiter below 75 %, no loop seed; the envelope opening the VCA in Drone, no restart when latched; Phase 1's fall),
and each of sixteen for the sequencer and the new models (a late wrap replayed, swing ignored, Chance by frame,
jitter taken as jumps, no keep-awake, the preview not handed over, a gate the whole interval, Chiptune's offset kept,
Quantize ties down, a host echo ending Undo, Audition moving the playhead, Stop keeping the gate, a regrid skipping
the due step, Reset ignored, Free ignoring Seq Rate, the step gate not held). Each test for the second review's
findings failed on the build before its fix, and the Clock Div one fails when the regrid keeps the old grid's count.
0.4.2's: a switch that reset leaves running, a Model change while idle that waits for a tick, and a from-rest rule
that counts only an idle voice each fail one switches check; a Noise table 32 steps long (one short of a rounded-up
sample) fails the table's. The review's fixes, each taken out alone: key
plates that do not switch fail two switches checks, no snap after the voice ends fails five, chord notes that restart
the Mono stack's slots fail the two new click limits, and a top gain that jumps fails the ramp's check. The first try
at the ramp, a slot left out once its gain reached 0 mid-segment, failed the block-size check (where the host's
blocks split decided how far its phase ran on). 0.4.3's: 0.4.2's engine and a build whose Tune and Spread do not
glide each fail the two pitch-jump limits; glides that do not snap after the voice ends fail the Tune and Spread
order checks; 0.4.1's engine fails all 23 quality limits. 0.4.4's: 0.4.3's engine fails its eight quality limits; a
half-band filter cleared only at a Model change fails the Mono to Chord click limit (−48.7 dB); the plain cubic
B-spline in place of the six-point smoothing fails two folder-kernel checks (its second moment is 1/3), the
half-band filter with two coefficients swapped fails six, one residual coefficient off fails two (continuity and
the derivative chain), and a half-band filter that forgets its state at each segment fails the block-size checks of
both passages. Its review and rework: one coefficient off in a six-step form, a fold off by 1e-5 and an asin
coefficient off each fail their check, a half-band coefficient off by 3e-5 fails the stopband sweep (−86.5 dB at
29.5 kHz), Strings' step negated or smoothed on one side fails the two new Strings limits, Organ without its curve and
jerk terms fails Organ at Spread 1, Character 0.5, C7 (−26.3 dB), and a state load that clears the half-band filter
fails the new click limit (−29.1 dB). A folder with no carry into the next stretch, no look ahead past its end, one
step of look ahead, or the carry taken after the look ahead fails the block-size checks of both passages, and so did
the rework's first form, which placed each corner from the start of its stretch. 0.4.8's: each of 18 builds broken in
Filter Style's row fails `make test`. Sixteen fail the unit or quality tests: Analog and Hot with no knee, the knee's
fade over Resonance stretched to the top, Digital given a knee by Drive, no shelf, Drive not raising Resonance's
saturation, the limiter scaled by Reso Comp's lift, no ceiling over the cutoff, Reso Comp switched instead of glided
(or snapped to its value at every tick), the styled path not taken for F2's knee alone or for Reso Comp alone, the
shelf's glide never ticked, Reso Comp's flag never set or never cleared, a knee left on the filters once Filter Style
is back at rest, and the knee's flag stuck off. Two, the return's bound and its passband gain without Reso Comp's lift,
pass those tests (the bound is a worst case the tests' loops do not reach) and move `reso-comp` and its block twins
and three to eight of `random08-*` in the fingerprints. Inlining (`-fopt-info-inline-optimized`, against 0.4.7's
tree): only the new code's decisions differ, but two old ones, both shown to move no hash on either build.

## Install

The MPC build goes to `Melodee/Plugins/hdslave/hdslave Echelon.clap` on the card, and the
SP-16 build (`build/Echelon-sp16.clap`) to `Plugins/` at the root of DriftOS's stick.

The SP-16 build (`make sp16`, `-DECHELON_SP16`) leaves out what only an MPC host uses: the MPC page, its host
extensions and the pad map. `tools/package-sp16.sh <sp16plugins checkout>` makes its release ZIP,
`build/Echelon-<version>-SP-16.zip`, whose contents are dragged into `Plugins/`: `Echelon.clap`, and in `Echelon/docs/`
the [SP-16 guide](docs/control-guides/sp16/README.md) and the licences of what is in it.

Copy `assets/picker.png` beside it as `hdslave Echelon.png`: hdslaveOS 1.1 shows it in the Plug-ins picker. Other hosts
ignore it.
