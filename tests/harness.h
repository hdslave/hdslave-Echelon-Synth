// A small CLAP host for the tests (tests/host.cpp, tests/fingerprint.cpp): it loads the plug-in from its file, plays
// events at absolute frames (each lands on its frame, whatever the block size) and hands the output back.
#pragma once

#include <clap/clap.h>

#include "../src/melodee_screen.h"

#include <clap/ext/remote-controls.h>
#include <sixteen/screen.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace harness
{
struct Event
{
    uint64_t frame = 0;
    enum Kind { param, noteOn, noteOff, choke, midi } kind = param;
    uint32_t id = 0;     // a parameter's id
    double value = 0.0;  // its value, or a note's velocity
    int key = -1, channel = 0;
    int32_t noteId = -1;
    uint8_t bytes[3] {};
};
inline Event param (uint64_t frame, uint32_t id, double value)
{
    Event e;
    e.frame = frame, e.kind = Event::param, e.id = id, e.value = value;
    return e;
}
inline Event on (uint64_t frame, int key, double velocity = 0.9, int channel = 0, int32_t noteId = -1)
{
    Event e;
    e.frame = frame, e.kind = Event::noteOn, e.key = key, e.value = velocity, e.channel = channel, e.noteId = noteId;
    return e;
}
inline Event off (uint64_t frame, int key, int channel = 0, int32_t noteId = -1)
{
    Event e;
    e.frame = frame, e.kind = Event::noteOff, e.key = key, e.channel = channel, e.noteId = noteId;
    return e;
}
inline Event choke (uint64_t frame, int key, int channel = -1, int32_t noteId = -1)
{
    Event e;
    e.frame = frame, e.kind = Event::choke, e.key = key, e.channel = channel, e.noteId = noteId;
    return e;
}
inline Event midi (uint64_t frame, uint8_t a, uint8_t b, uint8_t c)
{
    Event e;
    e.frame = frame, e.kind = Event::midi, e.bytes[0] = a, e.bytes[1] = b, e.bytes[2] = c;
    return e;
}
// What hdslaveOS's silence() sends (host-facts, "Silence"): CC 120 and 123 at 0 on all 16 channels, which its CLAP
// instance also turns into a choke of each played key and a note-off of each held key.
inline void silence (std::vector<Event>& list, uint64_t frame, const std::vector<int>& keys)
{
    for (int k : keys)
        list.push_back (choke (frame, k, 0));
    for (int k : keys)
        list.push_back (off (frame, k, 0));
    for (uint8_t ch = 0; ch < 16; ++ch)
    {
        list.push_back (midi (frame, (uint8_t) (0xb0 | ch), 120, 0));
        list.push_back (midi (frame, (uint8_t) (0xb0 | ch), 123, 0));
    }
}

struct Library
{
    void* handle = nullptr;
    const clap_plugin_entry* entry = nullptr;
    const clap_plugin_factory* factory = nullptr;
    bool load (const char* path)
    {
        handle = dlopen (path, RTLD_NOW | RTLD_LOCAL);
        entry = handle != nullptr ? static_cast<const clap_plugin_entry*> (dlsym (handle, "clap_entry")) : nullptr;
        if (entry == nullptr || ! entry->init (path))
            return false;
        factory = static_cast<const clap_plugin_factory*> (entry->get_factory (CLAP_PLUGIN_FACTORY_ID));
        return factory != nullptr;
    }
    ~Library()
    {
        if (entry != nullptr)
            entry->deinit();
        if (handle != nullptr)
            dlclose (handle);
    }
};

// The host side: counts what the plug-in asks for, and offers the test-only load hook when given one.
struct Host
{
    clap_host clap {};
    int callbacks = 0, processes = 0, rescans = 0, flushes = 0, redraws = 0, runs = 0;
    // hdslaveOS 0.11's screen host (melodee.screen-host/2) when `offerKeys`: the printed buttons the page takes. Without
    // `offerMelodee` neither Melodee host is offered; with `offerSample`, the sample SDK's sample.screen-host/1 (host 2's
    // table under its own name).
    bool offerKeys = true, offerMelodee = true, offerSample = false;
    uint32_t keys = 0;
    int keyCalls = 0;
    // hdslaveOS's screen host (melodee.screen-host/1): counts the redraws asked for, and those that also run a block.
    melodee_screen_host_t screen { [] (const void* h, uint32_t flags) {
        auto* self = static_cast<Host*> (static_cast<const clap_host*> (h)->host_data);
        ++self->redraws;
        if ((flags & MELODEE_SCREEN_RUN) != 0)
            ++self->runs;
    } };
    // DriftOS's side of the SP-16 page when `offerSixteen`: org.sixteen.screen-host/2's redraw requests,
    // clap.remote-controls' changed() and suggest_page(), clap.state's mark_dirty().
    bool offerSixteen = true;
    int redraws16 = 0, remoteChanges = 0, suggests = 0, dirties = 0;
    uint32_t suggested = 0xffffffffu;
    sixteen_host_screen_t screen16 { sizeof (sixteen_host_screen_t), SIXTEEN_SCREEN_VERSION, [] (const void* h) {
                                        ++static_cast<Host*> (static_cast<const clap_host*> (h)->host_data)->redraws16;
                                    } };
    clap_host_remote_controls remote { [] (const clap_host* h) { ++static_cast<Host*> (h->host_data)->remoteChanges; },
                                       [] (const clap_host* h, clap_id page) {
                                           auto* self = static_cast<Host*> (h->host_data);
                                           self->suggested = page, ++self->suggests;
                                       } };
    clap_host_state hostState { [] (const clap_host* h) { ++static_cast<Host*> (h->host_data)->dirties; } };
    std::function<void (int)> loadPoint;
    struct Hook { void (*point) (const clap_host*, int); } hook { [] (const clap_host* h, int step) {
        auto* self = static_cast<Host*> (h->host_data);
        if (self->loadPoint)
            self->loadPoint (step);
    } };
    melodee_screen_host_2_t screen2 { [] (const void* h, uint32_t flags) {
                                         auto* self = static_cast<Host*> (static_cast<const clap_host*> (h)->host_data);
                                         ++self->redraws;
                                         if ((flags & MELODEE_SCREEN_RUN) != 0)
                                             ++self->runs;
                                     },
                                      [] (const void* h, uint32_t keys) {
                                          auto* self = static_cast<Host*> (static_cast<const clap_host*> (h)->host_data);
                                          self->keys = keys, ++self->keyCalls;
                                      } };
    clap_host_params params { [] (const clap_host* h, clap_param_rescan_flags) { ++static_cast<Host*> (h->host_data)->rescans; },
                              [] (const clap_host*, clap_id, clap_param_clear_flags) {},
                              [] (const clap_host* h) { ++static_cast<Host*> (h->host_data)->flushes; } };
    Host()
    {
        clap = { CLAP_VERSION, this, "echelon-tests", "", "", "1",
                 [] (const clap_host* h, const char* id) -> const void* {
                     auto* self = static_cast<Host*> (h->host_data);
                     if (std::strcmp (id, "hdslave.test.load-point") == 0 && self->loadPoint)
                         return &self->hook;
                     if (std::strcmp (id, CLAP_EXT_PARAMS) == 0)
                         return &self->params;
                     if (std::strcmp (id, MELODEE_SCREEN_CLAP_HOST) == 0 && self->offerMelodee)
                         return &self->screen;
                     if (std::strcmp (id, MELODEE_SCREEN_CLAP_HOST_2) == 0 && self->offerKeys && self->offerMelodee)
                         return &self->screen2;
                     if (std::strcmp (id, "sample.screen-host/1") == 0 && self->offerSample)
                         return &self->screen2;
                     if (std::strcmp (id, SIXTEEN_EXT_SCREEN_HOST) == 0 && self->offerSixteen)
                         return &self->screen16;
                     if (std::strcmp (id, CLAP_EXT_REMOTE_CONTROLS) == 0)
                         return &self->remote;
                     if (std::strcmp (id, CLAP_EXT_STATE) == 0)
                         return &self->hostState;
                     return nullptr;
                 },
                 [] (const clap_host*) {}, [] (const clap_host* h) { ++static_cast<Host*> (h->host_data)->processes; },
                 [] (const clap_host* h) { ++static_cast<Host*> (h->host_data)->callbacks; } };
    }
};

// The song's transport for a block starting at `frame`: playing or not, and where (in beats).
struct Place
{
    bool playing = true;
    double beats = 0.0;
};
using Transport = std::function<Place (uint64_t frame, double rate, double bpm)>;
// Playing from the top at the tempo the host reports.
inline Place songFromTop (uint64_t frame, double rate, double bpm) { return { true, (double) frame * bpm / (60.0 * rate) }; }

struct Instance
{
    const clap_plugin* plugin = nullptr;
    const clap_plugin_params* params = nullptr;
    const clap_plugin_state* state = nullptr;
    const clap_plugin_preset_load* presets = nullptr;
    std::map<std::string, clap_id> ids;
    double rate = 48000.0, bpm = 120.0;
    uint64_t framesDone = 0;
    bool active = false;
    std::vector<std::pair<clap_id, double>> told; // the values the plug-in sent the host, in order
    // Everything about parameters the plug-in sent, in order: values and gestures (type, id, value). `refuse` makes the
    // output queue refuse that many events first.
    struct Sent
    {
        uint16_t type;
        clap_id id;
        double value;
    };
    std::vector<Sent> sent;
    int refuse = 0;
    clap_output_events outputEvents()
    {
        return { this, [] (const clap_output_events* o, const clap_event_header* e) {
                    auto* self = static_cast<Instance*> (o->ctx);
                    if (e->space_id != CLAP_CORE_EVENT_SPACE_ID)
                        return true;
                    if (self->refuse > 0)
                    {
                        --self->refuse;
                        return false;
                    }
                    if (e->type == CLAP_EVENT_PARAM_VALUE)
                    {
                        const auto* v = reinterpret_cast<const clap_event_param_value*> (e);
                        self->told.push_back ({ v->param_id, v->value });
                        self->sent.push_back ({ e->type, v->param_id, v->value });
                    }
                    else if (e->type == CLAP_EVENT_PARAM_GESTURE_BEGIN || e->type == CLAP_EVENT_PARAM_GESTURE_END)
                        self->sent.push_back ({ e->type, reinterpret_cast<const clap_event_param_gesture*> (e)->param_id, 0.0 });
                    return true;
                } };
    }
    // A flush with nothing in it: what the plug-in has to tell goes out.
    void flush()
    {
        clap_input_events none { nullptr, [] (const clap_input_events*) { return 0u; }, [] (const clap_input_events*, uint32_t) -> const clap_event_header* { return nullptr; } };
        const clap_output_events out = outputEvents();
        params->flush (plugin, &none, &out);
    }

    Instance (const Library& library, const clap_host* host)
    {
        plugin = library.factory->create_plugin (library.factory, host, library.factory->get_plugin_descriptor (library.factory, 0)->id);
        if (plugin == nullptr || ! plugin->init (plugin))
            return;
        params = static_cast<const clap_plugin_params*> (plugin->get_extension (plugin, CLAP_EXT_PARAMS));
        state = static_cast<const clap_plugin_state*> (plugin->get_extension (plugin, CLAP_EXT_STATE));
        presets = static_cast<const clap_plugin_preset_load*> (plugin->get_extension (plugin, CLAP_EXT_PRESET_LOAD));
        for (uint32_t i = 0; params != nullptr && i < params->count (plugin); ++i)
        {
            clap_param_info info {};
            params->get_info (plugin, i, &info);
            ids[info.name] = info.id;
        }
    }
    ~Instance()
    {
        if (plugin == nullptr)
            return;
        if (active)
            plugin->stop_processing (plugin), plugin->deactivate (plugin);
        plugin->destroy (plugin);
    }
    Instance (const Instance&) = delete;
    Instance& operator= (const Instance&) = delete;

    void activate (double sampleRate = 48000.0, uint32_t maxFrames = 4096)
    {
        rate = sampleRate;
        plugin->activate (plugin, rate, 1, maxFrames);
        plugin->start_processing (plugin);
        active = true;
        framesDone = 0;
    }
    clap_id id (const std::string& name) const
    {
        const auto it = ids.find (name);
        if (it == ids.end())
        {
            std::printf ("no parameter %s\n", name.c_str());
            return CLAP_INVALID_ID;
        }
        return it->second;
    }
    bool preset (const char* key) { return presets != nullptr && presets->from_location (plugin, CLAP_PRESET_DISCOVERY_LOCATION_PLUGIN, nullptr, key); }
    double value (const std::string& name) const
    {
        double v = 0.0;
        params->get_value (plugin, id (name), &v);
        return v;
    }
    std::vector<uint8_t> save() const
    {
        std::vector<uint8_t> bytes;
        clap_ostream os { &bytes, [] (const clap_ostream* s, const void* data, uint64_t n) -> int64_t {
            auto* to = static_cast<std::vector<uint8_t>*> (s->ctx);
            to->insert (to->end(), (const uint8_t*) data, (const uint8_t*) data + n);
            return (int64_t) n;
        } };
        state->save (plugin, &os);
        return bytes;
    }
    bool load (const std::vector<uint8_t>& bytes)
    {
        struct Reader { const std::vector<uint8_t>* v; size_t at; } reader { &bytes, 0 };
        clap_istream is { &reader, [] (const clap_istream* s, void* to, uint64_t n) -> int64_t {
            auto* r = static_cast<Reader*> (s->ctx);
            const size_t k = std::min<size_t> ((size_t) n, r->v->size() - r->at);
            std::memcpy (to, r->v->data() + r->at, k);
            r->at += k;
            return (int64_t) k;
        } };
        return state->load (plugin, &is);
    }

    // Renders `frames` more frames in blocks of `block`, playing the events whose frames (counted from activation)
    // fall in them, each at its frame; appends the output to left and right.
    void render (uint64_t frames, uint32_t block, const std::vector<Event>& events, std::vector<float>& left, std::vector<float>& right,
                 const Transport& transport = songFromTop)
    {
        std::vector<float> l (block), r (block);
        const uint64_t end = framesDone + frames;
        while (framesDone < end)
        {
            const uint32_t n = (uint32_t) std::min<uint64_t> (block, end - framesDone);
            std::vector<clap_event_param_value> values;
            std::vector<clap_event_note> notes;
            std::vector<clap_event_midi> midis;
            values.reserve (events.size()), notes.reserve (events.size()), midis.reserve (events.size());
            std::vector<const clap_event_header*> order;
            for (const auto& e : events)
            {
                if (e.frame < framesDone || e.frame >= framesDone + n)
                    continue;
                const uint32_t t = (uint32_t) (e.frame - framesDone);
                switch (e.kind)
                {
                    case Event::param:
                    {
                        clap_event_param_value v {};
                        v.header = { sizeof (v), t, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0 };
                        v.param_id = e.id;
                        v.note_id = v.port_index = v.channel = v.key = -1;
                        v.value = e.value;
                        values.push_back (v);
                        order.push_back (&values.back().header);
                        break;
                    }
                    case Event::noteOn:
                    case Event::noteOff:
                    case Event::choke:
                    {
                        clap_event_note note {};
                        const uint16_t type = e.kind == Event::noteOn ? CLAP_EVENT_NOTE_ON : e.kind == Event::noteOff ? CLAP_EVENT_NOTE_OFF : CLAP_EVENT_NOTE_CHOKE;
                        note.header = { sizeof (note), t, CLAP_CORE_EVENT_SPACE_ID, type, 0 };
                        note.note_id = e.noteId, note.port_index = 0, note.channel = (int16_t) e.channel, note.key = (int16_t) e.key;
                        note.velocity = e.value;
                        notes.push_back (note);
                        order.push_back (&notes.back().header);
                        break;
                    }
                    case Event::midi:
                    {
                        clap_event_midi m {};
                        m.header = { sizeof (m), t, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_MIDI, 0 };
                        m.port_index = 0;
                        std::memcpy (m.data, e.bytes, 3);
                        midis.push_back (m);
                        order.push_back (&midis.back().header);
                        break;
                    }
                }
            }
            std::stable_sort (order.begin(), order.end(), [] (const clap_event_header* a, const clap_event_header* b) { return a->time < b->time; });
            struct In { std::vector<const clap_event_header*>* o; } in { &order };
            clap_input_events input { &in, [] (const clap_input_events* e) { return (uint32_t) static_cast<In*> (e->ctx)->o->size(); },
                                      [] (const clap_input_events* e, uint32_t i) { return (*static_cast<In*> (e->ctx)->o)[i]; } };
            clap_output_events output = outputEvents();
            const Place place = transport ? transport (framesDone, rate, bpm) : Place { false, 0.0 };
            clap_event_transport t {};
            t.header = { sizeof (t), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_TRANSPORT, 0 };
            t.flags = CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_BEATS_TIMELINE | CLAP_TRANSPORT_HAS_TIME_SIGNATURE
                    | (place.playing ? CLAP_TRANSPORT_IS_PLAYING : 0);
            t.tempo = bpm;
            t.song_pos_beats = (clap_beattime) std::llround (place.beats * (double) CLAP_BEATTIME_FACTOR);
            t.tsig_num = 4, t.tsig_denom = 4;
            float* outs[2] = { l.data(), r.data() };
            clap_audio_buffer buffer {};
            buffer.data32 = outs;
            buffer.channel_count = 2;
            clap_process p {};
            p.steady_time = (int64_t) framesDone;
            p.frames_count = n;
            p.transport = &t;
            p.audio_outputs = &buffer;
            p.audio_outputs_count = 1;
            p.in_events = &input;
            p.out_events = &output;
            plugin->process (plugin, &p);
            left.insert (left.end(), l.begin(), l.begin() + n);
            right.insert (right.end(), r.begin(), r.begin() + n);
            framesDone += n;
        }
    }
};

inline uint64_t fnv (uint64_t h, const void* data, size_t n)
{
    const auto* p = static_cast<const uint8_t*> (data);
    for (size_t i = 0; i < n; ++i)
        h = (h ^ p[i]) * 0x100000001b3ull;
    return h;
}
// The output's bits, a frame at a time: the same whatever the block size.
inline uint64_t hashOf (const std::vector<float>& left, const std::vector<float>& right)
{
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < left.size(); ++i)
    {
        h = fnv (h, &left[i], sizeof (float));
        h = fnv (h, &right[i], sizeof (float));
    }
    return h;
}
inline float peakOf (const std::vector<float>& v, size_t from = 0, size_t to = (size_t) -1)
{
    float p = 0.0f;
    const size_t end = std::min (to, v.size());
    for (size_t i = from; i < end; ++i)
        p = std::max (p, std::fabs (v[i]));
    return p;
}
inline double rmsOf (const std::vector<float>& v, size_t from = 0, size_t to = (size_t) -1)
{
    double s = 0.0;
    size_t n = 0;
    const size_t end = std::min (to, v.size());
    for (size_t i = from; i < end; ++i, ++n)
        s += (double) v[i] * v[i];
    return n > 0 ? std::sqrt (s / (double) n) : 0.0;
}
inline bool finite (const std::vector<float>& v)
{
    for (float x : v)
        if (! std::isfinite (x))
            return false;
    return true;
}
} // namespace harness
