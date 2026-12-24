# Echelon on the SP-16

Echelon is an eight-oscillator synthesizer: one model played as a stack (Mono) or as up to eight notes (Chord), a
percussion voice, two filters, a spring reverb that can feed back, and an eight-step sequence of its own. This guide is
for **0.4.13** on a PLUGIN track.

## Install

Unzip the download on your computer. On the USB stick you start DriftOS from, open the `Plugins` folder (make it at the
root of the stick if there is none) and drag `Echelon.clap` and the `Echelon` folder into it. If the computer asks,
replace the older copies of these two. This guide and the licences are in `Echelon/docs/`; the older
`PluginDocs/hdslave Echelon-docs/` can be deleted. Then choose **hdslave Echelon** on a PLUGIN track. Projects saved
with an earlier version open with the same sound; a Character moved under a sounding note glides where it stepped.

## What the notes play

**Play Mode** decides what a key does.

| Play Mode | A key plays | Good for |
|---|---|---|
| Mono (the default) | its own pitch, on all eight oscillators | basses, leads, drones. One note at a time; let go of the newest and the one still held comes back |
| Chord | its own pitch, on one oscillator each, up to eight | chords |
| Sequence | one of the eight steps, as the step is set | trying steps out while the sequence is stopped or running |

Use **Mono** or **Chord** to play Echelon from the pads, a keyboard or the sampler's own patterns at the pitch of each
key.

In **Sequence** the key picks the step, not the pitch. Sixteen keys make a bank: the first eight play steps 1 to 8, the
next eight play them again. Each bank up or down moves the steps an octave.

| Keys (MIDI notes) | Steps | Octave |
|---|---|---|
| 0–3 | 5–8 | −2 |
| 4–11, 12–19 | 1–8, 1–8 | −2 |
| 20–27, 28–35 | 1–8, 1–8 | −1 |
| **36–43**, 44–51 | **1–8**, 1–8 | as set |
| 52–59, 60–67 | 1–8, 1–8 | +1 |
| 68–75, 76–83 | 1–8, 1–8 | +2 |
| 84–91, 92–99 and every key above | 1–8, 1–8 | +3 |

A step plays with its own Pitch, Gate Type and Velocity (times the velocity you play). A step set to Rest sounds its
voice, so you can hear its pitch. Trying a step does not move the sequence.

**Transpose.** The track's transpose moves everything Echelon starts from then on: notes and chords in Mono and Chord,
the sequence's own steps and the steps you try out in Sequence, where the same key still picks the same step. A note
that is sounding keeps its pitch. This needs a sampler version that gives plug-ins the transpose apart from the keys;
an older one transposes the keys themselves, which in Sequence picks other steps.

## The screen

A rail of tabs at the top, the tab's controls in the middle, and a status row at the bottom: the encoder page, the
clock and tempo, the oscillators sounding, the output level.

A tap acts when you lift your finger. If the finger drifts a little, the control you pressed still acts, never the one
beside it. Slide off the control and well away before you lift to cancel.

Tap a tab, even the one in view, to bring its page back to the encoders.

| Tab | Touch | SELECT turn / push | Encoders 1–6 (with SHIFT: 1, 2) |
|---|---|---|---|
| PERFORM | MODEL, PLAY MODE and ENV take their next choice and play it; AUDITION plays a note, a step or the Drone. The field: drag across for Spread, up for Character | picks one of the four / does it | Spread, Character, F1 Cutoff, F2 Cutoff, Spring Return, Perc Level (F1 Resonance, Spring Mix) |
| STEPS | a column picks its step; COPY, PASTE, UNDO | the step / plays it | the step's Pitch, Gate and Velocity, then Seq Rate, Swing, Chance (Length, Direction) |
| KEYS | a plate holds its note or lets it go; CLEAR lets all go | the plate / holds it | the plate's pitch, Attack, Decay/Release, F1 Cutoff, F2 Cutoff, Spring Mix (Spread, Character) |
| SOUND | nine banks of six controls | the bank / plays a note | the bank's six |

On the rail, **PING** strikes the spring. **PREVIEW** plays the sequence while the sampler is stopped, and is dim when it
cannot. **REL DRONE** appears while a Drone is held, and lets go of it.

**In the field**, the two values stand in a corner away from your finger while you drag. What the vertical direction
does depends on the model: Fold on Organ, Strings, Drone and Reed; FM Depth on Metal; PWM Depth on Chiptune; Short
Delay on Grain and Noise. In Chord, Spread is stored for Mono and does not change the chord.

### SOUND's banks

| Bank | Encoders 1–6 |
|---|---|
| VOICE | Play Mode, Model, Tune, Spread, Character, Glide |
| MIX / PERC | Osc Level, Perc Level, Mixer Drive, Perc Pitch, Perc Tone, Perc Decay |
| FILTERS | F1 Mode, F1 Cutoff, F1 Resonance, F2 Cutoff, F2 Resonance, Key Track |
| ENVELOPE | Env Mode, Attack, Decay/Release, Chord Retrig, Env to F1, Env to Character |
| LFO | LFO Shape, LFO Rate, LFO Sync, LFO Slew, LFO to Pitch, LFO to F2 |
| SPRING | Spring Mix, Spring Return, Spring Width, Spring Tone, Spring Decay, Output |
| CLOCK | Seq Run, Seq Rate, Clock Div, Seq Sync, Swing, Chance |
| MOD / PATTERN | LFO to Spread, LFO to Character, Env to Spread, Length, Direction, Quantize |
| FILTER STYLE | Filter Style, Filter Drive, Reso Comp, Mixer Drive, F1 Resonance, F2 Resonance |

## The sequence

1. Set **Play Mode** to Sequence.
2. On STEPS, set each step's Pitch, Gate and Velocity. Gate is Rest, Voice, Perc (the percussion alone) or Both.
3. In SOUND, CLOCK, turn **Seq Run** on.

With **Seq Sync** on Host the sequence plays while the sampler plays, and its place comes from the song's: step 1 at
the top, the right step when you start in the middle or when the track comes back from a mute that stopped it. With
Seq Sync on Free it runs on its own clock at **Seq Rate**, whether the sampler plays or not.

**Clock Div** sets how long a step is, **Swing** delays every second one, **Length** and **Direction** set which steps
play, **Chance** how often each one sounds, **Quantize** the scale their pitches snap to.

## Drones and feedback

- **Env Mode Drone** holds the next note until you let go of it with REL DRONE or change Env Mode.
- **KEYS** holds a chord: each plate plays its step's pitch. The first plate puts Play Mode on Chord.
- **Spring Return** past 75 % feeds the spring back into the mixer hard enough to sustain itself. Turn it down to stop
  it.
- A filter's **Resonance** past 80 % plays a tone of its own.

## If something sounds wrong

| You hear | Look at |
|---|---|
| Keys play the same few pitches | Play Mode is on Sequence: set it to Mono or Chord |
| No sequence | Play Mode Sequence, Seq Run On, and the sampler playing (or Seq Sync on Free) |
| A tone that does not stop | a held Drone (REL DRONE), a held plate (KEYS, CLEAR), Spring Return past 75 %, Resonance past 80 % |
| A chord that does not follow Spread | Spread belongs to Mono |

The licences of Echelon and of the code in it are in the `licenses` folder beside this guide.
