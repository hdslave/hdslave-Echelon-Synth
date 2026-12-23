// Echelon's host tests: the built plug-in, loaded from its file and played as hdslaveOS plays it
// (../Workflow/host-facts.md, "Tests every plug-in should have for these"), plus its own contract: parameters, state,
// presets, feedback that dies away below the self-oscillation points and holds above them, the sequencer as the
// host's transport drives it (0.3.0), and the two pages (0.4.0): the MPC's, whose pictures go to FOLDER/screen-*.png,
// and the SP-16's, to FOLDER/sp16-*.png.
//   host PLUGIN.clap LOADHOOK.clap [FOLDER]
#include "harness.h"
#include "png.h"

#include <sixteen/screen-v1.h>
#include <sixteen/transpose.h>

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

// The pages both editions' tests go through: the MPC's (0) and the SP-16's (1). The SP-16 build has only its own.
#ifdef ECHELON_SP16
constexpr int firstPage = 1;
#else
constexpr int firstPage = 0;
#endif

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
                   step8Velocity = 71, filterStyle = 72, filterDrive = 73, resoComp = 74;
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
    check (n == 75, "75 parameters (%u)", n);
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
    check (bytes.size() == 12 + 75 * 8 && std::memcmp (bytes.data(), "ECHL", 4) == 0, "ECHL, version, count, 75 pairs (%zu bytes)", bytes.size());
    // The bytes themselves, the same on every target (this test runs on AArch64 and, under qemu, on the SP-16's ARMv7):
    // the tag, version 1, the count, then each id and value as little-endian 32-bit words in the contract's order.
    bool layout = bytes.size() == 12 + 75 * 8 && bytes[4] == 1 && bytes[5] == 0 && bytes[8] == 75 && bytes[9] == 0;
    for (uint32_t i = 0; layout && i < 75; ++i)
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
    check (layout, "the bytes: ECHL, 1, 75, then (id, value) little-endian in order");
    check (fnv (0xcbf29ce484222325ull, bytes.data(), bytes.size()) == 0xe502c907d123a693ull, "the same bytes on every target (%016llx)",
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
    // A 0.4.7 state (its 72 pairs, before Filter Style's row) loads with the row at its defaults, 0.4.7's filter: into
    // an instance turned to Hot, Drive and Reso Comp first.
    auto old = std::vector<uint8_t> (bytes.begin(), bytes.begin() + 12 + 72 * 8);
    old[8] = 72;
    Instance c (library, &host.clap);
    c.activate();
    c.render (256, 16, { param (0, id::filterStyle, 2), param (0, id::filterDrive, 0.6), param (0, id::resoComp, 0.4) }, L, R);
    check (c.load (old), "a 0.4.7 state (72 pairs) loads");
    check (c.value ("Filter Style") == 0.0 && c.value ("Filter Drive") == 0.0 && c.value ("Reso Comp") == 0.0 && c.value ("Model") == 3.0
               && c.value ("F1 Cutoff") == a.value ("F1 Cutoff"),
           "its values, and Filter Style, Filter Drive and Reso Comp at Digital, 0, 0 (%g %g %g)", c.value ("Filter Style"),
           c.value ("Filter Drive"), c.value ("Reso Comp"));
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
    check (got.keys.size() == 13, "thirteen presets (%zu)", got.keys.size());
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

// 0.4.4: the folder's models at twice the rate, with their half-band filter, through Play Mode and Model switches
// while they sound, Character and Spread moving, and a high note.
std::vector<Event> folderEvents()
{
    // Strings, a legato line whose Spread moves while it sounds; a chord, into Drone and up to Character 1; Mono again,
    // a high note through Drone into Organ, out to Reed (no half-band filter) and back into Organ while it sounds.
    return { param (0, id::model, 1), param (0, id::character, 0.7), param (0, id::spread, 0.5), on (0, 48), on (3001, 60),
             param (6003, id::spread, 0.9), param (10007, id::playMode, 1), on (12003, 52), on (12003, 59), param (18001, id::model, 2),
             param (22005, id::character, 1.0), param (26003, id::spread, 1.0), off (30001, 52), off (30001, 59),
             param (31001, id::playMode, 0), on (32003, 96), param (36001, id::model, 0), param (39001, id::character, 0.3),
             param (40501, id::model, 3), param (44003, id::model, 0), off (47001, 96) };
}

void testBlockSizes()
{
    testName = "block sizes";
    for (int passage = 0; passage < 2; ++passage)
    {
        const auto events = passage == 0 ? busyEvents() : folderEvents();
        const uint32_t frames = passage == 0 ? 110000 : 50000;
        uint64_t first = 0;
        for (uint32_t block : { 128u, 1u, 37u, 64u, 4096u })
        {
            Host host;
            Instance p (library, &host.clap);
            p.activate (48000.0, block);
            clearOut();
            p.render (frames, block, events, L, R);
            const uint64_t h = hashOf (L, R);
            if (block == 128)
                first = h, check (finite (L) && finite (R) && peakOf (L) > 0.05f, "passage %d sounds", passage);
            else
                check (h == first, "passage %d: block %u gives the same output as 128", passage, block);
        }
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

void testNoteAddresses()
{
    testName = "note addresses";
    Host host;
    constexpr uint32_t firstEnd = 2051, lastEnd = 6163, frames = 10163;
    const auto first = on (0, 60, 0.9, 0, 10);
    const auto second = on (257, 60, 0.9, 0, 11);
    const auto endFirst = off (firstEnd, 60, 0, 10);
    const auto endSecond = off (lastEnd, 60, 0, 11);
    struct Trial
    {
        const char* name;
        Event first, second, end, finish;
        bool heldBetween;
    };
    const Trial trials[] {
        { "older ID released", first, second, endFirst, endSecond, true },
        { "newer ID released", first, second, off (firstEnd, 60, 0, 11), off (lastEnd, 60, 0, 10), true },
        { "older ID choked", first, second, choke (firstEnd, 60, 0, 10), endSecond, true },
        { "release by ID alone", first, second, off (firstEnd, -1, -1, 10), endSecond, true },
        { "choke by channel alone", first, on (257, 60, 0.9, 1, 11), choke (firstEnd, -1, 0), off (lastEnd, 60, 1, 11), true },
        { "wildcard ID releases both", first, second, off (firstEnd, 60), endSecond, false },
        { "explicit ID leaves an idless note held", on (0, 60), on (257, 60), endFirst, off (lastEnd, 60), true },
    };
    for (int mode = 0; mode < 3; ++mode)
        for (const auto& trial : trials)
        {
            Instance p (library, &host.clap);
            p.activate();
            clearOut();
            p.render (frames, 128, { param (0, id::playMode, mode), param (0, id::envMode, 1), param (0, id::decayRelease, 0),
                                     param (0, id::springMix, 0), param (0, id::percLevel, 0),
                                     trial.first, trial.second, trial.end, trial.finish }, L, R);
            check (peakOf (L, 1024, firstEnd) > 0.01f, "mode %d, %s: notes sound before release", mode, trial.name);
            const float between = peakOf (L, lastEnd - 1024, lastEnd);
            check (trial.heldBetween ? between > 0.01f : between < 1e-6f,
                   "mode %d, %s: expected %s before final release (peak %g)", mode, trial.name,
                   trial.heldBetween ? "a held note" : "silence", between);
            check (peakOf (L, frames - 1024) < 1e-6f && peakOf (R, frames - 1024) < 1e-6f,
                   "mode %d, %s: silent after final release", mode, trial.name);
        }

    Instance drone (library, &host.clap);
    drone.activate();
    clearOut();
    drone.render (frames, 128, { param (0, id::envMode, 2), param (0, id::springMix, 0), param (0, id::percLevel, 0),
                                 first, second, off (512, 60, 0, 10), off (1024, 60, 0, 11),
                                 choke (firstEnd, 60, 0, 10), choke (lastEnd, -1, -1, 11) }, L, R);
    check (peakOf (L, lastEnd - 1024, lastEnd) > 0.01f, "Drone stays latched after a choke of an older note on the same key");
    check (peakOf (L, frames - 1024) < 1e-6f && peakOf (R, frames - 1024) < 1e-6f,
           "Drone releases on a choke of the latching ID even after its note-off");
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
// Filter Drive at the top with a filter at full Resonance: each case ran away to infinity on 0.4.11 within a dozen notes
// (the saturation's damping was worked out from the last sample's coefficients), and stayed silent until opened again.
void testDrivenResonance()
{
    testName = "driven resonance";
    Host host;
    struct Case { float cutoff; int key; };
    for (const Case c : { Case { 0.80f, 72 }, Case { 0.85f, 36 }, Case { 0.85f, 48 }, Case { 0.85f, 72 }, Case { 0.90f, 60 }, Case { 0.90f, 72 } })
        for (int style = 0; style < 2; ++style) // Digital's filter, then with Reso Comp (Svf::runAnalog)
        {
            Instance a (library, &host.clap);
            check (a.preset ("wire-strike"), "Wire Strike loads");
            a.activate (44100.0, 128);
            std::vector<Event> events { param (0, a.id ("Filter Drive"), 1.0), param (0, a.id ("F2 Resonance"), 1.0),
                                        param (0, a.id ("F2 Cutoff"), c.cutoff), param (0, a.id ("Reso Comp"), style == 0 ? 0.0 : 0.5) };
            constexpr int notes = 14;
            for (int n = 0; n < notes; ++n)
                events.push_back (on (128 + (uint64_t) n * 17640, c.key, 1.0)), events.push_back (off (128 + (uint64_t) n * 17640 + 13230, c.key));
            clearOut();
            a.render (128 + notes * 17640, 128, events, L, R, nullptr);
            size_t bad = 0;
            for (float x : L)
                bad += ! std::isfinite (x);
            check (bad == 0 && peakOf (L) < 4.0f, "F2 at %.2f, key %d, Comp %d: every sample finite (%zu not, peak %g)", c.cutoff, c.key,
                   style, bad, bad == 0 ? peakOf (L) : 0.0f);
            check (peakOf (L, L.size() - 17640) > 1e-3f, "and the last note sounds (%g)", peakOf (L, L.size() - 17640));
        }
}

// At Spread 0 the Mono stack plays as loud as in a new instance whatever was played before: Spread moved away and back,
// a chord, another preset. (0.4.11: 5 to 13 dB quieter, until the project was opened again.)
void testMonoLevel()
{
    testName = "mono level";
    Host host;
    auto note = [&] (Instance& a, int key) { // a C3 held a second, its level once it stands; then silence
        const uint64_t at = a.framesDone;
        clearOut();
        a.render (48000 * 3, 128, { on (at + 4800, key, 0.8), off (at + 4800 + 48000, key) }, L, R, nullptr);
        double sum = 0.0;
        for (size_t i = 4800 + 9600; i < 4800 + 48000; ++i)
            sum += (double) L[i] * L[i];
        return 10.0 * std::log10 (sum / 38400.0 + 1e-12);
    };
    auto put = [&] (Instance& a, const char* name, double value) {
        clearOut();
        a.render (128, 128, { param (a.framesDone, a.id (name), value) }, L, R, nullptr);
    };
    for (int model = 0; model < 8; ++model)
    {
        Instance a (library, &host.clap);
        a.activate();
        put (a, "Model", model), put (a, "Spread", 0.0);
        const double fresh = note (a, 48);
        put (a, "Spread", 0.55), note (a, 48), put (a, "Spread", 0.0);
        const double back = note (a, 48);
        check (std::fabs (back - fresh) < 1.0, "model %d: Spread away and back, %.1f dB against %.1f new", model, back, fresh);
        put (a, "Play Mode", 1.0), note (a, 55), note (a, 41), put (a, "Play Mode", 0.0);
        const double chord = note (a, 48);
        check (std::fabs (chord - fresh) < 1.0, "model %d: after chords, %.1f dB against %.1f new", model, chord, fresh);
    }
    Instance a (library, &host.clap), b (library, &host.clap);
    a.activate(), b.activate();
    check (a.preset ("chip-sequence") && b.preset ("wire-strike"), "both presets load");
    const double fresh = note (a, 48);
    note (b, 48), note (b, 48);
    b.preset ("chip-sequence");
    const double after = note (b, 48);
    check (std::fabs (after - fresh) < 1.0, "Chip Sequence after Wire Strike: %.1f dB against %.1f new", after, fresh);
}

// A state or a preset loaded over a held Mono note at Spread 0 leaves its eight phases where they are: put back together
// under the note they jumped (0.15 on 0.4.12's first build). The next note from silence plays at the full level.
void testLoadOverMono()
{
    testName = "load over mono";
    Host host;
    const auto steepest = [] (size_t from, size_t to) {
        float s = 0.0f;
        for (size_t i = from; i < to; ++i)
            s = std::max (s, std::fabs (L[i] - L[i - 1]));
        return s;
    };
    const auto rms = [] (size_t from, size_t to) {
        double sum = 0.0;
        for (size_t i = from; i < to; ++i)
            sum += (double) L[i] * L[i];
        return 10.0 * std::log10 (sum / (double) (to - from) + 1e-12);
    };
    const auto set = [] (Instance& a, const char* name, double value) { return param (a.framesDone, a.id (name), value); };
    for (int model = 0; model < 7; ++model) // Noise steps this much by itself
    {
        Instance a (library, &host.clap), b (library, &host.clap);
        a.activate(), b.activate();
        clearOut();
        b.render (128, 128, { set (b, "Model", model), set (b, "Spread", 0.0), set (b, "Decay/Release", 0.1) }, L, R, nullptr);
        b.render (48000, 128, { on (b.framesDone, 48, 0.8) }, L, R, nullptr);
        const double fresh = rms (24000, 48000);
        clearOut();
        a.render (128, 128, { set (a, "Model", model), set (a, "Spread", 0.4), set (a, "Decay/Release", 0.1) }, L, R, nullptr);
        a.render (48000, 128, { on (a.framesDone, 48, 0.8) }, L, R, nullptr);
        a.render (24064, 128, { set (a, "Spread", 0.0) }, L, R, nullptr);
        const size_t at = L.size();
        check (a.load (a.save()), "model %d: the state that plays loads", model);
        a.render (24064, 128, {}, L, R, nullptr);
        const float step = steepest (at, at + 64), before = steepest (at - 9600, at);
        check (step < 1.5f * before, "model %d: no jump at a load over the note (%g, %g before it)", model, step, before);
        // Let go, and a new note as soon as nothing sounds, long before the instance is at rest.
        clearOut();
        a.render (4096, 128, { off (a.framesDone, 48) }, L, R, nullptr);
        clearOut();
        a.render (48000, 128, { on (a.framesDone, 48, 0.8) }, L, R, nullptr);
        const double after = rms (24000, 48000);
        check (std::fabs (after - fresh) < 1.0, "model %d: the next note, %.1f dB against %.1f new", model, after, fresh);
    }
    // Another preset, its model and all, over the first one's note: 0.08 is the new model's own start, 0.26 the jump.
    Instance a (library, &host.clap);
    check (a.preset ("init"), "Init loads");
    a.activate (44100.0);
    clearOut();
    a.render (44096, 128, { on (128, 48, 0.8) }, L, R, nullptr);
    const size_t at = L.size();
    check (a.preset ("chip-sequence"), "Chip Sequence loads over it");
    a.render (22016, 128, {}, L, R, nullptr);
    check (steepest (at, at + 64) < 0.13f, "Chip Sequence over Init's note: a step of %g", steepest (at, at + 64));
}

// Any note that starts from silent oscillators plays the Mono stack at its full level at Spread 0, whatever else still
// sounds and wherever it starts: a running pattern's step, a note over the percussion's tail, one with Spread's own move
// after it at its frame. (0.4.12's second build gathered the stack for the host's notes over a voice ended whole, only.)
// A note over sounding oscillators leaves the phases alone. The same at every block size.
void testMonoFromSilentOscillators()
{
    testName = "mono from silent oscillators";
    Host host;
    const auto level = [] (size_t from, size_t to) {
        double sum = 0.0;
        for (size_t i = from; i < to; ++i)
            sum += (double) L[i] * L[i];
        return 10.0 * std::log10 (sum / (double) (to - from) + 1e-12);
    };
    // Chip Sequence on its own clock, Spread away and back inside a step.
    for (const int64_t back : { 0, 1500, 4000, 9000 }) // 0: not moved
        for (const uint32_t block : { 128u, 1u, 37u, 4096u })
        {
            static double still;
            static uint64_t first;
            Instance a (library, &host.clap);
            check (a.preset ("chip-sequence"), "Chip Sequence loads");
            a.activate();
            std::vector<Event> events { param (0, a.id ("Seq Sync"), 1.0), param (0, a.id ("Seq Rate"), 100.0), param (0, a.id ("Decay/Release"), 0.25) };
            if (back > 0)
                events.push_back (param (50000, a.id ("Spread"), 0.4)), events.push_back (param (50000 + (uint64_t) back, a.id ("Spread"), 0.0));
            clearOut();
            a.render (48000 * 5, block, events, L, R, nullptr);
            const double now = level (48000 * 3, 48000 * 5);
            const uint64_t hash = hashOf (L, R);
            if (block == 128)
            {
                first = hash;
                if (back == 0)
                    still = now;
                check (now > -60.0 && std::fabs (now - still) < 1.0, "the pattern, Spread back after %d: %.1f dB against %.1f unmoved", (int) back, now, still);
            }
            check (hash == first, "the pattern, Spread back after %d: blocks of %u the same", (int) back, block);
        }
    // Two notes, the percussion still ringing under the second: Spread back under the first, or right after the second.
    for (int model = 0; model < 7; ++model)
    {
        double fresh = 0.0;
        for (int moved = 0; moved < 3; ++moved)
        {
            uint64_t first = 0;
            for (const uint32_t block : { 128u, 1u, 37u, 4096u })
            {
                if (block != 128u && model != 5)
                    continue;
                Instance a (library, &host.clap);
                a.activate();
                const uint32_t spread = a.id ("Spread");
                std::vector<Event> events { param (0, a.id ("Model"), model), param (0, spread, moved > 0 ? 0.4 : 0.0), param (0, a.id ("Perc Decay"), 0.8),
                                            param (0, a.id ("Decay/Release"), 0.05), on (128, 48, 0.8) };
                if (moved == 1)
                    events.push_back (param (20000, spread, 0.0));
                events.push_back (off (28800, 48)), events.push_back (on (38403, 48, 0.8));
                if (moved == 2)
                    events.push_back (param (38403, spread, 0.0));
                clearOut();
                a.render (48000 * 4, block, events, L, R, nullptr);
                const double now = level (48000 * 3, 48000 * 4);
                if (block == 128u)
                {
                    first = hashOf (L, R);
                    if (moved == 0)
                        fresh = now;
                    check (std::fabs (now - fresh) < 1.0, "model %d over the percussion's tail, case %d: %.1f dB against %.1f", model, moved, now, fresh);
                }
                check (hashOf (L, R) == first, "model %d, case %d: blocks of %u the same", model, moved, block);
            }
        }
    }
    // A Drone latched from silence.
    for (int model = 0; model < 7; ++model)
    {
        double told[2];
        for (int moved = 0; moved < 2; ++moved)
        {
            Instance a (library, &host.clap);
            a.activate();
            clearOut();
            a.render (48000 * 4, 128, { param (0, a.id ("Model"), model), param (0, a.id ("Spread"), 0.4 * moved), param (0, a.id ("Decay/Release"), 0.05),
                                        on (128, 48, 0.8), off (28800, 48), param (72000, a.id ("Spread"), 0.0), param (72000, a.id ("Env Mode"), 2.0),
                                        on (96000, 48, 0.8) }, L, R, nullptr);
            told[moved] = level (48000 * 3, 48000 * 4);
        }
        check (told[0] > -60.0 && std::fabs (told[1] - told[0]) < 1.0, "model %d, a Drone from silence: %.1f dB against %.1f", model, told[1], told[0]);
    }
    // Over sounding oscillators: a key again while its note is held, then over a latched Drone whose envelope has ended.
    for (const double envMode : { 1.0, 2.0 })
        for (int model = 0; model < 7; ++model)
        {
            Instance a (library, &host.clap);
            a.activate();
            clearOut();
            a.render (96000, 128, { param (0, a.id ("Model"), model), param (0, a.id ("Env Mode"), envMode), param (0, a.id ("Perc Level"), 0.0),
                                    param (0, a.id ("Decay/Release"), 0.2), param (0, a.id ("Spread"), 0.4), on (128, 48, 0.8),
                                    param (48000, a.id ("Spread"), 0.0), on (72005, 48, 0.8) }, L, R, nullptr);
            float step = 0.0f, before = 0.0f;
            for (size_t i = 62000; i < 72005 + 128; ++i)
            {
                float& most = i < 72004 ? before : step;
                most = std::max (most, std::fabs (L[i] - L[i - 1]));
            }
            check (before > 1e-4f && step < 1.5f * before, "model %d, Env Mode %g: no jump at a note over the sound (%g, %g before it)", model, envMode, step, before);
        }
}

// A velocity that is not a number plays as 0. (Through 0.4.11 it stayed in the voice, and no note sounded after it.)
void testVelocityNotANumber()
{
    testName = "velocity not a number";
    Host host;
    for (int envMode = 0; envMode < 3; ++envMode)
        for (int playMode = 0; playMode < 3; ++playMode)
        {
            Instance a (library, &host.clap);
            a.activate();
            clearOut();
            a.render (128, 128, { param (0, a.id ("Env Mode"), envMode), param (0, a.id ("Play Mode"), playMode) }, L, R, nullptr);
            a.render (24064, 128, { on (a.framesDone, 48, (double) NAN), off (a.framesDone + 12000, 48) }, L, R, nullptr);
            clearOut();
            a.render (24064, 128, { on (a.framesDone, 50, 0.8), off (a.framesDone + 12000, 50) }, L, R, nullptr);
            check (std::all_of (L.begin(), L.end(), [] (float x) { return std::isfinite (x); }) && peakOf (L) > 1e-3f,
                   "Env Mode %d, Play Mode %d: the next note sounds, every sample finite", envMode, playMode);
        }
}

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

// org.sixteen.transpose/1 (0.4.13): the host's track transpose, kept out of the keys because in Sequence a key picks a
// step. Every note, chord and step started after a call plays that much higher; what sounds keeps its pitch, offs name
// the keys as they came, and nothing of it is saved or told to the host.
void testTranspose()
{
    testName = "transpose";
    constexpr int never = 1000;
    // Renders 60,000 frames, the call made between two blocks at `callAt`; `state` checks the saved bytes around it.
    auto play = [&] (const std::vector<Event>& events, int semitones, uint64_t callAt = 0, uint32_t block = 128) {
        Host host;
        Instance p (library, &host.clap);
        const auto* ext = static_cast<const sixteen_plugin_transpose_t*> (p.plugin->get_extension (p.plugin, SIXTEEN_EXT_TRANSPOSE));
        p.activate();
        clearOut();
        if (callAt != 0)
            p.render (callAt, block, events, L, R);
        const auto before = p.save();
        const size_t told = p.sent.size();
        const int rescans = host.rescans, dirties = host.dirties;
        if (semitones != never && ext != nullptr)
            ext->set_transpose (p.plugin, semitones);
        check (p.save() == before && p.sent.size() == told && host.rescans == rescans && host.dirties == dirties,
               "a call saves nothing and tells the host nothing");
        p.render (60000 - callAt, block, events, L, R);
        return hashOf (L, R);
    };
    {
        Host host;
        Instance p (library, &host.clap);
        const auto* ext = static_cast<const sixteen_plugin_transpose_t*> (p.plugin->get_extension (p.plugin, SIXTEEN_EXT_TRANSPOSE));
        check (ext != nullptr && ext->struct_size >= sizeof (sixteen_plugin_transpose_t) && ext->version == SIXTEEN_TRANSPOSE_VERSION
                   && ext->set_transpose != nullptr,
               "org.sixteen.transpose/1");
        if (ext == nullptr)
            return;
        ext->set_transpose (nullptr, 3); // (ignored)
    }
    const std::vector<Event> mono { on (100, 60), on (15000, 55), off (22000, 55), off (40000, 60) };
    const std::vector<Event> monoUp { on (100, 65), on (15000, 60), off (22000, 60), off (40000, 65) };
    const std::vector<Event> chord { param (0, id::playMode, 1), on (100, 55), on (100, 58), on (9000, 62), off (30000, 55), off (30000, 58), off (41000, 62) };
    const std::vector<Event> chordDown { param (0, id::playMode, 1), on (100, 48), on (100, 51), on (9000, 55), off (30000, 48), off (30000, 51), off (41000, 55) };
    // The sequence with every Step Pitch set, `by` semitones up, and steps auditioned by the keys (the same keys).
    auto sequence = [] (double by, bool runs) {
        std::vector<Event> e { param (0, id::playMode, 2), param (0, id::seqRun, runs ? 1 : 0), param (0, id::clockDiv, 5) };
        const double pitch[8] = { 0, 3, 7, -5, 10, -12, 5, 2 };
        for (uint32_t s = 0; s < 8; ++s)
            e.push_back (param (0, id::step1Pitch + 3 * s, pitch[s] + by));
        if (! runs)
            for (int k = 0; k < 6; ++k)
                e.push_back (on ((uint64_t) (100 + 9000 * k), 36 + k)), e.push_back (off ((uint64_t) (6000 + 9000 * k), 36 + k));
        return e;
    };
    check (play (busyEvents(), 0) == play (busyEvents(), never) && play (mono, 0) == play (mono, never) && play (chord, 0) == play (chord, never)
               && play (sequence (0, true), 0) == play (sequence (0, true), never),
           "0 semitones: to the bit as without the call");
    check (play (mono, 5) == play (monoUp, never), "Mono: a key sounds as the transposed key");
    check (play (chord, -7) == play (chordDown, never), "Chord: so do a chord's");
    check (play (mono, 5) != play (mono, never), "Mono: and not as the key that was sent");
    check (play (sequence (0, true), 12) == play (sequence (12, true), never), "Sequence: its own steps an octave up");
    check (play (sequence (0, false), 5) == play (sequence (5, false), never), "Sequence: a key picks the same step, and it sounds 5 semitones up");
    check (play (sequence (0, false), 5) != play (sequence (0, false), never), "(the audition does move)");
    // A call while notes are held: they keep their pitch, and their offs still let go of them.
    const std::vector<Event> held { on (100, 60), off (30000, 60) };
    check (play (held, 7, 12800) == play (held, never), "Mono: a held note keeps its pitch, and its off ends it");
    const std::vector<Event> heldChord { param (0, id::playMode, 1), on (100, 55), on (100, 58), off (30000, 55), off (30000, 58) };
    check (play (heldChord, 7, 12800) == play (heldChord, never), "Chord: so do held notes");
    // Not a setting of the plug-in's: a state or a preset loaded leaves it, a new instance starts at 0.
    {
        Host host;
        Instance p (library, &host.clap);
        const auto* ext = static_cast<const sixteen_plugin_transpose_t*> (p.plugin->get_extension (p.plugin, SIXTEEN_EXT_TRANSPOSE));
        const auto bytes = p.save();
        p.activate();
        ext->set_transpose (p.plugin, 5);
        check (p.load (bytes), "a state loads");
        clearOut();
        p.render (60000, 128, mono, L, R);
        const uint64_t up = hashOf (L, R);
        Instance q (library, &host.clap);
        q.load (bytes);
        q.activate();
        clearOut();
        q.render (60000, 128, monoUp, L, R);
        check (hashOf (L, R) == up, "a state loaded leaves the transpose as it was");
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
#ifdef ECHELON_SP16
// What only an MPC host uses is not in the SP-16 build: no MPC page under either of its names, whatever the host offers.
void testScreen (const std::string&)
{
    testName = "screen";
    Host host;
    Instance a (library, &host.clap);
    check (a.plugin->get_extension (a.plugin, MELODEE_SCREEN_CLAP) == nullptr && a.plugin->get_extension (a.plugin, "sample.screen/1") == nullptr,
           "no MPC page in the SP-16 build");
    a.activate();
    clearOut();
    a.render (4800, 128, { on (0, 60) }, L, R, nullptr);
    check (peakOf (L) > 0.01f && host.redraws == 0 && host.keyCalls == 0, "and nothing asked of the MPC's screen host (%d redraws, %d keys)",
           host.redraws, host.keyCalls);
}
#else
// The MPC's page (melodee.screen/1): it draws, answers the wheel, Push, Shift+Push and Minus / Plus, names K1-K3 on
// every page, tells the host what it changes and plays what it presses; a partial repaint equals a whole one; at rest it
// asks for no paint.
void testScreen (const std::string& folder)
{
    testName = "screen";
    Host host;
    Instance a (library, &host.clap);
    a.activate();
    const auto* screen = static_cast<const melodee_screen_t*> (a.plugin->get_extension (a.plugin, MELODEE_SCREEN_CLAP));
    check (screen != nullptr && a.plugin->get_extension (a.plugin, "sample.screen/1") == screen, "the page, under both names");
    if (screen == nullptr)
        return;
    std::vector<uint32_t> pixels (320 * 218, 0), fresh (320 * 218, 0);
    melodee_screen_frame_t frame {};
    frame.pixels = pixels.data();
    frame.width = 320, frame.height = 218, frame.stride = 320, frame.area = MELODEE_SCREEN_PAGE, frame.colour = 0x00ff8a3du;
    for (int k = 0; k < 3; ++k)
        frame.pots[k] = -1, frame.pots_live[k] = 1;
    uint64_t now = 1000;
    auto paint = [&] (bool whole = false) { frame.redraw_all = whole ? 1u : 0u, frame.time_ms = now; return screen->draw (a.plugin, &frame); };
    auto shot = [&] (const char* name) {
        paint (true);
        if (! folder.empty())
            writePng ((folder + "/screen-" + name + ".png").c_str(), pixels.data(), 320, 218, 320, 2);
    };
    auto in = [&] (uint32_t kind, int value = 0, bool shift = false) { melodee_screen_input_t e { kind, value, shift ? 1u : 0u }; return screen->input (a.plugin, &e); };
    auto knobs = [&] () { std::vector<uint32_t> ids (3); screen->controls (a.plugin, ids.data()); return ids; };
    auto block = [&] (uint64_t frames, bool playing = false) {
        clearOut();
        a.render (frames, 128, {}, L, R, playing ? Transport (songFromTop) : Transport (nullptr));
        now += frames * 1000 / 48000;
    };
    // A partial repaint (on the last picture) equals a whole repaint into another buffer, pixel for pixel.
    auto partialIsWhole = [&] (const char* when) {
        paint();
        std::fill (fresh.begin(), fresh.end(), 0x00123456u);
        frame.pixels = fresh.data();
        paint (true);
        frame.pixels = pixels.data();
        int differ = 0;
        for (size_t i = 0; i < pixels.size(); ++i)
            differ += (pixels[i] & 0xffffffu) != (fresh[i] & 0xffffffu);
        check (differ == 0, "%s: a partial repaint equals a whole one (%d pixels differ)", when, differ);
    };
    // Values the host sets, in one block.
    auto set = [&] (std::vector<std::pair<uint32_t, double>> values) {
        std::vector<Event> e;
        for (const auto& v : values)
            e.push_back (param (a.framesDone, v.first, v.second));
        clearOut();
        a.render (128, 128, e, L, R, nullptr);
        now += 3;
    };
    const uint32_t none = MELODEE_SCREEN_NO_CONTROL;
    auto expect = [&] (std::vector<uint32_t> want, const char* where) { check (knobs() == want, "%s: K1-K3", where); };

    // It draws, and asks for its next pose while it animates.
    int before = host.redraws;
    check (paint (true), "the first paint draws");
    check (host.redraws > before, "it asks for its next pose while it animates");
    partialIsWhole ("PLAY at rest");
    shot ("play");
    // K1-K3 on every page, Minus / Plus stopping at both ends.
    expect ({ id::spread, id::character, id::f1Cutoff }, "PLAY");
    check (! in (MELODEE_SCREEN_STEP, -1), "Minus stops at PLAY");
    const std::vector<std::vector<uint32_t>> pages {
        { id::step1Pitch, id::step1Gate, id::step1Gate + 1 }, { id::step1Pitch, id::character, id::f1Cutoff },
        { id::playMode, id::model, id::tune }, { id::oscLevel, id::percLevel, id::mixerDrive }, { id::f1Mode, id::f1Cutoff, id::f1Resonance },
        { id::envMode, id::attack, id::decayRelease }, { id::lfoShape, id::lfoRate, id::lfoSync }, { id::springMix, id::springReturn, none },
        { id::seqRun, id::seqRate, id::clockDiv } };
    const char* names[] = { "steps", "keys", "voice", "mix", "filter", "env", "mod", "spring", "seq" };
    for (size_t i = 0; i < pages.size(); ++i)
    {
        check (in (MELODEE_SCREEN_STEP, 1), "Plus to %s", names[i]);
        expect (pages[i], names[i]);
        partialIsWhole (names[i]);
        shot (names[i]);
        if (std::strcmp (names[i], "filter") == 0) // 0.4.8: Filter Style's row under the two filters
        {
            check (in (MELODEE_SCREEN_WHEEL, 6), "the FILTER cursor to Filter Style");
            expect ({ id::filterStyle, id::filterDrive, id::resoComp }, "FILTER at Filter Style");
            partialIsWhole ("filter at Filter Style");
            shot ("filter-style");
            check (in (MELODEE_SCREEN_WHEEL, -6), "and back to F1 Mode");
        }
    }
    check (! in (MELODEE_SCREEN_STEP, 1), "Plus stops at SEQ");
    check (in (MELODEE_SCREEN_WHEEL, 8), "the SEQ cursor to Quantize");
    expect ({ id::quantize, none, none }, "SEQ at Quantize (then Preview and Reset, buttons)");
    paint();
    // At rest: stopped and untouched for 4 s, it asks for no paint, and a paint of the same pose touches nothing. (A block
    // first: the first after activation publishes the audio side's state, which asks for a paint of its own.)
    block (128);
    now += 4100;
    paint();
    before = host.redraws;
    std::fill (fresh.begin(), fresh.end(), 0u);
    const auto kept = pixels;
    check (! paint() && pixels == kept, "at rest a paint draws nothing");
    check (host.redraws == before, "at rest it asks for no paint (%d)", host.redraws - before);
    // A value moved from outside (automation) asks for a paint, and the page shows it.
    before = host.redraws;
    clearOut();
    a.render (128, 128, { param (a.framesDone, id::quantize, 3.0) }, L, R, nullptr);
    check (host.redraws > before, "a value from the host asks for a paint");
    check (paint(), "and the page shows it");

    // SEQ's editing: Push edits, the wheel changes Quantize, the host is told at once and at the next block.
    // Minus from SEQ's Quantize (its row 8): SPRING starts at its first row (it has 7: no row 8 to read past).
    check (in (MELODEE_SCREEN_STEP, -1), "Minus to SPRING");
    expect ({ id::springMix, id::springReturn, none }, "SPRING, entered from SEQ's last rows");
    // While a value is edited, Minus / Plus take its coarse step, a sixteenth of its range.
    {
        const double mix = a.value ("Spring Mix");
        check (in (MELODEE_SCREEN_PUSH) && in (MELODEE_SCREEN_STEP, 1), "Push edits Spring Mix, Plus steps it");
        check (std::fabs (a.value ("Spring Mix") - (mix + 1.0 / 16.0)) < 1e-6, "a sixteenth up (%g to %g)", mix, a.value ("Spring Mix"));
        check (in (MELODEE_SCREEN_PUSH), "Push ends the edit");
        set ({ { id::springMix, mix } });
    }
    for (int i = 0; i < 6; ++i)
        in (MELODEE_SCREEN_STEP, -1); // to KEYS
    check (in (MELODEE_SCREEN_STEP, -1) && in (MELODEE_SCREEN_STEP, -1), "Minus back to PLAY");
    expect ({ id::spread, id::character, id::f1Cutoff }, "PLAY again");

    // PLAY: Push on MDL picks the next model and auditions C4.
    const int rescansBefore = host.rescans, flushesBefore = host.flushes;
    before = host.runs;
    check (in (MELODEE_SCREEN_PUSH), "Push on MDL");
    check (a.value ("Model") == 1.0, "the next model, Strings (%g)", a.value ("Model"));
    check (host.rescans > rescansBefore && host.flushes > flushesBefore && host.runs > before, "the host is told and asked to run");
    a.told.clear();
    block (4800);
    check (std::any_of (a.told.begin(), a.told.end(), [] (auto& v) { return v.first == id::model && v.second == 1.0; }), "the next block reports Model");
    check (peakOf (L) > 0.01f, "the audition sounds (%g)", peakOf (L));
    block (48000);
    // The page's edit and the host's own value of one parameter in the same block: the engine ends on the host's, so the
    // page's older one is not told after it.
    {
        const double was = a.value ("Model");
        check (in (MELODEE_SCREEN_PUSH) && a.value ("Model") != was, "Push on MODEL again");
        a.told.clear();
        set ({ { id::model, 5.0 } });
        const auto told = std::find_if (a.told.rbegin(), a.told.rend(), [] (auto& v) { return v.first == id::model; });
        check (a.value ("Model") == 5.0 && (told == a.told.rend() || told->second == 5.0), "a pot's value in the page edit's block stands (told %g)",
               told == a.told.rend() ? 5.0 : told->second);
        in (MELODEE_SCREEN_PUSH), set ({ { id::spread, a.value ("Spread") } });
        check (std::any_of (a.told.begin(), a.told.end(), [] (auto& v) { return v.first == id::model && v.second == 6.0; }),
               "another parameter's value leaves the page's report be");
        set ({ { id::model, was } });
        block (48000);
    }
    // ENV: AR to Drone latches the drone at once (D1), which every page shows; Shift+Push lets it go.
    check (in (MELODEE_SCREEN_WHEEL, 2) && in (MELODEE_SCREEN_WHEEL, 1) && ! in (MELODEE_SCREEN_WHEEL, 1) && in (MELODEE_SCREEN_WHEEL, -1),
           "the wheel to ENV, on to PING (stopping there) and back");
    check (in (MELODEE_SCREEN_PUSH), "Push on ENV");
    check (a.value ("Env Mode") == 2.0, "Env Mode Drone (%g)", a.value ("Env Mode"));
    paint(); // drawn before the block that latches it
    block (128);
    partialIsWhole ("the ENV chip, once the Drone latches");
    block (48000);
    check (peakOf (L, 24000) > 0.01f, "the drone holds (%g)", peakOf (L, 24000));
    paint();
    check (host.keys == MELODEE_SCREEN_KEY_ERASE, "a held Drone takes ERASE (%u)", host.keys);
    check ((pixels[16 * 320 + 112 + 20] & 0xffffffu) == 0xff2e7eu, "the masthead's tag turns Plasma Crimson (DRONE!)");
    shot ("play-drone");
    frame.shift = 1;
    shot ("play-shift");
    frame.shift = 0;
    check (in (MELODEE_SCREEN_PUSH, 0, true), "Shift+Push releases the drone");
    block (48000 * 3);
    check (peakOf (L, 48000 * 2) < 1e-3f, "and it dies away (%g)", peakOf (L, 48000 * 2));
    paint();
    check (host.keys == 0, "and gives ERASE back (%u)", host.keys);
    check (! in (MELODEE_SCREEN_ERASE), "ERASE with nothing to remove does nothing");
    check ((pixels[16 * 320 + 112 + 20] & 0xffffffu) == 0xd6ff1fu, "the tag is Acid Volt again");
    // Shift+Push with no drone held pings the spring.
    check (in (MELODEE_SCREEN_PUSH, 0, true), "Shift+Push pings");
    block (9600);
    check (peakOf (L) > 1e-3f, "the spring rings (%g)", peakOf (L));
    block (48000 * 2);
    // So does Push on PING, past ENV: the way in where the host keeps Shift+Push for Back (hdslaveOS).
    block (48000 * 2);
    check (peakOf (L) < 1e-3f, "the ring has died away (%g)", peakOf (L));
    check (in (MELODEE_SCREEN_WHEEL, 1), "the wheel on to PING");
    expect ({ id::spread, id::character, id::f1Cutoff }, "PLAY on PING");
    partialIsWhole ("PLAY on PING");
    shot ("play-ping");
    {
        const double chipsBefore[3] = { a.value ("Model"), a.value ("Play Mode"), a.value ("Env Mode") };
        check (in (MELODEE_SCREEN_PUSH), "Push on PING");
        block (9600);
        check (peakOf (L) > 1e-3f, "the spring rings again (%g)", peakOf (L));
        check (a.value ("Model") == chipsBefore[0] && a.value ("Play Mode") == chipsBefore[1] && a.value ("Env Mode") == chipsBefore[2],
               "and no chip moves (%g %g %g)", a.value ("Model"), a.value ("Play Mode"), a.value ("Env Mode"));
    }
    block (48000 * 2);
    check (in (MELODEE_SCREEN_WHEEL, -1), "back to ENV");
    set ({ { id::envMode, 1.0 }, { id::model, 0.0 } });

    // STEPS: pick step 3, audition it; copy it, paste it to step 5, undo.
    check (in (MELODEE_SCREEN_STEP, 1), "Plus to STEPS");
    check (in (MELODEE_SCREEN_WHEEL, 2), "the wheel picks step 3");
    expect ({ id::step1Pitch + 6, id::step1Gate + 6, id::step1Gate + 7 }, "STEPS, step 3");
    check (in (MELODEE_SCREEN_PUSH), "Push auditions step 3");
    block (4800);
    check (peakOf (L) > 0.01f, "step 3 sounds (%g)", peakOf (L));
    block (48000);
    set ({ { id::step1Pitch + 6, -5.0 }, { id::step1Gate + 6, 3.0 }, { id::step1Gate + 7, 0.5 } });
    check (in (MELODEE_SCREEN_PUSH, 0, true) && in (MELODEE_SCREEN_PUSH), "Shift+Push, Copy");
    check (in (MELODEE_SCREEN_WHEEL, 2), "the wheel to step 5");
    check (in (MELODEE_SCREEN_PUSH, 0, true), "Shift+Push opens the menu");
    shot ("steps-menu");
    check (in (MELODEE_SCREEN_PUSH), "Paste to Step 5");
    check (a.value ("Step 5 Pitch") == -5.0 && a.value ("Step 5 Gate Type") == 3.0 && a.value ("Step 5 Velocity") == 0.5, "step 5 is step 3");
    block (128);
    check (in (MELODEE_SCREEN_PUSH, 0, true) && in (MELODEE_SCREEN_WHEEL, 1) && in (MELODEE_SCREEN_PUSH), "Undo Paste");
    check (a.value ("Step 5 Pitch") == 7.0 && a.value ("Step 5 Gate Type") == 1.0 && std::fabs (a.value ("Step 5 Velocity") - 100.0 / 127.0) < 1e-6,
           "step 5 as it was (%g %g %g)", a.value ("Step 5 Pitch"), a.value ("Step 5 Gate Type"), a.value ("Step 5 Velocity"));
    // A held Drone: Shift+Push lets it go with the menu open too, and runs no menu row.
    {
        check (in (MELODEE_SCREEN_PUSH, 0, true), "Shift+Push opens the menu, on Paste");
        set ({ { id::envMode, 2.0 } });
        clearOut();
        a.render (4800, 128, { on (a.framesDone, 48), off (a.framesDone + 2400, 48) }, L, R, nullptr);
        now += 100;
        paint();
        check ((pixels[16 * 320 + 112 + 20] & 0xffffffu) == 0xff2e7eu, "a note latched the Drone");
        check (in (MELODEE_SCREEN_PUSH, 0, true), "Shift+Push with the menu open");
        block (128);
        paint();
        check ((pixels[16 * 320 + 112 + 20] & 0xffffffu) == 0xd6ff1fu, "lets go of the Drone");
        check (a.value ("Step 5 Pitch") == 7.0, "and pastes nothing (%g)", a.value ("Step 5 Pitch"));
        set ({ { id::envMode, 1.0 } });
        block (48000 * 2);
    }
    partialIsWhole ("STEPS after the menu");
    shot ("steps-pasted");

    // The way in without Shift+Push (hdslaveOS keeps it for Back): one detent past step 8 is the MENU stop. Its Copy
    // and Paste arm the next Push on a step (the stop reads CANCEL meanwhile); Undo and Close act at once.
    {
        auto stepIs = [&] (int step, double pitch, double gate, double velocity) {
            char name[3][32];
            std::snprintf (name[0], 32, "Step %d Pitch", step), std::snprintf (name[1], 32, "Step %d Gate Type", step);
            std::snprintf (name[2], 32, "Step %d Velocity", step);
            return a.value (name[0]) == pitch && a.value (name[1]) == gate && std::fabs (a.value (name[2]) - velocity) < 1e-6;
        };
        auto stepKnobs = [&] (int step) { const uint32_t s = (uint32_t) (step - 1) * 3; return std::vector<uint32_t> { id::step1Pitch + s, id::step1Gate + s, id::step1Gate + s + 1 }; };
        auto silent = [&] (const char* what) { block (4800); check (peakOf (L) < 1e-4f, "%s plays nothing (%g)", what, peakOf (L)); };
        auto sounds = [&] (const char* what) { block (4800); check (peakOf (L) > 0.01f, "%s sounds (%g)", what, peakOf (L)); block (48000); };
        const double voice = 100.0 / 127.0;
        set ({ { id::step1Pitch + 3, -7.0 }, { id::step1Gate + 3, 3.0 }, { id::step1Gate + 4, 0.25 } }); // step 2, Both
        block (48000);
        check (in (MELODEE_SCREEN_WHEEL, 3) && in (MELODEE_SCREEN_WHEEL, 1), "the wheel from step 5 to 8, then past it");
        check (! in (MELODEE_SCREEN_WHEEL, 1), "and it stops on MENU");
        expect (stepKnobs (8), "on the stop, K1-K3 stay on step 8");
        partialIsWhole ("STEPS on the stop");
        shot ("steps-stop");
        check (in (MELODEE_SCREEN_WHEEL, -1), "one back is step 8");
        expect (stepKnobs (8), "step 8");
        check (in (MELODEE_SCREEN_WHEEL, 1) && in (MELODEE_SCREEN_WHEEL, -3), "the stop again, and three back");
        expect (stepKnobs (6), "three back from the stop, step 6");
        // Copy step 2: Push opens the menu on Paste (a copy is held), Copy arms it, the cursor comes back on step 8.
        check (in (MELODEE_SCREEN_WHEEL, 3), "the stop from step 6");
        check (in (MELODEE_SCREEN_PUSH) && in (MELODEE_SCREEN_WHEEL, -1) && ! in (MELODEE_SCREEN_WHEEL, -1), "Push opens the menu; the wheel up to Copy, the top");
        shot ("steps-stop-menu");
        check (in (MELODEE_SCREEN_PUSH), "Copy a Step arms the next Push");
        expect (stepKnobs (8), "armed, the cursor on step 8");
        partialIsWhole ("STEPS armed to copy");
        shot ("steps-armed-copy");
        check (in (MELODEE_SCREEN_WHEEL, -6) && in (MELODEE_SCREEN_PUSH), "the wheel to step 2, Push copies it");
        silent ("copying");
        check (stepIs (2, -7.0, 3.0, 0.25) && stepIs (6, 9.0, 1.0, voice), "and changes no step");
        check (in (MELODEE_SCREEN_PUSH), "the next Push on step 2");
        sounds ("auditions again: step 2");
        // Paste onto step 6, then undo it.
        check (in (MELODEE_SCREEN_WHEEL, 7) && in (MELODEE_SCREEN_PUSH) && in (MELODEE_SCREEN_PUSH), "the stop, its menu on Paste, Paste to a Step");
        check (in (MELODEE_SCREEN_WHEEL, -2) && in (MELODEE_SCREEN_PUSH), "the wheel to step 6, Push pastes");
        silent ("pasting");
        check (stepIs (6, -7.0, 3.0, 0.25), "step 6 is step 2 (%g %g %g)", a.value ("Step 6 Pitch"), a.value ("Step 6 Gate Type"), a.value ("Step 6 Velocity"));
        partialIsWhole ("STEPS pasted");
        check (in (MELODEE_SCREEN_PUSH), "the next Push on step 6");
        sounds ("auditions again: step 6");
        check (stepIs (6, -7.0, 3.0, 0.25), "and pastes nothing more");
        check (in (MELODEE_SCREEN_WHEEL, 3) && in (MELODEE_SCREEN_PUSH) && in (MELODEE_SCREEN_WHEEL, 1) && in (MELODEE_SCREEN_PUSH), "the stop, Undo Paste");
        check (stepIs (6, 9.0, 1.0, voice), "step 6 as it was (%g %g %g)", a.value ("Step 6 Pitch"), a.value ("Step 6 Gate Type"), a.value ("Step 6 Velocity"));
        // Nothing to undo now: that row stays open and does nothing; Close shuts the menu.
        check (in (MELODEE_SCREEN_PUSH) && in (MELODEE_SCREEN_WHEEL, 1) && ! in (MELODEE_SCREEN_PUSH), "Undo with nothing to undo does nothing");
        check (in (MELODEE_SCREEN_WHEEL, 1) && in (MELODEE_SCREEN_PUSH), "Close");
        check (stepIs (6, 9.0, 1.0, voice), "and step 6 stays");
        // CANCEL: armed to paste, the stop lets go of it; the next Push on step 8 auditions and pastes nothing.
        check (in (MELODEE_SCREEN_PUSH) && in (MELODEE_SCREEN_PUSH), "the menu again, Paste to a Step");
        check (in (MELODEE_SCREEN_WHEEL, 1), "the wheel onto the stop, now CANCEL");
        partialIsWhole ("STEPS on CANCEL");
        shot ("steps-cancel");
        check (in (MELODEE_SCREEN_PUSH), "Push on CANCEL");
        check (in (MELODEE_SCREEN_WHEEL, -1) && in (MELODEE_SCREEN_PUSH), "step 8, Push");
        sounds ("not armed: step 8");
        check (stepIs (8, 12.0, 1.0, voice), "step 8 as it was");
        // Another page lets go of it too.
        check (in (MELODEE_SCREEN_WHEEL, 1) && in (MELODEE_SCREEN_PUSH) && in (MELODEE_SCREEN_PUSH), "armed to paste again");
        check (in (MELODEE_SCREEN_STEP, 1) && in (MELODEE_SCREEN_STEP, -1), "Plus to KEYS and Minus back");
        expect (stepKnobs (8), "back on STEPS, step 8");
        check (in (MELODEE_SCREEN_PUSH), "Push on step 8");
        sounds ("not armed after a page: step 8");
        check (stepIs (8, 12.0, 1.0, voice), "step 8 still as it was");
        partialIsWhole ("STEPS after the stop");
    }

    // KEYS: Push latches key 1, which switches Play Mode to Chord and tells the host; Shift+Push clears.
    check (in (MELODEE_SCREEN_STEP, 1), "Plus to KEYS");
    check (in (MELODEE_SCREEN_PUSH), "Push latches key 1");
    a.told.clear();
    const int callbacksBefore = host.callbacks;
    block (4800);
    check (a.value ("Play Mode") == 1.0, "Play Mode is Chord (%g)", a.value ("Play Mode"));
    check (std::any_of (a.told.begin(), a.told.end(), [] (auto& v) { return v.first == id::playMode && v.second == 1.0; }), "and the host is told");
    check (host.callbacks > callbacksBefore, "and asked to read the values again");
    check (peakOf (L) > 0.01f, "key 1 sounds (%g)", peakOf (L));
    check (in (MELODEE_SCREEN_WHEEL, 2) && in (MELODEE_SCREEN_PUSH), "and key 3");
    block (9600);
    paint();
    shot ("keys-latched");
    partialIsWhole ("KEYS latched");
    check (host.keys == MELODEE_SCREEN_KEY_ERASE, "latched keys take ERASE on KEYS (%u)", host.keys);
    check (in (MELODEE_SCREEN_PUSH, 0, true), "Shift+Push clears the keys");
    block (48000 * 4);
    check (peakOf (L, 48000 * 3) < 1e-3f, "nothing keeps sounding (%g)", peakOf (L, 48000 * 3));
    paint();
    check (host.keys == 0, "no keys, no ERASE (%u)", host.keys);
    // ERASE clears them too (hdslaveOS keeps Shift+Push for Back).
    check (in (MELODEE_SCREEN_WHEEL, -2) && in (MELODEE_SCREEN_PUSH), "key 1 again");
    block (4800);
    check (peakOf (L) > 0.01f, "key 1 sounds (%g)", peakOf (L));
    paint();
    check (in (MELODEE_SCREEN_ERASE), "ERASE clears the keys");
    block (48000 * 4);
    check (peakOf (L, 48000 * 3) < 1e-3f, "and nothing keeps sounding (%g)", peakOf (L, 48000 * 3));
    paint();
    check (host.keys == 0 && a.value ("Play Mode") == 1.0, "ERASE given back; Play Mode stays Chord");

    // Playing: the page animates and the partial picture still equals the whole one.
    set ({ { id::playMode, 2.0 }, { id::seqRun, 1.0 } });
    for (int i = 0; i < 2; ++i)
        in (MELODEE_SCREEN_STEP, -1);
    frame.playing = 1;
    for (int i = 0; i < 5; ++i)
    {
        block (6000, true);
        before = host.redraws;
        paint();
        check (host.redraws > before, "playing, it asks for its next pose");
        partialIsWhole ("PLAY while the sequence plays");
    }
    shot ("play-sequence");
    // STEPS and SEQ while it plays: the playhead and the clock move, and the partial picture follows them.
    in (MELODEE_SCREEN_STEP, 1);
    for (int i = 0; i < 4; ++i)
        block (6000, true), partialIsWhole ("STEPS while the sequence plays");
    shot ("steps-playing");
    for (int i = 0; i < 8; ++i)
        in (MELODEE_SCREEN_STEP, 1);
    for (int i = 0; i < 3; ++i)
        block (6000, true), partialIsWhole ("SEQ while the sequence plays");
    // MOD's scope follows the LFO itself (a note held: the LFO runs while a voice sounds), with the steps still and every
    // route at zero, so nothing else on the page moves (Character, F1, the output's level).
    set ({ { id::playMode, 0.0 }, { id::seqRun, 0.0 }, { id::lfoRate, 0.8 }, { id::lfoShape, 0.0 }, { id::lfoToCharacter, 0.0 }, { id::envToCharacter, 0.0 },
           { id::envToF1, 0.0 }, { id::keyTrack, 0.0 }, { id::lfoToSpread, 0.0 }, { id::lfoToF2, 0.0 }, { id::lfoToPitch, 0.0 } });
    in (MELODEE_SCREEN_STEP, -1), in (MELODEE_SCREEN_STEP, -1); // SEQ to MOD
    clearOut();
    a.render (128, 128, { on (a.framesDone, 60) }, L, R, songFromTop);
    for (int i = 0; i < 3; ++i)
        block (1700, true), partialIsWhole ("MOD while the LFO moves"); // not a whole number of the LFO's cycles
    // PLAY, the note held and its surge over: the strands are drawn at the pose's time, so a paint between two poses
    // equals a whole one.
    for (int i = 0; i < 7; ++i)
        in (MELODEE_SCREEN_STEP, -1);
    block (24000, true);
    for (int i = 0; i < 3; ++i)
    {
        block (2400, true);
        partialIsWhole ("PLAY, a note held");
        now += 15; // within the same 40 ms pose, mostly
        partialIsWhole ("PLAY between two poses");
    }
    clearOut();
    a.render (128, 128, { off (a.framesDone, 60) }, L, R, nullptr);
    set ({ { id::playMode, 2.0 }, { id::seqRun, 1.0 } });
    for (int i = 0; i < 9; ++i)
        in (MELODEE_SCREEN_STEP, -1);
    frame.pots[0] = 20, frame.pots_live[0] = 0;
    shot ("play-pickup");
    frame.playing = 0;

    // A host with only melodee.screen-host/1 (hdslaveOS before 0.11): it still asks for paints, and the hints name
    // Shift+Push.
    Host older;
    older.offerKeys = false;
    Instance b (library, &older.clap);
    b.activate();
    frame.pixels = fresh.data();
    frame.redraw_all = 1;
    check (screen->draw (b.plugin, &frame) && older.redraws > 0 && older.keyCalls == 0, "the older host: paints asked for, no keys()");
    frame.pixels = pixels.data();

    // Holding SHIFT names the way in this host leaves: hdslaveOS (it offers keys()) keeps Shift+Push for Back, so PLAY,
    // STEPS and KEYS name the PING chip, the MENU stop and ERASE there, and Shift+Push elsewhere.
    for (int page = 0; page < 3; ++page)
    {
        std::vector<uint32_t> held[2];
        for (int keys = 0; keys < 2; ++keys)
        {
            Host other;
            other.offerKeys = keys == 1;
            Instance b (library, &other.clap);
            b.activate();
            const auto* s = static_cast<const melodee_screen_t*> (b.plugin->get_extension (b.plugin, MELODEE_SCREEN_CLAP));
            for (int i = 0; i < page; ++i)
            {
                melodee_screen_input_t e { MELODEE_SCREEN_STEP, 1, 0u };
                s->input (b.plugin, &e);
            }
            held[keys].assign (320 * 218, 0);
            melodee_screen_frame_t f = frame;
            f.pixels = held[keys].data(), f.shift = 1, f.redraw_all = 1, f.time_ms = 1000;
            s->draw (b.plugin, &f);
            if (keys == 1 && ! folder.empty())
                writePng ((folder + "/screen-shift-" + std::to_string (page) + ".png").c_str(), held[1].data(), 320, 218, 320, 2);
        }
        check (held[0] != held[1], "page %d: SHIFT's hint follows the host's keys", page);
    }
    // A host with only sample.screen-host/1 (the sample SDK's name for host 2's table): its keys() takes ERASE too.
    Host sampleSdk;
    sampleSdk.offerMelodee = false, sampleSdk.offerSample = true;
    Instance c (library, &sampleSdk.clap);
    c.activate();
    clearOut();
    c.render (128, 128, { param (0, id::envMode, 2.0) }, L, R, nullptr);
    c.render (4800, 128, { on (c.framesDone, 48) }, L, R, nullptr);
    frame.pixels = fresh.data();
    frame.redraw_all = 1, frame.time_ms = now;
    screen->draw (c.plugin, &frame);
    frame.pixels = pixels.data();
    check (sampleSdk.redraws > 0 && sampleSdk.keys == MELODEE_SCREEN_KEY_ERASE,
           "sample.screen-host/1: paints asked for, and a held Drone takes ERASE through its keys() (%u)", sampleSdk.keys);
}

#endif

// Both pages: a Push or tap that cycles the model while a Drone is held sounds the Drone on the new model, where it
// was; it plays no audition note (which would move it to C4). The same as the host setting the model.
void testDroneAudition()
{
    testName = "drone audition";
    for (int device = firstPage; device < 2; ++device)
    {
        std::vector<float> out[2];
        for (int run = 0; run < 2; ++run)
        {
            Host host;
            Instance a (library, &host.clap);
            a.activate();
            std::vector<float> l, r;
            a.render (128, 128, { param (0, id::envMode, 2.0) }, l, r, nullptr);
            a.render (24000, 128, { on (a.framesDone, 36), off (a.framesDone + 4800, 36) }, l, r, nullptr);
            std::vector<uint32_t> pixels ((size_t) 800 * 285, 0);
            if (run == 0 && device == 0)
            {
                const auto* screen = static_cast<const melodee_screen_t*> (a.plugin->get_extension (a.plugin, MELODEE_SCREEN_CLAP));
                melodee_screen_frame_t frame {};
                frame.pixels = pixels.data(), frame.width = 320, frame.height = 218, frame.stride = 320;
                frame.area = MELODEE_SCREEN_PAGE, frame.time_ms = 1000, frame.redraw_all = 1;
                screen->draw (a.plugin, &frame); // the page sees the Drone held
                melodee_screen_input_t push { MELODEE_SCREEN_PUSH, 0, 0 };
                screen->input (a.plugin, &push); // MDL: the next model
            }
            else if (run == 0)
            {
                const auto* ext = static_cast<const sixteen_plugin_screen_t*> (a.plugin->get_extension (a.plugin, SIXTEEN_EXT_SCREEN));
                ext->on_open (a.plugin, 780, 285);
                sixteen_screen_surface_t surface { sizeof (sixteen_screen_surface_t), SIXTEEN_SCREEN_VERSION, pixels.data(), 780, 285, 800, 1000, 0 };
                sixteen_screen_rect_t dirty[SIXTEEN_SCREEN_MAX_DIRTY];
                ext->render (a.plugin, &surface, true, dirty, SIXTEEN_SCREEN_MAX_DIRTY);
                ext->touch (a.plugin, SIXTEEN_TOUCH_DOWN, 100, 64);
                ext->touch (a.plugin, SIXTEEN_TOUCH_UP, 100, 64); // MODEL: the next model
            }
            std::vector<Event> e;
            if (run == 1)
                e.push_back (param (a.framesDone, id::model, 1.0));
            a.render (48000, 128, e, out[run], r, nullptr);
            check (a.value ("Model") == 1.0, "%s, run %d: the next model (%g)", device == 0 ? "MPC" : "SP-16", run, a.value ("Model"));
        }
        double diff = 0.0, sum = 0.0;
        for (size_t i = 0; i < out[0].size() && i < out[1].size(); ++i)
            diff += std::fabs (out[0][i] - out[1][i]), sum += std::fabs (out[1][i]);
        check (sum > 1.0 && diff <= 1e-6 * sum, "%s: the held Drone plays the new model where it was, as if the host set it (difference %.3g of %.3g)",
               device == 0 ? "MPC" : "SP-16", diff, sum);
    }
}

// Both pages: Ping's pulse starts at the first paint after the press, also when the page had rested since its last.
void testPingPulse()
{
    testName = "ping pulse";
    for (int device = firstPage; device < 2; ++device)
    {
        std::vector<uint32_t> seen[2];
        for (int run = 0; run < 2; ++run)
        {
            Host host;
            Instance a (library, &host.clap);
            a.activate();
            std::vector<float> l, r;
            a.render (128, 128, {}, l, r, nullptr);
            std::vector<uint32_t> pixels ((size_t) 800 * 285, 0);
            if (device == 0)
            {
                const auto* screen = static_cast<const melodee_screen_t*> (a.plugin->get_extension (a.plugin, MELODEE_SCREEN_CLAP));
                melodee_screen_frame_t frame {};
                frame.pixels = pixels.data(), frame.width = 320, frame.height = 218, frame.stride = 320, frame.area = MELODEE_SCREEN_PAGE;
                auto paint = [&] (uint64_t t, bool whole) { frame.time_ms = t, frame.redraw_all = whole; screen->draw (a.plugin, &frame); };
                paint (1000, true);
                paint (20000, false), paint (20001, false); // at rest
                // Shift+Push pings (no Drone held); the other run turns the wheel against PLAY's first chip (an input
                // that changes nothing).
                melodee_screen_input_t e { run == 0 ? (uint32_t) MELODEE_SCREEN_PUSH : (uint32_t) MELODEE_SCREEN_WHEEL, run == 0 ? 0 : -1, run == 0 ? 1u : 0u };
                screen->input (a.plugin, &e);
                for (uint64_t t = 30000; t <= 30200; t += 40)
                    paint (t, false);
                seen[run].assign (pixels.begin(), pixels.begin() + 320 * 218);
            }
            else
            {
                const auto* ext = static_cast<const sixteen_plugin_screen_t*> (a.plugin->get_extension (a.plugin, SIXTEEN_EXT_SCREEN));
                ext->on_open (a.plugin, 780, 285);
                sixteen_screen_surface_t surface { sizeof (sixteen_screen_surface_t), SIXTEEN_SCREEN_VERSION, pixels.data(), 780, 285, 800, 0, 0 };
                sixteen_screen_rect_t dirty[SIXTEEN_SCREEN_MAX_DIRTY];
                auto render = [&] (uint32_t t, bool whole) { surface.now_ms = t; ext->render (a.plugin, &surface, whole, dirty, SIXTEEN_SCREEN_MAX_DIRTY); };
                render (1000, true);
                render (20000, false), render (20001, false); // at rest
                // PING, or the PERFORM tab it is already on (a tap that changes nothing).
                const int x = run == 0 ? 552 + 30 : 232 + 30;
                ext->touch (a.plugin, SIXTEEN_TOUCH_DOWN, x, 20);
                ext->touch (a.plugin, SIXTEEN_TOUCH_UP, x, 20);
                for (uint32_t t = 30000; t <= 30200; t += 40)
                    render (t, false);
                seen[run] = pixels;
            }
        }
        int differ = 0;
        for (size_t i = 0; i < seen[0].size(); ++i)
            differ += seen[0][i] != seen[1][i];
        check (differ > 0, "%s: a Ping after a rest draws its pulse (%d pixels from the same poses without it)", device == 0 ? "MPC" : "SP-16", differ);
    }
}
} // namespace

// The SP-16's page (org.sixteen.screen/2 and /1) as DriftOS hosts it: dirty rectangles that hold every changed pixel
// and repaint to the same picture as a whole one, taps that act on release, the XY drag inside one pair of gestures,
// every other edit inside its own, the encoders' pages following the tab and the selection, mark_dirty once an edit is
// complete, and the queue waiting, in order, when the host refuses.
void testSp16 (const std::string& folder)
{
    testName = "sp16";
    Host host;
    Instance a (library, &host.clap);
    a.activate();
    const auto* ext = static_cast<const sixteen_plugin_screen_t*> (a.plugin->get_extension (a.plugin, SIXTEEN_EXT_SCREEN));
    const auto* v1 = static_cast<const sixteen_plugin_screen_v1_t*> (a.plugin->get_extension (a.plugin, SIXTEEN_EXT_SCREEN_V1));
    const auto* remote = static_cast<const clap_plugin_remote_controls*> (a.plugin->get_extension (a.plugin, CLAP_EXT_REMOTE_CONTROLS));
    check (ext != nullptr && ext->struct_size >= sizeof (sixteen_plugin_screen_t) && ext->version == SIXTEEN_SCREEN_VERSION
               && ext->preferred_size && ext->on_open && ext->on_close && ext->render && ext->touch && ext->selector_turn
               && ext->selector_push,
           "org.sixteen.screen/2, every call");
    check (v1 != nullptr && v1->render && v1->knobs, "org.sixteen.screen/1 beside it");
    check (remote != nullptr && remote->count (a.plugin) == 12, "twelve encoder pages");
    if (ext == nullptr || v1 == nullptr || remote == nullptr)
        return;
    {
        Host mpc;
        mpc.offerSixteen = false;
        Instance b (library, &mpc.clap);
        check (b.plugin->get_extension (b.plugin, CLAP_EXT_REMOTE_CONTROLS) == nullptr,
               "no encoder pages without the SP-16's screen host: the MPC's Edit list keeps the modules");
    }
    {
        Host idle;
        Instance b (library, &idle.clap); // not activated: no process or flush may come to hear the values
        ext->on_open (b.plugin, 780, 285);
        ext->touch (b.plugin, SIXTEEN_TOUCH_DOWN, 100, 64);
        ext->touch (b.plugin, SIXTEEN_TOUCH_UP, 100, 64);
        check (idle.rescans > 0, "inactive, a page edit asks the host to rescan the values");
        ext->on_close (b.plugin);
    }
    uint16_t pw = 0, ph = 0;
    check (ext->preferred_size (a.plugin, &pw, &ph) && pw == 780 && ph == 285, "it asks for 780 x 285");

    constexpr int W = 780, H = 285, S = 800; // a stride past the width: the gutter is never written
    std::vector<uint32_t> pixels ((size_t) S * H, 0), fresh ((size_t) S * H, 0);
    sixteen_screen_surface_t surface { sizeof (sixteen_screen_surface_t), SIXTEEN_SCREEN_VERSION, pixels.data(), W, H, S, 0, 0 };
    sixteen_screen_rect_t dirty[SIXTEEN_SCREEN_MAX_DIRTY] {};
    uint32_t now = 1000;
    auto render = [&] (bool whole = false) {
        surface.now_ms = now;
        return ext->render (a.plugin, &surface, whole, dirty, SIXTEEN_SCREEN_MAX_DIRTY);
    };
    auto shot = [&] (const char* name) {
        render (true);
        if (! folder.empty())
            writePng ((folder + "/sp16-" + name + ".png").c_str(), pixels.data(), W, H, S, 1);
    };
    auto touch = [&] (int phase, int x, int y) { return ext->touch (a.plugin, phase, x, y); };
    auto tap = [&] (int x, int y) {
        touch (SIXTEEN_TOUCH_DOWN, x, y);
        const bool used = touch (SIXTEEN_TOUCH_UP, x, y);
        now += 60;
        return used;
    };
    auto block = [&] (uint64_t frames = 128, bool playing = false) {
        clearOut();
        a.render (frames, 128, {}, L, R, playing ? Transport (songFromTop) : Transport (nullptr));
        now += (uint32_t) (frames * 1000 / 48000);
    };
    auto set = [&] (std::vector<std::pair<std::string, double>> values) {
        std::vector<Event> e;
        for (const auto& v : values)
            e.push_back (param (a.framesDone, a.id (v.first), v.second));
        clearOut();
        a.render (128, 128, e, L, R, nullptr);
        now += 3;
    };
    auto page = [&] (uint32_t index) {
        clap_remote_controls_page_t p {};
        p.page_id = 0xdead;
        const bool ok = remote->get (a.plugin, index, &p);
        if (! ok)
            p.page_id = 0xdead;
        return p;
    };
    auto inside = [&] (int x, int y, uint32_t n) {
        for (uint32_t i = 0; i < n; ++i)
            if (x >= dirty[i].x && y >= dirty[i].y && x < dirty[i].x + dirty[i].width && y < dirty[i].y + dirty[i].height)
                return true;
        return false;
    };
    // A partial repaint (on the kept picture) changes nothing outside its rectangles, and equals a whole repaint into
    // another surface, pixel for pixel; the stride's gutter stays as the host left it.
    auto partialIsWhole = [&] (const char* when) {
        const std::vector<uint32_t> before = pixels;
        const uint32_t n = render();
        int outside = 0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                outside += pixels[(size_t) y * S + x] != before[(size_t) y * S + x] && ! inside (x, y, n);
        check (n <= SIXTEEN_SCREEN_MAX_DIRTY && outside == 0, "%s: the rectangles (%u) hold every changed pixel (%d outside)", when, n, outside);
        std::fill (fresh.begin(), fresh.end(), 0x00123456u);
        surface.pixels = fresh.data();
        const uint32_t whole = render (true);
        surface.pixels = pixels.data();
        check (whole == 1 && dirty[0].x == 0 && dirty[0].y == 0 && dirty[0].width == W && dirty[0].height == H, "%s: a whole repaint is one rectangle, the canvas", when);
        int differ = 0, gutter = 0;
        for (int y = 0; y < H; ++y)
        {
            for (int x = 0; x < W; ++x)
                differ += pixels[(size_t) y * S + x] != fresh[(size_t) y * S + x];
            for (int x = W; x < S; ++x)
                gutter += pixels[(size_t) y * S + x] != 0u || fresh[(size_t) y * S + x] != 0x00123456u;
        }
        check (differ == 0, "%s: a partial repaint equals a whole one (%d pixels differ)", when, differ);
        check (gutter == 0, "%s: the stride's gutter is not written (%d pixels)", when, gutter);
    };
    // Each gesture the page sent is closed, after its values, and no value of a page edit is outside one.
    auto paired = [&] (const char* when) {
        std::map<clap_id, int> open;
        int bad = 0;
        for (const auto& e : a.sent)
        {
            if (e.type == CLAP_EVENT_PARAM_GESTURE_BEGIN)
                bad += open[e.id]++ != 0;
            else if (e.type == CLAP_EVENT_PARAM_GESTURE_END)
                bad += open[e.id]-- != 1;
            else
                bad += open[e.id] != 1;
        }
        for (const auto& o : open)
            bad += o.second != 0;
        check (bad == 0, "%s: every value inside its gesture, every gesture closed (%d wrong)", when, bad);
    };
    const uint32_t invalid = CLAP_INVALID_ID;

    // Opening: the encoders show PERFORM, a redraw is asked for, the first frame is the whole canvas.
    ext->on_open (a.plugin, W, H);
    check (host.suggests == 1 && host.suggested == 0, "opening shows the encoders PERFORM (suggest_page 0)");
    check (host.redraws16 >= 1, "opening asks for a frame");
    int asked = host.redraws16;
    check (render() == 1 && dirty[0].width == W && dirty[0].height == H, "the first frame is the whole canvas");
    check (host.redraws16 > asked, "it asks for its next pose while it animates");
    check (render() == 0, "the same moment again: nothing changed, no rectangles");
    partialIsWhole ("PERFORM at open");
    shot ("perform");

    // The encoders' pages.
    {
        const auto p0 = page (0);
        const std::vector<clap_id> want { a.id ("Spread"), a.id ("Character"), a.id ("F1 Cutoff"), a.id ("F2 Cutoff"),
                                          a.id ("Spring Return"), a.id ("Perc Level"), a.id ("F1 Resonance"), a.id ("Spring Mix") };
        check (std::equal (want.begin(), want.end(), p0.param_ids) && std::strcmp (p0.page_name, "PERFORM") == 0, "page 0: PERFORM's eight");
        check (page (12).page_id == 0xdead, "no thirteenth page");
        int wrong = 0;
        for (uint32_t i = 0; i < 12; ++i)
        {
            const auto p = page (i);
            wrong += p.page_id != i;
            for (int k = 0; k < 8; ++k)
            {
                double v;
                wrong += p.param_ids[k] != invalid && ! a.params->get_value (a.plugin, p.param_ids[k], &v);
            }
            wrong += i >= 3 && (p.param_ids[6] != invalid || p.param_ids[7] != invalid);
        }
        check (wrong == 0, "every page names real parameters (the banks six, SHIFT's two empty)");
    }

    // Tabs act when the finger lets go on them; STEPS shows the step's encoders.
    {
        const int s0 = host.suggests;
        touch (SIXTEEN_TOUCH_DOWN, 232 + 79 + 30, 20);
        touch (SIXTEEN_TOUCH_UP, 120, 20); // let go elsewhere: nothing
        check (host.suggests == s0, "a tap let go off its target does nothing");
        check (tap (232 + 79 + 30, 20), "the STEPS tab takes a tap");
        check (host.suggests == s0 + 1 && host.suggested == 1, "STEPS: suggest_page 1");
        const auto p1 = page (1);
        check (p1.param_ids[0] == a.id ("Step 1 Pitch") && std::strcmp (p1.page_name, "STEP 01") == 0, "page 1 is STEP 01");
        partialIsWhole ("STEPS");
    }
    // The tab in view tapped again shows its page again: the host's encoders may have moved since (SPEC 6.2).
    {
        const int s0 = host.suggests;
        check (tap (232 + 79 + 30, 20) && host.suggests == s0 + 1 && host.suggested == 1, "the tab in view: suggest_page again");
        tap (232 + 3 * 79 + 30, 20);
        const int s1 = host.suggests;
        check (tap (8 + 50, 44 + 16) && host.suggests == s1 + 1 && host.suggested == 3, "the bank in view: suggest_page again");
        tap (232 + 79 + 30, 20);
        check (host.suggests == s1 + 2 && host.suggested == 1, "and one for a tab that moves");
    }
    // Picking a step: the page's encoders follow it (changed()), by tap and by SELECT.
    {
        const int c0 = host.remoteChanges;
        tap (8 + 96 * 2 + 40, 150);
        check (host.remoteChanges == c0 + 1 && page (1).param_ids[0] == a.id ("Step 3 Pitch") && page (1).param_ids[2] == a.id ("Step 3 Velocity"),
               "a tap on step 3: STEP 03 on the encoders");
        check (ext->selector_turn (a.plugin, 1) && page (1).param_ids[1] == a.id ("Step 4 Gate Type") && host.remoteChanges == c0 + 2, "SELECT: step 4");
        check (ext->selector_turn (a.plugin, -1) && page (1).param_ids[0] == a.id ("Step 3 Pitch"), "SELECT back: step 3");
        check (! ext->selector_turn (a.plugin, -5) || page (1).param_ids[0] == a.id ("Step 1 Pitch"), "SELECT stops at step 1");
        tap (8 + 96 * 2 + 40, 150);
    }
    // Copy, Paste, Undo: each value inside its own gesture, one mark_dirty an input.
    {
        set ({ { "Step 3 Pitch", 7.0 }, { "Step 3 Gate Type", 2.0 }, { "Step 3 Velocity", 0.5 } });
        const double was[3] = { a.value ("Step 5 Pitch"), a.value ("Step 5 Gate Type"), a.value ("Step 5 Velocity") };
        tap (580, 60); // COPY
        tap (8 + 96 * 4 + 40, 150);
        a.sent.clear();
        const int d0 = host.dirties, rescans0 = host.rescans;
        tap (660, 60); // PASTE 05
        block();
        check (host.rescans == rescans0, "active, the values reach the host as events: no rescan (%d)", host.rescans - rescans0);
        const std::vector<std::pair<uint16_t, clap_id>> want {
            { CLAP_EVENT_PARAM_GESTURE_BEGIN, a.id ("Step 5 Pitch") },     { CLAP_EVENT_PARAM_VALUE, a.id ("Step 5 Pitch") },
            { CLAP_EVENT_PARAM_GESTURE_END, a.id ("Step 5 Pitch") },       { CLAP_EVENT_PARAM_GESTURE_BEGIN, a.id ("Step 5 Gate Type") },
            { CLAP_EVENT_PARAM_VALUE, a.id ("Step 5 Gate Type") },         { CLAP_EVENT_PARAM_GESTURE_END, a.id ("Step 5 Gate Type") },
            { CLAP_EVENT_PARAM_GESTURE_BEGIN, a.id ("Step 5 Velocity") }, { CLAP_EVENT_PARAM_VALUE, a.id ("Step 5 Velocity") },
            { CLAP_EVENT_PARAM_GESTURE_END, a.id ("Step 5 Velocity") },
        };
        bool same = a.sent.size() == want.size();
        for (size_t i = 0; same && i < want.size(); ++i)
            same = a.sent[i].type == want[i].first && a.sent[i].id == want[i].second;
        check (same, "PASTE 05: three values, each inside its own gesture, in order (%zu events)", a.sent.size());
        check (a.value ("Step 5 Pitch") == 7.0 && a.value ("Step 5 Gate Type") == 2.0 && a.value ("Step 5 Velocity") == 0.5, "step 5 is step 3's");
        check (host.dirties == d0 + 1, "one mark_dirty for the paste");
        partialIsWhole ("STEPS after a paste");
        shot ("steps");
        tap (740, 60); // UNDO
        block();
        check (a.value ("Step 5 Pitch") == was[0] && a.value ("Step 5 Gate Type") == was[1] && a.value ("Step 5 Velocity") == was[2], "UNDO: step 5 as it was");
        check (host.dirties == d0 + 2, "and one for the undo");
        paired ("copy, paste, undo");
    }

    // A finger's place drifts during a tap (SPEC 9.9): let go within 25 pixels of where it went down, the control it went
    // down on acts, over its neighbour too; further away nothing does; never the neighbour.
    {
        auto drift = [&] (int x, int y, int dx, int dy) {
            touch (SIXTEEN_TOUCH_DOWN, x, y);
            touch (SIXTEEN_TOUCH_MOVE, x + dx / 2, y + dy / 2);
            touch (SIXTEEN_TOUCH_UP, x + dx, y + dy);
            now += 60;
            block();
        };
        drift (232 + 30, 38, 0, 20); // the PERFORM tab, let go in the field's rows
        check (host.suggested == 0, "a tab let go just under the rail still opens (page %u)", host.suggested);
        const double model = a.value ("Model"), mode = a.value ("Play Mode");
        drift (100, 44 + 38, 0, 20); // MODEL, let go over PLAY MODE
        check (a.value ("Model") == model + 1.0 && a.value ("Play Mode") == mode, "MODEL let go 20 pixels on, over PLAY MODE: MODEL (%g, %g)",
               a.value ("Model"), a.value ("Play Mode"));
        drift (100, 44 + 38, 0, 60);
        drift (100, 44 + 38, 0, 26);
        drift (230, 44 + 38, 26, 0);
        check (a.value ("Model") == model + 1.0 && a.value ("Play Mode") == mode, "let go further away: nothing, the neighbour least of all (%g, %g)",
               a.value ("Model"), a.value ("Play Mode"));
        drift (240, 44 + 20, 24, 0); // MODEL, let go in the XY field
        check (a.value ("Model") == model + 2.0, "MODEL let go in the XY field: MODEL (%g)", a.value ("Model"));
        set ({ { "Model", model } });
        tap (232 + 3 * 79 + 30, 20); // SOUND
        drift (8 + 50, 44 + 36 + 30, 0, 24); // FILTERS, let go over LFO's row
        check (host.suggested == 5, "a bank let go over the next row: the bank it went down on (page %u)", host.suggested);
        drift (8 + 110, 44 + 36 + 16, 24, 0); // and over ENVELOPE beside it
        check (host.suggested == 5, "a bank let go over the one beside it (page %u)", host.suggested);
        tap (8 + 50, 44 + 16); // VOICE
        tap (232 + 79 + 30, 20); // STEPS
        drift (8 + 96 * 4 + 88, 150, 12, 0); // step 5's edge, let go over step 6
        check (page (1).param_ids[0] == a.id ("Step 5 Pitch"), "a step let go over the next: the step it went down on");
        tap (232 + 30, 20);
        // REL DRONE goes with the Drone: let go of while the finger was down, there is nothing to press.
        set ({ { "Env Mode", 2.0 } });
        tap (100, 44 + 3 * 45 + 20); // AUDITION: LATCH DRONE
        block (4800);
        render();
        check (touch (SIXTEEN_TOUCH_DOWN, 552 + 2 * 76 + 30, 20), "a held Drone: REL DRONE takes a touch");
        set ({ { "Env Mode", 1.0 } });
        block (4800);
        render();
        const int p0 = host.processes;
        touch (SIXTEEN_TOUCH_UP, 552 + 2 * 76 + 30, 20);
        check (host.processes == p0, "REL DRONE after the Drone let go presses nothing");
        block (48000);
    }

    // PERFORM's XY field: one pair of gestures from finger down to finger up, mark_dirty only at the end.
    {
        tap (232 + 30, 20);
        check (host.suggested == 0, "PERFORM: suggest_page 0");
        a.sent.clear();
        const int d0 = host.dirties;
        touch (SIXTEEN_TOUCH_DOWN, 308 + 112, 189 - 43);
        touch (SIXTEEN_TOUCH_MOVE, 308 + 224, 189 - 86);
        block();
        check (host.dirties == d0, "no mark_dirty while the drag is open");
        const clap_id sx = a.id ("Spread"), cy = a.id ("Character");
        check (a.sent.size() == 6 && a.sent[0].type == CLAP_EVENT_PARAM_GESTURE_BEGIN && a.sent[0].id == sx
                   && a.sent[1].type == CLAP_EVENT_PARAM_GESTURE_BEGIN && a.sent[1].id == cy && a.sent[2].type == CLAP_EVENT_PARAM_VALUE
                   && a.sent[5].type == CLAP_EVENT_PARAM_VALUE,
               "the drag opens both gestures, then its values (%zu events)", a.sent.size());
        check (std::fabs (a.value ("Spread") - 0.5) < 1e-6 && std::fabs (a.value ("Character") - 86.0 / 129.0) < 1e-6, "Spread across, Character up (%.4f %.4f)",
               a.value ("Spread"), a.value ("Character"));
        partialIsWhole ("PERFORM mid-drag");
        // Its two values stand in the field while the finger is down, in the top corner away from it.
        {
            const int plateLeft = 256 + 52, plateRight = 256 + 500 - 212, plateTop = 44 + 18;
            auto plate = [&] (int x0) {
                render();
                std::vector<uint32_t> t;
                for (int y = plateTop; y < plateTop + 48; ++y)
                    t.insert (t.end(), pixels.begin() + (size_t) y * S + x0, pixels.begin() + (size_t) y * S + x0 + 212);
                return t;
            };
            auto whites = [] (const std::vector<uint32_t>& t) { return std::count (t.begin(), t.end(), 0xffffffffu); };
            touch (SIXTEEN_TOUCH_MOVE, 308 + 60, 100);
            shot ("perform-drag-left");
            const auto right60 = plate (plateRight), left60 = plate (plateLeft);
            partialIsWhole ("PERFORM, the drag at the left");
            touch (SIXTEEN_TOUCH_MOVE, 308 + 400, 100);
            shot ("perform-drag");
            const auto right400 = plate (plateRight), left400 = plate (plateLeft);
            partialIsWhole ("PERFORM, the drag at the right");
            check (whites (right60) > 100 && whites (left400) > 100 && right60 != right400 && left60 != left400,
                   "the values stand on the side away from the finger (%d and %d white pixels)", (int) whites (right60), (int) whites (left400));
            touch (SIXTEEN_TOUCH_MOVE, 308 + 401, 100);
            check (plate (plateLeft) != left400, "and follow it");
        }
        touch (SIXTEEN_TOUCH_MOVE, 2000, -50); // past the field: held at its edges
        check (a.value ("Spread") == 1.0 && a.value ("Character") == 1.0, "a drag past the field holds at the edges");
        render();
        touch (SIXTEEN_TOUCH_UP, 2000, -50);
        partialIsWhole ("PERFORM, the finger just up");
        block();
        check (a.sent.size() >= 2 && a.sent[a.sent.size() - 2].type == CLAP_EVENT_PARAM_GESTURE_END
                   && a.sent.back().type == CLAP_EVENT_PARAM_GESTURE_END,
               "letting go closes both gestures, after the last values");
        check (host.dirties == d0 + 1, "one mark_dirty for the whole drag");
        paired ("the XY drag");
        // The page closing mid-drag closes its gestures.
        a.sent.clear();
        touch (SIXTEEN_TOUCH_DOWN, 308 + 50, 150);
        ext->on_close (a.plugin);
        block();
        check (! a.sent.empty() && a.sent.back().type == CLAP_EVENT_PARAM_GESTURE_END, "closing mid-drag ends its gestures");
        paired ("closing mid-drag");
        check (host.dirties == d0 + 2, "and marks the state");
        ext->on_open (a.plugin, W, H);
        check (render (true) == 1, "open again: a whole frame");
        // A touch-down on the rail while a drag is open (a host that lost the TOUCH_UP): the drag ends there, and the
        // new touch's moves drag nothing.
        a.sent.clear();
        touch (SIXTEEN_TOUCH_DOWN, 308 + 112, 189 - 43);
        const double held = a.value ("Character");
        touch (SIXTEEN_TOUCH_DOWN, 232 + 30, 20);
        touch (SIXTEEN_TOUCH_MOVE, 232 + 30, 24);
        touch (SIXTEEN_TOUCH_UP, 232 + 30, 24);
        block();
        check (a.value ("Character") == held, "a new touch on the rail drags nothing (Character %g, was %g)", a.value ("Character"), held);
        paired ("a touch-down over an open drag");
        // A drag longer than the queue, the host running no block meanwhile: its last values still go before its ends.
        a.sent.clear();
        touch (SIXTEEN_TOUCH_DOWN, 308 + 60, 150);
        for (int i = 0; i < 200; ++i)
            touch (SIXTEEN_TOUCH_MOVE, 308 + 60 + (i % 2) * 200, 150 - (i % 2) * 80);
        touch (SIXTEEN_TOUCH_MOVE, 308 + 300, 80);
        touch (SIXTEEN_TOUCH_UP, 308 + 300, 80);
        block();
        block();
        paired ("a drag past the queue's room");
        double lastX = -1.0, lastY = -1.0;
        for (const auto& e : a.sent)
        {
            if (e.type == CLAP_EVENT_PARAM_VALUE && e.id == a.id ("Spread"))
                lastX = e.value;
            if (e.type == CLAP_EVENT_PARAM_VALUE && e.id == a.id ("Character"))
                lastY = e.value;
        }
        check (lastX == a.value ("Spread") && lastY == a.value ("Character"), "its last values told are where it let go (%g %g)", lastX, lastY);
    }

    // The page's edit and the host's own value of one parameter in the same block: the host's stands. The gesture is told.
    {
        a.sent.clear();
        tap (100, 44 + 20);
        set ({ { "Model", 5.0 } });
        check (a.value ("Model") == 5.0 && std::none_of (a.sent.begin(), a.sent.end(), [&] (auto& e) {
                   return e.type == CLAP_EVENT_PARAM_VALUE && e.id == a.id ("Model") && e.value != 5.0; }),
               "a value the host set in the page edit's block stands");
        paired ("its gesture");
        block (48000 / 2);
    }

    // A host that refuses the events: they wait, in order, and a block is asked for.
    {
        a.sent.clear();
        a.refuse = 1;
        tap (100, 44 + 20); // MODEL: the next model, auditioned
        const double model = a.value ("Model");
        const int p0 = host.processes;
        block();
        check (a.sent.empty() && host.processes > p0, "refused: nothing went, a block is asked for");
        block();
        check (a.sent.size() == 3 && a.sent[1].type == CLAP_EVENT_PARAM_VALUE && a.sent[1].id == a.id ("Model") && a.sent[1].value == model,
               "the next block tells it, whole and in order (%zu events)", a.sent.size());
        block (48000 / 4);
        check (peakOf (L) > 0.01f, "MODEL auditions the next model (peak %.3f)", peakOf (L));
        paired ("a refused report");
    }

    // KEYS: a plate latches and the encoders tune it; CLEAR lets go.
    {
        tap (232 + 2 * 79 + 30, 20);
        check (host.suggested == 2, "KEYS: suggest_page 2");
        const int dirtiesBefore = host.dirties;
        tap (8 + 96 + 40, 150); // key 2
        block();
        block();
        a.plugin->on_main_thread (a.plugin);
        check (host.dirties > dirtiesBefore, "a key that puts Play Mode on Chord marks the state changed (saved with the project)");
        check (page (2).param_ids[0] == a.id ("Step 2 Pitch") && std::strcmp (page (2).page_name, "KEY 02") == 0, "page 2 tunes key 2");
        check (a.value ("Play Mode") == 1.0, "a latched key puts Play Mode on Chord (%g)", a.value ("Play Mode"));
        partialIsWhole ("KEYS latched");
        shot ("keys");
        tap (720, 60); // CLEAR
        block();
        partialIsWhole ("KEYS cleared");
    }

    // SOUND: the banks on the encoders.
    {
        tap (232 + 3 * 79 + 30, 20);
        check (host.suggested == 3, "SOUND: VOICE on the encoders (page 3)");
        tap (8 + 50, 44 + 36 + 16); // bank 3, FILTERS
        const auto p5 = page (5);
        check (host.suggested == 5 && p5.param_ids[0] == a.id ("F1 Mode") && p5.param_ids[5] == a.id ("Key Track") && p5.param_ids[6] == invalid,
               "FILTERS: page 5, F1 Mode to Key Track");
        partialIsWhole ("SOUND, FILTERS");
        shot ("sound");
        check (ext->selector_turn (a.plugin, 1) && host.suggested == 6, "SELECT: the next bank, page 6");
        uint32_t ids[6];
        char name[SIXTEEN_SCREEN_V1_TAB_NAME_SIZE];
        check (v1->knobs (a.plugin, ids, name) && ids[0] == a.id ("Env Mode") && std::strcmp (name, "ECHELON - ENVELOPE") == 0,
               "version 1's knobs: the bank in view (%s)", name);
        // 0.4.8: the ninth bank, FILTER STYLE, in the fifth row's left place; SELECT stops there.
        check (tap (8 + 50, 44 + 4 * 36 + 16), "the ninth bank takes a tap");
        const auto p11 = page (11);
        const std::vector<clap_id> style { a.id ("Filter Style"), a.id ("Filter Drive"), a.id ("Reso Comp"),
                                           a.id ("Mixer Drive"), a.id ("F1 Resonance"), a.id ("F2 Resonance") };
        check (host.suggested == 11 && std::equal (style.begin(), style.end(), p11.param_ids) && p11.param_ids[6] == invalid
                   && std::strcmp (p11.page_name, "FILTER STYLE") == 0,
               "FILTER STYLE: page 11, Filter Style, Filter Drive, Reso Comp, Mixer Drive and the two Resonances (%s)", p11.page_name);
        check (! ext->selector_turn (a.plugin, 1) || host.suggested == 11, "SELECT past the last bank stays on it");
        partialIsWhole ("SOUND, FILTER STYLE");
        shot ("sound-filter-style");
        tap (8 + 50, 44 + 36 + 16); // back to FILTERS, as the tests after this one left it
    }

    // Sequence: the step strip under the strands, PREVIEW plays the sequence on its own clock.
    {
        set ({ { "Play Mode", 2.0 } });
        tap (232 + 30, 20);
        partialIsWhole ("PERFORM in Sequence");
        tap (552 + 76 + 30, 20); // PREVIEW
        block (48000 / 2);
        check (peakOf (L) > 0.01f, "PREVIEW plays the sequence (peak %.3f)", peakOf (L));
        partialIsWhole ("PERFORM previewing");
        shot ("perform-sequence");
        tap (552 + 76 + 30, 20); // STOP
        block (48000);
    }

    // At rest after 4 s: the frames stop asking; the song playing wakes it.
    {
        now += 5000;
        render();
        now += 5000;
        render();
        asked = host.redraws16;
        check (render() == 0 && host.redraws16 == asked, "at rest: no rectangles, no next frame asked");
        block (128, true);
        check (host.redraws16 > asked, "the song playing asks for a frame");
        asked = host.redraws16;
        render();
        check (host.redraws16 > asked, "and it animates while the song plays");
        for (int i = 0; i < 3; ++i)
        {
            block (1024, true);
            render();
            now += 15; // within the same 40 ms pose, mostly
            partialIsWhole ("PERFORM between two poses");
        }
    }

    // A newer surface (a grown struct, a later version) is drawn into; a frame refused does not stop the requests.
    {
        surface.struct_size = sizeof (sixteen_screen_surface_t) + 16, surface.version = SIXTEEN_SCREEN_VERSION + 1;
        check (render (true) == 1, "a later surface: a whole frame");
        surface.version = 0;
        check (render (true) == 0, "a surface of no known version: refused");
        surface.struct_size = sizeof (sixteen_screen_surface_t), surface.version = SIXTEEN_SCREEN_VERSION;
        asked = host.redraws16;
        tap (232 + 30, 20);
        check (host.redraws16 > asked, "the next input still asks for a frame");
    }

    // PREVIEW is dim where the engine plays no preview: on Sequence's own clock as outside Sequence.
    {
        auto tagArea = [&] () {
            render (true);
            std::vector<uint32_t> t;
            for (int y = 0; y < 44; ++y)
                t.insert (t.end(), pixels.begin() + (size_t) y * S + 552 + 76, pixels.begin() + (size_t) y * S + 552 + 152);
            return t;
        };
        set ({ { "Play Mode", 2.0 }, { "Seq Sync", 0.0 } });
        const auto lit = tagArea();
        set ({ { "Seq Sync", 1.0 } });
        const auto own = tagArea();
        set ({ { "Play Mode", 0.0 }, { "Seq Sync", 0.0 } });
        const auto mono = tagArea();
        check (lit != mono && own == mono, "PREVIEW lit on the host's clock, dim on its own clock and outside Sequence");
    }

    // At rest, a tail's last step on the meter: the frame last asked for shows what a whole repaint shows.
    {
        set ({ { "Env Mode", 1.0 } });
        clearOut();
        a.render (2400, 128, { on (a.framesDone, 60), off (a.framesDone + 1200, 60) }, L, R, nullptr);
        render();
        now += 5000;
        render();
        render();
        for (int i = 0; i < 400; ++i) // 8.5 s of the tail, the host painting only when asked
        {
            asked = host.redraws16;
            block (1024);
            if (host.redraws16 != asked)
                render();
        }
        std::fill (fresh.begin(), fresh.end(), 0u);
        surface.pixels = fresh.data();
        render (true);
        surface.pixels = pixels.data();
        int differ = 0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                differ += pixels[(size_t) y * S + x] != fresh[(size_t) y * S + x];
        check (differ == 0, "at rest after a tail, the last frame asked for is the whole picture (%d pixels differ)", differ);
    }

    // Version 1: the fixed canvas, true only when a pixel changed.
    {
        std::vector<uint32_t> old ((size_t) 780 * 285, 0);
        sixteen_screen_surface_v1_t s1 { old.data(), 780, 285, 780, now };
        check (v1->render (a.plugin, &s1, true), "version 1: a whole frame");
        now += 5000;
        s1.now_ms = now;
        v1->render (a.plugin, &s1, false);
        check (! v1->render (a.plugin, &s1, false), "version 1: unchanged, false");
    }

    // A smaller canvas: clipped, never past it.
    {
        ext->on_close (a.plugin);
        ext->on_open (a.plugin, 400, 200);
        std::vector<uint32_t> small ((size_t) 400 * 200, 0);
        sixteen_screen_surface_t s2 { sizeof (sixteen_screen_surface_t), SIXTEEN_SCREEN_VERSION, small.data(), 400, 200, 400, 0, now };
        check (ext->render (a.plugin, &s2, true, dirty, SIXTEEN_SCREEN_MAX_DIRTY) == 1 && dirty[0].width == 400 && dirty[0].height == 200,
               "a 400 x 200 canvas: one rectangle, the canvas");
        tap (232 + 79 + 30, 20);
        s2.now_ms = now;
        const uint32_t n = ext->render (a.plugin, &s2, false, dirty, SIXTEEN_SCREEN_MAX_DIRTY);
        bool within = true;
        for (uint32_t i = 0; i < n; ++i)
            within = within && dirty[i].x + dirty[i].width <= 400 && dirty[i].y + dirty[i].height <= 200;
        check (within, "its rectangles stay inside it");
        ext->on_close (a.plugin);
    }

    // What the page set is in the saved state.
    {
        const auto bytes = a.save();
        Host other;
        Instance b (library, &other.clap);
        check (b.load (bytes) && b.value ("Spread") == a.value ("Spread") && b.value ("Model") == a.value ("Model"), "the page's edits are saved");
    }
}

// The SP-16's page draws only what shows a value that moved (0.4.13): whichever parameter the host moves, on every tab
// and in every Play Mode, what is left of the last picture and what is drawn again make the whole picture.
void testSp16Values()
{
    testName = "sp16 values";
    Host host;
    Instance a (library, &host.clap);
    a.activate();
    const auto* ext = static_cast<const sixteen_plugin_screen_t*> (a.plugin->get_extension (a.plugin, SIXTEEN_EXT_SCREEN));
    if (ext == nullptr)
        return;
    constexpr int W = 780, H = 285;
    std::vector<uint32_t> pixels ((size_t) W * H, 0), fresh ((size_t) W * H, 0);
    sixteen_screen_surface_t surface { sizeof (sixteen_screen_surface_t), SIXTEEN_SCREEN_VERSION, pixels.data(), W, H, W, 0, 1000 };
    sixteen_screen_rect_t dirty[SIXTEEN_SCREEN_MAX_DIRTY] {};
    auto set = [&] (uint32_t id, double value) {
        clearOut();
        a.render (128, 128, { param (a.framesDone, id, value) }, L, R, nullptr);
        surface.now_ms += 3;
    };
    int moved = 0;
    std::string stale;
    auto same = [&] (const char* what) {
        const std::vector<uint32_t> before = pixels;
        ext->render (a.plugin, &surface, false, dirty, SIXTEEN_SCREEN_MAX_DIRTY);
        moved += pixels != before;
        surface.pixels = fresh.data();
        ext->render (a.plugin, &surface, true, dirty, SIXTEEN_SCREEN_MAX_DIRTY);
        surface.pixels = pixels.data();
        if (pixels != fresh)
            stale += std::string (stale.empty() ? "" : ", ") + what, pixels = fresh;
    };
    ext->on_open (a.plugin, W, H);
    ext->render (a.plugin, &surface, true, dirty, SIXTEEN_SCREEN_MAX_DIRTY);
#ifdef ECHELON_SP16
    const int tabs = 1; // (PERFORM alone, the tab that picks what it draws: the emulated processor is slow)
#else
    const int tabs = 4;
#endif
    for (int tab = 0; tab < tabs; ++tab)
    {
        ext->touch (a.plugin, SIXTEEN_TOUCH_DOWN, 232 + tab * 79 + 30, 20);
        ext->touch (a.plugin, SIXTEEN_TOUCH_UP, 232 + tab * 79 + 30, 20);
        surface.now_ms += 60;
        ext->render (a.plugin, &surface, false, dirty, SIXTEEN_SCREEN_MAX_DIRTY);
        for (int mode = 0; mode < 3; ++mode)
        {
            set (id::playMode, mode);
            same ("Play Mode");
            for (uint32_t i = 0; i < a.params->count (a.plugin); ++i)
            {
                clap_param_info info {};
                a.params->get_info (a.plugin, i, &info);
                double was = 0.0;
                a.params->get_value (a.plugin, info.id, &was);
                if (info.id == id::playMode)
                    continue;
                set (info.id, was == info.max_value ? info.min_value : info.max_value);
                same (info.name);
                set (info.id, was);
                same (info.name);
            }
        }
    }
    check (stale.empty(), "a value that moved is drawn wherever it shows (stale after: %s)", stale.c_str());
    check (moved > 50 * tabs, "(the values do show: %d pictures changed)", moved);
}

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
    testNoteAddresses();
    testSilence();
    testLoads();
    testSettingsWithNote();
    testFeedback();
    testDrivenResonance();
    testMonoLevel();
    testLoadOverMono();
    testMonoFromSilentOscillators();
    testVelocityNotANumber();
    testWidth();
    testRates();
    testTail();
    testSequencer();
    testTranspose();
    testScreen (argc > 3 ? argv[3] : "");
    testSp16 (argc > 3 ? argv[3] : "");
    testSp16Values();
    testDroneAudition();
    testPingPulse();
    std::printf ("host: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
