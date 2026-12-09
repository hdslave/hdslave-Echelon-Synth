// hdslave Echelon: the eight strands, drawn by both pages (the MPC's PLAY chamber and the SP-16's PERFORM surface).
// One continuous stroke a slot, top to bottom between two rails:
//   - Spread sets where the eight endpoints sit (both ends alike): the slots' pitch ratios in octaves as the engine
//     tunes them (harmonics on Organ and Strings, one interval between neighbours on the other six), centred, with a
//     hairline gap at least, so all eight can always be counted. Moving Spread right widens every gap.
//   - Character bends the strands between their fixed endpoints, as the model's Character function shapes the sound
//     (decision D6, "Follow the folder", 2026-12-09): on Organ, Strings, Drone and Reed the bends are the engine's
//     fold gain (1 + 6 x Character) applied to a half sine, so none at Fold 0, then one crest, two, three and more as
//     Fold rises, each of the four with its own shape; Metal ripples with FM Depth, Chiptune steps with PWM Depth,
//     Grain draws three bursts and their echoes, Noise a comb of jagged peaks.
//   - While the page animates (decision D5, "Kinetic while playing", 2026-12-09) the folds travel, light pulses run
//     along the sounding strands at their ratios' speeds, a note sends a surge down all eight and Ping a pulse across.
// No libm in the loops (the SP-16's is soft-float): a polynomial sine and integer blending, as tests/strands.cpp.
#pragma once

#include "page.h"

#include <cstdint>
#include <cstring>

namespace echelon::art
{
using hdui::Ink;

// sin (2 pi t) for any t, to about 1e-3: enough for a pixel.
inline float sinTurns (float t)
{
    t -= (float) (int) t;
    if (t < 0.0f)
        t += 1.0f;
    const float x = t < 0.25f ? t : t < 0.75f ? 0.5f - t : t - 1.0f;
    const float x2 = x * x;
    return x * (6.28318531f + x2 * (-41.3417022f + x2 * (81.6052492f - x2 * 76.7058597f)));
}
inline float fracOf (float t)
{
    t -= (float) (int) t;
    return t < 0.0f ? t + 1.0f : t;
}
// A triangle fold into [-1, 1] (x = 1 turns back down, x = 3 back up...), rounded at its crests.
inline float triFold (float x)
{
    const float v = fracOf (0.25f * x + 0.25f);
    const float tri = v < 0.5f ? 4.0f * v - 1.0f : 3.0f - 4.0f * v;
    return tri * (1.5f - 0.5f * tri * tri);
}

// Adds colour c at weight a (0-256) to a pixel, each channel saturating.
inline void add (const hdui::Raster& r, int x, int y, Ink c, uint32_t a)
{
    if ((unsigned) x >= (unsigned) r.w || (unsigned) y >= (unsigned) r.h || a == 0)
        return;
    Ink& p = r.px[y * r.w + x];
    uint32_t red = (p >> 16 & 0xff) + ((c >> 16 & 0xff) * a >> 8), green = (p >> 8 & 0xff) + ((c >> 8 & 0xff) * a >> 8),
             blue = (p & 0xff) + ((c & 0xff) * a >> 8);
    red = red > 255 ? 255 : red, green = green > 255 ? 255 : green, blue = blue > 255 ? 255 : blue;
    p = 0xff000000u | red << 16 | green << 8 | blue;
}
// Colour c at weight a (0-256) over a pixel.
// log2 to within about 0.005 for the scopes' curves, from the float's exponent and a parabola over its mantissa: no
// libm call (soft-float in the SP-16's toolchain).
inline float log2Fast (float x)
{
    uint32_t bits;
    std::memcpy (&bits, &x, sizeof (bits));
    const float exponent = (float) ((int) ((bits >> 23) & 255u) - 128);
    bits = (bits & 0x007fffffu) | 0x3f800000u; // the mantissa, 1 to 2
    float m;
    std::memcpy (&m, &bits, sizeof (m));
    return exponent + (-0.34484843f * m + 2.02466578f) * m - 0.67487759f;
}

inline void blend (const hdui::Raster& r, int x, int y, Ink c, uint32_t a)
{
    if ((unsigned) x >= (unsigned) r.w || (unsigned) y >= (unsigned) r.h || a == 0)
        return;
    Ink& p = r.px[y * r.w + x];
    const uint32_t b = 256 - a;
    const uint32_t red = ((p >> 16 & 0xff) * b + (c >> 16 & 0xff) * a) >> 8, green = ((p >> 8 & 0xff) * b + (c >> 8 & 0xff) * a) >> 8,
                   blue = ((p & 0xff) * b + (c & 0xff) * a) >> 8;
    p = 0xff000000u | red << 16 | green << 8 | blue;
}
inline Ink scaled (Ink c, uint32_t a) // a of 256
{
    return 0xff000000u | ((c >> 16 & 0xff) * a >> 8) << 16 | ((c >> 8 & 0xff) * a >> 8) << 8 | ((c & 0xff) * a >> 8);
}

// The strands' prism hues, slot 1 to 8 (only the strands use them).
inline constexpr Ink hues[8] = { 0xffff3d8b, 0xffff8a3d, 0xffffe03d, 0xff9dff3d, 0xff3dffb0, 0xff3dc8ff, 0xff5a6bff, 0xffc05aff };

// Where the eight endpoints sit across `width` pixels (0 = the left rail), from Spread as the engine tunes the slots
// (engine.h, applyControl): on Organ and Strings 30 cents of beating up to 15 %, then the harmonics 1-8; on the other
// six one interval a neighbour, unison to an octave. The widest spread of each family fills the width.
inline void endpoints (int model, float spread, float width, float out[8])
{
    spread = spread < 0.0f ? 0.0f : spread > 1.0f ? 1.0f : spread;
    static constexpr float harmonicOctaves[8] = { 0.0f, 1.0f, 1.5849625f, 2.0f, 2.3219281f, 2.5849625f, 2.8073549f, 3.0f };
    const bool interval = model != 0 && model != 1;
    float octaves[8];
    for (int s = 0; s < 8; ++s)
    {
        if (interval)
            octaves[s] = (float) s * spread; // spreadIntervalSemitones = 12: an octave a neighbour at full
        else
        {
            const float beat = ((float) s - 3.5f) / 3.5f * (30.0f / 1200.0f);
            octaves[s] = spread <= 0.15f ? beat * (spread / 0.15f) : beat + (harmonicOctaves[s] - beat) * ((spread - 0.15f) / 0.85f);
        }
    }
    const float full = interval ? 7.0f : 3.0f, gap = 3.0f;
    const float usable = 0.92f * width - 7.0f * gap;
    for (int s = 0; s < 8; ++s)
        out[s] = (float) s * gap + usable * (octaves[s] - octaves[0]) / full;
    const float offset = 0.5f * (width - out[7]);
    for (int s = 0; s < 8; ++s)
        out[s] += offset;
}

struct Look
{
    int model = 0;            // the Model choice, 0-7
    float spread = 0.0f;      // the stored Spread (the endpoints)
    float character = 0.0f;   // Character as it plays (the bends)
    float time = 0.0f;        // seconds of animation (stands still while the page rests)
    uint32_t lit = 0;         // the slots sounding, a bit each
    bool kinetic = false;     // the page animates: the folds travel and the pulses run
    float surge = -1.0f;      // a note's surge down the strands: 0 to 1 while it runs, otherwise negative
    float ping = -1.0f;       // Ping's pulse across: 0 to 1 while it runs, otherwise negative
    uint32_t frame = 0;       // the animation's frame (Noise's jitter)
};

// Displacement of strand s at v (0 top, 1 bottom) in [-1.2, 1.2], before the Character ramp.
inline float bend (const Look& look, int s, float v, int row)
{
    const float c = look.character, g = 1.0f + 6.0f * c; // the engine's fold gain
    const float t = look.time;
    const float u = sinTurns (0.5f * v);               // a half sine: 0 at both ends
    const float ratio = 1.0f + 0.13f * (float) s;
    const float travel = 1.0f + 0.12f * sinTurns (1.3f * v - 0.25f * ratio * t);
    switch (look.model)
    {
        case 0: return triFold (g * u * travel);                                                    // Organ
        case 1: return triFold (g * u * travel * (1.0f + 0.35f * sinTurns (v)));                     // Strings: skewed
        case 2:                                                                                     // Drone: round, braided
            return sinTurns (0.25f * g * u * travel) + 0.14f * u * sinTurns (2.0f * v + 0.125f * (float) s + 0.1f * t);
        case 3: return ((s & 1) ? -0.85f : 0.85f) * triFold (g * u * travel);                         // Reed: pairs
        case 4: return u * sinTurns (v * (1.5f + 6.0f * c) - 0.3f * t * ratio) * (0.5f + 0.5f * c);  // Metal: FM ripples
        case 5:                                                                                     // Chiptune: steps
        {
            const float duty = 0.5f + 0.42f * c * sinTurns (0.5f * t * 0.25f + 0.125f * (float) s);
            return 0.7f * u * (fracOf (3.0f * v + 0.1f * t) < duty ? 1.0f : -1.0f);
        }
        case 6:                                                                                     // Grain: bursts, echoes
        {
            float sum = 0.0f;
            for (int k = 0; k < 3; ++k)
            {
                const float at = 0.25f * (float) (k + 1) + 0.04f * sinTurns (0.3f * t + (float) k / 3.0f + 0.1f * (float) s);
                for (int echo = 0; echo < 2; ++echo)
                {
                    const float d = (v - at - 0.07f * c * (float) echo) * 12.0f;
                    const float b = d > -1.0f && d < 1.0f ? (1.0f - d * d) * (1.0f - d * d) : 0.0f;
                    sum += (echo ? 0.45f : 1.0f) * b;
                }
            }
            return sum * sinTurns (14.0f * v + t);
        }
        default:                                                                                    // Noise: a jagged comb
        {
            uint32_t h = (uint32_t) row * 0x9E3779B1u ^ (uint32_t) s * 0x85EBCA77u ^ (look.kinetic ? look.frame * 0xC2B2AE3Du : 0u);
            h ^= h >> 15, h *= 0x2C1B3C6Du, h ^= h >> 12;
            const float jitter = (float) (h & 0xffff) / 32768.0f - 1.0f;
            return u * (0.55f * sinTurns (v * (3.0f + 9.0f * c) + 0.5f * t) + 0.35f * jitter);
        }
    }
}

// Draws the strands into r between the rails (left, right: canvas columns) from row top to row bottom. Endpoint ticks
// go two rows outside both ends; nothing is drawn outside the rails.
inline void draw (const hdui::Raster& r, int left, int right, int top, int bottom, const Look& look)
{
    const float width = (float) (right - left);
    float ends[8];
    endpoints (look.model, look.spread, width, ends);
    // The bends' reach: none at Character 0, all of it from 12 %.
    const float ramp = look.character >= 0.12f ? 1.0f : look.character / 0.12f;
    const float reach = 0.24f * width * ramp;
    const float span = (float) (bottom - top);
    const float lo = (float) left + 1.0f, hi = (float) right - 1.0f;
    for (int s = 0; s < 8; ++s)
    {
        const bool lit = (look.lit >> s) & 1u;
        const Ink colour = lit ? hues[s] : scaled (hues[s], 140);
        const float base = (float) left + ends[s];
        const float ratio = look.model == 0 || look.model == 1 ? (float) (s + 1) : 1.0f + 0.13f * (float) s;
        float prev = base;
        for (int y = top; y <= bottom; ++y)
        {
            const float v = (float) (y - top) / span;
            float x = base - (reach > 0.0f ? reach * bend (look, s, v, y) : 0.0f);
            x = x < lo ? lo : x > hi ? hi : x;
            if (y == top)
                prev = x;
            // From the last row's x to this one's: whole in the middle, anti-aliased at the ends.
            const float a = prev < x ? prev : x, b = prev < x ? x : prev;
            const int ia = (int) a, ib = (int) b;
            const uint32_t fa = (uint32_t) ((a - (float) ia) * 256.0f), fb = (uint32_t) ((b - (float) ib) * 256.0f);
            add (r, ia, y, colour, 256 - fa);
            for (int xi = ia + 1; xi <= ib; ++xi)
                add (r, xi, y, colour, 256);
            add (r, ib + 1, y, colour, fb);
            if (lit) // a halo two and three pixels out
            {
                add (r, ia - 1, y, colour, 64), add (r, ib + 2, y, colour, 64);
                add (r, ia - 2, y, colour, 24), add (r, ib + 3, y, colour, 24);
            }
            prev = x;
            if (look.kinetic && lit) // three light pulses at the slot's ratio
                for (int k = 0; k < 3; ++k)
                {
                    const float p = fracOf (0.09f * ratio * look.time + (float) k / 3.0f);
                    const float d = v - p;
                    if (d > -0.025f && d < 0.025f)
                    {
                        const uint32_t w = (uint32_t) ((0.025f - (d < 0.0f ? -d : d)) * 9000.0f);
                        for (int xi = ia - 1; xi <= ib + 2; ++xi)
                            add (r, xi, y, 0xffffffff, w);
                    }
                }
            if (look.surge >= 0.0f) // the note's surge, Acid Volt
            {
                const float d = v - look.surge;
                if (d > -0.05f && d < 0.0f)
                    for (int xi = ia - 2; xi <= ib + 3; ++xi)
                        add (r, xi, y, 0xffd6ff1f, (uint32_t) ((0.05f + d) * 4000.0f));
            }
        }
        // The endpoint ticks, both ends: always all eight.
        const int tick = (int) (base + 0.5f);
        for (int dx = -1; dx <= 1; ++dx)
        {
            r.dot (tick + dx, top - 3, 0xffd6ff1f), r.dot (tick + dx, bottom + 3, 0xffd6ff1f);
        }
        r.dot (tick, top - 2, 0xffd6ff1f), r.dot (tick, bottom + 2, 0xffd6ff1f);
    }
    if (look.ping >= 0.0f) // Ping's coil: left to right and back, fading
    {
        const float there = look.ping < 0.5f ? 2.0f * look.ping : 2.0f - 2.0f * look.ping;
        const int cx = left + (int) (there * width);
        const uint32_t a = (uint32_t) ((1.0f - look.ping) * 220.0f);
        for (int y = top; y <= bottom; ++y)
        {
            const int phase = (y - top) % 8;
            const int dx = phase < 4 ? phase - 2 : 6 - phase;
            add (r, cx + dx, y, 0xffffffff, a), add (r, cx + dx + 1, y, 0xffffffff, a / 2);
        }
    }
}
} // namespace echelon::art
