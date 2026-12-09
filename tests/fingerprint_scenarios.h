// Echelon's fingerprint scenarios (tests/fingerprint.cpp).
#pragma once

namespace
{
// The parameters of Echelon 0.1.0 (the same in 0.2.0), in its table's order: the random scenarios draw for these.
const std::vector<std::string> order01 {
    "Play Mode", "Model", "Tune", "Spread", "Character", "Glide", "Osc Level", "Perc Level", "Mixer Drive", "Perc Pitch", "Perc Tone",
    "Perc Decay", "F1 Mode", "F1 Cutoff", "F1 Resonance", "F2 Cutoff", "F2 Resonance", "Key Track", "Env Mode", "Attack",
    "Decay/Release", "Chord Retrig", "Env to F1", "Env to Character", "LFO Shape", "LFO Rate", "LFO Sync", "LFO Slew", "LFO to Pitch",
    "LFO to F2", "LFO to Spread", "LFO to Character", "Env to Spread", "Spring Mix", "Spring Return", "Spring Width", "Spring Tone",
    "Spring Decay", "Output", "Step 1 Pitch", "Step 1 Gate Type", "Step 1 Velocity", "Step 2 Pitch", "Step 2 Gate Type",
    "Step 2 Velocity", "Step 3 Pitch", "Step 3 Gate Type", "Step 3 Velocity", "Step 4 Pitch", "Step 4 Gate Type", "Step 4 Velocity",
    "Step 5 Pitch", "Step 5 Gate Type", "Step 5 Velocity", "Step 6 Pitch", "Step 6 Gate Type", "Step 6 Velocity", "Step 7 Pitch",
    "Step 7 Gate Type", "Step 7 Velocity", "Step 8 Pitch", "Step 8 Gate Type", "Step 8 Velocity" };

// A phrase that suits every preset: a held low note, a line over it with overlaps and a re-pressed key, a same-frame
// pair, then rests long enough to hear the spring.
std::vector<Event> phrase()
{
    return { on (0, 48, 0.9), on (24000, 55, 0.7), off (36000, 55), on (36000, 58, 0.6), on (48000, 58, 0.8), off (60000, 58),
             on (72000, 60, 0.9), on (72000, 63, 0.5), off (96000, 60), off (96000, 63), off (120000, 48), on (168000, 43, 1.0),
             off (192000, 43) };
}
// A chord of eight, a ninth that steals, then let go one at a time.
std::vector<Event> chord()
{
    std::vector<Event> e;
    const int keys[9] = { 48, 52, 55, 59, 62, 65, 69, 72, 76 };
    for (int i = 0; i < 9; ++i)
        e.push_back (on ((uint64_t) i * 4801, keys[i], 0.5 + 0.05 * i));
    for (int i = 0; i < 9; ++i)
        e.push_back (off (120000 + (uint64_t) i * 6007, keys[i]));
    return e;
}

std::vector<Scenario> scenarios()
{
    std::vector<Scenario> list;
    for (const char* key : { "init", "folded-stack", "metal-rhythm", "reed-chord", "step-cv-sweep", "spring-drone", "noise-comb" })
    {
        Scenario s;
        s.name = std::string ("preset-") + key;
        s.preset = key;
        s.events = std::string (key) == "reed-chord" ? chord() : phrase();
        list.push_back (s);
    }
    // Each model in Mono at full Spread and Character, and in Chord.
    const char* models[8] = { "organ", "strings", "drone", "reed", "metal", "chiptune", "grain", "noise" };
    for (int m = 0; m < 8; ++m)
        for (int mode = 0; mode < 2; ++mode)
        {
            Scenario s;
            s.name = std::string ("model-") + models[m] + (mode ? "-chord" : "-mono");
            s.values = { { "Model", m }, { "Play Mode", mode }, { "Spread", 1.0 }, { "Character", 0.8 }, { "F1 Resonance", 0.5 } };
            s.events = mode ? chord() : phrase();
            s.seconds = 4.0;
            list.push_back (s);
        }
    // The Drone latch: latched, retuned, released by an Env Mode change, latched again, then the host's silence.
    {
        Scenario s;
        s.name = "drone-latch";
        s.values = { { "Env Mode", 2 }, { "Spring Mix", 0.5 }, { "Spring Return", 0.5 }, { "LFO to Spread", 0.3 } };
        s.events = { on (1000, 48), off (2000, 48), on (48000, 55), off (49000, 55), param (96000, 18, 1), on (144000, 60),
                     param (150000, 18, 2), off (170000, 60) };
        silence (s.events, 260000, { 60 });
        s.seconds = 6.0;
        list.push_back (s);
    }
    // Perc only (Osc Level 0): the percussion voice through the filters, its pitch and tone moving.
    {
        Scenario s;
        s.name = "perc-only";
        s.values = { { "Osc Level", 0.0 }, { "Perc Level", 1.0 }, { "Perc Tone", 0.2 }, { "Env Mode", 0 } };
        for (int i = 0; i < 16; ++i)
        {
            s.events.push_back (on ((uint64_t) i * 12000, 36 + (i % 5) * 3, 0.5 + 0.03 * i));
            s.events.push_back (off ((uint64_t) i * 12000 + 2000, 36 + (i % 5) * 3));
        }
        s.events.push_back (param (96000, 10, 0.8));
        s.events.push_back (param (120000, 9, 7));
        list.push_back (s);
    }
    // MIDI: bend, the wheel, CC 123 and 120, a choke.
    {
        Scenario s;
        s.name = "midi";
        s.events = { on (0, 50), midi (12000, 0xe0, 0, 100), midi (24000, 0xb0, 1, 127), midi (36000, 0xb0, 121, 0), on (48000, 57),
                     midi (60000, 0xb0, 123, 0), on (72000, 62), choke (84000, 62), on (96000, 64), midi (108000, 0x90, 67, 90),
                     midi (120000, 0x80, 67, 0), midi (132000, 0xb0, 120, 0) };
        list.push_back (s);
    }
    // The LFO synced to the song, which stops and jumps.
    {
        Scenario s;
        s.name = "lfo-sync";
        s.values = { { "LFO Sync", 1 }, { "LFO Rate", 0.6 }, { "LFO to F2", 0.6 }, { "LFO Shape", 2 }, { "F2 Cutoff", 0.6 },
                     { "F2 Resonance", 0.5 } };
        s.events = { on (0, 48) };
        s.transport = [] (uint64_t frame, double rate, double) { // 120 BPM, as s.bpm
            const double t = (double) frame / rate;
            if (t < 2.0)
                return Place { true, t * 2.0 };
            if (t < 3.0)
                return Place { false, 4.0 };
            return Place { true, 16.0 + (t - 3.0) * 2.0 };
        };
        list.push_back (s);
    }
    // Random settings, notes and knobs moving.
    for (uint32_t r = 0; r < 16; ++r)
    {
        Scenario s;
        s.name = "random-" + std::to_string (r);
        s.values = randomValues (2000 + r, order01);
        s.values.push_back ({ "Output", 0.5 });
        s.seconds = 3.0, s.bpm = 140.0;
        s.events = { on (11, 48), on (6007, 55, 0.6), off (24000, 48), on (30011, 60), param (40009, 13, 0.3), off (60000, 55),
                     param (70001, 1, (double) (r % 8)), on (70001, 52), param (81003, 6, 0.45), param (81003, 38, 0.6), param (90007, 33, 0.7),
                     param (90007, 34, 0.5), off (100003, 60), off (110000, 52), param (120011, 0, (double) (r % 2)), on (121000, 45) };
        list.push_back (s);
    }
    // Echelon 0.2.0's lineage changes. Spread as an interval (L1): Metal's stack a fifth apart.
    {
        Scenario s;
        s.name = "spread-interval";
        s.values = { { "Model", 4 }, { "Spread", 7.0 / 12.0 }, { "Character", 0.3 } };
        s.events = phrase();
        s.seconds = 4.0;
        list.push_back (s);
    }
    // The filters past their self-oscillation points (L2), nothing playing into them: held, the cutoff moved, let go,
    // played again, All Sound Off.
    {
        Scenario s;
        s.name = "self-oscillation";
        s.values = { { "Osc Level", 0.0 }, { "F1 Resonance", 1.0 }, { "F2 Resonance", 0.95 }, { "F1 Cutoff", 0.5 }, { "F2 Cutoff", 0.7 },
                     { "Env Mode", 1 }, { "Spring Mix", 0.3 }, { "LFO to F2", 0.3 } };
        s.events = { on (0, 48), param (48000, 13, 0.6), off (96000, 48), on (120000, 55), midi (150000, 0xb0, 120, 0) };
        s.seconds = 4.0;
        list.push_back (s);
    }
    // The return running away from a Drone (L2): fed, then alone, retuned, brought under unity and over it again.
    {
        Scenario s;
        s.name = "return-runaway";
        s.values = { { "Env Mode", 2 }, { "Osc Level", 0.3 }, { "Spring Return", 1.0 }, { "Spring Mix", 0.5 }, { "Spring Decay", 0.8 } };
        s.events = { on (1000, 48), off (2000, 48), param (48000, 6, 0.0), on (96000, 55), off (97000, 55), param (150000, 34, 0.6),
                     param (170000, 34, 1.0) };
        silence (s.events, 230000, { 55 });
        s.seconds = 5.0;
        list.push_back (s);
    }
    // Drone's hold with the envelope running on (L3): each note moves F1, Character and Spread, not the level.
    {
        Scenario s;
        s.name = "drone-envelope";
        s.values = { { "Env Mode", 2 }, { "Model", 3 }, { "Env to F1", 0.6 }, { "Env to Character", 0.4 }, { "Env to Spread", 0.3 },
                     { "F1 Cutoff", 0.35 }, { "Decay/Release", 0.4 } };
        for (int i = 0; i < 12; ++i)
        {
            s.events.push_back (on ((uint64_t) i * 12000 + 7, 43 + (i * 5) % 12, 0.4 + 0.05 * i));
            s.events.push_back (off ((uint64_t) i * 12000 + 3000, 43 + (i * 5) % 12));
        }
        s.seconds = 4.0;
        list.push_back (s);
    }
    // Other block sizes (each the same sound as its 128-frame twin) and other rates.
    for (const char* base : { "random-0", "drone-latch", "preset-reed-chord", "self-oscillation", "return-runaway" })
        for (uint32_t block : { 1u, 37u, 4096u })
        {
            Scenario s = *std::find_if (list.begin(), list.end(), [base] (const Scenario& x) { return x.name == base; });
            s.name = std::string (base) + "-block-" + std::to_string (block);
            s.block = block;
            list.push_back (s);
        }
    for (double rate : { 44100.0, 96000.0 })
    {
        Scenario s = list[1];
        s.name = "preset-folded-stack-" + std::to_string ((int) rate);
        s.rate = rate;
        list.push_back (s);
    }
    return list;
}
} // namespace
