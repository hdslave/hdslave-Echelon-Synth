// The SP-16 page's cost: instructions a frame of its render (src/screen_sp16.h), counted under qemu-arm between
// bench_begin and bench_end by tools/bench-sp16.sh. The page is rendered as DriftOS renders it, a frame every 33 ms
// (its fastest), into a 780 x 285 canvas the host keeps; its values and the audio side's state are set as each mode
// says.
//   pagebench16 MODE FRAMES
// Modes:
//   perform-kinetic  PERFORM in Sequence while the song plays: the strands move, the playhead steps, a note's surge
//   perform-drag     PERFORM at rest with Spread and Character dragged every frame (the XY field, the encoders' row)
//   perform-finger   PERFORM while a finger drags in the XY field: as above, with the drag's lines and its two values
//   perform-rest     PERFORM at rest, nothing moving: the render finds nothing to draw
//   steps            STEPS while the sequence plays: the playhead moves every third frame
//   keys             KEYS with E1 retuning the plate every frame
//   sound            SOUND, FILTERS, with F1 Cutoff turned every frame: the list, the scope, the encoders' row
//   whole            PERFORM moving, every frame a whole repaint (the page opened, resized or its surface lost)
#include "screen_sp16.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

extern "C" __attribute__ ((noinline, noclone)) void bench_begin() { asm volatile ("" ::: "memory"); }
extern "C" __attribute__ ((noinline, noclone)) void bench_end() { asm volatile ("" ::: "memory"); }

using namespace echelon;

int main (int argc, char** argv)
{
    if (argc < 3)
    {
        std::printf ("usage: pagebench16 MODE FRAMES\n");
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
    static ScreenSp16 screen (values, state);
    if (! screen.open())
        return 1;
    constexpr int W = 780, H = 285;
    std::vector<uint32_t> pixels ((size_t) W * H, 0);
    sixteen_screen_rect_t dirty[SIXTEEN_SCREEN_MAX_DIRTY];
    hdui::Edits edits;
    auto tap = [&] (int x, int y) {
        screen.touch (SIXTEEN_TOUCH_DOWN, x, y, edits);
        screen.touch (SIXTEEN_TOUCH_UP, x, y, edits);
    };
    const bool sequence = mode == "perform-kinetic" || mode == "steps" || mode == "whole";
    if (sequence)
        set (ParamId::playMode, 2.0f), state.clock.store ((int) ClockShown::hostSync), state.sequencing.store (true), state.playing.store (true);
    state.sounding.store (mode != "perform-rest");
    if (mode == "steps")
        tap (232 + 79 + 30, 20);
    else if (mode == "keys")
        tap (232 + 2 * 79 + 30, 20), state.plates.store (1u);
    else if (mode == "sound")
        tap (232 + 3 * 79 + 30, 20), tap (8 + 50, 44 + 36 + 16); // FILTERS
    uint32_t now = 1000;
    screen.render (pixels.data(), W, H, W, now, true, dirty, SIXTEEN_SCREEN_MAX_DIRTY);
    if (mode == "perform-rest") // past the 4 s after the last input
    {
        now += 5000;
        screen.render (pixels.data(), W, H, W, now, false, dirty, SIXTEEN_SCREEN_MAX_DIRTY);
    }
    if (mode == "perform-finger")
        screen.touch (SIXTEEN_TOUCH_DOWN, 308, 189, edits);
    uint64_t checksum = 0, rects = 0;
    for (int i = 0; i < frames; ++i)
    {
        now += 33;
        if (sequence)
            state.step.store ((i / 4) % 8), state.triggers.store ((uint32_t) (i / 4));
        if (mode == "perform-drag")
            set (ParamId::spread, (float) (i % 100) / 100.0f), set (ParamId::character, (float) ((i * 3) % 100) / 100.0f);
        if (mode == "perform-finger")
        {
            hdui::Edits moved;
            screen.touch (SIXTEEN_TOUCH_MOVE, 308 + (i * 9) % 448, 189 - (i * 4) % 129, moved);
            for (int k = 0; k < moved.count; ++k)
                set (moved.list[k].id, moved.list[k].value);
        }
        if (mode == "keys")
            set (ParamId::step1Pitch, (float) (i % 24) - 12.0f);
        if (mode == "sound")
            set (ParamId::f1Cutoff, (float) (i % 100) / 100.0f);
        if (mode != "perform-rest")
            state.character.store (0.55f + 0.2f * art::sinTurns ((float) i / 50.0f));
        bench_begin();
        rects += screen.render (pixels.data(), W, H, W, now, mode == "whole", dirty, SIXTEEN_SCREEN_MAX_DIRTY);
        bench_end();
        checksum += pixels[(size_t) (i * 7919) % pixels.size()];
    }
    std::printf ("%s %d frames, %llu rectangles, checksum %llu\n", mode.c_str(), frames, (unsigned long long) rects, (unsigned long long) checksum);
    return 0;
}
