// Echelon's host tests: the built plug-in, loaded from its file and played as hdslaveOS plays it
// (../Workflow/host-facts.md, "Tests every plug-in should have for these"), plus its own contract: parameters, state,
// presets, feedback that dies away below the self-oscillation points and holds above them, and the sequencer as the
// host's transport drives it (0.3.0).
//   host PLUGIN.clap LOADHOOK.clap
#include "harness.h"

#include <cstdarg>
#include <set>

using namespace harness;

namespace
{
int failures = 0, checks = 0;
const char* testName = "";

void check (bool ok, const char* what, ...)
{
    ++checks;
    if (ok)
        return;
    ++failures;
    std::printf ("FAIL %s: ", testName);
    va_list args;
    va_start (args, what);
    std::vprintf (what, args);
    va_end (args);
    std::printf ("\n");
}

Library library, hookLibrary;

// The contract's ids (../Plans/echelon-synth-plan.md, "v1 Parameter Contract").
namespace id
{
constexpr uint32_t playMode = 0, model = 1, tune = 2, spread = 3, character = 4, glide = 5, oscLevel = 6, percLevel = 7,
                   mixerDrive = 8, percPitch = 9, percTone = 10, percDecay = 11, f1Mode = 12, f1Cutoff = 13, f1Resonance = 14,
                   f2Cutoff = 15, f2Resonance = 16, keyTrack = 17, envMode = 18, attack = 19, decayRelease = 20, chordRetrig = 21,
                   envToF1 = 22, envToCharacter = 23, lfoShape = 24, lfoRate = 25, lfoSync = 26, lfoSlew = 27, lfoToPitch = 28,
                   lfoToF2 = 29, lfoToSpread = 30, lfoToCharacter = 31, envToSpread = 32, springMix = 33, springReturn = 34,
                   springWidth = 35, springTone = 36, springDecay = 37, output = 38, seqRun = 39, seqRate = 40, clockDiv = 41,
                   seqSync = 42, swing = 43, chance = 44, length = 45, direction = 46, quantize = 47, step1Pitch = 48, step1Gate = 49,
                   step8Velocity = 71;
}

std::vector<float> L, R;
void clearOut() { L.clear(), R.clear(); }

// --- The plug-in's face ---------------------------------------------------------------------------------------
void testDescriptor()
{
    testName = "descriptor";
    const auto* d = library.factory->get_plugin_descriptor (library.factory, 0);
    check (library.factory->get_plugin_count (library.factory) == 1, "one plug-in");
    check (std::strcmp (d->id, "com.hdslave.echelon") == 0, "id %s", d->id);
    check (std::strcmp (d->name, "hdslave Echelon") == 0, "name %s", d->name);
    check (std::strcmp (d->vendor, "hdslave") == 0, "vendor");
    bool instrument = false;
    for (const char* const* f = d->features; *f != nullptr; ++f)
        instrument |= std::strcmp (*f, CLAP_PLUGIN_FEATURE_INSTRUMENT) == 0;
    check (instrument, "an instrument");
    // No trademark or hardware name in anything a player sees (the plan, "Naming").
    auto clean = [] (const char* s) {
        std::string t (s);
        for (auto& c : t)
            c = (char) std::tolower ((unsigned char) c);
        return t.find ("swarm") == std::string::npos && t.find ("quadrantid") == std::string::npos && t.find ("eowave") == std::string::npos;
    };
    check (clean (d->name) && clean (d->description), "no hardware name in the descriptor");
    Host host;
    Instance p (library, &host.clap);
    for (uint32_t i = 0; i < p.params->count (p.plugin); ++i)
    {
        clap_param_info info {};
        p.params->get_info (p.plugin, i, &info);
        check (clean (info.name) && clean (info.module), "no hardware name in %s", info.name);
        for (double v = info.min_value; v <= info.max_value; v += (info.flags & CLAP_PARAM_IS_STEPPED) ? 1.0 : (info.max_value - info.min_value) / 7.0)
        {
            char text[256] = {};
            p.params->value_to_text (p.plugin, info.id, v, text, sizeof (text));
            check (clean (text), "no hardware name in %s's text %s", info.name, text);
        }
    }
}

void testParams()
{
    testName = "params";
    Host host;
    Instance p (library, &host.clap);
    const uint32_t n = p.params->count (p.plugin);
    check (n == 72, "72 parameters (%u)", n);
    check (n % 3 == 0, "rows of three");
    std::set<clap_id> seen;
    for (uint32_t i = 0; i < n; ++i)
    {
        clap_param_info info {};
        check (p.params->get_info (p.plugin, i, &info), "info %u", i);
        check (seen.insert (info.id).second, "id %u once", info.id);
        check (info.id == i, "id %u at index %u: the contract's order", info.id, i);
        check (info.default_value >= info.min_value && info.default_value <= info.max_value, "%s's default in range", info.name);
        double v = -1.0;
        check (p.params->get_value (p.plugin, info.id, &v) && v == info.default_value, "%s starts at its default (Init)", info.name);
        // Every value reads as text and reads back from it.
        for (int k = 0; k <= 8; ++k)
        {
            double x = info.min_value + (info.max_value - info.min_value) * k / 8.0;
            if (info.flags & CLAP_PARAM_IS_STEPPED)
                x = std::round (x);
            char text[256] = {};
            check (p.params->value_to_text (p.plugin, info.id, x, text, sizeof (text)), "%s to text", info.name);
            double back = 1e9;
            const bool parsed = p.params->text_to_value (p.plugin, info.id, text, &back);
            const double tolerance = (info.flags & CLAP_PARAM_IS_STEPPED) ? 0.0 : 0.02 * (info.max_value - info.min_value);
            check (parsed && std::fabs (back - x) <= tolerance, "%s: %.4f reads \"%s\", back %.4f", info.name, x, text, back);
        }
        double junk = 0.0;
        check (! p.params->text_to_value (p.plugin, info.id, "nan", &junk), "%s refuses nan", info.name);
    }
    check (seen.count (id::playMode) && seen.count (id::output) && seen.count (id::step1Pitch) && seen.count (id::step8Velocity), "the contract's ends");
    // Character reads as the model's function (the plan, "Shape a sound while holding one note").
    char text[256] = {};
    p.params->value_to_text (p.plugin, id::character, 0.5, text, sizeof (text));
    check (std::strstr (text, "Fold") != nullptr, "Organ's Character reads Fold (%s)", text);
    p.activate();
    p.render (128, 128, { param (0, id::model, 4) }, L, R);
    p.params->value_to_text (p.plugin, id::character, 0.5, text, sizeof (text));
    check (std::strstr (text, "FM Depth") != nullptr, "Metal's Character reads FM Depth (%s)", text);
    // Spread reads as the interval between neighbours on the inharmonic models, as a share on Organ and Strings (L1).
    p.params->value_to_text (p.plugin, id::spread, 0.5, text, sizeof (text));
    check (std::strcmp (text, "6.00 st") == 0, "Metal's Spread 0.5 reads 6.00 st (%s)", text);
    double back = 0.0;
    check (p.params->text_to_value (p.plugin, id::spread, "7.06 st", &back) && std::fabs (back - 7.06 / 12.0) < 1e-6, "7.06 st reads back (%.5f)", back);
    check (p.params->text_to_value (p.plugin, id::spread, "42 %", &back) && std::fabs (back - 0.42) < 1e-6, "42 %% reads back (%.5f)", back);
    p.render (128, 128, { param (128, id::model, 0) }, L, R); // the harness counts frames from activation
    p.params->value_to_text (p.plugin, id::spread, 0.5, text, sizeof (text));
    check (std::strcmp (text, "50 %") == 0, "Organ's Spread 0.5 reads 50 %% (%s)", text);
    check (host.callbacks > 0, "a Model change asks for the texts to be read again");
    // The sequencer's texts: a quantized step pitch reads its sounding offset after the raw one; Step CV's rate per step.
    auto textOf = [&] (uint32_t pid, double v) {
        char t[256] = {};
        p.params->value_to_text (p.plugin, pid, v, t, sizeof (t));
        return std::string (t);
    };
    check (textOf (id::step1Pitch, 1.0) == "+1.0 st", "an unquantized step reads +1.0 st (%s)", textOf (id::step1Pitch, 1.0).c_str());
    const int before = host.callbacks;
    p.render (128, 128, { param (256, id::quantize, 2) }, L, R);
    check (textOf (id::step1Pitch, 1.0) == "+1.0 st (+2)", "Major: +1.0 st sounds +2 (%s)", textOf (id::step1Pitch, 1.0).c_str());
    check (host.callbacks > before, "a Quantize change asks for the texts again");
    check (textOf (id::seqRate, 120.0) == "120.0 BPM" && textOf (id::length, 5.0) == "5 steps" && textOf (id::clockDiv, 6.0) == "1/16T",
           "Seq Rate, Length and Clock Div read as such (%s, %s, %s)", textOf (id::seqRate, 120.0).c_str(), textOf (id::length, 5.0).c_str(),
           textOf (id::clockDiv, 6.0).c_str());
    p.render (128, 128, { param (384, id::lfoShape, 7) }, L, R);
    check (textOf (id::lfoRate, 0.45).find ("/step") != std::string::npos, "Step CV's rate reads per step (%s)", textOf (id::lfoRate, 0.45).c_str());
    double model = -1.0;
    check (p.params->text_to_value (p.plugin, id::model, "Grain (soon)", &model) && model == 6.0, "an 0.2.0 text \"Grain (soon)\" reads back");
}

// --- State and presets ------------------------------------------------------------------------------------------
void testState()
{
    testName = "state";
    Host host;
    Instance a (library, &host.clap);
    a.activate();
    clearOut();
    a.render (256, 128, { param (0, id::f1Cutoff, 0.37), param (0, id::model, 3), param (0, id::step1Pitch, -7.25) }, L, R);
    const auto bytes = a.save();
    check (bytes.size() == 12 + 72 * 8 && std::memcmp (bytes.data(), "ECHL", 4) == 0, "ECHL, version, count, 72 pairs (%zu bytes)", bytes.size());
    // The bytes themselves, the same on every target (this test runs on AArch64 and, under qemu, on the SP-16's ARMv7):
    // the tag, version 1, the count, then each id and value as little-endian 32-bit words in the contract's order.
    bool layout = bytes.size() == 12 + 72 * 8 && bytes[4] == 1 && bytes[5] == 0 && bytes[8] == 72 && bytes[9] == 0;
    for (uint32_t i = 0; layout && i < 72; ++i)
    {
        const uint8_t* at = bytes.data() + 12 + 8 * i;
        uint32_t pid = 0, bits = 0;
        for (int b = 3; b >= 0; --b)
            pid = pid << 8 | at[b], bits = bits << 8 | at[4 + b];
        float v;
        std::memcpy (&v, &bits, 4);
        double now = -1.0;
        a.params->get_value (a.plugin, pid, &now);
        layout = pid == i && (double) v == now;
    }
    check (layout, "the bytes: ECHL, 1, 72, then (id, value) little-endian in order");
    check (fnv (0xcbf29ce484222325ull, bytes.data(), bytes.size()) == 0xe8389e4d636c7fd3ull, "the same bytes on every target (%016llx)",
           (unsigned long long) fnv (0xcbf29ce484222325ull, bytes.data(), bytes.size()));
    Instance b (library, &host.clap);
    check (b.load (bytes), "loads");
    check (b.value ("F1 Cutoff") == a.value ("F1 Cutoff") && b.value ("Model") == 3.0 && b.value ("Step 1 Pitch") == -7.25, "values back");
    // Bad tags and versions are refused; unknown ids are skipped; missing ones take their defaults.
    auto bad = bytes;
    bad[0] = 'X';
    check (! b.load (bad), "wrong tag refused");
    bad = bytes;
    bad[4] = 0;
    check (! b.load (bad), "version 0 refused");
    bad = bytes;
    bad[4] = 2;
    check (! b.load (bad), "a newer version refused");
    std::vector<uint8_t> partial { 'E', 'C', 'H', 'L', 1, 0, 0, 0, 2, 0, 0, 0 };
    const uint32_t unknown = 4444, cutoff = id::f2Cutoff;
    const float v1 = 0.5f, v2 = 0.25f;
    for (auto [i, v] : { std::pair<uint32_t, float> { unknown, v1 }, std::pair<uint32_t, float> { cutoff, v2 } })
    {
        partial.insert (partial.end(), (const uint8_t*) &i, (const uint8_t*) &i + 4);
        partial.insert (partial.end(), (const uint8_t*) &v, (const uint8_t*) &v + 4);
    }
    check (b.load (partial), "a state of two values loads");
    check (b.value ("F2 Cutoff") == 0.25 && b.value ("F1 Cutoff") == 1.0 && b.value ("Model") == 0.0, "the rest at defaults");
}

void testPresets()
{
    testName = "presets";
    const auto* pf = static_cast<const clap_preset_discovery_factory*> (library.entry->get_factory (CLAP_PRESET_DISCOVERY_FACTORY_ID));
    check (pf != nullptr && pf->count (pf) == 1, "one preset provider");
    struct Indexer
    {
        clap_preset_discovery_indexer clap {};
        int locations = 0;
    } indexer;
    indexer.clap.clap_version = CLAP_VERSION;
    indexer.clap.name = "tests", indexer.clap.vendor = "", indexer.clap.url = "", indexer.clap.version = "1";
    indexer.clap.indexer_data = &indexer;
    indexer.clap.declare_filetype = [] (const clap_preset_discovery_indexer*, const clap_preset_discovery_filetype*) { return true; };
    indexer.clap.declare_location = [] (const clap_preset_discovery_indexer* i, const clap_preset_discovery_location*) {
        ++static_cast<Indexer*> (i->indexer_data)->locations;
        return true;
    };
    indexer.clap.declare_soundpack = [] (const clap_preset_discovery_indexer*, const clap_preset_discovery_soundpack*) { return true; };
    indexer.clap.get_extension = [] (const clap_preset_discovery_indexer*, const char*) -> const void* { return nullptr; };
    const auto* provider = pf->create (pf, &indexer.clap, pf->get_descriptor (pf, 0)->id);
    check (provider != nullptr && provider->init (provider) && indexer.locations == 1, "one location");
    struct Receiver
    {
        std::vector<std::string> names, keys;
    } got;
    clap_preset_discovery_metadata_receiver r {};
    r.receiver_data = &got;
    r.on_error = [] (const clap_preset_discovery_metadata_receiver*, int32_t, const char*) {};
    r.begin_preset = [] (const clap_preset_discovery_metadata_receiver* m, const char* name, const char* key) {
        static_cast<Receiver*> (m->receiver_data)->names.push_back (name), static_cast<Receiver*> (m->receiver_data)->keys.push_back (key);
        return true;
    };
    r.add_plugin_id = [] (const clap_preset_discovery_metadata_receiver*, const clap_universal_plugin_id*) {};
    r.set_soundpack_id = [] (const clap_preset_discovery_metadata_receiver*, const char*) {};
    r.set_flags = [] (const clap_preset_discovery_metadata_receiver*, uint32_t) {};
    r.add_creator = [] (const clap_preset_discovery_metadata_receiver*, const char*) {};
    r.set_description = [] (const clap_preset_discovery_metadata_receiver*, const char*) {};
    r.set_timestamps = [] (const clap_preset_discovery_metadata_receiver*, clap_timestamp, clap_timestamp) {};
    r.add_feature = [] (const clap_preset_discovery_metadata_receiver*, const char*) {};
    r.add_extra_info = [] (const clap_preset_discovery_metadata_receiver*, const char*, const char*) {};
    provider->get_metadata (provider, CLAP_PRESET_DISCOVERY_LOCATION_PLUGIN, nullptr, &r);
    provider->destroy (provider);
    check (got.keys.size() == 12, "twelve presets (%zu)", got.keys.size());
    Host host;
    for (const auto& key : got.keys)
    {
        Instance p (library, &host.clap);
        check (p.preset (key.c_str()), "loads %s", key.c_str());
        p.activate();
        clearOut();
        p.render (48000, 128, { on (0, 48), on (0, 55), off (30000, 48), off (30000, 55) }, L, R);
        check (finite (L) && finite (R) && peakOf (L) > 0.01f && peakOf (L) <= 1.0f, "%s sounds, within 1 (peak %.3f)", key.c_str(), peakOf (L));
    }
    Instance p (library, &host.clap);
    check (! p.preset ("no-such-preset"), "an unknown key is refused");
}

// --- Host facts -----------------------------------------------------------------------------------------------
// A busy passage: notes on odd frames, chords with a steal, glide, LFO, model and mode changes, the drone, bend,
// the wheel, a choke and the host's silence.
std::vector<Event> busyEvents()
{
    std::vector<Event> e {
        param (0, id::glide, 0.3), param (0, id::lfoToF2, 0.4), param (0, id::lfoToCharacter, 0.3), param (0, id::lfoShape, 6),
        param (0, id::envToSpread, 0.2), param (0, id::percLevel, 0.6), param (0, id::springReturn, 0.6), param (0, id::springMix, 0.4),
        param (0, id::f1Resonance, 0.6), param (0, id::character, 0.6), param (0, id::mixerDrive, 0.4),
        on (3, 48), on (3, 60, 0.5), off (9001, 60), on (9001, 67, 0.7), midi (10007, 0xe0, 0, 80), midi (11003, 0xb0, 1, 90),
        off (20011, 48), off (20011, 67), param (21017, id::model, 4), on (21017, 50), param (25000, id::spread, 0.8), off (30011, 50),
        // The levels that ramp, moved while it sounds, at frames off the control ticks.
        param (12005, id::oscLevel, 0.35), param (12005, id::output, 0.55), param (15013, id::springMix, 0.8), param (17009, id::percLevel, 0.2),
        param (18011, id::springReturn, 0.2), on (18011, 72), off (19001, 72),
        // Chord: nine notes, one stolen, then released one by one.
        param (36001, id::playMode, 1), param (36001, id::model, 3), param (36001, id::chordRetrig, 1),
    };
    for (int i = 0; i < 9; ++i)
        e.push_back (on (36011 + (uint64_t) i * 731, 48 + 3 * i, 0.4 + 0.05 * i));
    for (int i = 0; i < 9; ++i)
        e.push_back (off (52001 + (uint64_t) i * 977, 48 + 3 * i));
    // Mono again: the Drone latch, retuned, then released by an Env Mode change, the spring ringing on.
    e.push_back (param (64003, id::playMode, 0));
    e.push_back (param (64003, id::model, 7));
    e.push_back (param (64003, id::envMode, 2));
    e.push_back (on (66001, 55));
    e.push_back (off (67001, 55));
    e.push_back (on (72005, 62));
    e.push_back (off (72505, 62));
    e.push_back (param (80001, id::envMode, 1));
    e.push_back (on (90001, 60));
    e.push_back (choke (91001, 60));
    e.push_back (on (92001, 64));
    silence (e, 95003, { 64 });
    e.push_back (on (97001, 67));
    e.push_back (off (99001, 67));
    return e;
}

void testBlockSizes()
{
    testName = "block sizes";
    const auto events = busyEvents();
    uint64_t first = 0;
    for (uint32_t block : { 128u, 1u, 37u, 64u, 4096u })
    {
        Host host;
        Instance p (library, &host.clap);
        p.activate (48000.0, block);
        clearOut();
        p.render (110000, block, events, L, R);
        const uint64_t h = hashOf (L, R);
        if (block == 128)
            first = h, check (finite (L) && finite (R) && peakOf (L) > 0.05f, "the passage sounds");
        else
            check (h == first, "block %u gives the same output as 128", block);
    }
}

// Two notes on one frame, and a key pressed again while held (on, on, off: a retrigger moves the note-off).
void testSameFrameAndRetrigger()
{
    testName = "same frame, on on off";
    Host host;
    for (int mode = 0; mode < 2; ++mode)
    {
        Instance p (library, &host.clap);
        p.activate();
        clearOut();
        // The second press of key 60 comes while it is held; one off ends it. Nothing may keep sounding after the
        // release and the spring's tail.
        p.render (48000 * 12, 128, { param (0, id::playMode, mode), param (0, id::decayRelease, 0.3), param (0, id::springMix, 0.3),
                                     on (0, 60), on (0, 64, 0.5), off (12000, 64), on (24000, 60), off (36000, 60) }, L, R);
        check (peakOf (L, 0, 12000) > 0.05f, "mode %d: the two notes sound", mode);
        check (rmsOf (L, 24000, 30000) > 0.01, "mode %d: the retriggered key sounds", mode);
        check (peakOf (L, 48000 * 11) == 0.0f && peakOf (R, 48000 * 11) == 0.0f, "mode %d: silent to the bit once it has rung out (peak %g)", mode,
               peakOf (L, 48000 * 11));
    }
    // A same-frame pair on one key in Chord is one voice, not two stacked: the same as one press.
    Instance a (library, &host.clap), b (library, &host.clap);
    a.activate(), b.activate();
    std::vector<float> al, ar, bl, br;
    a.render (24000, 128, { param (0, id::playMode, 1), on (0, 60, 0.8), on (0, 60, 0.8), off (12000, 60) }, al, ar);
    b.render (24000, 128, { param (0, id::playMode, 1), on (0, 60, 0.8), off (12000, 60) }, bl, br);
    check (hashOf (al, ar) == hashOf (bl, br), "a key pressed twice on one frame plays once");
}

// The host's silence while notes ring: CC 120 and 123 on every channel, with the chokes and note-offs its CLAP side
// adds. Everything stops within a few milliseconds, the spring too, the Drone latch included.
void testSilence()
{
    testName = "silence";
    Host host;
    for (int drone = 0; drone < 2; ++drone)
    {
        Instance p (library, &host.clap);
        p.activate();
        clearOut();
        std::vector<Event> e { param (0, id::springMix, 0.6), param (0, id::springReturn, 0.8), param (0, id::springDecay, 1.0),
                               param (0, id::envMode, drone ? 2 : 1), on (0, 48), on (100, 55), on (200, 60) };
        if (drone)
            e.push_back (off (1000, 48)), e.push_back (off (1000, 55)), e.push_back (off (1000, 60));
        silence (e, 24000, { 48, 55, 60 });
        p.render (48000, 128, e, L, R);
        check (peakOf (L, 20000, 24000) > 0.05f, "drone %d: ringing before", drone);
        check (peakOf (L, 24000 + 240) < 1e-6f && peakOf (R, 24000 + 240) < 1e-6f, "drone %d: silent 5 ms after (%g)", drone, peakOf (L, 24000 + 240));
    }
    // All Notes Off alone ends held notes but not the Drone latch (the plan: Drone ends by its Release or a
    // sound-off path).
    Instance p (library, &host.clap);
    p.activate();
    clearOut();
    std::vector<Event> e { param (0, id::envMode, 2), on (0, 48), off (1000, 48) };
    for (uint8_t ch = 0; ch < 16; ++ch)
        e.push_back (midi (2000, (uint8_t) (0xb0 | ch), 123, 0));
    p.render (96000, 128, e, L, R);
    check (rmsOf (L, 90000) > 0.01, "CC 123 leaves the drone held");
}

// Loads: a state loaded while active is taken whole at the next block or not at all, and settles (no glide across
// it); loaded before the first block, the first block plays it.
void testLoads()
{
    testName = "loads";
    // A block run at each step of a load (the test hook): until the load is whole, a block takes none of it.
    Host hostA, hostB;
    Instance a (hookLibrary, &hostA.clap), b (hookLibrary, &hostB.clap);
    a.activate(), b.activate();
    std::vector<float> al, ar, bl, br;
    const std::vector<Event> notes { on (0, 48), on (0, 60) };
    a.render (4800, 128, notes, al, ar);
    b.render (4800, 128, notes, bl, br);
    Instance source (library, &hostB.clap);
    source.preset ("metal-rhythm");
    std::vector<uint8_t> state = source.save();
    // Output 0 in it: a block that took it would be silent at once.
    for (size_t i = 12; i + 8 <= state.size(); i += 8)
    {
        uint32_t k;
        std::memcpy (&k, &state[i], 4);
        if (k == id::output)
        {
            const float zero = 0.0f;
            std::memcpy (&state[i + 4], &zero, 4);
        }
    }
    int steps = 0;
    hostA.loadPoint = [&] (int step) {
        ++steps;
        std::vector<float> l, r, l2, r2;
        a.render (128, 128, {}, l, r);
        b.render (128, 128, {}, l2, r2);
        if (step < 5)
            check (hashOf (l, r) == hashOf (l2, r2), "a block at load step %d takes none of it", step);
    };
    check (a.load (state), "the state loads");
    hostA.loadPoint = nullptr;
    check (steps == 5, "five load steps (%d)", steps);
    al.clear(), ar.clear();
    a.render (128, 128, {}, al, ar);
    check (peakOf (al) == 0.0f && peakOf (ar) == 0.0f, "the next block has it whole and settled: Output 0 at once");

    // Activate, load, then the first block: settled from frame 0.
    Host host;
    Instance c (library, &host.clap);
    c.activate();
    check (c.load (state), "loads before the first block");
    clearOut();
    c.render (4800, 128, notes, L, R);
    check (peakOf (L) == 0.0f, "the first block plays it settled");
}

// Settings sent with a note on frame 0 are in place for it.
void testSettingsWithNote()
{
    testName = "settings with a note";
    Host host;
    Instance p (library, &host.clap);
    p.activate();
    clearOut();
    p.render (4800, 128, { on (0, 60), param (0, id::oscLevel, 0.0), param (0, id::springMix, 0.0) }, L, R);
    check (peakOf (L) == 0.0f, "Osc Level 0 sent with the note: silent (%g)", peakOf (L));
}

// The plan's acceptance for feedback (L2). Below the self-oscillation points it dies away: Spring Return at 75 % (Phase
// 1's top), the resonances at 85 %, everything else at its most. Above them a tone forms that holds a steady level,
// finite and under 0 dBFS; All Sound Off clears it at once; with the VCA closed the instance comes to rest. And the
// return alone, the filters well below their points, runs away from silence near the top of Return and is held by the
// limiter.
void testFeedback()
{
    testName = "feedback";
    Host host;
    const std::vector<Event> most { param (0, id::springMix, 1), param (0, id::springDecay, 1), param (0, id::springTone, 1),
                                    param (0, id::mixerDrive, 1), param (0, id::f1Cutoff, 0.55), param (0, id::f2Cutoff, 0.55),
                                    param (0, id::output, 0.3), param (0, id::character, 1), param (0, id::percLevel, 1) };
    auto with = [&] (std::vector<Event> e) {
        e.insert (e.begin(), most.begin(), most.end());
        return e;
    };
    for (int f1HighPass = 0; f1HighPass < 2; ++f1HighPass)
    {
        // Below the points: the note held (the VCA open, the loop closed), the oscillators turned off at 3 s, both
        // cutoffs on one frequency (their resonant peaks multiply: the case the bound is made for).
        Instance q (library, &host.clap);
        q.activate();
        clearOut();
        q.render (48000 * 40, 128,
                  with ({ param (0, id::springReturn, 0.75), param (0, id::f1Resonance, 0.85), param (0, id::f2Resonance, 0.85),
                          param (0, id::f1Mode, f1HighPass), on (0, 36, 1.0), on (0, 43, 1.0), param (48000 * 3, id::oscLevel, 0.0) }),
                  L, R);
        const double fed = rmsOf (L, 48000 * 2, 48000 * 3), left = rmsOf (L, 48000 * 38, 48000 * 40);
        check (finite (L) && left < 1e-3 * fed, "HP %d: below the points, held open with nothing playing, it dies away (%.3g, 35 s later %.3g)",
               f1HighPass, fed, left);

        // Above them: Return and both resonances at their tops, the note held for 10 s, then All Sound Off.
        Instance p (library, &host.clap);
        p.activate();
        clearOut();
        p.render (48000 * 12, 128,
                  with ({ param (0, id::springReturn, 1), param (0, id::f1Resonance, 1), param (0, id::f2Resonance, 1),
                          param (0, id::f1Mode, f1HighPass), on (0, 36, 1.0), on (0, 43, 1.0), midi (48000 * 10, 0xb0, 120, 0) }),
                  L, R);
        const double early = rmsOf (L, 48000 * 4, 48000 * 5), late = rmsOf (L, 48000 * 9, 48000 * 10);
        check (finite (L) && finite (R) && peakOf (L) <= 1.0f && peakOf (R) <= 1.0f, "HP %d: finite, under 0 dBFS (peak %g)", f1HighPass,
               peakOf (L));
        check (late > 0.02 && late < 1.5 * early && late > 0.67 * early, "HP %d: above the points a steady tone (%.4f then %.4f)", f1HighPass,
               early, late);
        check (peakOf (L, 48000 * 10 + 240) == 0.0f && peakOf (R, 48000 * 10 + 240) == 0.0f, "HP %d: silent 5 ms after All Sound Off (%g)",
               f1HighPass, peakOf (L, 48000 * 10 + 240));

        // The same, let go: the VCA closes and the instance comes to rest, silent to the bit.
        Instance v (library, &host.clap);
        v.activate();
        clearOut();
        v.render (48000 * 50, 128,
                  with ({ param (0, id::springReturn, 1), param (0, id::f1Resonance, 1), param (0, id::f2Resonance, 1),
                          param (0, id::f1Mode, f1HighPass), on (0, 36, 1.0), on (0, 43, 1.0), off (48000 * 10, 36), off (48000 * 10, 43) }),
                  L, R);
        check (finite (L) && peakOf (L, 48000 * 45) == 0.0f, "HP %d: let go, silent to the bit by 45 s (%g)", f1HighPass, peakOf (L, 48000 * 45));
    }
    // The return alone: Drone holds the VCA open, nothing plays into the mixer, the filters at their Init resonance. At
    // 100 % Return the loop starts from a fixed push and runs away to a level the limiter holds; at 75 % nothing sounds.
    for (double ret : { 0.75, 1.0 })
    {
        Instance d (library, &host.clap);
        d.activate();
        clearOut();
        d.render (48000 * 20, 128,
                  { param (0, id::envMode, 2), param (0, id::oscLevel, 0), param (0, id::percLevel, 0), param (0, id::springMix, 0.5),
                    param (0, id::springReturn, ret), param (0, id::springDecay, 1), on (0, 48, 1.0), off (4800, 48) },
                  L, R);
        const double a = rmsOf (L, 48000 * 16, 48000 * 18), b = rmsOf (L, 48000 * 18, 48000 * 20);
        if (ret < 1.0)
            check (peakOf (L) == 0.0f, "Return 75 %%, nothing playing: silent (%g)", peakOf (L));
        else
            check (finite (L) && b > 0.1 && b < 0.8 && b < 1.25 * a && b > 0.8 * a, "Return 100 %%: the loop runs away and holds (%.4f then %.4f)",
                   a, b);
    }
}

// Width 0 centres the wet output; the dry is always centred.
void testWidth()
{
    testName = "width";
    Host host;
    Instance p (library, &host.clap);
    p.activate();
    clearOut();
    p.render (48000, 128, { param (0, id::springWidth, 0), param (0, id::springMix, 0.8), on (0, 48), off (12000, 48) }, L, R);
    check (hashOf (L, L) == hashOf (R, R) && peakOf (L) > 0.01f, "L and R the same at Width 0");
    Instance q (library, &host.clap);
    q.activate();
    clearOut();
    q.render (48000, 128, { param (0, id::springWidth, 1), param (0, id::springMix, 0.8), on (0, 48), off (12000, 48) }, L, R);
    check (hashOf (L, L) != hashOf (R, R), "wide at Width 1");
}

// Sample rates the host may use: 44.1 kHz (the MPC's default) and 48 kHz play the same notes at the same pitch.
// --- The sequencer through the process call (0.3.0) -------------------------------------------------------------
// The same sequence at every block size, on the host's clock and on its own; its own clock asks the host for each next
// block (host-facts, "Sleep"); the host's silence in a storm, the sequence playing on after it.
void testSequencer()
{
    testName = "sequencer";
    const std::vector<Event> pattern { param (0, id::playMode, 2), param (0, id::springMix, 0.3), param (0, id::step1Gate + 3, 3),
                                       param (0, id::percLevel, 0.6), param (0, id::swing, 0.62), param (0, id::chance, 0.8),
                                       param (0, id::seqRun, 1), param (30011, id::clockDiv, 4), param (60000, id::direction, 2),
                                       param (77777, id::quantize, 4), on (50000, 41), off (53000, 41) };
    for (int free = 0; free < 2; ++free)
    {
        uint64_t first = 0;
        for (uint32_t block : { 128u, 1u, 37u, 64u, 4096u })
        {
            Host host;
            Instance p (library, &host.clap);
            p.activate (48000.0, block);
            clearOut();
            auto events = pattern;
            events.push_back (param (0, id::seqSync, free));
            p.render (120000, block, events, L, R);
            const uint64_t h = hashOf (L, R);
            if (block == 128)
                first = h, check (finite (L) && peakOf (L) > 0.05f, "%s: the sequence sounds", free ? "Free" : "Host");
            else
                check (h == first, "%s: block %u plays as 128", free ? "Free" : "Host", block);
        }
    }
    {
        // Free with the host stopped: a process request every block. Host sync with the host stopped: none.
        Host host;
        Instance p (library, &host.clap);
        p.activate();
        clearOut();
        p.render (12800, 128, { param (0, id::playMode, 2), param (0, id::seqSync, 1), param (0, id::seqRun, 1) }, L, R, nullptr);
        check (host.processes >= 99 && peakOf (L) > 0.05f, "its own clock keeps the plug-in awake (%d requests)", host.processes);
        Host quiet;
        Instance q (library, &quiet.clap);
        q.activate();
        clearOut();
        q.render (12800, 128, { param (0, id::playMode, 2), param (0, id::seqRun, 1) }, L, R, nullptr);
        check (quiet.processes == 0 && peakOf (L) == 0.0f, "the host's clock stopped: silent, no requests (%d)", quiet.processes);
    }
    {
        // A flush while active that starts the own clock (Seq Run on in Free sync) asks for the next block: a host
        // that flushes while not processing would otherwise leave the clock unstarted.
        Host host;
        Instance p (library, &host.clap);
        p.activate();
        clearOut();
        p.render (1280, 128, { param (0, id::playMode, 2), param (0, id::seqSync, 1) }, L, R, nullptr);
        host.processes = 0;
        clap_event_param_value v {};
        v.header.size = sizeof (v), v.header.time = 0, v.header.space_id = CLAP_CORE_EVENT_SPACE_ID, v.header.type = CLAP_EVENT_PARAM_VALUE;
        v.param_id = id::seqRun, v.note_id = -1, v.port_index = -1, v.channel = -1, v.key = -1, v.value = 1.0;
        const clap_input_events in { &v, [] (const clap_input_events*) -> uint32_t { return 1; },
                                     [] (const clap_input_events* l, uint32_t) { return (const clap_event_header*) l->ctx; } };
        const clap_output_events out { nullptr, [] (const clap_output_events*, const clap_event_header*) { return true; } };
        p.params->flush (p.plugin, &in, &out);
        check (host.processes >= 1, "a flush that starts the own clock asks for a block (%d requests)", host.processes);
    }
    {
        // The host's silence on every frame for 0.1 s while the sequence plays: nothing sounds through it, nothing breaks,
        // and the sequence plays on after it.
        Host host;
        Instance p (library, &host.clap);
        p.activate();
        clearOut();
        std::vector<Event> e { param (0, id::playMode, 2), param (0, id::seqRun, 1), param (0, id::springMix, 0.5) };
        for (uint64_t f = 24000; f < 28800; ++f)
            e.push_back (midi (f, 0xb0, (uint8_t) (f % 3 == 0 ? 120 : f % 3 == 1 ? 121 : 123), 0));
        p.render (60000, 128, e, L, R);
        check (finite (L) && finite (R) && peakOf (L, 24000 + 240, 28800) < 1e-6f, "silent through the storm (%g)", peakOf (L, 24000 + 240, 28800));
        check (peakOf (L, 30000, 60000) > 0.05f, "and the sequence plays on after it");
    }
}

void testRates()
{
    testName = "rates";
    Host host;
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        Instance p (library, &host.clap);
        p.activate (rate);
        clearOut();
        p.render ((uint64_t) rate, 128, { param (0, id::spread, 0), param (0, id::character, 0), param (0, id::springMix, 0), on (0, 69) }, L, R);
        // Count the zero crossings of the folded-off sine stack at A4 over half a second.
        int crossings = 0;
        const size_t from = (size_t) (rate * 0.25), to = (size_t) (rate * 0.75);
        for (size_t i = from + 1; i < to; ++i)
            crossings += (L[i - 1] < 0.0f) != (L[i] < 0.0f);
        check (std::abs (crossings - 440) <= 2, "%.0f Hz: A4 is 440 Hz (%d crossings in half a second)", rate, crossings);
    }
}

void testTail()
{
    testName = "tail";
    Host host;
    Instance p (library, &host.clap);
    p.activate();
    const auto* tail = static_cast<const clap_plugin_tail*> (p.plugin->get_extension (p.plugin, CLAP_EXT_TAIL));
    check (tail != nullptr && tail->get (p.plugin) > 48000, "a tail of over a second (%u)", tail != nullptr ? tail->get (p.plugin) : 0);
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 3 || ! library.load (argv[1]) || ! hookLibrary.load (argv[2]))
    {
        std::printf ("usage: host PLUGIN.clap LOADHOOK.clap (could not load them)\n");
        return 1;
    }
    testDescriptor();
    testParams();
    testState();
    testPresets();
    testBlockSizes();
    testSameFrameAndRetrigger();
    testSilence();
    testLoads();
    testSettingsWithNote();
    testFeedback();
    testWidth();
    testRates();
    testTail();
    testSequencer();
    std::printf ("host: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
