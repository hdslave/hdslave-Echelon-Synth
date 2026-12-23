// Echelon's cost: renders a patch through the CLAP entry for SECONDS at RATE in BLOCK-frame blocks, as a host plays
// it, and prints a checksum of the output (so the work cannot be optimised away). tools/bench.sh counts its
// instructions under callgrind for the MPC (48 kHz, 128 frames); tools/bench-sp16.sh counts the guest instructions of
// each process call under qemu-arm as a Cortex-A9 for the SP-16 (44.1 kHz, 64 frames), between bench_begin() and
// bench_end().
//   bench MODE [SECONDS [RATE [BLOCK]]]
// Modes: hot-<model>-<mono|chord> for each of the eight models (everything busy: eight strands or eight held notes,
// both resonances high, Spring Return and Mix up, every modulation moving, a retrigger every quarter second), each
// also as hot-<model>-<mono|chord>-feedback (both resonances and Spring Return at their tops: the filters sustain
// themselves and the loop runs away), -analog (Filter Style on Analog) and -hotdrive (Hot, Filter Drive and Reso Comp at
// their tops; 0.4.8) and, after any of them, -drag (Character dragged up and down, a value every 16 ms: a finger on the
// SP-16 page's XY field; 0.4.13); hot-sequence (the hot Organ patch played by the sequencer on the song's clock in
// 32nd notes, every step Both); typical (an Organ line at Init's settings); stopped (nothing sounding, the transport
// stopped).
#include "../src/echelon.cpp"

#include <cctype>
#include <string>
#include <vector>

extern "C" __attribute__ ((noinline, noclone)) void bench_begin() { asm volatile ("" ::: "memory"); }
extern "C" __attribute__ ((noinline, noclone)) void bench_end() { asm volatile ("" ::: "memory"); }

namespace
{
struct Ev
{
    uint64_t frame;
    int kind; // 0 param, 1 note on, 2 note off
    uint32_t id;
    double value;
};

std::vector<Ev> patch (const std::string& mode, double seconds, double rate, bool& playing)
{
    using namespace echelon::ParamId;
    std::vector<Ev> e;
    playing = mode != "stopped";
    auto p = [&] (uint32_t id, double v) { e.push_back ({ 0, 0, id, v }); };
    const uint64_t frames = (uint64_t) (seconds * rate);
    if (mode.rfind ("hot-", 0) == 0)
    {
        const std::string name = mode.substr (4, mode.find ('-', 4) - 4);
        const bool chord = mode.find ("-chord") != std::string::npos, sequence = name == "sequence";
        int m = 0;
        for (int i = 0; i < 8; ++i)
        {
            std::string lower = echelon::modelChoices[i];
            for (char& c : lower)
                c = (char) std::tolower ((unsigned char) c);
            if (lower == name)
                m = i;
        }
        p (model, m);
        p (playMode, chord ? 1 : 0);
        p (spread, 1.0), p (character, 0.8), p (percLevel, 0.6), p (mixerDrive, 0.6), p (f1Resonance, 0.8), p (f2Resonance, 0.7),
            p (f1Cutoff, 0.7), p (f2Cutoff, 0.75), p (keyTrack, 0.5), p (glide, 0.3), p (envToF1, 0.4), p (envToCharacter, 0.4),
            p (envToSpread, 0.3), p (lfoShape, 5), p (lfoRate, 0.6), p (lfoSlew, 0.3), p (lfoToPitch, 0.05), p (lfoToF2, 0.5),
            p (lfoToSpread, 0.4), p (lfoToCharacter, 0.4), p (springMix, 0.5), p (springReturn, 0.7), p (springDecay, 0.8),
            p (decayRelease, 0.6), p (chordRetrig, 1);
        // -feedback: both filters past their self-oscillation points and the return over unity (L2's dearest path).
        if (mode.find ("-feedback") != std::string::npos)
            p (f1Resonance, 1.0), p (f2Resonance, 1.0), p (springReturn, 1.0);
        // 0.4.8: -analog, Filter Style on Analog; -hotdrive, Hot with all of Filter Drive and Reso Comp (the dearest).
        if (mode.find ("-analog") != std::string::npos)
            p (filterStyle, 1);
        if (mode.find ("-hotdrive") != std::string::npos)
            p (filterStyle, 2), p (filterDrive, 1.0), p (resoComp, 1.0);
        if (sequence)
        {
            p (playMode, 2), p (seqRun, 1), p (clockDiv, 7), p (swing, 0.6), p (chance, 0.9), p (quantize, 2), p (direction, 2);
            for (int s = 0; s < 8; ++s)
                p (stepPitch (s), (double) ((s * 5) % 13 - 4)), p (stepGate (s), 3);
            return e;
        }
        // Noise's steps grow with pitch: it plays high.
        const int base = m == 7 ? 72 : 48;
        const int keys[8] = { 0, 4, 7, 11, 14, 17, 21, 24 };
        const int held = chord ? 8 : 1;
        for (int i = 0; i < held; ++i)
            e.push_back ({ 0, 1, (uint32_t) (base + keys[i]), 0.8 });
        // A retrigger every quarter second, a different note each time (glide, the percussion, a Chord steal).
        for (uint64_t f = (uint64_t) (rate / 4), k = 0; f < frames; f += (uint64_t) (rate / 4), ++k)
        {
            const uint32_t key = (uint32_t) (base + keys[k % 8] + 12);
            e.push_back ({ f, 1, key, 0.7 });
            e.push_back ({ f + (uint64_t) (rate / 8), 2, key, 0.0 });
        }
        if (mode.find ("-drag") != std::string::npos)
        {
            for (uint64_t f = (uint64_t) (rate / 10), k = 0; f < frames; f += (uint64_t) (rate * 0.016), ++k)
                e.push_back ({ f, 0, character, (double) (k % 60 < 30 ? k % 60 : 60 - k % 60) / 30.0 });
            std::stable_sort (e.begin(), e.end(), [] (const Ev& a, const Ev& b) { return a.frame < b.frame; });
        }
    }
    else if (mode == "typical")
    {
        // Init, a line of eighth notes at 120 BPM, each held for most of its length.
        const int line[8] = { 48, 55, 58, 60, 63, 60, 58, 55 };
        for (uint64_t f = 0, k = 0; f < frames; f += (uint64_t) (rate / 4), ++k)
        {
            e.push_back ({ f, 1, (uint32_t) line[k % 8], 0.8 });
            e.push_back ({ f + (uint64_t) (rate / 5), 2, (uint32_t) line[k % 8], 0.0 });
        }
    }
    return e;
}
} // namespace

int main (int argc, char** argv)
{
    const std::string mode = argc > 1 ? argv[1] : "hot-reed-chord";
    const double seconds = argc > 2 ? std::atof (argv[2]) : 4.0;
    const double rate = argc > 3 ? std::atof (argv[3]) : 48000.0;
    const uint32_t block = argc > 4 ? (uint32_t) std::atoi (argv[4]) : 128;

    static const clap_host host { CLAP_VERSION, nullptr, "bench", "", "", "1", [] (const clap_host*, const char*) -> const void* { return nullptr; },
                                  [] (const clap_host*) {}, [] (const clap_host*) {}, [] (const clap_host*) {} };
    clap_entry.init ("");
    const auto* factory = static_cast<const clap_plugin_factory*> (clap_entry.get_factory (CLAP_PLUGIN_FACTORY_ID));
    const clap_plugin* plugin = factory->create_plugin (factory, &host, "com.hdslave.echelon");
    plugin->init (plugin);
    plugin->activate (plugin, rate, 1, block);
    plugin->start_processing (plugin);

    bool playing = true;
    const std::vector<Ev> events = patch (mode, seconds, rate, playing);
    const uint64_t frames = (uint64_t) (seconds * rate);
    std::vector<float> left (block), right (block);
    float* outs[2] = { left.data(), right.data() };
    double checksum = 0.0;
    std::vector<clap_event_param_value> values;
    std::vector<clap_event_note> notes;
    std::vector<const clap_event_header*> order;
    values.reserve (events.size()), notes.reserve (events.size()), order.reserve (events.size());
    size_t next = 0;
    for (uint64_t at = 0; at < frames; at += block)
    {
        const uint32_t n = (uint32_t) std::min<uint64_t> (block, frames - at);
        values.clear(), notes.clear(), order.clear();
        for (; next < events.size() && events[next].frame < at + n; ++next)
        {
            const Ev& ev = events[next];
            const uint32_t t = (uint32_t) (ev.frame - at);
            if (ev.kind == 0)
            {
                clap_event_param_value v {};
                v.header = { sizeof (v), t, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0 };
                v.param_id = ev.id, v.note_id = v.port_index = v.channel = v.key = -1, v.value = ev.value;
                values.push_back (v);
                order.push_back (&values.back().header);
            }
            else
            {
                clap_event_note note {};
                note.header = { sizeof (note), t, CLAP_CORE_EVENT_SPACE_ID, (uint16_t) (ev.kind == 1 ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF), 0 };
                note.note_id = -1, note.port_index = 0, note.channel = 0, note.key = (int16_t) ev.id, note.velocity = ev.value;
                notes.push_back (note);
                order.push_back (&notes.back().header);
            }
        }
        std::stable_sort (order.begin(), order.end(), [] (const clap_event_header* a, const clap_event_header* b) { return a->time < b->time; });
        struct In { std::vector<const clap_event_header*>* o; } in { &order };
        clap_input_events input { &in, [] (const clap_input_events* e) { return (uint32_t) static_cast<In*> (e->ctx)->o->size(); },
                                  [] (const clap_input_events* e, uint32_t i) { return (*static_cast<In*> (e->ctx)->o)[i]; } };
        clap_output_events output { nullptr, [] (const clap_output_events*, const clap_event_header*) { return true; } };
        clap_event_transport t {};
        t.header = { sizeof (t), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_TRANSPORT, 0 };
        t.flags = CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_BEATS_TIMELINE | (playing ? CLAP_TRANSPORT_IS_PLAYING : 0);
        t.tempo = 120.0;
        t.song_pos_beats = playing ? (clap_beattime) std::llround ((double) at * 2.0 / rate * (double) CLAP_BEATTIME_FACTOR) : 0;
        clap_audio_buffer buffer {};
        buffer.data32 = outs;
        buffer.channel_count = 2;
        clap_process p {};
        p.steady_time = (int64_t) at;
        p.frames_count = n;
        p.transport = &t;
        p.audio_outputs = &buffer;
        p.audio_outputs_count = 1;
        p.in_events = &input;
        p.out_events = &output;
        bench_begin();
        plugin->process (plugin, &p);
        bench_end();
        for (uint32_t i = 0; i < n; ++i)
            checksum += (double) left[i] * left[i] + (double) right[i] * right[i];
    }
    plugin->stop_processing (plugin);
    plugin->deactivate (plugin);
    plugin->destroy (plugin);
    clap_entry.deinit();
    std::printf ("%s: %.0f s at %.0f Hz in %u-frame blocks, checksum %.6g\n", mode.c_str(), seconds, rate, block, checksum);
    return 0;
}
