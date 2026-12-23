// Echelon's sound quality, measured (nothing here is judged by ear): aliasing, the top of the band, clicks, zipper noise
// and DC.
//   quality            every table
//   quality alias      one table: alias | top | style | clicks | zipper | dc ("quality alias 'Drone Reed'": those models only)
//   quality check      the limits make test holds the fixes to (below)
// Aliasing: each patch is played at 48 kHz and again at 192 kHz, a reference whose own aliasing lands far above the
// audible band. Both are measured over the same span of a held note with the same bin width (0.73 Hz), and what the
// 48 kHz spectrum holds over 20 Hz-20 kHz that the reference does not (a bin more than 10 dB over the reference's
// loudest bin within two either side) is aliasing: its share of the band's power, in dB, all of it and the part under
// 6 kHz (where an inharmonic tone is hardest to miss).
// The top of the band: the same two plays, with F1 a high pass at its lowest (out of the way: as a low pass at 20 kHz
// it would itself let more through at 48 kHz, where the top of the band lies nearer its cutoff once warped), and the
// harmonics' power over 10-18 kHz as a share of theirs over 20 Hz-20 kHz, the 48 kHz play's against the reference's, in
// dB: under 0 the play takes off the top, over 0 it adds there (aliasing that lands by the harmonics counts too). F2's
// low pass at 20 kHz is still in the path, and may give the 48 kHz play a few tenths of a dB more there.
// Clicks and zipper noise: a pure sine voice (Organ, Character 0, Spread 0, the spring off) has nothing over 4 kHz, so a
// high pass there (8th-order Butterworth) shows what an event or a stepped knob adds: its peak in dB under the note's
// own peak. DC: the mean of a held note against its RMS.
#include "engine.h"
#include "presets.h"

#include <algorithm>
#include <complex>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

using namespace echelon;

namespace
{
struct Event
{
    double at;
    std::function<void (Engine&)> act;
};

// Plays a fresh engine at `rate` (Init, the values on top, settled) for `seconds`, events at exact frames; the left channel.
std::vector<float> play (double rate, const std::vector<std::pair<uint32_t, float>>& values, std::vector<Event> events, double seconds)
{
    Engine e;
    e.prepare (rate, 128);
    for (const auto& [id, v] : values)
        e.set (id, v);
    e.recalled();
    e.settle();
    std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.at < b.at; });
    const uint64_t frames = (uint64_t) std::llround (seconds * rate);
    std::vector<float> left (frames), right (frames);
    size_t next = 0;
    for (uint64_t f = 0; f < frames;)
    {
        while (next < events.size() && (uint64_t) std::llround (events[next].at * rate) <= f)
            events[next++].act (e);
        uint64_t end = std::min<uint64_t> (frames, f + 128);
        if (next < events.size())
            end = std::min (end, (uint64_t) std::llround (events[next].at * rate));
        e.render (left.data() + f, right.data() + f, (uint32_t) (end - f));
        f = end;
    }
    return left;
}

void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -2.0 * M_PI / (double) len;
        for (size_t i = 0; i < n; i += len)
            for (size_t k = 0; k < len / 2; ++k)
            {
                const std::complex<double> w = std::polar (1.0, ang * (double) k);
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v, a[i + k + len / 2] = u - v;
            }
    }
}

// The power spectrum of n samples from `from` (a Hann window), bins 0..n/2.
std::vector<double> spectrum (const std::vector<float>& x, size_t from, size_t n)
{
    std::vector<std::complex<double>> a (n);
    for (size_t i = 0; i < n; ++i)
        a[i] = (double) x[from + i] * (0.5 - 0.5 * std::cos (2.0 * M_PI * (double) i / (double) n));
    fft (a);
    std::vector<double> p (n / 2 + 1);
    for (size_t k = 0; k <= n / 2; ++k)
        p[k] = std::norm (a[k]);
    return p;
}

struct Alias
{
    double all, low, peakDb;
};

Alias aliasing (const std::vector<std::pair<uint32_t, float>>& values, int key)
{
    const double settle = 1.0;
    const size_t n48 = 65536, n192 = 262144;
    auto at48 = play (48000.0, values, { { 0.0, [key] (Engine& e) { e.noteOn (key, 0.8f); } } }, settle + 1.5);
    auto at192 = play (192000.0, values, { { 0.0, [key] (Engine& e) { e.noteOn (key, 0.8f); } } }, settle + 1.5);
    const auto p = spectrum (at48, (size_t) (settle * 48000.0), n48), r = spectrum (at192, (size_t) (settle * 192000.0), n192);
    // The 192 kHz spectrum's power is 16 times the 48 kHz one's for the same tone (4 times the samples, squared).
    const double binHz = 48000.0 / (double) n48;
    double total = 0.0, alias = 0.0, low = 0.0;
    for (size_t k = (size_t) (20.0 / binHz); k <= (size_t) (20000.0 / binHz); ++k)
    {
        double ref = 0.0;
        for (size_t j = k - 2; j <= k + 2; ++j)
            ref = std::max (ref, r[j] / 16.0);
        total += p[k];
        if (p[k] > 10.0 * ref)
        {
            alias += p[k] - ref;
            if ((double) k * binHz < 6000.0)
                low += p[k] - ref;
        }
    }
    float peak = 0.0f;
    for (float v : at48)
        peak = std::max (peak, std::fabs (v));
    auto db = [] (double v) { return 10.0 * std::log10 (v + 1e-30); };
    return { db (alias / total), db (low / total), 20.0 * std::log10 (peak + 1e-30) };
}

// The top of the band against the reference (above), in dB; NaN where the reference has nothing there.
double topEndDb (std::vector<std::pair<uint32_t, float>> values, int key)
{
    values.push_back ({ ParamId::f1Mode, 1.0f }), values.push_back ({ ParamId::f1Cutoff, 0.0f });
    const double settle = 1.0;
    const size_t n48 = 65536, n192 = 262144;
    const auto note = [key] (Engine& e) { e.noteOn (key, 0.8f); };
    const auto p = spectrum (play (48000.0, values, { { 0.0, note } }, settle + 1.5), (size_t) (settle * 48000.0), n48);
    const auto r = spectrum (play (192000.0, values, { { 0.0, note } }, settle + 1.5), (size_t) (settle * 192000.0), n192);
    const double f0 = 440.0 * std::exp2 ((key - 69) / 12.0), binHz = 48000.0 / (double) n48; // both spectra's bin width
    auto share = [&] (const std::vector<double>& s) {
        double top = 0.0, all = 0.0;
        for (int h = 1; h * f0 < 20000.0; ++h)
        {
            const size_t k = (size_t) std::lround (h * f0 / binHz);
            double sum = 0.0;
            for (size_t j = k - 3; j <= k + 3; ++j)
                sum += s[j];
            all += sum;
            if (h * f0 >= 10000.0 && h * f0 < 18000.0)
                top += sum;
        }
        return 10.0 * std::log10 ((top + 1e-30) / (all + 1e-30));
    };
    const double reference = share (r);
    return reference < -100.0 ? std::nan ("") : share (p) - reference;
}

// An 8th-order Butterworth high pass at `hz` (four biquads), applied in place.
void highPass (std::vector<float>& x, double rate, double hz)
{
    const double q[4] = { 0.50979558, 0.60134489, 0.89997622, 2.56291545 };
    for (double qq : q)
    {
        const double w = 2.0 * M_PI * hz / rate, c = std::cos (w), al = std::sin (w) / (2.0 * qq);
        const double b0 = (1 + c) / 2, b1 = -(1 + c), b2 = (1 + c) / 2, a0 = 1 + al, a1 = -2 * c, a2 = 1 - al;
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        for (float& v : x)
        {
            const double y = (b0 * v + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2) / a0;
            x2 = x1, x1 = v, y2 = y1, y1 = y, v = (float) y;
        }
    }
}

const std::vector<std::pair<uint32_t, float>> sineVoice = { { ParamId::character, 0.0f }, { ParamId::spread, 0.0f }, { ParamId::springMix, 0.0f } };

// The high-passed peak in [from, to) seconds, in dB under the unfiltered peak in [0.2, 0.45) s (the note sounding).
double hfPeakDb (const std::vector<float>& x, double from, double to)
{
    std::vector<float> h = x;
    highPass (h, 48000.0, 4000.0);
    float note = 0.0f, hf = 0.0f;
    for (size_t i = (size_t) (0.2 * 48000.0); i < (size_t) (0.45 * 48000.0); ++i)
        note = std::max (note, std::fabs (x[i]));
    for (size_t i = (size_t) (from * 48000.0); i < std::min (x.size(), (size_t) (to * 48000.0)); ++i)
        hf = std::max (hf, std::fabs (h[i]));
    return 20.0 * std::log10 ((hf + 1e-30f) / (note + 1e-30f));
}

void aliasTable (const std::string& only)
{
    std::printf ("ALIASING (dB of the 20 Hz-20 kHz power; 'low' is the part under 6 kHz)\n");
    std::printf ("%-9s %-6s %-5s %5s %8s %8s %8s\n", "model", "spread", "char", "key", "all", "low", "peak");
    for (int m = 0; m < 8; ++m)
        for (float spread : { 0.0f, 1.0f })
            for (float c : { 0.0f, 0.5f, 1.0f })
                for (int key : { 48, 72, 96 })
                {
                    if (! only.empty() && only.find (modelChoices[m]) == std::string::npos)
                        continue;
                    const Alias a = aliasing ({ { ParamId::model, (float) m }, { ParamId::spread, spread }, { ParamId::character, c },
                                                { ParamId::springMix, 0.0f } },
                                              key);
                    std::printf ("%-9s %-6.2f %-5.2f %5d %8.1f %8.1f %8.1f\n", modelChoices[m], spread, c, key, a.all, a.low, a.peakDb);
                }
}

// The folder's models (Organ with its slots on the harmonics) at each Character and key.
void topTable()
{
    std::printf ("TOP OF THE BAND (harmonics over 10-18 kHz, dB against the 192 kHz reference: under 0 darker, over 0 brighter)\n");
    std::printf ("%-9s %-6s %-5s %5s %8s\n", "model", "spread", "char", "key", "top");
    for (int m : { 0, 1, 2 })
        for (float c : { 0.0f, 0.5f, 1.0f })
            for (int key : { 48, 72, 96 })
            {
                const float spread = m == 0 ? 1.0f : 0.0f;
                const double d = topEndDb ({ { ParamId::model, (float) m }, { ParamId::spread, spread }, { ParamId::character, c },
                                             { ParamId::springMix, 0.0f } },
                                           key);
                if (std::isnan (d))
                    std::printf ("%-9s %-6.2f %-5.2f %5d %8s\n", modelChoices[m], spread, c, key, "none");
                else
                    std::printf ("%-9s %-6.2f %-5.2f %5d %8.1f\n", modelChoices[m], spread, c, key, d);
            }
}

// 0.4.8: Filter Style's saturation where its ceiling bites (engine.h, kneeAt): F1 at Resonance 60 %, Spread and
// Character 50 %, each style and Hot with all of Filter Drive.
struct StyleCase
{
    const char* name;
    int model, key;
    float cutoff;
};

const StyleCase styleCases[] = {
    { "Chiptune C3, F1 1.8 kHz", 5, 48, 0.65f },
    { "Organ C3, F1 2.5 kHz", 0, 48, 0.7f },
    { "Strings C5, F1 3.6 kHz", 1, 72, 0.75f },
    { "Chiptune C7, F1 3.6 kHz", 5, 96, 0.75f },
    { "Organ C5, F1 5 kHz", 0, 72, 0.8f },
};

Alias styleAliasing (const StyleCase& c, float style, float drive)
{
    return aliasing ({ { ParamId::model, (float) c.model }, { ParamId::spread, 0.5f }, { ParamId::character, 0.5f }, { ParamId::springMix, 0.0f },
                       { ParamId::f1Cutoff, c.cutoff }, { ParamId::f1Resonance, 0.6f }, { ParamId::filterStyle, style }, { ParamId::filterDrive, drive } },
                     c.key);
}

void styleTable()
{
    std::printf ("FILTER STYLE ALIASING (dB of the 20 Hz-20 kHz power; F1 Resonance 0.6, Spread and Character 0.5)\n");
    std::printf ("%-26s %8s %8s %8s %8s\n", "case", "Digital", "Analog", "Hot", "Hot D1");
    for (const auto& c : styleCases)
        std::printf ("%-26s %8.1f %8.1f %8.1f %8.1f\n", c.name, styleAliasing (c, 0.0f, 0.0f).all, styleAliasing (c, 1.0f, 0.0f).all,
                     styleAliasing (c, 2.0f, 0.0f).all, styleAliasing (c, 2.0f, 1.0f).all);
}

struct Case
{
    const char* name;
    std::vector<std::pair<uint32_t, float>> extra;
    std::vector<Event> events;
};

std::vector<Case> clickCases()
{
    auto on = [] (double t, int k) { return Event { t, [k] (Engine& e) { e.noteOn (k, 0.8f); } }; };
    auto off = [] (double t, int k) { return Event { t, [k] (Engine& e) { e.noteOff (k); } }; };
    auto set = [] (double t, uint32_t id, float v) { return Event { t, [id, v] (Engine& e) { e.set (id, v); } }; };
    std::vector<Case> cases = {
        { "baseline (held, nothing happens)", {}, { on (0.0, 48) } },
        { "note on from silence, Attack 0", { { ParamId::attack, 0.0f } }, { on (0.5, 48) } },
        { "note off, Release 0", { { ParamId::decayRelease, 0.0f } }, { on (0.0, 48), off (0.5, 48) } },
        { "Mono: a second key (legato)", {}, { on (0.0, 48), on (0.5, 55) } },
        { "Mono: retrigger 5 ms later, Attack 0", { { ParamId::attack, 0.0f } }, { on (0.0, 48), off (0.495, 48), on (0.5, 48) } },
        { "Chord: a 9th note steals a slot", { { ParamId::playMode, 1.0f } },
          { on (0.0, 48), on (0.0, 52), on (0.0, 55), on (0.0, 59), on (0.0, 62), on (0.0, 65), on (0.0, 69), on (0.0, 72), on (0.5, 76) } },
        { "choke (CC 120)", {}, { on (0.0, 48), Event { 0.5, [] (Engine& e) { e.midi (0xb0, 120, 0); } } } },
        { "  (Reed held from the start: its own highs)", { { ParamId::model, 3.0f } }, { on (0.0, 48) } },
        { "Model Organ to Reed while held", {}, { on (0.0, 48), set (0.5, ParamId::model, 3.0f) } },
        { "  (Metal held from the start: its own highs)", { { ParamId::model, 4.0f } }, { on (0.0, 48) } },
        { "Model Organ to Metal while held", {}, { on (0.0, 48), set (0.5, ParamId::model, 4.0f) } },
        { "  (Grain held from the start: its own highs)", { { ParamId::model, 6.0f } }, { on (0.0, 48) } },
        { "Model Organ to Grain while held", {}, { on (0.0, 48), set (0.5, ParamId::model, 6.0f) } },
        { "Play Mode Mono to Chord while held", {}, { on (0.0, 48), set (0.5, ParamId::playMode, 1.0f) } },
        { "A state loaded again while held (the same values)", {},
          { on (0.0, 48), Event { 0.5, [] (Engine& e) { e.recalled(), e.settle(); } } } },
        { "Play Mode Mono to Chord while held, a chord with it", {},
          { on (0.0, 48), set (0.5, ParamId::playMode, 1.0f), on (0.5, 48), on (0.5, 52), on (0.5, 55) } },
        { "Key plates latched while a Mono note is held", {},
          { on (0.0, 48), Event { 0.5, [] (Engine& e) { e.keyPress (0), e.keyPress (2), e.keyPress (4); } } } },
        { "Env Mode AR to AD while held", {}, { on (0.0, 48), set (0.5, ParamId::envMode, 0.0f) } },
        { "Env Mode AR to Drone while held", {}, { on (0.0, 48), set (0.5, ParamId::envMode, 2.0f) } },
        { "Spread 0 to 1 at once", {}, { on (0.0, 48), set (0.5, ParamId::spread, 1.0f) } },
        { "Tune +12 at once", {}, { on (0.0, 48), set (0.5, ParamId::tune, 12.0f) } },
        { "F1 Cutoff 1 to 0.3 at once", {}, { on (0.0, 48), set (0.5, ParamId::f1Cutoff, 0.3f) } },
        { "F1 Cutoff 0.5 to 0.8 at once, Res 0.6", { { ParamId::f1Cutoff, 0.5f }, { ParamId::f1Resonance, 0.6f } },
          { on (0.0, 48), set (0.5, ParamId::f1Cutoff, 0.8f) } },
        { "F1 Low to High pass at once", { { ParamId::f1Cutoff, 0.3f } }, { on (0.0, 48), set (0.5, ParamId::f1Mode, 1.0f) } },
        { "Osc Level 0.7 to 0 at once", {}, { on (0.0, 48), set (0.5, ParamId::oscLevel, 0.0f) } },
        { "Output 0.7 to 0.2 at once", {}, { on (0.0, 48), set (0.5, ParamId::output, 0.2f) } },
        { "  (Mixer Drive 1 from the start: its own highs)", { { ParamId::mixerDrive, 1.0f } }, { on (0.0, 48) } },
        { "Mixer Drive 0 to 1 at once", {}, { on (0.0, 48), set (0.5, ParamId::mixerDrive, 1.0f) } },
        // 0.4.8: Filter Style's row on a saw (Strings) through a resonant F1.
        { "  (Strings, F1 630 Hz Res 0.7, Hot Drive 1 from the start: its own highs)",
          { { ParamId::model, 1.0f }, { ParamId::f1Cutoff, 0.5f }, { ParamId::f1Resonance, 0.7f }, { ParamId::filterStyle, 2.0f }, { ParamId::filterDrive, 1.0f } },
          { on (0.0, 48) } },
        { "Filter Style Digital to Hot at once, Strings, Res 0.7", { { ParamId::model, 1.0f }, { ParamId::f1Cutoff, 0.5f }, { ParamId::f1Resonance, 0.7f } },
          { on (0.0, 48), set (0.5, ParamId::filterStyle, 2.0f) } },
        { "Filter Drive 0 to 1 at once, Hot, Strings, Res 0.7",
          { { ParamId::model, 1.0f }, { ParamId::f1Cutoff, 0.5f }, { ParamId::f1Resonance, 0.7f }, { ParamId::filterStyle, 2.0f } },
          { on (0.0, 48), set (0.5, ParamId::filterDrive, 1.0f) } },
        { "Reso Comp 0 to 1 at once, Res 0.8", { { ParamId::f1Cutoff, 0.5f }, { ParamId::f1Resonance, 0.8f } },
          { on (0.0, 48), set (0.5, ParamId::resoComp, 1.0f) } },
        { "Reso Comp 1 to 0 at once, Res 0.8", { { ParamId::f1Cutoff, 0.5f }, { ParamId::f1Resonance, 0.8f }, { ParamId::resoComp, 1.0f } },
          { on (0.0, 48), set (0.5, ParamId::resoComp, 0.0f) } },
        // 0.4.13: Character, the panel's up and down. In Grain and Noise it is the short delay's time and mix; elsewhere the
        // fold, the FM or the pulse width depth, whose own highs a note at the value it reaches shows beside it.
        { "  (Grain, Character 1 from the start: its own highs)", { { ParamId::model, 6.0f }, { ParamId::character, 1.0f } }, { on (0.0, 48) } },
        { "Character 0 to 1 at once, Grain", { { ParamId::model, 6.0f } }, { on (0.0, 48), set (0.5, ParamId::character, 1.0f) } },
        { "Character 1 to 0 at once, Grain", { { ParamId::model, 6.0f }, { ParamId::character, 1.0f } },
          { on (0.0, 48), set (0.5, ParamId::character, 0.0f) } },
        { "Character 0.3 to 0.9 at once, Grain", { { ParamId::model, 6.0f }, { ParamId::character, 0.3f } },
          { on (0.0, 48), set (0.5, ParamId::character, 0.9f) } },
        { "Character to 0.9 after a rest, with a note, Grain", { { ParamId::model, 6.0f } }, { on (0.0, 48), off (0.1, 48), set (0.5, ParamId::character, 0.9f), on (0.5, 48) } },
        { "  (Noise, Character 1 from the start: its own highs)", { { ParamId::model, 7.0f }, { ParamId::character, 1.0f } }, { on (0.0, 48) } },
        { "Character 0 to 1 at once, Noise", { { ParamId::model, 7.0f } }, { on (0.0, 48), set (0.5, ParamId::character, 1.0f) } },
        { "  (Organ, Character 1 from the start: its own highs)", { { ParamId::character, 1.0f } }, { on (0.0, 48) } },
        { "Character 0 to 1 at once, Organ", {}, { on (0.0, 48), set (0.5, ParamId::character, 1.0f) } },
        { "Character 1 to 0 at once, Organ", { { ParamId::character, 1.0f } }, { on (0.0, 48), set (0.5, ParamId::character, 0.0f) } },
        { "  (Organ, Character 0.3 from the start: its own highs)", { { ParamId::character, 0.3f } }, { on (0.0, 48) } },
        { "Character 0 to 0.3 at once, Organ", {}, { on (0.0, 48), set (0.5, ParamId::character, 0.3f) } },
        { "  (Metal, Character 1 from the start: its own highs)", { { ParamId::model, 4.0f }, { ParamId::character, 1.0f } }, { on (0.0, 48) } },
        { "Character 0 to 1 at once, Metal", { { ParamId::model, 4.0f } }, { on (0.0, 48), set (0.5, ParamId::character, 1.0f) } },
        { "Character 0 to 0.3 at once, Metal", { { ParamId::model, 4.0f } }, { on (0.0, 48), set (0.5, ParamId::character, 0.3f) } },
        { "  (Chiptune, Character 1 from the start: its own highs)", { { ParamId::model, 5.0f }, { ParamId::character, 1.0f } }, { on (0.0, 48) } },
        { "Character 0 to 1 at once, Chiptune", { { ParamId::model, 5.0f } }, { on (0.0, 48), set (0.5, ParamId::character, 1.0f) } },
    };
    for (auto& c : cases)
        if (std::string (c.name).find ("from silence") != std::string::npos)
            c.events.push_back (on (0.2, 48)), c.events.push_back (off (0.45, 48)); // a note to measure the level by
    return cases;
}

double clickDb (const Case& c)
{
    auto values = sineVoice;
    values.insert (values.end(), c.extra.begin(), c.extra.end());
    return hfPeakDb (play (48000.0, values, c.events, 1.0), 0.5, 0.56);
}

void clickTable()
{
    std::printf ("CLICKS (peak over 4 kHz in the window after the event, dB under the note's peak; the sine voice, C3)\n");
    for (const auto& c : clickCases())
        std::printf ("  %-48s %7.1f dB\n", c.name, clickDb (c));
}

struct Sweep
{
    const char* name;
    uint32_t id;
    float from, to;
    std::vector<std::pair<uint32_t, float>> extra;
};

std::vector<Sweep> zipperSweeps()
{
    return {
        { "none (held)", ParamId::oscLevel, 0.7f, 0.7f, {} },
        { "F1 Cutoff 1 to 0.2", ParamId::f1Cutoff, 1.0f, 0.2f, {} },
        { "F1 Cutoff 0.2 to 0.8, Res 0.6", ParamId::f1Cutoff, 0.2f, 0.8f, { { ParamId::f1Resonance, 0.6f } } },
        { "F1 Cutoff 0.2 to 0.55, Res 0.6 (peak < 1 kHz)", ParamId::f1Cutoff, 0.2f, 0.55f, { { ParamId::f1Resonance, 0.6f } } },
        { "F2 Cutoff 1 to 0.2", ParamId::f2Cutoff, 1.0f, 0.2f, {} },
        { "F1 Resonance 0 to 0.8, Cutoff 0.4", ParamId::f1Resonance, 0.0f, 0.8f, { { ParamId::f1Cutoff, 0.4f } } },
        { "Osc Level 0.7 to 0", ParamId::oscLevel, 0.7f, 0.0f, {} },
        { "Output 0.7 to 0.1", ParamId::output, 0.7f, 0.1f, {} },
        { "Mixer Drive 0 to 1", ParamId::mixerDrive, 0.0f, 1.0f, {} },
        { "Tune 0 to +12", ParamId::tune, 0.0f, 12.0f, {} },
        { "Spread 0 to 0.15", ParamId::spread, 0.0f, 0.15f, {} },
        { "Spring Mix 0 to 1 (Return 0)", ParamId::springMix, 0.0f, 1.0f, {} },
        { "Key Track 0 to 1, F1 0.4", ParamId::keyTrack, 0.0f, 1.0f, { { ParamId::f1Cutoff, 0.4f } } },
        { "Filter Drive 0 to 1, Hot, F1 0.5 Res 0.7", ParamId::filterDrive, 0.0f, 1.0f,
          { { ParamId::filterStyle, 2.0f }, { ParamId::f1Cutoff, 0.5f }, { ParamId::f1Resonance, 0.7f } } },
        { "Reso Comp 0 to 1, F1 0.5 Res 0.8", ParamId::resoComp, 0.0f, 1.0f, { { ParamId::f1Cutoff, 0.5f }, { ParamId::f1Resonance, 0.8f } } },
        // 0.4.13. The smooth reference steps the short delay once a tick too, so for Grain the stepped figure itself is what
        // counts (the check below holds it), not the excess.
        { "Character 0 to 0.25, Grain", ParamId::character, 0.0f, 0.25f, { { ParamId::model, 6.0f } } },
        { "Character 0 to 1, Grain", ParamId::character, 0.0f, 1.0f, { { ParamId::model, 6.0f } } },
        { "Character 0.3 to 0.9, Grain", ParamId::character, 0.3f, 0.9f, { { ParamId::model, 6.0f } } },
        { "Character 0 to 1, Noise", ParamId::character, 0.0f, 1.0f, { { ParamId::model, 7.0f } } },
        { "Character 0 to 1, Organ", ParamId::character, 0.0f, 1.0f, {} },
        { "Character 0 to 0.1, Organ", ParamId::character, 0.0f, 0.1f, {} },
        { "Character 0 to 0.1, Reed", ParamId::character, 0.0f, 0.1f, { { ParamId::model, 3.0f } } },
        { "Character 0 to 1, Metal", ParamId::character, 0.0f, 1.0f, { { ParamId::model, 4.0f } } },
        { "Character 0 to 1, Chiptune", ParamId::character, 0.0f, 1.0f, { { ParamId::model, 5.0f } } },
    };
}

// The sweep stepped and smooth, in dB under the note's peak.
struct Zipper
{
    double stepped, smooth;
};
Zipper zipperDb (const Sweep& s)
{
    auto values = sineVoice;
    values.insert (values.end(), s.extra.begin(), s.extra.end());
    values.push_back ({ s.id, s.from });
    // Stepped: 120 steps 5 ms apart. Smooth: the same line set every control tick (16 frames), the reference for
    // what the sweep itself puts over 4 kHz (a resonant peak, the Tune it reaches).
    double db[2];
    for (int smooth = 0; smooth < 2; ++smooth)
    {
        std::vector<Event> events = { { 0.0, [] (Engine& e) { e.noteOn (48, 0.8f); } } };
        const int steps = smooth ? 1800 : 120;
        for (int k = 1; k <= steps; ++k)
        {
            const float v = s.from + (s.to - s.from) * (float) k / (float) steps;
            const uint32_t id = s.id;
            events.push_back ({ 0.5 + 0.6 * k / steps, [id, v] (Engine& e) { e.set (id, v); } });
        }
        db[smooth] = hfPeakDb (play (48000.0, values, events, 1.3), 0.5, 1.15);
    }
    return { db[0], db[1] };
}

void zipperTable()
{
    std::printf ("ZIPPER (a knob stepped as a MIDI CC sweep, 1/127 every 5 ms over 0.5-1.1 s: peak over 4 kHz, dB under the note's peak)\n");
    std::printf ("  %-48s %8s %8s %8s\n", "", "stepped", "smooth", "excess");
    for (const auto& s : zipperSweeps())
    {
        const auto [stepped, smooth] = zipperDb (s);
        std::printf ("  %-48s %8.1f %8.1f %8.1f\n", s.name, stepped, smooth, stepped - smooth);
    }
}

double dcDb (int model, float character)
{
    const auto x = play (48000.0, { { ParamId::model, (float) model }, { ParamId::character, character } }, { { 0.0, [] (Engine& e) { e.noteOn (48, 0.8f); } } }, 2.0);
    double s = 0.0, s2 = 0.0;
    for (size_t i = 48000; i < 96000; ++i)
        s += x[i], s2 += (double) x[i] * x[i];
    return 20.0 * std::log10 (std::fabs (s / 48000.0) / std::sqrt (s2 / 48000.0) + 1e-30);
}

void dcTable()
{
    std::printf ("DC (mean of a held C3 over 1-2 s, dB under its RMS)\n");
    for (int m = 0; m < 8; ++m)
        for (float c : { 0.0f, 0.5f, 1.0f })
            std::printf ("  %-9s char %.1f %7.1f dB\n", modelChoices[m], c, dcDb (m, c));
    const float springs[3][2] = { { 0.2f, 0.4f }, { 0.5f, 0.5f }, { 0.5f, 1.0f } };
    for (const auto& sp : springs)
    {
        const auto x = play (48000.0, { { ParamId::envMode, 2.0f }, { ParamId::springMix, sp[0] }, { ParamId::springDecay, sp[1] }, { ParamId::springReturn, 1.0f } },
                             { { 0.0, [] (Engine& e) { e.noteOn (48, 1.0f); } } }, 8.0);
        double s = 0.0, s2 = 0.0;
        for (size_t i = 48000 * 6; i < 48000 * 8; ++i)
            s += x[i], s2 += (double) x[i] * x[i];
        std::printf ("  runaway, Mix %.1f Decay %.1f %7.1f dB\n", sp[0], sp[1], 20.0 * std::log10 (std::fabs (s / 96000.0) / std::sqrt (s2 / 96000.0) + 1e-30));
    }
}
// `quality check` (make test): the measures 0.4.2's fixes brought down, each against a limit the build before the fix
// fails (its figure in the comment) and 0.4.2 meets with room, and likewise 0.4.3's and 0.4.4's. A limit is in dB: the
// figure must come out under it.
int check()
{
    int checks = 0, failed = 0;
    auto expect = [&] (const std::string& what, double db, double limit) {
        ++checks;
        if (! (db < limit))
            ++failed, std::printf ("FAIL quality: %s is %.1f dB, over the limit %.1f\n", what.c_str(), db, limit);
    };
    const auto cases = clickCases();
    auto click = [&] (const char* name, double limit) {
        for (const auto& c : cases)
            if (std::string (c.name) == name)
                return expect (std::string ("click, ") + name, clickDb (c), limit);
        ++checks, ++failed, std::printf ("FAIL quality: no click case %s\n", name);
    };
    click ("Model Organ to Reed while held", -50.0);            // 0.4.1 -20.0
    click ("Model Organ to Metal while held", -70.0);           // -48.6
    click ("Model Organ to Grain while held", -70.0);           // -26.4
    click ("Play Mode Mono to Chord while held", -60.0);        // -32.0
    click ("A state loaded again while held (the same values)", -100.0); // 0.4.3 -130.4; -29.1 when it cleared the filter
    // The chord notes the switch brings start on Chord's slots, not on the Mono stack still fading out (the review of
    // 0.4.2: -25.4 both); what is left is their own onsets.
    click ("Play Mode Mono to Chord while held, a chord with it", -33.0);
    click ("Key plates latched while a Mono note is held", -33.0);
    click ("F1 Cutoff 1 to 0.3 at once", -55.0);                // -45.5
    click ("F1 Cutoff 0.5 to 0.8 at once, Res 0.6", -60.0);     // -18.8
    click ("F1 Low to High pass at once", -65.0);               // -4.0
    click ("Mixer Drive 0 to 1 at once", -45.0);                // -22.5
    click ("Spread 0 to 1 at once", -55.0);                     // 0.4.2 -34.4
    click ("Tune +12 at once", -60.0);                          // 0.4.2 -44.9
    const auto sweeps = zipperSweeps();
    auto zipper = [&] (const char* name, double limit) {
        for (const auto& s : sweeps)
            if (std::string (s.name) == name)
            {
                const auto [stepped, smooth] = zipperDb (s);
                return expect (std::string ("zipper excess, ") + name, stepped - smooth, limit);
            }
        ++checks, ++failed, std::printf ("FAIL quality: no sweep %s\n", name);
    };
    zipper ("F1 Cutoff 1 to 0.2", 6.0);                         // 22.1
    zipper ("F2 Cutoff 1 to 0.2", 6.0);                         // 22.1
    zipper ("Mixer Drive 0 to 1", 6.0);                         // 22.3
    // 0.4.8: Filter Style's row, switched or swept while a note sounds (measured: -56.1 under Hot's own highs at -50.3,
    // -47.7, -80.7, -73.8; the sweeps 0.1 and 0.0). Reso Comp glides: taken at once it was the step it makes.
    click ("Filter Style Digital to Hot at once, Strings, Res 0.7", -50.0);
    click ("Filter Drive 0 to 1 at once, Hot, Strings, Res 0.7", -42.0);
    click ("Reso Comp 0 to 1 at once, Res 0.8", -65.0);
    click ("Reso Comp 1 to 0 at once, Res 0.8", -65.0);
    zipper ("Filter Drive 0 to 1, Hot, F1 0.5 Res 0.7", 6.0);
    zipper ("Reso Comp 0 to 1, F1 0.5 Res 0.8", 6.0);
    // 0.4.13: Character glides, and while it moves the short delay ramps from sample to sample. Grain's one sine leaves
    // nothing over 4 kHz to hide a step, so the sweeps are held to an absolute figure (zipperSweeps).
    click ("Character 0 to 1 at once, Grain", -50.0);
    click ("Character 1 to 0 at once, Grain", -50.0);
    click ("Character 0.3 to 0.9 at once, Grain", -50.0);
    click ("Character to 0.9 after a rest, with a note, Grain", -14.0); // 5.3 with the last sound left in the short delay
    click ("Character 0 to 1 at once, Metal", -40.0); // under what the FM's own top sounds there
    auto swept = [&] (const char* name, double limit) {
        for (const auto& s : sweeps)
            if (std::string (s.name) == name)
                return expect (std::string ("zipper, ") + name, zipperDb (s).stepped, limit);
        ++checks, ++failed, std::printf ("FAIL quality: no sweep %s\n", name);
    };
    swept ("Character 0 to 0.25, Grain", -85.0);
    swept ("Character 0 to 1, Grain", -85.0);
    swept ("Character 0.3 to 0.9, Grain", -85.0);
    swept ("Character 0 to 1, Metal", -40.0);
    for (float c : { 0.0f, 0.5f, 1.0f })                        // -32.0, -22.1, -22.2
        expect ("DC, Noise at Character " + std::to_string (c).substr (0, 3), dcDb (7, c), -45.0);
    auto alias = [&] (const char* name, int model, float spread, float c, int key, bool low, double limit) {
        const Alias a = aliasing ({ { ParamId::model, (float) model }, { ParamId::spread, spread }, { ParamId::character, c }, { ParamId::springMix, 0.0f } }, key);
        expect (std::string ("aliasing, ") + name, low ? a.low : a.all, limit);
    };
    alias ("Noise C5, under 6 kHz", 7, 0.0f, 0.0f, 72, true, -25.0);             // -10.7
    alias ("Drone Spread 1 C5", 2, 1.0f, 0.0f, 72, false, -65.0);               // -22.3, 0.4.3 -57.6, 0.4.4 -77.4
    alias ("Reed Spread 1 C5", 3, 1.0f, 0.0f, 72, false, -50.0);                // -22.3
    alias ("Metal Spread 1 Character 0.5 C5", 4, 1.0f, 0.5f, 72, false, -60.0); // -9.8
    alias ("Grain Spread 1 C7", 6, 1.0f, 0.0f, 96, false, -60.0);               // -40.0
    // 0.4.4: the folder at twice the rate, its corners band-limited.
    alias ("Organ Character 1 C7", 0, 0.0f, 1.0f, 96, false, -60.0);            // 0.4.3 -35.4
    alias ("Organ Spread 1 Character 0.5 C7", 0, 1.0f, 0.5f, 96, false, -45.0); // 0.4.3 -5.1
    alias ("Strings Character 0.5 C3", 1, 0.0f, 0.5f, 48, false, -90.0);        // 0.4.3 -33.3
    // At Character 0.5 the folded saw has no step at the turn (fold (4) is 0); these two keep the step's smoothing.
    alias ("Strings C5", 1, 0.0f, 0.0f, 72, false, -70.0);                      // 0.4.3 -52.7, 0.4.4 -83.1
    alias ("Strings Character 1 C5", 1, 0.0f, 1.0f, 72, false, -65.0);          // 0.4.3 -25.1, 0.4.4 -78.5
    alias ("Strings Spread 1 Character 0.5 C7", 1, 1.0f, 0.5f, 96, false, -45.0); // 0.4.3 -2.8
    alias ("Drone Spread 1 Character 1 C7", 2, 1.0f, 1.0f, 96, false, -60.0);   // 0.4.3 -4.7
    // 0.4.8: Filter Style's saturation held under its ceiling (engine.h, kneeAt), at its strongest: Hot with all of Filter
    // Drive, Resonance 60 %, the cutoff where the ceiling bites. The figures beside are Hot's and Analog's own knees
    // without the ceiling (Hot Drive 1 is four times Hot's).
    auto styleAlias = [&] (int i, float style, float drive, double limit) {
        const StyleCase& c = styleCases[i];
        expect (std::string ("aliasing, ") + (style == 1.0f ? "Analog, " : "Hot Drive 1, ") + c.name, styleAliasing (c, style, drive).all, limit);
    };
    styleAlias (0, 2.0f, 1.0f, -60.0); // Hot -24.8
    styleAlias (1, 2.0f, 1.0f, -60.0); // Hot -30.6
    styleAlias (2, 2.0f, 1.0f, -60.0); // Hot driven twice as hard -56.8
    styleAlias (3, 2.0f, 1.0f, -58.0); // the linear filter -59.7; Hot twice as hard -21.5
    styleAlias (4, 1.0f, 0.0f, -60.0); // -52.0
    // ... and as bright as the reference at the top of the band (0.4.3 smoothed it off at Character 0).
    auto top = [&] (const char* name, int model, float spread, int key, double limit) {
        const double d = topEndDb ({ { ParamId::model, (float) model }, { ParamId::spread, spread }, { ParamId::character, 0.0f }, { ParamId::springMix, 0.0f } }, key);
        expect (std::string ("top of the band off the reference, ") + name, std::isnan (d) ? 1e9 : std::fabs (d), limit);
    };
    top ("Strings C3", 1, 0.0f, 48, 0.5);                                       // 0.4.3 -6.2, 0.4.4 +0.2
    top ("Drone C3", 2, 0.0f, 48, 0.5);                                         // 0.4.3 -3.6, 0.4.4 +0.1
    std::printf ("quality: %d checks, %d failed\n", checks, failed);
    return failed == 0 ? 0 : 1;
}
} // namespace

int main (int argc, char** argv)
{
    const std::string only = argc > 1 ? argv[1] : "";
    if (only == "check")
        return check();
    if (only.empty() || only == "alias")
        aliasTable (argc > 2 ? argv[2] : ""); // quality alias [MODELS]: only the models named, e.g. "Drone Reed"
    if (only.empty() || only == "top")
        topTable();
    if (only.empty() || only == "style")
        styleTable();
    if (only.empty() || only == "clicks")
        clickTable();
    if (only.empty() || only == "zipper")
        zipperTable();
    if (only.empty() || only == "dc")
        dcTable();
    return 0;
}
