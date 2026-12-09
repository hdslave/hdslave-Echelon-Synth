// Small DSP building blocks for Echelon's engine. Everything the per-sample and per-tick paths call is here, written
// with plain multiplies and adds: no libm call runs at audio rate, because the SP-16's toolchain libm is soft-float
// (slow) and libm results may differ between the MPC and the SP-16. Coefficients that depend only on a knob use exact
// std::exp in the engine, when the knob moves.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

namespace echelon::dsp
{
// sin (2 pi t) for t in [0, 1): odd polynomial on a quarter turn (error under 4e-6).
inline float sinTurns (float t)
{
    float x = t < 0.5f ? t : t - 1.0f; // [-0.5, 0.5)
    if (x > 0.25f)
        x = 0.5f - x;
    else if (x < -0.25f)
        x = -0.5f - x;
    const float z = x * 6.2831853f, z2 = z * z;
    return z * (1.0f + z2 * (-1.6666667e-1f + z2 * (8.3333333e-3f + z2 * (-1.9841270e-4f + z2 * 2.7557319e-6f))));
}
inline float cosTurns (float t)
{
    t += 0.25f;
    if (t >= 1.0f)
        t -= 1.0f;
    return sinTurns (t);
}
// The fractional part of a value in (-16, 16), without libm (floorf is a library call on ARMv7).
inline float wrapTurns (float t)
{
    t += 16.0f;
    return t - (float) (int) t;
}

// 2^x for x in about [-60, 60] (relative error under 2e-7).
inline float exp2 (float x)
{
    if (x < -60.0f) x = -60.0f;
    if (x > 60.0f) x = 60.0f;
    const int whole = (int) (x + 64.0f) - 64; // floor
    const float f = x - (float) whole;
    const float m = 1.0f + f * (0.69314718f + f * (0.24022650f + f * (5.5504109e-2f + f * (9.6181291e-3f + f * (1.3333558e-3f + f * 1.5403530e-4f)))));
    uint32_t bits;
    std::memcpy (&bits, &m, 4);
    bits += (uint32_t) whole << 23;
    float out;
    std::memcpy (&out, &bits, 4);
    return out;
}

// tan (pi f / rate) for f up to 0.45 of the rate: the filters' prewarp.
inline float prewarp (float hz, float rate)
{
    const float u = hz / (2.0f * rate); // turns, at most 0.225
    return sinTurns (u) / cosTurns (u);
}

// A soft clip: tanh's (3, 2) Pade form, reaching +-1 at +-3 and held there. Its slope is at most 1, so it never adds
// gain to a loop.
inline float softClip (float x)
{
    if (x > 3.0f) x = 3.0f;
    if (x < -3.0f) x = -3.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

// The wavefolder: a triangle of period 4 (identity on [-1, 1], folding back beyond), and its antiderivative, for
// first-order antiderivative anti-aliasing. Valid for u in about (-9, 7).
struct Fold
{
    float tri, integral;
};
inline Fold fold (float u)
{
    float w = u + 9.0f; // positive, so (int) floors
    w -= 4.0f * (float) (int) (w * 0.25f); // [0, 4)
    if (w < 2.0f)
    {
        const float v = w - 1.0f;
        return { v, 0.5f * v * v };
    }
    const float v = w - 3.0f;
    return { -v, 1.0f - 0.5f * v * v };
}

// A 32-bit integer hash (lowbias32), for random values that depend only on a count.
inline uint32_t hash (uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
inline float hashBipolar (uint32_t x) { return (float) (int32_t) hash (x) * 4.6566129e-10f; }

struct Noise
{
    uint32_t state = 0x9e3779b9u;
    float next() // white, [-1, 1)
    {
        state = state * 1664525u + 1013904223u;
        return (float) (int32_t) state * 4.6566129e-10f;
    }
};

// A 12 dB/octave state-variable filter (trapezoidal, Zavalishin's form). Coefficients are set per control tick.
struct Svf
{
    float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f, k = 2.0f;
    float g = 0.0f, sat = 0.0f; // sat: how fast the damping grows with the band pass's square (0: a linear filter)
    float ic1 = 0.0f, ic2 = 0.0f;
    void set (float gain, float damping)
    {
        g = gain;
        k = damping;
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    // Low pass and high pass of one input.
    inline void run (float x, float& low, float& high)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        low = v2;
        high = x - k * v1 - v2;
    }
    // The same with saturation: the damping is k + sat * bp^2, worked out each sample from the band pass that the last
    // sample's coefficients predict (one sample late, the oscillation's pitch would drift up to a semitone at high
    // cutoffs). Loud signals near the cutoff are held back, and where k is below zero the filter holds a steady tone
    // at its cutoff, of amplitude about sqrt (-4 k / (3 sat)) at any cutoff.
    inline void runSaturating (float x, float& low, float& high)
    {
        const float v3 = x - ic2;
        const float bp = a1 * (ic1 + g * v3);
        const float damping = k + sat * bp * bp;
        a1 = 1.0f / (1.0f + g * (g + damping));
        a2 = g * a1;
        a3 = g * a2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        low = v2;
        high = x - damping * v1 - v2;
    }
    // A filter set to sustain itself (k below zero) that holds nothing yet gets a tiny, fixed push: its tone starts
    // from silence, the same way every time.
    void seed()
    {
        if (k < 0.0f && std::fabs (ic1) < seedLevel && std::fabs (ic2) < seedLevel)
            ic1 = seedLevel;
    }
    static constexpr float seedLevel = 1.0e-5f;
    void clear() { ic1 = ic2 = 0.0f; }
};
// The highest gain an Svf with this damping gives (its resonant peak), low pass or high pass.
inline float svfPeak (float k)
{
    if (k >= 1.41421356f)
        return 1.0f;
    float s = 1.0f - 0.25f * k * k;
    // sqrt by two Newton steps from a close start: only a bound is needed, and it must be no smaller than the truth.
    float r = 0.5f * (1.0f + s);
    r = 0.5f * (r + s / r);
    r = 0.5f * (r + s / r);
    return 1.0f / (k * r) * 1.001f;
}
} // namespace echelon::dsp
