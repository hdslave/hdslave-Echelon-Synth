// hdslave Echelon's page on the MPC Sample's screen (melodee.screen/1, sample.screen/1): 320 x 218 under the host's
// soft keys. The plan is ../Plans/echelon-synth-plan.md ("Three Purpose-Built Editors", MPC) and
// ../Plans/echelon-mpc-screen-brief.md; the user's decisions D3, D5 and D6 (2026-12-09) are followed:
//   D3  one page tag and ten pips in the masthead, no row of page names. PLAY: Push cycles the focused chip (Model,
//       Play Mode, Env Mode) and auditions; Shift+Push releases a held Drone, otherwise pings the spring. STEPS:
//       Shift+Push opens Copy / Paste / Undo, or releases Drone while it is held. KEYS: Shift+Push clears every key,
//       or releases Drone while it is held. The section pages' Shift+Push releases a held Drone too.
//       hdslaveOS keeps Shift+Push for Back, so each also has a way in without it (0.4.1, the owner's choice of
//       2026-12-09): ERASE releases a held Drone and clears KEYS; PLAY's wheel goes on past ENV to a PING chip; STEPS'
//       wheel goes one detent past step 8 to a MENU stop, whose menu arms the next Push on a step to copy it or paste
//       onto it (the stop reads CANCEL meanwhile), or undoes a paste.
//   D5  the strands move while the song plays (or a sequence previews or runs on its own clock) and for 4 s after an
//       input, a pot move or a note; otherwise they stand still and nothing is drawn again (the glue's busy rule).
//   D6  the strands' bends follow the folder (src/ui/strands.h).
// Minus / Plus move between the ten pages (stopping at both ends). The page never touches the engine: values go out
// as Edits (set: a parameter, the glue tells the host and the engine; press: one of the buttons below, played by the
// audio thread at its next block's first frame).
#pragma once

#include "dsp.h"
#include "params.h"
#include "steps.h"
#include "ui/page.h"
#include "ui/strands.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace echelon
{
// What the audio thread publishes for the pages, after each block that changed it.
enum class ClockShown : uint8_t { none, stopped, preview, hostSync, runOff, free };
struct PageState
{
    std::atomic<int> step { 0 };
    std::atomic<uint32_t> triggers { 0 }, plates { 0 }, slots { 0 }, clocks { 0 };
    std::atomic<int> clock { 0 };
    std::atomic<bool> drone { false }, sounding { false }, sequencing { false }, playing { false }; // playing: the host's song
    std::atomic<float> level { 0.0f }, character { 0.0f }, f1 { 0.0f }, bpm { 120.0f }, lfo { 0.0f };
};

// The page's buttons: not parameters, ids from pressBase on. The audio thread plays them (echelon.cpp, presses).
namespace Press
{
enum : uint32_t
{
    audition = 0,      // + step 0-7: the step as the sequencer plays it
    plate = 8,         // + key 0-7: latch or let go
    clearKeys = 16,
    droneRelease,
    ping,
    droneLatch,
    previewPlay,
    previewStop,
    reset,
    playNote,          // PLAY's audition: C4 for a quarter second (Mono, Chord)
    count
};
}
constexpr uint32_t pressBase = 1000;
static_assert (Press::count <= 32, "the presses are one 32-bit mask");

namespace ink
{
using hdui::Ink;
constexpr Ink voidDeep = 0xff040407, voidUp = 0xff0e0c18, carbon = 0xff13121c, carbonUp = 0xff1b1a27, rule = 0xff2c2b3a;
constexpr Ink hair = 0xff3c3b4c, muted = 0xff6f7288, mercury = 0xffecedf2, mercuryDim = 0xff9ea3b5, white = 0xffffffff;
constexpr Ink volt = 0xffd6ff1f, voltDeep = 0xff3c4708, uv = 0xff9e7bff, uvDeep = 0xff2a2148, crimson = 0xffff2e7e;
constexpr Ink titanium = 0xff23252f, titaniumUp = 0xff353846, text = 0xff050508;
}

#ifndef ECHELON_SP16 // the MPC page's own: not in the SP-16 build, whose page (screen_sp16.h) draws with Kit alone
enum Page : int { play, steps, keys, voice, mix, filter, env, mod, spring, seq, pageCount };
inline const char* const pageNames[pageCount] = { "PLAY", "STEPS", "KEYS", "VOICE", "MIX", "FILTER", "ENV", "MOD", "SPRING", "SEQ" };

// The section pages' rows: a parameter id, or pressBase + a press (Ping, Preview, Reset).
namespace sections
{
using namespace ParamId;
inline constexpr uint32_t voiceRows[] = { playMode, model, tune, spread, character, glide };
inline constexpr uint32_t mixRows[] = { oscLevel, percLevel, mixerDrive, percPitch, percTone, percDecay };
inline constexpr uint32_t filterRows[] = { f1Mode, f1Cutoff, f1Resonance, f2Cutoff, f2Resonance, keyTrack, filterStyle, filterDrive, resoComp };
inline constexpr uint32_t envRows[] = { envMode, attack, decayRelease, chordRetrig, envToF1, envToCharacter };
inline constexpr uint32_t modRows[] = { lfoShape, lfoRate, lfoSync, lfoSlew, lfoToPitch, lfoToF2, lfoToSpread, lfoToCharacter, envToSpread };
inline constexpr uint32_t springRows[] = { springMix, springReturn, pressBase + Press::ping, springWidth, springTone, springDecay, output };
inline constexpr uint32_t seqRows[] = { seqRun, seqRate, clockDiv, seqSync, swing, chance, length, direction, quantize,
                                        pressBase + Press::previewPlay, pressBase + Press::reset };
struct List { const uint32_t* rows; int count; };
template <size_t N> constexpr List of (const uint32_t (&r)[N]) { return { r, (int) N }; }
inline constexpr List lists[pageCount] = { {}, {}, {}, of (voiceRows), of (mixRows), of (filterRows), of (envRows), of (modRows),
                                           of (springRows), of (seqRows) };
} // namespace sections
#endif

// Short names for the K1-K3 dock (9 characters at most).
inline const char* shortName (uint32_t id)
{
    using namespace ParamId;
    switch (id)
    {
        case playMode: return "Mode";
        case oscLevel: return "Osc Level";
        case percLevel: return "Perc Lvl";
        case mixerDrive: return "Drive";
        case f1Resonance: return "F1 Reso";
        case f2Resonance: return "F2 Reso";
        case decayRelease: return "Dec/Rel";
        case chordRetrig: return "Retrig";
        case envToF1: return "Env>F1";
        case envToCharacter: return "Env>Char";
        case lfoToPitch: return "LFO>Pitch";
        case lfoToF2: return "LFO>F2";
        case lfoToSpread: return "LFO>Sprd";
        case lfoToCharacter: return "LFO>Char";
        case envToSpread: return "Env>Sprd";
        case springMix: return "Spr Mix";
        case springReturn: return "Return";
        case springWidth: return "Width";
        case springTone: return "Spr Tone";
        case springDecay: return "Spr Decay";
        case lfoShape: return "LFO Shape";
        case lfoRate: return "LFO Rate";
        case lfoSync: return "LFO Sync";
        case lfoSlew: return "LFO Slew";
        case clockDiv: return "Clock Div";
        case direction: return "Direction";
        case filterStyle: return "Flt Style";
        case filterDrive: return "Flt Drive";
        default: break;
    }
    if (id >= step1Pitch && id <= step8Velocity)
    {
        static char names[24][16];
        const int s = (int) (id - step1Pitch) / 3, f = (int) (id - step1Pitch) % 3;
        char* n = names[id - step1Pitch];
        if (n[0] == 0)
            std::snprintf (n, 16, "S%d %s", s + 1, f == 0 ? "Pitch" : f == 1 ? "Gate" : "Vel");
        return n;
    }
    return paramTable[paramIndex (id)].name;
}

inline void noteName (float midi, char* out, size_t size)
{
    static const char* const names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int n = std::clamp ((int) std::lround (midi), -24, 151);
    const int pc = ((n % 12) + 12) % 12, octave = (n - pc) / 12 - 1;
    std::snprintf (out, size, "%s%d", names[pc], octave);
}

// What both device pages draw with (the MPC's Screen, the SP-16's ScreenSp16): the parameters as the page last sampled
// them and their texts, the drawing helpers, the logotype and the section scopes.
enum class Scope { ratios, levels, filters, contour, lfo, tank, clock };

class Kit
{
protected:
    using Raster = hdui::Raster;
    using Ink = hdui::Ink;

    Kit (const std::atomic<float>* values, const PageState& state) : values (values), state (state) { bakeLogo(); }

    const std::atomic<float>* values;
    const PageState& state;
    float sampled[paramCount] {};
    static constexpr int logoW = 104, logoH = 17;
    uint8_t logoMask[logoH][logoW] {};

    // Reads the parameters into `sampled`; true when any moved since the last time (which ones: `movedRow`).
    bool movedRow[paramCount] {};
    bool sample()
    {
        bool moved = false;
        for (unsigned i = 0; i < paramCount; ++i)
        {
            const float v = values[i].load (std::memory_order_relaxed);
            movedRow[i] = v != sampled[i];
            moved |= movedRow[i];
            sampled[i] = v;
        }
        return moved;
    }
    bool movedAny (std::initializer_list<uint32_t> ids) const
    {
        for (uint32_t id : ids)
            if (movedRow[paramIndex (id)])
                return true;
        return false;
    }
    // What a scope shows of the audio side: whether the voice sounds, the page animates, the sequence plays and where.
    struct Live
    {
        bool sounding = false, animating = false, sequencing = false;
        int step = 0;
    };

    // --- Values ------------------------------------------------------------------------------------------------------
    float val (uint32_t id) const { return sampled[paramIndex (id)]; }
    float live (uint32_t id) const { return values[paramIndex (id)].load (std::memory_order_relaxed); }
    int model() const { return (int) val (ParamId::model); }
    int playMode() const { return (int) val (ParamId::playMode); }
    TextContext context() const
    {
        TextContext c;
        c.model = val (ParamId::model), c.lfoSync = val (ParamId::lfoSync), c.lfoShape = val (ParamId::lfoShape);
        c.quantize = val (ParamId::quantize);
        return c;
    }
    void format (uint32_t id, char* s, size_t n, bool full = true) const
    {
        TextContext c = context();
        if (! full)
            c.quantize = 0.0f; // a step's raw pitch only
        if (id == ParamId::character) // the function's name goes in the label
        {
            std::snprintf (s, n, "%.0f %%", val (id) * 100.0f);
            return;
        }
        formatParam (paramTable[paramIndex (id)], val (id), s, (uint32_t) n, c);
    }
    const char* label (uint32_t id) const
    {
        if (id == ParamId::character)
            return characterFunction (model());
        if (id == ParamId::spread && playMode() == (int) PlayMode::chord)
            return "MonoSpread";
        return paramTable[paramIndex (id)].name;
    }
    const char* dockLabel (uint32_t id) const
    {
        if (id == ParamId::character)
            return characterFunction (model());
        if (id == ParamId::spread && playMode() == (int) PlayMode::chord)
            return "MonoSprd";
        return shortName (id);
    }
    float stepNote (int s) const
    {
        return (float) initRootNote + quantizedSemitones (val (ParamId::stepPitch (s)), (int) val (ParamId::quantize));
    }
    int stepLength() const { return std::clamp ((int) val (ParamId::length), 1, 8); }
    bool sequenceMode() const { return playMode() == (int) PlayMode::sequence; }
    // Where the engine plays a preview: Sequence on the host's clock while the song does not run it.
    bool previewable (int clock) const
    {
        return sequenceMode() && val (ParamId::seqSync) < 0.5f && clock != (int) ClockShown::hostSync;
    }

    // --- Drawing helpers -----------------------------------------------------------------------------------------------
    static void textBold (const Raster& r, int x, int y, const char* s, Ink c, int advance = 7)
    {
        r.text (x, y, s, c, advance);
        r.text (x + 1, y, s, c, advance);
    }
    static int textWidth (const char* s, int advance = 7) { return advance * (int) std::strlen (s); }
    static void textRight (const Raster& r, int end, int y, const char* s, Ink c, int advance = 7)
    {
        r.text (end - textWidth (s, advance), y, s, c, advance);
    }
    static void textCentre (const Raster& r, int mid, int y, const char* s, Ink c, int advance = 7)
    {
        r.text (mid - textWidth (s, advance) / 2, y, s, c, advance);
    }
    // A 45-degree parallelogram (leaning right), its top row from x to x + w.
    static void slanted (const Raster& r, int x, int y, int w, int h, Ink c)
    {
        for (int j = 0; j < h; ++j)
            r.box (x + (h - 1 - j), y + j, w, 1, c);
    }
    // A module: a box with its top-right corner cut at 45 degrees.
    static void chamfered (const Raster& r, int x, int y, int w, int h, int cut, Ink fill, Ink edge)
    {
        for (int j = 0; j < h; ++j)
        {
            const int trim = j < cut ? cut - j : 0;
            r.box (x, y + j, w - trim, 1, fill);
            if (edge)
                r.dot (x + w - 1 - trim, y + j, edge);
        }
        if (edge)
            r.box (x, y + h - 1, w, 1, edge), r.box (x, y, 1, h, edge), r.box (x, y, w - cut, 1, edge);
    }
    // Corner L-brackets around a box: the edit focus (white).
    static void brackets (const Raster& r, int x, int y, int w, int h, Ink c, int arm = 4)
    {
        r.box (x, y, arm, 1, c), r.box (x, y, 1, arm, c);
        r.box (x + w - arm, y, arm, 1, c), r.box (x + w - 1, y, 1, arm, c);
        r.box (x, y + h - 1, arm, 1, c), r.box (x, y + h - arm, 1, arm, c);
        r.box (x + w - arm, y + h - 1, arm, 1, c), r.box (x + w - 1, y + h - arm, 1, arm, c);
    }
    static void diamond (const Raster& r, int cx, int cy, int radius, Ink c, bool solid)
    {
        for (int dy = -radius; dy <= radius; ++dy)
        {
            const int w = radius - std::abs (dy);
            if (solid)
                r.box (cx - w, cy + dy, 2 * w + 1, 1, c);
            else
                r.dot (cx - w, cy + dy, c), r.dot (cx + w, cy + dy, c);
        }
    }
    static void line (const Raster& r, int x0, int y0, int x1, int y1, Ink c)
    {
        const int dx = std::abs (x1 - x0), dy = -std::abs (y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
        int err = dx + dy;
        for (;;)
        {
            r.dot (x0, y0, c);
            if (x0 == x1 && y0 == y1)
                break;
            const int e2 = 2 * err;
            if (e2 >= dy) err += dy, x0 += sx;
            if (e2 <= dx) err += dx, y0 += sy;
        }
    }
    // Swiss registration mark: a ring and its cross.
    static void registration (const Raster& r, int cx, int cy, Ink c)
    {
        r.box (cx - 4, cy, 9, 1, c), r.box (cx, cy - 4, 1, 9, c);
        for (int dx = -2; dx <= 2; ++dx)
            for (int dy = -2; dy <= 2; ++dy)
                if (dx * dx + dy * dy >= 4 && dx * dx + dy * dy <= 6)
                    r.dot (cx + dx, cy + dy, c);
    }
    static void hatch (const Raster& r, int x, int y, int w, int h, Ink c)
    {
        for (int j = 0; j < h; ++j)
            for (int i = (j + x + y) % 5; i < w; i += 5)
                r.dot (x + i, y + j, c);
    }
    // The gate glyphs: rest a dash, Voice a dot, Perc a triangle, Both a diamond.
    static void gateGlyph (const Raster& r, int cx, int cy, int gate, Ink c)
    {
        switch (gate)
        {
            case 0: r.box (cx - 4, cy, 9, 2, c); break;
            case 1:
                for (int dy = -3; dy <= 3; ++dy)
                    for (int dx = -3; dx <= 3; ++dx)
                        if (dx * dx + dy * dy <= 10) r.dot (cx + dx, cy + dy, c);
                break;
            case 2:
                for (int j = 0; j < 7; ++j) r.box (cx - j / 2, cy - 3 + j, 2 * (j / 2) + 1, 1, c);
                break;
            default: diamond (r, cx, cy, 4, c, true); break;
        }
    }

    // --- The logotype ----------------------------------------------------------------------------------------------------
    // The logotype: seven geometric letters with 45-degree cuts, baked once as a mask, drawn in liquid-mercury chrome
    // with a one-pixel cyan / crimson split and an Acid Volt datum rail; a star glints on its apex while the page moves.
    void bakeLogo()
    {
        auto fill = [&] (int x, int y, int w, int h) {
            for (int j = y; j < y + h; ++j)
                for (int i = x; i < x + w; ++i)
                    if (i >= 0 && i < logoW && j >= 0 && j < logoH)
                        logoMask[j][i] = 1;
        };
        auto cut = [&] (int x, int y, int size, int corner) { // clear a 45-degree corner of `size`
            for (int j = 0; j < size; ++j)
                for (int i = 0; i < size - j; ++i)
                {
                    const int px = corner & 1 ? x - i : x + i, py = corner & 2 ? y - j : y + j;
                    if (px >= 0 && px < logoW && py >= 0 && py < logoH)
                        logoMask[py][px] = 0;
                }
        };
        constexpr int w = 12, h = logoH, s = 3, step = 15;
        int x = 0;
        // E
        fill (x, 0, s, h), fill (x, 0, w, s), fill (x, 7, w - 3, s), fill (x, h - s, w, s), cut (x, 0, 4, 0);
        x += step; // C
        fill (x, 0, s, h), fill (x, 0, w, s), fill (x, h - s, w, s), cut (x, 0, 5, 0), cut (x, h - 1, 5, 2);
        x += step; // H
        fill (x, 0, s, h), fill (x + w - s, 0, s, h), fill (x, 7, w, s);
        x += step; // E
        fill (x, 0, s, h), fill (x, 0, w, s), fill (x, 7, w - 3, s), fill (x, h - s, w, s), cut (x, 0, 4, 0);
        x += step; // L
        fill (x, 0, s, h), fill (x, h - s, w, s), cut (x + w - 1, h - 1, 3, 3);
        x += step; // O
        fill (x, 0, s, h), fill (x + w - s, 0, s, h), fill (x, 0, w, s), fill (x, h - s, w, s);
        cut (x, 0, 4, 0), cut (x + w - 1, h - 1, 4, 3);
        x += step; // N
        fill (x, 0, s, h), fill (x + w - s, 0, s, h);
        for (int j = 0; j < h; ++j)
            fill (x + j * (w - s) / (h - 1), j, s, 1);
    }
    static int glintPose (uint64_t ms) { const int phase = (int) (ms % 2400); return phase < 400 ? 1 + phase / 80 : 0; }
    // The logotype at (x0, y0), each mask pixel `scale` pixels square: liquid-mercury chrome with a cyan / crimson split,
    // the Acid Volt datum rail under it, and the star on the H's apex while `glint` (1-5) runs.
    void logoMark (const Raster& r, int x0, int y0, int scale, int glint) const
    {
        using namespace ink;
        for (int j = 0; j < logoH; ++j)
        {
            // Chrome: bright to white, a dark horizon band, then mercury rising again.
            const Ink chrome = j < 6 ? (j < 2 ? white : mercury) : j < 9 ? (j == 7 ? muted : mercuryDim) : (j < 13 ? 0xffc3c6d2 : mercury);
            for (int i = 0; i < logoW; ++i)
                if (logoMask[j][i])
                    for (int v = 0; v < scale; ++v)
                    {
                        art::blend (r, x0 + i * scale - 1, y0 + j * scale + v, 0xff00e5ff, 120);
                        art::blend (r, x0 + i * scale + scale, y0 + j * scale + v, crimson, 120);
                    }
            for (int i = 0; i < logoW; ++i)
                if (logoMask[j][i])
                    r.box (x0 + i * scale, y0 + j * scale, scale, scale, chrome);
        }
        const int rail = 58 * scale, below = y0 + (logoH + 2) * scale;
        r.box (x0, below, rail, scale, volt); // the datum rail
        r.box (x0 + rail, below - scale, 3 * scale, 3 * scale, volt);
        if (glint > 0) // the apex star: on the H's top right
        {
            const int cx = x0 + (2 * 15 + 11) * scale, cy = y0 - scale, arm = (glint <= 3 ? glint : 6 - glint) * scale;
            for (int d = -arm; d <= arm; ++d)
                r.dot (cx + d, cy, volt), r.dot (cx, cy + d, volt);
            r.dot (cx, cy, white);
        }
    }

    // --- The section scopes -----------------------------------------------------------------------------------------------
    // One into the box at (x0, y0), w x h (the MPC's is 136 x 143; the drawings are sized for about that).
    void drawScope (Scope which, const Raster& r, int x0, int y0, int w, int h, const Live& live) const
    {
        switch (which)
        {
            case Scope::ratios: scopeRatios (r, x0, y0, w, h, live); break;
            case Scope::levels: scopeLevels (r, x0, y0, w, h, live); break;
            case Scope::filters: scopeFilters (r, x0, y0, w, h, live); break;
            case Scope::contour: scopeContour (r, x0, y0, w, h, live); break;
            case Scope::lfo: scopeLfo (r, x0, y0, w, h, live); break;
            case Scope::tank: scopeTank (r, x0, y0, w, h, live); break;
            default: scopeClock (r, x0, y0, w, h, live); break;
        }
    }
    void scopeRatios (const Raster& r, int x0, int y0, int w, int h, const Live&) const
    {
        using namespace ink;
        // Eight bars, one a slot: its pitch over the first slot's, the family's widest spread filling the height.
        float ends[8];
        art::endpoints (model(), val (ParamId::spread), 1000.0f, ends);
        const int base = y0 + h - 22;
        for (int s = 0; s < 8; ++s)
        {
            const int x = x0 + 12 + s * 15;
            const float share = (ends[s] - ends[0] - 3.0f * (float) s) / (0.92f * 1000.0f - 21.0f); // as endpoints() spaced it
            const int height = 4 + (int) (std::clamp (share, 0.0f, 1.0f) * (float) (h - 64));
            r.box (x, base - height, 9, height, art::hues[s]);
            r.box (x, base - height, 9, 1, white);
        }

        r.box (x0 + 6, base, w - 12, 1, rule);
        char s[32];
        const float spread = val (ParamId::spread);
        if (spreadIsInterval (model()))
            std::snprintf (s, sizeof (s), "+%.1f ST A SLOT", (double) (spread * 12.0f));
        else if (spread <= spreadBeatEnd) // the low end of Spread only beats the slots against each other
            std::snprintf (s, sizeof (s), "UNISON +/-%dC", (int) std::lround (spread / spreadBeatEnd * spreadBeatCents));
        else
            std::snprintf (s, sizeof (s), "HARMONICS");
        r.text (x0 + 6, base + 6, s, mercuryDim, 6);
    }
    void scopeLevels (const Raster& r, int x0, int y0, int w, int h, const Live&) const
    {
        using namespace ink;
        const uint32_t ids[4] = { ParamId::oscLevel, ParamId::percLevel, ParamId::mixerDrive, ParamId::output };
        const char* names[4] = { "OSC", "PRC", "DRV", "OUT" };
        (void) w;
        const Ink inks[4] = { uv, crimson, mercury, volt };
        const int base = y0 + h - 22, top = y0 + 22;
        for (int i = 0; i < 4; ++i)
        {
            const int x = x0 + 12 + i * 31;
            const float v = val (ids[i]);
            const int fillH = (int) (v * (float) (base - top));
            for (int y = top; y < base; y += 3)
                r.box (x, y, 18, 2, rule);
            for (int y = base - fillH; y < base; y += 3)
                r.box (x, y, 18, 2, inks[i]);
            r.text (x, base + 6, names[i], mercuryDim, 6);
        }
    }
    void scopeFilters (const Raster& r, int x0, int y0, int w, int h, const Live&) const
    {
        using namespace ink;
        // The two 12 dB stages' gains over 20 Hz - 20 kHz, F1 low or high pass into F2's low pass.
        const int left = x0 + 6, right = x0 + w - 6, top = y0 + 20, base = y0 + h - 22;
        const bool high = val (ParamId::f1Mode) >= 0.5f;
        const float c1 = val (ParamId::f1Cutoff) * cutoffOctaves, c2 = val (ParamId::f2Cutoff) * cutoffOctaves;
        const float q1 = 0.5f + 8.0f * val (ParamId::f1Resonance) * val (ParamId::f1Resonance);
        const float q2 = 0.5f + 8.0f * val (ParamId::f2Resonance) * val (ParamId::f2Resonance);
        auto stage = [] (float octaves, float cut, float q, bool hp) {
            const float x = dsp::exp2 (octaves - cut); // frequency over cutoff
            const float re = 1.0f - x * x, im = x / q;
            const float num = hp ? x * x : 1.0f;
            return num / std::sqrt (re * re + im * im);
        };
        int last = -1;
        for (int i = left; i <= right; ++i)
        {
            const float oct = (float) (i - left) / (float) (right - left) * cutoffOctaves;
            const float g = stage (oct, c1, q1, high) * stage (oct, c2, q2, false);
            const float db = 6.0206f * art::log2Fast (std::max (g, 1.0e-4f)); // 20 log10
            const int y = std::clamp (top + 30 - (int) (db * 1.2f), top, base);
            if (last >= 0)
                r.box (i, std::min (last, y), 1, std::abs (last - y) + 1, uv);
            last = y;
        }
        r.box (left, top + 30, right - left, 1, rule);
        r.box (left + (int) (val (ParamId::f1Cutoff) * (float) (right - left)), base + 2, 1, 4, uv);
        r.box (left + (int) (val (ParamId::f2Cutoff) * (float) (right - left)), base + 2, 1, 4, mercury);
        r.text (left, base + 8, high ? "F1 HP" : "F1 LP", uv, 6);
        r.text (left + 64, base + 8, "F2 LP", mercury, 6);
    }
    void scopeContour (const Raster& r, int x0, int y0, int w, int h, const Live&) const
    {
        using namespace ink;
        const int left = x0 + 8, right = x0 + w - 8, top = y0 + 24, base = y0 + h - 24;
        const int mode = (int) val (ParamId::envMode);
        // Attack and decay on a log time axis: 0.5 ms to 20 s across, the hold (AR, Drone) a fixed width.
        auto place = [&] (float seconds) { return std::clamp ((std::log2 (seconds) + 11.0f) / 15.4f, 0.02f, 1.0f); };
        const float a = timeOf (attackRange, val (ParamId::attack)), d = timeOf (releaseRange, val (ParamId::decayRelease));
        const int width = right - left;
        const int ax = left + (int) (place (a) * (float) width * 0.4f);
        const int hold = mode == 0 ? 0 : width / 4;
        const int dx = std::min (right, ax + hold + (int) (place (d) * (float) width * 0.5f));
        line (r, left, base, ax, top, volt);
        r.box (ax, top, hold, 1, mode == 2 ? crimson : volt);
        line (r, ax + hold, top, dx, base, volt);
        r.box (left, base, width, 1, rule);
        r.text (left, base + 6, envModeChoices[std::clamp (mode, 0, 2)], mode == 2 ? crimson : mercury, 6);
    }
    void scopeLfo (const Raster& r, int x0, int y0, int w, int h, const Live& live) const
    {
        using namespace ink;
        const int left = x0 + 8, right = x0 + w - 8, mid = y0 + h / 2, amp = 34;
        const int shape = (int) val (ParamId::lfoShape);
        int last = -9999;
        for (int i = left; i <= right; ++i)
        {
            const float t = (float) (i - left) / (float) (right - left) * 2.0f; // two cycles
            const float ph = art::fracOf (t);
            float v = 0.0f;
            switch (shape)
            {
                case 0: v = art::sinTurns (ph); break;
                case 1: v = ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph; break;
                case 2: v = 1.0f - 2.0f * ph; break;
                case 3: v = 2.0f * ph - 1.0f; break;
                case 4: { static const float held[8] = { .6f, -.3f, .9f, -.8f, .1f, -.5f, .7f, -.1f }; v = held[(int) (t * 4.0f) & 7]; break; }
                case 5: v = 0.7f * art::sinTurns (t * 1.3f) + 0.3f * art::sinTurns (t * 3.1f); break;
                case 6: v = 0.6f * art::sinTurns (t * 0.7f + 0.2f) + 0.25f * art::sinTurns (t * 4.3f); break;
                default: v = val (ParamId::stepPitch ((int) (t * 4.0f) & 7)) / stepPitchRange; break;
            }
            const int y = mid - (int) (v * (float) amp);
            if (last != -9999)
                r.box (i, std::min (last, y), 1, std::abs (last - y) + 1, uv);
            last = y;
        }
        r.box (left, mid, right - left, 1, rule);
        const float now = state.lfo.load (std::memory_order_relaxed);
        if (live.sounding && live.animating)
            diamond (r, right + 2, mid - (int) (std::clamp (now, -1.0f, 1.0f) * (float) amp), 2, volt, true);
        r.text (left, y0 + h - 18, lfoShapeChoices[std::clamp (shape, 0, 7)], mercury, 6);
    }
    void scopeTank (const Raster& r, int x0, int y0, int w, int h, const Live&) const
    {
        using namespace ink;
        // A coiled spring, its turns tighter with Decay, its return loop brighter with Return.
        const int left = x0 + 10, right = x0 + w - 10, mid = y0 + 58;
        const int turns = 6 + (int) (val (ParamId::springDecay) * 10.0f);
        int lastY = mid;
        for (int i = left; i <= right; ++i)
        {
            const float t = (float) (i - left) / (float) (right - left) * (float) turns;
            const int y = mid + (int) (14.0f * art::sinTurns (t));
            r.box (i, std::min (lastY, y), 1, std::abs (lastY - y) + 1, mercuryDim);
            lastY = y;
        }
        const float ret = val (ParamId::springReturn);
        const Ink loop = ret > 0.85f ? crimson : ret > 0.0f ? uv : rule;
        r.box (left, mid + 26, right - left, 1, loop), r.box (left, mid + 18, 1, 9, loop), r.box (right, mid + 18, 1, 9, loop);
        diamond (r, left, mid + 26, 2, loop, true);
        char s[32];
        std::snprintf (s, sizeof (s), "MIX %.0f%%", (double) (val (ParamId::springMix) * 100.0f));
        r.text (left, y0 + h - 34, s, mercury, 6);
        std::snprintf (s, sizeof (s), "RET %.0f%%", (double) (ret * 100.0f));
        r.text (left, y0 + h - 20, s, ret > 0.85f ? crimson : mercury, 6);
    }
    void scopeClock (const Raster& r, int x0, int y0, int w, int h, const Live& live) const
    {
        using namespace ink;
        // The eight steps on a ring: the playhead in Acid Volt, past Length dim, Swing pulling the off steps late.
        const int cx = x0 + w / 2, cy = y0 + h / 2 + 2, radius = 42;
        static const float ringCos[8] = { 0.0f, 0.70710678f, 1.0f, 0.70710678f, 0.0f, -0.70710678f, -1.0f, -0.70710678f };
        static const float ringSin[8] = { -1.0f, -0.70710678f, 0.0f, 0.70710678f, 1.0f, 0.70710678f, 0.0f, -0.70710678f };
        const float swing = (val (ParamId::swing) - 0.5f) * 4.0f; // 0 to 1
        for (int s = 0; s < 8; ++s)
        {
            float c = ringCos[s], sn = ringSin[s];
            if (s & 1) // late by swing: turned on toward the next step
            {
                const int n = (s + 1) & 7;
                c += (ringCos[n] - c) * 0.35f * swing, sn += (ringSin[n] - sn) * 0.35f * swing;
            }
            const int x = cx + (int) (c * (float) radius), y = cy + (int) (sn * (float) radius);
            const bool active = s < stepLength(), head = live.sequencing && s == live.step;
            diamond (r, x, y, head ? 5 : 3, head ? volt : active ? mercury : rule, head || active);
        }
        char s[32];
        std::snprintf (s, sizeof (s), "%s", clockDivChoices[std::clamp ((int) val (ParamId::clockDiv), 0, 9)]);
        textCentre (r, cx, cy - 6, s, white, 6);
    }
};

#ifndef ECHELON_SP16
class Screen final : Kit
{
    using Host = hdui::Host;

public:
    Screen (const std::atomic<float>* values, const PageState& state) : Kit (values, state)
    {
        for (int i = 0; i <= dialPoints; ++i)
        {
            const double a = (0.375 + 0.75 * i / dialPoints) * 6.283185307179586; // 135 to 405 degrees, clockwise on screen
            dialCos[i] = (float) std::cos (a), dialSin[i] = (float) std::sin (a);
        }
        for (int y = 0; y < chamberH; ++y)
        {
            const int d = std::abs (2 * y - chamberH) * 255 / chamberH; // 0 in the middle, 255 at the edges
            const uint32_t r = 4 + (16 - 4) * (255 - d) / 255, g = 4 + (13 - 4) * (255 - d) / 255, b = 7 + (27 - 7) * (255 - d) / 255;
            vignette[y] = 0xff000000u | r << 16 | g << 8 | b;
        }
    }

    // --- Main thread: what the glue calls ---------------------------------------------------------------------------
    // A state or preset loaded: nothing to undo, no menu open, edits closed.
    void loaded()
    {
        clipboard.loaded();
        menuOpen = editing = false;
        onStop = menuFromStop = false, pickMode = pickNone;
    }
    int currentPage() const { return page; }
    // The host lets the page take ERASE (hdslaveOS's keys()); the hints then name it. Set before the first paint.
    void eraseOffered (bool offered) { eraseKey = offered; }
    // ERASE has something to do: a Drone to let go (every page), keys to clear (KEYS).
    bool takesErase() const
    {
        return state.drone.load (std::memory_order_relaxed) || (page == keys && state.plates.load (std::memory_order_relaxed) != 0);
    }
    int editStep() const { return picked; }

    void knobs (uint32_t ids[3]) const
    {
        for (int k = 0; k < 3; ++k)
            ids[k] = knobId (k);
    }

    bool input (hdui::Key key, int amount, bool shift, hdui::Edits& out)
    {
        using hdui::Key;
        if (key == Key::nudge && ! editing)
        {
            const int next = std::clamp (page + (amount > 0) - (amount < 0), 0, (int) pageCount - 1);
            menuOpen = false;
            if (next == page)
                return false;
            page = next, row = 0; // the section pages have different row counts
            onStop = menuFromStop = false, pickMode = pickNone;
            return true;
        }
        // ERASE, where the host hands it over (hdslaveOS keeps Shift+Push for Back): D3's two removals.
        if (key == Key::erase)
        {
            if (state.drone.load (std::memory_order_relaxed))
                out.press (pressBase + Press::droneRelease);
            else if (page == keys && state.plates.load (std::memory_order_relaxed) != 0)
                out.press (pressBase + Press::clearKeys);
            else
                return false;
            return true;
        }
        if (key != Key::wheel && key != Key::push && ! (key == Key::nudge && editing))
            return false;
        // Shift+Push lets go of a held Drone on every page, the STEPS menu open or not (D3; on PLAY otherwise Ping, STEPS
        // the menu, KEYS Clear).
        if (key == Key::push && shift && state.drone.load (std::memory_order_relaxed))
        {
            out.press (pressBase + Press::droneRelease);
            menuOpen = menuFromStop = false;
            return true;
        }
        switch (page)
        {
            case play: return inputPlay (key, amount, shift, out);
            case steps: return inputSteps (key, amount, shift, out);
            case keys: return inputKeys (key, amount, shift, out);
            default: return inputSection (key, amount, shift, out);
        }
    }

    // Draws what changed (all of it when `whole`); `animating` is the glue's busy rule (D5). True if any pixel moved.
    bool paint (const Host& h, bool animating, uint32_t* pixels, int stride, bool whole)
    {
        whole |= lastPage < 0;
        if (animating)
            animMs += lastNow == 0 || h.nowMs < lastNow ? 0 : std::min<uint64_t> (h.nowMs - lastNow, 200);
        lastNow = h.nowMs;
        const bool pageMoved = whole || page != lastPage;
        const bool parameters = sample();
        // Another value on the step pasted to ends its Undo (StepClipboard::edited), from wherever it came.
        if (clipboard.canUndo())
        {
            const int s = clipboard.undoTarget();
            for (uint32_t id : { ParamId::stepPitch (s), ParamId::stepGate (s), ParamId::stepVelocity (s) })
                clipboard.edited (id, val (id));
        }
        // The audio side's state.
        const int stepNow = std::clamp (state.step.load (std::memory_order_relaxed), 0, 7);
        const uint32_t trig = state.triggers.load (std::memory_order_relaxed), plates = state.plates.load (std::memory_order_relaxed);
        const uint32_t slots = state.slots.load (std::memory_order_relaxed);
        const int clock = state.clock.load (std::memory_order_relaxed);
        const bool drone = state.drone.load (std::memory_order_relaxed), sounding = state.sounding.load (std::memory_order_relaxed);
        const bool sequencing = state.sequencing.load (std::memory_order_relaxed);
        const float level = state.level.load (std::memory_order_relaxed), characterNow = state.character.load (std::memory_order_relaxed);
        const float f1Now = state.f1.load (std::memory_order_relaxed), bpm = state.bpm.load (std::memory_order_relaxed);
        droneHeld = drone;
        if (trig != seenTriggers)
            seenTriggers = trig, surgeAt = h.nowMs, surging = true;
        if (pingDue)
            pingAt = h.nowMs, pinging = true, pingDue = false;
        const float lfoNow = state.lfo.load (std::memory_order_relaxed);
        const bool lfoMoved = animating && lfoNow != shownLfo;
        shownLfo = lfoNow;
        const int meter = std::min (8, (int) (level * 8.0f + 0.5f));
        // What the pages' bodies show of the audio side; the meter and the tempo are the telemetry's alone.
        const bool audio = stepNow != shown.step || plates != shown.plates || slots != shown.slots || clock != shown.clock
                           || drone != shown.drone || sounding != shown.sounding || sequencing != shown.sequencing;
        const bool telemetryMoved = audio || meter != shown.meter || bpm != shown.bpm;
        const bool modulated = animating && (characterNow != shown.character || f1Now != shown.f1);
        shown = { stepNow, plates, slots, clock, drone, sounding, sequencing, meter, bpm, characterNow, f1Now };
        bool pots = false;
        for (int k = 0; k < 3; ++k)
            pots |= h.pot[k] != lastHost.pot[k] || h.engaged[k] != lastHost.engaged[k];
        anim = animating;
        const bool rested = animating != lastAnimating; // the modulated marks come and go with the animation
        const bool selection = pageMoved || rested || chip != lastChip || picked != lastPicked || plate != lastPlate || row != lastRow
                               || editing != lastEditing || menuOpen != lastMenu || menuRow != lastMenuRow || onStop != lastOnStop
                               || pickMode != lastPickMode;
        // Surge (a note) and Ping run 400 and 600 ms, only while the page animates.
        float surge = -1.0f, ping = -1.0f;
        if (surging && animating && h.nowMs >= surgeAt && h.nowMs - surgeAt < 400)
            surge = (float) (h.nowMs - surgeAt) / 400.0f;
        else
            surging = false;
        if (pinging && animating && h.nowMs >= pingAt && h.nowMs - pingAt < 600)
            ping = (float) (h.nowMs - pingAt) / 600.0f;
        else
            pinging = false;
        const uint32_t frameNo = (uint32_t) (animMs / 40);
        const bool moving = animating && (frameNo != lastFrame || surge >= 0.0f || ping >= 0.0f);
        const int glint = animating ? glintPose (animMs) : 0;

        bool drew = false;
        // The masthead: logotype, page tag and pips, telemetry.
        if (whole || glint != lastGlint)
            drew |= picture.region<112, 27> (pixels, stride, whole, 0, 0, [&] (Raster& r) { logo (r, glint); });
        if (pageMoved || drone != lastDrone)
            drew |= picture.region<86, 27> (pixels, stride, whole, 112, 0, [&] (Raster& r) { tag (r, drone); });
        if (whole || parameters || telemetryMoved)
            drew |= picture.region<122, 27> (pixels, stride, whole, 198, 0, [&] (Raster& r) { telemetry (r, bpm); });
        switch (page)
        {
            case play:
                if (selection || parameters || drone != lastDrone) // the ENV chip marks a held Drone
                    drew |= picture.region<320, 18> (pixels, stride, whole, 0, 27, [&] (Raster& r) { chips (r); });
                if (selection || parameters || audio || modulated || moving || surge >= 0.0f || ping >= 0.0f || whole)
                    drew |= picture.region<320, chamberH> (pixels, stride, whole, 0, 45, [&] (Raster& r) {
                        chamber (r, h, animating, frameNo, surge, ping);
                    });
                break;
            case steps:
                if (selection || parameters || audio)
                {
                    drew |= picture.region<320, 18> (pixels, stride, whole, 0, 27, [&] (Raster& r) { stepsHeader (r); });
                    drew |= picture.region<320, chamberH> (pixels, stride, whole, 0, 45, [&] (Raster& r) { stepColumns (r); });
                }
                break;
            case keys:
                if (selection || parameters || audio)
                {
                    drew |= picture.region<320, 18> (pixels, stride, whole, 0, 27, [&] (Raster& r) { keysHeader (r); });
                    drew |= picture.region<320, chamberH> (pixels, stride, whole, 0, 45, [&] (Raster& r) { keyPlates (r); });
                }
                break;
            default:
                if (selection || parameters || audio)
                    drew |= picture.region<176, 149> (pixels, stride, whole, 0, 27, [&] (Raster& r) { list (r); });
                if (selection || parameters || audio || (page == mod && (modulated || lfoMoved)))
                    drew |= picture.region<144, 149> (pixels, stride, whole, 176, 27, [&] (Raster& r) { scope (r); });
                break;
        }
        if (selection || parameters || pots || audio || h.shift != lastHost.shift || h.accent != lastHost.accent)
            drew |= picture.region<320, 42> (pixels, stride, whole, 0, 176, [&] (Raster& r) { dock (r, h); });
        lastPage = page, lastChip = chip, lastPicked = picked, lastPlate = plate, lastRow = row, lastEditing = editing;
        lastMenu = menuOpen, lastMenuRow = menuRow, lastOnStop = onStop, lastPickMode = pickMode, lastGlint = glint, lastDrone = drone, lastFrame = frameNo, lastAnimating = animating;
        lastHost = h;
        return drew;
    }

    // A Ping the page pressed: its pulse across the strands.
    void pinged() { pingDue = true; }

private:
    static constexpr int chamberH = 131, dialPoints = 54;
    hdui::Picture picture;
    StepClipboard clipboard;
    Host lastHost {};
    int page = play, chip = 0, picked = 0, plate = 0, row = 0, menuRow = 0;
    bool editing = false, menuOpen = false, droneHeld = false, anim = false, lastAnimating = false, eraseKey = false;
    // STEPS' stop past step 8: the cursor on it, the menu opened from it, what the next Push on a step does.
    enum Pick : int { pickNone, pickCopy, pickPaste };
    bool onStop = false, menuFromStop = false;
    int pickMode = pickNone;
    int lastPage = -1, lastChip = 0, lastPicked = 0, lastPlate = 0, lastRow = 0, lastMenuRow = 0, lastGlint = -1, lastPickMode = 0;
    bool lastEditing = false, lastMenu = false, lastDrone = false, lastOnStop = false;
    uint32_t lastFrame = 0, seenTriggers = 0;
    uint64_t animMs = 0, lastNow = 0, surgeAt = 0, pingAt = 0;
    bool surging = false, pinging = false, pingDue = false;
    float shownLfo = 2.0f;
    struct Shown
    {
        int step = -1;
        uint32_t plates = 0, slots = 0;
        int clock = -1;
        bool drone = false, sounding = false, sequencing = false;
        int meter = -1;
        float bpm = 0.0f, character = -1.0f, f1 = -1.0f;
    } shown;
    float dialCos[dialPoints + 1] {}, dialSin[dialPoints + 1] {};
    Ink vignette[chamberH] {};


    uint32_t knobId (int k) const
    {
        using namespace ParamId;
        switch (page)
        {
            case play: { const uint32_t ids[3] = { spread, character, f1Cutoff }; return ids[k]; }
            case steps: { const uint32_t ids[3] = { stepPitch (picked), stepGate (picked), stepVelocity (picked) }; return ids[k]; }
            case keys: { const uint32_t ids[3] = { stepPitch (plate), character, f1Cutoff }; return ids[k]; }
            default: break;
        }
        const auto& l = sections::lists[page];
        if (row + k >= l.count)
            return hdui::noParam;
        const uint32_t id = l.rows[row + k];
        return id >= pressBase ? hdui::noParam : id;
    }

    // --- Inputs --------------------------------------------------------------------------------------------------------
    // PLAY's audition: the step picked on STEPS in Sequence, C4 otherwise; with Env Mode on Drone, the drone latches.
    void audition (hdui::Edits& out, int playModeNext, int envModeNext) const
    {
        // A held Drone that stays held (no mode moved) sounds the change itself: a note would move it to C4.
        if (droneHeld && playModeNext == (int) live (ParamId::playMode) && envModeNext == (int) live (ParamId::envMode))
            return;
        if (envModeNext == (int) EnvMode::drone && ! droneHeld)
            out.press (pressBase + Press::droneLatch);
        else if (playModeNext == (int) PlayMode::sequence)
            out.press (pressBase + Press::audition + (uint32_t) picked);
        else
            out.press (pressBase + Press::playNote);
    }
    bool inputPlay (hdui::Key key, int amount, bool shift, hdui::Edits& out)
    {
        using hdui::Key;
        if (key == Key::wheel)
        {
            const int next = std::clamp (chip + amount, 0, 3); // MDL, MOD, ENV, then PING
            if (next == chip)
                return false;
            chip = next;
            return true;
        }
        if (key != Key::push)
            return false;
        if (shift || chip == 3) // no Drone held (input() took that): Ping
        {
            out.press (pressBase + Press::ping);
            return true;
        }
        const uint32_t ids[3] = { ParamId::model, ParamId::playMode, ParamId::envMode };
        const Param& p = paramTable[paramIndex (ids[chip])];
        const int count = (int) (p.max - p.min) + 1;
        const float next = (float) (((int) live (ids[chip]) + 1) % count);
        out.set (ids[chip], next);
        audition (out, chip == 1 ? (int) next : (int) live (ParamId::playMode), chip == 2 ? (int) next : (int) live (ParamId::envMode));
        return true;
    }
    bool inputSteps (hdui::Key key, int amount, bool shift, hdui::Edits& out)
    {
        using hdui::Key;
        if (menuOpen)
        {
            if (key == Key::wheel)
            {
                const int next = std::clamp (menuRow + amount, 0, 3);
                if (next == menuRow)
                    return false;
                menuRow = next;
                return true;
            }
            if (key != Key::push)
                return false;
            auto value = [this] (uint32_t id) { return live (id); };
            StepEdits e;
            if (menuFromStop)
            {
                // The stop's menu: Copy and Paste arm the next Push on a step (the cursor is past step 8, so the step
                // comes after); Undo and Close act at once. A row with nothing to do stays open.
                if ((menuRow == 1 && ! clipboard.hasCopy()) || (menuRow == 2 && ! clipboard.canUndo()))
                    return false;
                if (menuRow == 0 || menuRow == 1)
                    pickMode = menuRow == 0 ? pickCopy : pickPaste, onStop = false;
                else if (menuRow == 2)
                    e = clipboard.undo();
            }
            else if (menuRow == 0)
                clipboard.copy (picked, value);
            else if (menuRow == 1)
                e = clipboard.paste (picked, value);
            else if (menuRow == 2)
                e = clipboard.undo();
            for (int i = 0; i < e.count; ++i)
                out.set (e.edit[i].id, e.edit[i].value);
            menuOpen = menuFromStop = false;
            return true;
        }
        if (key == Key::wheel)
        {
            // One detent past step 8 is the stop; back from it lands on step 8 (and further back, on the steps).
            if (onStop)
            {
                if (amount >= 0)
                    return false;
                onStop = false, picked = std::clamp (8 + amount, 0, 7);
                return true;
            }
            if (picked + amount > 7)
            {
                picked = 7, onStop = true;
                return true;
            }
            const int next = std::clamp (picked + amount, 0, 7);
            if (next == picked)
                return false;
            picked = next;
            return true;
        }
        if (key != Key::push)
            return false;
        if (shift)
        {
            onStop = false, pickMode = pickNone;
            menuOpen = true, menuFromStop = false;
            menuRow = clipboard.hasCopy() ? 1 : 0;
            return true;
        }
        if (onStop)
        {
            if (pickMode != pickNone) // the stop reads CANCEL
                pickMode = pickNone;
            else
                menuOpen = menuFromStop = true, menuRow = clipboard.hasCopy() ? 1 : 0;
            return true;
        }
        if (pickMode != pickNone)
        {
            auto value = [this] (uint32_t id) { return live (id); };
            if (pickMode == pickCopy)
                clipboard.copy (picked, value);
            else
            {
                const StepEdits e = clipboard.paste (picked, value);
                for (int i = 0; i < e.count; ++i)
                    out.set (e.edit[i].id, e.edit[i].value);
            }
            pickMode = pickNone;
            return true;
        }
        out.press (pressBase + Press::audition + (uint32_t) picked);
        return true;
    }
    bool inputKeys (hdui::Key key, int amount, bool shift, hdui::Edits& out)
    {
        using hdui::Key;
        if (key == Key::wheel)
        {
            const int next = std::clamp (plate + amount, 0, 7);
            if (next == plate)
                return false;
            plate = next;
            return true;
        }
        if (key != Key::push)
            return false;
        out.press (pressBase + (shift ? Press::clearKeys : Press::plate + (uint32_t) plate));
        return true;
    }
    bool inputSection (hdui::Key key, int amount, bool shift, hdui::Edits& out)
    {
        using hdui::Key;
        const auto& l = sections::lists[page];
        const uint32_t id = l.rows[row];
        if (key == Key::push)
        {
            if (shift)
                return false; // only a held Drone's release (input())
            if (id >= pressBase)
            {
                uint32_t press = id - pressBase;
                if (press == Press::previewPlay && state.clock.load (std::memory_order_relaxed) == (int) ClockShown::preview)
                    press = Press::previewStop;
                out.press (pressBase + press);
                return true;
            }
            editing = ! editing;
            return true;
        }
        if (! editing && key == Key::wheel)
        {
            const int next = std::clamp (row + amount, 0, l.count - 1);
            if (next == row)
                return false;
            row = next;
            return true;
        }
        if (editing && (key == Key::wheel || key == Key::nudge) && id < pressBase)
        {
            const Param& p = paramTable[paramIndex (id)];
            const float delta = p.kind == Kind::continuous ? (p.max - p.min) / (key == Key::nudge ? 16.0f : (shift ? 1024.0f : 128.0f)) : 1.0f;
            const float before = live (id);
            const float next = clampParam (p, before + delta * (float) amount);
            if (next != before)
                out.set (id, next);
            return true;
        }
        return false;
    }


    // --- Masthead -------------------------------------------------------------------------------------------------------

    void logo (const Raster& r, int glint) const
    {
        using namespace ink;
        r.box (0, 0, r.w, r.h, voidDeep);
        logoMark (r, 6, 4, 1, glint);
        r.box (0, 26, r.w, 1, hair);
    }

    void tag (const Raster& r, bool drone) const
    {
        using namespace ink;
        r.box (0, 0, r.w, r.h, voidDeep);
        const Ink fill = drone ? crimson : volt;
        slanted (r, 14, 3, 56, 14, fill);
        const char* name = drone ? "DRONE!" : pageNames[page];
        textCentre (r, 14 + 6 + 28, 4, name, text);
        textCentre (r, 14 + 6 + 28 + 1, 4, name, text);
        for (int i = 0; i < pageCount; ++i) // ten pips
            r.box (16 + i * 5, 20, 4, 2, i == page ? fill : rule);
        r.box (0, 26, r.w, 1, hair);
    }

    void telemetry (const Raster& r, float bpm) const
    {
        using namespace ink;
        r.box (0, 0, r.w, r.h, voidDeep);
        char s[32];
        const int end = r.w - 4;
        if (sequenceMode())
        {
            static const char* const names[] = { "", "STOPPED", "PREVIEW", "HOST SYNC", "RUN OFF", "FREE" };
            const int c = std::clamp (shown.clock, 0, 5);
            if (c == (int) ClockShown::runOff)
                std::snprintf (s, sizeof (s), "%s", names[c]);
            else
                std::snprintf (s, sizeof (s), "%s %02d", names[c], shown.step + 1);
            textRight (r, end, 2, s, c == (int) ClockShown::hostSync || c == (int) ClockShown::preview || c == (int) ClockShown::free ? volt : mercuryDim, 6);
        }
        else
        {
            std::snprintf (s, sizeof (s), "%.0f BPM", (double) bpm);
            textRight (r, end, 2, s, mercuryDim, 6);
        }
        if (shown.drone)
            textRight (r, end, 14, eraseKey ? "ERASE//REL" : "SHF+PSH//REL", crimson, 6);
        else
        {
            std::snprintf (s, sizeof (s), "%s//%s", modelChoices[std::clamp (model(), 0, 7)], playModeChoices[std::clamp (playMode(), 0, 2)]);
            for (char* c = s; *c; ++c)
                *c = (char) std::toupper ((unsigned char) *c);
            textRight (r, end, 14, s, mercury, 6);
        }
        // Output activity: eight segments, following the spring's tail too.
        for (int i = 0; i < 8; ++i)
            r.box (2, 22 - i * 2 - 1, 3, 1, i < shown.meter ? (i >= 6 ? crimson : uv) : rule);
        r.box (0, 26, r.w, 1, hair);
    }

    // --- PLAY -----------------------------------------------------------------------------------------------------------
    void chips (const Raster& r) const
    {
        using namespace ink;
        r.box (0, 0, r.w, r.h, voidDeep);
        const char* tags[3] = { "MDL", "MOD", "ENV" };
        const char* names[3] = { modelChoices[std::clamp (model(), 0, 7)], playModeChoices[std::clamp (playMode(), 0, 2)],
                                 envModeChoices[std::clamp ((int) val (ParamId::envMode), 0, 2)] };
        for (int k = 0; k < 3; ++k)
        {
            const int x = 4 + k * 89, w = 86;
            chamfered (r, x, 1, w, 16, 5, carbonUp, k == chip ? 0 : rule);
            r.text (x + 5, 3, tags[k], k == chip ? volt : muted, 6);
            char s[16];
            std::snprintf (s, sizeof (s), "%s", names[k]);
            for (char* c = s; *c; ++c)
                *c = (char) std::toupper ((unsigned char) *c);
            textBold (r, x + 28, 3, s, white, 6);
            if (k == chip)
                brackets (r, x - 1, 0, w + 2, 18, white);
            if (k == 2 && shown.drone)
                r.box (x + w - 9, 5, 4, 8, crimson);
        }
        const int px = 4 + 3 * 89, pw = 316 - px; // PING: Push sends a pulse through the tank
        chamfered (r, px, 1, pw, 16, 5, carbonUp, chip == 3 ? 0 : rule);
        textBold (r, px + (pw - textWidth ("PING", 6)) / 2, 3, "PING", chip == 3 ? white : crimson, 6);
        if (chip == 3)
            brackets (r, px - 1, 0, pw + 2, 18, white);
    }

    void chamber (const Raster& r, const Host& h, bool animating, uint32_t frameNo, float surge, float ping) const
    {
        using namespace ink;
        for (int y = 0; y < r.h; ++y)
            r.box (0, y, r.w, 1, vignette[y]);
        constexpr int left = 22, right = 298;
        const bool strip = sequenceMode();
        const int top = 20, bottom = strip ? r.h - 27 : r.h - 11;
        // The pitch rails and their calibration.
        for (int x : { left - 2, right + 2 })
        {
            r.box (x, top - 4, 1, bottom - top + 9, rule);
            for (int y = top; y <= bottom; y += 8)
                r.box (x < 160 ? x - 3 : x + 1, y, 3, 1, (y - top) % 32 == 0 ? hair : rule);
        }
        // F1: the stored cutoff (Ultraviolet) and where it is now (white), with a faint sweep down the chamber.
        const float span = (float) (right - left);
        r.text (4, 1, "F1", muted, 6);
        r.box (left, 6, right - left, 1, rule);
        const int stored = left + (int) (val (ParamId::f1Cutoff) * span);
        r.box (stored - 1, 3, 3, 7, uv);
        const bool sounding = shown.sounding && animating; // the modulated places move only while the page animates
        const float nowKnob = std::clamp (shown.f1 / cutoffOctaves, 0.0f, 1.0f);
        const int moved = left + (int) ((sounding ? nowKnob : val (ParamId::f1Cutoff)) * span);
        if (sounding)
            r.box (moved, 2, 1, 9, white);
        for (int y = top; y <= bottom; ++y)
            art::add (r, moved, y, uv, 26);
        // Character's needle on the left flank, Spread's caliper under the strands.
        const float character = sounding ? shown.character : val (ParamId::character);
        const int cy = bottom - (int) (character * (float) (bottom - top));
        for (int i = 0; i < 6; ++i)
            r.dot (left - 11 + i, cy, i == 5 ? volt : white);
        diamond (r, left - 12, cy, 1, white, true);
        const int sx = left + (int) (val (ParamId::spread) * span);
        for (int j = 0; j < 3; ++j)
            r.box (sx - j, bottom + 6 + j, 2 * j + 1, 1, white);
        // The strands.
        art::Look look;
        look.model = model();
        look.spread = val (ParamId::spread);
        look.character = character;
        look.time = (float) frameNo * 0.04f; // the frame's time: a repaint between frames draws the same pose
        look.kinetic = animating;
        look.lit = playMode() == (int) PlayMode::chord ? shown.slots : (shown.sounding ? 0xffu : 0u);
        look.surge = surge, look.ping = ping, look.frame = frameNo;
        art::draw (r, left, right, top, bottom, look);
        registration (r, 8, r.h - (strip ? 22 : 7), hair);
        registration (r, r.w - 9, r.h - (strip ? 22 : 7), hair);
        if (playMode() == (int) PlayMode::chord)
            r.text (left + 4, bottom + 4, "STORED SPREAD", muted, 6);
        if (strip)
            stepStrip (r, 26, r.h - 18);
        (void) h;
    }

    // The eight steps under the strands in Sequence: the playhead in Acid Volt, rests a dash, past Length hatched.
    void stepStrip (const Raster& r, int x0, int y0) const
    {
        using namespace ink;
        const bool running = shown.sequencing;
        for (int s = 0; s < 8; ++s)
        {
            const int x = x0 + s * 34;
            const bool active = s < stepLength();
            const bool head = running && s == shown.step;
            r.box (x, y0, 32, 14, head ? volt : carbon);
            if (! active)
                hatch (r, x, y0, 32, 14, rule);
            const int gate = (int) val (ParamId::stepGate (s));
            gateGlyph (r, x + 8, y0 + 7, gate, head ? text : active ? mercury : muted);
            char n[12];
            std::snprintf (n, sizeof (n), "%d", s + 1);
            r.text (x + 20, y0 + 1, n, head ? text : active ? mercuryDim : muted, 6);
            if (s == picked)
                brackets (r, x - 1, y0 - 1, 34, 16, white, 3);
        }
    }

    // --- STEPS ----------------------------------------------------------------------------------------------------------
    void stepsHeader (const Raster& r) const
    {
        using namespace ink;
        r.box (0, 0, r.w, r.h, voidDeep);
        char s[40];
        slanted (r, 4, 2, 64, 14, white);
        std::snprintf (s, sizeof (s), "EDIT %d", picked + 1);
        textBold (r, 18, 3, s, text, 6);
        if (pickMode != pickNone) // what the next Push on a step does
            textBold (r, 88, 3, pickMode == pickCopy ? "PUSH A STEP TO COPY" : "PUSH A STEP TO PASTE", volt, 6);
        else
        {
            char note[16];
            noteName (stepNote (picked), note, sizeof (note));
            std::snprintf (s, sizeof (s), "%s  %+.1f", note, (double) val (ParamId::stepPitch (picked)));
            textBold (r, 88, 3, s, white, 6);
            const int gate = (int) val (ParamId::stepGate (picked));
            gateGlyph (r, 166, 9, gate, gate == 0 ? muted : gate == 2 ? crimson : white);
            r.text (176, 3, gateChoices[std::clamp (gate, 0, 3)], mercuryDim, 6);
            std::snprintf (s, sizeof (s), "LEN %d", stepLength());
            textRight (r, 250, 3, s, mercury, 6);
        }
        // The stop past step 8: MENU (an Ultraviolet pip while a step is copied), CANCEL while a Push is armed.
        const int tx = 258, tw = 58;
        const char* label = pickMode != pickNone ? "CANCEL" : "MENU";
        chamfered (r, tx, 1, tw, 16, 5, carbonUp, onStop ? 0 : rule);
        textBold (r, tx + (tw - textWidth (label, 6)) / 2 - (pickMode == pickNone && clipboard.hasCopy() ? 3 : 0), 3, label,
                  onStop ? white : mercury, 6);
        if (pickMode == pickNone && clipboard.hasCopy())
            r.box (tx + tw - 9, 5, 4, 8, uv);
        if (onStop)
            brackets (r, tx - 1, 0, tw + 2, 18, white);
    }

    void stepColumns (const Raster& r) const
    {
        using namespace ink;
        r.box (0, 0, r.w, r.h, voidDeep);
        const int length = stepLength();
        constexpr int horizon = 44, reach = 28;
        for (int s = 0; s < 8; ++s)
        {
            const int x = 6 + s * 39, w = 37, mid = x + w / 2;
            const bool active = s < length, head = shown.sequencing && s == shown.step;
            r.box (x, 0, w, r.h - 2, carbon);
            if (! active)
                hatch (r, x, 0, w, r.h - 2, rule);
            // The header: the playhead's place in Acid Volt.
            char n[12];
            std::snprintf (n, sizeof (n), "%02d", s + 1);
            if (head)
                r.box (x, 0, w, 12, volt);
            textCentre (r, mid, 0, n, head ? text : active ? mercury : muted, 6);
            // Pitch: a signed bar from the horizon, Ultraviolet (Acid Volt where the playhead is).
            const float pitch = val (ParamId::stepPitch (s));
            const int bar = (int) std::lround (pitch / stepPitchRange * (float) reach);
            r.box (x + 3, horizon, w - 6, 1, rule);
            const Ink barInk = head ? volt : active ? uv : uvDeep;
            r.box (mid - 5, bar >= 0 ? horizon - bar : horizon + 1, 11, std::abs (bar) + (bar >= 0 ? 0 : 0), barInk);
            r.box (mid - 6, horizon - bar - (bar >= 0 ? 1 : 0), 13, 2, head ? volt : active ? mercury : muted);
            // The gate, the note it sounds, the velocity.
            const int gate = (int) val (ParamId::stepGate (s));
            gateGlyph (r, mid, 84, gate, ! active ? muted : gate == 2 || gate == 3 ? crimson : gate == 0 ? muted : white);
            char note[16];
            if (gate == 0)
                std::snprintf (note, sizeof (note), "-");
            else
                noteName (stepNote (s), note, sizeof (note));
            textCentre (r, mid, 92, note, active ? mercury : muted, 6);
            const int vel = (int) std::lround (val (ParamId::stepVelocity (s)) * 20.0f);
            r.box (x + 4, 126, w - 8, 1, rule);
            for (int j = 0; j < vel; j += 2)
                r.box (mid - 7, 125 - j, 15, 1, active ? mercuryDim : muted);
            if (s == picked) // dim while the cursor is on the stop, Acid Volt while a Push is armed
                brackets (r, x - 1, 0, w + 2, r.h - 1, onStop ? muted : pickMode != pickNone ? volt : white, 6);
        }
        if (menuOpen)
            menu (r);
    }

    void menu (const Raster& r) const
    {
        using namespace ink;
        const int x = 150, y = 18, w = 160, h = 82;
        r.box (x, y, w, h, carbonUp);
        r.frame (x, y, w, h, hair);
        char t[24];
        if (menuFromStop)
            std::snprintf (t, sizeof (t), "STEPS");
        else
            std::snprintf (t, sizeof (t), "STEP %d", picked + 1);
        r.text (x + 8, y + 4, t, muted, 6);
        char items[4][32];
        if (menuFromStop) // the step is pushed after
            std::snprintf (items[0], 32, "Copy a Step"), std::snprintf (items[1], 32, "Paste to a Step");
        else
            std::snprintf (items[0], 32, "Copy Step %d", picked + 1), std::snprintf (items[1], 32, "Paste to Step %d", picked + 1);
        std::snprintf (items[2], 32, clipboard.canUndo() ? "Undo Paste (%d)" : "Undo Paste", clipboard.undoTarget() + 1);
        std::snprintf (items[3], 32, "Close");
        const bool enabled[4] = { true, clipboard.hasCopy(), clipboard.canUndo(), true };
        for (int i = 0; i < 4; ++i)
        {
            const int ry = y + 18 + i * 15;
            if (i == menuRow)
                r.box (x + 4, ry - 1, w - 8, 14, voltDeep), r.box (x + 4, ry - 1, 3, 14, volt);
            r.text (x + 12, ry, items[i], enabled[i] ? (i == menuRow ? white : mercury) : muted, 6);
        }
    }

    // --- KEYS -----------------------------------------------------------------------------------------------------------
    void keysHeader (const Raster& r) const
    {
        using namespace ink;
        r.box (0, 0, r.w, r.h, voidDeep);
        int latched = 0;
        for (int k = 0; k < 8; ++k)
            latched += (shown.plates >> k) & 1u;
        char s[48];
        slanted (r, 4, 2, 64, 14, mercury);
        std::snprintf (s, sizeof (s), "%02d KEYS", latched);
        textBold (r, 18, 3, s, text, 6);
        if (latched == 0)
            r.text (88, 3, "NO KEYS LATCHED", muted, 6);
        else
        {
            int x = 88;
            for (int k = 0; k < 8; ++k)
                if ((shown.plates >> k) & 1u)
                {
                    char note[16];
                    noteName ((float) initRootNote + val (ParamId::stepPitch (k)), note, sizeof (note));
                    r.text (x, 3, note, volt, 6);
                    x += textWidth (note, 6) + 6;
                }
        }
    }

    void keyPlates (const Raster& r) const
    {
        using namespace ink;
        r.box (0, 0, r.w, r.h, voidDeep);
        const int plateH = 108;
        for (int k = 0; k < 8; ++k)
        {
            const int x = 7 + k * 39, w = 35;
            const bool latched = (shown.plates >> k) & 1u;
            // The blade: dark titanium (liquid mercury while latched), a diagonal gleam across it.
            for (int j = 0; j < plateH; ++j)
                r.box (x, 4 + j, w, 1, latched ? (j < plateH / 2 ? mercury : mercuryDim) : (j < plateH / 2 ? titaniumUp : titanium));
            for (int j = 0; j < plateH; ++j)
            {
                const int gx = x + (j * 2 + k * 7) % (w + 40) - 20;
                for (int g = 0; g < 3; ++g)
                    if (gx + g >= x && gx + g < x + w)
                        art::blend (r, gx + g, 4 + j, white, latched ? 70 : 34);
            }
            if (latched) // the crest
                r.box (x, 0, w, 4, volt);
            char n[12], note[16], offset[16];
            std::snprintf (n, sizeof (n), "%02d", k + 1);
            const Ink ink = latched ? text : mercury;
            textCentre (r, x + w / 2, 8, n, latched ? text : muted, 6);
            const float pitch = val (ParamId::stepPitch (k));
            noteName ((float) initRootNote + pitch, note, sizeof (note));
            textCentre (r, x + w / 2, 46, note, ink, 6);
            textCentre (r, x + w / 2 + 1, 46, note, ink, 6);
            std::snprintf (offset, sizeof (offset), "%+.0f", (double) pitch);
            textCentre (r, x + w / 2, 62, offset, latched ? text : mercuryDim, 6);
            if (k == plate)
                brackets (r, x - 2, 0, w + 4, plateH + 6, white, 6);
        }
        char s[64];
        std::snprintf (s, sizeof (s), "K1 TUNES KEY %d = STEP %d PITCH", plate + 1, plate + 1);
        r.text (8, r.h - 15, s, mercuryDim, 6);
        const char* hint = shown.drone ? (eraseKey ? "ERASE REL" : "SHF+PSH REL") : (eraseKey ? "ERASE CLEAR" : "SHF+PSH CLEAR");
        r.text (r.w - 6 - textWidth (hint, 6), r.h - 15, hint, shown.drone ? crimson : muted, 6);
    }

    // --- Section pages ----------------------------------------------------------------------------------------------------
    static constexpr int visibleRows = 8, rowH = 18;
    int firstRow() const
    {
        const auto& l = sections::lists[page];
        return std::clamp (row - 3, 0, std::max (0, l.count - visibleRows));
    }

    void list (const Raster& r) const
    {
        using namespace ink;
        r.box (0, 0, r.w, r.h, voidDeep);
        const auto& l = sections::lists[page];
        const int first = firstRow();
        static const Ink knobInk[3] = { volt, uv, mercury };
        for (int i = first; i < std::min (l.count, first + visibleRows); ++i)
        {
            const int y = 3 + (i - first) * rowH;
            const uint32_t id = l.rows[i];
            const bool focus = i == row;
            if (focus)
                r.box (4, y, 164, rowH - 2, carbonUp), r.box (4, y, 3, rowH - 2, volt);
            for (int k = 0; k < 3; ++k) // which rows K1-K3 turn
                if (knobId (k) == id)
                    r.box (169, y + 3, 2, rowH - 8, knobInk[k]);
            char v[32];
            const char* name;
            if (id >= pressBase)
            {
                const uint32_t press = id - pressBase;
                name = press == Press::ping ? "Ping Tank" : press == Press::reset ? "Reset" : "Preview";
                if (press == Press::previewPlay)
                {
                    const char* what = shown.clock == (int) ClockShown::preview ? "Stop"
                                     : previewable (shown.clock)                    ? "Play"
                                     : ! sequenceMode()                             ? "Seq only"
                                     : val (ParamId::seqSync) >= 0.5f               ? "Own clock"
                                                                                    : "Song runs";
                    std::snprintf (v, sizeof (v), "%s", what);
                }
                else
                    std::snprintf (v, sizeof (v), "%s", press == Press::ping ? "Push" : "Step 1");
                r.text (11, y + 3, name, focus ? white : press == Press::ping ? crimson : mercuryDim, 6);
                textRight (r, 162, y + 3, v, focus ? volt : muted, 6);
                continue;
            }
            name = label (id);
            format (id, v, sizeof (v));
            r.text (11, y + 3, name, focus ? white : mercuryDim, 6);
            const int vw = textWidth (v, 6);
            if (focus && editing)
                r.frame (162 - vw - 3, y, vw + 6, rowH - 2, white);
            textRight (r, 162, y + 3, v, focus ? white : mercury, 6);
        }
        if (l.count > visibleRows)
        {
            const int extent = visibleRows * rowH - 2;
            r.box (173, 3, 1, extent, rule);
            r.box (173, 3 + first * extent / l.count, 1, visibleRows * extent / l.count, mercuryDim);
        }
    }

    // The right column: a picture of the section, corner-ticked.
    void scope (const Raster& r) const
    {
        using namespace ink;
        r.box (0, 0, r.w, r.h, voidDeep);
        constexpr int x0 = 4, y0 = 3, w = 136, h = 143;
        r.box (x0, y0, w, h, carbon);
        for (int cx : { x0, x0 + w - 1 })
            for (int cy : { y0, y0 + h - 1 })
            {
                r.box (std::min (cx, cx + (cx == x0 ? 0 : -5)), cy, 6, 1, hair);
                r.box (cx, std::min (cy, cy + (cy == y0 ? 0 : -5)), 1, 6, hair);
            }
        static const char* const titles[pageCount] = { "", "", "", "RATIOS", "LEVELS", "F1 > F2", "CONTOUR", "LFO", "TANK", "CLOCK" };
        r.text (x0 + 6, y0 + 3, titles[page], muted, 6);
        static constexpr Scope scopes[pageCount] = { Scope::ratios, Scope::ratios, Scope::ratios, Scope::ratios, Scope::levels,
                                                    Scope::filters, Scope::contour, Scope::lfo, Scope::tank, Scope::clock };
        Live live;
        live.sounding = shown.sounding, live.animating = anim, live.sequencing = shown.sequencing, live.step = shown.step;
        drawScope (scopes[page], r, x0, y0, w, h, live);
    }


    // --- The K1-K3 dock -------------------------------------------------------------------------------------------------
    void dock (const Raster& r, const Host& h) const
    {
        using namespace ink;
        r.box (0, 0, r.w, r.h, voidDeep);
        r.box (0, 0, r.w, 1, hair);
        static const Ink arcInk[3] = { volt, uv, mercury };
        for (int k = 0; k < 3; ++k)
        {
            const int x = 3 + k * 106;
            if (k > 0)
                r.box (x - 3, 5, 1, 32, rule);
            const uint32_t id = knobId (k);
            // The knob's name sits in its dial's opening, so the label has the column's width.
            const char tagText[3] = { 'K', (char) ('1' + k), 0 };
            if (id == hdui::noParam)
            {
                dial (r, x + 17, 22, 0.0f, 0.0f, rule, -1, false, false);
                r.text (x + 10, 30, tagText, rule, 6);
                r.text (x + 36, 3, "-", muted, 6);
                continue;
            }
            const Param& p = paramTable[paramIndex (id)];
            const float unit = (val (id) - p.min) / (p.max - p.min);
            const float origin = p.min < 0.0f && p.max > 0.0f ? 0.5f : 0.0f;
            const bool picked = h.pot[k] < 0 || h.engaged[k];
            dial (r, x + 17, 22, unit, origin, arcInk[k], h.pot[k], picked, true);
            r.text (x + 10, 30, tagText, muted, 6);
            r.text (x + 36, 3, dockLabel (id), mercury, 6);
            char v[32];
            format (id, v, sizeof (v), false);
            v[11] = 0;
            textBold (r, x + 36, 17, v, white, 6);
            // The pickup track: the value, and an unpicked pot's hollow diamond with the way to turn.
            const int tx = x + 36, tw = 58, ty = 35;
            r.box (tx, ty, tw, 1, rule);
            const int at = tx + (int) (unit * (float) (tw - 1));
            r.box (at, ty - 1, 1, 3, white);
            if (! picked)
            {
                const int pot = tx + std::clamp ((int) h.pot[k], 0, 127) * (tw - 1) / 127;
                diamond (r, pot, ty, 2, volt, false);
                const bool up = pot < at;
                for (int j = 0; j < 4; ++j) // the way to turn
                    r.box (up ? tx + tw + 1 + j : tx + tw + 4 - j, ty - 3 + j, 1, 7 - 2 * j, volt);
            }
        }
        if (h.shift) // what Shift+Push does here (D3); hdslaveOS keeps it for Back, so there the way in without it
        {
            const char* what = shown.drone ? (eraseKey ? "ERASE: RELEASE DRONE" : "SHIFT+PUSH: RELEASE DRONE")
                             : page == play ? (eraseKey ? "PING: TURN PAST ENV, THEN PUSH" : "SHIFT+PUSH: PING TANK")
                             : page == steps ? (eraseKey ? "COPY / PASTE / UNDO: TURN PAST STEP 8" : "SHIFT+PUSH: COPY / PASTE / UNDO")
                             : page == keys ? (eraseKey ? "ERASE: CLEAR KEYS" : "SHIFT+PUSH: CLEAR KEYS") : "";
            if (*what)
            {
                r.box (4, 24, r.w - 8, 16, carbonUp);
                r.text (10, 26, what, shown.drone ? crimson : volt, 6);
            }
        }
    }

    // A watch-bezel arc dial: 270 degrees, ticks, the value's arc from its origin, a needle and its pin; an unpicked
    // pot's hollow Acid Volt diamond on the rim.
    void dial (const Raster& r, int cx, int cy, float unit, float origin, Ink arc, int pot, bool picked, bool live) const
    {
        using namespace ink;
        for (int i = 0; i <= dialPoints; ++i)
        {
            const float c = dialCos[i], s = dialSin[i];
            // The bezel, lit from above.
            const Ink bezel = s < -0.5f ? mercury : s < 0.2f ? mercuryDim : hair;
            r.dot (cx + (int) std::lround (c * 15.0f), cy + (int) std::lround (s * 15.0f), bezel);
            r.dot (cx + (int) std::lround (c * 12.0f), cy + (int) std::lround (s * 12.0f), rule);
            if (i % 6 == 0)
                r.dot (cx + (int) std::lround (c * 17.0f), cy + (int) std::lround (s * 17.0f), muted);
        }
        if (! live)
            return;
        const int from = (int) std::lround (std::min (unit, origin) * (float) dialPoints), to = (int) std::lround (std::max (unit, origin) * (float) dialPoints);
        for (int i = from; i <= to; ++i)
            for (float radius : { 11.0f, 12.0f, 13.0f })
                r.dot (cx + (int) std::lround (dialCos[i] * radius), cy + (int) std::lround (dialSin[i] * radius), arc);
        const int at = std::clamp ((int) std::lround (unit * (float) dialPoints), 0, dialPoints);
        line (r, cx, cy, cx + (int) std::lround (dialCos[at] * 9.0f), cy + (int) std::lround (dialSin[at] * 9.0f), white);
        r.box (cx - 1, cy - 1, 3, 3, white);
        r.dot (cx, cy, picked ? volt : white);
        if (! picked && pot >= 0)
        {
            const int p = std::clamp (pot * dialPoints / 127, 0, dialPoints);
            diamond (r, cx + (int) std::lround (dialCos[p] * 13.0f), cy + (int) std::lround (dialSin[p] * 13.0f), 2, volt, false);
        }
    }
};
#endif
} // namespace echelon
