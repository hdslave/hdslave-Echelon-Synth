// Echelon's sound, with no CLAP in it: eight oscillator slots in one of the models, the percussion voice, the mixer
// and its drive, F1 (12 dB low or high pass) into F2 (12 dB low pass), the shared VCA, and the dispersive spring tank,
// whose return feeds the mixer again. One envelope (AD, AR or Drone) and one LFO modulate it through fixed routes.
//
// Timing: every decision is made at a sample. The control values (pitches, cutoffs, fold, LFO, level ramps) are worked
// out at control ticks, every 16 frames counted from activation, and the pitches and cutoffs again at any event's
// frame. Nothing changes at the edge of a block, so the output does not depend on how the host cuts its blocks.
//
// Phase 1 of ../Plans/echelon-synth-plan.md: the Organ, Reed, Metal and Noise models (the other four play Organ),
// Mono and Chord, the Drone latch (D1) and the key-plate latches (D2). 0.2.0 begins Phase 2 with the four lineage
// changes (../Plans/echelon-lineage-check.md): Spread as an interval on all but Organ and Strings (L1), filters that
// self-oscillate and a Return that can run away, held by a limiter (L2), Drone holding the VCA while the envelope
// runs on (L3), and a deeper, slower percussion fall (L4). The sequencer and the other models are still to come.
#pragma once

#include "dsp.h"
#include "params.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace echelon
{
constexpr int slotCount = 8;
constexpr int tickFrames = 16;
constexpr int monoStackSize = 16;
constexpr float chokeSeconds = 0.0015f; // a choke or a sound-off fades the sound out over this long
constexpr float slotAttackSeconds = 0.002f, stealSeconds = 0.003f;

// The four models Phase 1 builds; the other four play Organ until Phase 2.
enum class Built : uint8_t { organ, reed, metal, noise };
inline Built builtModel (int model)
{
    switch ((Model) model)
    {
        case Model::reed: return Built::reed;
        case Model::metal: return Built::metal;
        case Model::noise: return Built::noise;
        default: return Built::organ;
    }
}
// Spread on Organ and Strings: the slots' pitch ratios at full Spread are harmonics 1-8. The six other models take
// one interval between neighbours instead (L1, spreadIsInterval in params.h).
inline constexpr float harmonicRatio[slotCount] = { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f };
// Spread's first part on Organ and Strings, up to spreadBeatEnd of the knob, opens unison into a beating zone of
// +-30 cents; the rest moves on into the harmonics.
constexpr float spreadBeatEnd = 0.15f, spreadBeatCents = 30.0f;
// Each model's level into the mixer at Osc Level 100 %. All 1 in Phase 1: the models' levels follow Character
// differently (README, "Levels"), so no single trim levels them; how they should is for the owner to choose by ear.
inline constexpr float modelTrim[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
constexpr float chordLevel = 0.62f; // a Chord slot's level, before 1 / sqrt (slots sounding)
constexpr float reedPairRatio = 1.0040508f; // the Reed pair: 7 cents either side of the slot's pitch
constexpr float metalModRatio = 1.41421356f;
constexpr int noisePeriod = 127; // the Noise model's 7-bit shift register repeats every 127 steps: its pitch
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
constexpr float loopSeed = 1.0e-5f; // the push a loop set to run away gets when nothing circulates
// Resonance past resonanceSatStart (L2): the filter saturates more and more, and its damping falls on below zero, so
// from about 87 % of the knob it holds a tone at its cutoff, at about the same amplitude whatever the cutoff: about
// 3 dB over a held note at Init's levels, as the demo's tone sits over its patches (the amplitude goes as
// 1 / sqrt (resonanceSatTop); the pitch and the waveform do not move with it).
constexpr float resonanceSatStart = 0.8f, resonanceDampingDrop = 0.32f, resonanceSatTop = 7.0f;
constexpr float resonanceBoundFloor = 0.02f; // the return's bound counts any lower damping as Phase 1's top (a Q of 50)
constexpr float limiterKnee = 0.8f;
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
        tapLeft = (int) (0.0213f * rate);
        tapRight = (int) (0.0297f * rate);
        tankModDepth = 0.00025f * rate;
        frameNow = 0;
        lfoAnchorCycles = 0.0, lfoAnchorFrame = 0, songBeats = 0.0, songFrame = 0, hostPlaying = false, walkCycle = -1;
        dirty = true;
        reset();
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
            case ParamId::playMode: modeChanged (true, wasDrone); break;
            case ParamId::envMode: modeChanged (false, wasDrone); break;
            case ParamId::model: modelChanged(); break;
            case ParamId::lfoRate:
            case ParamId::lfoSync: reanchorLfo (old, id); break;
            default: break;
        }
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
        combDelayNow = combDelayTarget();
        for (int i = 0; i < smoothCount; ++i)
        {
            const float t = smoothTarget (i);
            smooth[i] = { t, t, 0.0f };
        }
        controlDue = true;
    }

    // A state or preset was loaded: the runtime latches (Drone, the key plates) start released (D1, D2).
    void recalled()
    {
        clearKeys();
        if (drone == DroneState::latched)
            releaseDroneLatch();
        drone = droneMode() ? DroneState::armed : DroneState::off;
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
        drone = droneMode() ? DroneState::armed : DroneState::off;
        for (int s = 0; s < slotCount; ++s)
            slot[s] = Slot {}, restartSlot (s);
        modPhase = 0.0f;
        std::memset (comb, 0, sizeof (comb));
        thumpPhase = 0.0f;
        percHp = percNoisePrev = 0.0f;
        percNoise = dsp::Noise {};
        clearTank();
        f1.clear();
        f2.clear();
        wetFade = 1.0f;
        wetFading = pingDue = loopSeedDue = loopSeeded = false;
        playModeReport = false;
        quietTicks = quietTicksToRest, tickBusy = false, tickPeak = 0.0f; // nothing sounds: at rest
        controlDue = true;
    }

    // --- Notes ------------------------------------------------------------------------------------------------
    void noteOn (int key, float velocity, int channel = 0, int32_t noteId = -1)
    {
        if (key < 0 || key > 127)
            return;
        const float v = velocity > 1.0f ? 1.0f : velocity < 0.0f ? 0.0f : velocity;
        if (playMode() == 0)
            monoOn (key, v);
        else
            chordOn (Owner::midi, key, channel, noteId, -1, (float) key, v);
        controlDue = true;
    }

    void noteOff (int key, int channel = -1, int32_t noteId = -1)
    {
        if (playMode() == 0)
            monoOff (key);
        else
            for (auto& s : slot)
                if (matches (s, key, channel, noteId) && s.held)
                {
                    chordRelease (s);
                    break;
                }
        updateGate();
        controlDue = true;
    }

    // A choke stops what the key played (key < 0: everything, the spring tank and the latches too).
    void choke (int key, int channel = -1, int32_t noteId = -1)
    {
        if (key < 0)
        {
            soundOff();
            return;
        }
        if (playMode() == 0)
        {
            const bool sounding = monoCount > 0 && monoKeys[monoCount - 1] == key;
            removeMono (key);
            if (drone == DroneState::latched && droneKey == key)
            {
                drone = DroneState::armed; // the matching latched note: the latch goes, the spring rings on
                chokeVoice();
            }
            else if (sounding && drone != DroneState::latched)
            {
                if (monoCount > 0)
                    pitchTarget = lastNote = (float) monoKeys[monoCount - 1];
                else
                    chokeVoice();
            }
        }
        else
            for (auto& s : slot)
                if (matches (s, key, channel, noteId))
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

    // A note-off for every key (CLAP's key -1): as All Notes Off.
    void releaseAllNotes() { allNotesOff(); }

    // The host's transport at the start of each block (the LFO's Host Sync follows its place).
    void transport (bool playing, double beats, double bpm)
    {
        if (! std::isfinite (bpm) || bpm < 1.0)
            bpm = songBpm;
        const double cyclesBefore = lfoCycles (frameNow);
        if (playing)
        {
            const double predicted = songBeats + (double) (frameNow - songFrame) * songBpm / (60.0 * rate);
            if (! hostPlaying || std::fabs (beats - predicted) > 1.0 / 16.0)
                songBeats = beats, songFrame = frameNow, songBpm = bpm; // a start or a jump
            else if (bpm != songBpm)
                songBeats = predicted, songFrame = frameNow, songBpm = bpm;
        }
        else if (bpm != songBpm)
            songBeats += (double) (frameNow - songFrame) * songBpm / (60.0 * rate), songFrame = frameNow, songBpm = bpm;
        if (playing != hostPlaying)
        {
            hostPlaying = playing;
            if (! playing) // stopped: the synced LFO runs on freely from where it was
                lfoAnchorCycles = cyclesBefore, lfoAnchorFrame = frameNow, lfoFreeBpm = bpm;
        }
        if (! playing && knob[ParamId::lfoSync] >= 0.5f && bpm != lfoFreeBpm)
            lfoAnchorCycles = cyclesBefore, lfoAnchorFrame = frameNow, lfoFreeBpm = bpm;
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
            playModeReport = true;
        }
        chordOn (Owner::plate, -1, -1, -1, plate, platePitch (plate), knob[ParamId::stepVelocity (plate)]);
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
        const int key = haveNote ? (int) lastNote : initRootNote;
        latchDrone (key, (float) key, 1.0f);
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
        if ((g == Gate::voice || g == Gate::both) && drone == DroneState::armed)
            latchDrone (-1, note, velocity); // in Drone a step's note latches as a played one does (no key to choke)
        else if (g == Gate::voice || g == Gate::both)
        {
            pitchTarget = lastNote = note, haveNote = true;
            if (drone == DroneState::latched)
                droneKey = -1; // the latch moves to the step's pitch, as for a new note
            triggerEnv (velocity);
        }
        if (g == Gate::perc || g == Gate::both)
            triggerPerc (velocity, note);
        controlDue = true;
    }
    bool takePlayModeReport()
    {
        const bool r = playModeReport;
        playModeReport = false;
        return r;
    }

    // --- What a page and the tests read -------------------------------------------------------------------------
    int playMode() const { return knob[ParamId::playMode] >= 0.5f ? 1 : 0; }
    EnvMode envMode() const { return (EnvMode) (int) knob[ParamId::envMode]; }
    bool droneLatched() const { return drone == DroneState::latched; }
    bool droneArmed() const { return drone == DroneState::armed; }
    float dronePitch() const { return pitchTarget; }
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
        while (frames > 0)
        {
            const uint32_t intoTick = (uint32_t) (frameNow % tickFrames);
            if (intoTick == 0)
                advanceControl();
            if (controlDue)
                applyControl();
            const uint32_t n = std::min<uint32_t> (frames, tickFrames - intoTick);
            renderSegment (left, right, n, intoTick);
            left += n;
            if (right != nullptr)
                right += n;
            frames -= n;
            frameNow += n;
        }
    }

private:
    enum class Stage : uint8_t { idle, attack, decay, hold, release, choke };
    enum class Owner : uint8_t { none, midi, plate };
    // A Chord slot's gain: rising on a new note, held, fading on release, fading out for a steal (then waiting, silent,
    // for the next control tick to start the new note), or cut on a choke.
    enum class Ramp : uint8_t { up, hold, fade, steal, waiting, choke, done };
    enum class DroneState : uint8_t { off, armed, latched };
    struct Slot
    {
        Owner owner = Owner::none;
        bool held = false;
        int key = -1, channel = -1, plate = -1;
        int32_t noteId = -1;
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
    enum { smoothOsc, smoothPerc, smoothDry, smoothWet, smoothOut, smoothReturn, smoothCount };

    static constexpr int tankSize = 1 << 14; // 85 ms at 192 kHz; the loop is 37 ms
    static constexpr int combSize = 1 << 12; // the Noise model's short delay: up to 12 ms at 192 kHz
    static constexpr int dispersionStages = 10;
    static constexpr float dispersionCoef = -0.62f;

    // Knobs by id, and what follows from them.
    float knob[ParamId::count] {};
    float ratioOctaves[slotCount] {};
    float chordNorm[slotCount + 1] {};
    float rate = 48000.0f;
    bool dirty = true, controlDue = true;
    int64_t frameNow = 0;

    // Notes and gates.
    int monoKeys[monoStackSize] {};
    int monoCount = 0;
    float pitchTarget = (float) initRootNote, pitchNow = (float) initRootNote, lastNote = (float) initRootNote;
    bool haveNote = false;
    DroneState drone = DroneState::off;
    int droneKey = -1;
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

    // The oscillators.
    Built built = Built::organ;
    float phase[slotCount] {}, phaseB[slotCount] {}, inc[slotCount] {}, incB[slotCount] {};
    float foldPrevU[slotCount] {}, foldPrevF[slotCount] {}, foldPrevX[slotCount] {};
    float foldGain = 1.0f, fmIndex = 0.0f, modPhase = 0.0f, modInc = 0.0f;
    uint32_t lfsr[slotCount] {};
    float noiseSteps[slotCount] {}, noiseStepInc[slotCount] {};
    float comb[combSize] {};
    int combWrite = 0;
    float combDelayNow = 0.0f, combMix = 0.0f;
    float oscNorm = 1.0f / slotCount, chordNormNow = chordLevel;
    float slotAttackStep = 0.0f, stealStep = 0.0f;
    bool oscRestTick = false;

    // Mixer, filters, VCA.
    dsp::Svf f1, f2;
    bool f1HighPass = false;
    float driveGain = 1.0f, drivePost = mixHeadroom;
    float returnSample = 0.0f, returnGainTarget = 0.0f;
    bool returnRuns = false, loopSeedDue = false, loopSeeded = false, returnLimits = false;
    float returnKneeNow = returnKnee, returnSpanNow = returnCeiling - returnKnee, returnSpanInv = 1.0f / (returnCeiling - returnKnee);
    Smoothed smooth[smoothCount];
    float keyTrackNow = (float) initRootNote;

    // Per-tick glide coefficients (exact exp, worked out when a knob moves).
    float lfoSlewCoef = 1.0f, glideCoef = 1.0f, keyTrackCoef = 1.0f, chordNormCoef = 1.0f, combCoef = 1.0f, smoothCoef = 1.0f;

    // The spring tank.
    float tank[tankSize] {};
    int tankWrite = 0, tankLength = 1780, tapLeft = 1022, tapRight = 1425;
    float tankModDepth = 12.0f, tankModPhase = 0.0f, tankModInc = 0.0f;
    float apX[dispersionStages][4] {}, apY[dispersionStages][4] {};
    int apAt = 0;
    float tankDamp = 0.0f, tankLp = 0.0f, dcX = 0.0f, dcY = 0.0f, tankGain = 0.0f, satOffset = 0.0f;
    static constexpr float satBias = 0.2f;
    float springWidthNow = 0.6f;
    bool pingDue = false;
    float wetFade = 1.0f;
    bool wetFading = false;
    uint32_t quietTicks = 0;
    bool tickBusy = false;
    float tickPeak = 0.0f;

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

    // --- Knob helpers ---------------------------------------------------------------------------------------------
    bool droneMode() const { return envMode() == EnvMode::drone && playMode() == 0; }
    float platePitch (int plate) const { return (float) initRootNote + knob[ParamId::stepPitch (plate)]; }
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
        // Attack: an exponential approach to 1.3 of the peak, reaching the peak in the Attack time.
        const double attack = std::max (1.0e-5, (double) timeOf (attackRange, knob[ParamId::attack]));
        attackCoef = (float) (1.0 - std::exp (-std::log (1.3 / 0.3) / (attack * rate)));
        releaseCoef = perSample (timeOf (releaseRange, knob[ParamId::decayRelease]));
        holdCoef = (float) (1.0 - std::exp (-1.0 / (0.005 * rate)));
        chokeStep = 1.0f / std::max (1.0f, chokeSeconds * rate);
        slotAttackStep = 1.0f / std::max (1.0f, slotAttackSeconds * rate);
        stealStep = 1.0f / std::max (1.0f, stealSeconds * rate);
        percCoef = perSample (timeOf (percDecayRange, knob[ParamId::percDecay]));
        percRampStep = 1.0f / std::max (1.0f, 0.0003f * rate);
        thumpBendCoef = (float) std::exp (-1.0 / ((double) percFallSeconds * rate));
        clickCoef = (float) std::exp (-1.0 / (0.0015 * rate));
        const double slew = (double) knob[ParamId::lfoSlew] * knob[ParamId::lfoSlew];
        lfoSlewCoef = perTick (slew);
        const double glide = glideSeconds (knob[ParamId::glide]);
        glideCoef = perTick (glide / 3.0);
        keyTrackCoef = perTick (0.02);
        chordNormCoef = perTick (0.01);
        combCoef = perTick (0.03);
        smoothCoef = perTick (0.01);
        // Mixer drive: 0 to 24 dB into the clip, with half of it taken back after.
        driveGain = (float) std::exp ((double) knob[ParamId::mixerDrive] * std::log (16.0));
        drivePost = mixHeadroom / (float) std::sqrt ((double) driveGain);
        f1HighPass = knob[ParamId::f1Mode] >= 0.5f;
        resonanceOf (knob[ParamId::f1Resonance], f1);
        resonanceOf (knob[ParamId::f2Resonance], f2);
        // The spring: the loop falls 60 dB in Spring Decay; damping by Spring Tone.
        const double t60 = timeOf (springDecayRange, knob[ParamId::springDecay]);
        tankGain = (float) std::pow (10.0, -3.0 * (double) tankLength / (t60 * rate));
        tankDamp = (float) (1.0 - std::exp (-2.0 * M_PI * springToneHz (knob[ParamId::springTone]) / rate));
        satOffset = dsp::softClip (satBias);
        tankModInc = 0.53f / rate;
        // The return: a share of the most the loop can take. Every part of the loop is bounded: the drive's
        // small-signal gain sqrt (driveGain) (the clip's slope is at most 1), both filters' resonant peaks, the VCA
        // (at most 1), the tank's input and its peak 1 / (1 - 1.0025 g) (the DC blocker's peak is 1.0025; the damping,
        // the allpasses and the saturation add none). Up to returnOverStart their product stays under springLoopMargin
        // and the loop always dies away, whatever the knobs. Past it the gain moves (with the square of the way there)
        // to springLoopMargin + returnOverTop over the same loop with both filters at a gain of 1 and the tank at its
        // mean gain over frequency, 1 / sqrt (1 - (1.0025 g)^2). The limiter comes in with it.
        const double tankPeak = 1.0 / (1.0 - 1.0025 * (double) tankGain);
        const double drive = std::sqrt ((double) driveGain);
        const double peak1 = svfPeak (std::max (f1.k, resonanceBoundFloor)), peak2 = svfPeak (std::max (f2.k, resonanceBoundFloor));
        const double loop = drive * peak1 * peak2 * springIn * tankPeak; // in Phase 1's order: the same gain to the bit up to returnOverStart
        const double tankMean = 1.0 / std::sqrt (1.0 - 1.0025 * 1.0025 * (double) tankGain * (double) tankGain);
        const double flat = drive * springIn * tankMean;
        const float r = knob[ParamId::springReturn];
        double gain = (double) r * springLoopMargin / loop;
        returnLimits = r > returnOverStart;
        if (returnLimits)
        {
            const double s = ((double) r - returnOverStart) / (1.0 - returnOverStart);
            gain += ((springLoopMargin + returnOverTop) / flat - gain) * s * s;
            // The limit is set for the far side of the drive and the filters: divided by the most they can amplify,
            // so a loop running away at a resonant peak holds at the VCA no louder than one in their passband.
            const double scale = 1.0 / (drive * peak1 * peak2);
            returnKneeNow = (float) (returnKnee * scale);
            returnSpanNow = (float) ((returnCeiling - returnKnee) * scale);
            returnSpanInv = 1.0f / returnSpanNow;
        }
        returnGainTarget = (float) gain;
        returnRuns = gain * loop > 1.0; // the loop can pass unity at its worst frequency
        loopSeeded = false;
    }
    // Resonance: damping 2 (none) to 0.02 (a Q of 50), exponential over the knob, as in Phase 1 up to
    // resonanceSatStart. Past it the saturation rises and the damping drops on, both with the square of the way there.
    static void resonanceOf (float r, dsp::Svf& f)
    {
        const double s = r > resonanceSatStart ? ((double) r - resonanceSatStart) / (1.0 - resonanceSatStart) : 0.0;
        f.k = (float) (2.0 * std::exp (-std::log (100.0) * r) - resonanceDampingDrop * s * s);
        f.sat = (float) (resonanceSatTop * s * s);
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
            default: return returnGainTarget;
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
        if (isDrone)
            armDrone();
    }

    void modelChanged()
    {
        const Built next = builtModel ((int) knob[ParamId::model]);
        if (next == built)
            return;
        built = next;
        // Nothing of the last model carries over: the short delay's history and the folder's memory start clean.
        std::memset (comb, 0, sizeof (comb));
        for (int s = 0; s < slotCount; ++s)
            foldPrevU[s] = foldPrevF[s] = foldPrevX[s] = 0.0f;
    }

    // --- The envelope ----------------------------------------------------------------------------------------------
    static float velocityGain (float v) { return 0.2f + 0.8f * v; }

    void triggerEnv (float velocity)
    {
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
        if (playMode() == 0)
            held = monoCount > 0 || drone == DroneState::latched;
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
    void removeMono (int key)
    {
        int w = 0;
        for (int i = 0; i < monoCount; ++i)
            if (monoKeys[i] != key)
                monoKeys[w++] = monoKeys[i];
        monoCount = w;
    }

    void monoOn (int key, float velocity)
    {
        // A key pressed again while held (a retrigger moves its note-off: on, on, off) moves to the top and starts a new
        // envelope; it is never held twice.
        removeMono (key);
        if (monoCount == monoStackSize)
            removeMono (monoKeys[0]);
        monoKeys[monoCount++] = key;
        lastNote = (float) key, haveNote = true;
        if (drone == DroneState::latched)
        {
            // A new note moves the drone to its pitch; the latch holds the level (D1), and the envelope starts again to
            // move F1 and the Character and Spread routes (L3).
            droneKey = key;
            pitchTarget = (float) key;
            triggerEnv (velocity);
            triggerPerc (velocity, (float) key);
            return;
        }
        if (drone == DroneState::armed)
        {
            latchDrone (key, (float) key, velocity);
            return;
        }
        pitchTarget = (float) key;
        triggerEnv (velocity);
        triggerPerc (velocity, (float) key);
        gate = true;
    }

    void monoOff (int key)
    {
        const bool top = monoCount > 0 && monoKeys[monoCount - 1] == key;
        removeMono (key);
        if (top && monoCount > 0 && drone != DroneState::latched)
            pitchTarget = lastNote = (float) monoKeys[monoCount - 1]; // back to the key still held, no new attack
    }

    void armDrone()
    {
        drone = DroneState::armed;
        // Choosing Drone with a key held latches at once, at that key's pitch (D1).
        if (monoCount > 0)
            latchDrone (monoKeys[monoCount - 1], (float) monoKeys[monoCount - 1], envPeak > 0.2f ? (envPeak - 0.2f) / 0.8f : 1.0f);
    }

    // The latch: the hold opens the VCA to this note's level along the attack (from where it is, never lower than an
    // attack in progress), and the envelope starts as for any note.
    void latchDrone (int key, float pitch, float velocity)
    {
        drone = DroneState::latched;
        droneKey = key;
        pitchTarget = lastNote = pitch, haveNote = true;
        const float peak = velocityGain (velocity);
        holdPeak = holdStage == Stage::attack ? std::max (holdPeak, peak) : peak;
        holdStage = Stage::attack;
        triggerEnv (velocity);
        triggerPerc (velocity, (float) key);
        gate = true;
        controlDue = true;
    }

    // The latch lets go: the hold releases at Decay/Release (a key still held does not keep it up; the next note
    // latches again). The spring rings.
    void releaseDroneLatch()
    {
        drone = DroneState::off;
        droneKey = -1;
        if (holdStage == Stage::attack || holdStage == Stage::hold)
            holdStage = Stage::release;
    }

    // --- Chord -------------------------------------------------------------------------------------------------------
    static bool matches (const Slot& s, int key, int channel, int32_t noteId)
    {
        return s.owner == Owner::midi && s.key == key && (noteId < 0 || s.noteId < 0 || s.noteId == noteId)
               && (channel < 0 || s.channel < 0 || s.channel == channel);
    }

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
        phase[s] = (float) s * 0.03f; // close starting phases: a unison stack starts near full level
        phaseB[s] = phase[s] + 0.1f;
        foldPrevU[s] = foldPrevF[s] = foldPrevX[s] = 0.0f;
        lfsr[s] = 1u + (uint32_t) s * 15u;
        noiseSteps[s] = 0.0f;
    }

    void chordOn (Owner owner, int key, int channel, int32_t noteId, int plate, float note, float velocity)
    {
        Slot* use = nullptr;
        // The same key again (on, on, off): its own slot, a new envelope, not a second voice.
        if (owner == Owner::midi)
            for (auto& s : slot)
                if (matches (s, key, channel, -1) && s.ramp != Ramp::choke)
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
        const bool sameNote = s.owner == owner && s.key == key && s.plate == plate && s.owner != Owner::none;
        s.owner = owner, s.key = key, s.channel = channel, s.plate = plate, s.noteId = noteId, s.note = note;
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
            restartSlot (index);
        }
        lastNote = note, haveNote = true;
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

    bool voiceIdle() const
    {
        return envStage == Stage::idle && holdStage == Stage::idle && percStage == Stage::idle && slotsSounding() == 0 && ! pingDue
               && ! wetFading;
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
    double lfoCycles (int64_t frame) const
    {
        if (knob[ParamId::lfoSync] >= 0.5f && hostPlaying)
        {
            const double beats = songBeats + (double) (frame - songFrame) * songBpm / (60.0 * rate);
            return beats / lfoSyncBeats[lfoSyncIndex (knob[ParamId::lfoRate])];
        }
        return lfoAnchorCycles + (double) (frame - lfoAnchorFrame) * lfoHzNow() / rate;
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
    float lfoRaw (int64_t frame)
    {
        const double cycles = lfoCycles (frame);
        const double whole = std::floor (cycles);
        const float t = (float) (cycles - whole);
        const int64_t ci = (int64_t) whole;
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
        for (int i = 0; i < slotCount; ++i)
        {
            Slot& s = slot[i];
            if (s.ramp == Ramp::waiting)
            {
                if (s.held)
                    s.soundNote = s.note, s.ramp = Ramp::up, restartSlot (i);
                else
                    s = Slot {};
            }
            else if (s.owner != Owner::none && (s.ramp == Ramp::done || (! s.held && envStage == Stage::idle)))
                s = Slot {};
        }
        oscRestTick = voiceIdle();
        // LFO with its slew.
        const float raw = lfoRaw (frameNow);
        lfoSlewed += (raw - lfoSlewed) * lfoSlewCoef;
        // Glide, key track, the chord's level and the short delay's time.
        pitchNow = glideTo (pitchNow, pitchTarget, glideCoef, 1.0e-4f);
        keyTrackNow = glideTo (keyTrackNow, lastNote, keyTrackCoef, 1.0e-4f);
        chordNormNow = glideTo (chordNormNow, chordNorm[slotsSounding()], chordNormCoef, 1.0e-6f);
        combDelayNow = glideTo (combDelayNow, combDelayTarget(), combCoef, 1.0e-3f);
        // Level ramps for this tick. From rest (silent for quietTicksToRest ticks, the tank cleared) they take their
        // targets at once: nothing sounds to step, so settings sent with a note from silence are in place for it.
        const bool fromRest = quietTicks >= quietTicksToRest;
        for (int i = 0; i < smoothCount; ++i)
        {
            Smoothed& s = smooth[i];
            if (fromRest)
            {
                const float t = smoothTarget (i);
                s = { t, t, 0.0f };
                continue;
            }
            s.start = s.next;
            s.next = glideTo (s.start, smoothTarget (i), smoothCoef, 1.0e-6f);
            s.step = (s.next - s.start) * (1.0f / (float) tickFrames);
        }
        // Resting, nothing can sound before an event wakes it, and every event that can sets controlDue: the
        // coefficients (applyControl keeps no state) wait for it.
        if (! resting())
            controlDue = true;
    }
    static float glideTo (float now, float target, float coef, float snap)
    {
        const float next = now + (target - now) * coef;
        return std::fabs (target - next) < snap ? target : next;
    }

    float combDelayTarget() const
    {
        // Short Delay (Noise): 0.25 ms to 12 ms, exponential over Character.
        return 0.00025f * rate * dsp::exp2 (character() * 5.5849625f);
    }
    float character() const
    {
        const float c = knob[ParamId::character] + knob[ParamId::lfoToCharacter] * lfoSlewed + knob[ParamId::envToCharacter] * envLevel;
        return c < 0.0f ? 0.0f : c > 1.0f ? 1.0f : c;
    }

    // At each tick and each event: the pitches, the model's Character and the cutoffs, from where things are now.
    void applyControl()
    {
        controlDue = false;
        if (dirty)
            recomputeCoefficients();
        const float env = envLevel, lfo = lfoSlewed;
        const float pitchMod = knob[ParamId::tune] + bend + knob[ParamId::lfoToPitch] * lfoToPitchSemitones * lfo;
        const int m = (int) built;
        // Fold (Organ, Reed), FM depth (Metal) or short delay (Noise).
        const float c = character();
        foldGain = 1.0f + 6.0f * c;
        fmIndex = 1.2f * c;
        combMix = std::min (1.0f, c * 5.0f);
        if (playMode() == 0)
        {
            float spread = knob[ParamId::spread] + knob[ParamId::lfoToSpread] * lfo + knob[ParamId::envToSpread] * env;
            spread = spread < 0.0f ? 0.0f : spread > 1.0f ? 1.0f : spread;
            const float rootHz = 440.0f * dsp::exp2 ((pitchNow + pitchMod - 69.0f) / 12.0f);
            if (spreadIsInterval ((int) knob[ParamId::model]))
            {
                // One interval between neighbours, 0 to an octave over the knob: slot s sits s intervals over the root.
                const float step = spread * (spreadIntervalSemitones / 12.0f);
                for (int s = 0; s < slotCount; ++s)
                    setSlotHz (s, rootHz * dsp::exp2 ((float) s * step));
            }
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
                    sl.note = sl.soundNote = platePitch (sl.plate); // a latched key follows its Step Pitch live
                setSlotHz (s, 440.0f * dsp::exp2 ((sl.soundNote + pitchMod - 69.0f) / 12.0f));
            }
            modInc = std::min (440.0f * dsp::exp2 ((lastNote + pitchMod - 69.0f) / 12.0f) * metalModRatio / rate, 0.45f);
            oscNorm = modelTrim[m] * chordNormNow;
        }
        // Filters: cutoffs in octaves over 20 Hz, with Key Track (no shift at C4), the envelope (F1), the LFO (F2) and
        // the mod wheel (F1, up to an octave).
        const float track = knob[ParamId::keyTrack] * (keyTrackNow - 60.0f) / 12.0f;
        const float o1 = knob[ParamId::f1Cutoff] * cutoffOctaves + track + knob[ParamId::envToF1] * envToF1Octaves * env + wheel;
        const float o2 = knob[ParamId::f2Cutoff] * cutoffOctaves + track + knob[ParamId::lfoToF2] * lfoToF2Octaves * lfo;
        f1.set (dsp::prewarp (cutoffFrom (o1), rate), f1.k);
        f2.set (dsp::prewarp (cutoffFrom (o2), rate), f2.k);
        f1.seed();
        f2.seed();
        springWidthNow = knob[ParamId::springWidth];
    }
    float cutoffFrom (float octaves) const
    {
        const float hz = cutoffLowHz * dsp::exp2 (octaves);
        return hz < 16.0f ? 16.0f : hz > 0.45f * rate ? 0.45f * rate : hz;
    }
    void setSlotHz (int s, float hz)
    {
        const float i = std::min (hz / rate, 0.45f);
        if (built == Built::reed)
            inc[s] = i * (1.0f / reedPairRatio), incB[s] = std::min (i * reedPairRatio, 0.45f);
        else
            inc[s] = i, incB[s] = i;
        noiseStepInc[s] = std::min ((float) noisePeriod * hz / rate, 32.0f);
    }

    void clearTank()
    {
        std::memset (tank, 0, sizeof (tank));
        std::memset (apX, 0, sizeof (apX));
        std::memset (apY, 0, sizeof (apY));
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
    void renderOscillators (float* out, uint32_t n)
    {
        const bool chord = playMode() == 1;
        float gains[slotCount][tickFrames];
        if (chord)
            slotGains (gains, n);
        float mod[tickFrames];
        if (built == Built::metal)
        {
            float p = modPhase;
            for (uint32_t i = 0; i < n; ++i)
            {
                mod[i] = fmIndex * dsp::sinTurns (p);
                p += modInc;
                if (p >= 1.0f)
                    p -= 1.0f;
            }
            modPhase = p;
        }
        for (uint32_t i = 0; i < n; ++i)
            out[i] = 0.0f;
        const float g = foldGain;
        for (int s = 0; s < slotCount; ++s)
        {
            if (chord && slot[s].owner == Owner::none)
                continue;
            float p = phase[s], pb = phaseB[s];
            const float in = inc[s], inb = incB[s];
            float x = 0.0f;
            for (uint32_t i = 0; i < n; ++i)
            {
                switch (built)
                {
                    case Built::organ:
                    case Built::reed:
                    {
                        float raw;
                        if (built == Built::organ)
                            raw = dsp::sinTurns (p);
                        else
                        {
                            // Reed: a pair of triangles 14 cents apart.
                            const float ta = p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p;
                            const float tb = pb < 0.5f ? 4.0f * pb - 1.0f : 3.0f - 4.0f * pb;
                            raw = 0.5f * (ta + tb);
                            pb += inb;
                            if (pb >= 1.0f)
                                pb -= 1.0f;
                        }
                        // The folder, with first-order antiderivative anti-aliasing. At no fold it is the identity, and
                        // its anti-aliased form there is the mean of this sample and the last, so both paths agree.
                        const float u = g * raw;
                        const dsp::Fold f = dsp::fold (u);
                        const float du = u - foldPrevU[s];
                        if (g <= 1.0f)
                            x = 0.5f * (raw + foldPrevX[s]);
                        else if (du > 1.0e-3f || du < -1.0e-3f)
                            x = (f.integral - foldPrevF[s]) / du;
                        else
                            x = dsp::fold (0.5f * (u + foldPrevU[s])).tri;
                        foldPrevU[s] = u, foldPrevF[s] = f.integral, foldPrevX[s] = raw;
                        break;
                    }
                    case Built::metal:
                    {
                        float q = p + mod[i];
                        q = q < 0.0f ? q + 2.0f : q;
                        x = dsp::sinTurns (q - (float) (int) q);
                        break;
                    }
                    case Built::noise:
                    {
                        float steps = noiseSteps[s] + noiseStepInc[s];
                        int k = (int) steps;
                        steps -= (float) k;
                        uint32_t r = lfsr[s];
                        while (k-- > 0)
                            r = (r >> 1) | (((r ^ (r >> 1)) & 1u) << 6);
                        lfsr[s] = r, noiseSteps[s] = steps;
                        x = (r & 1u) ? 1.0f : -1.0f;
                        break;
                    }
                }
                p += in;
                if (p >= 1.0f)
                    p -= 1.0f;
                out[i] += chord ? x * gains[s][i] : x;
            }
            phase[s] = p, phaseB[s] = pb;
        }
        if (built == Built::noise)
            shortDelay (out, n);
        const float norm = oscNorm;
        for (uint32_t i = 0; i < n; ++i)
            out[i] *= norm;
    }

    // The Noise model's Character: a comb of 0.25-12 ms with feedback, faded in over the first fifth of the knob.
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
            std::memset (osc, 0, sizeof (osc));
        else
            renderOscillators (osc, n);
        const Smoothed sOsc = smooth[smoothOsc], sPerc = smooth[smoothPerc], sDry = smooth[smoothDry], sWet = smooth[smoothWet],
                       sOut = smooth[smoothOut], sRet = smooth[smoothReturn];
        float peak = tickPeak;
        const bool saturate1 = f1.sat > 0.0f, saturate2 = f2.sat > 0.0f;
        const bool envOpensVca = ! droneMode(); // in Drone the hold alone opens it for the oscillators (L3)
        for (uint32_t i = 0; i < n; ++i)
        {
            const float k = (float) (intoTick + i + 1);
            const float oscLevel = sOsc.start + sOsc.step * k, percLevelKnob = sPerc.start + sPerc.step * k;
            const float dryGain = sDry.start + sDry.step * k, wetGain = sWet.start + sWet.step * k;
            const float out = sOut.start + sOut.step * k, returnGain = sRet.start + sRet.step * k;
            // The shared VCA opens to the louder of the voice's level (the envelope, or in Drone the hold) and the
            // percussion's gate (the plan's Perc-only rule). Each source is scaled ahead of the filters so that after
            // the VCA it follows its own envelope: a Perc hit from silence sounds full with the oscillators shut, and
            // over a ringing tail it neither lifts the tail nor cuts it.
            const float env = envNext();
            const float held = holdNext();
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
            x = drivePost * dsp::softClip (driveGain * x * (1.0f / mixHeadroom));
            float low, high;
            if (saturate1)
                f1.runSaturating (x, low, high);
            else
                f1.run (x, low, high);
            const float into2 = f1HighPass ? high : low;
            if (saturate2)
                f2.runSaturating (into2, low, high);
            else
                f2.run (into2, low, high);
            const float dry = low * vca;
            // The spring: the dry signal in, a dispersive loop, two taps out; their mean returns to the mixer.
            float in = dry * springIn;
            if (pingDue)
                in += 0.7f, pingDue = false;
            if (loopSeedDue)
                in += loopSeed, loopSeedDue = false;
            float tl, tr;
            springTick (in, tl, tr);
            float fade = 1.0f;
            if (wetFading)
            {
                fade = wetFade;
                wetFade -= chokeStep;
                if (wetFade <= 0.0f)
                {
                    clearTank();
                    wetFade = 1.0f;
                    wetFading = false;
                    fade = 0.0f;
                    tl = tr = 0.0f;
                }
            }
            const float mono = 0.5f * (tl + tr), side = 0.5f * (tl - tr) * springWidthNow;
            returnSample = wetFading ? 0.0f : returnLimits ? limitReturn (mono * returnGain) : mono * returnGain;
            const float wet = wetGain * fade;
            const float d = dry * dryGain;
            left[i] = limit ((d + (mono + side) * wet) * out);
            if (right != nullptr)
                right[i] = limit ((d + (mono - side) * wet) * out);
            const float a = std::fabs (tl) > std::fabs (tr) ? std::fabs (tl) : std::fabs (tr);
            peak = a > peak ? a : peak;
        }
        tickPeak = peak;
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
        const int a = (tankWrite - whole) & (tankSize - 1), b = (a - 1) & (tankSize - 1);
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
        tl = tank[(tankWrite - tapLeft) & (tankSize - 1)];
        tr = tank[(tankWrite - tapRight) & (tankSize - 1)];
        tankWrite = (tankWrite + 1) & (tankSize - 1);
    }
};
} // namespace echelon
