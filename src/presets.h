// Echelon's factory presets. Phase 1's seven: Init and one patch for each of the plan's factory uses (a folded Organ, a
// Metal rhythm, an AR chord, a Step CV sweep, a spring drone), and a Noise patch. 0.3.0 adds one for each new model
// and a sequence of Perc-only hits on Metal. The preview renders play them (tests/render.cpp). A preset sets every
// parameter: the ones listed here, the rest to their defaults, its eight steps included. A host may keep a preset's
// key, so a key is never given to another preset, and the list only grows at its end.
#pragma once

#include "params.h"

#include <cstring>

namespace echelon
{
struct PresetValue
{
    uint32_t id;
    float value;
};

struct Preset
{
    const char* name; // as a host lists it
    const char* key;  // its load key (CLAP preset-load), never changed once released
    const PresetValue* values;
    uint32_t count;
};

namespace presetValues
{
using namespace ParamId;
// Choice values by their place in the list: Play Mode Chord 1, Sequence 2; Model Organ 0, Strings 1, Drone 2, Reed 3,
// Metal 4, Chiptune 5, Grain 6, Noise 7; Env Mode AD 0, AR 1, Drone 2; LFO Shape Sine 0, Smooth 5, Walk 6, Step CV 7;
// Chord Retrig Multi 1; Clock Div 1/16 5; Gate Type Rest 0, Voice 1, Perc 2, Both 3; Quantize Minor Pent 4.

// Init: every parameter at its default (a slow-beating Organ stack, lightly folded, through open filters).
constexpr PresetValue init[] = { { model, 0.0f } };

// A folded Organ: the stack opened into harmonics and folded hard, the folds swept by the envelope.
constexpr PresetValue foldedStack[] = {
    { spread, 0.42f }, { character, 0.55f }, { envToCharacter, 0.3f }, { attack, 0.2f }, { decayRelease, 0.5f },
    { f1Cutoff, 0.8f }, { f1Resonance, 0.25f }, { f2Cutoff, 0.9f }, { springMix, 0.22f }, { springDecay, 0.45f },
    { output, 0.62f },
};

// A Metal rhythm: short FM hits over a pitched thump, the filter snapping with each hit.
constexpr PresetValue metalRhythm[] = {
    { model, 4.0f }, { spread, 0.55f }, { character, 0.42f }, { envMode, 0.0f }, { attack, 0.05f },
    { decayRelease, 0.3f }, { percLevel, 0.8f }, { percTone, 0.45f }, { percDecay, 0.3f }, { percPitch, -12.0f },
    { f1Cutoff, 0.56f }, { f1Resonance, 0.45f }, { envToF1, 0.45f }, { f2Cutoff, 0.86f }, { springMix, 0.18f },
    { springReturn, 0.15f }, { output, 0.62f },
};

// An AR chord of Reeds, eight notes allowed, the filter breathing with a slow LFO.
constexpr PresetValue reedChord[] = {
    { playMode, 1.0f }, { model, 3.0f }, { character, 0.22f }, { attack, 0.42f }, { decayRelease, 0.55f },
    { f1Cutoff, 0.66f }, { f1Resonance, 0.2f }, { f2Cutoff, 0.82f }, { lfoShape, 5.0f }, { lfoRate, 0.3f },
    { lfoToF2, 0.12f }, { springMix, 0.3f }, { springDecay, 0.55f }, { output, 0.62f },
};

// Step CV: the LFO walks the eight Step Pitch values as a pitch sequence, through a resonant filter.
constexpr PresetValue stepCvSweep[] = {
    { spread, 0.3f }, { character, 0.35f }, { lfoShape, 7.0f }, { lfoRate, 0.69f }, { lfoToPitch, 1.0f },
    { f1Cutoff, 0.62f }, { f1Resonance, 0.55f }, { keyTrack, 0.5f }, { springMix, 0.25f }, { output, 0.62f },
};

// A spring drone: the Drone latch on a beating stack, the spring fed back into the mix.
constexpr PresetValue springDrone[] = {
    { envMode, 2.0f }, { spread, 0.12f }, { character, 0.3f }, { attack, 0.55f }, { decayRelease, 0.6f },
    { lfoShape, 5.0f }, { lfoRate, 0.2f }, { lfoToCharacter, 0.2f }, { lfoToF2, 0.15f }, { f1Cutoff, 0.72f },
    { f2Cutoff, 0.78f }, { f2Resonance, 0.3f }, { springMix, 0.42f }, { springReturn, 0.55f }, { springDecay, 0.7f },
    { springTone, 0.45f }, { output, 0.62f },
};

// Noise through its short delay: a pitched, metallic comb over the shift register's tone.
constexpr PresetValue noiseComb[] = {
    { model, 7.0f }, { spread, 0.25f }, { character, 0.55f }, { envMode, 0.0f }, { attack, 0.1f },
    { decayRelease, 0.42f }, { f1Cutoff, 0.74f }, { f1Resonance, 0.3f }, { f2Cutoff, 0.84f }, { springMix, 0.25f },
    { output, 0.55f },
};

// 0.3.0. Strings: a saw stack opened into harmonics and folded, swelling in, the Spread breathing with a slow sine.
constexpr PresetValue foldedStrings[] = {
    { model, 1.0f }, { spread, 0.25f }, { character, 0.45f }, { envToCharacter, 0.25f }, { attack, 0.45f },
    { decayRelease, 0.55f }, { f1Cutoff, 0.7f }, { f1Resonance, 0.2f }, { f2Cutoff, 0.85f }, { lfoShape, 0.0f },
    { lfoRate, 0.35f }, { lfoToSpread, 0.1f }, { springMix, 0.3f }, { springDecay, 0.6f }, { output, 0.62f },
};

// Drone (the model) latched by Drone (the mode): triangles a fifth apart, each new note moving the filter (L3), a
// walking LFO on F2, the spring fed back.
constexpr PresetValue droneFifths[] = {
    { model, 2.0f }, { envMode, 2.0f }, { spread, 7.0f / 12.0f }, { character, 0.3f }, { attack, 0.5f },
    { decayRelease, 0.6f }, { envToF1, 0.35f }, { f1Cutoff, 0.55f }, { f1Resonance, 0.4f }, { f2Cutoff, 0.8f },
    { lfoShape, 6.0f }, { lfoRate, 0.3f }, { lfoToF2, 0.2f }, { springMix, 0.4f }, { springReturn, 0.5f },
    { springDecay, 0.7f }, { output, 0.6f },
};

// Chiptune in Sequence: eight pulses at unison, their widths swinging apart, a swung minor-pentatonic line on the
// host's clock with two rests.
constexpr PresetValue chipSequence[] = {
    { playMode, 2.0f }, { model, 5.0f }, { spread, 0.0f }, { character, 0.55f }, { envMode, 0.0f }, { attack, 0.02f },
    { decayRelease, 0.28f }, { f1Cutoff, 0.75f }, { f1Resonance, 0.3f }, { envToF1, 0.3f }, { f2Cutoff, 0.9f },
    { springMix, 0.15f }, { output, 0.85f }, { seqRun, 1.0f }, { clockDiv, 5.0f }, { swing, 0.56f }, { chance, 0.9f },
    { quantize, 4.0f }, { step1Pitch, 0.0f }, { step2Pitch, 3.0f }, { step3Pitch, 7.0f }, { step3Gate, 0.0f },
    { step4Pitch, 10.0f }, { step5Pitch, 12.0f }, { step5Gate, 3.0f }, { step6Pitch, 7.0f }, { step7Pitch, 3.0f },
    { step7Gate, 0.0f }, { step8Pitch, -5.0f }, { step1Velocity, 1.0f }, { step2Velocity, 0.6f }, { step4Velocity, 0.7f },
    { step5Velocity, 0.95f }, { step6Velocity, 0.6f }, { step8Velocity, 0.75f },
};

// Grain: sine bursts a semitone apart through the short delay, slow in and out, the spring long.
constexpr PresetValue grainCloud[] = {
    { model, 6.0f }, { spread, 0.08f }, { character, 0.3f }, { attack, 0.6f }, { decayRelease, 0.7f },
    { f1Cutoff, 0.68f }, { f2Cutoff, 0.85f }, { lfoShape, 5.0f }, { lfoRate, 0.25f }, { lfoToSpread, 0.15f },
    { springMix, 0.45f }, { springReturn, 0.45f }, { springDecay, 0.75f }, { output, 0.62f },
};

// Metal in Sequence: Perc-only hits with Both on the accents and one voiced step, swung, a few hits left to Chance.
constexpr PresetValue metalSteps[] = {
    { playMode, 2.0f }, { model, 4.0f }, { spread, 0.55f }, { character, 0.4f }, { envMode, 0.0f }, { attack, 0.02f },
    { decayRelease, 0.22f }, { percLevel, 0.85f }, { percTone, 0.5f }, { percDecay, 0.3f }, { f1Cutoff, 0.6f },
    { f1Resonance, 0.4f }, { envToF1, 0.4f }, { f2Cutoff, 0.86f }, { springMix, 0.2f }, { output, 0.6f },
    { seqRun, 1.0f }, { clockDiv, 5.0f }, { swing, 0.6f }, { chance, 0.85f }, { step1Gate, 2.0f }, { step2Gate, 0.0f },
    { step3Gate, 3.0f }, { step3Pitch, 7.0f }, { step4Gate, 2.0f }, { step5Gate, 1.0f }, { step5Pitch, 12.0f },
    { step6Gate, 2.0f }, { step6Pitch, 5.0f }, { step7Gate, 0.0f }, { step8Gate, 3.0f }, { step8Pitch, -12.0f },
    { step1Velocity, 1.0f }, { step3Velocity, 0.7f }, { step4Velocity, 0.5f }, { step5Velocity, 0.8f },
    { step6Velocity, 0.6f }, { step8Velocity, 0.9f },
};

// Let the thump fall under the FM tone as the envelope opens, then close both together.
constexpr PresetValue wireStrike[] = {
    { model, 4.0f }, { spread, 0.617f }, { character, 0.134f }, { envMode, 0.0f }, { attack, 0.456f },
    { decayRelease, 0.411f }, { percLevel, 0.621f }, { percTone, 0.653f }, { percDecay, 0.679f }, { percPitch, -18.0f },
    { f1Cutoff, 0.694f }, { f1Resonance, 0.463f }, { envToF1, 0.491f }, { f2Cutoff, 0.826f }, { envToCharacter, 0.031f },
    { springMix, 0.035f }, { springReturn, 0.15f }, { output, 0.71f },
};
} // namespace presetValues

#define PRESET(name, key, values) { name, key, presetValues::values, (uint32_t) (sizeof (presetValues::values) / sizeof (PresetValue)) }
inline constexpr Preset presetTable[] = {
    PRESET ("Init", "init", init),
    PRESET ("Folded Stack", "folded-stack", foldedStack),
    PRESET ("Metal Rhythm", "metal-rhythm", metalRhythm),
    PRESET ("Reed Chord", "reed-chord", reedChord),
    PRESET ("Step CV Sweep", "step-cv-sweep", stepCvSweep),
    PRESET ("Spring Drone", "spring-drone", springDrone),
    PRESET ("Noise Comb", "noise-comb", noiseComb),
    PRESET ("Folded Strings", "folded-strings", foldedStrings),
    PRESET ("Drone Fifths", "drone-fifths", droneFifths),
    PRESET ("Chip Sequence", "chip-sequence", chipSequence),
    PRESET ("Grain Cloud", "grain-cloud", grainCloud),
    PRESET ("Metal Steps", "metal-steps", metalSteps),
    PRESET ("Wire Strike", "wire-strike", wireStrike),
};
#undef PRESET
constexpr uint32_t presetCount = sizeof (presetTable) / sizeof (presetTable[0]);

inline const Preset& startPreset = presetTable[0];

inline const Preset* findPreset (const char* key)
{
    if (key == nullptr)
        return nullptr;
    for (const auto& p : presetTable)
        if (std::strcmp (p.key, key) == 0)
            return &p;
    return nullptr;
}

inline void presetValuesOf (const Preset& preset, float* out)
{
    for (uint32_t i = 0; i < paramCount; ++i)
        out[i] = paramTable[i].def;
    for (uint32_t n = 0; n < preset.count; ++n)
    {
        const int index = paramIndex (preset.values[n].id);
        if (index >= 0)
            out[index] = clampParam (paramTable[index], preset.values[n].value);
    }
}
} // namespace echelon
