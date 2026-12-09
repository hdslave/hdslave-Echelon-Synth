// The MPC page's cost: instructions a frame of the page's paint (src/screen.h), counted by tools/bench.sh as the
// difference between FRAMES paints and none (../Workflow/plugins.md, "Cost"). The page is painted as the host paints it,
// a frame every 40 ms; its values and the audio side's state are set as each mode says.
//   pagebench MODE FRAMES
// Modes:
//   play-kinetic  PLAY in Sequence while the song plays: the strands move every frame, the playhead steps, a note's surge
//   play-pots     PLAY at rest with K1 turning every frame (the strands' endpoints, the dial)
//   play-rest     PLAY at rest, nothing moving: the paint finds nothing to draw
//   steps         STEPS while the sequence plays: the playhead moves every frame
//   keys          KEYS with K1 retuning the plate every frame
//   list          a section page (FILTER) with its value edited every frame: the list, the scope, the dock
//   whole         PLAY moving, every frame a whole repaint (the host's redraw_all: the page opened or uncovered)
#include "screen.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

extern "C" __attribute__ ((noinline, noclone)) void bench_begin() { asm volatile ("" ::: "memory"); }
extern "C" __attribute__ ((noinline, noclone)) void bench_end() { asm volatile ("" ::: "memory"); }

using namespace echelon;

int main (int argc, char** argv)
{
    if (argc < 3)
    {
        std::printf ("usage: pagebench MODE FRAMES\n");
        return 2;
    }
    const std::string mode = argv[1];
    const int frames = std::atoi (argv[2]);
    static std::atomic<float> values[paramCount];
    for (uint32_t i = 0; i < paramCount; ++i)
        values[i].store (paramTable[i].def);
    auto set = [] (uint32_t id, float v) { values[paramIndex (id)].store (v); };
    set (ParamId::character, 0.55f), set (ParamId::spread, 0.4f);
    static PageState state;
    static Screen screen (values, state);
    std::vector<uint32_t> pixels (320 * 218, 0);
    hdui::Host h;
    hdui::Edits edits;
    const bool sequence = mode == "play-kinetic" || mode == "steps" || mode == "whole";
    if (sequence)
        set (ParamId::playMode, 2.0f), state.clock.store ((int) ClockShown::hostSync), state.sequencing.store (true), h.playing = true;
    state.sounding.store (mode != "play-rest");
    if (mode == "steps")
        screen.input (hdui::Key::nudge, 1, false, edits);
    else if (mode == "keys")
        screen.input (hdui::Key::nudge, 1, false, edits), screen.input (hdui::Key::nudge, 1, false, edits);
    else if (mode == "list")
        for (int i = 0; i < 5; ++i)
            screen.input (hdui::Key::nudge, 1, false, edits); // FILTER
    const bool animating = mode == "play-kinetic" || mode == "steps" || mode == "whole";
    h.nowMs = 1000;
    screen.paint (h, animating, pixels.data(), 320, true);
    uint64_t checksum = 0;
    for (int i = 0; i < frames; ++i)
    {
        h.nowMs += 40;
        if (sequence)
            state.step.store ((i / 3) % 8), state.triggers.store ((uint32_t) (i / 3));
        if (mode == "play-pots")
            set (ParamId::spread, (float) (i % 100) / 100.0f), h.pot[0] = (int16_t) (i % 128);
        if (mode == "keys")
            set (ParamId::step1Pitch, (float) (i % 24) - 12.0f);
        if (mode == "list")
            set (ParamId::f1Cutoff, (float) (i % 100) / 100.0f);
        state.character.store (0.55f + 0.2f * art::sinTurns ((float) i / 50.0f));
        bench_begin();
        screen.paint (h, animating, pixels.data(), 320, mode == "whole");
        bench_end();
        checksum += pixels[(size_t) (i * 7919) % pixels.size()];
    }
    std::printf ("%s %d frames, checksum %llu\n", mode.c_str(), frames, (unsigned long long) checksum);
    return 0;
}
