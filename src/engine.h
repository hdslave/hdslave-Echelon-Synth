// Echelon's sound, with no CLAP in it: eight oscillator slots in one of the models, the percussion voice, the mixer
// and its drive, F1 (12 dB low or high pass) into F2 (12 dB low pass), the shared VCA, and the dispersive spring tank,
// whose return feeds the mixer again. One envelope (AD, AR or Drone) and one LFO modulate it through fixed routes.
//
// Timing: every decision is made at a sample. The control values (pitches, cutoffs, fold, LFO, level ramps) are worked
// out at control ticks, every 16 frames counted from activation, and the pitches and cutoffs again at any event's
// frame. Nothing changes at the edge of a block, so the output does not depend on how the host cuts its blocks.
//
// Phase 1 of ../Plans/echelon-synth-plan.md: the Organ, Reed, Metal and Noise models, Mono and Chord, the Drone latch
// (D1) and the key-plate latches (D2). 0.2.0 began Phase 2 with the four lineage changes
// (../Plans/echelon-lineage-check.md): Spread as an interval on all but Organ and Strings (L1), filters that
// self-oscillate and a Return that can run away, held by a limiter (L2), Drone holding the VCA while the envelope runs
// on (L3), and a deeper, slower percussion fall (L4). 0.3.0 adds the other four models (Strings, Drone, Chiptune,
// Grain) and the eight-step sequencer (Play Mode Sequence), its clock following the host's place (Host sync) or its
// own tempo (Free).
#pragma once

#include "dsp.h"
#include "params.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace echelon
{
constexpr int slotCount = 8;
constexpr int tickFrames = 16;
constexpr int monoStackSize = 16;
constexpr float chokeSeconds = 0.0015f; // a choke or a sound-off fades the sound out over this long
constexpr float slotAttackSeconds = 0.002f, stealSeconds = 0.003f;
// Switches that would step the sound while it plays (0.4.2, measured by tests/quality.cpp). A Model or Play Mode change
// fades the oscillators out over switchSeconds, takes effect at the next control tick and fades them back in; F1's
// Mode crosses from one output to the other over filterBlendSeconds. Both fades are S-shaped (smoothstep).
constexpr float switchSeconds = 0.002f, filterBlendSeconds = 0.003f, topRampSeconds = 0.001f, pitchKnobSeconds = 0.003f;
// How long after Character's knob last moved the short delay and Metal's FM depth still ramp from sample to sample
// (0.4.13): the time the delay's glide takes to arrive. With an LFO or the envelope on Character it never does, and they
// go back to a step a tick then.
constexpr float characterRampSeconds = 0.5f;
// A slot fades out between topFadeLowHz and topFadeHighHz (both brought under 0.42 of the rate at low rates) instead of
// playing on at 0.45 of the rate, where it only folds back into the band. Reed's triangles' corners are band-limited
// (two-point polyBLAMP) on slots over cornerLowHz, fully from cornerHighHz; under it the triangles are as they were.
constexpr float topFadeLowHz = 15000.0f, topFadeHighHz = 19000.0f, cornerLowHz = 1000.0f, cornerHighHz = 2000.0f;
// The folder (0.4.4, Organ, Strings and Drone; Reed keeps first-order antiderivative anti-aliasing): it reflects the
// slot's wave times the fold gain at every odd number, so the output's slope turns there (a corner). These three models
// run at twice the rate, in steps of half a sample, and a half-band filter brings their sum back to the rate. Where the
// crossings fall in a turn depends only on the fold gain and the wave, so each tick lists them (foldCorners), and each
// corner a slot passes adds the six-point residual of that turn (dsp::blamp6) to the six steps around it: the corners
// are band-limited as an oscillator's steps are (the kernel takes 0.6 dB off corner content at 20 kHz at 48 kHz, 0.8 dB
// at 44.1 kHz). Organ's sine also bends there, so its second and third derivatives' turns are smoothed too. Drone's own
// two corners join the list, and Strings' saw steps with the same kernel's step residual, from fold (g) to -fold (g).
constexpr int foldCornerMax = 14; // fold gains up to 7: crossings of 1, 3 and 5 either way, twice a turn, and Drone's two

// Spread on Organ and Strings: the slots' pitch ratios at full Spread are harmonics 1-8. The six other models take
// one interval between neighbours instead (L1, spreadIsInterval in params.h).
// Measured (tests/unit.cpp's levels, a C3 chord of eight at Init): Strings and Drone sit with Phase 1's four (-11.9 to
// -14.4 dBFS) untrimmed; Chiptune came 4.25 dB over their mean (-13.35) and Grain 5.65 dB under, and are trimmed to it.
constexpr float stringsTrim = 1.0f, droneTrim = 1.0f, chiptuneTrim = 0.6131f, grainTrim = 1.9165f;
inline constexpr float harmonicRatio[slotCount] = { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f };
// Each model's level into the mixer at Osc Level 100 %. Phase 1's four are left at 1: the models' levels follow
// Character differently (README, "Levels"), so no single trim levels them; how they should is for the owner to choose
// by ear. The four 0.3.0 adds are set by measurement to the four's mean level in a chord at Init (below).
inline constexpr float modelTrim[8] = { 1.0f, stringsTrim, droneTrim, 1.0f, 1.0f, chiptuneTrim, grainTrim, 1.0f };
constexpr float chordLevel = 0.62f; // a Chord slot's level, before 1 / sqrt (slots sounding)
constexpr float reedPairRatio = 1.0040508f; // the Reed pair: 7 cents either side of the slot's pitch
// Chiptune: each slot's pulse width swings round 50 % on a slow sine, the slots an eighth of its turn apart, by up to
// chipPwmSpan at Character 100 % (PWM Depth).
constexpr double chipPwmHz = 0.5;
constexpr float chipPwmSpan = 0.42f;
// Grain: each slot's sine comes in bursts, a smooth window ((4u (1 - u))^2, a Hann-like bump, at zero only where one
// window meets the next) repeating at grainLowHz times grainRateStep to the slot's number, the slots starting
// grainPhaseStep of a window apart.
constexpr float grainLowHz = 6.0f, grainRateStep = 1.15f, grainPhaseStep = 0.37f;
constexpr float metalModRatio = 1.41421356f;
constexpr int noisePeriod = 127; // the Noise model's 7-bit shift register repeats every 127 steps: its pitch
constexpr float noiseMean = 1.0f / noisePeriod; // its sequence's mean (64 highs and 63 lows), taken out of the sound
// The register's sequence from state 1, as levels of +1 and -1, run on past its period by the most steps a sample takes
// (32, and 33 when the step carried in and the cap of 32 round up to 33), with its running sums: a sample's mean over
// any span of steps is two lookups (0.4.2). place: where each register state falls in the sequence.
struct NoiseTable
{
    float level[noisePeriod + 33] {}, sum[noisePeriod + 33] {};
    uint8_t place[128] {};
};
constexpr NoiseTable makeNoiseTable()
{
    NoiseTable t;
    uint32_t r = 1;
    for (int n = 0; n < noisePeriod; ++n)
    {
        t.place[r] = (uint8_t) n;
        t.level[n] = (r & 1u) ? 1.0f : -1.0f;
        r = (r >> 1) | (((r ^ (r >> 1)) & 1u) << 6);
    }
    for (int n = noisePeriod; n < noisePeriod + 33; ++n)
        t.level[n] = t.level[n - noisePeriod];
    float sum = 0.0f;
    for (int n = 0; n < noisePeriod + 33; ++n)
        t.sum[n] = sum, sum += t.level[n];
    return t;
}
inline constexpr NoiseTable noiseTable = makeNoiseTable();
// The thump's pitch starts percFallDepth + 1 times over its final pitch (about 3.3 octaves) and falls back with a
// time constant of percFallSeconds (L4, 2026-12-09; Phase 1 had 4 times and 12 ms).
constexpr float percFallDepth = 9.0f, percFallSeconds = 0.040f;
constexpr float mixHeadroom = 2.5f;
constexpr float springIn = 0.5f, springWetTrim = 1.6f;
// Spring Return: up to returnOverStart of the knob the loop's gain at its worst frequency is Return x springLoopMargin,
// so whatever the knobs it dies away (Phase 1's whole range). Past it the gain moves on to springLoopMargin +
// returnOverTop over the loop with the filters at their passband gain and the tank at its mean gain, not their peaks:
// near the top the loop runs away in the filters' passband (sooner at a resonant peak), and the return's limiter holds
// the tone (L2, 2026-12-09).
constexpr float springLoopMargin = 0.8f, returnOverStart = 0.75f;
constexpr double returnOverTop = 0.5;
// The return's limiter, past returnOverStart only: unity to the knee, then soft to the ceiling, both divided by the most
// the drive and the filters can amplify. Where it comes in the return's own level stays under the knee (an eight-note
// chord at full Osc Level reads the same at Return 75 % and 75.25 %, within 0.01 dB). Measured as the demo was, the voice playing with the tone and without it: a loop running away
// raises Init's held note 1.1-2.4 dB (across the cutoffs) to 3.7 dB (Init's own), and the Spring Drone preset 3.9 dB,
// within the 0.9-6.9 dB of the demo's self-sustaining patches (../Plans/echelon-lineage-check.md). The limit is on the
// loop, so a wetter, longer spring raises it more.
constexpr float returnKnee = 0.063f, returnCeiling = 0.098f;
constexpr float startPhaseStep = 0.03f, startPhaseSlack = 0.005f; // a turn; see gatherUnison
constexpr float loopSeed = 1.0e-5f; // the push a loop set to run away gets when nothing circulates
// Resonance past resonanceSatStart (L2): the filter saturates more and more, and its damping falls on below zero, so
// from about 87 % of the knob it holds a tone at its cutoff, at about the same amplitude whatever the cutoff: about
// 3 dB over a held note at Init's levels, as the demo's tone sits over its patches (the amplitude goes as
// 1 / sqrt (resonanceSatTop); the pitch and the waveform do not move with it).
constexpr float resonanceSatStart = 0.8f, resonanceDampingDrop = 0.32f, resonanceSatTop = 7.0f;
constexpr float resonanceBoundFloor = 0.02f; // the return's bound counts any lower damping as Phase 1's top (a Q of 50)
constexpr float limiterKnee = 0.8f;
// Filter Style (0.4.8): Digital is the linear filter; Analog and Hot saturate each filter's band pass into its low
// pass (Svf::runAnalog), with the knee at 1 / styleKnee. Filter Drive raises the level into the filters' saturation by
// up to filterDriveTop (12 dB), with the level taken back after them: the knee and Resonance's own saturation (L2) as
// if the input were that much louder, so it costs nothing a sample. The saturation fades out between 80 % and 90 % of
// Resonance, where the filter's own tone takes over: from 90 % on, every style holds L2's tone (taken on to the top,
// Hot flattened it by 28 cents at 90 %). The knee is held under a
// ceiling that falls as the cutoff rises: the base rate carries less saturation the higher the band pass it works on.
// Measured against the same notes at 192 kHz (Organ, Strings and Chiptune, Spread and Character 50 %, at C3, C5 and
// C7, Resonance 10 % and 60 %: aliasing no worse than the linear filter's, or than -60 dB), the largest knee every
// half octave from kneeCeilingFrom (453 Hz), kneeCeiling: 16 (all of Hot's Drive) there and under, 12 at 640 Hz, 8 at
// 905 Hz, 4 at 1.3 kHz, Analog's 2 from 1.8 to 3.6 kHz, then half as much each half octave, in a straight line
// between, and nothing from 16 kHz (kneeTopOctaves). On that grid at 19 cutoffs from 159 Hz to 14 kHz, five settings
// (1,710 measures), 24 read over that by more than 1 dB. Eighteen, C3 at Resonance 60 % with the cutoff at 1.1-1.5 kHz
// and the knee over Analog's (2-16 dB over): looked at bin by bin at 1.1 and 1.5 kHz, no foldover, but partials the
// saturation makes between Spread's detuned slots, in the 192 kHz render as well, about 10 dB louder at 48 kHz. The
// other six, at C5: Chiptune at 159 Hz under all of Hot's Drive (-46.5 dB against -49.1), Organ at 6.1 kHz in every
// style (-57.9 against -59.9). Sixty more read 0.1-1 dB over.
constexpr float styleKnee[3] = { 0.0f, 2.0f, 4.0f };
constexpr float kneeResFade = 2.0f; // the knee falls to nothing over half of Resonance's saturating range
constexpr double filterDriveTop = 4.0;
constexpr float kneeCeilingFrom = 4.5f; // octaves over cutoffLowHz
constexpr float kneeCeiling[] = { 16.0f, 12.0f, 8.0f, 4.0f, 2.0f, 2.0f, 2.0f, 1.0f, 0.5f, 0.25f, 0.125f };
const float kneeTopOctaves = std::log2 (16000.0f / cutoffLowHz);
// Reso Comp (0.4.8): a low shelf after the filters, an octave under the lower low-pass cutoff, lifting what lies under
// the resonance by part of the louder filter's peak (up to resoCompTopDb at full Resonance), with the whole taken down
// by half of it: the low end comes up by half, the peak goes down by half, and the level stays about where it was.
constexpr double resoCompShare = 0.5, resoCompTopDb = 12.0;
// The sequencer's clock, as Anvil's: a clock less than clockSlack frames away is due now (CLAP gives the song's place in
// steps of 2^-31 beats, so a clock on a block's first frame could otherwise come a frame late, by how the host's
// rounding fell). A place moved by less than a 64th note (jumpBeats, in quarters: hdslaveOS's own jump tolerance) is
// not a jump: the host works the place out from its ticks, up to 0.0021 of a quarter off a straight line, and a
// plug-in two tracks play is run twice a block (host-facts, "Song position").
constexpr double clockSlack = 1.0e-3, jumpBeats = 1.0 / 16.0, jumpSlack = 1.0e-9;
constexpr uint32_t quietTicksToRest = 256; // 4096 quiet frames, and the spring is cleared and stops being worked
constexpr float quietLevel = 1.0e-7f;

class Engine
{
public:
    Engine()
    {
        for (uint32_t i = 0; i < paramCount; ++i)
            knob[paramTable[i].id] = paramTable[i].def;
        for (int s = 0; s < slotCount; ++s)
            ratioOctaves[s] = (float) std::log2 ((double) harmonicRatio[s]);
        for (int n = 0; n <= slotCount; ++n)
            chordNorm[n] = chordLevel / (float) std::sqrt ((double) std::max (n, 1));
    }

    // Activation: the frame count, the LFO's anchor and every sound start again.
    void prepare (double sampleRate, uint32_t)
    {
        rate = std::isfinite (sampleRate) && sampleRate > 0.0 ? (float) sampleRate : 48000.0f;
        rate = std::min (std::max (rate, 8000.0f), 192000.0f);
        tankLength = std::min ((int) (0.0371f * rate), tankSize - 64);
#ifdef ECHELON_SP16
        // Keep just the live history in cache. Even at 192 kHz the 37.1 ms
        // loop plus 48 samples of modulation and the adjacent read fit in
        // 8192. Both stereo taps are shorter. Activation clears the ring.
        tankMask = tankLength + 64 <= 2048 ? 2047 : tankLength + 64 <= 4096 ? 4095 : tankSize - 1;
        tankWrite = 0;
        tankModPhase = 0.0f;
#endif
        tapLeft = (int) (0.0213f * rate);
        tapRight = (int) (0.0297f * rate);
        tankModDepth = 0.00025f * rate;
        topFadeHigh = std::min (topFadeHighHz / rate, 0.42f), topFadeLow = topFadeHigh * (topFadeLowHz / topFadeHighHz);
        topFadeScale = 1.0f / (topFadeHigh - topFadeLow);
        cornerLow = cornerLowHz / rate, cornerHigh = cornerHighHz / rate, cornerScale = 1.0f / (cornerHigh - cornerLow);
        topStep = 1.0f / std::max (1.0f, topRampSeconds * rate);
#ifdef ECHELON_SP16
        // Activation reuses frame numbers. No cursor from the last run is valid.
        std::fill_n (organUntil, slotCount, -1);
        for (int i = 1; i < tickFrames; ++i)
            organShare[i] = (float) (1.0 - std::exp (-(double) i / (0.01 * rate)));
#endif
        characterRampTop = (int) (characterRampSeconds * rate) / tickFrames;
        combHoldStep = 1.0f / std::max (1.0f, switchSeconds * rate);
        for (int s = 0; s < slotCount; ++s) // Grain's window rates: the sample rate's alone
            grainInc[s] = (float) ((double) grainLowHz * std::pow ((double) grainRateStep, (double) s) / rate);
        frameNow = 0;
        lfoAnchorCycles = 0.0, lfoAnchorFrame = 0, songBeats = 0.0, songFrame = 0, hostPlaying = false, walkCycle = -1;
        hostClock = ownClock = ownStartDue = previewing = wasArmed = aligned = resetNext = false;
        seqPosition = ownBase = 0.0, ownFrames = 0, clockedK = 0, lastBlock = 0, lastStep = -1, stepIndex = 0, clockedAt = -((int64_t) 1 << 40);
#ifdef ECHELON_SP16
        coefficientsDirty = true;
        std::fill_n (changed, ParamId::count, true);
        rateCoefficients();
#endif
        dirty = true;
        reset();
        sequencerSwitched();
        settle();
    }

    // A parameter's value (already clamped to its range), at the current frame.
    void set (uint32_t id, float v)
    {
        if (id >= ParamId::count)
            return;
        const float old = knob[id];
        if (old == v)
            return;
        const bool wasDrone = droneMode();
        knob[id] = v;
        switch (id)
        {
            case ParamId::playMode:
                modeChanged (true, wasDrone);
                sequencerSwitched();
                switchOscillators();
                break;
            case ParamId::envMode: modeChanged (false, wasDrone); break;
            case ParamId::model: switchOscillators(); break;
            case ParamId::lfoRate:
            case ParamId::lfoSync: reanchorLfo (old, id); break;
            case ParamId::seqRun:
            case ParamId::seqSync: sequencerSwitched(); break;
            case ParamId::clockDiv: regridWanted = true; break;
            default: break;
        }
#ifdef ECHELON_SP16
        // A pad move must leave other edits pending, even if it comes last.
        // The two axes are read directly at the control tick.
        if (id != ParamId::character && id != ParamId::spread)
            coefficientsDirty = changed[id] = true;
#endif
        dirty = true;
        controlDue = true;
    }

    // Everything that glides takes its target at once: after a state or preset load.
    void settle()
    {
        if (dirty)
            recomputeCoefficients();
        pitchNow = pitchTarget;
        keyTrackNow = lastNote;
        chordNormNow = chordNorm[slotsSounding()];
        lfoSlewed = lfoRaw (frameNow);
        characterNow = knob[ParamId::character], characterRampTicks = 0; // before the short delay's time, which follows it
        combDelayNow = combDelayTarget();
        for (int i = 0; i < smoothCount; ++i)
        {
            const float t = smoothTarget (i);
            smooth[i] = { t, t, 0.0f };
        }
        compDrySmooth = { compDry, compDry, 0.0f }, compLowSmooth = { compLow, compLow, 0.0f };
        compWorking = compLow != 0.0f;
        f1CutoffNow = knob[ParamId::f1Cutoff], f2CutoffNow = knob[ParamId::f2Cutoff];
        tuneNow = knob[ParamId::tune], spreadNow = knob[ParamId::spread];
        f1Blending = false, f1Blend = f1HighPass ? 1.0f : 0.0f;
        finishSwitch (! unheard());
        snapDue = true;
        controlDue = true;
    }

    // A state or preset was loaded: the runtime latches (Drone, the key plates) start released (D1, D2).
    void recalled()
    {
        clearKeys();
        if (drone == DroneState::latched)
            releaseDroneLatch();
        drone = droneMode() ? DroneState::armed : DroneState::off;
        // The preview stops (the plan: a patch and its pattern come back with Drone and the preview stopped); a sequence
        // its own clock plays (Free) starts again from step 1.
        previewing = ownClock = ownStartDue = resetNext = wasArmed = false;
        stepGateOn = false;
        sequencerSwitched();
        updateGate();
        controlDue = true;
    }

    // Every sound and every bit of state off at once (the host's reset, bypass).
    void reset()
    {
        envLevel = envPeak = 0.0f;
        envStage = Stage::idle;
        holdLevel = holdPeak = 0.0f;
        holdStage = Stage::idle;
        percLevel = percPeak = percRamp = 0.0f;
        percStage = Stage::idle;
        monoCount = 0;
        gate = false;
        stepGateOn = false;
        drone = droneMode() ? DroneState::armed : DroneState::off;
        for (int s = 0; s < slotCount; ++s)
            slot[s] = Slot {}, restartSlot (s);
        modPhase = 0.0f;
        std::memset (comb, 0, sizeof (comb));
        combCharacter = -1.0f, combHold = 0.0f;
        thumpPhase = 0.0f;
        percHp = percNoisePrev = 0.0f;
        percNoise = dsp::Noise {};
        clearTank();
        f1.clear();
        f2.clear();
        compState = 0.0f;
        f1Blending = false, f1Blend = f1HighPass ? 1.0f : 0.0f;
        f1CutoffNow = knob[ParamId::f1Cutoff], f2CutoffNow = knob[ParamId::f2Cutoff];
        tuneNow = knob[ParamId::tune], spreadNow = knob[ParamId::spread];
        characterNow = knob[ParamId::character], characterRampTicks = 0;
        restartDue = 0;
        finishSwitch();
        unheardBefore = snapDue = true;
        wetFade = 1.0f;
        wetFading = pingDue = loopSeedDue = loopSeeded = false;
        playModeReport = false;
        quietTicks = quietTicksToRest, tickBusy = false, tickPeak = 0.0f; // nothing sounds: at rest
        controlDue = true;
    }

    // --- Notes ------------------------------------------------------------------------------------------------
    // The host's track transpose (0.4.13, sp16plugins SPEC 4.10), in semitones: every note, chord and step started from
    // now on plays that much higher, the sequence's and the pages' own among them. What sounds keeps its pitch, and the
    // offs and chokes still name the keys as they came. Not a parameter: never saved, 0 until a host says otherwise.
    void setTranspose (int semitones) { transpose = semitones < -127 ? -127 : semitones > 127 ? 127 : semitones; }
    int transposeNow() const { return transpose; }

    void noteOn (int key, float velocity, int channel = 0, int32_t noteId = -1)
    {
        if (key < 0 || key > 127)
            return;
        const NoteAddress address { key, channel, noteId };
        const float v = velocity > 1.0f ? 1.0f : velocity > 0.0f ? velocity : 0.0f; // not a number: 0
        ++triggerCount;
        if (sequenceMode())
            audition (address, v);
        else if (! chordMode())
            monoOn (address, v, shifted ((float) key, transpose));
        else
            chordOn (Owner::midi, address, -1, shifted ((float) key, transpose), v);
        controlDue = true;
    }

    void noteOff (int key, int channel = -1, int32_t noteId = -1)
    {
        const NoteAddress address { key, channel, noteId };
        if (! chordMode())
        {
            const bool top = removeMono ([&] (const NoteAddress& held) { return address.matches (held); });
            if (top && monoCount > 0 && drone != DroneState::latched)
                pitchTarget = lastNote = pitchOfHeld(); // back to the held note, no new attack
        }
        else
            for (auto& s : slot)
                if (s.held && s.owner == Owner::midi && address.matches (s.address))
                    chordRelease (s);
        updateGate();
        controlDue = true;
    }

    // An all-wildcard choke also stops the spring tank and the latches.
    void choke (int key, int channel = -1, int32_t noteId = -1)
    {
        const NoteAddress address { key, channel, noteId };
        if (address == NoteAddress {})
        {
            soundOff();
            return;
        }
        if (! chordMode())
        {
            const bool sounding = removeMono ([&] (const NoteAddress& held) { return address.matches (held); });
            const bool panelDrone = droneNote.channel == -1 && address.key == droneNote.key && address.noteId == -1;
            if (drone == DroneState::latched && droneNote.key >= 0 && (address.matches (droneNote) || panelDrone))
            {
                drone = DroneState::armed; // the matching latched note: the latch goes, the spring rings on
                chokeVoice();
            }
            else if (sounding && drone != DroneState::latched)
            {
                if (monoCount > 0)
                    pitchTarget = lastNote = pitchOfHeld();
                else
                    chokeVoice();
            }
        }
        else
            for (auto& s : slot)
                if (s.owner == Owner::midi && address.matches (s.address))
                    chokeSlot (s);
        updateGate();
        controlDue = true;
    }

    // MIDI from the MIDI dialect: notes, bend, the mod wheel and channel mode.
    void midi (uint8_t status, uint8_t a, uint8_t b)
    {
        const int kind = status & 0xf0, channel = status & 0x0f;
        a &= 0x7f, b &= 0x7f;
        if (kind == 0x90 && b > 0)
            noteOn (a, (float) b / 127.0f, channel);
        else if (kind == 0x80 || (kind == 0x90 && b == 0))
            noteOff (a, channel);
        else if (kind == 0xe0)
            bend = 2.0f * (float) (((int) b << 7 | a) - 8192) / 8192.0f, controlDue = true;
        else if (kind == 0xb0)
        {
            if (a == 1)
                wheel = (float) b / 127.0f, controlDue = true;
            else if (a == 120 && b == 0) // All Sound Off: a sound-off path (the plan, "Amp & Drone")
                soundOff();
            else if (a == 121 && b == 0) // Reset All Controllers
                bend = wheel = 0.0f, controlDue = true;
            else if (a == 123 && b == 0) // All Notes Off: held notes only; the Drone latch and key plates stay
                allNotesOff();
        }
    }

    // An all-wildcard note-off: as All Notes Off.
    void releaseAllNotes() { allNotesOff(); }

    // The host's transport at the start of each block (the LFO's Host Sync follows its place).
    void transport (bool playing, double beats, double bpm, uint32_t frames = 128)
    {
        if (! std::isfinite (bpm) || bpm < 1.0)
            bpm = songBpm;
        // Only stopping or changing the stopped sync tempo needs the
        // phase on the previous clock. Read it before updating the anchor.
        const bool anchor = ! playing && (hostPlaying || (knob[ParamId::lfoSync] >= 0.5f && bpm != lfoFreeBpm));
        const double cyclesBefore = anchor ? lfoCycles (frameNow) : 0.0;
        if (playing)
        {
            const double predicted = songBeats + frameDelta (frameNow - songFrame) * songBpm / (60.0 * rate);
            if (! hostPlaying || std::fabs (beats - predicted) > 1.0 / 16.0)
                songBeats = beats, songFrame = frameNow, songBpm = bpm; // a start or a jump
            else if (bpm != songBpm)
                songBeats = predicted, songFrame = frameNow, songBpm = bpm;
        }
        else if (bpm != songBpm)
            songBeats += frameDelta (frameNow - songFrame) * songBpm / (60.0 * rate), songFrame = frameNow, songBpm = bpm;
        hostPlaying = playing;
        if (anchor)
            lfoAnchorCycles = cyclesBefore, lfoAnchorFrame = frameNow, lfoFreeBpm = bpm;
        sequencerTransport (playing, beats, bpm, frames);
    }

    // --- Panel actions: the press path (Phase 3); tests and the preview renders call them now ---------------------
    // A key plate: each press latches or lets go of key `plate` (0-7), at the root plus its Step Pitch. The first latch
    // switches Play Mode to Chord (D2); takePlayModeReport() then tells the caller to report it to the host.
    void keyPress (int plate)
    {
        if (plate < 0 || plate >= slotCount)
            return;
        for (auto& s : slot)
            if (s.owner == Owner::plate && s.plate == plate && s.held)
            {
                chordRelease (s);
                updateGate();
                controlDue = true;
                return;
            }
        if (playMode() != 1)
        {
            const bool wasDrone = droneMode();
            knob[ParamId::playMode] = 1.0f;
            modeChanged (true, wasDrone);
            sequencerSwitched(); // out of Sequence: the sequencer stops, its own clock with it
            playModeReport = true;
            switchOscillators();
        }
        chordOn (Owner::plate, {}, plate, shifted (platePitch (plate), transpose), knob[ParamId::stepVelocity (plate)]);
        ++triggerCount;
        controlDue = true;
    }
    void clearKeys()
    {
        for (auto& s : slot)
            if (s.owner == Owner::plate && s.held)
                chordRelease (s);
        updateGate();
        controlDue = true;
    }
    // Release: the dry voice follows its release, the spring rings on. Drone stays chosen, so the next note latches.
    void droneRelease()
    {
        if (drone != DroneState::latched)
            return;
        releaseDroneLatch();
        drone = DroneState::armed;
        updateGate();
        controlDue = true;
    }
    // Latches the drone now, at the last played pitch, or the root before any note (an Audition with no keyboard).
    void droneLatch()
    {
        if (! droneMode() || drone == DroneState::latched)
            return;
        const int key = haveNote ? (int) lastPlayed : initRootNote; // as it was played, before its transpose
        lastPlayed = (float) key;
        latchDrone ({ key }, shifted ((float) key, transpose), 1.0f);
    }
    void springPing()
    {
        pingDue = true;
        controlDue = true;
    }
    // A step's hit, as the sequencer (Phase 2) will play it: the oscillators, the percussion or both. A Voice hit with
    // no key held is a gate of no length: AR releases at once after its attack.
    void trigger (Gate g, float velocity, float note)
    {
        if (g == Gate::rest)
            return;
        const float played = note;
        note = shifted (note, transpose);
        ++triggerCount;
        const bool voice = g == Gate::voice || g == Gate::both, perc = g == Gate::perc || g == Gate::both;
        if (voice)
            lastPlayed = played;
        if (voice && drone == DroneState::armed)
            latchDrone ({}, note, velocity, false); // the sequencer latches without a key to choke
        else if (voice)
        {
            pitchTarget = lastNote = note, haveNote = true;
            if (drone == DroneState::latched)
                droneNote = {}; // the latch moves to the step's pitch, as for a new note
            triggerEnv (velocity);
        }
        if (perc)
            triggerPerc (velocity, note);
        controlDue = true;
    }
    // The page's local Play and Stop, Host sync only, while the host stands still: the sequence plays on Echelon's own
    // clock at the host's tempo, from step 1, whether Seq Run is on or not. When the host plays, it takes the clock over
    // at its place with one hit on that frame (the plan, "Gate duration and transport"), and the sequence plays on with
    // the song until the host stops or the page's Stop. In Free sync Seq Run is the switch.
    void previewPlay()
    {
        if (! sequenceMode() || knob[ParamId::seqSync] >= 0.5f || hostClock || previewing)
            return;
        previewing = true;
        sequencerSwitched();
    }
    void previewStop()
    {
        if (! previewing)
            return;
        previewing = false;
        sequencerSwitched();
    }
    // Reset: the next step to play is step 1 (the plan, "Gate duration and transport").
    void sequenceReset() { resetNext = true; }
    bool takePlayModeReport()
    {
        const bool r = playModeReport;
        playModeReport = false;
        return r;
    }

    // --- What a page and the tests read -------------------------------------------------------------------------
    int playMode() const
    {
        const int m = (int) (knob[ParamId::playMode] + 0.5f);
        return m < 0 ? 0 : m > 2 ? 2 : m;
    }
    bool chordMode() const { return playMode() == (int) PlayMode::chord; }
    bool sequenceMode() const { return playMode() == (int) PlayMode::sequence; }
    // The sequencer: the step it last played (or holds), whether its clock moves and plays, whether the own clock runs.
    int currentStep() const { return stepIndex; }
    bool sequencePlaying() const { return sequenceArmed() && (hostClock || ownClock); }
    bool previewPlaying() const { return previewing && ! hostClock; }
    // The frame of the sequencer's last clock (counted from activation), and whether a step sounded on it (Chance let it,
    // and it was not a Rest): what a page flashes. Whether a voiced step's gate is still open.
    int64_t lastClockFrame() const { return clockedAt; }
    // The sequencer clock's place in quarter notes (the song's, or its own count from step 1): what a playhead reads.
    double sequencePosition() const { return seqPosition; }
    uint32_t clocks() const { return clockCount; }
    bool lastClockSounded() const { return clockedLoud; }
    bool stepGateOpen() const { return stepGateOn; }
    // The LFO's value as the routes read it (after LFO Slew), from the last control tick.
    float lfoValue() const { return lfoSlewed; }
    // The own clock runs with the host standing still: the host's idle gate would let it sleep between hits, so the
    // plug-in asks for each next block (host-facts, "Sleep").
    bool needsProcess() const { return ownClock || ownStartDue; }
    EnvMode envMode() const { return (EnvMode) (int) knob[ParamId::envMode]; }
    bool droneLatched() const { return drone == DroneState::latched; }
    bool droneArmed() const { return drone == DroneState::armed; }
    float dronePitch() const { return pitchTarget; }
    bool oscillatorsSwitching() const { return switching != Switch::none; } // a Model or Play Mode change fading through
    bool filterCrossing() const { return f1Blending; }                      // F1's Mode crossing over
    bool oscillatorsInChord() const { return chordBuilt; }                  // the oscillators play Chord's slots
    bool controlsGliding() const                     // a cutoff, Tune, Spread, Character, Mixer Drive or Reso Comp on its way
    {
        return f1CutoffNow != knob[ParamId::f1Cutoff] || f2CutoffNow != knob[ParamId::f2Cutoff] || tuneNow != knob[ParamId::tune]
               || spreadNow != knob[ParamId::spread] || characterNow != knob[ParamId::character] || smooth[smoothDrive].start != driveGain
               || smooth[smoothDrivePost].start != drivePost || compDrySmooth.start != compDry || compLowSmooth.start != compLow;
    }
    float slotTopGain (int s) const { return topNow[s]; }                   // the top fade's gain on a slot, now
    bool resoCompWorking() const { return compWorking; }                   // Reso Comp's shelf runs (0.4.8)
    float characterKnobNow() const { return characterNow; }                 // Character's knob, gliding (0.4.13)
    bool shortDelayRamping() const { return characterRampTicks > 0; }       // the short delay and the FM depth go from sample to sample
    bool voiceEnded() const { return voiceIdle(); }                         // nothing sounds but the spring
    uint32_t latchedPlates() const
    {
        uint32_t bits = 0;
        for (const auto& s : slot)
            if (s.owner == Owner::plate && s.held)
                bits |= 1u << s.plate;
        return bits;
    }
    int slotsSounding() const
    {
        int n = 0;
        for (const auto& s : slot)
            n += s.owner != Owner::none;
        return n;
    }
    bool resting() const { return quietTicks >= quietTicksToRest && voiceIdle(); }
    // A switch would not be heard: the voice is silent, or it starts from rest (as the levels jump from rest).
    bool unheard() const { return voiceIdle() || quietTicks >= quietTicksToRest; }
    // For the pages (read on the audio thread; the glue publishes them): Character as the model plays it now (with its
    // LFO and envelope routes), F1's cutoff in octaves over 20 Hz as last set (with Key Track, the envelope and the
    // wheel), how many notes, steps and key latches have started, whether anything of the voice sounds, and which
    // chord slots hold a note.
    float characterShown() const { return character(); }
    float f1OctavesShown() const { return f1Shown; }
    uint32_t triggers() const { return triggerCount; }
    bool voiceSounding() const { return ! voiceIdle(); }
    uint32_t slotsHeld() const
    {
        uint32_t bits = 0;
        for (int s = 0; s < slotCount; ++s)
            if (slot[s].owner != Owner::none)
                bits |= 1u << s;
        return bits;
    }
    float knobValue (uint32_t id) const { return id < ParamId::count ? knob[id] : 0.0f; }
    float sampleRate() const { return rate; }
    // How long a sound can ring once nothing plays: the release and the spring's decay.
    double tailSeconds() const
    {
        return (double) timeOf (releaseRange, knob[ParamId::decayRelease]) + 1.5 * (double) timeOf (springDecayRange, knob[ParamId::springDecay]);
    }

    // --- Sound ----------------------------------------------------------------------------------------------------
    void render (float* left, float* right, uint32_t frames)
    {
        if (controlDue && unheardBefore)
            snapDue = true; // the host's events since the last call came while nothing was heard: they apply at once
        if (frames == 0)
            return;
        while (frames > 0)
        {
            // The sequencer first, as a note at this frame would come: what is due now plays, and the segment stops
            // at its next clock or gate.
            const uint32_t limit = sequencerRuns() ? sequencerDue (frames) : frames;
            const uint32_t intoTick = (uint32_t) (frameNow % tickFrames);
            if (intoTick == 0)
                advanceControl();
            if (controlDue)
                applyControl();
            const uint32_t n = std::min<uint32_t> (limit, tickFrames - intoTick);
            renderSegment (left, right, n, intoTick);
            if (ownClock)
                ownFrames += n, seqPosition = ownBase + (double) ownFrames * perFrame;
            else if (hostClock)
                seqPosition += (double) n * perFrame; // told again at each block's start
            left += n;
            if (right != nullptr)
                right += n;
            frames -= n;
            frameNow += n;
        }
        unheardBefore = unheard();
    }

private:
    enum class Stage : uint8_t { idle, attack, decay, hold, release, choke };
    enum class Owner : uint8_t { none, midi, plate };
    // A Chord slot's gain: rising on a new note, held, fading on release, fading out for a steal (then waiting, silent,
    // for the next control tick to start the new note), or cut on a choke.
    enum class Ramp : uint8_t { up, hold, fade, steal, waiting, choke, done };
    enum class DroneState : uint8_t { off, armed, latched };
    struct NoteAddress
    {
        int key = -1, channel = -1;
        int32_t noteId = -1;

        bool operator== (const NoteAddress& other) const
        {
            return key == other.key && channel == other.channel && noteId == other.noteId;
        }

        // Wildcards belong to the incoming event. The panel preview uses -2 as an exact internal ID.
        bool matches (const NoteAddress& voice) const
        {
            return (key == -1 || key == voice.key) && (channel == -1 || channel == voice.channel)
                   && (noteId == -1 || noteId == voice.noteId);
        }
    };
    struct HeldNote : NoteAddress // a key on the Mono stack, with the transpose it started with
    {
        int shift = 0;
    };
    struct Slot
    {
        Owner owner = Owner::none;
        bool held = false;
        int plate = -1;
        NoteAddress address;
        int shift = 0;      // the transpose it started with (a latched plate's pitch goes on following its Step Pitch)
        float note = 60.0f; // the note this slot is to play (for a steal, the incoming one)
        float soundNote = 60.0f; // the pitch it sounds now
        float gain = 0.0f;
        Ramp ramp = Ramp::done;
        uint32_t age = 0;
    };
    // A level that ramps straight across each tick, from where it was towards its target: at frame k of the tick it is
    // start + step * (k + 1), worked out the same way whatever the segment.
    struct Smoothed
    {
        float start = 0.0f, next = 0.0f, step = 0.0f;
    };
    enum { smoothOsc, smoothPerc, smoothDry, smoothWet, smoothOut, smoothReturn, smoothDrive, smoothDrivePost, smoothCount };

#ifdef ECHELON_SP16
    static constexpr int tankSize = 8192;
#else
    static constexpr int tankSize = 1 << 14; // 85 ms at 192 kHz; the loop is 37 ms
    static constexpr int tankMask = tankSize - 1;
#endif
    static constexpr int combSize = 1 << 12; // the Noise model's short delay: up to 12 ms at 192 kHz
    static constexpr int dispersionStages = 10;
    static constexpr float dispersionCoef = -0.62f;

    // Knobs by id, and what follows from them.
    float knob[ParamId::count] {};
    float f1Shown = 0.0f;       // for the pages: F1's cutoff as applyControl last set it
    uint32_t triggerCount = 0;  // for the pages: notes, steps and key latches started
    float ratioOctaves[slotCount] {};
    float chordNorm[slotCount + 1] {};
    float rate = 48000.0f;
    bool dirty = true, controlDue = true;
#ifdef ECHELON_SP16
    bool coefficientsDirty = true;
    bool changed[ParamId::count] {};
#endif
    int64_t frameNow = 0;

    // Notes and gates.
    HeldNote monoNotes[monoStackSize] {};
    int monoCount = 0;
    int transpose = 0;                       // the host's now
    float lastPlayed = (float) initRootNote; // the last note as it was played, before its transpose (lastNote is held to the keys)
    float pitchTarget = (float) initRootNote, pitchNow = (float) initRootNote, lastNote = (float) initRootNote;
    bool haveNote = false;
    DroneState drone = DroneState::off;
    NoteAddress droneNote;
    Slot slot[slotCount] {};
    uint32_t slotAge = 0;
    bool gate = false;
    bool playModeReport = false;
    float bend = 0.0f, wheel = 0.0f;

    // The envelope (amp and modulation) and the percussion.
    Stage envStage = Stage::idle, percStage = Stage::idle;
    float envLevel = 0.0f, envPeak = 0.0f;
    // Drone's hold on the VCA (L3): rises along the attack to the latching note's level, holds while latched, falls at
    // Decay/Release when the latch goes. In Drone it alone opens the VCA for the oscillators; the envelope modulates.
    Stage holdStage = Stage::idle;
    float holdLevel = 0.0f, holdPeak = 0.0f;
    float attackCoef = 0.0f, releaseCoef = 0.0f, holdCoef = 0.0f, chokeStep = 0.0f;
    float percLevel = 0.0f, percPeak = 0.0f, percRamp = 0.0f, percRampStep = 0.0f, percCoef = 0.0f;
    float thumpPhase = 0.0f, thumpInc = 0.0f, thumpBend = 0.0f, thumpBendCoef = 0.0f, clickLevel = 0.0f, clickCoef = 0.0f;
    float percHp = 0.0f, percNoisePrev = 0.0f;
    dsp::Noise percNoise;

    // The oscillators. `built` is the model they play and `chordBuilt` whether they play as Chord slots: both follow
    // the knobs at once when nothing sounds, otherwise through the switch's fade (switchGain).
    Model built = Model::organ;
    bool chordBuilt = false;
    enum class Switch : uint8_t { none, out, waiting, in };
    Switch switching = Switch::none;
    float switchGain = 1.0f, switchStep = 0.0f;
    float phase[slotCount] {}, phaseB[slotCount] {}, inc[slotCount] {}, incB[slotCount] {};
    float invInc[slotCount] {}, invIncB[slotCount] {}; // Chiptune, Reed: 1 / inc, for the band-limited steps (the folder works out its own)
    float topGain[slotCount] {}, cornerWeight[slotCount] {};
    // The top fade's gain as it plays, ramping to topGain over topRampSeconds. A slot is left out only when its gain
    // is 0 and has got there, decided at a control tick, so where the host's blocks split decides nothing.
    float topNow[slotCount] {}, topStep = 0.02f;
    uint8_t topQuiet = 0;
    // Whether the voice was unheard when the host's latest events came (read before them, at the last render's end),
    // and so whether the settings they sent apply at once: then nothing depends on the order they came in.
    bool unheardBefore = true, snapDue = false;
    bool gatherDue = false; // a note has started from silent oscillators: the next applyControl gathers the Mono stack
    uint8_t restartDue = 0; // Chord slots given a note while the Mono stack fades out: they start at the switch
    // In cycles a sample, from the rate (prepare): where the top fade and the corners' weight run, and 1 / their span.
    float topFadeLow = 0.3f, topFadeHigh = 0.4f, topFadeScale = 10.0f, cornerLow = 0.02f, cornerHigh = 0.04f, cornerScale = 50.0f;
    float pwmWidth[slotCount] {}, pwmDc[slotCount] {}; // Chiptune: each pulse's width and the mean it would have
    float grainPhase[slotCount] {}, grainInc[slotCount] {};
    float foldPrevU[slotCount] {}, foldPrevF[slotCount] {}, foldPrevX[slotCount] {};
    // The folder's corner residuals on the three steps after a slot's last segment, and the frame they start at; a
    // slot rendered at any other frame drops them.
    float foldCarry[slotCount][3] {};
    int64_t foldCarryAt[slotCount] {};
    float foldGain = 1.0f, fmIndex = 0.0f, modPhase = 0.0f, modInc = 0.0f;
    dsp::HalfBandDown down; // brings the folder's steps at twice the rate back to it
    struct FoldCorner
    {
        float at, d1, d2, d3; // the place in a turn, and the turns of the slope, the curve and its change, in turns
    };
#ifdef ECHELON_SP16
    // The SP-16 scan wraps at phase one. One turn and an end mark suffice.
    FoldCorner foldCorners[foldCornerMax + 1] { { 4.0f, 0.0f, 0.0f, 0.0f } };
#else
    // The list three times over (a turn earlier, as listed, a turn later), so a window of three steps either side of
    // any phase reads it in order; then an end mark past every window.
    FoldCorner foldCorners[3 * foldCornerMax + 1] { { 4.0f, 0.0f, 0.0f, 0.0f } };
#endif
    int foldCornerCount = 0;
    float foldTop = 1.0f, foldCornersGain = -1.0f; // fold (g): Strings' saw steps from it to -fold (g); the gain listed
    Model foldCornersModel = Model::organ;
#ifndef ECHELON_SP16
    int noisePlace[slotCount] {}; // Noise: where each slot's register is in its sequence, and how far into that step
    float noiseSteps[slotCount] {}, noiseStepInc[slotCount] {}, noiseInvInc[slotCount] {};
    float comb[combSize] {};
#endif
    int combWrite = 0;
    float combDelayNow = 0.0f, combMix = 0.0f;
    // While Character's knob moves (characterRampTicks, ticks left): where the short delay's time and mix and the FM depth
    // start this tick.
    float combDelayFrom = 0.0f, combMixFrom = 0.0f, fmFrom = 0.0f;
    int characterRampTicks = 0, characterRampTop = 1500;
    // Character's knob as the short delay last played (-1: nothing in it), and what still holds the oscillators back from
    // it after restartShortDelay, from 1 to 0.
    float combCharacter = -1.0f, combHold = 0.0f, combHoldStep = 0.01f;
    float oscNorm = 1.0f / slotCount, chordNormNow = chordLevel;
    float slotAttackStep = 0.0f, stealStep = 0.0f;
    bool oscRestTick = false;
#ifdef ECHELON_SP16
    int noisePlace[slotCount] {}; // Noise: where each slot's register is in its sequence, and how far into that step
    float noiseSteps[slotCount] {}, noiseStepInc[slotCount] {}, noiseInvInc[slotCount] {};
#endif

    // Mixer, filters, VCA.
    dsp::Svf f1, f2;
    bool f1HighPass = false, f1Blending = false;
    float f1Blend = 0.0f, f1BlendStep = 0.0f; // F1's output from low pass (0) to high pass (1) while its Mode crosses over
    float f1CutoffNow = 1.0f, f2CutoffNow = 1.0f; // the cutoff knobs, gliding
    float tuneNow = 0.0f, spreadNow = 0.0f, pitchKnobCoef = 1.0f; // Tune and Spread, gliding
    float characterNow = 0.0f; // Character's knob, gliding (its LFO and envelope routes are added to it as they are)
    float driveGain = 1.0f, drivePost = mixHeadroom;
    float kneeRes[2] {};       // Filter Style's knee in F1 and F2, with Filter Drive and over Resonance, before the cutoff
    double compGain = 1.0;     // Reso Comp: the low end's gain, sqrt of the shelf's lift
    float compDry = 1.0f, compLow = 0.0f; // its targets: the whole's gain, and the shelf's on top of it
    float compCoef = 0.0f, compState = 0.0f; // the shelf's one-pole low pass
    Smoothed compDrySmooth { 1.0f, 1.0f, 0.0f }, compLowSmooth; // its gains gliding, as smooth[] (only while it works)
    bool kneeWorking = false; // a knee in either filter (Filter Style, before the cutoff's ceiling)
    bool compWorking = false; // Reso Comp lifting, or its gains on their way back to rest
#ifdef ECHELON_SP16
    bool levelsSettled = false;
    bool compAtCap = false;
#endif
    float returnSample = 0.0f, returnGainTarget = 0.0f;
    bool returnRuns = false, loopSeedDue = false, loopSeeded = false, returnLimits = false;
    float returnKneeNow = returnKnee, returnSpanNow = returnCeiling - returnKnee, returnSpanInv = 1.0f / (returnCeiling - returnKnee);
    Smoothed smooth[smoothCount];
    float keyTrackNow = (float) initRootNote;

    // Per-tick glide coefficients (exact exp, worked out when a knob moves).
    float lfoSlewCoef = 1.0f, glideCoef = 1.0f, keyTrackCoef = 1.0f, chordNormCoef = 1.0f, combCoef = 1.0f, smoothCoef = 1.0f;

    // The spring tank.
#ifdef ECHELON_SP16
    int tankMask = tankSize - 1;
#else
    float tank[tankSize] {};
#endif
    int tankWrite = 0, tankLength = 1780, tapLeft = 1022, tapRight = 1425;
    float tankModDepth = 12.0f, tankModPhase = 0.0f, tankModInc = 0.0f;
#if ECHELON_NEON32
    // disperse's state, the ring's on ARMv7: [k + 1][2] to [k + 1][4] the last three outputs of stage k, oldest first
    // ([0] those of the inputs); [k][0], [1] and [5] to [7] are written past and not read.
    float dispersionPast[dispersionStages + 1][8] {};
#else
    float apX[dispersionStages][4] {}, apY[dispersionStages][4] {};
    int apAt = 0;
#endif
    float tankDamp = 0.0f, tankLp = 0.0f, dcX = 0.0f, dcY = 0.0f, tankGain = 0.0f, satOffset = 0.0f;
    static constexpr float satBias = 0.2f;
    float springWidthNow = 0.6f;
    bool pingDue = false;
    float wetFade = 1.0f;
    bool wetFading = false;
    uint32_t quietTicks = 0;
    bool tickBusy = false;
    float tickPeak = 0.0f;
#ifdef ECHELON_SP16
    // Keep mixer and spring controls together, ahead of both delay lines.
    float tank[tankSize] {};
    float comb[combSize] {};
#endif

    // The sequencer: its clock's place in quarter notes and how far a frame moves it, the host's or its own.
    double seqPosition = 0.0, perFrame = 0.0, reached = -1.0e300;
    double ownBase = 0.0;   // the own count: its place where its tempo last changed,
    int64_t ownFrames = 0;  // and the frames since
    int64_t clockedK = 0;   // the number of the clock that last moved the steps
    bool hostClock = false;   // following the host's place (Host sync, the host playing)
    bool ownClock = false;    // its own count: Free sync, or a preview
    bool ownStartDue = false; // the own count starts at the next frame rendered
    bool previewing = false, wasArmed = false, aligned = false, regridWanted = false, resetNext = false;
    bool clockedLoud = false, stepGateOn = false;
    int64_t lastStep = -1, travel = 0, clockedAt = -((int64_t) 1 << 40), stepGateOff = 0;
    int stepIndex = 0;
    uint32_t lastBlock = 0, clockCount = 0;

    // The LFO.
    double lfoAnchorCycles = 0.0;
    int64_t lfoAnchorFrame = 0;
    double lfoFreeBpm = 120.0;
    mutable float lfoHzKnob = -1.0f, lfoHzCached = 0.0f;
    double songBeats = 0.0, songBpm = 120.0;
    int64_t songFrame = 0;
    bool hostPlaying = false;
    float lfoSlewed = 0.0f;
    int64_t walkCycle = -1;
    float walkValue = 0.0f;

#ifdef ECHELON_SP16
    // All Organ slots share the same fold ramp. Two spare lanes cover a final half vector.
    float organFrom = 0.0f, organRamp[2 * tickFrames + 2] {};
    // An edit after a tick starts replaces only the remaining share of the glide.
    float organTarget = 0.0f, organShare[tickFrames] {}, organSpeed[foldCornerMax] {};
    // Cursor for the next moving segment. Invalidated with the slot's fold carry.
    int64_t organUntil[slotCount] {};
    int organNext[slotCount] {}, organCount[slotCount] {};
    bool organManual = false, organTracking = false;
    bool organMoving = false;
#endif

    // --- Knob helpers ---------------------------------------------------------------------------------------------
    bool droneMode() const { return envMode() == EnvMode::drone && ! chordMode(); }
    float platePitch (int plate) const { return (float) initRootNote + knob[ParamId::stepPitch (plate)]; }
    // A pitch `shift` semitones on, held within the keys' 0 to 127 (one outside them already goes no further out). With
    // no transpose it comes back as it is, to the bit. Out of line, and calling nothing, as glideComp.
    ECHELON_APART static float shifted (float pitch, int shift)
    {
        if (shift == 0)
            return pitch;
        const float moved = pitch + (float) shift;
        if (shift > 0)
            return moved <= 127.0f ? moved : pitch > 127.0f ? pitch : 127.0f;
        return moved >= 0.0f ? moved : pitch < 0.0f ? pitch : 0.0f;
    }
    float perSample (double secondsToFall60dB) const // a per-sample multiplier that falls 60 dB in this time
    {
        return (float) std::exp (std::log (0.001) / std::max (1.0, secondsToFall60dB * rate));
    }
    float perTick (double seconds) const // the share of the way a one-pole glide of this time constant moves per tick
    {
        return seconds <= 0.0 ? 1.0f : (float) (1.0 - std::exp (-(double) tickFrames / (seconds * rate)));
    }

    void recomputeCoefficients()
    {
        dirty = false;
#ifdef ECHELON_SP16
        if (coefficientsDirty)
        {
            coefficientsDirty = false;
            levelsSettled = false;
            updateCoefficients();
            std::fill_n (changed, ParamId::count, false);
        }
#else
        updateCoefficients();
#endif
        // Even XY-only moves apply these effects at the event frame.
        if (snapDue || quietTicks >= quietTicksToRest) // onto silence the drive applies at once, between ticks too
            smooth[smoothDrive] = { driveGain, driveGain, 0.0f }, smooth[smoothDrivePost] = { drivePost, drivePost, 0.0f };
        loopSeeded = false;
    }

    // Only the sample rate changes these. Keep the SP-16's soft-float
    // exponential calls off the control edit path.
    void rateCoefficients()
    {
        holdCoef = (float) (1.0 - std::exp (-1.0 / (0.005 * rate)));
        chokeStep = 1.0f / std::max (1.0f, chokeSeconds * rate);
        slotAttackStep = 1.0f / std::max (1.0f, slotAttackSeconds * rate);
        stealStep = 1.0f / std::max (1.0f, stealSeconds * rate);
        percRampStep = 1.0f / std::max (1.0f, 0.0003f * rate);
        thumpBendCoef = (float) std::exp (-1.0 / ((double) percFallSeconds * rate));
        clickCoef = (float) std::exp (-1.0 / (0.0015 * rate));
        keyTrackCoef = perTick (0.02);
        chordNormCoef = perTick (0.01);
        combCoef = perTick (0.03);
        smoothCoef = perTick (0.01);
        pitchKnobCoef = perTick (pitchKnobSeconds);
        switchStep = 1.0f / std::max (1.0f, switchSeconds * rate);
        tankModInc = 0.53f / rate;
    }

    // Refresh independent time constants only when their control moved. A
    // change of sample rate invalidates all of them, even on reactivation.
    bool refresh (uint32_t id) const
    {
#ifdef ECHELON_SP16
        return changed[id];
#else
        (void) id;
        return true;
#endif
    }

    void updateCoefficients()
    {
#ifndef ECHELON_SP16
        rateCoefficients();
#endif
        // Attack: an exponential approach to 1.3 of the peak, reaching the peak in the Attack time.
        if (refresh (ParamId::attack))
        {
            const double attack = std::max (1.0e-5, (double) timeOf (attackRange, knob[ParamId::attack]));
            attackCoef = (float) (1.0 - std::exp (-std::log (1.3 / 0.3) / (attack * rate)));
        }
        if (refresh (ParamId::decayRelease))
            releaseCoef = perSample (timeOf (releaseRange, knob[ParamId::decayRelease]));
        if (refresh (ParamId::percDecay))
            percCoef = perSample (timeOf (percDecayRange, knob[ParamId::percDecay]));
        if (refresh (ParamId::lfoSlew))
        {
            const double slew = (double) knob[ParamId::lfoSlew] * knob[ParamId::lfoSlew];
            lfoSlewCoef = perTick (slew);
        }
        if (refresh (ParamId::glide))
        {
            const double glide = glideSeconds (knob[ParamId::glide]);
            glideCoef = perTick (glide / 3.0);
        }
        // Mixer drive: 0 to 24 dB into the clip, with half of it taken back after.
        if (refresh (ParamId::mixerDrive))
        {
            driveGain = (float) std::exp ((double) knob[ParamId::mixerDrive] * std::log (16.0));
            drivePost = mixHeadroom / (float) std::sqrt ((double) driveGain);
        }
        const bool highPass = knob[ParamId::f1Mode] >= 0.5f;
        if (highPass != f1HighPass)
        {
            // F1's Mode crosses over from the output it plays (where a crossing under way has got to), unless at rest.
            if (! f1Blending)
                f1Blend = f1HighPass ? 1.0f : 0.0f;
            f1HighPass = highPass;
            f1BlendStep = (highPass ? 1.0f : -1.0f) / std::max (1.0f, filterBlendSeconds * rate);
            f1Blending = ! (snapDue || unheard());
            if (! f1Blending)
                f1Blend = highPass ? 1.0f : 0.0f;
        }
        // Filter Style and Filter Drive (Digital at no drive: the filters of 0.4.7, to the bit).
        const float oldBound1 = std::max (f1.k, resonanceBoundFloor), oldBound2 = std::max (f2.k, resonanceBoundFloor);
        const bool resonance = refresh (ParamId::f1Resonance) || refresh (ParamId::f2Resonance);
        if (resonance || refresh (ParamId::filterDrive) || refresh (ParamId::filterStyle))
        {
            const double drive2 = filterStyleControls();
            resonanceOf (ParamId::f1Resonance, drive2, f1);
            if (knob[ParamId::f1Resonance] == knob[ParamId::f2Resonance])
                f2.k = f1.k, f2.sat = f1.sat;
            else
                resonanceOf (ParamId::f2Resonance, drive2, f2);
        }
        // The spring: the loop falls 60 dB in Spring Decay; damping by Spring Tone.
        if (refresh (ParamId::springDecay))
        {
            const double t60 = timeOf (springDecayRange, knob[ParamId::springDecay]);
            tankGain = (float) std::pow (10.0, -3.0 * (double) tankLength / (t60 * rate));
        }
        if (refresh (ParamId::springTone))
            tankDamp = (float) (1.0 - std::exp (-2.0 * M_PI * springToneHz (knob[ParamId::springTone]) / rate));
        satOffset = dsp::softClip (satBias);
        // At high resonance both damping bounds can stay at the floor
        // while the filters themselves change. Only the bounds feed the
        // return calculation and compensation, along with their own knobs.
        const float bound1 = std::max (f1.k, resonanceBoundFloor), bound2 = std::max (f2.k, resonanceBoundFloor);
        const bool boundsChanged = bound1 != oldBound1 || bound2 != oldBound2;
        if (! boundsChanged && ! refresh (ParamId::resoComp) && ! refresh (ParamId::mixerDrive) &&
            ! refresh (ParamId::springDecay) && ! refresh (ParamId::springReturn))
            return;
        // The return: a share of the most the loop can take. Every part of the loop is bounded: the drive's
        // small-signal gain sqrt (driveGain) (the clip's slope is at most 1), both filters' resonant peaks, the VCA
        // (at most 1), the tank's input and its peak 1 / (1 - 1.0025 g) (the DC blocker's peak is 1.0025; the damping,
        // the allpasses and the saturation add none). Up to returnOverStart their product stays under springLoopMargin
        // and the loop always dies away, whatever the knobs. Past it the gain moves (with the square of the way there)
        // to springLoopMargin + returnOverTop over the same loop with both filters at a gain of 1 and the tank at its
        // mean gain over frequency, 1 / sqrt (1 - (1.0025 g)^2). The limiter comes in with it.
        const double tankPeak = 1.0 / (1.0 - 1.0025 * (double) tankGain);
        const double drive = std::sqrt ((double) driveGain);
        const double peak1 = svfPeak (bound1), peak2 = bound2 == bound1 ? peak1 : svfPeak (bound2);
        // Reso Comp: the shelf lifts the low end by compGain at most and takes the rest down by it, so the bound counts
        // its lift (Filter Style's saturation only lowers the filters' gain: the bound holds).
        if (boundsChanged || refresh (ParamId::resoComp))
            resoCompControls (std::max (peak1, peak2));
        const double loop = drive * peak1 * peak2 * compGain * springIn * tankPeak; // in Phase 1's order: the same gain to the bit up to returnOverStart
        const double tankMean = 1.0 / std::sqrt (1.0 - 1.0025 * 1.0025 * (double) tankGain * (double) tankGain);
        const double flat = drive * compGain * springIn * tankMean;
        const float r = knob[ParamId::springReturn];
        double gain = (double) r * springLoopMargin / loop;
        returnLimits = r > returnOverStart;
        if (returnLimits)
        {
            const double s = ((double) r - returnOverStart) / (1.0 - returnOverStart);
            gain += ((springLoopMargin + returnOverTop) / flat - gain) * s * s;
            // The limit is set for the far side of the drive and the filters: divided by the most they can amplify,
            // so a loop running away at a resonant peak holds at the VCA no louder than one in their passband. Not by
            // Reso Comp's lift: it lifts an octave under the peak a loop runs away at, and the level stays its own.
            const double scale = 1.0 / (drive * peak1 * peak2);
            returnKneeNow = (float) (returnKnee * scale);
            returnSpanNow = (float) ((returnCeiling - returnKnee) * scale);
            returnSpanInv = 1.0f / returnSpanNow;
        }
        returnGainTarget = (float) gain;
        returnRuns = gain * loop > 1.0; // the loop can pass unity at its worst frequency
    }
    // Filter Style's controls: each filter's knee (Filter Drive's gain on the style's, faded out over the top fifth of
    // Resonance), and Filter Drive's gain squared, for Resonance's saturation. Out of line, as Svf::runAnalog (dsp.h):
    // inlined, this TU's new code moved what else GCC inlined.
    __attribute__ ((noinline)) double filterStyleControls()
    {
        const double amount = knob[ParamId::filterDrive];
        const double filterDrive = amount == 0.0 ? 1.0 : amount == 1.0 ? filterDriveTop : std::pow (filterDriveTop, amount);
        const float knee = styleKnee[std::clamp ((int) knob[ParamId::filterStyle], 0, 2)] * (float) filterDrive;
        for (int which = 0; which < 2; ++which)
        {
            const float r = knob[which == 0 ? ParamId::f1Resonance : ParamId::f2Resonance];
            const float s = r > resonanceSatStart ? (r - resonanceSatStart) / (1.0f - resonanceSatStart) : 0.0f;
            kneeRes[which] = knee * std::max (0.0f, 1.0f - kneeResFade * s);
        }
        kneeWorking = kneeRes[0] > 0.0f || kneeRes[1] > 0.0f;
        if (! kneeWorking) // the tick leaves them
            f1.knee = f2.knee = 0.0f;
        return filterDrive * filterDrive;
    }
    // Reso Comp's two gains, a tick's glide as smooth[]'s (glideTo's, written out). Out of line, and calling nothing,
    // as Svf::runAnalog (dsp.h).
    ECHELON_AUDIO_SECTION (s04_glideComp)
    ECHELON_APART void glideComp (bool fromRest)
    {
        for (int i = 0; i < 2; ++i)
        {
            Smoothed& s = i == 0 ? compDrySmooth : compLowSmooth;
            const float target = i == 0 ? compDry : compLow;
            if (fromRest)
            {
                s = { target, target, 0.0f };
                continue;
            }
            s.start = s.next;
            const float next = s.start + (target - s.start) * smoothCoef;
            s.next = std::fabs (target - next) < 1.0e-6f ? target : next;
            s.step = (s.next - s.start) * (1.0f / (float) tickFrames);
        }
        compWorking = compLow != 0.0f || compLowSmooth.start != 0.0f || compLowSmooth.next != 0.0f || compDrySmooth.start != 1.0f
                      || compDrySmooth.next != 1.0f;
    }
    // Reso Comp's gains from the louder filter's peak. Out of line, as above.
    ECHELON_APART void resoCompControls (double peak)
    {
#ifdef ECHELON_SP16
        // Consecutive peaks above this bound request exactly the same lift
        // while Reso Comp is unchanged. Keep gliding the current targets.
        const bool capped = peak >= 16.0;
        if (capped && compAtCap && ! refresh (ParamId::resoComp))
            return;
        compAtCap = capped;
#endif
        if (knob[ParamId::resoComp] == 0.0f)
        {
            // Keep compWorking set until any previous boost has glided out.
            compGain = 1.0, compDry = 1.0f, compLow = 0.0f;
            return;
        }
        // At a peak of 16 the requested lift already exceeds the cap
        // (10 log10(16) > 12 dB). High resonances need no logarithm.
        static_assert (resoCompShare == 0.5 && resoCompTopDb == 12.0);
        const double lift = peak >= 16.0 ? resoCompTopDb : std::min (resoCompShare * 20.0 * std::log10 (peak), resoCompTopDb);
        const double liftDb = (double) knob[ParamId::resoComp] * lift;
        compGain = std::pow (10.0, liftDb / 40.0);
        compDry = (float) (1.0 / compGain), compLow = (float) (compGain - 1.0 / compGain);
        if (compLow != 0.0f)
            compWorking = true; // until glideComp finds its gains back at rest
    }
    // Resonance: damping 2 (none) to 0.02 (a Q of 50), exponential over the knob, as in Phase 1 up to
    // resonanceSatStart. Past it the saturation rises and the damping drops on, both with the square of the way there.
    // Filter Drive's gain squared scales the saturation, as an input that much louder would (its level taken back after).
    void resonanceOf (uint32_t id, double drive2, dsp::Svf& f) const
    {
        const float r = knob[id];
        const double s = r > resonanceSatStart ? ((double) r - resonanceSatStart) / (1.0 - resonanceSatStart) : 0.0;
        if (refresh (id))
        {
            // At full resonance the 2/100 endpoint gives the same rounded float after the drop.
            const double damping = r == 1.0f ? 0.02 : 2.0 * std::exp (-std::log (100.0) * r);
            f.k = (float) (damping - resonanceDampingDrop * s * s);
        }
        f.sat = (float) (resonanceSatTop * s * s * drive2);
    }

    // The highest gain a 12 dB state-variable filter with this damping gives, low or high pass (a little over, never
    // under).
    static double svfPeak (float k)
    {
        if (k >= 1.41421356f)
            return 1.0;
        return 1.001 / ((double) k * std::sqrt (1.0 - 0.25 * (double) k * k));
    }

    float smoothTarget (int i) const
    {
        const float mix = knob[ParamId::springMix];
        switch (i)
        {
            case smoothOsc: return knob[ParamId::oscLevel];
            case smoothPerc: return knob[ParamId::percLevel];
            case smoothDry: return 1.0f - mix;
            case smoothWet: return mix * springWetTrim;
            case smoothOut: return outputGain (knob[ParamId::output]);
            case smoothReturn: return returnGainTarget;
            case smoothDrive: return driveGain;
            default: return drivePost;
        }
    }

    // --- Modes -----------------------------------------------------------------------------------------------------
    // Play Mode or Env Mode moved: the Drone latch and the key plates let go (D1, D2), and the dry voice follows its
    // release while the spring rings on. A Play Mode change also lets go of every held note, since the slots change
    // hands; an Env Mode change keeps the keys held, so choosing Drone with a key down latches it at once. Into or out
    // of Drone the VCA changes hands between the envelope and the hold (L3) at the level it is at.
    void modeChanged (bool allocationChanged, bool wasDrone)
    {
        if (allocationChanged)
            monoCount = 0;
        if (drone == DroneState::latched)
            releaseDroneLatch();
        drone = DroneState::off;
        for (auto& s : slot)
            if (s.held && (allocationChanged || s.owner == Owner::plate))
                chordRelease (s);
        updateGate();
        const bool isDrone = droneMode();
        if (isDrone && ! wasDrone && envLevel > holdLevel)
            holdLevel = envLevel, holdPeak = envPeak, holdStage = Stage::release; // the envelope's tail goes on in the hold
        else if (wasDrone && ! isDrone && holdStage != Stage::idle)
        {
            // The hold's level goes on in the envelope, which releases it (or holds it, in AR with a key still down).
            envLevel = holdLevel, envPeak = holdPeak;
            envStage = holdStage == Stage::choke ? Stage::choke : envMode() == EnvMode::ar && gate ? Stage::hold : Stage::release;
            holdLevel = 0.0f, holdStage = Stage::idle;
        }
        else if (envMode() == EnvMode::ad && envStage == Stage::hold)
            envStage = Stage::decay; // Attack/Decay holds nothing, and its note-off would not release it (0.4.13)
        if (isDrone)
            armDrone();
    }

    // Model or Play Mode moved: the oscillators take the new model, and play as Chord slots or not, at once while they
    // are silent or start from rest; while they sound, they fade out over switchSeconds, switch at the next control
    // tick and fade in.
    // These run when a knob moves, not each sample, and stay out of line: inlined into their callers they would use up
    // the compiler's inlining budget for this file, and the functions it then stopped inlining (the LFO, the tick)
    // would round differently (their multiply-adds fused otherwise), which the fingerprints hold.
    Model modelKnob() const
    {
        const int m = (int) knob[ParamId::model];
        return (Model) (m < 0 ? 0 : m > 7 ? 7 : m);
    }
    __attribute__ ((noinline)) void switchOscillators()
    {
        if (unheardBefore)
            finishSwitch();
        else if ((modelKnob() != built || chordMode() != chordBuilt) && (switching == Switch::none || switching == Switch::in))
            switching = Switch::out;
    }
    // The folding models run at twice the rate, through the half-band filter.
    static bool twiceRateModel (Model m) { return m == Model::organ || m == Model::strings || m == Model::drone; }
    __attribute__ ((noinline)) void finishSwitch (bool heard = false)
    {
        applySwitch (heard);
        switching = Switch::none, switchGain = 1.0f;
    }
    // The cutoff knobs glide as the levels do (a stepped knob rings a resonant filter at each step), and so do Tune and
    // Spread (a pitch that jumps changes every oscillator's slope at once, a click); from rest they jump.
    ECHELON_AUDIO_SECTION (s11_glideCutoffs)
    __attribute__ ((noinline)) void glideCutoffs (bool fromRest)
    {
        f1CutoffNow = fromRest ? knob[ParamId::f1Cutoff] : glideTo (f1CutoffNow, knob[ParamId::f1Cutoff], smoothCoef, 1.0e-6f);
        f2CutoffNow = fromRest ? knob[ParamId::f2Cutoff] : glideTo (f2CutoffNow, knob[ParamId::f2Cutoff], smoothCoef, 1.0e-6f);
        tuneNow = fromRest ? knob[ParamId::tune] : glideTo (tuneNow, knob[ParamId::tune], pitchKnobCoef, 1.0e-5f);
        spreadNow = fromRest ? knob[ParamId::spread] : glideTo (spreadNow, knob[ParamId::spread], pitchKnobCoef, 1.0e-6f);
    }
    // Character's knob glides as the levels do (0.4.13): the fold, the FM and pulse width depths and the short delay's
    // mix followed a dragged or stepped knob at once, a click at each move. Run before the short delay's time, which
    // follows it. While it moves, and until the delay has arrived, the short delay ramps from sample to sample
    // (shortDelayRamped): held for a tick and then moved, its read place jumped 3,000 times a second and the feedback
    // repeated every jump. So does Metal's FM depth (rampModulation), whose steps a tick apart are a step in every
    // carrier's phase. `atOnce`: nothing is heard to step. Out of line, and calling nothing, as glideComp.
    ECHELON_AUDIO_SECTION (s16_glideCharacter)
    ECHELON_APART void glideCharacter (bool atOnce)
    {
        const float target = knob[ParamId::character];
        if (atOnce)
            characterNow = target, characterRampTicks = 0;
        else if (characterNow != target)
        {
#ifdef ECHELON_SP16
            organFrom = foldGain; // read only during a tick in which the knob moved
#endif
            const float next = characterNow + (target - characterNow) * smoothCoef;
            // It has arrived too where a step is too small to move the float (at 88.2 kHz and up, short of the 1e-6).
            characterNow = std::fabs (target - next) < 1.0e-6f || next == characterNow ? target : next;
            characterRampTicks = characterRampTop;
        }
        else if (characterRampTicks > 0)
            characterRampTicks = combDelayFrom == combDelayNow && combMixFrom == combMix ? 0 : characterRampTicks - 1;
        combDelayFrom = combDelayNow, combMixFrom = combMix, fmFrom = fmIndex; // where the tick just ended left them
        if (! oscRestTick && ! gatherDue && (built == Model::noise || built == Model::grain))
            combCharacter = characterNow;
    }
    // The short delay stands still with the oscillators where the voice has ended. A Character moved since then finds the
    // old sound in it, read from another place and fed back differently: a step where the note starts, repeated a delay
    // later (a click with every note of a pattern while Character was dragged). So a note that starts the oscillators
    // again after such a move starts with an empty delay, its time in place, and the oscillators come into it over
    // switchSeconds, or their first sample would be the step.
    __attribute__ ((noinline)) void restartShortDelay()
    {
        std::memset (comb, 0, sizeof (comb));
        combDelayFrom = combDelayNow = combDelayTarget();
        combMixFrom = std::min (1.0f, character() * 5.0f);
        combCharacter = characterNow, combHold = 1.0f;
    }
    // At a control tick: the switch is done at once if the voice has ended, else the new model starts here, faded in.
    __attribute__ ((noinline)) void tickSwitch()
    {
        if (unheard())
            finishSwitch();
        else if (switching == Switch::waiting)
            applySwitch(), switching = Switch::in;
    }
    __attribute__ ((noinline)) void applySwitch (bool heard = false)
    {
        const Model next = modelKnob();
        const bool wasTwice = twiceRateModel (built), changes = next != built || chordBuilt;
        if (next != built)
        {
            built = next;
#ifdef ECHELON_SP16
            organManual = false;
#endif
            // Nothing of the last model carries over: the short delay's history and the folder's memory start clean.
            std::memset (comb, 0, sizeof (comb));
            combCharacter = -1.0f, combHold = 0.0f;
            for (int s = 0; s < slotCount; ++s)
                foldPrevU[s] = foldPrevF[s] = foldPrevX[s] = 0.0f, foldCarryAt[s] = -1;
        }
        // Where nothing is heard (a switch faded out, or the voice silent) the half-band filter starts clean: it would ring
        // on the slots it was fed stopping at once, and the fade in would bring that up. A state or preset loaded over a
        // sounding voice changes it at once (settle): the filter keeps its state then, so it joins the two as smoothly as
        // the change itself allows, unless it was not running (a model at the rate), when that state is old.
        if (! heard || ! wasTwice)
            down.clear();
        chordBuilt = chordMode();
        if (chordBuilt)
            for (int s = 0; s < slotCount; ++s)
                if ((restartDue >> s) & 1u)
                    restartSlot (s);
        if (changes && ! chordBuilt && ! heard)
        {
#ifdef ECHELON_SP16
            // A note already queued at this frame will gather after all its edits.
            if (! gatherDue)
#endif
                gatherUnison();
        }
        restartDue = 0;
        controlDue = true;
    }
    // At Spread 0 the Mono stack is one note eight times, and its level is set by how far apart the eight phases lie: they
    // keep their places for as long as Spread stays there. A Spread moved away and back, a chord or another preset leaves
    // them anywhere, and the stack then played 5 to 10 dB under the same patch opened new. So where that is not heard a
    // scattered stack goes back to its starting places. On SP-16, Organ also restarts an aligned stack here. This is
    // at a note or a step that starts with the envelope and the Drone's hold both ended, whatever else still sounds
    // (gatherDue: triggerEnv sees it, and the next applyControl gathers, after every event at that frame), and at a Model
    // or Play Mode switch once it has faded out. All eight restart, a step in the sound, so never while they are heard:
    // a state loaded over a held note, or a pattern whose release runs into its next step, leaves them.
    __attribute__ ((noinline)) void gatherUnison()
    {
        if (knob[ParamId::spread] > 0.0f)
            return;
        spreadNow = 0.0f; // or the rest of its glide would scatter them again
        bool scattered = false;
        for (int s = 1; s < slotCount; ++s)
        {
            float d = phase[s] - phase[0] - (float) s * startPhaseStep;
            d -= d < -0.5f ? -1.0f : d > 0.5f ? 1.0f : 0.0f;
            scattered |= d < -startPhaseSlack || d > startPhaseSlack;
        }
        // A scattered stack also has secondary phases to reset. Leaving
        // those behind can change the next Reed note after a model switch.
        if (scattered)
            for (int s = 0; s < slotCount; ++s)
                restartSlot (s);
#ifdef ECHELON_SP16
        // A switch can finish while more edits are pending at this frame.
        // Only restart Organ after the final Spread and Glide values are known.
        if (gatherDue && built == Model::organ)
        {
            if (knob[ParamId::glide] == 0.0f)
                pitchNow = pitchTarget;
            if (! scattered)
                for (int s = 0; s < slotCount; ++s)
                {
                    phase[s] = (float) s * startPhaseStep;
                    foldCarryAt[s] = -1;
                }
            down.clear();
        }
#endif
    }

    // --- The envelope ----------------------------------------------------------------------------------------------
    static float velocityGain (float v) { return 0.2f + 0.8f * v; }

    void triggerEnv (float velocity)
    {
        gatherDue |= envStage == Stage::idle && holdStage == Stage::idle; // the oscillators are silent: see gatherUnison
        const float peak = velocityGain (velocity);
        // A new trigger never lowers an attack in progress: the louder peak stays.
        envPeak = envStage == Stage::attack ? std::max (envPeak, peak) : peak;
        envStage = Stage::attack;
    }

    void releaseEnv()
    {
        if ((envStage == Stage::attack || envStage == Stage::hold) && envMode() != EnvMode::ad)
            envStage = envStage == Stage::attack ? Stage::attack : Stage::release; // an attack finishes, then releases
    }

    void chokeVoice()
    {
        if (envStage != Stage::idle)
            envStage = Stage::choke;
        if (holdStage != Stage::idle)
            holdStage = Stage::choke;
    }

    void updateGate()
    {
        bool held = false;
        if (! chordMode())
            held = monoCount > 0 || drone == DroneState::latched || stepGateOn;
        else
            for (const auto& s : slot)
                held |= s.owner != Owner::none && s.held;
        gate = held;
        if (! held)
            releaseEnv();
    }

    // --- The percussion --------------------------------------------------------------------------------------------
    void triggerPerc (float velocity, float note)
    {
        const float peak = velocityGain (velocity);
        // Retriggered while it rings: it starts again from where it is, never lower (a new trigger never lowers an
        // attack in progress).
        percPeak = std::max (peak, percStage == Stage::attack ? percPeak : percLevel);
        percRamp = percLevel;
        percStage = Stage::attack;
        thumpInc = std::min (440.0f * dsp::exp2 ((note + knob[ParamId::percPitch] - 69.0f) / 12.0f) / rate, 0.45f);
        if (percLevel < 0.01f)
            thumpPhase = 0.0f;
        thumpBend = 1.0f;
        clickLevel = 1.0f;
    }

    // --- Mono --------------------------------------------------------------------------------------------------------
    template <class Match>
    bool removeMono (Match matches)
    {
        const bool top = monoCount > 0 && matches (monoNotes[monoCount - 1]);
        int w = 0;
        for (int i = 0; i < monoCount; ++i)
            if (! matches (monoNotes[i]))
                monoNotes[w++] = monoNotes[i];
        monoCount = w;
        return top;
    }

    // A key on the Mono stack, sounding at `pitch` (its own in Mono; in Sequence the step its pad auditions) as `g`
    // says: Both in Mono (the voice, and the percussion at Perc Level), the step's Gate Type in Sequence.
    void monoOn (NoteAddress address, float velocity, float pitch, Gate g = Gate::both)
    {
        // A retrigger of the same address moves to the top. Distinct note IDs can hold the same key independently.
        removeMono ([&] (const NoteAddress& held) { return address == held; });
        if (monoCount == monoStackSize)
        {
            std::move (monoNotes + 1, monoNotes + monoCount, monoNotes);
            --monoCount;
        }
        HeldNote& held = monoNotes[monoCount++];
        static_cast<NoteAddress&> (held) = address, held.shift = transpose;
        lastNote = pitch, lastPlayed = playedPitch (address.key), haveNote = true;
        const bool voice = g != Gate::perc, perc = g != Gate::voice;
        if (drone == DroneState::latched)
        {
            // A new note moves the drone to its pitch; the latch holds the level (D1), and the envelope starts again to
            // move F1 and the Character and Spread routes (L3).
            droneNote = address;
            if (voice)
            {
                pitchTarget = pitch;
                triggerEnv (velocity);
            }
            if (perc)
                triggerPerc (velocity, pitch);
            return;
        }
        if (drone == DroneState::armed && voice)
        {
            latchDrone (address, pitch, velocity, perc);
            return;
        }
        if (voice)
        {
            pitchTarget = pitch;
            triggerEnv (velocity);
        }
        if (perc)
            triggerPerc (velocity, pitch);
        gate = true;
    }

    // The pitch of the key on top of the Mono stack: its own, or in Sequence the step its pad auditions (quantized, an
    // octave a bank), with the transpose it started with.
    float pitchOfHeld()
    {
        const HeldNote& held = monoNotes[monoCount - 1];
        lastPlayed = playedPitch (held.key);
        return shifted (lastPlayed, held.shift);
    }
    float playedPitch (int key) const { return sequenceMode() ? auditionPitch (key) : (float) key; }
    float auditionPitch (int key) const
    {
        const PadKey pad = padOf (key);
        return (float) initRootNote + quantizedSemitones (knob[ParamId::stepPitch (pad.step)], (int) knob[ParamId::quantize])
               + 12.0f * (float) pad.bank;
    }
    // In Sequence a note auditions its pad's step: the step's pitch, Gate Type (a Rest previews its voice) and velocity,
    // times the note's. The playhead and the pattern stay as they are (the plan, "Audition").
    void audition (NoteAddress address, float velocity)
    {
        const int step = padOf (address.key).step;
        Gate g = gateOf (step);
        if (g == Gate::rest)
            g = Gate::voice;
        monoOn (address, velocity * knob[ParamId::stepVelocity (step)], shifted (auditionPitch (address.key), transpose), g);
    }

    void armDrone()
    {
        drone = DroneState::armed;
        // Choosing Drone with a key held latches at once, at that key's pitch (D1).
        if (monoCount > 0)
        {
            const NoteAddress address = monoNotes[monoCount - 1];
            const float pitch = pitchOfHeld();
            latchDrone (address, pitch, envPeak > 0.2f ? (envPeak - 0.2f) / 0.8f : 1.0f);
        }
    }

    // The latch: the hold opens the VCA to this note's level along the attack (from where it is, never lower than an
    // attack in progress), and the envelope starts as for any note (with the percussion, unless a Voice step latches).
    void latchDrone (NoteAddress address, float pitch, float velocity, bool perc = true)
    {
        drone = DroneState::latched;
        droneNote = address;
        pitchTarget = lastNote = pitch, haveNote = true; // (each caller sets lastPlayed)
        const float peak = velocityGain (velocity);
        triggerEnv (velocity); // before the hold starts: it asks whether the oscillators were silent
        holdPeak = holdStage == Stage::attack ? std::max (holdPeak, peak) : peak;
        holdStage = Stage::attack;
        if (perc)
            triggerPerc (velocity, pitch);
        gate = true;
        controlDue = true;
    }

    // The latch lets go: the hold releases at Decay/Release (a key still held does not keep it up; the next note
    // latches again). The spring rings.
    void releaseDroneLatch()
    {
        drone = DroneState::off;
        droneNote = {};
        if (holdStage == Stage::attack || holdStage == Stage::hold)
            holdStage = Stage::release;
    }

    // --- Chord -------------------------------------------------------------------------------------------------------
    bool heldBesides (const Slot* skip) const
    {
        for (const auto& s : slot)
            if (&s != skip && s.owner != Owner::none && s.held)
                return true;
        return false;
    }

    // The oscillator state of a slot that is silent, set for a new note: what it played before is forgotten, so a new
    // note sounds the same whenever it comes.
    void restartSlot (int s)
    {
        phase[s] = (float) s * startPhaseStep; // close starting phases: a unison stack starts near full level
        phaseB[s] = phase[s] + 0.1f;
        foldPrevU[s] = foldPrevF[s] = foldPrevX[s] = 0.0f;
        foldCarryAt[s] = -1;
        noisePlace[s] = noiseTable.place[1u + (uint32_t) s * 15u]; // the register's seed, 1 + 15 s
        noiseSteps[s] = 0.0f;
        const float g = (float) s * grainPhaseStep;
        grainPhase[s] = g - (float) (int) g;
    }

    void chordOn (Owner owner, NoteAddress address, int plate, float note, float velocity)
    {
        Slot* use = nullptr;
        // An exact retrigger (including on/on/off with no IDs) reuses its slot.
        if (owner == Owner::midi)
            for (auto& s : slot)
                if (s.owner == Owner::midi && s.address == address && s.ramp != Ramp::choke)
                    use = &s;
        // A free slot, then the oldest released one, then the oldest held one (stolen with a short crossfade).
        if (use == nullptr)
            for (auto& s : slot)
                if (s.owner == Owner::none)
                {
                    use = &s;
                    break;
                }
        if (use == nullptr)
            for (auto& s : slot)
                if (! s.held && (use == nullptr || s.age < use->age))
                    use = &s;
        if (use == nullptr)
            for (auto& s : slot)
                if (use == nullptr || s.age < use->age)
                    use = &s;
        Slot& s = *use;
        const int index = (int) (use - slot);
        const bool firstHeld = ! heldBesides (use);
        // (Under another transpose the same key is another pitch: it fades over to it as a stolen slot does.)
        const bool sameNote = s.owner == owner && s.address == address && s.plate == plate && s.shift == transpose;
        s.owner = owner, s.address = address, s.plate = plate, s.note = note, s.shift = transpose;
        s.held = true;
        s.age = ++slotAge;
        if (sameNote)
        {
            if (s.ramp != Ramp::steal && s.ramp != Ramp::waiting)
                s.ramp = Ramp::up; // retriggered: back up from where it is
        }
        else if (s.gain > 0.0f && s.ramp != Ramp::done)
            s.ramp = Ramp::steal; // fades out, then plays the new note
        else
        {
            s.gain = 0.0f, s.ramp = Ramp::up, s.soundNote = note;
            if (chordBuilt)
                restartSlot (index);
            else
                restartDue |= (uint8_t) (1u << index); // the Mono stack still plays this slot while it fades out
        }
        lastNote = note, lastPlayed = owner == Owner::plate ? platePitch (plate) : (float) address.key, haveNote = true;
        if (firstHeld)
            for (auto& other : slot)
                if (&other != use && other.owner != Owner::none && ! other.held && other.ramp != Ramp::choke)
                    other.ramp = Ramp::fade; // the last chord's tails go at their own pace
        // Chord Retrig: Single starts the envelope and the percussion on the first held note; Multi on every note.
        if (firstHeld || knob[ParamId::chordRetrig] >= 0.5f || envStage == Stage::idle)
        {
            triggerEnv (velocity);
            triggerPerc (velocity, note);
        }
        gate = true;
    }

    // A released slot keeps its pitch through the release tail. With other notes still held, it fades on its own at
    // the Decay/Release rate; if it was the last, the shared envelope releases and the slot rings with it.
    void chordRelease (Slot& s)
    {
        s.held = false;
        if (s.ramp == Ramp::steal || s.ramp == Ramp::waiting)
            return; // freed at the next control tick if it never started
        if (heldBesides (&s))
            s.ramp = Ramp::fade;
    }

    void chokeSlot (Slot& s)
    {
        s.held = false;
        if (s.ramp != Ramp::done)
            s.ramp = Ramp::choke;
    }

    // All Notes Off (CC 123): every held MIDI note lets go. The Drone latch and the key plates end only by their own
    // Release or a sound-off path (the plan, "Amp & Drone" and D2).
    void allNotesOff()
    {
        monoCount = 0;
        for (auto& s : slot)
            if (s.owner == Owner::midi && s.held)
                chordRelease (s);
        updateGate();
        controlDue = true;
    }

    // All Sound Off, a choke of every key, the host's bypass: the voice and the spring fade out over chokeSeconds, then
    // the tank is cleared. Every latch lets go.
    void soundOff()
    {
        monoCount = 0;
        stepGateOn = false; // the sequencer's clock goes on; its next step plays as usual
        if (drone == DroneState::latched)
            releaseDroneLatch();
        drone = droneMode() ? DroneState::armed : DroneState::off;
        for (auto& s : slot)
            if (s.owner != Owner::none)
                chokeSlot (s);
        gate = false;
        chokeVoice();
        if (percStage != Stage::idle)
            percStage = Stage::choke;
        pingDue = loopSeedDue = false;
        wetFading = true;
        controlDue = true;
    }

    bool voiceIdle (int sounding = -1) const
    {
        return envStage == Stage::idle && holdStage == Stage::idle && percStage == Stage::idle &&
               (sounding < 0 ? slotsSounding() : sounding) == 0 && ! pingDue && ! wetFading;
    }

    // --- The sequencer ---------------------------------------------------------------------------------------------
    // Play Mode Sequence with Seq Run on (or a preview): the eight steps play the Mono stack. Its clock is the host's
    // place (Host sync, while the host plays) or its own count from step 1 (Free sync at Seq Rate; a preview at the
    // host's tempo). Chance and Random are drawn from the clock's number, so the same place in a song plays the same.
    bool sequenceArmed() const { return sequenceMode() && (knob[ParamId::seqRun] >= 0.5f || previewing); }
    bool sequencerRuns() const { return stepGateOn || ownStartDue || (sequenceArmed() && (hostClock || ownClock)); }
    Gate gateOf (int step) const
    {
        const int g = (int) knob[ParamId::stepGate (step)];
        return (Gate) (g < 0 ? 0 : g > 3 ? 3 : g);
    }
    double stepBeats() const
    {
        const int d = (int) knob[ParamId::clockDiv];
        return clockDivBeats[d < 0 ? 0 : d > 9 ? 9 : d];
    }
    int length() const
    {
        const int n = (int) knob[ParamId::length];
        return n < 1 ? 1 : n > slotCount ? slotCount : n;
    }
    int direction() const { return (int) knob[ParamId::direction]; }
    int nextStep (int s) const { return s + 1 >= length() ? 0 : s + 1; }

    // Seq Run, Seq Sync or Play Mode moved, a preview started or stopped, a load: which clock plays the sequence. Its own
    // clock starts from step 1 at the next frame; armed on the host's, it goes on from the next clock, lined up with the
    // song's place.
    void sequencerSwitched()
    {
        const bool free = knob[ParamId::seqSync] >= 0.5f;
        if (free)
            previewing = false, hostClock = false; // the host's place plays no part
        if (! sequenceMode())
            previewing = false; // a preview is of the sequence: leaving Sequence ends it
        if (! free && ! hostClock && hostPlaying)
        {
            // Host sync chosen while the host plays, between two of its transport calls: its clock takes over on this
            // frame, at the song's place now, and the steps count on its grid from the next clock (as a sequence armed
            // on a moving clock does), so the frame the change lands on decides, not where the host's blocks fall.
            hostClock = true;
            perFrame = songBpm / 60.0 / rate;
            seqPosition = songBeats + frameDelta (frameNow - songFrame) * perFrame;
            reached = -1.0e300, aligned = false, regridWanted = true;
        }
        const bool armed = sequenceArmed();
        const bool own = armed && (free || (previewing && ! hostClock)); // a preview the host took over stays the host's
        if (own && ! ownClock)
            ownStartDue = true;
        if (! own)
            ownClock = ownStartDue = false;
        if (armed && ! wasArmed)
            aligned = false, regridWanted = true;
        if (! armed)
            releaseStepGate();
        wasArmed = armed;
    }

    void releaseStepGate()
    {
        if (! stepGateOn)
            return;
        stepGateOn = false;
        updateGate();
        controlDue = true;
    }

    // The host's transport at a block's start (Host sync), as Anvil follows it: a Play lines the sequence up with the
    // song's place, a jump (a locate, a loop told a block late) lines it up again, and less than that is drift, followed
    // as it is.
    void sequencerTransport (bool playing, double beats, double bpm, uint32_t frames)
    {
        const double window = (double) std::max<uint32_t> (frames, lastBlock); // how late a wrap inside a block can be seen
        lastBlock = frames;
        if (knob[ParamId::seqSync] >= 0.5f)
            return;
        if (! playing)
        {
            if (hostClock)
            {
                // A Stop releases the sequencer's gates (a Drone stays latched) and ends a preview the host took over.
                hostClock = false;
                previewing = false;
                wasArmed = sequenceArmed();
                releaseStepGate();
            }
            return;
        }
        if (ownClock || ownStartDue)
            // The host plays during a preview: it takes the clock over at its place (one hit on that frame, as for a
            // Play), and the sequence plays on with the song until the host or the page stops it.
            ownClock = ownStartDue = false;
        perFrame = bpm / 60.0 / rate;
        const double moved = std::fabs (beats - seqPosition);
        if (! hostClock)
            // A Play's "just past a step" is one hdslaveOS block (128 frames), whatever this host's blocks are, so the
            // same Play heard in 1-, 37- or 4096-frame blocks plays the same steps.
            relocate (beats, 128.0, false);
        else if (moved > 0.5 * perFrame && moved >= window * perFrame
                 && (moved > jumpBeats + jumpSlack || (beats > seqPosition && clockAtOrBefore (beats) > lastStep + 1)))
            relocate (beats, window, true);
        else if (beats < seqPosition)
            reached = std::max (reached, seqPosition); // held: where the steps got to, for a Clock Div change meanwhile
        hostClock = true;
        seqPosition = beats;
    }

    // At the top of each segment while the sequencer runs: its own clock starts, a clock due now plays, a gate due now
    // closes. Returns how many frames to the next of them (at least 1, at most `frames`).
    uint32_t sequencerDue (uint32_t frames)
    {
        uint32_t run = frames;
        if (ownStartDue)
        {
            ownStartDue = false, ownClock = true;
            seqPosition = ownBase = 0.0, ownFrames = 0, lastStep = -1, aligned = false, reached = -1.0e300, regridWanted = false;
        }
        if (ownClock)
        {
            // The own clock's place counts whole frames from where its tempo last changed, so it is the same at any
            // block size however long it runs (a sum of each segment's share would drift apart with the block size).
            const double pf = (previewing ? songBpm : (double) knob[ParamId::seqRate]) / 60.0 / rate;
            if (pf != perFrame)
                ownBase = seqPosition, ownFrames = 0, perFrame = pf;
        }
        if (sequenceArmed() && (hostClock || ownClock) && perFrame > 0.0)
        {
            if (regridWanted)
                regrid();
            if ((clockBeat (lastStep + 1) - seqPosition) / perFrame <= clockSlack)
            {
                // Due now; never a burst: if the place has gone on past several (a tempo change, a place that crept on
                // without a jump), the latest plays.
                lastStep = std::max (lastStep + 1, clockAtOrBefore (seqPosition + clockSlack * perFrame));
                clock (lastStep);
            }
            const double until = std::ceil ((clockBeat (lastStep + 1) - seqPosition) / perFrame - clockSlack);
            if (until < (double) run)
                run = until < 1.0 ? 1u : (uint32_t) until;
        }
        if (stepGateOn)
        {
            if (frameNow >= stepGateOff)
                releaseStepGate();
            else if (stepGateOff - frameNow < (int64_t) run)
                run = (uint32_t) (stepGateOff - frameNow);
        }
        return run;
    }

    // A number in [0, 1) from a clock's number: the same for the same place in the song (Chance, Random).
    static float unit (int64_t n, uint32_t salt)
    {
        uint64_t x = (uint64_t) n * 0x9e3779b97f4a7c15ull + salt;
        x ^= x >> 30, x *= 0xbf58476d1ce4e5b9ull, x ^= x >> 27, x *= 0x94d049bb133111ebull, x ^= x >> 31;
        return (float) (x >> 40) * (1.0f / 16777216.0f);
    }
    // The step for the `n`th clock counted from where the sequence lined up (n = 0: step 1), going other than forward:
    // Reverse is 1, L, L-1 ... 2; Ping-Pong 1 ... L ... 2, its ends once; Random any of the L, drawn from clock k.
    int stepFor (int64_t n, int64_t k) const
    {
        const int64_t len = length();
        switch (direction())
        {
            case 1: return (int) ((len - ((n % len) + len) % len) % len);
            case 2:
            {
                if (len == 1)
                    return 0;
                const int64_t period = 2 * len - 2, at = ((n % period) + period) % period;
                return (int) (at < len ? at : period - at);
            }
            case 3: return (int) (unit (k, 0x2545f491u) * (float) len) % (int) len;
            default: return (int) (((n % len) + len) % len);
        }
    }
    int following (int s, int64_t k)
    {
        ++travel;
        return direction() == 0 ? nextStep (s) : stepFor (travel, k);
    }
    // Swing: the second clock of each pair comes later, at Swing's share of the pair (50 %: straight, 66 %: a triplet
    // shuffle, 75 %: a dotted one).
    double clockBeat (int64_t k) const
    {
        const double grid = stepBeats(), swing = knob[ParamId::swing];
        if (swing == 0.5 || (k & 1) == 0)
            return (double) k * grid;
        return (double) (k - 1) * grid + 2.0 * grid * swing;
    }
    // The last clock at or before `beats`.
    int64_t clockAtOrBefore (double beats) const
    {
        const double grid = stepBeats();
        const double place = beats / grid + 1.0e-9;
#ifdef ECHELON_SP16
        const int64_t b = place >= 0.0 && place < 4294967296.0 ? (int64_t) (uint32_t) place : (int64_t) std::floor (place);
#else
        const int64_t b = (int64_t) std::floor (place);
#endif
        if ((b & 1) == 0 || knob[ParamId::swing] == 0.5f)
            return b;
        return beats / grid + 1.0e-9 < clockBeat (b) / grid ? b - 1 : b; // between the grid line and the late clock
    }
    // A step starts on this frame (clock k): the sequence moves on and plays it, unless Chance holds it back. Not armed,
    // it holds its step and lines up with the song's place when armed again.
    void clock (int64_t k)
    {
        clockedAt = frameNow, clockedLoud = false;
        ++clockCount;
        if (! sequenceArmed())
        {
            aligned = false;
            return;
        }
        if (resetNext)
            resetNext = false, aligned = true, travel = 0, stepIndex = 0, clockedK = k;
        else
            advanceTo (k);
        const float chance = knob[ParamId::chance];
        if (chance >= 1.0f || unit (k, 0x5bd1e995u) < chance)
            clockedLoud = fireStep (stepIndex, k);
    }
    // A Play or a jump lines the sequence up with the song: its top is step 1.
    void relocate (double beats, double window, bool jumped)
    {
        const int64_t b = clockAtOrBefore (beats);
        const double late = (beats - clockBeat (b)) / perFrame; // frames since the host's step b began
        seqPosition = beats;
        reached = -1.0e300;
        resetNext = false; // the later of the two: a Play or a jump lines up with the song's place
        regridWanted = false;
        aligned = false;
        // A jump whose step b began on the very frame a step played here: a loop gone round inside a block (the host
        // tells only at the next one, so the steps ran on past the loop's end; its end is its start). The sequence
        // lines up with b and goes on from it, and b is not played again, unless the step played then was silent.
        if (jumped && std::fabs ((double) (frameNow - clockedAt) - late) <= 2.0)
        {
            lastStep = b;
            if (! sequenceArmed())
                return;
            if (clockedLoud)
                advanceTo (b); // the hit sounding goes on as it is
            else
                clock (b);
            return;
        }
        // Just past a step's start (less than a block: a Play landing a hair late, a wrap seen early enough): that step
        // plays at once; further in, the next step is the first.
        lastStep = b - (late < window ? 1 : 0);
    }
    // Clock Div changed, or the sequence armed on a moving clock: count steps on the grid from here, without a burst.
    // A step due on this frame still plays.
    void regrid()
    {
        lastStep = clockAtOrBefore (std::max (seqPosition, reached) - perFrame * (1.0 - clockSlack));
        clockedK = lastStep; // the clocks count on the new grid: its next moves the steps by one
        regridWanted = false;
    }
    void advanceTo (int64_t k)
    {
        const int64_t n = length();
        if (! aligned)
        {
            travel = k;
            stepIndex = direction() == 0 ? (int) (((k % n) + n) % n) : stepFor (k, k);
            aligned = true;
        }
        else
        {
            // Every clock since the last counts, though only the latest plays (never a burst): the steps stay on the bar.
            const int64_t passed = std::max<int64_t> (1, k - clockedK);
            travel += passed - 1;
            if (direction() == 0)
                for (int64_t i = 1 + (passed - 1) % n; i > 1; --i)
                    stepIndex = nextStep (stepIndex);
            stepIndex = following (stepIndex, k);
        }
        clockedK = k;
    }
    // A step plays: its pitch (Quantize applied), its Gate Type and velocity. A voiced step's gate holds for half of the
    // swung interval to the next step (AR; AD and Drone run on by themselves). Returns whether it sounded.
    bool fireStep (int s, int64_t k)
    {
        const Gate g = gateOf (s);
        if (g == Gate::rest)
            return false; // the playhead moves on; what rings decays
        const float note = (float) initRootNote + quantizedSemitones (knob[ParamId::stepPitch (s)], (int) knob[ParamId::quantize]);
        if (g != Gate::perc)
        {
            const double half = 0.5 * (clockBeat (k + 1) - clockBeat (k)) / perFrame;
            stepGateOn = true;
            stepGateOff = frameNow + std::max<int64_t> (1, (int64_t) (half + 0.5));
        }
        trigger (g, knob[ParamId::stepVelocity (s)], note);
        updateGate();
        return true;
    }

    // --- The LFO -----------------------------------------------------------------------------------------------------
    double lfoHzNow() const
    {
        if (knob[ParamId::lfoSync] >= 0.5f)
            return lfoFreeBpm / 60.0 / lfoSyncBeats[lfoSyncIndex (knob[ParamId::lfoRate])];
        // The free rate, worked out again only when the knob moves (a libm pow: too dear for every tick on the SP-16).
        const float k = knob[ParamId::lfoRate];
        if (k != lfoHzKnob)
            lfoHzKnob = k, lfoHzCached = lfoHz (k);
        return lfoHzCached;
    }
    // ARMv7 converts a 32-bit delta directly in VFP. Retain the full
    // conversion for long sessions and backwards clock jumps.
    static double frameDelta (int64_t frames)
    {
#ifdef ECHELON_SP16
        if ((uint64_t) frames <= UINT32_MAX)
            return (double) (uint32_t) frames;
#endif
        return (double) frames;
    }
    double lfoCycles (int64_t frame) const
    {
        if (knob[ParamId::lfoSync] >= 0.5f && hostPlaying)
        {
            const double beats = songBeats + frameDelta (frame - songFrame) * songBpm / (60.0 * rate);
            return beats / lfoSyncBeats[lfoSyncIndex (knob[ParamId::lfoRate])];
        }
        return lfoAnchorCycles + frameDelta (frame - lfoAnchorFrame) * lfoHzNow() / rate;
    }
    // Rate or Sync moved: the free-running LFO carries on from where it was.
    void reanchorLfo (float old, uint32_t id)
    {
        const float now = knob[id];
        knob[id] = old;
        const double cycles = lfoCycles (frameNow);
        knob[id] = now;
        lfoAnchorCycles = cycles, lfoAnchorFrame = frameNow;
        lfoFreeBpm = songBpm;
    }
    ECHELON_AUDIO_SECTION (s09_lfo)
    float lfoRaw (int64_t frame)
    {
        const double cycles = lfoCycles (frame);
#ifdef ECHELON_SP16
        double whole;
        int64_t ci;
        // Leave zero on the floor path. This retains the sign of a zero input and resolves
        // the shared math call during activation, before the sequencer starts.
        if (cycles > 0.0 && cycles < 4294967296.0)
        {
            const uint32_t tick = (uint32_t) cycles;
            ci = tick;
            whole = (double) tick;
        }
        else
        {
            whole = std::floor (cycles);
            ci = (int64_t) whole;
        }
        const float t = (float) (cycles - whole);
#else
        const double whole = std::floor (cycles);
        const float t = (float) (cycles - whole);
        const int64_t ci = (int64_t) whole;
#endif
        const uint32_t c = (uint32_t) ci;
        switch ((LfoShape) (int) knob[ParamId::lfoShape])
        {
            case LfoShape::sine: return dsp::sinTurns (t);
            case LfoShape::triangle: return t < 0.25f ? 4.0f * t : t < 0.75f ? 2.0f - 4.0f * t : 4.0f * t - 4.0f;
            case LfoShape::rampDown: return 1.0f - 2.0f * t;
            case LfoShape::rampUp: return 2.0f * t - 1.0f;
            case LfoShape::sampleHold: return dsp::hashBipolar (c ^ 0x5eedu);
            case LfoShape::smooth:
            {
                const float a = dsp::hashBipolar (c ^ 0x5eedu), b = dsp::hashBipolar ((c + 1) ^ 0x5eedu);
                return a + (b - a) * (t * t * (3.0f - 2.0f * t));
            }
            case LfoShape::walk:
            {
                if (ci == walkCycle + 1)
                {
                    walkValue += 0.35f * dsp::hashBipolar (c ^ 0xa11cu);
                    walkValue = walkValue > 1.0f ? 2.0f - walkValue : walkValue < -1.0f ? -2.0f - walkValue : walkValue;
                }
                else if (ci != walkCycle)
                    walkValue = 0.5f * dsp::hashBipolar (c ^ 0xa11cu); // a jump: start again
                walkCycle = ci;
                return walkValue;
            }
            case LfoShape::stepCv: return knob[ParamId::stepPitch ((int) (((ci % 8) + 8) % 8))] / lfoToPitchSemitones;
        }
        return 0.0f;
    }

    // --- Control ticks ---------------------------------------------------------------------------------------------
    // At each tick's first frame (every 16 frames from activation): the quiet count, what glides, the Chord slots'
    // bookkeeping and the level ramps for the tick.
    ECHELON_AUDIO_SECTION (s02_control)
    void advanceControl()
    {
        // The tick just ended was quiet if nothing played in it and the spring had fallen below quietLevel. After
        // quietTicksToRest such ticks the tank is cleared, and until something plays the instrument rests.
        if (! tickBusy && tickPeak < quietLevel)
        {
            if (quietTicks < quietTicksToRest && ++quietTicks == quietTicksToRest)
                clearTank();
        }
        else
            quietTicks = 0;
        // A loop that can run away (L2), the voice sounding and nothing in the tank: one tiny push starts it. One
        // only, until the knobs move or the voice ends: where the loop cannot in fact run away, the push dies away.
        if (voiceIdle())
            loopSeeded = false;
        else if (returnRuns && ! loopSeeded && tickPeak < 1.0e-6f && ! wetFading)
            loopSeedDue = loopSeeded = true;
        tickBusy = false, tickPeak = 0.0f;
        if (dirty)
            recomputeCoefficients();
        // Chord slots: a finished steal starts its new note now, a released slot whose envelope has ended is freed.
        int sounding = 0;
        for (int i = 0; i < slotCount; ++i)
        {
            Slot& s = slot[i];
            if (s.owner == Owner::none)
                continue;
            if (s.ramp == Ramp::waiting)
            {
                if (s.held)
                {
                    s.soundNote = s.note, s.ramp = Ramp::up;
                    if (chordBuilt)
                        restartSlot (i);
                    else
                        restartDue |= (uint8_t) (1u << i);
                }
                else
                    s = Slot {};
            }
            else if (s.ramp == Ramp::done || (! s.held && envStage == Stage::idle))
                s = Slot {};
            sounding += s.owner != Owner::none;
        }
        if (switching != Switch::none)
            tickSwitch();
#ifdef ECHELON_SP16
        // A switch can restart oscillators but does not change slot ownership.
        oscRestTick = voiceIdle (sounding);
#else
        oscRestTick = voiceIdle();
#endif
        // LFO with its slew.
        const float raw = lfoRaw (frameNow);
        lfoSlewed += (raw - lfoSlewed) * lfoSlewCoef;
        // Glide, key track, the chord's level and the short delay's time.
        pitchNow = glideTo (pitchNow, pitchTarget, glideCoef, 1.0e-4f);
        keyTrackNow = glideTo (keyTrackNow, lastNote, keyTrackCoef, 1.0e-4f);
        chordNormNow = glideTo (chordNormNow, chordNorm[sounding], chordNormCoef, 1.0e-6f);
        const bool fromRest = quietTicks >= quietTicksToRest;
        glideCharacter (fromRest || snapDue);
        combDelayNow = glideTo (combDelayNow, combDelayTarget(), combCoef, 1.0e-3f);
#ifdef ECHELON_SP16
        if (! levelsSettled)
            levelsSettled = advanceLevels (fromRest);
#else
        advanceLevels (fromRest);
#endif
        glideCutoffs (fromRest);
        // Resting, nothing can sound before an event wakes it, and every event that can sets controlDue: the
        // coefficients (applyControl keeps no state) wait for it.
        if (! resting())
            controlDue = true;
    }
    // A level depends only on knobs and their coefficients. Once the start
    // of every ramp reaches its target, the steps are all zero. Reuse that
    // tick until a control edit or activation invalidates the targets.
    bool advanceLevels (bool fromRest)
    {
        bool settled = true;
        for (int i = 0; i < smoothCount; ++i)
        {
            Smoothed& s = smooth[i];
            const float target = smoothTarget (i);
            if (fromRest) // From silence the new levels apply at once.
            {
                s = { target, target, 0.0f };
                continue;
            }
            s.start = s.next;
            s.next = glideTo (s.start, target, smoothCoef, 1.0e-6f);
            s.step = (s.next - s.start) * (1.0f / (float) tickFrames);
            settled &= s.start == target;
        }
        if (compWorking)
            glideComp (fromRest);
        return settled && (! compWorking || (compDrySmooth.start == compDry && compLowSmooth.start == compLow));
    }

    static float glideTo (float now, float target, float coef, float snap)
    {
        const float next = now + (target - now) * coef;
        return std::fabs (target - next) < snap ? target : next;
    }

#ifdef ECHELON_SP16
    float delayAt = -1.0f, delayRatio = 1.0f;
#endif
    float combDelayTarget()
    {
        // Short Delay (Noise, Grain): 0.25 ms to 12 ms, exponential over Character.
#ifdef ECHELON_SP16
        // This runs even at rest. Share the ratio only while the modulated
        // control is unchanged. The scale still follows each activation.
        const float c = character();
        if (delayAt != c)
            delayAt = c, delayRatio = dsp::exp2 (c * 5.5849625f);
        return 0.00025f * rate * delayRatio;
#else
        return 0.00025f * rate * dsp::exp2 (character() * 5.5849625f);
#endif
    }
    float character() const
    {
        const float c = characterNow + knob[ParamId::lfoToCharacter] * lfoSlewed + knob[ParamId::envToCharacter] * envLevel;
        return c < 0.0f ? 0.0f : c > 1.0f ? 1.0f : c;
    }

    // At each tick and each event: the pitches, the model's Character and the cutoffs, from where things are now.
    ECHELON_AUDIO_SECTION (s01_apply)
    void applyControl()
    {
        controlDue = false;
        if (dirty)
            recomputeCoefficients();
        const bool snap = snapDue || quietTicks >= quietTicksToRest; // onto silence: the knobs apply at once
        snapDue = false;
        if (snap)
            f1CutoffNow = knob[ParamId::f1Cutoff], f2CutoffNow = knob[ParamId::f2Cutoff], tuneNow = knob[ParamId::tune],
            spreadNow = knob[ParamId::spread], characterNow = knob[ParamId::character], characterRampTicks = 0;
        if (gatherDue && ! chordBuilt)
            gatherUnison();
        if (gatherDue && combCharacter >= 0.0f && combCharacter != characterNow)
            restartShortDelay();
        gatherDue = false;
        const float env = envLevel, lfo = lfoSlewed;
        const float pitchMod = tuneNow + bend + knob[ParamId::lfoToPitch] * lfoToPitchSemitones * lfo;
        const int m = (int) built;
        // Fold (Organ, Strings, Drone, Reed), FM depth (Metal), PWM depth (Chiptune) or short delay (Grain, Noise).
#ifdef ECHELON_SP16
        if (built == Model::organ)
            retargetOrgan (snap);
#endif
        const float c = character();
        foldGain = 1.0f + 6.0f * c;
        if (built == Model::organ || built == Model::strings || built == Model::drone)
            listFoldCorners();
        fmIndex = 1.2f * c;
        combMix = std::min (1.0f, c * 5.0f);
        if (built == Model::chiptune)
        {
            // The widths' slow sine, counted from activation, the same at a frame whatever the blocks.
            const double turns = (double) frameNow * chipPwmHz / (double) rate;
            const float at = (float) (turns - std::floor (turns));
            const float depth = chipPwmSpan * c;
            for (int s = 0; s < slotCount; ++s)
            {
                const float w = 0.5f + depth * dsp::sinTurns (dsp::wrapTurns (at + 0.125f * (float) s));
                pwmWidth[s] = w, pwmDc[s] = 2.0f * w - 1.0f;
            }
        }
        if (! chordBuilt)
        {
            float spread = spreadNow + knob[ParamId::lfoToSpread] * lfo + knob[ParamId::envToSpread] * env;
            spread = spread < 0.0f ? 0.0f : spread > 1.0f ? 1.0f : spread;
            const float rootHz = 440.0f * dsp::exp2 ((pitchNow + pitchMod - 69.0f) / 12.0f);
#ifdef ECHELON_SP16
            if (built == Model::organ && spread == 0.0f)
            {
                // At unison exp2 (octaves) is exactly one on every slot.
                setSlotHz (0, rootHz);
                for (int s = 1; s < slotCount; ++s)
                    inc[s] = inc[0], topGain[s] = topGain[0];
            }
            else
#endif
            if (spreadIsInterval (m))
            {
                // One interval between neighbours, 0 to an octave over the knob: slot s sits s intervals over the root.
                const float step = spread * (spreadIntervalSemitones / 12.0f);
                for (int s = 0; s < slotCount; ++s)
                    setSlotHz (s, rootHz * dsp::exp2 ((float) s * step));
            }
#if ECHELON_NEON32
            else if (dsp::neon::roundsAsScalar())
                harmonicPitches (spread, rootHz);
#endif
            else
                for (int s = 0; s < slotCount; ++s)
                {
                    const float beat = ((float) s - 3.5f) / 3.5f * (spreadBeatCents / 1200.0f);
                    float octaves;
                    if (spread <= spreadBeatEnd)
                        octaves = beat * (spread / spreadBeatEnd);
                    else
                        octaves = beat + (ratioOctaves[s] - beat) * ((spread - spreadBeatEnd) / (1.0f - spreadBeatEnd));
                    setSlotHz (s, rootHz * dsp::exp2 (octaves));
                }
            modInc = std::min (rootHz * metalModRatio / rate, 0.45f);
            oscNorm = modelTrim[m] / slotCount;
        }
        else
        {
            // Chord: Spread is the stored Mono value and plays no part here (the plan, "Chord").
            for (int s = 0; s < slotCount; ++s)
            {
                Slot& sl = slot[s];
                if (sl.owner == Owner::none)
                    continue;
                if (sl.owner == Owner::plate && sl.ramp != Ramp::steal && sl.ramp != Ramp::waiting)
                    sl.note = sl.soundNote = shifted (platePitch (sl.plate), sl.shift); // a latched key follows its Step Pitch live
                setSlotHz (s, 440.0f * dsp::exp2 ((sl.soundNote + pitchMod - 69.0f) / 12.0f));
            }
            modInc = std::min (440.0f * dsp::exp2 ((lastNote + pitchMod - 69.0f) / 12.0f) * metalModRatio / rate, 0.45f);
            oscNorm = modelTrim[m] * chordNormNow;
        }
#ifdef ECHELON_SP16
        if (built == Model::organ && organTracking)
            organSlopes();
#endif
        settleTops (snap);
        // Filters: cutoffs in octaves over 20 Hz, with Key Track (no shift at C4), the envelope (F1), the LFO (F2) and
        // the mod wheel (F1, up to an octave).
        const float track = knob[ParamId::keyTrack] * (keyTrackNow - 60.0f) / 12.0f;
        const float o1 = f1CutoffNow * cutoffOctaves + track + knob[ParamId::envToF1] * envToF1Octaves * env + wheel;
        const float o2 = f2CutoffNow * cutoffOctaves + track + knob[ParamId::lfoToF2] * lfoToF2Octaves * lfo;
        f1Shown = o1;
        f1.set (dsp::prewarp (cutoffFrom (o1), rate), f1.k);
        f2.set (dsp::prewarp (cutoffFrom (o2), rate), f2.k);
        if (kneeWorking)
        {
            f1.knee = kneeRes[0] > 0.0f ? kneeAt (kneeRes[0], o1) : 0.0f;
            f2.knee = kneeRes[1] > 0.0f ? kneeAt (kneeRes[1], o2) : 0.0f;
        }
        if (compWorking) // Reso Comp's shelf: an octave under the lower low pass
            compCoef = shelfCoef (f1HighPass ? f2.g : std::min (f1.g, f2.g));
        f1.seed();
        f2.seed();
        springWidthNow = knob[ParamId::springWidth];
    }
#if ECHELON_NEON32
    ECHELON_AUDIO_SECTION (s13_harmonics)
    ECHELON_APART void harmonicPitches (float spread, float rootHz)
    {
        static_assert (slotCount == 8);
        // Each pitch follows the scalar polynomial in dsp::exp2. The
        // harmonic spread stays between -0.025 and three octaves.
        using namespace dsp::neon;
        const bool narrow = spread <= spreadBeatEnd;
        const float scale = narrow ? spread / spreadBeatEnd : (spread - spreadBeatEnd) / (1.0f - spreadBeatEnd);
        for (int s = 0; s < slotCount; s += 4)
        {
            float beats[4];
            for (int i = 0; i < 4; ++i)
                beats[i] = ((float) (s + i) - 3.5f) / 3.5f * (spreadBeatCents / 1200.0f);
            const float32x4_t beat = vld1q_f32 (beats);
            const float32x4_t x = narrow ? vmulq_n_f32 (beat, scale)
                                        : vmlaq_n_f32 (beat, vsubq_f32 (vld1q_f32 (ratioOctaves + s), beat), scale);
            const int32x4_t whole = vsubq_s32 (vcvtq_s32_f32 (vaddq_f32 (x, dup (64.0f))), vdupq_n_s32 (64));
            const float32x4_t f = vsubq_f32 (x, vcvtq_f32_s32 (whole));
            float32x4_t m = mla (1.3333558e-3f, f, dup (1.5403530e-4f));
            m = mla (9.6181291e-3f, f, m);
            m = mla (5.5504109e-2f, f, m);
            m = mla (0.24022650f, f, m);
            m = mla (0.69314718f, f, m);
            m = mla (1.0f, f, m);
            const float32x4_t ratio = vreinterpretq_f32_s32 (vaddq_s32 (vreinterpretq_s32_f32 (m), vshlq_n_s32 (whole, 23)));
            // Harmonic spread is used by Organ and Strings. Neither needs a second increment.
            float hz[4];
            vst1q_f32 (hz, vmulq_n_f32 (ratio, rootHz));
            for (int i = 0; i < 4; ++i)
            {
                const float step = hz[i] / rate;
                inc[s + i] = std::min (step, 0.45f);
                topGain[s + i] = step <= topFadeLow ? 1.0f : step >= topFadeHigh ? 0.0f : (topFadeHigh - step) * topFadeScale;
            }
        }
    }
#endif

    // Onto silence, or on a Chord slot not yet sounding, the top fade's gain takes its place at once; then which slots
    // sit out until the next tick (out of line, so the tick's arithmetic does not move with it).
    ECHELON_AUDIO_SECTION (s14_tops)
    __attribute__ ((noinline)) void settleTops (bool snap)
    {
        uint8_t quiet = 0;
        for (int s = 0; s < slotCount; ++s)
        {
            if (snap || (chordBuilt && slot[s].gain <= 0.0f))
                topNow[s] = topGain[s];
            if (topGain[s] <= 0.0f && topNow[s] <= 0.0f)
                quiet |= (uint8_t) (1u << s);
        }
        topQuiet = quiet;
    }
    // Filter Style's knee at a cutoff (in octaves over cutoffLowHz): held under its ceiling, and gone by 16 kHz.
    // Out of line (ECHELON_APART, dsp.h).
    ECHELON_APART static float kneeAt (float knee, float octaves)
    {
        constexpr int last = (int) (sizeof (kneeCeiling) / sizeof (kneeCeiling[0])) - 1;
        const float at = std::clamp ((octaves - kneeCeilingFrom) * 2.0f, 0.0f, (float) last);
        const int i = std::min ((int) at, last - 1);
        const float ceiling = kneeCeiling[i] + (at - (float) i) * (kneeCeiling[i + 1] - kneeCeiling[i]);
        return std::min (knee, ceiling) * std::clamp ((kneeTopOctaves - octaves) * 0.5f, 0.0f, 1.0f);
    }
    // Reso Comp's one-pole coefficient an octave under a filter's cutoff, from the filter's g = tan (pi f / rate): the
    // tangent of half the angle. Out of line, as kneeAt.
    ECHELON_APART static float shelfCoef (float g)
    {
        const float t = g / (1.0f + std::sqrt (1.0f + g * g));
        return t / (1.0f + t);
    }
    // Reso Comp has something to do: lifting, or on its way to or from it.
    float cutoffFrom (float octaves) const
    {
        const float hz = cutoffLowHz * dsp::exp2 (octaves);
        return hz < 16.0f ? 16.0f : hz > 0.45f * rate ? 0.45f * rate : hz;
    }
    // Always inlined where it is called: its callers' arithmetic (and where the compiler fuses its multiply-adds, which
    // the fingerprints hold) must not depend on how big this grows.
    __attribute__ ((always_inline)) inline void setSlotHz (int s, float hz)
    {
        const float f = hz / rate, i = std::min (f, 0.45f);
        // Only Reed reads a second increment and corner weight. The
        // oversampled folders compute their own step reciprocals.
        if (built == Model::reed)
        {
            inc[s] = i * (1.0f / reedPairRatio), incB[s] = std::min (i * reedPairRatio, 0.45f);
            invInc[s] = 1.0f / inc[s], invIncB[s] = 1.0f / incB[s];
            cornerWeight[s] = f <= cornerLow ? 0.0f : f >= cornerHigh ? 1.0f : (f - cornerLow) * cornerScale;
        }
        else
        {
            inc[s] = i;
            if (built == Model::chiptune)
                invInc[s] = 1.0f / i;
            else if (built == Model::noise)
            {
                noiseStepInc[s] = std::min ((float) noisePeriod * hz / rate, 32.0f);
                noiseInvInc[s] = 1.0f / std::max (noiseStepInc[s], 1.0e-9f);
            }
        }
        topGain[s] = f <= topFadeLow ? 1.0f : f >= topFadeHigh ? 0.0f : (topFadeHigh - f) * topFadeScale;
    }

    void clearTank()
    {
        std::memset (tank, 0, sizeof (tank));
#if ECHELON_NEON32
        std::memset (dispersionPast, 0, sizeof (dispersionPast));
#else
        std::memset (apX, 0, sizeof (apX));
        std::memset (apY, 0, sizeof (apY));
#endif
        tankLp = dcX = dcY = 0.0f;
        returnSample = 0.0f;
    }

    // --- Sound -------------------------------------------------------------------------------------------------------
    // Each Chord slot's gain through the segment.
    void slotGains (float (*gains)[tickFrames], uint32_t n)
    {
        for (int s = 0; s < slotCount; ++s)
        {
            Slot& sl = slot[s];
            for (uint32_t i = 0; i < n; ++i)
            {
                switch (sl.ramp)
                {
                    case Ramp::up:
                        sl.gain += slotAttackStep;
                        if (sl.gain >= 1.0f)
                            sl.gain = 1.0f, sl.ramp = Ramp::hold;
                        break;
                    case Ramp::hold: break;
                    case Ramp::fade:
                        sl.gain *= releaseCoef;
                        if (sl.gain < 1.0e-4f)
                            sl.gain = 0.0f, sl.ramp = Ramp::done;
                        break;
                    case Ramp::steal:
                        sl.gain -= stealStep;
                        if (sl.gain <= 0.0f)
                            sl.gain = 0.0f, sl.ramp = Ramp::waiting;
                        break;
                    case Ramp::choke:
                        sl.gain -= chokeStep;
                        if (sl.gain <= 0.0f)
                            sl.gain = 0.0f, sl.ramp = Ramp::done;
                        break;
                    case Ramp::waiting:
                    case Ramp::done: break;
                }
                gains[s][i] = sl.gain;
            }
        }
    }

    // The oscillator mix of one segment (at most a tick) into `out`, before Osc Level.
    ECHELON_AUDIO_SECTION (s10_osc)
    void renderOscillators (float* out, uint32_t n)
    {
        const bool chord = chordBuilt;
        float gains[slotCount][tickFrames];
        if (chord)
            slotGains (gains, n);
        float mod[tickFrames];
        if (built == Model::metal)
        {
            const bool ramped = characterRampTicks > 0;
            const float depth = ramped ? 1.0f : fmIndex;
            float p = modPhase;
            for (uint32_t i = 0; i < n; ++i)
            {
                mod[i] = depth * dsp::sinTurns (p);
                p += modInc;
                if (p >= 1.0f)
                    p -= 1.0f;
            }
            modPhase = p;
            if (ramped)
                rampModulation (mod, n);
        }
        // Organ, Strings and Drone: their slots add into steps at twice the rate, brought back to it after.
        const bool twiceRate = twiceRateModel (built);
        float twice[2 * tickFrames];
#if ECHELON_NEON32
        const bool four = twiceRate && dsp::neon::roundsAsScalar();
        // out and twice cleared whole by NEON stores, not a memset through the PLT (out is renderSegment's osc,
        // tickFrames long); in asm, so GCC sees that only they are written.
        static_assert (sizeof (twice) == 8 * 16 && tickFrames * sizeof (float) == 4 * 16);
        {
            float* z = out;
            asm ("vmov.i32 q8, #0\n\t"
                 ".rept 4\n\tvst1.32 {d16, d17}, [%[z]]!\n\t.endr"
                 : "=m"(*(float (*)[tickFrames]) out), [z] "+r"(z)
                 :
                 : "d16", "d17");
        }
        if (twiceRate)
        {
            float* z = twice;
            asm ("vmov.i32 q8, #0\n\t"
                 ".rept 8\n\tvst1.32 {d16, d17}, [%[z]]!\n\t.endr"
                 : "=m"(twice), [z] "+r"(z)
                 :
                 : "d16", "d17");
        }
#else
        for (uint32_t i = 0; i < n; ++i)
            out[i] = 0.0f;
        if (twiceRate)
            for (uint32_t i = 0; i < 2 * n; ++i)
                twice[i] = 0.0f;
#endif
        float top[tickFrames];
        // One loop a model (the model chosen once a slot, not each sample).
        for (int s = 0; s < slotCount; ++s)
        {
            if (chord && slot[s].owner == Owner::none)
                continue;
            if ((topQuiet >> s) & 1u) // over topFadeHighHz: nothing of it would land in the band but what folds back
                continue;
            const float tg = topGain[s];
            float tn = topNow[s];
            const float* gs = chord ? gains[s] : nullptr;
            if (tg < 1.0f || tn < 1.0f) // fading out towards the top: its gain joins the Chord gains, or stands in for them
            {
                float* g = chord ? gains[s] : top;
                const float step = topStep; // a slot crossing the band ramps there, so a pitch jump steps no gain
                for (uint32_t i = 0; i < n; ++i)
                {
                    tn = tn < tg ? std::min (tn + step, tg) : std::max (tn - step, tg);
                    g[i] = chord ? g[i] * tn : tn;
                }
                gs = g;
            }
            topNow[s] = tn;
            switch (built)
            {
#if ECHELON_NEON32
                case Model::organ: foldSlot<Model::organ> (s, twice, n, gs, four); break;
                case Model::strings: foldSlot<Model::strings> (s, twice, n, gs, four); break;
                case Model::drone: foldSlot<Model::drone> (s, twice, n, gs, four); break;
#else
                case Model::organ: foldLoop<Model::organ> (s, twice, n, gs); break;
                case Model::strings: foldLoop<Model::strings> (s, twice, n, gs); break;
                case Model::drone: foldLoop<Model::drone> (s, twice, n, gs); break;
#endif
                case Model::reed: slotLoop<Model::reed> (s, out, n, mod, gs); break;
                case Model::metal: slotLoop<Model::metal> (s, out, n, mod, gs); break;
                case Model::chiptune: slotLoop<Model::chiptune> (s, out, n, mod, gs); break;
                case Model::grain: slotLoop<Model::grain> (s, out, n, mod, gs); break;
                case Model::noise: slotLoop<Model::noise> (s, out, n, mod, gs); break;
            }
        }
        if (twiceRate)
            down.run (twice, out, n);
        if (built == Model::noise || built == Model::grain)
        {
            if (characterRampTicks > 0 || combHold > 0.0f)
                shortDelayRamped (out, n);
            else
                shortDelay (out, n);
        }
        const float norm = oscNorm;
        if (switching == Switch::none)
            for (uint32_t i = 0; i < n; ++i)
                out[i] *= norm;
        else
            for (uint32_t i = 0; i < n; ++i)
            {
                if (switching == Switch::out && (switchGain -= switchStep) <= 0.0f)
                    switchGain = 0.0f, switching = Switch::waiting;
                else if (switching == Switch::in && (switchGain += switchStep) >= 1.0f)
                    switchGain = 1.0f, switching = Switch::none;
                const float u = switchGain; // an S-shaped fade (smoothstep): no corner where it starts or ends
                out[i] *= norm * (u * u * (3.0f - 2.0f * u));
            }
    }

    // One slot's oscillator over a segment, for model M, added into out (times its Chord gains when gs is given).
    template <Model M>
    void slotLoop (int s, float* out, uint32_t n, const float* mod, const float* gs)
    {
        const float g = foldGain;
        float p = phase[s], pb = phaseB[s], gp = grainPhase[s];
        const float in = inc[s], inb = incB[s], idt = invInc[s], gi = grainInc[s], w = pwmWidth[s], dc = pwmDc[s];
        const float idtb = invIncB[s], cw = cornerWeight[s];
        (void) mod, (void) inb, (void) idt, (void) gi, (void) w, (void) dc, (void) g, (void) idtb, (void) cw;
#if ECHELON_NEON32
        // Noise's place and step, and Reed's folder's last sample, held over the loop: GCC takes the store to out for
        // one that might change them.
        int noiseAt = noisePlace[s];
        float noiseFrom = noiseSteps[s];
        const float noiseInc = noiseStepInc[s], noiseInv = noiseInvInc[s];
        float prevU = foldPrevU[s], prevF = foldPrevF[s], prevX = foldPrevX[s];
        (void) noiseInc, (void) noiseInv, (void) prevU, (void) prevF, (void) prevX;
#endif
        for (uint32_t i = 0; i < n; ++i)
        {
            float x;
            if constexpr (M == Model::reed)
            {
                float raw;
                {
                    // Reed: a pair of triangles 14 cents apart.
                    const float ta = p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p;
                    const float tb = pb < 0.5f ? 4.0f * pb - 1.0f : 3.0f - 4.0f * pb;
                    raw = 0.5f * (ta + tb);
                    if (cw > 0.0f) // a fast slot: the corners band-limited
                        raw += cw * 4.0f * (in * corners (p, in, idt) + inb * corners (pb, inb, idtb));
                    pb += inb;
                    if (pb >= 1.0f)
                        pb -= 1.0f;
                }
                // The folder, with first-order antiderivative anti-aliasing. At no fold it is the identity, and its
                // anti-aliased form there is the mean of this sample and the last, so both paths agree.
                const float u = g * raw;
                const dsp::Fold f = dsp::fold (u);
#if ECHELON_NEON32
                const float du = u - prevU;
                if (g <= 1.0f)
                    x = 0.5f * (raw + prevX);
                else if (du > 1.0e-3f || du < -1.0e-3f)
                    x = (f.integral - prevF) / du;
                else
                    x = dsp::fold (0.5f * (u + prevU)).tri;
                prevU = u, prevF = f.integral, prevX = raw;
#else
                const float du = u - foldPrevU[s];
                if (g <= 1.0f)
                    x = 0.5f * (raw + foldPrevX[s]);
                else if (du > 1.0e-3f || du < -1.0e-3f)
                    x = (f.integral - foldPrevF[s]) / du;
                else
                    x = dsp::fold (0.5f * (u + foldPrevU[s])).tri;
                foldPrevU[s] = u, foldPrevF[s] = f.integral, foldPrevX[s] = raw;
#endif
            }
            else if constexpr (M == Model::chiptune)
            {
                // A band-limited pulse (PolyBLEP at both edges), less the mean its width gives it, so moving the width
                // moves no level under the sound.
                float q = p - w;
                q = q < 0.0f ? q + 1.0f : q;
                x = (p < w ? 1.0f : -1.0f) + polyBlep (p, in, idt) - polyBlep (q, in, idt) - dc;
            }
            else if constexpr (M == Model::grain)
            {
                gp += gi;
                if (gp >= 1.0f)
                    gp -= 1.0f;
                const float bump = 4.0f * gp * (1.0f - gp);
                x = dsp::sinTurns (p) * (bump * bump);
            }
            else if constexpr (M == Model::metal)
            {
                float q = p + mod[i];
                q = q < 0.0f ? q + 2.0f : q;
                x = dsp::sinTurns (q - (float) (int) q);
            }
            else
            {
                // The register's mean over the sample, not its value at one point of it (its steps fall between
                // samples), less its sequence's mean: the running sum where the sample ends less where it began.
#if ECHELON_NEON32
                const int at = noiseAt;
                const float from = noiseFrom, to = from + noiseInc;
#else
                const int at = noisePlace[s];
                const float from = noiseSteps[s], to = from + noiseStepInc[s];
#endif
                const int steps = (int) to, end = at + steps;
                const float left = to - (float) steps;
                const float area = (noiseTable.sum[end] + left * noiseTable.level[end]) - (noiseTable.sum[at] + from * noiseTable.level[at]);
#if ECHELON_NEON32
                x = area * noiseInv - noiseMean;
                noiseAt = end >= noisePeriod ? end - noisePeriod : end, noiseFrom = left;
#else
                x = area * noiseInvInc[s] - noiseMean;
                noisePlace[s] = end >= noisePeriod ? end - noisePeriod : end, noiseSteps[s] = left;
#endif
            }
            p += in;
            if (p >= 1.0f)
                p -= 1.0f;
            out[i] += gs != nullptr ? x * gs[i] : x;
        }
        phase[s] = p, phaseB[s] = pb, grainPhase[s] = gp;
#if ECHELON_NEON32
        if constexpr (M == Model::noise)
            noisePlace[s] = noiseAt, noiseSteps[s] = noiseFrom;
        if constexpr (M == Model::reed)
            foldPrevU[s] = prevU, foldPrevF[s] = prevF, foldPrevX[s] = prevX;
#endif
    }

    // One slot of Organ, Strings or Drone over a segment, in steps of half a sample: 2n steps added into twice (times
    // its Chord gains when gs is given, each held over both steps of its sample). The folded wave and the corners'
    // residuals.
    // A folding model's slot at twice the rate. Each step, the wave as it folds; and as the phase moves on to the next
    // step, every corner it passes, smoothed onto the six steps around it with the six-point residuals (the turn of the
    // slope; on Organ's sine the turns of its second and third derivatives too; on Strings the saw's step at each
    // turn). So the work follows the corners passed, not the steps. Where a corner lies is worked out from the phase
    // that passes it, which a block's edge never changes: the residual's steps past this segment are carried to the
    // next (foldCarry), and the corners passed in the two steps after it are added here to this segment's last steps,
    // from the phase as the next segment will move it. A block of any size therefore gives the same output.
    // Four (ARMv7 only), where the FPSCR rounds as NEON does: the corners smoothed four at a time (smoothFour for
    // Organ, rampFour for Drone and Strings) and the steps' waves worked out four at a time (waveFour for Organ; asm in
    // foldLoop for Strings and Drone).
#if ECHELON_NEON32
    // Where the FPSCR rounds as NEON does (the plug-in sets flush-to-zero for each block), the steps go four at a time,
    // and the corners. Chosen here, before either loop's prologue (it saves seventeen registers and opens 4 KiB).
    template <Model M>
    ECHELON_NEON32_INLINE void foldSlot (int s, float* twice, uint32_t n, const float* gs, bool four)
    {
        if (four)
            foldLoop<M, true> (s, twice, n, gs);
        else
            foldLoop<M, false> (s, twice, n, gs);
    }
#endif
    struct Passed
    {
        float y;
        int16_t j, which;
    };

    template <Model M, bool Four = false>
#if ECHELON_NEON32
    __attribute__ ((noinline))
#endif
    void foldLoop (int s, float* twice, uint32_t n, const float* gs)
    {
        const float g = foldGain;
        // An event can divide a tick anywhere. The next segment continues at its own first step.
        const float* ramp = nullptr;
#ifdef ECHELON_SP16
        if constexpr (M == Model::organ)
            if (organMoving)
                ramp = organRamp + 2 * (frameNow % tickFrames);
#endif
        const bool folded = g > 1.0f || ramp != nullptr;
        const float in = 0.5f * inc[s], idt = 1.0f / in;
        const int steps = (int) (2 * n);
        const int m = foldCornerCount;
#ifdef ECHELON_SP16
        const FoldCorner* list = foldCorners;
#else
        const FoldCorner* list = foldCorners + m; // as listed, each at its place in [0, 1); list[m] lies past 1
#endif
        // The corners passed, in order: after step j, y of a step before step j + 1 (which = -1: Strings' saw step).
        // A step moves the phase under half a turn (setSlotHz), so it passes each corner and the saw's step once at most.
        Passed passed[(2 * tickFrames + 2) * (foldCornerMax + 1)];
        int count = 0;
        float wave[2 * tickFrames];
#if ECHELON_NEON32
        float at[2 * tickFrames + 2]; // Four: the phase at each step, for waveFour
#endif
        int own;
#ifdef ECHELON_SP16
        if (M == Model::organ && organTracking)
        {
#if ECHELON_NEON32
            if constexpr (Four)
                own = organSteps<true> (s, steps, ramp, at, passed, count);
            else
#endif
                own = organSteps<false> (s, steps, ramp, wave, passed, count);
        }
        else
#endif
        {
            // ci is the first corner past p, and stop the next corner's place or the turn's, whichever comes first. Out of
            // line (Strings' was on the SP-16), p, ci and stop go through memory at every step.
            auto move = [&] (float& p, int& ci, float& stop, int j) ECHELON_NEON32_INLINE {
                const float q = p + in;
                if (q < stop)
                {
                    p = q;
                    return;
                }
                if (q < 1.0f)
                {
                    for (; list[ci].at <= q; ++ci)
                        passed[count++] = { (q - list[ci].at) * idt, (int16_t) j, (int16_t) ci };
                    p = q;
                }
                else
                {
                    for (; ci < m; ++ci)
                        passed[count++] = { (q - list[ci].at) * idt, (int16_t) j, (int16_t) ci };
                    p = q - 1.0f; // exact: q is in [1, 2)
                    if constexpr (M == Model::strings)
                        passed[count++] = { p * idt, (int16_t) j, (int16_t) -1 };
                    for (ci = 0; list[ci].at <= p; ++ci)
                        passed[count++] = { (p - list[ci].at) * idt, (int16_t) j, (int16_t) ci };
                }
                stop = std::min (list[ci].at, 1.0f);
            };
            float p = phase[s];
            int ci = 0;
            while (list[ci].at <= p)
                ++ci;
            float stop = std::min (list[ci].at, 1.0f);
#if ECHELON_NEON32
            if constexpr (Four)
            {
                // move () at each step, in asm: GCC spilled the list and the count, and stored j and which apart. The same
                // operations on the same values (VFP, as the scalar form), each corner passed stored as move () stores it,
                // with j and which as one word. Two steps a turn of the loop: there are 2 n, and n is never 0
                // (renderSegment's caller). Each step of the pair has its own copy of what follows a step that passes
                // something, so it goes back to the step after it; there stop = min (list[ci].at, 1) is list[ci].at, as
                // every corner before list[m] lies at 1 at most (some round to 1 exactly); stop = 1 when ci is m.
                float* a = at;
                Passed* to = passed + count;
                const FoldCorner* c = list + ci;
                uint32_t jw = (uint32_t) ci << 16, jt;
                float t;
                const float one = 1.0f;
                const float* const after = at + 1;   // j = (a - after) / 4 once at[j] is stored
                const FoldCorner* const last = list + m;
#define ECHELON_STEP(PASS) \
        "vstmia %[a]!, {%[p]}\n\t" \
        "vadd.f32 %[p], %[p], %[in]\n\t" \
        "vcmpe.f32 %[p], %[stop]\n\t" \
        "vmrs APSR_nzcv, fpscr\n\t" \
        "bpl " PASS "\n"
#define ECHELON_STEPS_PASS(L, LOOP, RESUME) \
        L ":\n\t" \
        "sub %[jt], %[a], %[after]\n\t" \
        "asr %[jt], %[jt], #2\n\t" \
        "bfi %[jw], %[jt], #0, #16\n\t" \
        "vcmpe.f32 %[p], %[one]\n\t" \
        "vmrs APSR_nzcv, fpscr\n\t" \
        "bpl 5f\n" \
        LOOP ":\n\t" \
        "vsub.f32 %[t], %[p], %[stop]\n\t" \
        "vmul.f32 %[t], %[t], %[idt]\n\t" \
        "vstmia %[to]!, {%[t]}\n\t" \
        "str %[jw], [%[to]], #4\n\t" \
        "add %[c], %[c], #16\n\t" \
        "add %[jw], %[jw], #65536\n\t" \
        "vldr %[stop], [%[c]]\n\t" \
        "vcmpe.f32 %[stop], %[p]\n\t" \
        "vmrs APSR_nzcv, fpscr\n\t" \
        "bls " LOOP "b\n\t" \
        "cmp %[c], %[last]\n\t" \
        "bne " RESUME "\n\t" \
        "vmov.f32 %[stop], %[one]\n\t" \
        "b " RESUME "\n"
#define ECHELON_STEPS_HEAD \
        "1:\n\t" ECHELON_STEP ("3f") \
        "11:\n\t" ECHELON_STEP ("13f") \
        "2:\n\t" \
        "cmp %[a], %[end]\n\t" \
        "bne 1b\n\t" \
        "b 9f\n" \
        ECHELON_STEPS_PASS ("3", "4", "11b") \
        ECHELON_STEPS_PASS ("13", "14", "2b") \
        "8:\n\t" \
        "cmp %[c], %[last]\n\t" \
        "it eq\n\t" \
        "vmoveq.f32 %[stop], %[one]\n\t" \
        "tst %[jw], #1\n\t" \
        "beq 11b\n\t" \
        "b 2b\n" \
        "5:\n\t" \
        "cmp %[c], %[last]\n\t" \
        "bhs 7f\n" \
        "6:\n\t" \
        "vldr %[t], [%[c]]\n\t" \
        "vsub.f32 %[t], %[p], %[t]\n\t" \
        "vmul.f32 %[t], %[t], %[idt]\n\t" \
        "vstmia %[to]!, {%[t]}\n\t" \
        "str %[jw], [%[to]], #4\n\t" \
        "add %[c], %[c], #16\n\t" \
        "add %[jw], %[jw], #65536\n\t" \
        "cmp %[c], %[last]\n\t" \
        "blo 6b\n" \
        "7:\n\t" \
        "vsub.f32 %[p], %[p], %[one]\n\t"
#define ECHELON_STEPS_TAIL \
        "mov %[c], %[list]\n\t" \
        "bfc %[jw], #16, #16\n\t" \
        "vldr %[stop], [%[c]]\n\t" \
        "vcmpe.f32 %[stop], %[p]\n\t" \
        "vmrs APSR_nzcv, fpscr\n\t" \
        "bhi 8b\n" \
        "10:\n\t" \
        "vsub.f32 %[t], %[p], %[stop]\n\t" \
        "vmul.f32 %[t], %[t], %[idt]\n\t" \
        "vstmia %[to]!, {%[t]}\n\t" \
        "str %[jw], [%[to]], #4\n\t" \
        "add %[c], %[c], #16\n\t" \
        "add %[jw], %[jw], #65536\n\t" \
        "vldr %[stop], [%[c]]\n\t" \
        "vcmpe.f32 %[stop], %[p]\n\t" \
        "vmrs APSR_nzcv, fpscr\n\t" \
        "bls 10b\n\t" \
        "b 8b\n" \
        "9:"
                // The loop updates its registers before it has finished reading
                // its inputs. Describe array accesses with a memory clobber so
                // GCC need not keep three extra array addresses in registers.
#define ECHELON_STEPS_OPERANDS \
        : [p] "+&t"(p), [stop] "+&t"(stop), [a] "+&r"(a), [to] "+&r"(to), [c] "+&r"(c), [jw] "+&r"(jw), [jt] "=&r"(jt), [t] "=&t"(t) \
        : [in] "t"(in), [idt] "t"(idt), [one] "t"(one), [end] "r"(at + steps), [after] "r"(after), [last] "r"(last), \
          [list] "r"(list) \
        : "cc", "memory"
                // At the turn: Strings' saw step, after the corners of the turn and before those of the next
                if constexpr (M == Model::strings)
                    asm (ECHELON_STEPS_HEAD
                         "vmul.f32 %[t], %[p], %[idt]\n\t"
                         "vstmia %[to]!, {%[t]}\n\t"
                         "uxth %[jt], %[jw]\n\t"
                         "movt %[jt], #65535\n\t"
                         "str %[jt], [%[to]], #4\n\t" ECHELON_STEPS_TAIL ECHELON_STEPS_OPERANDS);
                else
                    asm (ECHELON_STEPS_HEAD ECHELON_STEPS_TAIL ECHELON_STEPS_OPERANDS);
#undef ECHELON_STEP
#undef ECHELON_STEPS_PASS
#undef ECHELON_STEPS_HEAD
#undef ECHELON_STEPS_TAIL
#undef ECHELON_STEPS_OPERANDS
                count = (int) (to - passed), ci = (int) (c - list);
            }
            else
#endif
            for (int j = 0; j < steps; ++j)
            {
                float y;
                if constexpr (M == Model::organ)
                {
                    // A sine. At no fold the folder is the identity, and the sine has no corners.
                    const float raw = dsp::sinTurns (p);
                    y = folded ? dsp::foldTri ((ramp != nullptr ? ramp[j] : g) * raw) : raw;
                }
                else if constexpr (M == Model::strings)
                {
                    const float saw = 2.0f * p - 1.0f; // a saw; its step at each turn is smoothed with the corners
                    y = folded ? dsp::foldTri (g * saw) : saw;
                }
                else
                {
                    const float tri = p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p; // a triangle; its corners are listed
                    y = folded ? dsp::foldTri (g * tri) : tri;
                }
                wave[j] = y;
                move (p, ci, stop, j);
            }
            phase[s] = p;
            own = count;
            move (p, ci, stop, steps), move (p, ci, stop, steps + 1); // the next segment's first two steps: here only on this one's last
        }

        // The residuals, step j at corr[j + 3]: from three steps before the segment (already heard, thrown away) to
        // five after it.
#if ECHELON_NEON32
        // Cleared by eleven NEON stores: GCC's {} calls memset through the PLT for each slot's segment. In asm, and not
        // with vst1q_f32, so GCC sees that only corr is written (it takes NEON's builtins for writes anywhere).
        float corr[2 * tickFrames + 12];
        static_assert (sizeof (corr) == 11 * 16);
        {
            float* z = corr;
            asm ("vmov.i32 q8, #0\n\t"
                 ".rept 11\n\tvst1.32 {d16, d17}, [%[z]]!\n\t.endr"
                 : "=m"(corr), [z] "+r"(z)
                 :
                 : "d16", "d17");
        }
#else
        float corr[2 * tickFrames + 9] {};
#endif
        if (foldCarryAt[s] == frameNow)
            corr[3] = foldCarry[s][0], corr[4] = foldCarry[s][1], corr[5] = foldCarry[s][2];
        const float e2 = in * in, e3 = e2 * in, jump = -2.0f * foldTop; // Strings: from fold (g) to -fold (g)
        auto smooth = [&] (const Passed& e) {
            float r[6];
            if constexpr (M == Model::strings)
                if (e.which < 0)
                {
                    dsp::blep6Six (e.y, r);
                    for (int k = 0; k < 6; ++k)
                        corr[e.j + 1 + k] += r[k] * jump;
                    return;
                }
            const FoldCorner& c = list[e.which];
            if constexpr (M == Model::organ)
            {
                float ramp[6], curve[6], jerk[6];
                dsp::blamp6Six (e.y, ramp), dsp::blamp6CurveSix (e.y, curve), dsp::blamp6JerkSix (e.y, jerk);
                const float k1 = c.d1 * in, k2 = c.d2 * e2, k3 = c.d3 * e3;
                for (int k = 0; k < 6; ++k)
                    r[k] = k1 * ramp[k] + (k2 * curve[k] + k3 * jerk[k]);
            }
            else
            {
                dsp::blamp6Six (e.y, r);
                const float k1 = c.d1 * in;
                for (int k = 0; k < 6; ++k)
                    r[k] *= k1;
            }
            for (int k = 0; k < 6; ++k)
                corr[e.j + 1 + k] += r[k];
        };
#if ECHELON_NEON32
        if constexpr (Four)
        {
            // Two or more corners four at a time, each the scalar form to the bit; a lone one, or one left, as smooth ().
            auto smoothAll = [&] (int from, int to) {
                if constexpr (M == Model::organ)
                {
                    int i = from;
                    if (to - from >= 2)
                        i = smoothFour (passed, from, to, list, corr, in, e2, e3);
                    if (i < to)
                        smooth (passed[i]);
                }
                else
                    for (int i = from; i < to;)
                    {
                        if (to - i >= 2)
                            i = rampFour<M> (passed, i, to, list, corr, in);
                        if (i < to)
                            smooth (passed[i++]);
                    }
            };
            smoothAll (0, own);
            foldCarry[s][0] = corr[steps + 3], foldCarry[s][1] = corr[steps + 4], foldCarry[s][2] = corr[steps + 5];
            foldCarryAt[s] = frameNow + (int64_t) n;
            if constexpr (M == Model::organ)
            {
                if (own < count)
                    smoothAhead (passed + own, passed + count, list, corr + 1, steps, in, e2, e3);
            }
            else
                smoothAll (own, count);
            if constexpr (M == Model::organ)
            {
                at[steps] = at[steps + 1] = 0.0f; // read by waveFour's last four when steps leaves two
                waveFour (at, steps, g, folded, ramp, corr, gs, twice);
            }
            else
            {
                // Strings' and Drone's waveFour, added into twice as it goes, in asm: the same operations in the same
                // order (four lanes a turn; when steps leaves two, the last turn's other two lanes are not used).
                const float* a = at;
                const float* r = corr + 3;
                const float* k = gs;
                float* o = twice;
                int left = steps - 4;
#define ECHELON_WAVE_FOUR(GAINS) \
    "vld1.32 {d16-d17}, [%[a]]!\n\t" ECHELON_WAVE_SHAPE \
    "cbz %[folded], 4f\n\t" \
    "vmul.f32 q10, q10, d0[1]\n\t" \
    "vadd.f32 q10, q10, q15\n\t" \
    "vmul.f32 q11, q10, d1[0]\n\t" \
    "vcvt.s32.f32 q11, q11\n\t" \
    "vcvt.f32.s32 q11, q11\n\t" \
    "vmul.f32 q11, q11, d0[0]\n\t" \
    "vsub.f32 q10, q10, q11\n\t" \
    "vsub.f32 q10, q10, q14\n\t" \
    "vabs.f32 q10, q10\n\t" \
    "vsub.f32 q10, q2, q10\n" \
    "4:\n\t" \
    "vld1.32 {d22-d23}, [%[r]]!\n\t" \
    "vadd.f32 q10, q10, q11\n\t" \
    "cbz %[k], 5f\n\t" GAINS \
    "vmov d27, d26\n\t" \
    "vzip.32 d26, d27\n\t" \
    "vmul.f32 q10, q10, q13\n" \
    "5:\n\t"
#define ECHELON_WAVE_ASM \
    asm ("vmov.f32 q0, #4.0\n\t" \
         "vmov.32 d0[1], %[g]\n\t" \
         "vmov.f32 d1, #0.25\n\t" \
         "vmov.f32 s3, #2.0\n\t" \
         "vmov.f32 q1, #0.5\n\t" \
         "vmov.f32 q2, #1.0\n\t" \
         "vmov.f32 q3, #3.0\n\t" \
         "vmov.f32 q14, #2.0\n\t" \
         "vmov.f32 q15, #9.0\n\t" \
         "cmp %[left], #0\n\t" \
         "blt 7f\n" \
         "1:\n\t" ECHELON_WAVE_FOUR ("vld1.32 {d26}, [%[k]]!\n\t") \
         "vld1.32 {d24-d25}, [%[o]]\n\t" \
         "vadd.f32 q12, q12, q10\n\t" \
         "vst1.32 {d24-d25}, [%[o]]!\n\t" \
         "subs %[left], %[left], #4\n\t" \
         "bge 1b\n" \
         "7:\n\t" \
         "adds %[left], %[left], #4\n\t" \
         "beq 9f\n\t" ECHELON_WAVE_FOUR ("vld1.32 {d26[]}, [%[k]]\n\t") \
         "vld1.32 {d24}, [%[o]]\n\t" \
         "vadd.f32 d24, d24, d20\n\t" \
         "vst1.32 {d24}, [%[o]]\n" \
         "9:" \
         : [a] "+r"(a), [r] "+r"(r), [k] "+l"(k), [o] "+r"(o), [left] "+r"(left), "+m"(*(float (*)[2 * tickFrames]) twice) \
         : [g] "r"(g), [folded] "l"((int) folded), "m"(at), "m"(corr), \
           "m"(*(const float (*)[tickFrames]) (gs != nullptr ? gs : at)) \
         : "cc", "d0", "d1", "d2", "d3", "d4", "d5", "d6", "d7", "d16", "d17", "d18", "d19", "d20", "d21", "d22", "d23", \
           "d24", "d25", "d26", "d27", "d28", "d29", "d30", "d31")
                if constexpr (M == Model::strings)
                {
                    // 2 p - 1 (2 in d1[1])
#define ECHELON_WAVE_SHAPE \
    "vmul.f32 q10, q8, d1[1]\n\t" \
    "vsub.f32 q10, q10, q2\n\t"
                    ECHELON_WAVE_ASM;
#undef ECHELON_WAVE_SHAPE
                }
                else
                {
                    // p < 0.5 ? 4 p - 1 : 3 - 4 p
#define ECHELON_WAVE_SHAPE \
    "vmul.f32 q9, q8, d0[0]\n\t" \
    "vcgt.f32 q10, q1, q8\n\t" \
    "vsub.f32 q11, q9, q2\n\t" \
    "vsub.f32 q12, q3, q9\n\t" \
    "vbsl q10, q11, q12\n\t"
                    ECHELON_WAVE_ASM;
#undef ECHELON_WAVE_SHAPE
                }
#undef ECHELON_WAVE_FOUR
#undef ECHELON_WAVE_ASM
            }
            return;
        }
        else
#endif
        {
            for (int i = 0; i < own; ++i)
                smooth (passed[i]);
            foldCarry[s][0] = corr[steps + 3], foldCarry[s][1] = corr[steps + 4], foldCarry[s][2] = corr[steps + 5];
            foldCarryAt[s] = frameNow + (int64_t) n;
            for (int i = own; i < count; ++i)
                smooth (passed[i]);
        }
        if (gs != nullptr)
            for (int j = 0; j < steps; ++j)
                twice[j] += (wave[j] + corr[j + 3]) * gs[j >> 1];
        else
            for (int j = 0; j < steps; ++j)
                twice[j] += wave[j] + corr[j + 3];
    }

#if ECHELON_NEON32
    // Add Organ directly to the oversampled mix. The whole tick buffer is cleared even on
    // short segments, so a final pair may use four lanes. Only the first 2*n steps are read.
    ECHELON_AUDIO_SECTION (s15_wave)
    ECHELON_APART static void waveFour (const float* at, int steps, float g, bool folded, const float* ramp,
                                        const float* corr, const float* gs, float* twice)
    {
        const auto mix = [&] (auto moving, auto scaled) __attribute__ ((always_inline)) {
            for (int j = 0; j < steps; j += 4)
            {
                float32x4_t y = dsp::neon::sinTurns (vld1q_f32 (at + j));
                if (moving || folded)
                {
                    const float32x4_t gain = moving ? vld1q_f32 (ramp + j) : vdupq_n_f32 (g);
                    y = dsp::neon::foldTri (vmulq_f32 (y, gain));
                }
                float32x4_t v = vaddq_f32 (y, vld1q_f32 (corr + j + 3));
                if constexpr (scaled)
                {
                    const float32x2_t two = j + 2 < steps ? vld1_f32 (gs + (j >> 1)) : vld1_dup_f32 (gs + (j >> 1));
                    const float32x2x2_t each = vzip_f32 (two, two);
                    v = vmulq_f32 (v, vcombine_f32 (each.val[0], each.val[1]));
                }
                vst1q_f32 (twice + j, vaddq_f32 (vld1q_f32 (twice + j), v));
            }
        };
        if (gs == nullptr)
        {
            if (ramp != nullptr)
                mix (std::true_type {}, std::false_type {});
            else
                mix (std::false_type {}, std::false_type {});
        }
        else if (ramp != nullptr)
            mix (std::true_type {}, std::true_type {});
        else
            mix (std::false_type {}, std::true_type {});
    }

    // rampFour's kernel in two pieces: from y (q8) and d1 (q9), k1 = d1 in, u = 1 - y, the fifth and sixth residuals
    // (middle (1 + y), and u4 u (-1/720)) zipped so corner l's are in d24 + l; then the second (middle (1 + u)), the
    // third (u's inner piece), the fourth (y's) and the first (y4 y (-1/720)), each times k1, turned so corner 0's first
    // four are in q11, 1's in q12, 2's in q14 and 3's in q15. ECHELON_RAMP_TWO_THREE is rampFour's asm for two or three
    // corners from e (c of them): y in d16 and d17[0], d1 in d18 and d19[0], the other lanes unused.
#define ECHELON_RAMP_FIRST \
    "vmul.f32 q9, q9, d1[1]\n\t" \
    "vmov.f32 q15, #1.0\n\t" \
    "vsub.f32 q10, q15, q8\n\t" \
    "vadd.f32 q11, q15, q8\n\t" \
    "vdup.32 q12, d4[0]\n\t" \
    "vmla.f32 q12, q11, d0[1]\n\t" \
    "vdup.32 q13, d4[1]\n\t" \
    "vmla.f32 q13, q11, q12\n\t" \
    "vdup.32 q12, d5[0]\n\t" \
    "vmla.f32 q12, q11, q13\n\t" \
    "vdup.32 q13, d5[1]\n\t" \
    "vmla.f32 q13, q11, q12\n\t" \
    "vdup.32 q12, d6[0]\n\t" \
    "vmla.f32 q12, q11, q13\n\t" \
    "vmul.f32 q12, q12, q9\n\t" \
    "vmul.f32 q11, q10, q10\n\t" \
    "vmul.f32 q13, q11, q11\n\t" \
    "vmul.f32 q13, q13, q10\n\t" \
    "vmul.f32 q13, q13, d1[0]\n\t" \
    "vmul.f32 q13, q13, q9\n\t" \
    "vzip.32 q12, q13\n\t"
#define ECHELON_RAMP_SECOND \
    "vadd.f32 q14, q15, q10\n\t" \
    "vdup.32 q12, d4[0]\n\t" \
    "vmla.f32 q12, q14, d0[1]\n\t" \
    "vdup.32 q13, d4[1]\n\t" \
    "vmla.f32 q13, q14, q12\n\t" \
    "vdup.32 q12, d5[0]\n\t" \
    "vmla.f32 q12, q14, q13\n\t" \
    "vdup.32 q13, d5[1]\n\t" \
    "vmla.f32 q13, q14, q12\n\t" \
    "vdup.32 q12, d6[0]\n\t" \
    "vmla.f32 q12, q14, q13\n\t" \
    "vmul.f32 q12, q12, q9\n\t" \
    "vdup.32 q13, d2[0]\n\t" \
    "vmla.f32 q13, q10, d0[0]\n\t" \
    "vdup.32 q14, d2[1]\n\t" \
    "vmla.f32 q14, q11, q13\n\t" \
    "vdup.32 q13, d3[0]\n\t" \
    "vmla.f32 q13, q10, q14\n\t" \
    "vdup.32 q14, d3[1]\n\t" \
    "vmla.f32 q14, q10, q13\n\t" \
    "vmul.f32 q14, q14, q9\n\t" \
    "vmul.f32 q10, q8, q8\n\t" \
    "vdup.32 q13, d2[0]\n\t" \
    "vmla.f32 q13, q8, d0[0]\n\t" \
    "vdup.32 q15, d2[1]\n\t" \
    "vmla.f32 q15, q10, q13\n\t" \
    "vdup.32 q13, d3[0]\n\t" \
    "vmla.f32 q13, q8, q15\n\t" \
    "vdup.32 q15, d3[1]\n\t" \
    "vmla.f32 q15, q8, q13\n\t" \
    "vmul.f32 q15, q15, q9\n\t" \
    "vmul.f32 q11, q10, q10\n\t" \
    "vmul.f32 q11, q11, q8\n\t" \
    "vmul.f32 q11, q11, d1[0]\n\t" \
    "vmul.f32 q11, q11, q9\n\t" \
    "vtrn.32 q11, q12\n\t" \
    "vtrn.32 q14, q15\n\t" \
    "vswp d23, d28\n\t" \
    "vswp d25, d30\n\t"
#define ECHELON_RAMP_TWO_THREE \
    asm ("vldm %[k], {d0-d6}\n\t" \
    "vmov.32 d1[1], %[in]\n\t" \
    "vld2.32 {d16-d17}, [%[e]]\n\t" \
    "ldrsh %[t0], [%[e], #6]\n\t" \
    "ldrsh %[t1], [%[e], #14]\n\t" \
    "add %[t0], %[w], %[t0], lsl #4\n\t" \
    "add %[t1], %[w], %[t1], lsl #4\n\t" \
    "vld1.32 {d18[0]}, [%[t0]]\n\t" \
    "vld1.32 {d18[1]}, [%[t1]]\n\t" \
    "cmp %[c], #3\n\t" \
    "bne 3f\n\t" \
    "add %[t0], %[e], #16\n\t" \
    "vld1.32 {d17[0]}, [%[t0]]\n\t" \
    "ldrsh %[t0], [%[e], #22]\n\t" \
    "add %[t0], %[w], %[t0], lsl #4\n\t" \
    "vld1.32 {d19[0]}, [%[t0]]\n" \
    "3:\n\t" \
    ECHELON_RAMP_FIRST \
    "ldrsh %[t0], [%[e], #4]\n\t" \
    "ldrsh %[t1], [%[e], #12]\n\t" \
    "add %[t0], %[z], %[t0], lsl #2\n\t" \
    "add %[t1], %[z], %[t1], lsl #2\n\t" \
    "vldr d28, [%[t0], #16]\n\t" \
    "vadd.f32 d28, d28, d24\n\t" \
    "vstr d28, [%[t0], #16]\n\t" \
    "vldr d28, [%[t1], #16]\n\t" \
    "vadd.f32 d28, d28, d25\n\t" \
    "vstr d28, [%[t1], #16]\n\t" \
    "cmp %[c], #3\n\t" \
    "bne 4f\n\t" \
    "ldrsh %[t2], [%[e], #20]\n\t" \
    "add %[t2], %[z], %[t2], lsl #2\n\t" \
    "vldr d28, [%[t2], #16]\n\t" \
    "vadd.f32 d28, d28, d26\n\t" \
    "vstr d28, [%[t2], #16]\n\t" \
    "4:\n\t" \
    ECHELON_RAMP_SECOND \
    "vld1.32 {d16-d17}, [%[t0]]\n\t" \
    "vadd.f32 q8, q8, q11\n\t" \
    "vst1.32 {d16-d17}, [%[t0]]\n\t" \
    "vld1.32 {d16-d17}, [%[t1]]\n\t" \
    "vadd.f32 q8, q8, q12\n\t" \
    "vst1.32 {d16-d17}, [%[t1]]\n\t" \
    "cmp %[c], #3\n\t" \
    "bne 5f\n\t" \
    "vld1.32 {d16-d17}, [%[t2]]\n\t" \
    "vadd.f32 q8, q8, q14\n\t" \
    "vst1.32 {d16-d17}, [%[t2]]\n" \
    "5:" \
    : "+m"(*(float (*)[2 * tickFrames + 12]) corr), [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2) \
    : [e] "r"(e), [c] "r"(c), [w] "r"(d1s), [z] "r"(at1), [in] "r"(in), [k] "r"(dsp::neon::rampConstants), \
    "m"(*(const P (*)[(2 * tickFrames + 2) * (foldCornerMax + 1)]) passed), \
    "m"(*(const FoldCorner (*)[foldCornerMax]) list), "m"(dsp::neon::rampConstants) \
    : "cc", "d0", "d1", "d2", "d3", "d4", "d5", "d6", "d16", "d17", "d18", "d19", "d20", "d21", "d22", "d23", \
    "d24", "d25", "d26", "d27", "d28", "d29", "d30", "d31");
    // Drone's corners in rampFour when there are four or more: the fours in one loop (the kernel with no tests of c), then
    // two or three left as rampFour takes them. Out of line, so rampFour's own call for two or three stays as short.
    template <typename P>
    __attribute__ ((noinline)) static int rampFoursThen (const P* passed, int from, int to, const FoldCorner* list, float* corr, float in)
    {
        const float* const d1s = &list[0].d1;
        float* const at1 = corr + 1;
        const P* e = passed + from;
        int n = (to - from) >> 2, t0, t1, t2, t3;
        asm ("vldm %[k], {d0-d6}\n\t"
             "vmov.32 d1[1], %[in]\n"
             "1:\n\t"
             "vld2.32 {d16-d19}, [%[e]]!\n\t"
             "ldrsh %[t0], [%[e], #-26]\n\t"
             "ldrsh %[t1], [%[e], #-18]\n\t"
             "ldrsh %[t2], [%[e], #-10]\n\t"
             "ldrsh %[t3], [%[e], #-2]\n\t"
             "add %[t0], %[w], %[t0], lsl #4\n\t"
             "add %[t1], %[w], %[t1], lsl #4\n\t"
             "add %[t2], %[w], %[t2], lsl #4\n\t"
             "add %[t3], %[w], %[t3], lsl #4\n\t"
             "vld1.32 {d18[0]}, [%[t0]]\n\t"
             "vld1.32 {d18[1]}, [%[t1]]\n\t"
             "vld1.32 {d19[0]}, [%[t2]]\n\t"
             "vld1.32 {d19[1]}, [%[t3]]\n\t" ECHELON_RAMP_FIRST
             "ldrsh %[t0], [%[e], #-28]\n\t"
             "ldrsh %[t1], [%[e], #-20]\n\t"
             "ldrsh %[t2], [%[e], #-12]\n\t"
             "ldrsh %[t3], [%[e], #-4]\n\t"
             "add %[t0], %[z], %[t0], lsl #2\n\t"
             "add %[t1], %[z], %[t1], lsl #2\n\t"
             "add %[t2], %[z], %[t2], lsl #2\n\t"
             "add %[t3], %[z], %[t3], lsl #2\n\t"
             "vldr d28, [%[t0], #16]\n\t"
             "vadd.f32 d28, d28, d24\n\t"
             "vstr d28, [%[t0], #16]\n\t"
             "vldr d28, [%[t1], #16]\n\t"
             "vadd.f32 d28, d28, d25\n\t"
             "vstr d28, [%[t1], #16]\n\t"
             "vldr d28, [%[t2], #16]\n\t"
             "vadd.f32 d28, d28, d26\n\t"
             "vstr d28, [%[t2], #16]\n\t"
             "vldr d28, [%[t3], #16]\n\t"
             "vadd.f32 d28, d28, d27\n\t"
             "vstr d28, [%[t3], #16]\n\t" ECHELON_RAMP_SECOND
             "vld1.32 {d16-d17}, [%[t0]]\n\t"
             "vadd.f32 q8, q8, q11\n\t"
             "vst1.32 {d16-d17}, [%[t0]]\n\t"
             "vld1.32 {d16-d17}, [%[t1]]\n\t"
             "vadd.f32 q8, q8, q12\n\t"
             "vst1.32 {d16-d17}, [%[t1]]\n\t"
             "vld1.32 {d16-d17}, [%[t2]]\n\t"
             "vadd.f32 q8, q8, q14\n\t"
             "vst1.32 {d16-d17}, [%[t2]]\n\t"
             "vld1.32 {d16-d17}, [%[t3]]\n\t"
             "vadd.f32 q8, q8, q15\n\t"
             "vst1.32 {d16-d17}, [%[t3]]\n\t"
             "subs %[n], %[n], #1\n\t"
             "bne 1b"
             : "+m"(*(float (*)[2 * tickFrames + 12]) corr), [e] "+r"(e), [n] "+r"(n), [t0] "=&r"(t0), [t1] "=&r"(t1),
               [t2] "=&r"(t2), [t3] "=&r"(t3)
             : [w] "r"(d1s), [z] "r"(at1), [in] "r"(in), [k] "r"(dsp::neon::rampConstants),
               "m"(*(const P (*)[(2 * tickFrames + 2) * (foldCornerMax + 1)]) passed),
               "m"(*(const FoldCorner (*)[foldCornerMax]) list), "m"(dsp::neon::rampConstants)
             : "cc", "d0", "d1", "d2", "d3", "d4", "d5", "d6", "d16", "d17", "d18", "d19", "d20", "d21", "d22", "d23", "d24",
               "d25", "d26", "d27", "d28", "d29", "d30", "d31");
        const int c = (to - from) & 3;
        if (c < 2)
            return to - c;
        ECHELON_RAMP_TWO_THREE;
        return to;
    }

    // Drone's and Strings' smooth () in foldLoop, four corners at a time on NEON, a lane a corner, each lane to the bit
    // as smooth () works it out: blamp6Six (y) times k1 = d1 in (dsp::neon::rampConstants), then each corner's six
    // residuals added into corr in its order. In asm: GCC's form stored the residuals to the stack to add them, spilled,
    // and loaded each constant in two halves. The fifth and sixth go in for every corner first, then the first four:
    // the same order for every sum, as a corner's j is never less than an earlier one's, so the corners that reach a
    // sum with their fifth or sixth come before those that reach it with their first four (and so for any grouping of
    // the corners in order). It stops with one corner or none left, or at Strings' saw step, and returns where. Drone's
    // four or more go to rampFoursThen, its two or three to ECHELON_RAMP_TWO_THREE with no loop around them: GCC's
    // loop, and a call inside it, cost Drone's calls with two or three corners (most of them in Chord) more setup.
    template <Model M, typename P>
    __attribute__ ((noinline)) static int rampFour (const P* passed, int from, int to, const FoldCorner* list, float* corr, float in)
    {
        static_assert (sizeof (P) == 8 && offsetof (P, y) == 0 && offsetof (P, j) == 4 && offsetof (P, which) == 6);
        static_assert (sizeof (FoldCorner) == 16 && offsetof (FoldCorner, d1) == 4);
        const float* const d1s = &list[0].d1; // corner which's d1 16 which bytes on
        float* const at1 = corr + 1;          // a corner's first residual goes to corr[j + 1]
        if constexpr (M != Model::strings)
        {
            if (to - from >= 4)
                return rampFoursThen (passed, from, to, list, corr, in);
            const int c = to - from;
            if (c < 2)
                return from;
            const P* const e = passed + from;
            int t0, t1, t2;
            ECHELON_RAMP_TWO_THREE;
            return to;
        }
        else
        {
            int i = from;
            for (int c; to - i >= 2; i += c)
            {
                const int most = std::min (4, to - i);
                c = most;
                if constexpr (M == Model::strings)
                    for (c = 0; c < most && passed[i + c].which >= 0;)
                        ++c;
                if (c < 2)
                    return i;
                const P* const e = passed + i;
                int t0, t1, t2, t3;
                asm ("vldm %[k], {d0-d6}\n\t"
                     "vmov.32 d1[1], %[in]\n\t"
                     // y of each corner in q8, its d1 in q9 (the lanes past c hold what they held, unused)
                     "cmp %[c], #4\n\t"
                     "bne 2f\n\t"
                     "vld2.32 {d16-d19}, [%[e]]\n\t"
                     "ldrsh %[t0], [%[e], #6]\n\t"
                     "ldrsh %[t1], [%[e], #14]\n\t"
                     "ldrsh %[t2], [%[e], #22]\n\t"
                     "ldrsh %[t3], [%[e], #30]\n\t"
                     "add %[t0], %[w], %[t0], lsl #4\n\t"
                     "add %[t1], %[w], %[t1], lsl #4\n\t"
                     "add %[t2], %[w], %[t2], lsl #4\n\t"
                     "add %[t3], %[w], %[t3], lsl #4\n\t"
                     "vld1.32 {d18[0]}, [%[t0]]\n\t"
                     "vld1.32 {d18[1]}, [%[t1]]\n\t"
                     "vld1.32 {d19[0]}, [%[t2]]\n\t"
                     "vld1.32 {d19[1]}, [%[t3]]\n\t"
                     "b 3f\n"
                     "2:\n\t"
                     "vld2.32 {d16-d17}, [%[e]]\n\t"
                     "ldrsh %[t0], [%[e], #6]\n\t"
                     "ldrsh %[t1], [%[e], #14]\n\t"
                     "add %[t0], %[w], %[t0], lsl #4\n\t"
                     "add %[t1], %[w], %[t1], lsl #4\n\t"
                     "vld1.32 {d18[0]}, [%[t0]]\n\t"
                     "vld1.32 {d18[1]}, [%[t1]]\n\t"
                     "cmp %[c], #3\n\t"
                     "bne 3f\n\t"
                     "add %[t0], %[e], #16\n\t"
                     "vld1.32 {d17[0]}, [%[t0]]\n\t"
                     "ldrsh %[t0], [%[e], #22]\n\t"
                     "add %[t0], %[w], %[t0], lsl #4\n\t"
                     "vld1.32 {d19[0]}, [%[t0]]\n"
                     "3:\n\t"
                     ECHELON_RAMP_FIRST
                     "ldrsh %[t0], [%[e], #4]\n\t"
                     "ldrsh %[t1], [%[e], #12]\n\t"
                     "add %[t0], %[z], %[t0], lsl #2\n\t"
                     "add %[t1], %[z], %[t1], lsl #2\n\t"
                     "vldr d28, [%[t0], #16]\n\t"
                     "vadd.f32 d28, d28, d24\n\t"
                     "vstr d28, [%[t0], #16]\n\t"
                     "vldr d28, [%[t1], #16]\n\t"
                     "vadd.f32 d28, d28, d25\n\t"
                     "vstr d28, [%[t1], #16]\n\t"
                     "cmp %[c], #3\n\t"
                     "blt 4f\n\t"
                     "ldrsh %[t2], [%[e], #20]\n\t"
                     "add %[t2], %[z], %[t2], lsl #2\n\t"
                     "vldr d28, [%[t2], #16]\n\t"
                     "vadd.f32 d28, d28, d26\n\t"
                     "vstr d28, [%[t2], #16]\n\t"
                     "beq 4f\n\t"
                     "ldrsh %[t3], [%[e], #28]\n\t"
                     "add %[t3], %[z], %[t3], lsl #2\n\t"
                     "vldr d28, [%[t3], #16]\n\t"
                     "vadd.f32 d28, d28, d27\n\t"
                     "vstr d28, [%[t3], #16]\n"
                     "4:\n\t"
                     ECHELON_RAMP_SECOND
                     "vld1.32 {d16-d17}, [%[t0]]\n\t"
                     "vadd.f32 q8, q8, q11\n\t"
                     "vst1.32 {d16-d17}, [%[t0]]\n\t"
                     "vld1.32 {d16-d17}, [%[t1]]\n\t"
                     "vadd.f32 q8, q8, q12\n\t"
                     "vst1.32 {d16-d17}, [%[t1]]\n\t"
                     "cmp %[c], #3\n\t"
                     "blt 5f\n\t"
                     "vld1.32 {d16-d17}, [%[t2]]\n\t"
                     "vadd.f32 q8, q8, q14\n\t"
                     "vst1.32 {d16-d17}, [%[t2]]\n\t"
                     "beq 5f\n\t"
                     "vld1.32 {d16-d17}, [%[t3]]\n\t"
                     "vadd.f32 q8, q8, q15\n\t"
                     "vst1.32 {d16-d17}, [%[t3]]\n"
                     "5:"
                     : "+m"(*(float (*)[2 * tickFrames + 12]) corr), [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2), [t3] "=&r"(t3)
                     : [e] "r"(e), [c] "r"(c), [w] "r"(d1s), [z] "r"(at1), [in] "r"(in), [k] "r"(dsp::neon::rampConstants),
                       "m"(*(const P (*)[(2 * tickFrames + 2) * (foldCornerMax + 1)]) passed),
                       "m"(*(const FoldCorner (*)[foldCornerMax]) list), "m"(dsp::neon::rampConstants)
                     : "cc", "d0", "d1", "d2", "d3", "d4", "d5", "d6", "d16", "d17", "d18", "d19", "d20", "d21", "d22", "d23",
                       "d24", "d25", "d26", "d27", "d28", "d29", "d30", "d31");
            }
            return i;
        }
    }
#undef ECHELON_RAMP_FIRST
#undef ECHELON_RAMP_SECOND
#undef ECHELON_RAMP_TWO_THREE

    // Look ahead after saving the carry. A crossing at step n reaches the
    // last two oversampled values and one at n + 1 reaches only the last.
    // Keep the original order for overlapping corners.
    ECHELON_AUDIO_SECTION (s03_ahead)
    __attribute__ ((noinline)) static void smoothAhead (const Passed* p, const Passed* end, const FoldCorner* list, float* at1, int steps, float in, float e2, float e3)
    {
        do
        {
            const FoldCorner& c = list[p->which];
            const float k1 = c.d1 * in, k2 = c.d2 * e2, k3 = c.d3 * e3;
            float a[2], b[2], j[2];
            dsp::blamp6Six<true> (p->y, a);
            dsp::blamp6CurveSix<true> (p->y, b);
            dsp::blamp6JerkSix<true> (p->y, j);
            float* to = at1 + p->j;
            to[0] += k1 * a[0] + (k2 * b[0] + k3 * j[0]);
            if (p->j == steps)
                to[1] += k1 * a[1] + (k2 * b[1] + k3 * j[1]);
        } while (++p != end);
    }

    // Keep one copy of the inlined NEON correction loop. At -O3 GCC 11
    // duplicates it for the last group. Leave a lone corner to smooth ().
    ECHELON_AUDIO_SECTION (s08_smooth)
    __attribute__ ((noinline, optimize ("O2"))) static int smoothFour (const Passed* passed, int from, int to, const FoldCorner* list, float* corr, float in, float e2, float e3)
    {
        int i = from;
        for (int c; to - i >= 2; i += c)
        {
            c = std::min (4, to - i);
            dsp::neon::foldResiduals (passed + i, c, list, in, e2, e3, corr + 1);
        }
        return i;
    }
#endif

#ifdef ECHELON_SP16
    // An edit between ticks changes only the unplayed part of the ramp. The old
    // endpoint already includes the old target for that part. Replace its share,
    // keeping the last rendered gain as the start of the remaining line.
    ECHELON_AUDIO_SECTION (s07_retarget)
    ECHELON_APART void retargetOrgan (bool snap)
    {
        const float target = knob[ParamId::character];
        const bool manual = ! chordBuilt && spreadNow == 0.0f && knob[ParamId::spread] == 0.0f
                            && knob[ParamId::lfoToSpread] == 0.0f && knob[ParamId::envToSpread] == 0.0f
                            && knob[ParamId::lfoToCharacter] == 0.0f && knob[ParamId::envToCharacter] == 0.0f;
        const int at = (int) (frameNow % tickFrames);
        if (! snap && at && manual && organManual && target != organTarget)
        {
            const float start = organMoving ? organRamp[2 * at - 1] : foldGain;
            const int left = tickFrames - at;
            const float next = characterNow + organShare[left] * (target - organTarget);
            characterNow = std::clamp (next, 0.0f, 1.0f);
            // rampOrgan indexes from the tick's start, including for multiple edits within a tick.
            organFrom = start - (1.0f + 6.0f * characterNow - start) * ((float) at / (float) left);
            characterRampTicks = characterRampTop;
        }
        organTarget = target;
        organManual = manual;
    }

    // The corners of g sin(2 pi t) move during a drag. At the ramp midpoint
    // dt/dg = d2 / (4 pi^2 g d1). Keep the list ordered even near a sine
    // peak, and each crossing slower than the slot. Include both lookahead steps.
    ECHELON_APART void organSlopes()
    {
        const int m = foldCornerCount;
        const FoldCorner* list = foldCorners;
        const float k = (foldGain - organFrom) * (0.5f / tickFrames) / (39.478418f * foldCornersGain);
        for (int i = 0; i < m; ++i)
        {
            const float before = i ? list[i - 1].at : 0.0f;
            const float after = i + 1 < m ? list[i + 1].at : 1.0f;
            const float gap = std::min (list[i].at - before, after - list[i].at);
            const float limit = std::min (0.25f * inc[0], gap * (0.49f / (tickFrames + 3)));
            organSpeed[i] = std::clamp (k * list[i].d2 / list[i].d1, -limit, limit);
        }
    }

    // A single pass in phase order, including the next two steps for the
    // current segment's last samples. Evaluate each line from its tick offset
    // so looking ahead gives the same crossing as the next block.
    template <bool Four, class P>
    ECHELON_APART int organSteps (int s, int steps, const float* ramp, float* wave, P* passed, int& count)
    {
        const int m = foldCornerCount;
        const FoldCorner* list = foldCorners;
        const float in = 0.5f * inc[s];
        float p = phase[s];
        float t = (float) (2 * (int) (frameNow % tickFrames) + 1 - tickFrames);
        int c = 0, own = 0;
        // A refit can shift a corner by a few ulps across the boundary. Keep
        // the next index, or that corner could be missed or counted twice.
        if (organUntil[s] == frameNow && foldCarryAt[s] == frameNow && organCount[s] > 0)
        {
            c = organNext[s];
            if (organCount[s] != m)
            {
                // In each half-turn the innermost pair appears or disappears
                // around the sine peak. Preserve the count from the nearer
                // zero crossing and test only newly added corners.
                const int old = organCount[s] / 4, now = m / 4;
                const int half = c < 2 * old ? 0 : 2;
                const int at = c - half * old;
                if (at > old)
                    c = (half + 2) * now - std::min (2 * old - at, now);
                else
                {
                    c = half * now + std::min (at, now);
                    if (at == old)
                        while (c < (half + 2) * now - old && list[c].at + organSpeed[c] * t <= p)
                            ++c;
                }
            }
        }
        else
            while (c < m && list[c].at + organSpeed[c] * t <= p)
                ++c;
        // Between crossings the same straight line applies. Keep its origin
        // and speed in registers. The end of the turn is a stationary line.
        float edge = c < m ? list[c].at : 1.0f;
        float speed = c < m ? organSpeed[c] : 0.0f;
        auto advance = [&] (int j) __attribute__ ((always_inline)) {
            p += in;
            t += 1.0f;
            while (p >= edge + speed * t)
            {
                if (c == m)
                    p -= 1.0f, c = 0;
                else
                {
                    const float d = p - (edge + speed * t);
                    const float y = std::min (1.0f, d / (in - speed));
                    passed[count++] = { y, (int16_t) j, (int16_t) c };
                    ++c;
                }
                edge = c < m ? list[c].at : 1.0f;
                speed = c < m ? organSpeed[c] : 0.0f;
            }
        };
        int j = 0;
        if constexpr (Four)
        {
            // If the end is before the next corner, every earlier step is too:
            // phase advances faster than the line, and the turn itself is a stop.
            while (j + 4 <= steps)
            {
                const float a = p + in, b = a + in, d = b + in, end = d + in;
                if (end < edge + speed * (t + 4.0f))
                {
                    // Store from the four scalar registers. GCC 11 otherwise packs
                    // them into a vector via a temporary on the stack.
                    volatile float* out = wave + j;
                    out[0] = p, out[1] = a, out[2] = b, out[3] = d;
                    p = end;
                    t += 4.0f;
                    j += 4;
                }
                else
                {
                    const int until = j + 4;
                    do
                    {
                        wave[j] = p;
                        advance (j++);
                    } while (j < until);
                }
            }
        }
        for (; j < steps; ++j)
        {
            if constexpr (Four)
                wave[j] = p;
            else
                wave[j] = dsp::foldTri (ramp[j] * dsp::sinTurns (p));
            advance (j);
        }
        phase[s] = p;
        own = count;
        organUntil[s] = frameNow + steps / 2;
        organNext[s] = c;
        organCount[s] = m;
        advance (steps);
        advance (steps + 1);
        return own;
    }

    // At twice the sample rate, glide from the last tick's fold gain to this one's.
    // Each step is counted from the tick's start so events can split the ramp anywhere.
    ECHELON_AUDIO_SECTION (s06_ramp)
    ECHELON_APART void rampOrgan()
    {
        const float step = (foldGain - organFrom) * (0.5f / tickFrames);
#if ECHELON_NEON32
        if (dsp::neon::roundsAsScalar())
        {
            static_assert (2 * tickFrames % 4 == 0);
            const float32x4_t from = vdupq_n_f32 (organFrom);
            float32x4_t at = { 1.0f, 2.0f, 3.0f, 4.0f };
            for (int i = 0; i < 2 * tickFrames; i += 4)
            {
                vst1q_f32 (organRamp + i, vmlaq_n_f32 (from, at, step));
                at = vaddq_f32 (at, vdupq_n_f32 (4.0f));
            }
            return;
        }
#endif
        for (int i = 0; i < 2 * tickFrames; ++i)
            organRamp[i] = organFrom + step * (float) (i + 1);
    }
#endif

    // At a tick: where the folded wave of this model turns in a turn of its slot, at this fold gain g, and by how much
    // (the slope's turn is -2 s(c) times the wave's slope there, s(c) the folder's slope just under c: +1 for c = 1,
    // 5, ..., -1 for c = 3, 7, ... and -1, -5, ...). Organ's sine g sin (2 pi t) crosses c at asin (c / g) / 2 pi
    // rising and half a turn less that falling, at a slope of 2 pi sqrt (g^2 - c^2); there its second derivative
    // turns by 8 pi^2 c s(c) rising (the opposite falling) and its third by -4 pi^2 times the slope's. Strings' saw
    // g (2t - 1) crosses at (c / g + 1) / 2, at a slope of 2g. Drone's triangle crosses at (c / g + 1) / 4 rising and
    // one less that falling, at a slope of 4g; its own corners turn by 8g s(g) at 0 and -8g s(g) at a half turn.
    ECHELON_AUDIO_SECTION (s05_corners)
    __attribute__ ((noinline)) void listFoldCorners()
    {
        float g = foldGain;
#ifdef ECHELON_SP16
        if (built == Model::organ)
        {
            // Keep modulation alone on its original path and stop interpolating on a snap.
            // Even on a cache hit, the previous tick may have ended a ramp.
            organMoving = characterRampTicks == characterRampTop && organFrom != g;
            if (organMoving)
                rampOrgan();
            // On the unspread stack every slot has the same increment. List the
            // corners halfway through the tick, then follow them with organSlopes.
            organTracking = organMoving && organManual;
            if (organTracking)
                g = std::clamp (0.5f * (organFrom + foldGain), 1.0f, 7.0f);
        }
#endif
        if (g == foldCornersGain && built == foldCornersModel)
            return;
        foldCornersGain = g, foldCornersModel = built;
        int odd = 0; // 1, 3, ... under g: how many (no libm here: this runs each tick that g moves)
        if (g > 1.0f)
        {
            const float h = (g - 1.0f) * 0.5f;
            odd = (int) h;
            odd += (float) odd < h ? 1 : 0;
        }
        auto slopeUnder = [] (int c) { return (c % 4 + 4) % 4 == 1 ? 1.0f : -1.0f; };
#ifdef ECHELON_SP16
        FoldCorner* list = foldCorners;
#else
        FoldCorner list[foldCornerMax];
#endif
        int m = 0;
        if (built == Model::organ)
        {
            float at[3], d1[3], d2[3];
            for (int i = 0; i < odd; ++i)
            {
                const int c = 2 * i + 1;
                const float r = std::sqrt ((g - (float) c) * (g + (float) c)); // an instruction, not a call
                at[i] = dsp::asinTurns ((float) c / g);
                d1[i] = -2.0f * slopeUnder (c) * 6.2831853f * r;
                d2[i] = 78.956835f * (float) c * slopeUnder (c);
            }
            // Rising through 1, 3, 5 and falling through 5, 3, 1; half a turn on, the same negated (the folded sine
            // is odd about a half turn): falling through -1, -3, -5 and rising through -5, -3, -1.
            for (int i = 0; i < odd; ++i)
                list[m++] = { at[i], d1[i], d2[i], -39.478418f * d1[i] };
            for (int i = odd - 1; i >= 0; --i)
                list[m++] = { 0.5f - at[i], d1[i], -d2[i], -39.478418f * d1[i] };
            for (int i = 0; i < odd; ++i)
                list[m++] = { 0.5f + at[i], -d1[i], -d2[i], 39.478418f * d1[i] };
            for (int i = odd - 1; i >= 0; --i)
                list[m++] = { 1.0f - at[i], -d1[i], d2[i], 39.478418f * d1[i] };
        }
        else if (built == Model::strings)
        {
            for (int c = -(2 * odd - 1); c <= 2 * odd - 1 && odd > 0; c += 2)
                list[m++] = { 0.5f * ((float) c / g + 1.0f), -4.0f * g * slopeUnder (c), 0.0f, 0.0f };
            foldTop = dsp::fold (g).tri;
        }
        else
        {
            const float top = 8.0f * g * (odd % 2 == 0 ? 1.0f : -1.0f); // s(g): the folder's slope just under g
            list[m++] = { 0.0f, top, 0.0f, 0.0f };
            for (int c = -(2 * odd - 1); c <= 2 * odd - 1 && odd > 0; c += 2)
                list[m++] = { 0.25f * ((float) c / g + 1.0f), -8.0f * g * slopeUnder (c), 0.0f, 0.0f };
            list[m++] = { 0.5f, -top, 0.0f, 0.0f };
            for (int c = 2 * odd - 1; c >= -(2 * odd - 1) && odd > 0; c -= 2)
                list[m++] = { 1.0f - 0.25f * ((float) c / g + 1.0f), -8.0f * g * slopeUnder (c), 0.0f, 0.0f };
        }
#ifdef ECHELON_SP16
        list[m] = { 4.0f, 0.0f, 0.0f, 0.0f };
#else
        for (int copy = 0; copy < 3; ++copy)
            for (int i = 0; i < m; ++i)
            {
                foldCorners[copy * m + i] = list[i];
                foldCorners[copy * m + i].at += (float) (copy - 1);
            }
        foldCorners[3 * m] = { 4.0f, 0.0f, 0.0f, 0.0f };
#endif
        foldCornerCount = m;
    }

    // A triangle's two corners (its slope turning by +8 at t = 0 and by -8 at t = 0.5, in turns) smoothed over a sample
    // either side: two-point polyBLAMP, (1 - |d|)^3 / 6 of the slope's turn a sample, d samples from the corner. Times
    // 8 dt (the turn a sample), added to the triangle.
    static inline float corners (float t, float dt, float idt)
    {
        auto blamp = [dt, idt] (float u) {
            float d;
            if (u < dt)
                d = 1.0f - u * idt;
            else if (u > 1.0f - dt)
                d = 1.0f - (1.0f - u) * idt;
            else
                return 0.0f;
            return d * d * d * (1.0f / 6.0f);
        };
        return blamp (t) - blamp (t < 0.5f ? t + 0.5f : t - 0.5f);
    }
    // A step of -2 at t = 0 (and +2 for a rising edge, subtracted), smoothed over a sample either side: two-sample
    // polynomial band-limiting (PolyBLEP) for a phase t in [0, 1) moving dt a sample.
    static inline float polyBlep (float t, float dt, float idt)
    {
        if (t < dt)
        {
            const float u = t * idt;
            return u + u - u * u - 1.0f;
        }
        if (t > 1.0f - dt)
        {
            const float u = (t - 1.0f) * idt;
            return u * u + u + u + 1.0f;
        }
        return 0.0f;
    }

    // The Short Delay (Noise, Grain): a comb of 0.25-12 ms with feedback, faded in over the first fifth of the knob.
    void shortDelay (float* x, uint32_t n)
    {
        const float d = std::min (std::max (combDelayNow, 1.0f), (float) (combSize - 2));
        const int whole = (int) d;
        const float frac = d - (float) whole;
        const float mix = combMix;
        for (uint32_t i = 0; i < n; ++i)
        {
            const int a = (combWrite - whole) & (combSize - 1), b = (a - 1) & (combSize - 1);
            const float delayed = comb[a] + (comb[b] - comb[a]) * frac;
            const float y = x[i] + 0.78f * delayed;
            comb[combWrite] = y;
            combWrite = (combWrite + 1) & (combSize - 1);
            x[i] = x[i] + mix * (0.4f * y - x[i]);
        }
    }
    // Metal's modulator at full depth, brought to the FM depth while Character's knob moves (0.4.13, glideCharacter): a
    // straight line across the tick, as shortDelayRamped.
    ECHELON_APART void rampModulation (float* mod, uint32_t n)
    {
        const float step = (fmIndex - fmFrom) * (1.0f / (float) tickFrames);
        const int into = (int) (frameNow % tickFrames) + 1;
        for (uint32_t i = 0; i < n; ++i)
            mod[i] *= fmFrom + step * (float) (into + (int) i);
    }
    // The Short Delay while Character's knob moves (0.4.13, glideCharacter): its time and mix go in a straight line
    // across the tick, counted from the tick's first frame, so where a block or an event splits it decides nothing. Out
    // of line, and calling nothing, as glideComp: with the knob still the loop above plays, to the bit.
    ECHELON_APART void shortDelayRamped (float* x, uint32_t n)
    {
        const float top = (float) (combSize - 2);
        const float from = combDelayFrom < 1.0f ? 1.0f : combDelayFrom > top ? top : combDelayFrom;
        const float to = combDelayNow < 1.0f ? 1.0f : combDelayNow > top ? top : combDelayNow;
        const float step = (to - from) * (1.0f / (float) tickFrames), mixStep = (combMix - combMixFrom) * (1.0f / (float) tickFrames);
        const int into = (int) (frameNow % tickFrames) + 1;
        float hold = combHold; // (0 but after restartShortDelay)
        for (uint32_t i = 0; i < n; ++i)
        {
            const float at = (float) (into + (int) i);
            const float d = from + step * at, mix = combMixFrom + mixStep * at;
            const int whole = (int) d;
            const float frac = d - (float) whole;
            const int a = (combWrite - whole) & (combSize - 1), b = (a - 1) & (combSize - 1);
            const float delayed = comb[a] + (comb[b] - comb[a]) * frac;
            const float y = x[i] + 0.78f * delayed;
            comb[combWrite] = y - hold * x[i];
            hold = hold > combHoldStep ? hold - combHoldStep : 0.0f;
            combWrite = (combWrite + 1) & (combSize - 1);
            x[i] = x[i] + mix * (0.4f * y - x[i]);
        }
        combHold = hold;
    }

    // The envelope's next level.
    inline float envNext()
    {
        switch (envStage)
        {
            case Stage::idle: return 0.0f;
            case Stage::attack:
                if (envLevel < envPeak)
                {
                    envLevel += (1.3f * envPeak - envLevel) * attackCoef;
                    if (envLevel > envPeak)
                        envLevel = envPeak;
                }
                if (envLevel >= envPeak) // reached; from above (a softer retrigger) it settles in hold or decays
                    envStage = envMode() == EnvMode::ad || droneMode() ? Stage::decay : (gate ? Stage::hold : Stage::release);
                break;
            case Stage::hold: envLevel += (envPeak - envLevel) * holdCoef; break;
            case Stage::decay:
            case Stage::release:
                envLevel *= releaseCoef;
                if (envLevel < 1.0e-5f)
                    envLevel = 0.0f, envStage = Stage::idle;
                break;
            case Stage::choke:
                envLevel -= chokeStep;
                if (envLevel <= 0.0f)
                    envLevel = 0.0f, envStage = Stage::idle;
                break;
        }
        return envLevel;
    }

    // The Drone hold's next level (L3): the envelope's attack, hold, release and choke, with no decay.
    inline float holdNext()
    {
        switch (holdStage)
        {
            case Stage::idle: return 0.0f;
            case Stage::attack:
                if (holdLevel < holdPeak)
                {
                    holdLevel += (1.3f * holdPeak - holdLevel) * attackCoef;
                    if (holdLevel > holdPeak)
                        holdLevel = holdPeak;
                }
                if (holdLevel >= holdPeak)
                    holdStage = Stage::hold;
                break;
            case Stage::hold: holdLevel += (holdPeak - holdLevel) * holdCoef; break;
            case Stage::choke:
                holdLevel -= chokeStep;
                if (holdLevel <= 0.0f)
                    holdLevel = 0.0f, holdStage = Stage::idle;
                break;
            default:
                holdLevel *= releaseCoef;
                if (holdLevel < 1.0e-5f)
                    holdLevel = 0.0f, holdStage = Stage::idle;
                break;
        }
        return holdLevel;
    }

    inline float percNext()
    {
        switch (percStage)
        {
            case Stage::idle: return 0.0f;
            case Stage::attack:
                percRamp += percRampStep;
                percLevel = percRamp >= percPeak ? percPeak : percRamp;
                if (percRamp >= percPeak)
                    percStage = Stage::decay;
                break;
            case Stage::choke:
                percLevel -= chokeStep;
                if (percLevel <= 0.0f)
                    percLevel = 0.0f, percStage = Stage::idle;
                break;
            default:
                percLevel *= percCoef;
                if (percLevel < 1.0e-5f)
                    percLevel = 0.0f, percStage = Stage::idle;
                break;
        }
        return percLevel;
    }

    // The percussion's sound before its envelope: a thump that falls to its pitch, blended (Perc Tone) toward a short
    // noise transient. The fall's start stays under 0.45 of the rate.
    inline float percSound()
    {
        const float step = thumpInc * (1.0f + percFallDepth * thumpBend);
        thumpPhase += step < 0.45f ? step : 0.45f;
        if (thumpPhase >= 1.0f)
            thumpPhase -= (float) (int) thumpPhase;
        thumpBend *= thumpBendCoef;
        const float thump = dsp::sinTurns (thumpPhase);
        const float nz = percNoise.next();
        percHp = 0.7f * (percHp + nz - percNoisePrev);
        percNoisePrev = nz;
        clickLevel *= clickCoef;
        const float transient = 0.8f * percHp + 0.9f * clickLevel;
        return thump + (transient - thump) * knob[ParamId::percTone];
    }

    // Filter Style and Reso Comp during transitions and for nonzero knees.
    // On ARMv7 inline both filter stages into the mixer to keep
    // intermediate samples in registers.
#if ECHELON_NEON32
    ECHELON_NEON32_INLINE
#else
    ECHELON_APART
#endif
    float styledFilters (float x, float k, bool comp)
    {
        float low, high;
        if (f1.sat > 0.0f)
            f1.runAnalog<true> (x, low, high);
        else
            f1.runAnalog<false> (x, low, high);
        float into2;
        if (f1Blending) // F1's Mode crossing over, as in renderSegment
        {
            f1Blend += f1BlendStep;
            if (f1Blend >= 1.0f || f1Blend <= 0.0f)
                f1Blend = f1HighPass ? 1.0f : 0.0f, f1Blending = false;
            const float u = f1Blend;
            into2 = low + (high - low) * (u * u * (3.0f - 2.0f * u));
        }
        else
            into2 = f1HighPass ? high : low;
        if (f2.sat > 0.0f)
            f2.runAnalog<true> (into2, low, high);
        else
            f2.runAnalog<false> (into2, low, high);
        return comp ? compensate (low, k) : low;
    }

    ECHELON_NEON32_INLINE float compensate (float low, float k)
    {
        const float v = (low - compState) * compCoef;
        const float under = v + compState;
        compState = under + v;
        return (compDrySmooth.start + compDrySmooth.step * k) * low + (compLowSmooth.start + compLowSmooth.step * k) * under;
    }

    void renderSegment (float* left, float* right, uint32_t n, uint32_t intoTick)
    {
        const bool idle = voiceIdle();
        tickBusy |= ! idle;
        // Resting: nothing plays and the spring was cleared. Every per-sample state stands still until something
        // plays, at a frame that does not depend on the blocks.
        if (idle && quietTicks >= quietTicksToRest)
        {
            std::memset (left, 0, n * sizeof (float));
            if (right != nullptr)
                std::memset (right, 0, n * sizeof (float));
            return;
        }
        // No oscillator can sound in this segment if the voice is idle now and was at the tick's start (so it was not
        // running earlier in the tick): their state stands still.
        float osc[tickFrames];
        if (idle && oscRestTick)
            std::memset (osc, 0, sizeof (osc)), down.clear();
        else
            renderOscillators (osc, n);
#ifdef ECHELON_SP16
        // Neither the hold nor a mode change or wet fade can start mid-segment.
        // A saturated filter with zero knee still needs the analog calculation
        // when Reso Comp is active. Select that path even during level edits.
        if (holdStage == Stage::idle && ! wetFading && ! f1Blending && f1.knee == 0.0f && f2.knee == 0.0f)
        {
            bool moving = false;
            if (! levelsSettled && ! compWorking && ! returnLimits)
                for (const Smoothed& s : smooth)
                    moving |= s.step != 0.0f;
            if (! moving && ! returnLimits && ! compWorking && f1.sat == 0.0f && f2.sat == 0.0f)
                return mixSegment<Mix::steady> (left, right, n, intoTick, osc);
            if (compWorking && f1.sat > 0.0f && f2.sat > 0.0f)
                return mixSegment<Mix::driven> (left, right, n, intoTick, osc);
        }
        mixSegment<Mix::general> (left, right, n, intoTick, osc);
    }

    enum class Mix { general, steady, driven };

    // The host outputs and the local oscillator buffer are separate from the engine.
    template <Mix path>
#if ECHELON_NEON32
    __attribute__ ((hot))
#endif
    ECHELON_APART void mixSegment (float* left, float* right, uint32_t n, uint32_t intoTick, const float* osc) __restrict__
    {
        constexpr bool General = path == Mix::general;
        constexpr bool Driven = path == Mix::driven;
        constexpr bool Ramping = path != Mix::steady;
#else
        constexpr bool General = true, Driven = false, Ramping = true;
#endif
        const Smoothed sOsc = smooth[smoothOsc], sPerc = smooth[smoothPerc], sDry = smooth[smoothDry], sWet = smooth[smoothWet],
                       sOut = smooth[smoothOut], sRet = smooth[smoothReturn], sDrive = smooth[smoothDrive], sPost = smooth[smoothDrivePost];
        const bool comp = compWorking;
        if (! comp)
            compState = 0.0f;
        const bool styled = General && (comp || f1.knee > 0.0f || f2.knee > 0.0f); // Filter Style or Reso Comp at work
        float peak = tickPeak;
        const bool saturate1 = General && f1.sat > 0.0f, saturate2 = General && f2.sat > 0.0f;
        const bool envOpensVca = ! droneMode(); // in Drone the hold alone opens it for the oscillators (L3)
#if ECHELON_NEON32
        // ARMv7: the spring's loop runs after the segment's samples (springLoop), from what goes into it here; the taps
        // are read here, as they return to the mixer.
        float into[tickFrames + 3];
        const int first = tankWrite;
        uint32_t from = 0; // the first sample still to go through it (after a clear, the next)
#endif
        for (uint32_t i = 0; i < n; ++i)
        {
            // When every step is zero, multiplying by one gives the same
            // signed zero and lets the compiler move all eight sums outside.
            const float k = Ramping ? (float) (intoTick + i + 1) : 1.0f;
            const float oscLevel = sOsc.start + sOsc.step * k, percLevelKnob = sPerc.start + sPerc.step * k;
            const float dryGain = sDry.start + sDry.step * k, wetGain = sWet.start + sWet.step * k;
            const float out = sOut.start + sOut.step * k, returnGain = sRet.start + sRet.step * k;
            // The shared VCA opens to the louder of the voice's level (the envelope, or in Drone the hold) and the
            // percussion's gate (the plan's Perc-only rule). Each source is scaled ahead of the filters so that after
            // the VCA it follows its own envelope: a Perc hit from silence sounds full with the oscillators shut, and
            // over a ringing tail it neither lifts the tail nor cuts it.
            const float env = envNext();
            const float held = General ? holdNext() : 0.0f;
            const float amp = envOpensVca && env > held ? env : held;
            const float pg = percNext();
            const float vca = amp > pg ? amp : pg;
            float x = returnSample;
            if (vca > 0.0f)
            {
                const float inv = 1.0f / vca;
                x += osc[i] * oscLevel * (amp * inv);
                if (pg > 0.0f)
                    x += percSound() * percLevelKnob * (pg * inv);
            }
            // Mixer drive, then F1 into F2, then the VCA.
            const float drive = sDrive.start + sDrive.step * k, post = sPost.start + sPost.step * k;
            x = post * dsp::softClip (drive * x * (1.0f / mixHeadroom));
            float low;
            if constexpr (Driven)
            {
                float high;
                f1.runAnalog<true, true> (x, low, high);
                f2.runAnalog<true, true> (f1HighPass ? high : low, low, high);
                low = compensate (low, k);
            }
            else if (__builtin_expect (styled, false)) // the filters of 0.4.7 by default
                low = styledFilters (x, k, comp);
            else
            {
                float high;
                if (saturate1)
                    f1.runSaturating (x, low, high);
                else
                    f1.run (x, low, high);
                float into2;
                if (General && f1Blending) // F1's Mode crossing over
                {
                    f1Blend += f1BlendStep;
                    if (f1Blend >= 1.0f || f1Blend <= 0.0f)
                        f1Blend = f1HighPass ? 1.0f : 0.0f, f1Blending = false;
                    const float u = f1Blend; // S-shaped, as the oscillators' switch
                    into2 = low + (high - low) * (u * u * (3.0f - 2.0f * u));
                }
                else
                    into2 = f1HighPass ? high : low;
                if (saturate2)
                    f2.runSaturating (into2, low, high);
                else
                    f2.run (into2, low, high);
            }
            const float dry = low * vca;
            // The spring: the dry signal in, a dispersive loop, two taps out; their mean returns to the mixer.
            float in = dry * springIn;
            if (pingDue)
                in += 0.7f, pingDue = false;
            if (loopSeedDue)
                in += loopSeed, loopSeedDue = false;
            float tl, tr;
#if ECHELON_NEON32
            into[i] = in;
            tl = tank[(first + (int) i - tapLeft) & tankMask];
            tr = tank[(first + (int) i - tapRight) & tankMask];
#else
            springTick (in, tl, tr);
#endif
            float fade = 1.0f;
            if (General && wetFading)
            {
                fade = wetFade;
                wetFade -= chokeStep;
                if (wetFade <= 0.0f)
                {
                    clearTank();
#if ECHELON_NEON32
                    from = i + 1; // what went in so far would be cleared
#endif
                    wetFade = 1.0f;
                    wetFading = false;
                    fade = 0.0f;
                    tl = tr = 0.0f;
                }
            }
            const float mono = 0.5f * (tl + tr), side = 0.5f * (tl - tr) * springWidthNow;
            returnSample = General && wetFading ? 0.0f : (General || Driven) && returnLimits ? limitReturn (mono * returnGain) : mono * returnGain;
            const float wet = wetGain * fade;
            const float d = dry * dryGain;
            left[i] = limit ((d + (mono + side) * wet) * out);
            if (right != nullptr)
                right[i] = limit ((d + (mono - side) * wet) * out);
            const float a = std::fabs (tl) > std::fabs (tr) ? std::fabs (tl) : std::fabs (tr);
            peak = a > peak ? a : peak;
        }
        tickPeak = peak;
#if ECHELON_NEON32
        springLoop (into, n, from);
#endif
    }

    // The return's limiter (L2), past returnOverStart: unity up to the knee, then a soft approach to the ceiling with
    // no corner in the slope (returnKnee and returnCeiling once it is fully in). A loop over unity grows until it
    // holds here, so a runaway tone stays at a set level.
    float limitReturn (float x) const
    {
        const float a = std::fabs (x);
        if (a <= returnKneeNow)
            return x;
        const float y = returnKneeNow + returnSpanNow * dsp::softClip ((a - returnKneeNow) * returnSpanInv);
        return x < 0.0f ? -y : y;
    }

    // Unity up to the knee, then a soft clip to 1 with no corner in the slope.
    static float limit (float x)
    {
        const float a = std::fabs (x);
        if (a <= limiterKnee)
            return x;
        const float y = limiterKnee + (1.0f - limiterKnee) * dsp::softClip ((a - limiterKnee) * (1.0f / (1.0f - limiterKnee)));
        return x < 0.0f ? -y : y;
    }

#if ! ECHELON_NEON32
    // One sample of the spring tank. The loop: the input plus the decayed, damped, DC-blocked and softly saturated
    // feedback, through ten stretched first-order allpasses (the dispersion that makes a spring chirp), into the delay.
    inline void springTick (float in, float& tl, float& tr)
    {
        tankModPhase += tankModInc;
        if (tankModPhase >= 1.0f)
            tankModPhase -= 1.0f;
        const float d = (float) tankLength + tankModDepth * dsp::sinTurns (tankModPhase);
        const int whole = (int) d;
        const float frac = d - (float) whole;
        const int a = (tankWrite - whole) & tankMask, b = (a - 1) & tankMask;
        float fb = tank[a] + (tank[b] - tank[a]) * frac;
        tankLp += (fb - tankLp) * tankDamp;
        const float hp = tankLp - dcX + 0.995f * dcY;
        dcX = tankLp, dcY = hp;
        // Asymmetric saturation: slope at most 1, zero at zero.
        fb = dsp::softClip (hp + satBias) - satOffset;
        float u = in + tankGain * fb;
        // Dispersion: H(z) = (c + z^-3) / (1 + c z^-3), ten in a row.
        const int now = apAt, back = (apAt + 1) & 3;
        for (int k = 0; k < dispersionStages; ++k)
        {
            const float y = dispersionCoef * u + apX[k][back] - dispersionCoef * apY[k][back];
            apX[k][now] = u;
            apY[k][now] = y;
            u = y;
        }
        apAt = (apAt + 1) & 3;
        tank[tankWrite] = u;
        tl = tank[(tankWrite - tapLeft) & tankMask];
        tr = tank[(tankWrite - tapRight) & tankMask];
        tankWrite = (tankWrite + 1) & tankMask;
    }
#else
    // springTick over the segment's n samples after them, from what went into the spring (in) and from sample from
    // on (the ones before were cleared). Its taps, the loop's read and the modulation's sine for four samples at a time
    // where the FPSCR rounds as NEON does, lie at least a segment back at every rate prepare () allows (the nearest,
    // the left tap, is 170 samples at 8 kHz), so they read nothing this segment's loop is still to write.
    ECHELON_AUDIO_SECTION (s12_spring)
    __attribute__ ((noinline)) void springLoop (float* in, uint32_t n, uint32_t from)
    {
        float phase[tickFrames + 3], wobble[tickFrames + 3];
        float ph = tankModPhase;
        for (uint32_t t = 0; t < n; ++t)
        {
            ph += tankModInc;
            if (ph >= 1.0f)
                ph -= 1.0f;
            phase[t] = ph;
        }
        tankModPhase = ph;
        const int first = tankWrite;
        tankWrite = (first + (int) n) & tankMask;
        if (from >= n)
            return;
        if (dsp::neon::roundsAsScalar())
            for (uint32_t t = from; t < n; t += 4)
                vst1q_f32 (wobble + t, dsp::neon::sinTurns (vld1q_f32 (phase + t)));
        else
            for (uint32_t t = from; t < n; ++t)
                wobble[t] = dsp::sinTurns (phase[t]);
        float lp = tankLp, x1 = dcX, y1 = dcY;
        for (uint32_t t = from; t < n; ++t)
        {
            const float d = (float) tankLength + tankModDepth * wobble[t];
            const int whole = (int) d;
            const float frac = d - (float) whole;
            const int a = (first + (int) t - whole) & tankMask, b = (a - 1) & tankMask;
            float fb = tank[a] + (tank[b] - tank[a]) * frac;
            lp += (fb - lp) * tankDamp;
            const float hp = lp - x1 + 0.995f * y1;
            x1 = lp, y1 = hp;
            fb = dsp::softClip (hp + satBias) - satOffset;
            in[t] = in[t] + tankGain * fb;
        }
        tankLp = lp, dcX = x1, dcY = y1;
        disperse (in + from, (int) (n - from), first + (int) from);
    }

    // springTick's dispersion over n samples after them, from what went into it (in), its outputs into the tank from
    // place first on. Each stage looks three samples back, so where the FPSCR rounds as NEON does, three samples go
    // through all ten stages at once (disperseFour); else one at a time (disperseOne). Either way each sum is
    // springTick's to the bit, and dispersionPast holds the stages' last three, as the ring would.
    void disperse (const float* in, int n, int first)
    {
        float out[tickFrames + 3];
        if (dsp::neon::roundsAsScalar())
            disperseFour (in, n, out);
        else
            disperseOne (in, n, out);
        // A whole tick usually lands in one span. A control split, a clear
        // during the tick or a wrap still takes the exact masked path.
        if (n == tickFrames && first + tickFrames <= tankMask + 1)
            std::memcpy (tank + first, out, tickFrames * sizeof (float));
        else
            for (int t = 0; t < n; ++t)
                tank[(first + t) & tankMask] = out[t];
    }
    // Three samples a NEON vector (a fourth lane goes along unused; in and out have three floats past n for it): the
    // eleven stages' last three (inputs, then each stage's outputs) stay in q0 to q6 and q8 to q11, the samples go
    // through in q12, the coefficient in q7. A stage: past input + c x, less c times its past output, then that past
    // input becomes x and x the output (vswp); the last stage's output is its own past too. In asm, as the registers
    // must hold across the loop.
    void disperseFour (const float* in, int n, float* out)
    {
        float* h = &dispersionPast[0][2];
        int groups = n / 3;
        const int rem = n - 3 * groups;
        float* p;
        const float* src = in;
        float* dst = out;
        const float c = dispersionCoef;
        uint32_t cbits;
        std::memcpy (&cbits, &c, sizeof (cbits));
        asm (
            "vdup.32 q7, %[c]\n\t"
            "mov %[p], %[h]\n\t"
            "vld1.32 {d0-d1}, [%[p]], %[stride]\n\t"
            "vld1.32 {d2-d3}, [%[p]], %[stride]\n\t"
            "vld1.32 {d4-d5}, [%[p]], %[stride]\n\t"
            "vld1.32 {d6-d7}, [%[p]], %[stride]\n\t"
            "vld1.32 {d8-d9}, [%[p]], %[stride]\n\t"
            "vld1.32 {d10-d11}, [%[p]], %[stride]\n\t"
            "vld1.32 {d12-d13}, [%[p]], %[stride]\n\t"
            "vld1.32 {d16-d17}, [%[p]], %[stride]\n\t"
            "vld1.32 {d18-d19}, [%[p]], %[stride]\n\t"
            "vld1.32 {d20-d21}, [%[p]], %[stride]\n\t"
            "vld1.32 {d22-d23}, [%[p]], %[stride]\n\t"
            "cmp %[groups], #0\n\t"
            "beq 2f\n\t"
            "1:\n\t"
            "vld1.32 {d24-d25}, [%[src]], %[twelve]\n\t"
            "vmla.f32 q0, q12, q7\n\t"
            "vmls.f32 q0, q1, q7\n\t"
            "vswp q0, q12\n\t"
            "vmla.f32 q1, q12, q7\n\t"
            "vmls.f32 q1, q2, q7\n\t"
            "vswp q1, q12\n\t"
            "vmla.f32 q2, q12, q7\n\t"
            "vmls.f32 q2, q3, q7\n\t"
            "vswp q2, q12\n\t"
            "vmla.f32 q3, q12, q7\n\t"
            "vmls.f32 q3, q4, q7\n\t"
            "vswp q3, q12\n\t"
            "vmla.f32 q4, q12, q7\n\t"
            "vmls.f32 q4, q5, q7\n\t"
            "vswp q4, q12\n\t"
            "vmla.f32 q5, q12, q7\n\t"
            "vmls.f32 q5, q6, q7\n\t"
            "vswp q5, q12\n\t"
            "vmla.f32 q6, q12, q7\n\t"
            "vmls.f32 q6, q8, q7\n\t"
            "vswp q6, q12\n\t"
            "vmla.f32 q8, q12, q7\n\t"
            "vmls.f32 q8, q9, q7\n\t"
            "vswp q8, q12\n\t"
            "vmla.f32 q9, q12, q7\n\t"
            "vmls.f32 q9, q10, q7\n\t"
            "vswp q9, q12\n\t"
            "vmla.f32 q10, q12, q7\n\t"
            "vmls.f32 q10, q11, q7\n\t"
            "vswp q10, q12\n\t"
            "vorr q11, q12, q12\n\t"
            "vst1.32 {d24-d25}, [%[dst]], %[twelve]\n\t"
            "subs %[groups], %[groups], #1\n\t"
            "bne 1b\n\t"
            "2:\n\t"
            "cmp %[rem], #0\n\t"
            "bne 3f\n\t"
            "mov %[p], %[h]\n\t"
            "vst1.32 {d0-d1}, [%[p]], %[stride]\n\t"
            "vst1.32 {d2-d3}, [%[p]], %[stride]\n\t"
            "vst1.32 {d4-d5}, [%[p]], %[stride]\n\t"
            "vst1.32 {d6-d7}, [%[p]], %[stride]\n\t"
            "vst1.32 {d8-d9}, [%[p]], %[stride]\n\t"
            "vst1.32 {d10-d11}, [%[p]], %[stride]\n\t"
            "vst1.32 {d12-d13}, [%[p]], %[stride]\n\t"
            "vst1.32 {d16-d17}, [%[p]], %[stride]\n\t"
            "vst1.32 {d18-d19}, [%[p]], %[stride]\n\t"
            "vst1.32 {d20-d21}, [%[p]], %[stride]\n\t"
            "vst1.32 {d22-d23}, [%[p]], %[stride]\n\t"
            "b 4f\n\t"
            "3:\n\t"
            "sub %[p], %[h], %[rem], lsl #2\n\t"
            "vst1.32 {d0-d1}, [%[p]], %[stride]\n\t"
            "vst1.32 {d2-d3}, [%[p]], %[stride]\n\t"
            "vst1.32 {d4-d5}, [%[p]], %[stride]\n\t"
            "vst1.32 {d6-d7}, [%[p]], %[stride]\n\t"
            "vst1.32 {d8-d9}, [%[p]], %[stride]\n\t"
            "vst1.32 {d10-d11}, [%[p]], %[stride]\n\t"
            "vst1.32 {d12-d13}, [%[p]], %[stride]\n\t"
            "vst1.32 {d16-d17}, [%[p]], %[stride]\n\t"
            "vst1.32 {d18-d19}, [%[p]], %[stride]\n\t"
            "vst1.32 {d20-d21}, [%[p]], %[stride]\n\t"
            "vst1.32 {d22-d23}, [%[p]], %[stride]\n\t"
            "vld1.32 {d24-d25}, [%[src]], %[twelve]\n\t"
            "vmla.f32 q0, q12, q7\n\t"
            "vmls.f32 q0, q1, q7\n\t"
            "vswp q0, q12\n\t"
            "vmla.f32 q1, q12, q7\n\t"
            "vmls.f32 q1, q2, q7\n\t"
            "vswp q1, q12\n\t"
            "vmla.f32 q2, q12, q7\n\t"
            "vmls.f32 q2, q3, q7\n\t"
            "vswp q2, q12\n\t"
            "vmla.f32 q3, q12, q7\n\t"
            "vmls.f32 q3, q4, q7\n\t"
            "vswp q3, q12\n\t"
            "vmla.f32 q4, q12, q7\n\t"
            "vmls.f32 q4, q5, q7\n\t"
            "vswp q4, q12\n\t"
            "vmla.f32 q5, q12, q7\n\t"
            "vmls.f32 q5, q6, q7\n\t"
            "vswp q5, q12\n\t"
            "vmla.f32 q6, q12, q7\n\t"
            "vmls.f32 q6, q8, q7\n\t"
            "vswp q6, q12\n\t"
            "vmla.f32 q8, q12, q7\n\t"
            "vmls.f32 q8, q9, q7\n\t"
            "vswp q8, q12\n\t"
            "vmla.f32 q9, q12, q7\n\t"
            "vmls.f32 q9, q10, q7\n\t"
            "vswp q9, q12\n\t"
            "vmla.f32 q10, q12, q7\n\t"
            "vmls.f32 q10, q11, q7\n\t"
            "vswp q10, q12\n\t"
            "vorr q11, q12, q12\n\t"
            "vst1.32 {d24-d25}, [%[dst]], %[twelve]\n\t"
            "rsb %[p], %[rem], #3\n\t"
            "add %[p], %[h], %[p], lsl #2\n\t"
            "vst1.32 {d0-d1}, [%[p]], %[stride]\n\t"
            "vst1.32 {d2-d3}, [%[p]], %[stride]\n\t"
            "vst1.32 {d4-d5}, [%[p]], %[stride]\n\t"
            "vst1.32 {d6-d7}, [%[p]], %[stride]\n\t"
            "vst1.32 {d8-d9}, [%[p]], %[stride]\n\t"
            "vst1.32 {d10-d11}, [%[p]], %[stride]\n\t"
            "vst1.32 {d12-d13}, [%[p]], %[stride]\n\t"
            "vst1.32 {d16-d17}, [%[p]], %[stride]\n\t"
            "vst1.32 {d18-d19}, [%[p]], %[stride]\n\t"
            "vst1.32 {d20-d21}, [%[p]], %[stride]\n\t"
            "vst1.32 {d22-d23}, [%[p]], %[stride]\n\t"
            "4:\n\t"
            : [p] "=&r"(p), [src] "+r"(src), [dst] "+r"(dst), [groups] "+r"(groups), "+m"(dispersionPast),
              "+m"(*(float (*)[tickFrames + 3]) out)
            : [h] "r"(h), [rem] "r"(rem), [c] "r"(cbits), [stride] "r"(32), [twelve] "r"(12),
              "m"(*(const float (*)[tickFrames + 3]) in)
            : "cc", "d0", "d1", "d2", "d3", "d4", "d5", "d6", "d7", "d8", "d9", "d10", "d11", "d12", "d13", "d14", "d15",
              "d16", "d17", "d18", "d19", "d20", "d21", "d22", "d23", "d24", "d25");
    }
    // One sample at a time, a stage at a time, for any other FPSCR: x[3 + t] a stage's input, x[0] to x[2] its last three; y its output.
    void disperseOne (const float* in, int n, float* out)
    {
        float a[3 + tickFrames], b[3 + tickFrames];
        float *x = a, *y = b;
        for (int i = 0; i < 3; ++i)
            x[i] = dispersionPast[0][2 + i];
        for (int t = 0; t < n; ++t)
            x[3 + t] = in[t];
        for (int k = 0; k < dispersionStages; ++k)
        {
            for (int i = 0; i < 3; ++i)
                y[i] = dispersionPast[k + 1][2 + i];
            for (int t = 0; t < n; ++t)
                y[3 + t] = dispersionCoef * x[3 + t] + x[t] - dispersionCoef * y[t];
            for (int i = 0; i < 3; ++i)
                dispersionPast[k][2 + i] = x[n + i];
            float* const z = x;
            x = y, y = z;
        }
        for (int i = 0; i < 3; ++i)
            dispersionPast[dispersionStages][2 + i] = x[n + i];
        for (int t = 0; t < n; ++t)
            out[t] = x[3 + t];
    }
#endif
};
} // namespace echelon
