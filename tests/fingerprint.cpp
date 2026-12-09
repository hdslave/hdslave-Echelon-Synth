// The sound's fingerprint: renders fixed scenarios through the CLAP entry, as a host plays them, and prints a 64-bit
// hash of every output sample's bits for each. tests/fingerprint.txt holds the hashes the current sound gives, and
// `make test` fails if one changes: work meant to keep the sound (a speed-up, a clean-up) must leave them all as they
// are. A change meant to change the sound updates the file with `make fingerprint-update`.
//   fingerprint PLUGIN.clap [EXPECTED.txt]
// Hashes hold for this toolchain and these flags (Melodee's build image, -O3 -mcpu=cortex-a55 -ffp-contract=fast):
// another compiler may round differently.
#include "harness.h"

#include <random>

using namespace harness;

namespace
{
Library library;
Host host;

struct Scenario
{
    std::string name;
    std::string preset;                                 // a factory preset loaded first ("": Init, as a new Echelon opens)
    std::vector<std::pair<std::string, double>> values; // then these, at frame 0
    std::vector<Event> events;
    double rate = 48000.0, seconds = 6.0, bpm = 120.0;
    uint32_t block = 128;
    Transport transport = songFromTop;
};

uint64_t render (const Scenario& s)
{
    Instance p (library, &host.clap);
    if (! s.preset.empty() && ! p.preset (s.preset.c_str()))
        std::printf ("no preset %s\n", s.preset.c_str());
    p.bpm = s.bpm;
    p.activate (s.rate, std::max<uint32_t> (s.block, 128));
    std::vector<Event> events;
    for (const auto& [name, v] : s.values)
        events.push_back (param (0, p.id (name), v));
    events.insert (events.end(), s.events.begin(), s.events.end());
    std::vector<float> left, right;
    p.render ((uint64_t) (s.seconds * s.rate), s.block, events, left, right, s.transport);
    return hashOf (left, right);
}

// Random settings, every one in its range, from a fixed seed. They are drawn for the parameters `order` names, in its
// order: the parameters the plug-in had when the scenario was made, so a parameter added since stays at its default
// there and the old hashes still hold. ranges: for a parameter whose range has grown since (a choice list that grew at
// its end), the top it had then, so the same draw gives the same value.
std::vector<std::pair<std::string, double>> randomValues (uint32_t seed, const std::vector<std::string>& order,
                                                          const std::map<std::string, double>& ranges = {})
{
    std::vector<std::pair<std::string, double>> out;
    std::mt19937 random (seed);
    Instance p (library, &host.clap);
    std::map<std::string, clap_param_info> byName;
    for (uint32_t i = 0; i < p.params->count (p.plugin); ++i)
    {
        clap_param_info info {};
        p.params->get_info (p.plugin, i, &info);
        byName[info.name] = info;
    }
    for (const auto& name : order)
    {
        if (byName.count (name) == 0)
        {
            std::printf ("no parameter %s\n", name.c_str());
            continue;
        }
        const clap_param_info info = byName[name];
        const auto then = ranges.find (name);
        std::uniform_real_distribution<double> u (info.min_value, then != ranges.end() ? then->second : info.max_value);
        double v = u (random);
        if (info.flags & CLAP_PARAM_IS_STEPPED)
            v = std::round (v);
        out.push_back ({ info.name, v });
    }
    return out;
}

std::vector<Scenario> scenarios();
} // namespace

#include "fingerprint_scenarios.h"

int main (int argc, char** argv)
{
    if (argc < 2 || ! library.load (argv[1]))
    {
        std::printf ("FAIL usage: fingerprint PLUGIN.clap [EXPECTED.txt] (could not load it)\n");
        return 1;
    }
    std::map<std::string, std::string> expected;
    if (argc > 2)
        if (FILE* f = std::fopen (argv[2], "r"))
        {
            char name[128], hash[32];
            while (std::fscanf (f, "%127s %31s", name, hash) == 2)
                expected[name] = hash;
            std::fclose (f);
        }
    int changed = 0, missing = 0, twins = 0;
    std::map<std::string, std::string> got;
    for (const auto& s : scenarios())
    {
        char hash[32];
        std::snprintf (hash, sizeof (hash), "%016llx", (unsigned long long) render (s));
        std::printf ("%s %s\n", s.name.c_str(), hash);
        got[s.name] = hash;
        // A scenario at another block size must sound as its 128-frame twin, whatever the recorded hashes say.
        const size_t b = s.name.find ("-block-");
        if (b != std::string::npos && got[s.name.substr (0, b)] != hash)
            ++twins, std::fprintf (stderr, "FAIL fingerprint: %s differs from %s: the output depends on the block size\n", s.name.c_str(),
                                   s.name.substr (0, b).c_str());
        if (argc > 2)
        {
            const auto it = expected.find (s.name);
            if (it == expected.end())
                ++missing, std::fprintf (stderr, "fingerprint: %s is new (%s)\n", s.name.c_str(), hash);
            else if (it->second != hash)
                ++changed, std::fprintf (stderr, "FAIL fingerprint: %s was %s, is %s: the sound changed\n", s.name.c_str(), it->second.c_str(), hash);
        }
    }
    if (argc > 2)
        std::fprintf (stderr, "fingerprint: %d changed, %d new\n", changed, missing);
    return changed == 0 && missing == 0 && twins == 0 ? 0 : 1;
}
