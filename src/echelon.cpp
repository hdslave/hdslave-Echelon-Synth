// Echelon: eight oscillator strands as one stack or an eight-note chord, a percussion voice, two filters and a spring
// tank that feeds back into the mix, and an eight-step sequencer, as a CLAP plug-in for the Akai MPC Sample (and the
// SP-16). This file is the CLAP side: the factory, ports, parameters, state, presets and the process call, which cuts
// the block at each event so every change lands on its frame. The sound is in engine.h; the MPC's page is in screen.h,
// the SP-16's in screen_sp16.h. The SP-16 build (ECHELON_SP16) leaves out what only an MPC host uses: its page, its pad
// map and its host extensions.
#include "engine.h"
#ifndef ECHELON_SP16
#include "melodee_screen.h"
#endif
#include "params.h"
#include "presets.h"
#include "screen.h"
#include "screen_sp16.h"

#include <clap/clap.h>
#include <sixteen/transpose.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <new>

namespace echelon
{
namespace
{
const char* const features[] = { CLAP_PLUGIN_FEATURE_INSTRUMENT, CLAP_PLUGIN_FEATURE_SYNTHESIZER, CLAP_PLUGIN_FEATURE_STEREO, nullptr };

#ifndef ECHELON_SP16
// The pads as hdslaveOS reads them from a plug-in's library (a drum map; the plan, "MPC Drum Map", Option A): a plug-in
// track on Echelon plays its pads as notes 36-51 (pads A01-A16) whatever the track's octave, key or scale, and its
// - / + move the bank (B 52-67, C 68-83, D 84-99). In Sequence pads 1-8 audition steps 1-8 and pads 9-16 again, an
// octave a bank (padOf, params.h); Mono and Chord play the notes as they are. Kept in the binary by padsJson().
[[gnu::used]] const char padMapJson[] =
    "{\"pad_layout\":\"drums\",\"name\":\"hdslave Echelon\",\"levels\":{"
    "\"p1\":{\"name\":\"Step 1\",\"note\":36},\"p2\":{\"name\":\"Step 2\",\"note\":37},"
    "\"p3\":{\"name\":\"Step 3\",\"note\":38},\"p4\":{\"name\":\"Step 4\",\"note\":39},"
    "\"p5\":{\"name\":\"Step 5\",\"note\":40},\"p6\":{\"name\":\"Step 6\",\"note\":41},"
    "\"p7\":{\"name\":\"Step 7\",\"note\":42},\"p8\":{\"name\":\"Step 8\",\"note\":43},"
    "\"p9\":{\"name\":\"Step 1\",\"note\":44},\"p10\":{\"name\":\"Step 2\",\"note\":45},"
    "\"p11\":{\"name\":\"Step 3\",\"note\":46},\"p12\":{\"name\":\"Step 4\",\"note\":47},"
    "\"p13\":{\"name\":\"Step 5\",\"note\":48},\"p14\":{\"name\":\"Step 6\",\"note\":49},"
    "\"p15\":{\"name\":\"Step 7\",\"note\":50},\"p16\":{\"name\":\"Step 8\",\"note\":51}}}";
const char* padsJson()
{
    const char* volatile json = padMapJson;
    return json;
}
#endif

const clap_plugin_descriptor descriptor {
    CLAP_VERSION, "com.hdslave.echelon", "hdslave Echelon", "hdslave", "", "", "", ECHELON_VERSION,
    "Eight oscillator strands as one stack, an eight-note chord or an eight-step sequence: eight models, a percussion "
    "voice, two filters and a spring tank that feeds back into the mix",
    features,
};

struct Plugin
{
    clap_plugin clap {};
    const clap_host* host = nullptr;
    // Every parameter's value. The audio thread writes it from events; the main thread reads it, and writes it when
    // a state is loaded. The engine notices those at the next block.
    std::atomic<float> values[paramCount];
    std::atomic<bool> mainChanged { false }; // the main thread wrote values (a state, a preset, a flush): look at them
    // A load (setAll) writes its values while this count is odd, and makes it even after them. A block takes the values
    // only from an even count that did not move while it read them: the whole load or none of it, whatever else set
    // mainChanged. `loadTaken` (the audio side's; the main thread's while not active) is the count last taken: a newer
    // one settles every glide and lets go of the runtime latches.
    std::atomic<uint32_t> loadCount { 0 };
    uint32_t loadTaken = 0;
    float applied[paramCount] {};
    Engine engine;
    std::atomic<bool> active { false }; // written on the main thread, read wherever a flush lands
    // Character's and Spread's texts follow Model, LFO Rate's follows LFO Sync and LFO Shape, the step pitches' follow
    // Quantize: when one moves, the host is asked (from the main thread) to read the texts again.
    std::atomic<bool> textStale { false };
    const clap_host_params* hostParams = nullptr;

    // The MPC's page (melodee.screen/1). Its edits go out through `outgoing` (a bit a row, two words for 72 rows: the
    // value goes to the host at the next process or flush), its buttons through `presses` (Press bits), played at the
    // first frame of the next block if no more than half a second of audio was rendered since (pressFrame, framesDone).
    // The SP-16's page (below) uses `presses` too, and `outgoing` when its queue is full.
#ifndef ECHELON_SP16
    const melodee_screen_host_t* hostScreen = nullptr;
    // hdslaveOS 0.11's screen host (melodee.screen-host/2): redraw() and keys(). Through keys() the page takes ERASE
    // while it has something to remove (a held Drone, latched keys on KEYS): hdslaveOS keeps Shift+Push for Back.
    const melodee_screen_host_2_t* hostScreen2 = nullptr;
    uint32_t keysOffered = 0;
#endif
    PageState pageState;
#ifndef ECHELON_SP16
    Screen screen { values, pageState };
#endif
    std::atomic<uint64_t> outgoing[2] {};
    std::atomic<uint32_t> presses { 0 };
    std::atomic<int64_t> pressFrame { -1 }, framesDone { 0 };
    std::atomic<bool> valuesStale { false }; // the engine moved a value (a key latch's Chord): the host reads them again
    // Audio thread: PLAY's C4 audition and when it lets go; what was published last.
    int64_t auditionOffAt = -1;
    float level = 0.0f;
    bool valuesMoved = false; // a value came in an event: the page shows it
    struct Published
    {
        int step = -1, clock = -1, meter = -1;
        uint32_t plates = 0, slots = 0, triggers = 0;
        bool drone = false, sounding = false, sequencing = false, playing = false;
        float bpm = 0.0f;
    } published;
#ifndef ECHELON_SP16
    // Main thread: the page animates while the song plays, and for screenRestMs after an input, a pot move or a note.
    uint64_t screenBusyMs = 0;
    bool screenTouched = true;
    int16_t shownPots[3] = { -1, -1, -1 };
    uint32_t seenTriggers = 0;
#endif

    // The SP-16's page (org.sixteen.screen/2, and /1 for hosts that only know it), on DriftOS. Its edits go to the host
    // through `queue` (main thread writes, process or flush reads): each value inside its own gesture, an XY drag's two
    // inside one pair of gestures that stays open until the finger lets go. The encoders' pages (clap.remote-controls)
    // are offered only to a host of org.sixteen.screen-host/2: elsewhere (the MPC) the parameter modules stand.
    const sixteen_host_screen_t* hostScreen16 = nullptr;
    const clap_host_remote_controls* hostRemote = nullptr;
    const clap_host_state* hostState = nullptr;
    ScreenSp16 screen16 { values, pageState };
    std::atomic<bool> redraw16Asked { false };
    struct ScreenEvent
    {
        uint16_t type; // CLAP_EVENT_PARAM_GESTURE_BEGIN, _VALUE, _GESTURE_END, or superseded
        uint32_t id;
        float value;
    };
    static constexpr uint32_t queueSize = 256;
    static constexpr uint16_t superseded = 0xffff; // a value the host has set since: not told (tellHost)
    ScreenEvent queue[queueSize] {};
    std::atomic<uint32_t> queueWrite { 0 }, queueRead { 0 };
    bool dragOpen = false;    // main thread: the XY drag's gestures are open
    bool dragDeferred = false; // main thread: a value of the open drag waited outside the queue
    bool sp16Unsaved = false; // main thread: a page edit the host's state has not been told of (mark_dirty)
};
#ifndef ECHELON_SP16
constexpr uint64_t screenRestMs = 4000;
#endif

Plugin& of (const clap_plugin* p) { return *static_cast<Plugin*> (p->plugin_data); }

TextContext contextOf (const Plugin& p)
{
    TextContext c;
    c.model = p.values[paramIndex (ParamId::model)].load (std::memory_order_relaxed);
    c.lfoSync = p.values[paramIndex (ParamId::lfoSync)].load (std::memory_order_relaxed);
    c.lfoShape = p.values[paramIndex (ParamId::lfoShape)].load (std::memory_order_relaxed);
    c.quantize = p.values[paramIndex (ParamId::quantize)].load (std::memory_order_relaxed);
    return c;
}

// A value that another's text depends on moved (any thread): the texts are read again from the main thread.
void textMoved (Plugin& p, uint32_t id)
{
    if (id != ParamId::model && id != ParamId::lfoSync && id != ParamId::lfoShape && id != ParamId::quantize)
        return;
    p.textStale.store (true, std::memory_order_release);
    if (p.host != nullptr && p.host->request_callback != nullptr)
        p.host->request_callback (p.host);
}

#ifndef ECHELON_SP16
// Asks the MPC's host for a paint (any thread); `flags` MELODEE_SCREEN_RUN when a block should run too.
void redraw (Plugin& p, uint32_t flags)
{
    if (p.hostScreen2 != nullptr)
        p.hostScreen2->redraw (p.host, flags);
    else if (p.hostScreen != nullptr)
        p.hostScreen->redraw (p.host, flags);
}
// The printed buttons the page takes now (hdslaveOS's keys()): ERASE while there is a Drone to let go or keys to clear.
void offerKeys (Plugin& p)
{
    if (p.hostScreen2 == nullptr)
        return;
    const uint32_t keys = p.screen.takesErase() ? (uint32_t) MELODEE_SCREEN_KEY_ERASE : 0u;
    if (keys != p.keysOffered)
        p.keysOffered = keys, p.hostScreen2->keys (p.host, keys);
}
#else
void redraw (Plugin&, uint32_t) {} // the SP-16 build has no MPC page to paint
#endif

// The SP-16 page is asked to draw (any thread), once until it has: the fences keep either side from missing the other.
void askRedraw16 (Plugin& p)
{
    std::atomic_thread_fence (std::memory_order_seq_cst);
    if (p.hostScreen16 != nullptr && ! p.redraw16Asked.exchange (true, std::memory_order_relaxed))
        p.hostScreen16->request_redraw (p.host);
}
void clearRedraw16 (Plugin& p)
{
    p.redraw16Asked.store (false, std::memory_order_relaxed);
    std::atomic_thread_fence (std::memory_order_seq_cst);
}

// The rows the host sets in `in`, a bit each.
__attribute__ ((noinline)) void hostRows (const clap_input_events* in, uint64_t (&rows)[2])
{
    const uint32_t count = in->size (in);
    for (uint32_t i = 0; i < count; ++i)
    {
        const auto* e = in->get (in, i);
        if (e->space_id != CLAP_CORE_EVENT_SPACE_ID || e->type != CLAP_EVENT_PARAM_VALUE)
            continue;
        const int row = paramIndex (reinterpret_cast<const clap_event_param_value*> (e)->param_id);
        if (row >= 0)
            rows[row / 64] |= 1ull << (row % 64);
    }
}

// The values the pages set, told to the host (so its copy, its automation and its knobs follow): the SP-16 page's
// queue first, in order, then the MPC page's rows. What the host refuses waits for the next call, which is asked for.
// With no queue (a flush may come without one) everything waits.
// `in`: the host's own events still to come in this call. A value it sets there is newer than one a page set before:
// the engine ends on the host's, so the page's is not told (its gesture still is). Told, the host's copy (its knob, its
// readout) stayed on the page's older value.
void tellHost (Plugin& p, const clap_output_events* out, const clap_input_events* in = nullptr)
{
    uint32_t r = p.queueRead.load (std::memory_order_relaxed);
    const uint32_t w = p.queueWrite.load (std::memory_order_acquire);
    uint64_t waiting[2] = {}, theirs[2] = {};
    for (int word = 0; word < 2; ++word) // taken before the host's are left out: a page edit from here on is the next call's
        if (p.outgoing[word].load (std::memory_order_relaxed) != 0)
            waiting[word] = p.outgoing[word].exchange (0, std::memory_order_acquire);
    if (r == w && (waiting[0] | waiting[1]) == 0)
        return;
    if (in != nullptr)
    {
        hostRows (in, theirs);
        waiting[0] &= ~theirs[0], waiting[1] &= ~theirs[1];
        for (uint32_t i = r; i != w; ++i)
        {
            auto& ev = p.queue[i % Plugin::queueSize]; // this side's until queueRead passes it
            const int row = ev.type == CLAP_EVENT_PARAM_VALUE ? paramIndex (ev.id) : -1;
            if (row >= 0 && ((theirs[row / 64] >> (row % 64)) & 1u) != 0)
                ev.type = Plugin::superseded;
        }
    }
    bool refused = out == nullptr;
    for (; r != w && ! refused; ++r)
    {
        const auto& ev = p.queue[r % Plugin::queueSize];
        bool ok = true;
        if (ev.type == CLAP_EVENT_PARAM_VALUE)
        {
            clap_event_param_value e {};
            e.header = { sizeof (e), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0 };
            e.param_id = ev.id;
            e.note_id = e.port_index = e.channel = e.key = -1;
            e.value = ev.value;
            ok = out->try_push (out, &e.header);
        }
        else if (ev.type != Plugin::superseded)
        {
            clap_event_param_gesture g {};
            g.header = { sizeof (g), 0, CLAP_CORE_EVENT_SPACE_ID, ev.type, 0 };
            g.param_id = ev.id;
            ok = out->try_push (out, &g.header);
        }
        if (! ok)
        {
            refused = true; // the rest waits, in order
            break;
        }
    }
    p.queueRead.store (r, std::memory_order_release);
    for (int word = 0; word < 2; ++word)
    {
        uint64_t rows = waiting[word];
        for (uint32_t i = 0; rows != 0 && ! refused; ++i)
        {
            const uint64_t bit = 1ull << i;
            if ((rows & bit) == 0)
                continue;
            const uint32_t index = (uint32_t) word * 64u + i;
            clap_event_param_value e {};
            e.header = { sizeof (e), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0 };
            e.param_id = paramTable[index].id;
            e.note_id = e.port_index = e.channel = e.key = -1;
            e.value = p.values[index].load (std::memory_order_relaxed);
            if (out->try_push (out, &e.header))
                rows &= ~bit;
            else
                refused = true;
        }
        if (rows != 0) // these wait
            p.outgoing[word].fetch_or (rows, std::memory_order_relaxed);
    }
    if (out == nullptr)
        return;
    if (refused && p.host != nullptr)
    {
        if (p.active && p.host->request_process != nullptr)
            p.host->request_process (p.host);
        else if (! p.active && p.hostParams != nullptr && p.hostParams->request_flush != nullptr)
            p.hostParams->request_flush (p.host);
    }
}
void markOutgoing (Plugin& p, int index) { p.outgoing[index / 64].fetch_or (1ull << (index % 64), std::memory_order_release); }

// Parameters --------------------------------------------------------------------------------------------------

uint32_t paramsCount (const clap_plugin*) { return paramCount; }

bool paramsInfo (const clap_plugin*, uint32_t index, clap_param_info* info)
{
    if (index >= paramCount)
        return false;
    const auto& p = paramTable[index];
    *info = {};
    info->id = p.id;
    info->flags = CLAP_PARAM_IS_AUTOMATABLE | (p.kind != Kind::continuous ? (uint32_t) CLAP_PARAM_IS_STEPPED : 0u)
                | (p.kind == Kind::choice ? (uint32_t) CLAP_PARAM_IS_ENUM : 0u);
    std::snprintf (info->name, sizeof (info->name), "%s", p.name);
    std::snprintf (info->module, sizeof (info->module), "%s", p.module);
    info->min_value = p.min;
    info->max_value = p.max;
    info->default_value = p.def;
    return true;
}

bool paramsValue (const clap_plugin* plugin, clap_id id, double* value)
{
    const int index = paramIndex (id);
    if (index < 0)
        return false;
    *value = of (plugin).values[index].load (std::memory_order_relaxed);
    return true;
}

bool paramsToText (const clap_plugin* plugin, clap_id id, double value, char* text, uint32_t size)
{
    const int index = paramIndex (id);
    if (index < 0 || size == 0)
        return false;
    formatParam (paramTable[index], (float) value, text, size, contextOf (of (plugin)));
    return true;
}

bool paramsFromText (const clap_plugin*, clap_id id, const char* text, double* value)
{
    const int index = paramIndex (id);
    if (index < 0)
        return false;
    float v = 0.0f;
    if (! parseParam (paramTable[index], text, v))
        return false;
    *value = v;
    return true;
}

// One event: parameter values go to the engine at once; notes play it.
void handle (Plugin& p, const clap_event_header* e)
{
    if (e->space_id != CLAP_CORE_EVENT_SPACE_ID)
        return;
    switch (e->type)
    {
        case CLAP_EVENT_PARAM_VALUE:
        {
            const auto* v = reinterpret_cast<const clap_event_param_value*> (e);
            const int index = paramIndex (v->param_id);
            if (index < 0)
                break;
            const auto& info = paramTable[index];
            const float value = clampParam (info, (float) v->value);
            const bool moved = p.applied[index] != value;
            p.values[index].store (value, std::memory_order_relaxed);
            p.applied[index] = value;
            p.engine.set (info.id, value);
            if (moved)
                textMoved (p, info.id), p.valuesMoved = true;
            break;
        }
        case CLAP_EVENT_NOTE_ON:
        {
            const auto* n = reinterpret_cast<const clap_event_note*> (e);
            if (n->port_index == 0 && n->channel >= 0 && n->channel < 16 && n->key >= 0 && n->key < 128)
                p.engine.noteOn (n->key, (float) n->velocity, n->channel, n->note_id);
            break;
        }
        case CLAP_EVENT_NOTE_OFF:
        {
            const auto* n = reinterpret_cast<const clap_event_note*> (e);
            if (n->port_index != 0 && n->port_index != -1)
                break;
            if (n->key == -1 && n->channel == -1 && n->note_id == -1)
                p.engine.releaseAllNotes();
            else
                p.engine.noteOff (n->key, n->channel, n->note_id);
            break;
        }
        case CLAP_EVENT_NOTE_CHOKE:
        {
            const auto* n = reinterpret_cast<const clap_event_note*> (e);
            if (n->port_index == 0 || n->port_index == -1)
                p.engine.choke (n->key, n->channel, n->note_id);
            break;
        }
        case CLAP_EVENT_MIDI:
        {
            // Notes, pitch bend (+-2 semitones), the mod wheel (F1, up to an octave up) and channel mode: CC 120 and
            // 123 at 0 as the host's sound-off (host-facts), 121 resets bend and wheel. No CC moves a parameter.
            const auto* m = reinterpret_cast<const clap_event_midi*> (e);
            if (m->port_index == 0)
                p.engine.midi (m->data[0], m->data[1], m->data[2]);
            break;
        }
        default: break;
    }
}

void paramsFlush (const clap_plugin* plugin, const clap_input_events* in, const clap_output_events* out)
{
    auto& p = of (plugin);
    tellHost (p, out, in);
    const uint32_t count = in != nullptr ? in->size (in) : 0;
    for (uint32_t i = 0; i < count; ++i)
    {
        const auto* e = in->get (in, i);
        if (e->space_id != CLAP_CORE_EVENT_SPACE_ID || e->type != CLAP_EVENT_PARAM_VALUE)
            continue;
        // Active, a flush comes on the audio thread in place of a process call: the engine takes it as it would there.
        if (p.active)
        {
            handle (p, e);
            continue;
        }
        // Not active, the engine is not running: the values are kept, and taken at the next block.
        const auto* v = reinterpret_cast<const clap_event_param_value*> (e);
        const int index = paramIndex (v->param_id);
        if (index >= 0)
        {
            p.values[index].store (clampParam (paramTable[index], (float) v->value), std::memory_order_relaxed);
            p.mainChanged.store (true, std::memory_order_release);
            textMoved (p, v->param_id);
        }
    }
    if (count != 0) // the pages show what came in
        redraw (p, 0), askRedraw16 (p);
    // A flush that started Echelon's own clock asks for the next block, as a process call does: a host that flushes while
    // not processing would otherwise leave it waiting.
    if (p.active && p.engine.needsProcess() && p.host != nullptr && p.host->request_process != nullptr)
        p.host->request_process (p.host);
}

const clap_plugin_params paramsExtension { paramsCount, paramsInfo, paramsValue, paramsToText, paramsFromText, paramsFlush };

// State: "ECHL", a version, the number of values, then (id, value) pairs; unknown ids are skipped, missing ones keep
// their defaults, so a state saved by another version still loads. The runtime latches (Drone, key plates) are not
// saved (the plan, D1 and D2).
constexpr char stateTag[4] = { 'E', 'C', 'H', 'L' };
constexpr uint32_t stateVersion = 1;

bool writeAll (const clap_ostream* s, const void* data, uint64_t size)
{
    const auto* at = static_cast<const uint8_t*> (data);
    while (size > 0)
    {
        const int64_t n = s->write (s, at, size);
        if (n <= 0)
            return false;
        at += n;
        size -= (uint64_t) n;
    }
    return true;
}

bool readAll (const clap_istream* s, void* data, uint64_t size)
{
    auto* at = static_cast<uint8_t*> (data);
    while (size > 0)
    {
        const int64_t n = s->read (s, at, size);
        if (n <= 0)
            return false;
        at += n;
        size -= (uint64_t) n;
    }
    return true;
}

// Test builds only (`make` with HDSLAVE_LOAD_HOOK, for tests/host.cpp): a host offering this extension is called at
// each step of a load, and runs a block there, as an audio thread may while the main thread loads. The shipped build
// has no hook.
#ifdef HDSLAVE_LOAD_HOOK
struct LoadHook { void (*point) (const clap_host* host, int step); };
#define LOAD_POINT(p, step) do { const auto* hook_ = (p).host != nullptr ? static_cast<const LoadHook*> ((p).host->get_extension ((p).host, "hdslave.test.load-point")) : nullptr; \
                                 if (hook_ != nullptr) hook_->point ((p).host, step); } while (0)
#else
#define LOAD_POINT(p, step) do {} while (0)
#endif

void queueEvent (Plugin& p, uint16_t type, uint32_t id, float value = 0.0f); // fwd: setAll closes a drag's gestures

// Every value at once, from the main thread (a state or a preset loaded).
void setAll (Plugin& p, const float* values)
{
    LOAD_POINT (p, 1);
    const uint32_t count = p.loadCount.load (std::memory_order_relaxed);
    p.loadCount.store (count + 1, std::memory_order_relaxed); // odd: being written
    std::atomic_thread_fence (std::memory_order_release);     // ... before any value is
    for (uint32_t i = 0; i < paramCount; ++i)
    {
        if (paramTable[i].id == ParamId::output)
            LOAD_POINT (p, 2); // part of them written: those before Output
        p.values[i].store (values[i], std::memory_order_relaxed);
    }
    LOAD_POINT (p, 3);
    p.loadCount.store (count + 2, std::memory_order_release); // even: whole, and settled by the block that takes it
    LOAD_POINT (p, 4);
    p.mainChanged.store (true, std::memory_order_release);
    // A load cancels what the page pressed and has not played yet, and its copy's Undo (the plan, "Navigation").
    p.presses.store (0, std::memory_order_relaxed);
    // Queued page reports are pre-load snapshots: drop them, or the next block tells the host the stale
    // values over the loaded ones (engine already holds the load). An XY gesture the host has seen still
    // gets its END (freshly queued), so no gesture is left unpaired.
    p.queueRead.store (p.queueWrite.load (std::memory_order_relaxed), std::memory_order_release);
    if (p.dragOpen)
    {
        queueEvent (p, CLAP_EVENT_PARAM_GESTURE_END, ScreenSp16::dragX);
        queueEvent (p, CLAP_EVENT_PARAM_GESTURE_END, ScreenSp16::dragY);
        p.dragOpen = p.dragDeferred = false;
    }
#ifndef ECHELON_SP16
    p.screen.loaded();
#endif
    p.screen16.loaded();
    if (! p.active) // not processing: the engine takes them now, settled; otherwise at the next block
    {
        for (uint32_t i = 0; i < paramCount; ++i)
            p.applied[i] = values[i], p.engine.set (paramTable[i].id, values[i]);
        p.engine.recalled();
        p.engine.settle();
        p.loadTaken = count + 2;
    }
    p.textStale.store (true, std::memory_order_release);
    if (p.host != nullptr && p.host->request_callback != nullptr)
        p.host->request_callback (p.host);
    redraw (p, 0);
    askRedraw16 (p);
    LOAD_POINT (p, 5);
}

bool stateSave (const clap_plugin* plugin, const clap_ostream* stream)
{
    auto& p = of (plugin);
    const uint32_t header[2] = { stateVersion, paramCount };
    if (! writeAll (stream, stateTag, 4) || ! writeAll (stream, header, sizeof (header)))
        return false;
    for (uint32_t i = 0; i < paramCount; ++i)
    {
        const struct { uint32_t id; float value; } pair { paramTable[i].id, p.values[i].load (std::memory_order_relaxed) };
        if (! writeAll (stream, &pair, sizeof (pair)))
            return false;
    }
    return true;
}

bool stateLoad (const clap_plugin* plugin, const clap_istream* stream)
{
    auto& p = of (plugin);
    char tag[4] = {};
    uint32_t header[2] = {};
    if (! readAll (stream, tag, 4) || std::memcmp (tag, stateTag, 4) != 0 || ! readAll (stream, header, sizeof (header))
        || header[0] == 0 || header[0] > stateVersion || header[1] > 4096)
        return false; // a state from a newer version is not guessed at
    float loaded[paramCount];
    for (uint32_t i = 0; i < paramCount; ++i)
        loaded[i] = paramTable[i].def;
    for (uint32_t i = 0; i < header[1]; ++i)
    {
        struct { uint32_t id; float value; } pair {};
        if (! readAll (stream, &pair, sizeof (pair)))
            return false;
        const int index = paramIndex (pair.id);
        if (index >= 0)
            loaded[index] = clampParam (paramTable[index], pair.value);
    }
    setAll (p, loaded);
    return true;
}

const clap_plugin_state stateExtension { stateSave, stateLoad };

// Presets (presets.h): inside the plug-in, listed by the preset-discovery factory below and loaded by their key.
// A preset sets every value, as a state does; then the host is told the values moved.
bool presetFromLocation (const clap_plugin* plugin, uint32_t kind, const char*, const char* key)
{
    auto& p = of (plugin);
    const Preset* preset = kind == CLAP_PRESET_DISCOVERY_LOCATION_PLUGIN ? findPreset (key) : nullptr;
    const auto* hostPresets = p.host != nullptr && p.host->get_extension != nullptr
                                  ? static_cast<const clap_host_preset_load*> (p.host->get_extension (p.host, CLAP_EXT_PRESET_LOAD))
                                  : nullptr;
    if (preset == nullptr)
    {
        if (hostPresets != nullptr && hostPresets->on_error != nullptr)
            hostPresets->on_error (p.host, kind, nullptr, key, 0, "no such preset");
        return false;
    }
    float values[paramCount];
    presetValuesOf (*preset, values);
    setAll (p, values);
    if (p.hostParams != nullptr && p.hostParams->rescan != nullptr)
        p.hostParams->rescan (p.host, CLAP_PARAM_RESCAN_VALUES);
    if (hostPresets != nullptr && hostPresets->loaded != nullptr)
        hostPresets->loaded (p.host, kind, nullptr, key);
    if (p.active && p.host != nullptr && p.host->request_process != nullptr)
        p.host->request_process (p.host);
    return true;
}

const clap_plugin_preset_load presetExtension { presetFromLocation };

// Ports: no audio in, one stereo out (the spring's taps make it stereo; Melodee plays a mono port on the left only),
// one note input.
uint32_t audioCount (const clap_plugin*, bool input) { return input ? 0 : 1; }
bool audioGet (const clap_plugin*, uint32_t index, bool input, clap_audio_port_info* info)
{
    if (input || index != 0)
        return false;
    *info = {};
    info->id = 0;
    std::snprintf (info->name, sizeof (info->name), "Out");
    info->flags = CLAP_AUDIO_PORT_IS_MAIN;
    info->channel_count = 2;
    info->port_type = CLAP_PORT_STEREO;
    info->in_place_pair = CLAP_INVALID_ID;
    return true;
}
const clap_plugin_audio_ports audioExtension { audioCount, audioGet };

uint32_t noteCount (const clap_plugin*, bool input) { return input ? 1 : 0; }
bool noteGet (const clap_plugin*, uint32_t index, bool input, clap_note_port_info* info)
{
    if (! input || index != 0)
        return false;
    *info = {};
    info->id = 0;
    info->supported_dialects = CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI;
    info->preferred_dialect = CLAP_NOTE_DIALECT_CLAP;
    std::snprintf (info->name, sizeof (info->name), "Notes");
    return true;
}
const clap_plugin_note_ports noteExtension { noteCount, noteGet };

// org.sixteen.transpose/1: the host's track transpose, kept out of the keys it sends, because in Sequence a key picks a
// step. The engine adds it to every note, key latch and step that starts from then on. Never saved.
void transposeSet (const clap_plugin* plugin, int32_t semitones)
{
    if (plugin != nullptr)
        of (plugin).engine.setTranspose ((int) semitones);
}
const sixteen_plugin_transpose_t transposeExtension { sizeof (sixteen_plugin_transpose_t), SIXTEEN_TRANSPOSE_VERSION, transposeSet };

// clap.tail: the release and the spring's decay (the plan, "Dispersive Spring Tank").
uint32_t tailGet (const clap_plugin* plugin)
{
    const auto& p = of (plugin);
    const double frames = p.engine.tailSeconds() * (double) p.engine.sampleRate();
    return (uint32_t) std::min (frames, 4.0e9);
}
const clap_plugin_tail tailExtension { tailGet };

// The plug-in -------------------------------------------------------------------------------------------------

bool pluginInit (const clap_plugin* plugin)
{
    auto& p = of (plugin);
    float start[paramCount];
    presetValuesOf (startPreset, start);
    for (uint32_t i = 0; i < paramCount; ++i)
    {
        p.values[i].store (start[i], std::memory_order_relaxed);
        p.applied[i] = start[i];
        p.engine.set (paramTable[i].id, start[i]);
    }
    p.engine.recalled();
    p.engine.settle();
    p.hostParams = static_cast<const clap_host_params*> (p.host->get_extension (p.host, CLAP_EXT_PARAMS));
#ifndef ECHELON_SP16
    p.hostScreen2 = static_cast<const melodee_screen_host_2_t*> (p.host->get_extension (p.host, MELODEE_SCREEN_CLAP_HOST_2));
    if (p.hostScreen2 != nullptr && (p.hostScreen2->redraw == nullptr || p.hostScreen2->keys == nullptr))
        p.hostScreen2 = nullptr;
    // sample.screen-host/1 is laid out as host 2 (redraw, then keys, which may be NULL: no printed buttons handed over).
    const auto* sampleHost = p.hostScreen2 == nullptr
                                 ? static_cast<const melodee_screen_host_2_t*> (p.host->get_extension (p.host, "sample.screen-host/1"))
                                 : nullptr;
    if (sampleHost != nullptr && sampleHost->redraw != nullptr && sampleHost->keys != nullptr)
        p.hostScreen2 = sampleHost;
    if (p.hostScreen2 == nullptr)
        p.hostScreen = static_cast<const melodee_screen_host_t*> (p.host->get_extension (p.host, MELODEE_SCREEN_CLAP_HOST));
    if (p.hostScreen2 == nullptr && p.hostScreen == nullptr)
        p.hostScreen = static_cast<const melodee_screen_host_t*> (p.host->get_extension (p.host, "sample.screen-host/1"));
    p.screen.eraseOffered (p.hostScreen2 != nullptr);
    padsJson();
#endif
    const auto* screen16 = static_cast<const sixteen_host_screen_t*> (p.host->get_extension (p.host, SIXTEEN_EXT_SCREEN_HOST));
    if (screen16 != nullptr && screen16->struct_size >= offsetof (sixteen_host_screen_t, request_redraw) + sizeof (screen16->request_redraw)
        && screen16->version >= SIXTEEN_SCREEN_VERSION && screen16->request_redraw != nullptr)
        p.hostScreen16 = screen16;
    p.hostRemote = static_cast<const clap_host_remote_controls*> (p.host->get_extension (p.host, CLAP_EXT_REMOTE_CONTROLS));
    if (p.hostRemote == nullptr)
        p.hostRemote = static_cast<const clap_host_remote_controls*> (p.host->get_extension (p.host, CLAP_EXT_REMOTE_CONTROLS_COMPAT));
    p.hostState = static_cast<const clap_host_state*> (p.host->get_extension (p.host, CLAP_EXT_STATE));
    return true;
}

// Keep the engine's hot lines apart from the spring and filter constants.
// Creation and destruction must request the same alignment.
#ifdef ECHELON_SP16
constexpr auto pluginAlignment = std::align_val_t (4096);
#else
constexpr auto pluginAlignment = std::align_val_t (64);
#endif

void pluginDestroy (const clap_plugin* plugin)
{
    auto* p = &of (plugin);
    p->~Plugin();
    ::operator delete (p, pluginAlignment);
}

bool pluginActivate (const clap_plugin* plugin, double rate, uint32_t, uint32_t maxFrames)
{
    auto& p = of (plugin);
    p.engine.prepare (rate, maxFrames);
    // The frame count starts again: no press of the old count plays on the new one.
    p.presses.store (0, std::memory_order_relaxed);
    p.pressFrame.store (-1, std::memory_order_relaxed);
    p.framesDone.store (0, std::memory_order_relaxed);
    p.auditionOffAt = -1;
    p.active = true;
    return true;
}

void pluginDeactivate (const clap_plugin* plugin) { of (plugin).active = false; }
bool pluginStart (const clap_plugin*) { return true; }
void pluginStop (const clap_plugin*) {}
void pluginReset (const clap_plugin* plugin) { of (plugin).engine.reset(); }

// Denormals: flush them to zero for the block (the filters, envelopes and spring decay into them), as the FPU had it
// after.
struct FlushDenormals
{
#if defined(__aarch64__)
    uint64_t saved;
    FlushDenormals() { asm volatile ("mrs %0, fpcr" : "=r"(saved)); asm volatile ("msr fpcr, %0" ::"r"(saved | (1ull << 24))); }
    ~FlushDenormals() { asm volatile ("msr fpcr, %0" ::"r"(saved)); }
#elif defined(__arm__)
    // Cortex-A9: FPSCR.FZ, the same flush-to-zero the 64-bit path asks of FPCR.
    uint32_t saved;
    FlushDenormals() { asm volatile ("vmrs %0, fpscr" : "=r"(saved)); asm volatile ("vmsr fpscr, %0" ::"r"(saved | (1u << 24))); }
    ~FlushDenormals() { asm volatile ("vmsr fpscr, %0" ::"r"(saved)); }
#elif defined(__SSE__)
    unsigned saved;
    FlushDenormals() { saved = __builtin_ia32_stmxcsr(); __builtin_ia32_ldmxcsr (saved | 0x8040); }
    ~FlushDenormals() { __builtin_ia32_ldmxcsr (saved); }
#endif
};

// The page's presses, at the block's first frame. Their age counts frames rendered since the page pressed (half a second
// at most); a host asleep in between rendered none, so a press made while it slept still plays at its next block.
void playPresses (Plugin& p, int64_t blockStart, uint32_t bits, int64_t pressed, const clap_output_events* out)
{
    if (p.auditionOffAt >= 0 && blockStart >= p.auditionOffAt) // PLAY's C4 lets go
        p.engine.noteOff (initRootNote, 15, -2), p.auditionOffAt = -1;
    // A frame of -1 with bits: the previous block took the frame between its store and the bit's (a new press).
    if (bits == 0 || (pressed >= 0 && blockStart - pressed > (int64_t) (p.engine.sampleRate() * 0.5f)))
        return;
    auto has = [bits] (uint32_t press) { return (bits >> press) & 1u; };
    if (has (Press::droneRelease))
        p.engine.droneRelease();
    if (has (Press::clearKeys))
        p.engine.clearKeys();
    for (int k = 0; k < 8; ++k)
        if (has (Press::plate + (uint32_t) k))
            p.engine.keyPress (k);
    if (has (Press::previewStop))
        p.engine.previewStop();
    if (has (Press::previewPlay))
        p.engine.previewPlay();
    if (has (Press::reset))
        p.engine.sequenceReset();
    if (has (Press::ping))
        p.engine.springPing();
    if (has (Press::droneLatch))
        p.engine.droneLatch();
    for (int s = 0; s < 8; ++s)
        if (has (Press::audition + (uint32_t) s)) // the step as the sequencer plays it; a Rest previews its voice
        {
            const int gate = (int) p.applied[paramIndex (ParamId::stepGate (s))];
            const float pitch = quantizedSemitones (p.applied[paramIndex (ParamId::stepPitch (s))], (int) p.applied[paramIndex (ParamId::quantize)]);
            p.engine.trigger (gate == 0 ? Gate::voice : (Gate) gate, p.applied[paramIndex (ParamId::stepVelocity (s))], (float) initRootNote + pitch);
        }
    if (has (Press::playNote))
    {
        if (p.auditionOffAt >= 0)
            p.engine.noteOff (initRootNote, 15, -2);
        p.engine.noteOn (initRootNote, 100.0f / 127.0f, 15, -2);
        p.auditionOffAt = blockStart + (int64_t) (p.engine.sampleRate() * 0.25f);
    }
    // A key latched from Mono or Sequence switched Play Mode to Chord (D2): the host hears it as the page's edit.
    if (p.engine.takePlayModeReport())
    {
        const int index = paramIndex (ParamId::playMode);
        const float chord = (float) PlayMode::chord;
        p.values[index].store (chord, std::memory_order_relaxed);
        p.applied[index] = chord;
        markOutgoing (p, index);
        tellHost (p, out);
        p.valuesStale.store (true, std::memory_order_release);
        if (p.host != nullptr && p.host->request_callback != nullptr)
            p.host->request_callback (p.host);
    }
}

// What the page shows from the audio side, published when it changed (the output's activity in eighths); then the page
// is asked to draw.
void publish (Plugin& p, const float* left, const float* right, uint32_t frames, bool hostPlaying, double bpm)
{
    float peak = 0.0f;
    uint32_t start = 0;
#if ECHELON_NEON32
    if (frames >= 4 && dsp::neon::roundsAsScalar())
    {
        // IEEE magnitudes compare as unsigned integers. A NaN sorts above
        // infinity, so only a block containing one needs the scalar rescan.
        uint32x4_t lanes = vdupq_n_u32 (0);
        const uint32_t end = frames & ~3u;
        for (uint32_t i = 0; i < end; i += 4)
        {
            lanes = vmaxq_u32 (lanes, vreinterpretq_u32_f32 (vabsq_f32 (vld1q_f32 (left + i))));
            if (right != nullptr)
                lanes = vmaxq_u32 (lanes, vreinterpretq_u32_f32 (vabsq_f32 (vld1q_f32 (right + i))));
        }
        const uint32x2_t pair = vmax_u32 (vget_low_u32 (lanes), vget_high_u32 (lanes));
        const uint32x2_t high = vpmax_u32 (pair, pair);
        if (vget_lane_u32 (high, 0) <= 0x7f800000u)
            peak = vget_lane_f32 (vreinterpret_f32_u32 (high), 0), start = end;
    }
#endif
    for (uint32_t i = start; i < frames; ++i)
        peak = std::max (peak, std::fabs (left[i]));
    if (right != nullptr)
        for (uint32_t i = start; i < frames; ++i)
            peak = std::max (peak, std::fabs (right[i]));
    const float fall = std::max (0.0f, 1.0f - (float) frames / (0.25f * p.engine.sampleRate()));
    p.level = std::max (std::min (peak, 1.0f), p.level * fall);
    const Engine& e = p.engine;
    ClockShown clock = ClockShown::none;
    if (e.sequenceMode())
    {
        const bool free = e.knobValue (ParamId::seqSync) >= 0.5f, run = e.knobValue (ParamId::seqRun) >= 0.5f;
        if (e.previewPlaying())
            clock = ClockShown::preview;
        else if (! run)
            clock = ClockShown::runOff;
        else if (free)
            clock = e.sequencePlaying() ? ClockShown::free : ClockShown::stopped;
        else
            clock = hostPlaying && e.sequencePlaying() ? ClockShown::hostSync : ClockShown::stopped;
    }
    Plugin::Published now;
    now.step = e.currentStep(), now.clock = (int) clock, now.meter = (int) (p.level * 8.0f + 0.5f);
    now.plates = e.latchedPlates(), now.slots = e.slotsHeld(), now.triggers = e.triggers();
    now.drone = e.droneLatched(), now.sounding = e.voiceSounding(), now.sequencing = e.sequencePlaying();
    now.bpm = (float) bpm, now.playing = hostPlaying;
    auto& was = p.published;
    const bool changed = now.step != was.step || now.clock != was.clock || now.meter != was.meter || now.plates != was.plates
                         || now.slots != was.slots || now.triggers != was.triggers || now.drone != was.drone
                         || now.sounding != was.sounding || now.sequencing != was.sequencing || now.bpm != was.bpm
                         || now.playing != was.playing;
    auto& st = p.pageState;
    st.level.store (p.level, std::memory_order_relaxed);
    st.character.store (e.characterShown(), std::memory_order_relaxed);
    st.f1.store (e.f1OctavesShown(), std::memory_order_relaxed);
    st.lfo.store (e.lfoValue(), std::memory_order_relaxed);
    if (changed)
    {
        was = now;
        st.step.store (now.step, std::memory_order_relaxed);
        st.clock.store (now.clock, std::memory_order_relaxed);
        st.plates.store (now.plates, std::memory_order_relaxed);
        st.slots.store (now.slots, std::memory_order_relaxed);
        st.drone.store (now.drone, std::memory_order_relaxed);
        st.sounding.store (now.sounding, std::memory_order_relaxed);
        st.sequencing.store (now.sequencing, std::memory_order_relaxed);
        st.bpm.store (now.bpm, std::memory_order_relaxed);
        st.playing.store (now.playing, std::memory_order_relaxed);
        st.triggers.store (now.triggers, std::memory_order_release);
    }
    if (changed || p.valuesMoved)
        redraw (p, 0), askRedraw16 (p);
    p.valuesMoved = false;
}

clap_process_status pluginProcess (const clap_plugin* plugin, const clap_process* process)
{
    auto& p = of (plugin);
    FlushDenormals flush;
    const uint32_t frames = process->frames_count;
    if (process->audio_outputs_count < 1 || process->audio_outputs == nullptr
        || process->audio_outputs[0].channel_count < 1 || process->audio_outputs[0].data32 == nullptr
        || process->audio_outputs[0].data32[0] == nullptr
        || (process->audio_outputs[0].channel_count > 1 && process->audio_outputs[0].data32[1] == nullptr))
        return CLAP_PROCESS_ERROR;
    float* left = process->audio_outputs[0].data32[0];
    float* right = process->audio_outputs[0].channel_count > 1 ? process->audio_outputs[0].data32[1] : nullptr;

    // The page's presses are taken first: the main thread writes a press after the values that go with it, so the values
    // look below sees those values too (a Push that sets Env Mode to Drone and latches finds Drone set).
    uint32_t pressBits = 0;
    int64_t pressedAt = -1;
    if (p.presses.load (std::memory_order_relaxed) != 0)
    {
        pressBits = p.presses.exchange (0, std::memory_order_acquire);
        pressedAt = p.pressFrame.exchange (-1, std::memory_order_acquire);
    }

    // Values the main thread changed (a state loaded while playing): looked through only when it wrote some. They are
    // taken only if no load was writing while this block read them; otherwise none are, and a later block takes them
    // all. A state or preset loaded over whatever sounds settles them and lets go of the latches.
    if (p.mainChanged.exchange (false, std::memory_order_acquire))
    {
        const uint32_t count = p.loadCount.load (std::memory_order_acquire);
        float now[paramCount];
        for (uint32_t i = 0; i < paramCount; ++i)
            now[i] = p.values[i].load (std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_acquire);
        if ((count & 1u) != 0 || p.loadCount.load (std::memory_order_relaxed) != count)
            p.mainChanged.store (true, std::memory_order_relaxed); // a load is being written: none of it yet
        else
        {
            for (uint32_t i = 0; i < paramCount; ++i)
                if (now[i] != p.applied[i])
                    p.applied[i] = now[i], p.engine.set (paramTable[i].id, now[i]);
            if (count != p.loadTaken)
                p.loadTaken = count, p.engine.recalled(), p.engine.settle();
        }
    }

    // The values the page set go to the host first, at the frame the engine takes them.
    tellHost (p, process->out_events, process->in_events);

    // Events at the block's first frame come first, the page's presses after them (as a note on that frame would be),
    // the transport after both.
    const auto* in = process->in_events;
    const uint32_t count = in != nullptr ? in->size (in) : 0;
    uint32_t next = 0;
    for (; next < count && in->get (in, next)->time == 0; ++next)
        handle (p, in->get (in, next));
    const int64_t blockStart = p.framesDone.load (std::memory_order_relaxed);
    playPresses (p, blockStart, pressBits, pressedAt, process->out_events);
    bool hostPlaying = false;
    double bpm = 120.0;
    if (const auto* t = process->transport)
    {
        const bool playing = (t->flags & CLAP_TRANSPORT_IS_PLAYING) != 0;
        const bool placed = (t->flags & CLAP_TRANSPORT_HAS_BEATS_TIMELINE) != 0;
        if ((t->flags & CLAP_TRANSPORT_HAS_TEMPO) && std::isfinite (t->tempo) && t->tempo > 0.0)
            bpm = std::min (std::max (t->tempo, 1.0), 1000.0);
        hostPlaying = playing && placed;
        p.engine.transport (hostPlaying, placed ? (double) t->song_pos_beats / (double) CLAP_BEATTIME_FACTOR : 0.0, bpm, frames);
    }
    else
        p.engine.transport (false, 0.0, 120.0, frames);

    uint32_t done = 0;
    while (done < frames)
    {
        // Every event due by now, then sound up to the next one.
        while (next < count)
        {
            const auto* e = in->get (in, next);
            if (e->time > done)
                break;
            handle (p, e);
            ++next;
        }
        uint32_t until = frames;
        if (next < count)
            until = std::min<uint32_t> (frames, std::max<uint32_t> (in->get (in, next)->time, done + 1));
        p.engine.render (left + done, right ? right + done : nullptr, until - done);
        done = until;
    }
    for (; next < count; ++next) // events stamped past the block (a host's mistake): applied at its end
        handle (p, in->get (in, next));
    p.framesDone.store (blockStart + (int64_t) frames, std::memory_order_release);
    publish (p, left, right, frames, hostPlaying, bpm);
    // The sequence on its own clock with the host standing still: the host's idle gate would let the plug-in sleep
    // between hits (host-facts, "Sleep"), so it asks for the next block.
    if (p.engine.needsProcess() && p.host != nullptr && p.host->request_process != nullptr)
        p.host->request_process (p.host);
    return CLAP_PROCESS_CONTINUE;
}

#ifndef ECHELON_SP16
// The MPC's page (melodee.screen/1) ---------------------------------------------------------------------------

bool screenDraw (const void* plugin, const melodee_screen_frame_t* f)
{
    if (plugin == nullptr || f == nullptr || f->pixels == nullptr || f->area != MELODEE_SCREEN_PAGE || f->width != (uint32_t) hdui::width
        || f->height != (uint32_t) hdui::height || f->stride < f->width)
        return false;
    auto& p = of (static_cast<const clap_plugin*> (plugin));
    hdui::Host h;
    h.nowMs = f->time_ms;
    h.accent = 0xff000000u | (f->colour & 0x00ffffffu);
    h.shift = f->shift != 0;
    h.playing = f->playing != 0;
    for (int k = 0; k < 3; ++k)
        h.pot[k] = f->pots[k], h.engaged[k] = f->pots_live[k] != 0;
    // Busy (D5): the song playing, a sequence previewing or on its own clock, an input, a pot move or a note (any
    // trigger the audio side counted); then for screenRestMs more.
    const int clock = p.pageState.clock.load (std::memory_order_relaxed);
    const uint32_t triggers = p.pageState.triggers.load (std::memory_order_acquire);
    bool busy = p.screenTouched || f->redraw_all != 0 || f->playing != 0 || clock == (int) ClockShown::preview
                || clock == (int) ClockShown::free || triggers != p.seenTriggers;
    p.seenTriggers = triggers;
    for (int k = 0; k < 3; ++k)
        if (f->pots[k] != p.shownPots[k])
            p.shownPots[k] = f->pots[k], busy = true;
    p.screenTouched = false;
    if (busy)
        p.screenBusyMs = h.nowMs;
    const bool animating = h.nowMs >= p.screenBusyMs && h.nowMs - p.screenBusyMs < screenRestMs;
    const bool drew = p.screen.paint (h, animating, f->pixels, (int) f->stride, f->redraw_all != 0);
    // The next pose while it moves (hdslaveOS keeps painting while the idle instrument sleeps); at rest, none.
    if (animating)
        redraw (p, 0);
    offerKeys (p);
    return drew;
}

// Values and presses from the page. The host is told now, on this main-thread call, because it may not run the
// plug-in soon enough to hear them from process() (hdslaveOS does not run a sleeping instrument).
void publishEdits (Plugin& p, const hdui::Edits& edits)
{
    bool changed = false, pressed = false;
    for (int i = 0; i < edits.count; ++i)
    {
        const auto& edit = edits.list[i];
        if (edit.press)
        {
            if (edit.id < pressBase || edit.id >= pressBase + Press::count)
                continue;
            if (edit.id == pressBase + Press::ping)
                p.screen.pinged();
            p.pressFrame.store (p.framesDone.load (std::memory_order_relaxed), std::memory_order_relaxed);
            p.presses.fetch_or (1u << (edit.id - pressBase), std::memory_order_release);
            pressed = true;
            continue;
        }
        const int index = paramIndex (edit.id);
        if (index < 0)
            continue;
        p.values[index].store (clampParam (paramTable[index], edit.value), std::memory_order_relaxed);
        markOutgoing (p, index);
        p.mainChanged.store (true, std::memory_order_release);
        textMoved (p, edit.id);
        changed = true;
    }
    if (changed && p.hostParams != nullptr)
    {
        if (p.hostParams->rescan != nullptr)
            p.hostParams->rescan (p.host, CLAP_PARAM_RESCAN_VALUES);
        if (p.hostParams->request_flush != nullptr)
            p.hostParams->request_flush (p.host);
    }
    if ((changed || pressed) && p.host != nullptr && p.host->request_process != nullptr)
        p.host->request_process (p.host);
}

bool screenInput (const void* plugin, const melodee_screen_input_t* e)
{
    if (plugin == nullptr || e == nullptr || e->kind > MELODEE_SCREEN_ERASE)
        return false;
    auto& p = of (static_cast<const clap_plugin*> (plugin));
    p.screenTouched = true; // the page animates again from its next paint
    hdui::Edits edits;
    const bool used = p.screen.input ((hdui::Key) e->kind, e->value, e->shift != 0, edits);
    publishEdits (p, edits);
    if (used)
        redraw (p, edits.count != 0 ? MELODEE_SCREEN_RUN : 0);
    offerKeys (p);
    return used;
}

void screenControls (const void* plugin, uint32_t ids[3])
{
    if (plugin == nullptr || ids == nullptr)
        return;
    uint32_t chosen[3];
    of (static_cast<const clap_plugin*> (plugin)).screen.knobs (chosen);
    for (int k = 0; k < 3; ++k)
        ids[k] = chosen[k] == hdui::noParam ? MELODEE_SCREEN_NO_CONTROL : chosen[k];
}

const melodee_screen_t screenExtension { screenDraw, screenInput, screenControls };
#endif

// The SP-16's page (org.sixteen.screen/2 and /1), its encoders' pages (clap.remote-controls) ----------------------

// Room left in the queue (main thread).
uint32_t queueRoom (const Plugin& p)
{
    return Plugin::queueSize - (p.queueWrite.load (std::memory_order_relaxed) - p.queueRead.load (std::memory_order_acquire));
}
void queueEvent (Plugin& p, uint16_t type, uint32_t id, float value)
{
    const uint32_t w = p.queueWrite.load (std::memory_order_relaxed);
    p.queue[w % Plugin::queueSize] = { type, id, value };
    p.queueWrite.store (w + 1, std::memory_order_release);
}

// The host's state is told of a page edit once no drag is open: a drag at its end, any other edit at once. (A host may
// save only a state marked dirty, and need not count a plug-in's own value reports as a change.)
void markSp16 (Plugin& p)
{
    if (! p.sp16Unsaved || p.dragOpen)
        return;
    p.sp16Unsaved = false;
    if (p.hostState != nullptr && p.hostState->mark_dirty != nullptr)
        p.hostState->mark_dirty (p.host);
}

// The SP-16 page's values and presses. A value goes inside its own gesture, Spread and Character inside the XY drag's
// (opened when it starts, closed after its last value); four places are always kept for the drag's end: its last two
// values, if the queue had no room for them, and its two ends. With the queue full, a value goes as the MPC page's do
// (no gesture) and a drag opens no gestures. Active, the host hears the values from the events alone: a rescan would
// have it read back values its own queued edits have not yet reached (DriftOS's encoders would lose steps). Inactive,
// it may run no process or flush to hear them, so it is asked to rescan.
void publishSp16 (Plugin& p, const hdui::Edits& edits, bool dragging)
{
    bool changed = false, pressed = false, gestures = false;
    if (dragging && ! p.dragOpen && queueRoom (p) >= 8)
    {
        queueEvent (p, CLAP_EVENT_PARAM_GESTURE_BEGIN, ScreenSp16::dragX);
        queueEvent (p, CLAP_EVENT_PARAM_GESTURE_BEGIN, ScreenSp16::dragY);
        p.dragOpen = gestures = true;
    }
    for (int i = 0; i < edits.count; ++i)
    {
        const auto& edit = edits.list[i];
        if (edit.press)
        {
            if (edit.id < pressBase || edit.id >= pressBase + Press::count)
                continue;
            p.pressFrame.store (p.framesDone.load (std::memory_order_relaxed), std::memory_order_relaxed);
            p.presses.fetch_or (1u << (edit.id - pressBase), std::memory_order_release);
            pressed = true;
            continue;
        }
        const int index = paramIndex (edit.id);
        if (index < 0)
            continue;
        const float value = clampParam (paramTable[index], edit.value);
        p.values[index].store (value, std::memory_order_relaxed);
        p.mainChanged.store (true, std::memory_order_release);
        textMoved (p, edit.id);
        const bool inDrag = p.dragOpen && (edit.id == ScreenSp16::dragX || edit.id == ScreenSp16::dragY);
        const uint32_t kept = p.dragOpen ? 4u : 0u;
        if (queueRoom (p) >= (inDrag ? 1u : 3u) + kept)
        {
            if (! inDrag)
                queueEvent (p, CLAP_EVENT_PARAM_GESTURE_BEGIN, edit.id);
            queueEvent (p, CLAP_EVENT_PARAM_VALUE, edit.id, value);
            if (! inDrag)
                queueEvent (p, CLAP_EVENT_PARAM_GESTURE_END, edit.id);
        }
        else
        {
            markOutgoing (p, index);
            p.dragDeferred |= inDrag;
        }
        changed = true;
    }
    if (! dragging && p.dragOpen)
    {
        // A drag value that waited outside the queue goes inside the gestures, before their ends, not after them.
        if (p.dragDeferred)
            for (uint32_t id : { ScreenSp16::dragX, ScreenSp16::dragY })
            {
                const int index = paramIndex (id);
                p.outgoing[index / 64].fetch_and (~(1ull << (index % 64)), std::memory_order_relaxed);
                queueEvent (p, CLAP_EVENT_PARAM_VALUE, id, p.values[index].load (std::memory_order_relaxed));
            }
        queueEvent (p, CLAP_EVENT_PARAM_GESTURE_END, ScreenSp16::dragX);
        queueEvent (p, CLAP_EVENT_PARAM_GESTURE_END, ScreenSp16::dragY);
        p.dragOpen = p.dragDeferred = false, gestures = true;
    }
    if ((changed || gestures) && p.hostParams != nullptr)
    {
        if (changed && ! p.active && p.hostParams->rescan != nullptr)
            p.hostParams->rescan (p.host, CLAP_PARAM_RESCAN_VALUES);
        if (p.hostParams->request_flush != nullptr)
            p.hostParams->request_flush (p.host);
    }
    if ((changed || pressed || gestures) && p.host != nullptr && p.host->request_process != nullptr)
        p.host->request_process (p.host);
    p.sp16Unsaved |= changed;
    markSp16 (p);
}

// After an input: the encoders' pages follow the step and the key picked (changed()), and the host is shown the page
// the tab is on (suggest_page; version 2 only, version 1 reads knobs()) when it moved, and at every tap on a tab or a
// bank, the one in view included: the host's page may have moved since.
struct Sp16Before
{
    uint32_t page;
    int step, key;
};
Sp16Before beforeSp16 (const Plugin& p) { return { p.screen16.pageId(), p.screen16.editStep(), p.screen16.tunedKey() }; }
void followSp16 (Plugin& p, const Sp16Before& was, bool suggest)
{
    const bool asked = p.screen16.takePageAsked();
    if (p.hostScreen16 == nullptr || p.hostRemote == nullptr)
        return;
    if ((was.step != p.screen16.editStep() || was.key != p.screen16.tunedKey()) && p.hostRemote->changed != nullptr)
        p.hostRemote->changed (p.host);
    if (suggest && (asked || was.page != p.screen16.pageId()) && p.hostRemote->suggest_page != nullptr)
        p.hostRemote->suggest_page (p.host, p.screen16.pageId());
}

bool sp16Touch (const void* plugin, int32_t phase, int32_t x, int32_t y, bool suggest)
{
    if (plugin == nullptr)
        return false;
    auto& p = of (static_cast<const clap_plugin*> (plugin));
    const Sp16Before was = beforeSp16 (p);
    hdui::Edits edits;
    const bool used = p.screen16.touch ((int) phase, (int) x, (int) y, edits);
    if (edits.count != 0 || p.screen16.draggingXY() != p.dragOpen)
        publishSp16 (p, edits, p.screen16.draggingXY());
    followSp16 (p, was, suggest);
    if (used)
        askRedraw16 (p);
    return used;
}
bool sp16Turn (const void* plugin, int32_t delta, bool suggest)
{
    if (plugin == nullptr)
        return false;
    auto& p = of (static_cast<const clap_plugin*> (plugin));
    const Sp16Before was = beforeSp16 (p);
    hdui::Edits edits;
    const bool used = p.screen16.turn ((int) delta, edits);
    if (edits.count != 0)
        publishSp16 (p, edits, p.screen16.draggingXY());
    followSp16 (p, was, suggest);
    if (used)
        askRedraw16 (p);
    return used;
}
bool sp16Push (const void* plugin, bool suggest)
{
    if (plugin == nullptr)
        return false;
    auto& p = of (static_cast<const clap_plugin*> (plugin));
    const Sp16Before was = beforeSp16 (p);
    hdui::Edits edits;
    const bool used = p.screen16.push (edits);
    if (edits.count != 0)
        publishSp16 (p, edits, p.screen16.draggingXY());
    followSp16 (p, was, suggest);
    if (used)
        askRedraw16 (p);
    return used;
}
// The page closes (no TOUCH_UP follows): a drag still open is ended.
void sp16Close (Plugin& p)
{
    p.screen16.close();
    if (p.dragOpen)
        publishSp16 (p, hdui::Edits {}, false);
}

bool sp16PreferredSize (const void*, uint16_t* w, uint16_t* h)
{
    if (w == nullptr || h == nullptr)
        return false;
    *w = SIXTEEN_SCREEN_DEFAULT_WIDTH, *h = SIXTEEN_SCREEN_DEFAULT_HEIGHT;
    return true;
}
void sp16Open (const void* plugin, uint16_t, uint16_t)
{
    if (plugin == nullptr)
        return;
    auto& p = of (static_cast<const clap_plugin*> (plugin));
    p.screen16.open();
    clearRedraw16 (p);
    if (p.hostScreen16 != nullptr && p.hostRemote != nullptr && p.hostRemote->suggest_page != nullptr)
        p.hostRemote->suggest_page (p.host, p.screen16.pageId());
    askRedraw16 (p);
}
void sp16CloseV2 (const void* plugin)
{
    if (plugin != nullptr)
        sp16Close (of (static_cast<const clap_plugin*> (plugin)));
}
uint32_t sp16Render (const void* plugin, const sixteen_screen_surface_t* surface, bool force, sixteen_screen_rect_t* dirty, uint32_t maxDirty)
{
    if (plugin == nullptr)
        return 0;
    auto& p = of (static_cast<const clap_plugin*> (plugin));
    clearRedraw16 (p); // first: a frame refused below must not leave the request standing, or none is asked again
    if (surface == nullptr || surface->pixels == nullptr
        || surface->struct_size < offsetof (sixteen_screen_surface_t, now_ms) + sizeof (surface->now_ms)
        || surface->version < SIXTEEN_SCREEN_VERSION || surface->stride < surface->width)
        return 0;
    const uint32_t n = p.screen16.render (surface->pixels, (int) surface->width, (int) surface->height, (int) surface->stride,
                                          surface->now_ms, force, dirty, maxDirty);
    if (p.screen16.animating()) // the next pose while it moves; at rest, none
        askRedraw16 (p);
    return n;
}
bool sp16TouchV2 (const void* plugin, int32_t phase, int32_t x, int32_t y) { return sp16Touch (plugin, phase, x, y, true); }
bool sp16TurnV2 (const void* plugin, int32_t delta) { return sp16Turn (plugin, delta, true); }
bool sp16PushV2 (const void* plugin) { return sp16Push (plugin, true); }

const sixteen_plugin_screen_t sixteenExtension { sizeof (sixteen_plugin_screen_t), SIXTEEN_SCREEN_VERSION, sp16PreferredSize,
                                                 sp16Open, sp16CloseV2, sp16Render, sp16TouchV2, sp16TurnV2, sp16PushV2 };

// org.sixteen.screen/1, for a host that hosts no version 2: the fixed 780 x 285, rendered every frame it allows.
void sp16OpenV1 (const void* plugin)
{
    if (plugin != nullptr)
        of (static_cast<const clap_plugin*> (plugin)).screen16.open();
}
bool sp16RenderV1 (const void* plugin, const sixteen_screen_surface_v1_t* surface, bool force)
{
    if (plugin == nullptr || surface == nullptr || surface->pixels == nullptr || surface->width != SIXTEEN_SCREEN_V1_WIDTH
        || surface->height != SIXTEEN_SCREEN_V1_HEIGHT || surface->stride < surface->width)
        return false;
    return of (static_cast<const clap_plugin*> (plugin)).screen16.renderV1 (surface->pixels, (int) surface->stride, surface->now_ms, force);
}
bool sp16TouchV1 (const void* plugin, int32_t phase, int32_t x, int32_t y) { return sp16Touch (plugin, phase, x, y, false); }
bool sp16TurnV1 (const void* plugin, int32_t delta) { return sp16Turn (plugin, delta, false); }
bool sp16PushV1 (const void* plugin) { return sp16Push (plugin, false); }
bool sp16Knobs (const void* plugin, uint32_t ids[SIXTEEN_SCREEN_V1_KNOB_COUNT], char tab[SIXTEEN_SCREEN_V1_TAB_NAME_SIZE])
{
    if (plugin == nullptr || ids == nullptr || tab == nullptr)
        return false;
    return of (static_cast<const clap_plugin*> (plugin)).screen16.knobs (ids, tab);
}

const sixteen_plugin_screen_v1_t sixteenV1Extension { sp16OpenV1, sp16CloseV2, sp16RenderV1, sp16TouchV1, sp16TurnV1, sp16PushV1, sp16Knobs };

uint32_t remoteCount (const clap_plugin*) { return ScreenSp16::remotePageCount; }
bool remoteGet (const clap_plugin* plugin, uint32_t index, clap_remote_controls_page_t* page)
{
    return of (plugin).screen16.remotePage (index, page);
}
const clap_plugin_remote_controls remoteExtension { remoteCount, remoteGet };

const void* pluginExtension (const clap_plugin* plugin, const char* id)
{
#ifndef ECHELON_SP16
    if (std::strcmp (id, MELODEE_SCREEN_CLAP) == 0 || std::strcmp (id, "sample.screen/1") == 0) return &screenExtension;
#endif
    if (std::strcmp (id, SIXTEEN_EXT_SCREEN) == 0) return &sixteenExtension;
    if (std::strcmp (id, SIXTEEN_EXT_SCREEN_V1) == 0) return &sixteenV1Extension;
    if (std::strcmp (id, CLAP_EXT_REMOTE_CONTROLS) == 0 || std::strcmp (id, CLAP_EXT_REMOTE_CONTROLS_COMPAT) == 0)
        return of (plugin).hostScreen16 != nullptr ? &remoteExtension : nullptr;
    if (std::strcmp (id, CLAP_EXT_PARAMS) == 0) return &paramsExtension;
    if (std::strcmp (id, CLAP_EXT_STATE) == 0) return &stateExtension;
    if (std::strcmp (id, CLAP_EXT_AUDIO_PORTS) == 0) return &audioExtension;
    if (std::strcmp (id, CLAP_EXT_NOTE_PORTS) == 0) return &noteExtension;
    if (std::strcmp (id, CLAP_EXT_TAIL) == 0) return &tailExtension;
    if (std::strcmp (id, SIXTEEN_EXT_TRANSPOSE) == 0) return &transposeExtension;
    if (std::strcmp (id, CLAP_EXT_PRESET_LOAD) == 0 || std::strcmp (id, CLAP_EXT_PRESET_LOAD_COMPAT) == 0) return &presetExtension;
    return nullptr;
}

// The host's call back to the main thread (asked for by textMoved and setAll): texts that follow another value.
void pluginMainThread (const clap_plugin* plugin)
{
    auto& p = of (plugin);
    if (p.textStale.exchange (false, std::memory_order_acquire) && p.hostParams != nullptr && p.hostParams->rescan != nullptr)
        p.hostParams->rescan (p.host, CLAP_PARAM_RESCAN_TEXT);
    if (p.valuesStale.exchange (false, std::memory_order_acquire))
    {
        // The audio side moved a value (a key plate put Play Mode on Chord): the host shows it, and saves it.
        if (p.hostParams != nullptr && p.hostParams->rescan != nullptr)
            p.hostParams->rescan (p.host, CLAP_PARAM_RESCAN_VALUES);
        if (p.hostState != nullptr && p.hostState->mark_dirty != nullptr)
            p.hostState->mark_dirty (p.host);
    }
}

// Factory -----------------------------------------------------------------------------------------------------

uint32_t factoryCount (const clap_plugin_factory*) { return 1; }
const clap_plugin_descriptor* factoryDescriptor (const clap_plugin_factory*, uint32_t index) { return index == 0 ? &descriptor : nullptr; }

const clap_plugin* factoryCreate (const clap_plugin_factory*, const clap_host* host, const char* id)
{
    if (host == nullptr || id == nullptr || ! clap_version_is_compatible (host->clap_version) || std::strcmp (id, descriptor.id) != 0)
        return nullptr;
    void* memory = ::operator new (sizeof (Plugin), pluginAlignment, std::nothrow);
    if (memory == nullptr)
        return nullptr;
    auto* p = new (memory) Plugin();
    p->host = host;
    p->clap = { &descriptor, p, pluginInit, pluginDestroy, pluginActivate, pluginDeactivate, pluginStart, pluginStop,
                pluginReset, pluginProcess, pluginExtension, pluginMainThread };
    return &p->clap;
}

const clap_plugin_factory factory { factoryCount, factoryDescriptor, factoryCreate };

// Preset discovery: one provider, one location inside the plug-in, the presets of presets.h. Nothing to allocate:
// the provider is a constant.
const clap_preset_discovery_provider_descriptor presetProviderDescriptor { CLAP_VERSION, "com.hdslave.echelon.presets",
                                                                           "hdslave Echelon presets", "hdslave" };

bool providerInit (const clap_preset_discovery_provider* provider)
{
    const auto* indexer = static_cast<const clap_preset_discovery_indexer*> (provider->provider_data);
    const clap_preset_discovery_location location { CLAP_PRESET_DISCOVERY_IS_FACTORY_CONTENT, "Factory",
                                                    CLAP_PRESET_DISCOVERY_LOCATION_PLUGIN, nullptr };
    return indexer->declare_location (indexer, &location);
}

void providerDestroy (const clap_preset_discovery_provider* provider) { delete provider; }

bool providerMetadata (const clap_preset_discovery_provider*, uint32_t kind, const char*, const clap_preset_discovery_metadata_receiver* r)
{
    if (kind != CLAP_PRESET_DISCOVERY_LOCATION_PLUGIN)
        return false;
    const clap_universal_plugin_id plugin { "clap", descriptor.id };
    for (const auto& preset : presetTable)
    {
        if (! r->begin_preset (r, preset.name, preset.key))
            break;
        r->add_plugin_id (r, &plugin);
        r->set_flags (r, CLAP_PRESET_DISCOVERY_IS_FACTORY_CONTENT);
        r->add_creator (r, "hdslave");
    }
    return true;
}

const void* providerExtension (const clap_preset_discovery_provider*, const char*) { return nullptr; }

uint32_t presetFactoryCount (const clap_preset_discovery_factory*) { return 1; }
const clap_preset_discovery_provider_descriptor* presetFactoryDescriptor (const clap_preset_discovery_factory*, uint32_t index)
{
    return index == 0 ? &presetProviderDescriptor : nullptr;
}
const clap_preset_discovery_provider* presetFactoryCreate (const clap_preset_discovery_factory*, const clap_preset_discovery_indexer* indexer,
                                                           const char* id)
{
    if (indexer == nullptr || id == nullptr || std::strcmp (id, presetProviderDescriptor.id) != 0)
        return nullptr;
    // provider_data holds the indexer, which init() declares the location to.
    return new (std::nothrow) clap_preset_discovery_provider { &presetProviderDescriptor, const_cast<clap_preset_discovery_indexer*> (indexer),
                                                               providerInit, providerDestroy, providerMetadata, providerExtension };
}

const clap_preset_discovery_factory presetFactory { presetFactoryCount, presetFactoryDescriptor, presetFactoryCreate };

bool entryInit (const char*) { return true; }
void entryDeinit() {}
const void* entryFactory (const char* id)
{
    if (std::strcmp (id, CLAP_PLUGIN_FACTORY_ID) == 0) return &factory;
    if (std::strcmp (id, CLAP_PRESET_DISCOVERY_FACTORY_ID) == 0 || std::strcmp (id, CLAP_PRESET_DISCOVERY_FACTORY_ID_COMPAT) == 0)
        return &presetFactory;
    return nullptr;
}
} // namespace
} // namespace echelon

extern "C" CLAP_EXPORT const clap_plugin_entry clap_entry { CLAP_VERSION, echelon::entryInit, echelon::entryDeinit, echelon::entryFactory };
