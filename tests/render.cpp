// Echelon's preview renders (../Plans/echelon-synth-plan.md): Phase 1's four (a folded stack, a Metal rhythm played
// from a scripted note pattern with Perc-only hits, an eight-note chord and a spring-fed drone) and Phase 2's three
// after the lineage check (../Plans/echelon-lineage-check.md): an interval stack, a held stack under a self-sustaining
// filter tone, and kicks; and 0.3.0's six: one for each new model's preset, the two sequence presets on a song's clock,
// and a sequence moving a Drone latch. Each is a fresh engine at 48 kHz loaded with a factory preset as the plug-in
// loads one (Init with their own values on top where they say so), then played by events at exact frames (as a
// host's notes and automation arrive), with the song playing at 120 BPM for the ones that set `song`. They are
// level-matched by measurement: each is scaled to the same gated loudness (an RMS over 400 ms windows that leaves out
// silence, as in EBU R 128 without its K filter), as loud as they all allow with every peak at or under -1 dBFS.
// Nothing here judges how they sound. With --ear it writes instead the checks for the ear (writeEarChecks below): the
// levels the matching hides, each file at one gain.
//   render OUTDIR
//   render --ear OUTDIR
#include "engine.h"
#include "presets.h"
#include "wav.h"

#include <algorithm>
#include <cstdarg>
#include <functional>
#include <string>

using namespace echelon;

namespace
{
constexpr double rate = 48000.0;

struct Take
{
    std::string file, preset, what;
    double seconds;
    bool song = false;                              // the song playing from its top at 120 BPM (the sequencer's clock)
    std::vector<std::pair<uint32_t, float>> values; // on top of the preset's, before the first frame
    std::vector<std::pair<uint64_t, std::function<void (Engine&)>>> events;
    std::vector<float> left, right;
};

uint64_t at (double seconds) { return (uint64_t) std::llround (seconds * rate); }

void play (Take& t)
{
    Engine e;
    e.prepare (rate, 128);
    float values[paramCount];
    presetValuesOf (*findPreset (t.preset.c_str()), values);
    for (uint32_t i = 0; i < paramCount; ++i)
        e.set (paramTable[i].id, values[i]);
    for (const auto& [id, v] : t.values)
        e.set (id, v);
    e.recalled();
    e.settle();
    std::stable_sort (t.events.begin(), t.events.end(), [] (const auto& a, const auto& b) { return a.first < b.first; });
    const uint64_t frames = at (t.seconds);
    t.left.assign (frames, 0.0f), t.right.assign (frames, 0.0f);
    size_t next = 0;
    for (uint64_t f = 0; f < frames;)
    {
        while (next < t.events.size() && t.events[next].first <= f)
            t.events[next++].second (e);
        uint64_t end = std::min<uint64_t> (frames, f + 128);
        if (next < t.events.size())
            end = std::min (end, t.events[next].first);
        if (t.song) // a host's transport at each part of a block
            e.transport (true, (double) f * 2.0 / rate, 120.0, (uint32_t) (end - f));
        e.render (t.left.data() + f, t.right.data() + f, (uint32_t) (end - f));
        f = end;
    }
}

// Automation: a parameter moved from a to b over [from, to] seconds, a step every 10 ms.
void sweep (Take& t, uint32_t id, float a, float b, double from, double to)
{
    for (double s = from; s <= to + 1e-9; s += 0.01)
    {
        const float v = a + (b - a) * (float) ((s - from) / (to - from));
        t.events.push_back ({ at (s), [id, v] (Engine& e) { e.set (id, v); } });
    }
}
void note (Take& t, double on, double off, int key, float velocity)
{
    t.events.push_back ({ at (on), [key, velocity] (Engine& e) { e.noteOn (key, velocity); } });
    t.events.push_back ({ at (off), [key] (Engine& e) { e.noteOff (key); } });
}

// Gated loudness: mean square over 400 ms windows (100 ms apart) of both channels, leaving out windows under -70 dB
// and then those 10 dB under the mean of the rest.
double gatedLoudnessDb (const Take& t)
{
    const size_t window = (size_t) (0.4 * rate), hop = (size_t) (0.1 * rate);
    std::vector<double> ms;
    for (size_t i = 0; i + window <= t.left.size(); i += hop)
    {
        double s = 0.0;
        for (size_t k = i; k < i + window; ++k)
            s += (double) t.left[k] * t.left[k] + (double) t.right[k] * t.right[k];
        ms.push_back (s / (double) (2 * window));
    }
    auto mean = [&] (double floor) {
        double s = 0.0;
        int n = 0;
        for (double m : ms)
            if (m > floor)
                s += m, ++n;
        return n > 0 ? s / n : 0.0;
    };
    const double absolute = mean (1e-7);
    return 10.0 * std::log10 (mean (absolute * 0.1) + 1e-20);
}
float peakOf (const Take& t)
{
    float p = 0.0f;
    for (size_t i = 0; i < t.left.size(); ++i)
        p = std::max (p, std::max (std::fabs (t.left[i]), std::fabs (t.right[i])));
    return p;
}
} // namespace

// The thirteen previews, before any level matching.
static std::vector<Take> previews()
{
    std::vector<Take> takes (13);

    // 1. A folded stack: the Organ stack in Mono, a slow line in C minor; Character swept up and back down, then
    //    Spread opened, so the folds bloom and the stack fans out into its harmonics.
    {
        Take& t = takes[0];
        t.file = "01 Folded Stack", t.preset = "folded-stack", t.seconds = 20.0;
        t.what = "Folded Stack preset, Mono Organ: a held line (C2 G2 Eb2 F2, 4 s each); Character 0.15 to 0.95 and back over 0-12 s, "
                 "then Spread 0.42 to 0.85 over 12-16 s; last note released at 16 s";
        const int line[4] = { 36, 43, 39, 41 };
        for (int i = 0; i < 4; ++i)
            note (t, 4.0 * i, 4.0 * i + 4.02, line[i], 0.8f); // overlapping by 20 ms: legato
        sweep (t, ParamId::character, 0.15f, 0.95f, 0.0, 6.0);
        sweep (t, ParamId::character, 0.95f, 0.35f, 6.0, 12.0);
        sweep (t, ParamId::spread, 0.42f, 0.85f, 12.0, 16.0);
    }
    // 2. A Metal rhythm: sixteenths at 120 BPM from a scripted pattern, accents on the beat, the pitch walking; on
    //    the off-beat eighths of bars 3 and 4, Perc-only hits (the percussion alone through the VCA).
    {
        Take& t = takes[1];
        t.file = "02 Metal Rhythm", t.preset = "metal-rhythm", t.seconds = 10.0;
        t.what = "Metal Rhythm preset (AD): 4 bars of sixteenths at 120 BPM from a 16-step pattern (rests, accents on beats, pitches around "
                 "C2-C3); in bars 3-4 a Perc-only hit on every off-beat eighth; Character 0.3 to 0.7 over bars 1-4; then a 2 s tail";
        const int pitch[16] = { 36, 0, 48, 36, 43, 0, 36, 46, 36, 0, 48, 39, 43, 36, 0, 51 };
        const double step = 60.0 / 120.0 / 4.0;
        for (int bar = 0; bar < 4; ++bar)
            for (int s = 0; s < 16; ++s)
            {
                if (pitch[s] == 0)
                    continue;
                const double on = (bar * 16 + s) * step;
                const float velocity = s % 4 == 0 ? 1.0f : 0.55f + 0.1f * (float) (s % 3);
                note (t, on, on + step * 0.5, pitch[s] + (bar == 2 ? 5 : 0), velocity);
            }
        for (int bar = 2; bar < 4; ++bar)
            for (int e = 0; e < 4; ++e)
            {
                const double when = (bar * 16 + e * 4 + 2) * step;
                t.events.push_back ({ at (when), [] (Engine& en) { en.trigger (Gate::perc, 0.9f, 36.0f); } });
            }
        sweep (t, ParamId::character, 0.3f, 0.7f, 0.0, 8.0);
    }
    // 3. An eight-note chord: Reed Chord, a Cmaj9 voicing of eight notes held, then an Fmaj7#11 of eight, each
    //    rolled in over 80 ms, held 5 s and released.
    {
        Take& t = takes[2];
        t.file = "03 Eight-Note Chord", t.preset = "reed-chord", t.seconds = 15.0;
        t.what = "Reed Chord preset (Chord, AR): eight notes C2 G2 C3 E3 G3 B3 D4 E4 rolled in over 80 ms, held to 5.5 s; then eight notes "
                 "F2 C3 F3 A3 B3 E4 G4 A4 the same way at 6.5 s, held to 12 s; then the release and spring";
        const int a[8] = { 36, 43, 48, 52, 55, 59, 62, 64 }, b[8] = { 41, 48, 53, 57, 59, 64, 67, 69 };
        for (int i = 0; i < 8; ++i)
        {
            note (t, 0.01 * i, 5.5, a[i], 0.7f);
            note (t, 6.5 + 0.01 * i, 12.0, b[i], 0.7f);
        }
    }
    // 4. A spring-fed drone: Spring Drone, the latch taken by A1, retuned to D2 then F1, Spring Return raised, a
    //    Spring Ping, then Release at 20 s and the spring rings out.
    {
        Take& t = takes[3];
        t.file = "04 Spring-Fed Drone", t.preset = "spring-drone", t.seconds = 26.0;
        t.what = "Spring Drone preset (Mono, Env Mode Drone): A1 latches at 0 s (key let go at 1 s), retuned to D2 at 7 s and F1 at 13 s; "
                 "Spring Return 0.55 to 1.0 over 4-16 s; Spring Ping at 17.5 s; the latch released at 20 s; the spring rings out";
        note (t, 0.0, 1.0, 33, 0.85f);
        note (t, 7.0, 7.2, 38, 0.7f);
        note (t, 13.0, 13.2, 29, 0.7f);
        sweep (t, ParamId::springReturn, 0.55f, 1.0f, 4.0, 16.0);
        t.events.push_back ({ at (17.5), [] (Engine& e) { e.springPing(); } });
        t.events.push_back ({ at (20.0), [] (Engine& e) { e.droneRelease(); } });
    }

    // 5. The demo's patch 5: a held Mono stack whose eight partials sit a constant interval apart (measured there:
    //    7.06 semitones), retuned by notes. Metal with no modulation (eight sines) and Spread as that
    //    interval; Drone holds it, each note retunes it.
    {
        Take& t = takes[4];
        t.file = "05 Interval Stack", t.preset = "init", t.seconds = 24.0;
        t.what = "Init + Metal, Mono, Spread 7.06 st, Character 0, Env Mode Drone: F3 latches at 0 s, D3 at 6 s, A2 at 12 s, F3 at 16 s; "
                 "the latch released at 20 s";
        t.values = { { ParamId::model, 4.0f }, { ParamId::spread, 7.06f / spreadIntervalSemitones }, { ParamId::character, 0.0f },
                     { ParamId::envMode, 2.0f }, { ParamId::attack, 0.3f } };
        const int keys[4] = { 53, 50, 45, 53 };
        const double when[4] = { 0.0, 6.0, 12.0, 16.0 };
        for (int i = 0; i < 4; ++i)
            note (t, when[i], when[i] + 0.3, keys[i], 0.8f);
        t.events.push_back ({ at (20.0), [] (Engine& e) { e.droneRelease(); } });
    }
    // 6. The demo's patch 7: a held harmonic stack under a steady tone (measured there: 241.5 Hz, odd harmonics,
    //    about 85 % of the power, unmoved when the stack retunes). The Organ stack in Drone through F1 as a high-pass
    //    at 241.5 Hz and full resonance, sustaining itself; notes retune the stack under it.
    {
        Take& t = takes[5];
        t.file = "06 Stack Under a Filter Tone", t.preset = "init", t.seconds = 26.0;
        t.what = "Init + Organ, Mono, Spread 1.0, Osc Level 0.15, Env Mode Drone, F1 high-pass at 241.5 Hz with Resonance 100 %: C#2 latches "
                 "at 0 s, G#1 at 8 s, B1 at 14 s; the latch released at 20 s";
        t.values = { { ParamId::spread, 1.0f }, { ParamId::character, 0.2f }, { ParamId::oscLevel, 0.15f }, { ParamId::envMode, 2.0f },
                     { ParamId::attack, 0.3f }, { ParamId::f1Mode, 1.0f }, { ParamId::f1Cutoff, cutoffKnob (241.5f) },
                     { ParamId::f1Resonance, 1.0f } };
        const int keys[3] = { 37, 32, 35 };
        const double when[3] = { 0.0, 8.0, 14.0 };
        for (int i = 0; i < 3; ++i)
            note (t, when[i], when[i] + 0.3, keys[i], 0.8f);
        t.events.push_back ({ at (20.0), [] (Engine& e) { e.droneRelease(); } });
    }
    // 7. The demo's patch 9: kick-like hits 0.49 s apart (measured there: the pitch falls from 340-470 Hz to about
    //    45 Hz in 130 ms, the excess over 40 Hz with tau about 40 ms; the level 10 dB down at 150 ms). Perc-only hits
    //    at E1 (the percussion an octave under the key, as Init sets it), every fourth at G1.
    {
        Take& t = takes[6];
        t.file = "07 Kicks", t.preset = "init", t.seconds = 9.0;
        t.what = "Init + Osc Level 0, Perc Level 0.9, Perc Tone 0.1, Perc Decay 0.85 (0.9 s to fall 60 dB), Spring Mix 0.1: 16 Perc-only hits 0.49 s apart at E1, every fourth at G1";
        t.values = { { ParamId::oscLevel, 0.0f }, { ParamId::percLevel, 0.9f }, { ParamId::percTone, 0.1f }, { ParamId::percDecay, 0.85f },
                     { ParamId::springMix, 0.1f } };
        for (int i = 0; i < 16; ++i)
        {
            const float key = i % 4 == 3 ? 43.0f : 40.0f;
            t.events.push_back ({ at (0.05 + 0.49 * i), [key] (Engine& e) { e.trigger (Gate::perc, 0.9f, key); } });
        }
    }

    // 0.3.0. 8. Strings: the Folded Strings preset, a slow line; the folds opened and closed, then Spread fanned out.
    {
        Take& t = takes[7];
        t.file = "08 Folded Strings", t.preset = "folded-strings", t.seconds = 20.0;
        t.what = "Folded Strings preset, Mono Strings (AR, slow attack): a held line (A1 E2 C2 D2, 4 s each, legato); Character 0.45 to 0.9 "
                 "and back to 0.3 over 0-12 s, then Spread 0.25 to 0.7 over 12-16 s; last note released at 16 s";
        const int line[4] = { 33, 40, 36, 38 };
        for (int i = 0; i < 4; ++i)
            note (t, 4.0 * i, 4.0 * i + 4.02, line[i], 0.8f);
        sweep (t, ParamId::character, 0.45f, 0.9f, 0.0, 6.0);
        sweep (t, ParamId::character, 0.9f, 0.3f, 6.0, 12.0);
        sweep (t, ParamId::spread, 0.25f, 0.7f, 12.0, 16.0);
    }
    // 9. Drone (the model) latched in Drone (the mode): triangles a fifth apart; each note moves the filter (L3).
    {
        Take& t = takes[8];
        t.file = "09 Drone Fifths", t.preset = "drone-fifths", t.seconds = 24.0;
        t.what = "Drone Fifths preset (Mono Drone model, Env Mode Drone, Spread a fifth): D2 latches at 0 s, then A1 at 5 s, F2 at 9 s, C2 at "
                 "13 s, D2 at 16 s (each restarting the envelope, which opens F1); Character 0.3 to 0.75 over 4-16 s; the latch released at 19 s";
        const int keys[5] = { 38, 33, 41, 36, 38 };
        const double when[5] = { 0.0, 5.0, 9.0, 13.0, 16.0 };
        for (int i = 0; i < 5; ++i)
            note (t, when[i], when[i] + 0.3, keys[i], 0.75f);
        sweep (t, ParamId::character, 0.3f, 0.75f, 4.0, 16.0);
        t.events.push_back ({ at (19.0), [] (Engine& e) { e.droneRelease(); } });
    }
    // 10. Chip Sequence on the song's clock: swing raised, then Ping-Pong, then sixteenth triplets.
    {
        Take& t = takes[9];
        t.file = "10 Chip Sequence", t.preset = "chip-sequence", t.seconds = 18.0;
        t.song = true;
        t.what = "Chip Sequence preset (Sequence, Chiptune, AD, Quantize Minor Pent, the song at 120 BPM in sixteenths): bars 1-2 as stored "
                 "(Swing 56 %, Chance 90 %); Swing 66 % from bar 3; Direction Ping-Pong from bar 5; Clock Div 1/16T from bar 7; Character "
                 "(PWM depth) 0.55 to 0.95 over bars 1-8; Seq Run off at 16 s and the tail";
        t.events.push_back ({ at (4.0), [] (Engine& e) { e.set (ParamId::swing, 0.66f); } });
        t.events.push_back ({ at (8.0), [] (Engine& e) { e.set (ParamId::direction, 2.0f); } });
        t.events.push_back ({ at (12.0), [] (Engine& e) { e.set (ParamId::clockDiv, 6.0f); } });
        t.events.push_back ({ at (16.0), [] (Engine& e) { e.set (ParamId::seqRun, 0.0f); } });
        sweep (t, ParamId::character, 0.55f, 0.95f, 0.0, 16.0);
    }
    // 11. Grain Cloud: a held note and a fifth over it, the short delay and Spread moving.
    {
        Take& t = takes[10];
        t.file = "11 Grain Cloud", t.preset = "grain-cloud", t.seconds = 20.0;
        t.what = "Grain Cloud preset (Mono Grain, AR, slow attack): E2 held 0-8 s, B2 8-15 s; Character (the short delay) 0.3 to 0.8 over "
                 "0-12 s; Spread 0.08 to 0.25 over 8-15 s; released at 15 s, the spring rings out";
        note (t, 0.0, 8.02, 40, 0.8f);
        note (t, 8.0, 15.0, 47, 0.8f);
        sweep (t, ParamId::character, 0.3f, 0.8f, 0.0, 12.0);
        sweep (t, ParamId::spread, 0.08f, 0.25f, 8.0, 15.0);
    }
    // 12. Metal Steps on the song's clock: Perc-only hits, Both on the accents, Chance thinning a few.
    {
        Take& t = takes[11];
        t.file = "12 Metal Steps", t.preset = "metal-steps", t.seconds = 18.0;
        t.song = true;
        t.what = "Metal Steps preset (Sequence, Metal, AD, the song at 120 BPM in sixteenths, Swing 60 %, Chance 85 %): steps 1, 4 and 6 "
                 "Perc only, 3 and 8 Both, 5 Voice, 2 and 7 Rest; Character 0.4 to 0.75 over bars 1-8; Clock Div 1/32 in bars 7-8; Seq "
                 "Run off at 16 s and the tail";
        sweep (t, ParamId::character, 0.4f, 0.75f, 0.0, 16.0);
        t.events.push_back ({ at (12.0), [] (Engine& e) { e.set (ParamId::clockDiv, 7.0f); } });
        t.events.push_back ({ at (16.0), [] (Engine& e) { e.set (ParamId::seqRun, 0.0f); } });
    }
    // 13. A sequence over a Drone latch (L3 with the sequencer): the first step latches, each step moves the pitch and
    //     restarts the envelope, which opens F1; the level holds.
    {
        Take& t = takes[12];
        t.file = "13 Sequence Over a Drone", t.preset = "init", t.seconds = 20.0;
        t.song = true;
        t.what = "Init + Reed, Sequence, Env Mode Drone, Env to F1 60 %, F1 Cutoff 0.35, Resonance 0.45, Spring Mix 0.35, the song at 120 "
                 "BPM in eighths, the eight Init steps (C D E F G A B C): the first step latches the drone, each step retunes it and opens "
                 "F1; Clock Div 1/16 from bar 5; Seq Run off at 16 s (the latch holds); the latch released at 18 s";
        t.values = { { ParamId::model, 3.0f }, { ParamId::playMode, 2.0f }, { ParamId::envMode, 2.0f }, { ParamId::envToF1, 0.6f },
                     { ParamId::f1Cutoff, 0.35f }, { ParamId::f1Resonance, 0.45f }, { ParamId::decayRelease, 0.35f },
                     { ParamId::springMix, 0.35f }, { ParamId::clockDiv, 3.0f }, { ParamId::seqRun, 1.0f } };
        t.events.push_back ({ at (8.0), [] (Engine& e) { e.set (ParamId::clockDiv, 5.0f); } });
        t.events.push_back ({ at (16.0), [] (Engine& e) { e.set (ParamId::seqRun, 0.0f); } });
        t.events.push_back ({ at (18.0), [] (Engine& e) { e.droneRelease(); } });
    }
    return takes;
}

// The checks for the ear (`render --ear OUTDIR`): the levels the matched previews hide, for the choices the README
// leaves to the ear ("Levels", "Deliberate choices"). Each file plays its parts one after another, each from a fresh
// engine, and the whole file takes one gain (its loudest peak at -1 dBFS), so the levels between its parts are the
// plug-in's own. The levels reported are the plug-in's output, before that gain: the RMS of the left channel over the
// windows given (as tests/unit.cpp measures them), or a take's gated loudness.
struct Part
{
    Take take;
    std::string label;
    std::function<std::string (const Take&)> report;
};

static double rmsDb (const Take& t, double from, double to)
{
    const size_t a = (size_t) at (from), b = std::min (t.left.size(), (size_t) at (to));
    double s = 0.0;
    for (size_t i = a; i < b; ++i)
        s += (double) t.left[i] * t.left[i];
    return 10.0 * std::log10 (s / (double) std::max<size_t> (1, b - a) + 1e-24);
}

static std::string formatted (const char* pattern, ...) __attribute__ ((format (printf, 1, 2)));
static std::string formatted (const char* pattern, ...)
{
    char text[512];
    va_list args;
    va_start (args, pattern);
    std::vsnprintf (text, sizeof text, pattern, args);
    va_end (args);
    return text;
}

static bool writeReel (const std::string& dir, const std::string& file, std::vector<Part>& parts)
{
    const double gap = 0.75;
    std::vector<float> left, right;
    std::string cues;
    for (auto& p : parts)
    {
        play (p.take);
        const double start = (double) left.size() / rate;
        cues += formatted ("  %d:%04.1f  %s%s\n", (int) (start / 60.0), std::fmod (start, 60.0), p.label.c_str(),
                        p.report ? ("; " + p.report (p.take)).c_str() : "");
        left.insert (left.end(), p.take.left.begin(), p.take.left.end());
        right.insert (right.end(), p.take.right.begin(), p.take.right.end());
        left.resize (left.size() + (size_t) at (gap), 0.0f), right.resize (right.size() + (size_t) at (gap), 0.0f);
    }
    float peak = 0.0f;
    for (size_t i = 0; i < left.size(); ++i)
        peak = std::max (peak, std::max (std::fabs (left[i]), std::fabs (right[i])));
    const float gain = (float) std::pow (10.0, -1.0 / 20.0) / peak;
    for (size_t i = 0; i < left.size(); ++i)
        left[i] *= gain, right[i] *= gain;
    std::printf ("%s (%.1f s): peak %.1f dBFS as played, gain %+.1f dB\n%s", file.c_str(), (double) left.size() / rate,
                 20.0 * std::log10 (peak), 20.0 * std::log10 (gain), cues.c_str());
    return writeWav ((dir + "/" + file + ".wav").c_str(), left, right, (int) rate);
}

static int writeEarChecks (const std::string& dir)
{
    auto init = [] (double seconds, std::vector<std::pair<uint32_t, float>> values) {
        Take t;
        t.preset = "init", t.seconds = seconds, t.values = std::move (values);
        return t;
    };
    std::vector<Part> parts;
    bool ok = true;

    // 1. The previews as the plug-in plays them, back to back at one gain: how far apart the presets sit (12 LU), Chip
    //    Sequence at its raised Output (0.85), Metal Rhythm's hits over its loudness.
    for (auto& t : previews())
    {
        const std::string name = t.file;
        parts.push_back ({ std::move (t), name, [] (const Take& t) { return formatted ("%.1f dB gated", gatedLoudnessDb (t)); } });
    }
    ok &= writeReel (dir, "1 Presets as played", parts);

    // 2. Each model at Init in Mono (a held C3) and then in Chord (eight notes C3 to C5), spring off: Strings' quiet
    //    Mono, and how much louder Chord plays than Mono.
    parts.clear();
    const int chord[8] = { 48, 52, 55, 59, 62, 65, 69, 72 };
    for (int m = 0; m < 8; ++m)
        for (int c = 0; c < 2; ++c)
        {
            Take t = init (3.5, { { ParamId::model, (float) m }, { ParamId::springMix, 0.0f }, { ParamId::playMode, (float) c } });
            for (int k = 0; k < (c ? 8 : 1); ++k)
                note (t, 0.0, 2.5, chord[k], 0.8f);
            parts.push_back ({ std::move (t), formatted ("%s, %s", modelChoices[m], c ? "Chord (C3 E3 G3 B3 D4 F4 A4 C5)" : "Mono (C3)"),
                               [] (const Take& t) { return formatted ("%.1f dBFS (0.5-1.5 s)", rmsDb (t, 0.5, 1.5)); } });
        }
    ok &= writeReel (dir, "2 Mono and Chord, each model", parts);

    // 3. Each model in Mono at Spread 0, spring off, a held C3: Character from 0 to 1 over 1-7 s. How level follows
    //    Character, model by model (the README's "Levels": no single trim levels them).
    parts.clear();
    for (int m = 0; m < 8; ++m)
    {
        Take t = init (9.0, { { ParamId::model, (float) m }, { ParamId::spread, 0.0f }, { ParamId::character, 0.0f }, { ParamId::springMix, 0.0f } });
        note (t, 0.0, 8.0, 48, 0.8f);
        sweep (t, ParamId::character, 0.0f, 1.0f, 1.0, 7.0);
        parts.push_back ({ std::move (t), formatted ("%s, Character 0 to 1 over 1-7 s", modelChoices[m]), [] (const Take& t) {
                              return formatted ("%.1f dBFS at 0, %.1f at 0.5, %.1f at 1", rmsDb (t, 0.5, 1.0), rmsDb (t, 3.75, 4.25), rmsDb (t, 7.25, 8.0));
                          } });
    }
    ok &= writeReel (dir, "3 Character and level", parts);

    // 4. A runaway Return with three springs: Init's held C3 latched in Drone, Return 0 for 4 s, raised to 100 % over
    //    4-6 s and held there to 14 s, then the latch released. A wetter, longer spring runs away louder (the README's
    //    "Deliberate choices").
    parts.clear();
    const float springs[3][2] = { { 0.2f, 0.4f }, { 0.5f, 0.5f }, { 0.5f, 1.0f } };
    for (const auto& s : springs)
    {
        Take t = init (18.0, { { ParamId::envMode, 2.0f }, { ParamId::springMix, s[0] }, { ParamId::springDecay, s[1] } });
        note (t, 0.0, 0.3, 48, 1.0f);
        sweep (t, ParamId::springReturn, 0.0f, 1.0f, 4.0, 6.0);
        t.events.push_back ({ at (14.0), [] (Engine& e) { e.droneRelease(); } });
        parts.push_back ({ std::move (t),
                           formatted ("Spring Mix %.0f %%, Decay %.1f s%s: Return 0 to 100 %% over 4-6 s, the latch released at 14 s", 100.0 * s[0],
                                   (double) timeOf (springDecayRange, s[1]), &s == &springs[0] ? " (Init's spring)" : ""),
                           [] (const Take& t) {
                               const double alone = rmsDb (t, 2.0, 4.0), loop = rmsDb (t, 12.0, 14.0);
                               return formatted ("%.1f dBFS at Return 0 (2-4 s), %.1f at 100 %% (12-14 s): %+.1f dB", alone, loop, loop - alone);
                           } });
    }
    ok &= writeReel (dir, "4 Spring runaway", parts);
    return ok ? 0 : 1;
}

int main (int argc, char** argv)
{
    const bool ear = argc > 1 && std::string (argv[1]) == "--ear";
    const std::string dir = argc > 1 + ear ? argv[1 + ear] : ear ? "build/ear" : "build/previews";
    if (ear)
        return writeEarChecks (dir);
    std::vector<Take> takes = previews();
    for (auto& t : takes)
        play (t);
    // The loudest level all of them reach with their peaks at -1 dBFS or under; -16 dB gated at most.
    double target = -16.0;
    for (const auto& t : takes)
    {
        const double headroom = -1.0 - 20.0 * std::log10 (peakOf (t) + 1e-20);
        target = std::min (target, gatedLoudnessDb (t) + headroom);
    }
    std::printf ("target gated loudness %.1f dB (peaks at or under -1 dBFS)\n", target);
    for (auto& t : takes)
    {
        const double before = gatedLoudnessDb (t), peakBefore = peakOf (t);
        const float gain = (float) std::pow (10.0, (target - before) / 20.0);
        for (size_t i = 0; i < t.left.size(); ++i)
            t.left[i] *= gain, t.right[i] *= gain;
        std::printf ("%s: as played %.1f dB gated, peak %.1f dBFS; gain %+.1f dB; now %.1f dB, peak %.1f dBFS\n", t.file.c_str(), before,
                     20.0 * std::log10 (peakBefore + 1e-20), 20.0 * std::log10 (gain), gatedLoudnessDb (t), 20.0 * std::log10 (peakOf (t) + 1e-20));
        std::printf ("  %s\n", t.what.c_str());
        if (! writeWav ((dir + "/" + t.file + ".wav").c_str(), t.left, t.right, (int) rate))
        {
            std::printf ("could not write %s\n", t.file.c_str());
            return 1;
        }
    }
    return 0;
}
