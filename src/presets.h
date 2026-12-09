// Echelon's factory presets (Phase 1): Init and one patch for each of the plan's factory uses that Phase 1 can play
// (a folded Organ, a Metal rhythm, an AR chord, a Step CV sweep, a spring drone), and a Noise patch. The preview
// renders play them (tests/render.cpp). A preset sets every parameter: the ones listed here, the rest to their
// defaults. A host may keep a preset's key, so a key is never given to another preset.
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
// Choice values by their place in the list: Play Mode Chord 1; Model Organ 0, Reed 3, Metal 4, Noise 7; Env Mode
// AD 0, AR 1, Drone 2; LFO Shape Smooth 5, Step CV 7; Chord Retrig Multi 1.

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
