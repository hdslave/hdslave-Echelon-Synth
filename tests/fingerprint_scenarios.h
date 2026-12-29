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

// What has grown since 0.1.0: Play Mode's list (Sequence, 0.3.0).
const std::map<std::string, double> ranges01 { { "Play Mode", 1.0 } };

// The parameters of Echelon 0.3.0: all 72, the sequencer's nine in their place (ids 39-47).
std::vector<std::string> order03()
{
    std::vector<std::string> names (order01.begin(), order01.begin() + 39);
    for (const char* n : { "Seq Run", "Seq Rate", "Clock Div", "Seq Sync", "Swing", "Chance", "Length", "Direction", "Quantize" })
        names.push_back (n);
    names.insert (names.end(), order01.begin() + 39, order01.end());
    return names;
}

// The parameters of Echelon 0.4.8: all 75, Filter Style's row (ids 72-74) at the end.
std::vector<std::string> order08()
{
    auto names = order03();
    for (const char* n : { "Filter Style", "Filter Drive", "Reso Comp" })
        names.push_back (n);
    return names;
}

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
    for (const char* key : { "init", "folded-stack", "metal-rhythm", "reed-chord", "step-cv-sweep", "spring-drone", "noise-comb",
                             "folded-strings", "drone-fifths", "chip-sequence", "grain-cloud", "metal-steps", "wire-strike" })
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
        s.values = randomValues (2000 + r, order01, ranges01);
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
    // 0.3.0: the sequencer. On the host's clock: swing, Chance, Ping-Pong, Quantize, every Gate Type, Perc on, Clock
    // Div changed on a step, a note auditioning, the song stopping and starting again from bar 5.
    {
        Scenario s;
        s.name = "seq-host";
        s.values = { { "Play Mode", 2 }, { "Seq Run", 1 }, { "Swing", 0.62 }, { "Chance", 0.75 }, { "Direction", 2 }, { "Quantize", 3 },
                     { "Perc Level", 0.6 }, { "Step 2 Gate Type", 2 }, { "Step 4 Gate Type", 3 }, { "Step 6 Gate Type", 0 },
                     { "Step 3 Pitch", 1.0 }, { "Spring Mix", 0.3 }, { "Length", 7 } };
        s.events = { param (48000, 41, 3), on (60011, 38, 0.9), off (64000, 38), param (96000, 41, 7) };
        s.transport = [] (uint64_t frame, double rate, double) {
            const double t = (double) frame / rate;
            if (t < 3.0)
                return Place { true, t * 2.0 };
            if (t < 3.5)
                return Place { false, 6.0 };
            return Place { true, 16.0 + (t - 3.5) * 2.0 };
        };
        list.push_back (s);
    }
    // The song playing straight through (no transport change, so the same at every block size): the same pattern,
    // Clock Div changed on a step and off one, Direction and Quantize moved, a note auditioning.
    {
        Scenario s;
        s.name = "seq-song";
        s.values = { { "Play Mode", 2 }, { "Seq Run", 1 }, { "Swing", 0.58 }, { "Chance", 0.8 }, { "Perc Level", 0.5 },
                     { "Step 3 Gate Type", 3 }, { "Step 7 Gate Type", 2 }, { "Step 5 Pitch", -3.3 }, { "Model", 3 } };
        s.events = { param (48000, 41, 3), param (54000, 41, 5), on (60011, 39, 0.9), off (64000, 39), param (72000, 46, 2),
                     param (100000, 47, 6), param (120000, 41, 9) };
        list.push_back (s);
    }
    // On its own clock (Free): Seq Rate, Reverse, Drone latched by the first step, the steps moving it (L3), Run off.
    {
        Scenario s;
        s.name = "seq-free";
        s.values = { { "Play Mode", 2 }, { "Seq Sync", 1 }, { "Seq Rate", 97.0 }, { "Clock Div", 3 }, { "Direction", 1 },
                     { "Env Mode", 2 }, { "Env to F1", 0.5 }, { "F1 Cutoff", 0.4 }, { "Model", 2 }, { "Seq Run", 1 } };
        s.events = { param (150000, 39, 0), on (200000, 45), off (210000, 45) };
        s.transport = nullptr;
        list.push_back (s);
    }
    // A one-bar loop at 44.1 kHz whose end falls inside a block (told a block late), Random direction.
    {
        Scenario s;
        s.name = "seq-late-wrap";
        s.rate = 44100.0;
        s.values = { { "Play Mode", 2 }, { "Seq Run", 1 }, { "Direction", 3 }, { "Model", 5 }, { "Env Mode", 0 }, { "Character", 0.5 } };
        s.transport = [] (uint64_t frame, double rate, double) { return Place { true, std::fmod ((double) frame * 2.0 / rate, 4.0) }; };
        list.push_back (s);
    }
    // The song's place up to 0.002 of a quarter off a straight line, as a host working it out from ticks gives it.
    {
        Scenario s;
        s.name = "seq-jitter";
        s.values = { { "Play Mode", 2 }, { "Seq Run", 1 }, { "Model", 6 }, { "Clock Div", 7 } };
        s.transport = [] (uint64_t frame, double rate, double) {
            return Place { true, (double) frame * 2.0 / rate + (frame == 0 ? 0.0 : 0.002 * std::sin ((double) frame * 0.0137)) };
        };
        list.push_back (s);
    }
    // Random settings over all 72 parameters (the sequencer's among them), the song playing.
    {
        const auto names = order03();
        for (uint32_t r = 0; r < 8; ++r)
        {
            Scenario s;
            s.name = "random03-" + std::to_string (r);
            s.values = randomValues (3000 + r, names);
            s.values.push_back ({ "Output", 0.5 });
            s.seconds = 3.0, s.bpm = 128.0;
            s.events = { on (11, 48), on (6007, 55, 0.6), off (24000, 48), on (30011, 60), param (40009, 13, 0.3), off (60000, 55),
                         param (70001, 1, (double) (r % 8)), param (70001, 0, (double) (r % 3)), on (70001, 52), param (81003, 41, (double) r),
                         param (90007, 39, (double) ((r + 1) % 2)), off (100003, 60), off (110000, 52), on (121000, 45) };
            list.push_back (s);
        }
    }
    // All Sound Off between frames of a tick, so the spring's fade ends and its tank is cleared inside a segment, then
    // notes again through the spring: the SP-16's batched spring loop must pick up as the per-sample one does (0.4.6).
    {
        Scenario s;
        s.name = "sound-off-replay";
        s.events = { on (0, 60), midi (48007, 0xb0, 120, 0), on (72000, 64), midi (144011, 0xb0, 120, 0), on (168000, 67) };
        list.push_back (s);
    }
    // A slot's phase landing exactly on its folder's corners: Drone at Character 0.5 (fold gain 4: corners at 0, at the
    // odd sixteenths and at 0.5), one Chord note at 14,080 Hz, so the slot starts at phase 0 and its steps are exact. At
    // 3,520 Hz a step is 1/8: one from 0.375 passes 0.4375 and lands on 0.5, one from 0.875 lands on the turn and the
    // corner at 0. At 1,760 Hz (fold-corner-step) a step is 1/16 and lands on every corner, the first one ahead. A
    // corner at the phase is passed at that step (as at <= p), not the next (0.4.7).
    for (const auto& [name, key] : { std::pair { "fold-corner-tie", 105 }, std::pair { "fold-corner-step", 93 } })
    {
        Scenario s;
        s.name = name;
        s.values = { { "Play Mode", 1 }, { "Model", 2 }, { "Character", 0.5 } };
        s.rate = 14080.0, s.seconds = 2.0;
        s.events = { on (0, key), off (21120, key) };
        list.push_back (s);
    }
    // 0.4.8, Filter Style, Filter Drive and Reso Comp. Analog on a resonant phrase; Hot with both filters resonant, the
    // cutoff swept from the bottom to the top (the knee's ceiling and its fade by 16 kHz) and F1's Resonance through the
    // top fifth (the knee's fade by Resonance); Digital's Drive on a self-oscillating filter, played into and let go;
    // Hot driven on a low chord; Reso Comp on a Drone through the spring's return, moved, taken off and put back.
    {
        Scenario s;
        s.name = "filter-analog";
        s.values = { { "Model", 1 }, { "Filter Style", 1 }, { "F1 Cutoff", 0.5 }, { "F1 Resonance", 0.7 }, { "Mixer Drive", 0.3 } };
        s.events = phrase();
        s.seconds = 4.0;
        list.push_back (s);
    }
    {
        Scenario s;
        s.name = "filter-hot";
        s.values = { { "Model", 0 }, { "Filter Style", 2 }, { "F1 Cutoff", 0.2 }, { "F1 Resonance", 0.6 }, { "F2 Cutoff", 0.9 },
                     { "F2 Resonance", 0.6 }, { "Env Mode", 1 } };
        s.events = { on (0, 43) };
        for (int i = 1; i <= 40; ++i)
            s.events.push_back (param ((uint64_t) i * 3600, 13, 0.2 + 0.02 * i)); // to 1.0
        for (int i = 1; i <= 10; ++i)
            s.events.push_back (param (144000 + (uint64_t) i * 2400, 14, 0.75 + 0.025 * i)); // to 1.0
        s.events.push_back (param (150000, 13, 0.55));
        s.events.push_back (on (170000, 55));
        s.seconds = 4.5;
        list.push_back (s);
    }
    {
        Scenario s;
        s.name = "filter-drive-digital";
        s.values = { { "Filter Drive", 1.0 }, { "Osc Level", 0.4 }, { "F1 Resonance", 0.95 }, { "F1 Cutoff", 0.55 }, { "Env Mode", 1 } };
        s.events = { on (0, 48), param (48000, 73, 0.3), param (72000, 14, 0.85), off (96000, 48), on (120000, 60), param (140000, 73, 0.0) };
        s.seconds = 4.0;
        list.push_back (s);
    }
    {
        Scenario s;
        s.name = "filter-drive-hot";
        s.values = { { "Play Mode", 1 }, { "Model", 2 }, { "Filter Style", 2 }, { "Filter Drive", 0.7 }, { "F1 Cutoff", 0.35 },
                     { "F1 Resonance", 0.7 }, { "Mixer Drive", 0.6 } };
        s.events = chord();
        s.events.push_back (param (60000, 73, 1.0));
        s.events.push_back (param (90000, 72, 1.0));
        s.events.push_back (param (110000, 72, 0.0));
        s.seconds = 4.0;
        list.push_back (s);
    }
    {
        Scenario s;
        s.name = "reso-comp";
        s.values = { { "Env Mode", 2 }, { "Model", 1 }, { "Reso Comp", 1.0 }, { "F1 Cutoff", 0.5 }, { "F1 Resonance", 0.8 },
                     { "F2 Resonance", 0.6 }, { "F2 Cutoff", 0.7 }, { "Spring Mix", 0.5 }, { "Spring Return", 0.9 }, { "Spring Decay", 0.7 } };
        s.events = { on (1000, 36), off (2000, 36), param (48000, 74, 0.5), param (72000, 74, 0.0), param (96007, 74, 1.0), param (120000, 14, 0.0),
                     param (120000, 16, 0.0), param (144000, 14, 1.0), param (168000, 72, 2.0) };
        silence (s.events, 200000, { 36 });
        s.seconds = 4.5;
        list.push_back (s);
    }
    // Random settings over all 75 parameters.
    {
        const auto names = order08();
        for (uint32_t r = 0; r < 8; ++r)
        {
            Scenario s;
            s.name = "random08-" + std::to_string (r);
            s.values = randomValues (8000 + r, names);
            s.values.push_back ({ "Output", 0.5 });
            s.seconds = 3.0, s.bpm = 128.0;
            s.events = { on (11, 48), on (6007, 55, 0.6), off (24000, 48), on (30011, 60), param (40009, 13, 0.3), off (60000, 55),
                         param (70001, 72, (double) (r % 3)), param (70001, 73, 0.125 * r), on (70001, 52), param (81003, 74, 1.0 - 0.125 * r),
                         param (90007, 14, 0.1 * r), off (100003, 60), off (110000, 52), on (121000, 45) };
            list.push_back (s);
        }
    }
    // Other block sizes (each the same sound as its 128-frame twin) and other rates. (A host tells its transport once a
    // block, so a scenario whose song stops, jumps or wavers sounds where each block size hears it: none is twinned.)
    for (const char* base : { "random-0", "drone-latch", "preset-reed-chord", "self-oscillation", "return-runaway", "seq-song", "seq-free",
                              "random03-0", "preset-metal-steps", "sound-off-replay", "fold-corner-tie", "fold-corner-step", "filter-hot",
                              "filter-drive-digital", "reso-comp", "random08-0", "random08-1" })
        for (uint32_t block : { 1u, 37u, 64u, 4096u })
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
        for (const char* base : { "seq-host", "preset-chip-sequence" })
        {
            Scenario q = *std::find_if (list.begin(), list.end(), [base] (const Scenario& x) { return x.name == base; });
            q.name = std::string (base) + "-" + std::to_string ((int) rate);
            q.rate = rate;
            list.push_back (q);
        }
    }
    // Character dragged on a held Drone (0.4.13), its moves off the control ticks: up and down over one second on each
    // model whose Character does something of its own, and in every block size.
    {
        Scenario s;
        s.name = "character-drag";
        s.values = { { "Env Mode", 2 }, { "Model", 6 }, { "Character", 0.3 }, { "Spread", 0.4 }, { "Env to Character", 0.0 } };
        s.events = { on (1000, 48), off (2000, 48) };
        int model = 0;
        for (const double m : { 6.0, 7.0, 0.0, 3.0, 4.0, 5.0 })
        {
            const uint64_t from = 6000 + 48000 * (uint64_t) model++;
            s.events.push_back (param (from, 1, m));
            for (int i = 0; i < 60; ++i)
                s.events.push_back (param (from + 2000 + 701 * (uint64_t) i, 4, (double) (i < 30 ? i : 60 - i) / 30.0));
        }
        s.seconds = 6.5;
        list.push_back (s);
        for (uint32_t block : { 1u, 37u, 64u, 4096u })
        {
            Scenario b = s;
            b.name = "character-drag-block-" + std::to_string (block);
            b.block = block;
            list.push_back (b);
        }
    }
#ifdef ECHELON_SP16
    // Zero Spread selects the moving Organ corners. Cross both extra pairs
    // of folds between ticks, then reverse on an adjacent frame.
    {
        Scenario s;
        s.name = "organ-unison-drag";
        s.values = { { "Model", 0 }, { "Spread", 0 }, { "Character", 0 } };
        s.events = { on (7, 60), param (739, 4, 1.0), param (3111, 4, 0.0), param (3112, 4, 0.85),
                     param (3621, 4, 0.0), off (7200, 60) };
        s.seconds = 0.20;
        list.push_back (s);
        s.name += "-block-37";
        s.block = 37;
        list.push_back (s);
    }
#endif
    return list;
}
} // namespace
