// Echelon's parameters: one table for the CLAP side (names, ranges, text) and the engine (what a knob means).
// Ids follow the v1 contract in ../Plans/echelon-synth-plan.md ("v1 Parameter Contract"): id = the row's place in that
// table, 72 in all, every one exposed since 0.3.0 (0.1.0 and 0.2.0 exposed 63, without the sequencer's ids 39-47).
// 0.4.8 adds a row after them, ids 72-74: Filter Style, Filter Drive and Reso Comp.
// Ids are fixed forever once released: a saved project keeps its values by id.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>

#define ECHELON_SP16_VERSION "0.4.14"
#ifndef ECHELON_VERSION
#ifdef ECHELON_SP16
#define ECHELON_VERSION ECHELON_SP16_VERSION
#else
#define ECHELON_VERSION "0.4.13"
#endif
#endif

namespace echelon
{
namespace ParamId
{
enum : uint32_t
{
    playMode = 0, model, tune,                           // 1 Voice
    spread, character, glide,                            // 2 Voice
    oscLevel, percLevel, mixerDrive,                     // 3 Mixer
    percPitch, percTone, percDecay,                      // 4 Percussion
    f1Mode, f1Cutoff, f1Resonance,                       // 5 Filter 1
    f2Cutoff, f2Resonance, keyTrack,                     // 6 Filter 2
    envMode, attack, decayRelease,                       // 7 Envelope
    chordRetrig, envToF1, envToCharacter,                // 8 Envelope Routing
    lfoShape, lfoRate, lfoSync,                          // 9 LFO
    lfoSlew, lfoToPitch, lfoToF2,                        // 10 LFO Routing
    lfoToSpread, lfoToCharacter, envToSpread,            // 11 Echelon Mod
    springMix, springReturn, springWidth,                // 12 Spring
    springTone, springDecay, output,                     // 13 Spring & Output
    seqRun, seqRate, clockDiv,                           // 14 Sequencer Clock
    seqSync, swing, chance,                              // 15 Sequencer Timing
    length, direction, quantize,                         // 16 Sequencer Pattern
    step1Pitch, step1Gate, step1Velocity,                // Steps 1-8
    step2Pitch, step2Gate, step2Velocity,
    step3Pitch, step3Gate, step3Velocity,
    step4Pitch, step4Gate, step4Velocity,
    step5Pitch, step5Gate, step5Velocity,
    step6Pitch, step6Gate, step6Velocity,
    step7Pitch, step7Gate, step7Velocity,
    step8Pitch, step8Gate, step8Velocity,
    filterStyle, filterDrive, resoComp,                  // 17 Filter Style (0.4.8)
    count
};
constexpr uint32_t stepPitch (int s) { return step1Pitch + 3u * (uint32_t) s; }
constexpr uint32_t stepGate (int s) { return step1Gate + 3u * (uint32_t) s; }
constexpr uint32_t stepVelocity (int s) { return step1Velocity + 3u * (uint32_t) s; }
} // namespace ParamId
static_assert (ParamId::count == 75, "the v1 contract's 72 ids, then 0.4.8's Filter Style row");

enum class Kind : uint8_t { continuous, integer, choice };
// How a value reads.
enum class Unit : uint8_t { percent, bipolar, semitones, cutoffHz, attackTime, releaseTime, glideTime, percDecayTime,
                            lfoRate, springTone, springDecay, outputDb, velocity, character, choice, spread, stepPitch, bpm,
                            steps };

struct Param
{
    uint32_t id;
    const char* name;
    const char* module;
    float min, max, def;
    Kind kind;
    Unit unit;
    const char* const* choices; // for Kind::choice: max - min + 1 names
};

// --- What the knobs mean ---------------------------------------------------------------------------------------
// Knobs run 0..1 (amounts -1..1); these turn them into the engine's units. The source documents none of these
// ranges: each is a choice for the prototype (README, "Documented and inferred").

// Cutoff: exponential, 20 Hz to 20 kHz.
constexpr float cutoffLowHz = 20.0f, cutoffOctaves = 9.965784f; // log2 (1000)
inline float cutoffHz (float k) { return cutoffLowHz * std::exp2 (k * cutoffOctaves); }
inline float cutoffKnob (float hz) { return std::log2 (hz / cutoffLowHz) / cutoffOctaves; }

// Times, exponential over the knob.
struct TimeRange { float shortest, longest; };
constexpr TimeRange attackRange { 0.0005f, 10.0f }, releaseRange { 0.005f, 20.0f }, percDecayRange { 0.010f, 2.0f },
                    springDecayRange { 0.3f, 8.0f };
inline float timeOf (TimeRange r, float k) { return r.shortest * std::pow (r.longest / r.shortest, k); }
inline float knobOfTime (TimeRange r, float s)
{
    return s <= r.shortest ? 0.0f : std::log (s / r.shortest) / std::log (r.longest / r.shortest);
}
// Glide: off at 0, then 5 ms to 2 s.
constexpr TimeRange glideRange { 0.005f, 2.0f };
inline float glideSeconds (float k) { return k <= 0.0f ? 0.0f : timeOf (glideRange, k); }

// LFO rate, free: 0.02 Hz to 40 Hz. Synced: the knob picks one of these note values (in quarter notes), slowest first.
constexpr TimeRange lfoHzRange { 0.02f, 40.0f };
inline float lfoHz (float k) { return timeOf (lfoHzRange, k); }
inline const char* const lfoSyncNames[] = { "8 bars", "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
constexpr double lfoSyncBeats[] = { 32.0, 16.0, 8.0, 4.0, 2.0, 1.0, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
constexpr int lfoSyncCount = (int) (sizeof (lfoSyncBeats) / sizeof (lfoSyncBeats[0]));
static_assert (lfoSyncCount == (int) (sizeof (lfoSyncNames) / sizeof (lfoSyncNames[0])), "a name a note value");
inline int lfoSyncIndex (float k)
{
    const int i = (int) std::floor (k * (float) lfoSyncCount);
    return i < 0 ? 0 : i >= lfoSyncCount ? lfoSyncCount - 1 : i;
}

// Spring Tone: the tank's damping low pass, 1 kHz to 12 kHz.
constexpr float springToneLowHz = 1000.0f, springToneHighHz = 12000.0f;
inline float springToneHz (float k) { return springToneLowHz * std::pow (springToneHighHz / springToneLowHz, k); }

// Output: gain = 2 k^2 (0.707 is unity, the top +6 dB).
inline float outputGain (float k) { return 2.0f * k * k; }

// Depths at full turn.
constexpr float envToF1Octaves = 7.0f, lfoToF2Octaves = 5.0f, lfoToPitchSemitones = 24.0f;
constexpr float stepPitchRange = 24.0f; // a step's (and a key plate's) pitch: +-24 semitones from the root
constexpr int initRootNote = 60;        // the root before any note: MIDI 60 plus Tune

inline const char* const playModeChoices[] = { "Mono", "Chord", "Sequence" };
enum class PlayMode : uint8_t { mono, chord, sequence };
// The contract's eight models in their fixed order. Phase 1 built Organ, Reed, Metal and Noise (the user's decision D4,
// 2026-12-08), the other four playing Organ under "(soon)" names; 0.3.0 builds all eight.
inline const char* const modelChoices[] = { "Organ", "Strings", "Drone", "Reed", "Metal", "Chiptune", "Grain", "Noise" };
enum class Model : uint8_t { organ, strings, drone, reed, metal, chiptune, grain, noise };
inline const char* const f1ModeChoices[] = { "LP", "HP" };
// Filter Style: Digital is the clean filter of 0.4.7 and before; Analog and Hot saturate inside both filters.
inline const char* const filterStyleChoices[] = { "Digital", "Analog", "Hot" };
inline const char* const envModeChoices[] = { "AD", "AR", "Drone" };
enum class EnvMode : uint8_t { ad, ar, drone };
inline const char* const chordRetrigChoices[] = { "Single", "Multi" };
inline const char* const lfoShapeChoices[] = { "Sine", "Triangle", "Ramp Down", "Ramp Up", "S&H", "Smooth", "Walk", "Step CV" };
enum class LfoShape : uint8_t { sine, triangle, rampDown, rampUp, sampleHold, smooth, walk, stepCv };
inline const char* const lfoSyncChoices[] = { "Free", "Host Sync" };
inline const char* const gateChoices[] = { "Rest", "Voice", "Perc", "Both" };
enum class Gate : uint8_t { rest, voice, perc, both };

// The sequencer (the plan, "Modulation, Step CV & Sequencer"). Seq Rate is the tempo of Echelon's own clock in Free
// sync. Host sync follows the host's place while it plays; a preview while it stands still runs at the host's tempo.
inline const char* const seqRunChoices[] = { "Off", "On" };
constexpr float seqRateLowBpm = 30.0f, seqRateHighBpm = 300.0f;
// A step's length in quarter notes, slowest first (the same list as Anvil's Clock Div).
inline const char* const clockDivChoices[] = { "1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/32T", "1/64" };
constexpr double clockDivBeats[] = { 2.0, 1.0, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125, 1.0 / 12.0, 0.0625 };
static_assert (sizeof (clockDivBeats) / sizeof (clockDivBeats[0]) == sizeof (clockDivChoices) / sizeof (clockDivChoices[0]), "a length a choice");
inline const char* const seqSyncChoices[] = { "Host", "Free" };
inline const char* const directionChoices[] = { "Forward", "Reverse", "Ping-Pong", "Random" };
inline const char* const quantizeChoices[] = { "Off", "Semitones", "Major", "Minor", "Minor Pent", "Phrygian", "Fifths", "Octaves" };
struct QuantizeScale { uint8_t count; uint8_t notes[7]; };
inline constexpr QuantizeScale quantizeScales[] = {
    { 0, {} }, { 12, {} }, { 7, { 0, 2, 4, 5, 7, 9, 11 } }, { 7, { 0, 2, 3, 5, 7, 8, 10 } }, { 5, { 0, 3, 5, 7, 10 } },
    { 7, { 0, 1, 3, 5, 7, 8, 10 } }, { 2, { 0, 7 } }, { 1, { 0 } },
};
static_assert (sizeof (quantizeScales) / sizeof (quantizeScales[0]) == sizeof (quantizeChoices) / sizeof (quantizeChoices[0]), "a scale a choice");
// A step's pitch (semitones from the root) as the sequencer plays it: snapped to the scale's nearest note, a tie going
// up; Off leaves it as it is. Keys and Step CV read the raw pitch (the plan, "Eight independently tuned keys").
inline float quantizedSemitones (float semis, int quantize)
{
    if (quantize <= 0)
        return semis;
    if (quantize == 1)
        return std::floor (semis + 0.5f);
    const QuantizeScale& scale = quantizeScales[quantize > 7 ? 7 : quantize];
    const float octave = std::floor (semis / 12.0f), within = semis - 12.0f * octave;
    float best = 12.0f; // the next octave's root
    for (int i = 0; i < scale.count; ++i)
        if (std::fabs (within - scale.notes[i]) < std::fabs (within - best)
            || (std::fabs (within - scale.notes[i]) == std::fabs (within - best) && scale.notes[i] > best))
            best = scale.notes[i];
    return 12.0f * octave + best;
}
// In Sequence a note auditions a step, as the MPC drum map lays the pads out (the plan, "MPC Drum Map"): 16 keys a bank
// from note 36, pads 1-8 steps 1-8 and pads 9-16 again, each bank an octave (banks -2 to +3).
constexpr int firstStepNote = 36, padSlots = 16, lowestPadBank = -2, highestPadBank = 3;
struct PadKey { int step; int bank; };
constexpr PadKey padOf (int key)
{
    const int from = key - firstStepNote;
    const int bank = from >= 0 ? from / padSlots : -((-from + padSlots - 1) / padSlots);
    return { (from - bank * padSlots) & 7, bank < lowestPadBank ? lowestPadBank : bank > highestPadBank ? highestPadBank : bank };
}
static_assert (padOf (36).step == 0 && padOf (36).bank == 0 && padOf (44).step == 0 && padOf (51).step == 7 && padOf (52).bank == 1
                   && padOf (35).step == 7 && padOf (35).bank == -1 && padOf (0).bank == -2 && padOf (127).bank == 3,
               "the pads' steps and banks");

// The other values a parameter's text depends on: Character reads as the model's function, Spread as a share or an
// interval, LFO Rate as Hz or a note value.
struct TextContext
{
    float model = 0.0f, lfoSync = 0.0f, lfoShape = 0.0f, quantize = 0.0f;
};
// Spread on the six inharmonic models (all but Organ and Strings) is one interval between neighbouring slots, from
// unison to this many semitones at full (L1, 2026-12-09); on Organ and Strings it opens into the harmonics.
constexpr float spreadIntervalSemitones = 12.0f;
// Spread's first part on Organ and Strings, up to spreadBeatEnd of the knob, opens unison into a beating zone of
// +-30 cents; the rest moves on into the harmonics (the page's RATIOS scope says which).
constexpr float spreadBeatEnd = 0.15f, spreadBeatCents = 30.0f;
inline bool spreadIsInterval (int model) { return model != (int) Model::organ && model != (int) Model::strings; }
inline const char* characterFunction (int model)
{
    switch ((Model) model)
    {
        case Model::metal: return "FM Depth";
        case Model::chiptune: return "PWM Depth";
        case Model::grain:
        case Model::noise: return "Short Delay";
        default: return "Fold";
    }
}

using P = Param;
#define CONT(id, name, module, lo, hi, def, unit) P { ParamId::id, name, module, lo, hi, def, Kind::continuous, Unit::unit, nullptr }
#define INT(id, name, module, lo, hi, def, unit) P { ParamId::id, name, module, lo, hi, def, Kind::integer, Unit::unit, nullptr }
#define CHOICE(id, name, module, list, def) P { ParamId::id, name, module, 0.0f, (float) (sizeof (list) / sizeof (list[0]) - 1), def, Kind::choice, Unit::choice, list }
#define STEP(n, pitch)                                                                                                     \
    CONT (step##n##Pitch, "Step " #n " Pitch", "Steps", -stepPitchRange, stepPitchRange, pitch, stepPitch),               \
    CHOICE (step##n##Gate, "Step " #n " Gate Type", "Steps", gateChoices, 1.0f),                                          \
    CONT (step##n##Velocity, "Step " #n " Velocity", "Steps", 0.0f, 1.0f, 100.0f / 127.0f, velocity)

// In the contract's order: the MPC Edit page shows a group of three to a row.
inline constexpr Param paramTable[] = {
    CHOICE (playMode, "Play Mode", "Voice", playModeChoices, 0.0f),
    CHOICE (model, "Model", "Voice", modelChoices, 0.0f),
    CONT (tune, "Tune", "Voice", -24.0f, 24.0f, 0.0f, semitones),
    CONT (spread, "Spread", "Voice", 0.0f, 1.0f, 0.08f, spread),
    CONT (character, "Character", "Voice", 0.0f, 1.0f, 0.15f, character),
    CONT (glide, "Glide", "Voice", 0.0f, 1.0f, 0.0f, glideTime),
    CONT (oscLevel, "Osc Level", "Mixer", 0.0f, 1.0f, 0.7f, percent),
    CONT (percLevel, "Perc Level", "Mixer", 0.0f, 1.0f, 0.0f, percent),
    CONT (mixerDrive, "Mixer Drive", "Mixer", 0.0f, 1.0f, 0.0f, percent),
    INT (percPitch, "Perc Pitch", "Percussion", -48.0f, 24.0f, -12.0f, semitones),
    CONT (percTone, "Perc Tone", "Percussion", 0.0f, 1.0f, 0.3f, percent),
    CONT (percDecay, "Perc Decay", "Percussion", 0.0f, 1.0f, 0.4f, percDecayTime),
    CHOICE (f1Mode, "F1 Mode", "Filter 1", f1ModeChoices, 0.0f),
    CONT (f1Cutoff, "F1 Cutoff", "Filter 1", 0.0f, 1.0f, 1.0f, cutoffHz),
    CONT (f1Resonance, "F1 Resonance", "Filter 1", 0.0f, 1.0f, 0.1f, percent),
    CONT (f2Cutoff, "F2 Cutoff", "Filter 2", 0.0f, 1.0f, 1.0f, cutoffHz),
    CONT (f2Resonance, "F2 Resonance", "Filter 2", 0.0f, 1.0f, 0.1f, percent),
    CONT (keyTrack, "Key Track", "Filter 2", 0.0f, 1.0f, 0.0f, percent),
    CHOICE (envMode, "Env Mode", "Envelope", envModeChoices, 1.0f),
    CONT (attack, "Attack", "Envelope", 0.0f, 1.0f, 0.28f, attackTime),
    CONT (decayRelease, "Decay/Release", "Envelope", 0.0f, 1.0f, 0.42f, releaseTime),
    CHOICE (chordRetrig, "Chord Retrig", "Envelope Routing", chordRetrigChoices, 0.0f),
    CONT (envToF1, "Env to F1", "Envelope Routing", -1.0f, 1.0f, 0.0f, bipolar),
    CONT (envToCharacter, "Env to Character", "Envelope Routing", -1.0f, 1.0f, 0.0f, bipolar),
    CHOICE (lfoShape, "LFO Shape", "LFO", lfoShapeChoices, 0.0f),
    CONT (lfoRate, "LFO Rate", "LFO", 0.0f, 1.0f, 0.45f, lfoRate),
    CHOICE (lfoSync, "LFO Sync", "LFO", lfoSyncChoices, 0.0f),
    CONT (lfoSlew, "LFO Slew", "LFO Routing", 0.0f, 1.0f, 0.0f, percent),
    CONT (lfoToPitch, "LFO to Pitch", "LFO Routing", -1.0f, 1.0f, 0.0f, bipolar),
    CONT (lfoToF2, "LFO to F2", "LFO Routing", -1.0f, 1.0f, 0.0f, bipolar),
    CONT (lfoToSpread, "LFO to Spread", "Echelon Mod", -1.0f, 1.0f, 0.0f, bipolar),
    CONT (lfoToCharacter, "LFO to Character", "Echelon Mod", -1.0f, 1.0f, 0.0f, bipolar),
    CONT (envToSpread, "Env to Spread", "Echelon Mod", -1.0f, 1.0f, 0.0f, bipolar),
    CONT (springMix, "Spring Mix", "Spring", 0.0f, 1.0f, 0.2f, percent),
    CONT (springReturn, "Spring Return", "Spring", 0.0f, 1.0f, 0.0f, percent),
    CONT (springWidth, "Spring Width", "Spring", 0.0f, 1.0f, 0.6f, percent),
    CONT (springTone, "Spring Tone", "Spring & Output", 0.0f, 1.0f, 0.5f, springTone),
    CONT (springDecay, "Spring Decay", "Spring & Output", 0.0f, 1.0f, 0.4f, springDecay),
    CONT (output, "Output", "Spring & Output", 0.0f, 1.0f, 0.707107f, outputDb),
    CHOICE (seqRun, "Seq Run", "Sequencer Clock", seqRunChoices, 0.0f),
    CONT (seqRate, "Seq Rate", "Sequencer Clock", seqRateLowBpm, seqRateHighBpm, 120.0f, bpm),
    CHOICE (clockDiv, "Clock Div", "Sequencer Clock", clockDivChoices, 5.0f),
    CHOICE (seqSync, "Seq Sync", "Sequencer Timing", seqSyncChoices, 0.0f),
    CONT (swing, "Swing", "Sequencer Timing", 0.5f, 0.75f, 0.5f, percent),
    CONT (chance, "Chance", "Sequencer Timing", 0.0f, 1.0f, 1.0f, percent),
    INT (length, "Length", "Sequencer Pattern", 1.0f, 8.0f, 8.0f, steps),
    CHOICE (direction, "Direction", "Sequencer Pattern", directionChoices, 0.0f),
    CHOICE (quantize, "Quantize", "Sequencer Pattern", quantizeChoices, 0.0f),
    // The eight steps: pitches 0, 2, 4, 5, 7, 9, 11 and 12 semitones over the root, so key plates 1, 3 and 5 make a
    // major triad on the first visit (the plan, "First sound on an empty track").
    STEP (1, 0.0f), STEP (2, 2.0f), STEP (3, 4.0f), STEP (4, 5.0f), STEP (5, 7.0f), STEP (6, 9.0f), STEP (7, 11.0f), STEP (8, 12.0f),
    // 0.4.8: how the two filters behave. The defaults are 0.4.7's filters, so a state saved before loads the same.
    CHOICE (filterStyle, "Filter Style", "Filter Style", filterStyleChoices, 0.0f),
    CONT (filterDrive, "Filter Drive", "Filter Style", 0.0f, 1.0f, 0.0f, percent),
    CONT (resoComp, "Reso Comp", "Filter Style", 0.0f, 1.0f, 0.0f, percent),
};
#undef CONT
#undef INT
#undef CHOICE
#undef STEP

constexpr uint32_t paramCount = sizeof (paramTable) / sizeof (paramTable[0]);
static_assert (paramCount % 3 == 0, "hdslaveOS lists parameters in rows of three");
static_assert (paramCount == ParamId::count, "every id: the v1 contract's 16 groups and 8 step triples, then Filter Style");
constexpr bool idsInOrder()
{
    for (uint32_t i = 0; i < paramCount; ++i)
        if (paramTable[i].id != i)
            return false;
    return true;
}
static_assert (idsInOrder(), "the table lists the ids in the contract's order, one row an id");

// The table's row for an id.
struct IndexOfId
{
    int16_t row[ParamId::count];
    constexpr IndexOfId() : row()
    {
        for (uint32_t i = 0; i < ParamId::count; ++i)
            row[i] = -1;
        for (uint32_t i = 0; i < paramCount; ++i)
            row[paramTable[i].id] = (int16_t) i;
    }
};
inline constexpr IndexOfId indexOfId {};
inline int paramIndex (uint32_t id) { return id < ParamId::count ? indexOfId.row[id] : -1; }

// Every group of three shares its module, in the table's order (the Edit page's rows).
constexpr bool sameModule (const char* a, const char* b)
{
    while (*a != 0 && *a == *b)
        ++a, ++b;
    return *a == *b;
}
constexpr bool triplesShareModules()
{
    for (uint32_t i = 0; i < paramCount; i += 3)
        if (! sameModule (paramTable[i].module, paramTable[i + 1].module) || ! sameModule (paramTable[i].module, paramTable[i + 2].module))
            return false;
    return true;
}
static_assert (triplesShareModules(), "a row of three is one module");

inline float clampParam (const Param& p, float v)
{
    if (! (v >= p.min)) v = p.min; // NaN too
    if (v > p.max) v = p.max;
    return p.kind == Kind::continuous ? v : std::round (v);
}

inline void formatParam (const Param& p, float v, char* text, uint32_t size, const TextContext& context = {})
{
    v = clampParam (p, v);
    auto time = [&] (float s) {
        if (s < 0.0095f) std::snprintf (text, size, "%.1f ms", s * 1000.0f);
        else if (s < 1.0f) std::snprintf (text, size, "%.0f ms", s * 1000.0f);
        else std::snprintf (text, size, "%.2f s", s);
    };
    auto hz = [&] (float f) {
        if (f < 1000.0f) std::snprintf (text, size, "%.1f Hz", f);
        else std::snprintf (text, size, "%.2f kHz", f / 1000.0f);
    };
    switch (p.unit)
    {
        case Unit::percent: std::snprintf (text, size, "%.0f %%", v * 100.0f); break;
        case Unit::bipolar: std::snprintf (text, size, "%+.0f %%", v * 100.0f); break;
        case Unit::semitones:
            if (p.kind == Kind::integer) std::snprintf (text, size, "%+d st", (int) v);
            else std::snprintf (text, size, "%+.1f st", v);
            break;
        case Unit::stepPitch: // with Quantize on, the snapped pitch the sequencer plays follows the raw one
            if (context.quantize >= 0.5f)
                std::snprintf (text, size, "%+.1f st (%+.0f)", v, quantizedSemitones (v, (int) context.quantize));
            else
                std::snprintf (text, size, "%+.1f st", v);
            break;
        case Unit::bpm: std::snprintf (text, size, "%.1f BPM", v); break;
        case Unit::steps: std::snprintf (text, size, "%d steps", (int) v); break;
        case Unit::cutoffHz: hz (cutoffHz (v)); break;
        case Unit::attackTime: time (timeOf (attackRange, v)); break;
        case Unit::releaseTime: time (timeOf (releaseRange, v)); break;
        case Unit::percDecayTime: time (timeOf (percDecayRange, v)); break;
        case Unit::springDecay: time (timeOf (springDecayRange, v)); break;
        case Unit::glideTime:
            if (v <= 0.0f) std::snprintf (text, size, "Off");
            else time (glideSeconds (v));
            break;
        case Unit::lfoRate:
            if (context.lfoSync >= 0.5f) std::snprintf (text, size, "%s", lfoSyncNames[lfoSyncIndex (v)]);
            else if ((int) context.lfoShape == (int) LfoShape::stepCv) // a step a cycle: the time a step lasts
            {
                time (1.0f / lfoHz (v));
                const size_t used = std::strlen (text);
                if (used + 1 < size)
                    std::snprintf (text + used, size - used, "/step");
            }
            else std::snprintf (text, size, "%.2f Hz", lfoHz (v));
            break;
        case Unit::springTone: hz (springToneHz (v)); break;
        case Unit::outputDb:
        {
            const float g = outputGain (v);
            if (g <= 0.0f) std::snprintf (text, size, "-inf dB");
            else std::snprintf (text, size, "%+.1f dB", 20.0f * std::log10 (g));
            break;
        }
        case Unit::velocity: std::snprintf (text, size, "%d", (int) std::lround (v * 127.0f)); break;
        case Unit::character:
            std::snprintf (text, size, "%s %.0f %%", characterFunction ((int) context.model), v * 100.0f);
            break;
        case Unit::choice: std::snprintf (text, size, "%s", p.choices[(int) v]); break;
        case Unit::spread:
            if (spreadIsInterval ((int) context.model)) std::snprintf (text, size, "%.2f st", v * spreadIntervalSemitones);
            else std::snprintf (text, size, "%.0f %%", v * 100.0f);
            break;
    }
}

// Reads text as formatParam writes it (units optional); a choice by its name or its number.
inline bool parseParam (const Param& p, const char* text, float& v)
{
    if (p.kind == Kind::choice)
    {
        const int n = (int) (p.max - p.min) + 1;
        for (int i = 0; i < n; ++i)
            if (strcasecmp (text, p.choices[i]) == 0)
                return v = (float) i, true;
        if (p.id == ParamId::model) // 0.1.0 and 0.2.0's names for the four it did not build yet
            for (int i = 0; i < n; ++i)
                if (strncasecmp (text, p.choices[i], std::strlen (p.choices[i])) == 0 && strcasecmp (text + std::strlen (p.choices[i]), " (soon)") == 0)
                    return v = (float) i, true;
    }
    if (p.unit == Unit::lfoRate)
        for (int i = 0; i < lfoSyncCount; ++i)
            if (strcasecmp (text, lfoSyncNames[i]) == 0)
                return v = ((float) i + 0.5f) / (float) lfoSyncCount, true;
    if (p.unit == Unit::glideTime && strcasecmp (text, "Off") == 0)
        return v = 0.0f, true;
    if (p.unit == Unit::outputDb && strncasecmp (text, "-inf", 4) == 0)
        return v = 0.0f, true;
    if (p.unit == Unit::character)
        while (*text != 0 && ! (*text >= '0' && *text <= '9') && *text != '-' && *text != '+' && *text != '.')
            ++text; // "Fold 40 %"
    char* end = nullptr;
    double x = std::strtod (text, &end);
    if (end == text || ! std::isfinite (x))
        return false; // "nan", "inf" and their kin are no value, not the range's end
    while (*end == ' ')
        ++end;
    const bool kilo = (*end == 'k' || *end == 'K');
    const bool milli = (end[0] == 'm' && end[1] == 's');
    const double seconds = milli ? x / 1000.0 : x;
    switch (p.unit)
    {
        case Unit::percent:
        case Unit::bipolar:
        case Unit::character: v = (float) (x / 100.0); break;
        case Unit::cutoffHz: v = cutoffKnob ((float) (kilo ? x * 1000.0 : x)); break;
        case Unit::springTone:
        {
            const double hzValue = kilo ? x * 1000.0 : x;
            v = (float) (std::log (hzValue / springToneLowHz) / std::log (springToneHighHz / springToneLowHz));
            break;
        }
        case Unit::attackTime: v = knobOfTime (attackRange, (float) seconds); break;
        case Unit::releaseTime: v = knobOfTime (releaseRange, (float) seconds); break;
        case Unit::percDecayTime: v = knobOfTime (percDecayRange, (float) seconds); break;
        case Unit::springDecay: v = knobOfTime (springDecayRange, (float) seconds); break;
        case Unit::glideTime: v = knobOfTime (glideRange, (float) seconds); break;
        case Unit::lfoRate:
        {
            // Hz, or with Step CV a step's time ("250 ms/step", "1.20 s/step"): a step a cycle
            const double hzValue = std::strstr (end, "/step") != nullptr ? (seconds > 0.0 ? 1.0 / seconds : 0.0) : x;
            v = (float) (std::log (hzValue / lfoHzRange.shortest) / std::log (lfoHzRange.longest / lfoHzRange.shortest));
            break;
        }
        case Unit::outputDb: v = (float) std::sqrt (std::pow (10.0, x / 20.0) / 2.0); break;
        case Unit::velocity: v = (float) (x / 127.0); break;
        case Unit::spread: // "7.06 st" (an inharmonic model's interval) or a share of the knob, "42 %" or "42"
            v = (float) (end[0] == 's' && end[1] == 't' ? x / spreadIntervalSemitones : x / 100.0);
            break;
        default: v = (float) x; break;
    }
    if (! std::isfinite (v)) // a negative "Hz" and the like: no knob reads it
        return false;
    v = clampParam (p, v);
    return true;
}
} // namespace echelon
