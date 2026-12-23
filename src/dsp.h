// Small DSP building blocks for Echelon's engine. Everything the per-sample and per-tick paths call is here, written
// with plain multiplies and adds: no libm call runs at audio rate, because the SP-16's toolchain libm is soft-float
// (slow) and libm results may differ between the MPC and the SP-16. Coefficients that depend only on a knob use exact
// std::exp in the engine, when the knob moves.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

// The SP-16's ARMv7 build runs the folders' steps and corners, and the spring's dispersion, several at a time with
// NEON (neon:: below, and the engine's). -DECHELON_NO_NEON builds it without, and -DECHELON_NEON_FALLBACK with NEON
// but on the paths for an FPSCR NEON does not match, for make sp16-test to compare.
#if defined(__arm__) && defined(__ARM_NEON) && ! defined(__aarch64__) && ! defined(ECHELON_NO_NEON)
#define ECHELON_NEON32 1
#include <arm_neon.h>
#endif
// The SP-16's NEON build always inlines what the folders call at every step (ECHELON_NEON32_INLINE): its translation
// unit is at GCC's inline growth limit, which left one model's out of line. The MPC build keeps GCC's choices.
// Code added since 0.4.7 that runs only when its feature is on: kept out of line, and calling nothing GCC would
// inline. This one translation unit sits at GCC's inline-unit-growth limit, where whatever is inlined takes budget
// from other calls: 0.4.8's filter code inlined (and dsp::exp2 and prewarp inlined into it) moved which calls GCC
// inlined elsewhere, dsp::exp2 in the cutoffs among them, and with -ffp-contract=fast the bits of 0.4.7's sound.
#define ECHELON_APART __attribute__ ((noinline))

#if ECHELON_NEON32
#define ECHELON_NEON32_INLINE __attribute__ ((always_inline))
#else
#define ECHELON_NEON32_INLINE
#endif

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

// The folder's wave alone, with no branch: the same value as fold (u).tri (w is a multiple of 2^-22 under 4, so both
// subtractions are exact), but the sign of a zero.
inline float foldTri (float u)
{
    float w = u + 9.0f;
    w -= 4.0f * (float) (int) (w * 0.25f); // [0, 4)
    const float a = w - 2.0f;
    return 1.0f - (a < 0.0f ? -a : a);
}

// asin (x) in turns, for x in [0, 1], with no libm call (the SP-16's libm is soft-float): Cephes's single-precision
// asinf (its error about 2.5e-7 of the value), over 2 pi.
inline float asinTurns (float x)
{
    const bool high = x > 0.5f;
    const float z = high ? 0.5f * (1.0f - x) : x * x, r = high ? std::sqrt (z) : x;
    float a = ((((4.2163199048e-2f * z + 2.4181311049e-2f) * z + 4.5470025998e-2f) * z + 7.4953002686e-2f) * z + 1.6666752422e-1f) * z * r + r;
    if (high)
        a = 1.5707963f - (a + a);
    return a * 0.15915494f;
}

// Six-point band-limiting residuals, for a step or a corner d samples away (d in (-3, 3); 0 outside). The kernel is the
// cubic B-spline sharpened by the three taps -1/6, 4/3, -1/6 a sample apart: its second moment is then 0, so it passes
// what lies well under the rate as it is (a B-spline alone takes 5 % off a tenth of the rate) and, like the B-spline,
// takes out what lies near any multiple of the rate. blep6 is what smoothing adds where the wave steps up by 1 (-1/2
// just after the step, +1/2 just before), blamp6 where its slope turns by 1 a sample, blamp6Curve and blamp6Jerk where
// its second or third derivative turns by 1 a sample^2 or a sample^3. Exact piecewise polynomials, from integrating
// the kernel once to four times; over |d| in [2, 3) each is a power of 3 - |d|.
inline float blep6 (float d)
{
    const float a = d < 0.0f ? -d : d;
    float r;
    if (a < 1.0f)
        r = -0.5f + a * (5.0f / 6.0f + a * a * (-0.5f + a * (7.0f / 36.0f)));
    else if (a < 2.0f)
        r = -37.0f / 48.0f + a * (23.0f / 12.0f + a * (-13.0f / 8.0f + a * (7.0f / 12.0f + a * (-11.0f / 144.0f))));
    else
    {
        const float t = 3.0f - a, t2 = t * t;
        r = t2 * t2 * (1.0f / 144.0f);
    }
    return d < 0.0f ? -r : r;
}
inline float blamp6 (float d)
{
    const float a = d < 0.0f ? -d : d;
    if (a < 1.0f)
        return 17.0f / 120.0f + a * (-0.5f + a * (5.0f / 12.0f + a * a * (-1.0f / 8.0f + a * (7.0f / 180.0f))));
    if (a < 2.0f)
        return 47.0f / 240.0f
               + a * (-37.0f / 48.0f + a * (23.0f / 24.0f + a * (-13.0f / 24.0f + a * (7.0f / 48.0f + a * (-11.0f / 720.0f)))));
    const float t = 3.0f - a, t2 = t * t;
    return t2 * t2 * t * (-1.0f / 720.0f);
}
inline float blamp6Curve (float d)
{
    const float a = d < 0.0f ? -d : d;
    float r;
    if (a < 1.0f)
        r = a * (17.0f / 120.0f + a * (-0.25f + a * (5.0f / 36.0f + a * a * (-1.0f / 40.0f + a * (7.0f / 1080.0f)))));
    else if (a < 2.0f)
        r = -13.0f / 1440.0f
            + a * (47.0f / 240.0f
                   + a * (-37.0f / 96.0f + a * (23.0f / 72.0f + a * (-13.0f / 96.0f + a * (7.0f / 240.0f + a * (-11.0f / 4320.0f))))));
    else
    {
        const float t = 3.0f - a, t2 = t * t;
        r = t2 * t2 * t2 * (1.0f / 4320.0f);
    }
    return d < 0.0f ? -r : r;
}
inline float blamp6Jerk (float d)
{
    const float a = d < 0.0f ? -d : d;
    if (a < 1.0f)
        return -23.0f / 1008.0f
               + a * a * (17.0f / 240.0f + a * (-1.0f / 12.0f + a * (5.0f / 144.0f + a * a * (-1.0f / 240.0f + a * (1.0f / 1080.0f)))));
    if (a < 2.0f)
        return -31.0f / 1440.0f
               + a * (-13.0f / 1440.0f
                      + a * (47.0f / 480.0f
                             + a * (-37.0f / 288.0f
                                    + a * (23.0f / 288.0f + a * (-13.0f / 480.0f + a * (7.0f / 1440.0f + a * (-11.0f / 30240.0f)))))));
    const float t = 3.0f - a, t2 = t * t;
    return t2 * t2 * t2 * t * (-1.0f / 30240.0f);
}

// The same residuals at the six steps around a corner or step that lies y in [0, 1) before a step: at d = y - 3,
// y - 2, ..., y + 2 in turn, so each is on a known piece and needs no branch (out[0] is 0 at y = 0, where d is -3).
// The odd ones (blep6, blamp6Curve) are negated before the corner, as alone.
inline void blep6Six (float y, float* out)
{
    const float u = 1.0f - y;
    auto inner = [] (float a) { return -0.5f + a * (5.0f / 6.0f + a * a * (-0.5f + a * (7.0f / 36.0f))); };
    auto middle = [] (float a) { return -37.0f / 48.0f + a * (23.0f / 12.0f + a * (-13.0f / 8.0f + a * (7.0f / 12.0f + a * (-11.0f / 144.0f)))); };
    auto outer = [] (float t) { const float t2 = t * t; return t2 * t2 * (1.0f / 144.0f); };
    out[0] = -outer (y), out[1] = -middle (1.0f + u), out[2] = -inner (u);
    out[3] = inner (y), out[4] = middle (1.0f + y), out[5] = outer (u);
}
inline void blamp6Six (float y, float* out)
{
    const float u = 1.0f - y;
    auto inner = [] (float a) { return 17.0f / 120.0f + a * (-0.5f + a * (5.0f / 12.0f + a * a * (-1.0f / 8.0f + a * (7.0f / 180.0f)))); };
    auto middle = [] (float a) {
        return 47.0f / 240.0f + a * (-37.0f / 48.0f + a * (23.0f / 24.0f + a * (-13.0f / 24.0f + a * (7.0f / 48.0f + a * (-11.0f / 720.0f)))));
    };
    auto outer = [] (float t) { const float t2 = t * t; return t2 * t2 * t * (-1.0f / 720.0f); };
    out[0] = outer (y), out[1] = middle (1.0f + u), out[2] = inner (u);
    out[3] = inner (y), out[4] = middle (1.0f + y), out[5] = outer (u);
}
inline void blamp6CurveSix (float y, float* out)
{
    const float u = 1.0f - y;
    auto inner = [] (float a) { return a * (17.0f / 120.0f + a * (-0.25f + a * (5.0f / 36.0f + a * a * (-1.0f / 40.0f + a * (7.0f / 1080.0f))))); };
    auto middle = [] (float a) {
        return -13.0f / 1440.0f
               + a * (47.0f / 240.0f + a * (-37.0f / 96.0f + a * (23.0f / 72.0f + a * (-13.0f / 96.0f + a * (7.0f / 240.0f + a * (-11.0f / 4320.0f))))));
    };
    auto outer = [] (float t) { const float t2 = t * t; return t2 * t2 * t2 * (1.0f / 4320.0f); };
    out[0] = -outer (y), out[1] = -middle (1.0f + u), out[2] = -inner (u);
    out[3] = inner (y), out[4] = middle (1.0f + y), out[5] = outer (u);
}
inline void blamp6JerkSix (float y, float* out)
{
    const float u = 1.0f - y;
    auto inner = [] (float a) {
        return -23.0f / 1008.0f + a * a * (17.0f / 240.0f + a * (-1.0f / 12.0f + a * (5.0f / 144.0f + a * a * (-1.0f / 240.0f + a * (1.0f / 1080.0f)))));
    };
    auto middle = [] (float a) {
        return -31.0f / 1440.0f
               + a * (-13.0f / 1440.0f
                      + a * (47.0f / 480.0f
                             + a * (-37.0f / 288.0f + a * (23.0f / 288.0f + a * (-13.0f / 480.0f + a * (7.0f / 1440.0f + a * (-11.0f / 30240.0f)))))));
    };
    auto outer = [] (float t) { const float t2 = t * t; return t2 * t2 * t2 * t * (-1.0f / 30240.0f); };
    out[0] = outer (y), out[1] = middle (1.0f + u), out[2] = inner (u);
    out[3] = inner (y), out[4] = middle (1.0f + y), out[5] = outer (u);
}

#if ECHELON_NEON32
// The same residuals for four corners at once, a corner a lane, on ARMv7 NEON. Each lane does the operations of the
// scalar forms above in the same order (there neither unit fuses a product into its sum: each is rounded), so where the
// scalar unit rounds to nearest and flushes denormals to zero, as NEON always does, every lane is the scalar form to
// the bit. The engine takes NEON paths only then (roundsAsScalar; the plug-in sets flush-to-zero for each block).
// r[k] holds the six steps k, a lane a corner, as the scalar forms' out[k].
namespace neon
{
// Whether NEON gives the scalar unit's bits under the FPSCR now: flush-to-zero on, round to nearest.
inline bool roundsAsScalar()
{
#if defined(ECHELON_NEON_FALLBACK)
    return false;
#else
    uint32_t fpscr;
    asm volatile ("vmrs %0, fpscr" : "=r"(fpscr));
    return (fpscr & ((1u << 24) | (3u << 22))) == (1u << 24);
#endif
}
inline float32x4_t mla (float c, float32x4_t a, float32x4_t t) { return vmlaq_f32 (vdupq_n_f32 (c), a, t); } // c + a t
inline float32x4_t dup (float c) { return vdupq_n_f32 (c); }
// Organ's: k1 blamp6 + (k2 curve + k3 jerk), as the engine sums them, k1 = d1 in, k2 = d2 e2 and k3 = d3 e3. Where
// blamp6CurveSix negates its piece (steps 0 to 2), k3 jerk - k2 curve instead, the same to the bit (rounding to
// nearest is symmetric). Out of line and declared pure: GCC 11 gives its ARM NEON builtins no attributes, so its
// interprocedural analyses take each for a call that may write any memory, and through foldLoop that changed how the
// engine's other loops compiled. Declared pure, it is seen to write nothing but its result.
struct Corners
{
    float y[4], d1[4], d2[4], d3[4];
};
// Each corner's six residuals together: steps 0 to 3 of lane l at a[4 l], steps 4 and 5 at b[2 l].
struct Spans
{
    float a[16], b[8];
};
inline Spans spans (const float32x4_t (&r)[6])
{
    Spans out;
    vst4q_f32 (out.a, float32x4x4_t { { r[0], r[1], r[2], r[3] } });
    vst2q_f32 (out.b, float32x4x2_t { { r[4], r[5] } });
    return out;
}
// to[k] += a[k] for k < 4 and to[4 + k] += b[k] for k < 2: the six sums smooth () adds, in NEON. In asm, where its
// operands tell GCC what it reads and writes, as it takes its NEON builtins for calls that may write any memory.
inline void addSpan (float* to, const float* a, const float* b)
{
    asm ("vld1.32 {d16, d17}, [%[a]]\n\t"
         "vld1.32 {d18}, [%[b]]\n\t"
         "vld1.32 {d20, d21, d22}, [%[to]]\n\t"
         "vadd.f32 q10, q10, q8\n\t"
         "vadd.f32 d22, d22, d18\n\t"
         "vst1.32 {d20, d21, d22}, [%[to]]"
         : "+m"(*(float (*)[6]) to)
         : [to] "r"(to), [a] "r"(a), [b] "r"(b), "m"(*(const float (*)[4]) a), "m"(*(const float (*)[2]) b)
         : "d16", "d17", "d18", "d20", "d21", "d22");
}
// to[k] += a[k] for k < 4, or k < 2 (addTwo), in NEON: the sums foldLoop adds into twice, in asm as addSpan.
inline void addFour (float* to, const float* a)
{
    asm ("vld1.32 {d16, d17}, [%[a]]\n\t"
         "vld1.32 {d18, d19}, [%[to]]\n\t"
         "vadd.f32 q9, q9, q8\n\t"
         "vst1.32 {d18, d19}, [%[to]]"
         : "+m"(*(float (*)[4]) to)
         : [to] "r"(to), [a] "r"(a), "m"(*(const float (*)[4]) a)
         : "d16", "d17", "d18", "d19");
}
inline void addTwo (float* to, const float* a)
{
    asm ("vld1.32 {d16}, [%[a]]\n\t"
         "vld1.32 {d18}, [%[to]]\n\t"
         "vadd.f32 d18, d18, d16\n\t"
         "vst1.32 {d18}, [%[to]]"
         : "+m"(*(float (*)[2]) to)
         : [to] "r"(to), [a] "r"(a), "m"(*(const float (*)[2]) a)
         : "d16", "d18");
}
// Its constants, in the order foldResiduals loads them: each the forms' above.
alignas (16) inline constexpr float foldResidualConstants[80] = {
    -1.0f / 30240.0f, 1.0f / 4320.0f, -1.0f / 720.0f, -1.0f / 240.0f, 1.0f / 1080.0f, 5.0f / 144.0f,
    -1.0f / 12.0f, 17.0f / 240.0f, -23.0f / 1008.0f, -1.0f / 40.0f, 7.0f / 1080.0f, 5.0f / 36.0f,
    -0.25f, 17.0f / 120.0f, -1.0f / 8.0f, 7.0f / 180.0f, 5.0f / 12.0f, -0.5f,
    17.0f / 120.0f, 7.0f / 1440.0f, -11.0f / 30240.0f, -13.0f / 480.0f, 23.0f / 288.0f, -37.0f / 288.0f,
    47.0f / 480.0f, -13.0f / 1440.0f, -31.0f / 1440.0f, 7.0f / 240.0f, -11.0f / 4320.0f, -13.0f / 96.0f,
    23.0f / 72.0f, -37.0f / 96.0f, 47.0f / 240.0f, -13.0f / 1440.0f, 7.0f / 48.0f, -11.0f / 720.0f,
    -13.0f / 24.0f, 23.0f / 24.0f, -37.0f / 48.0f, 47.0f / 240.0f, 7.0f / 1440.0f, -11.0f / 30240.0f,
    -13.0f / 480.0f, 23.0f / 288.0f, -37.0f / 288.0f, 47.0f / 480.0f, -13.0f / 1440.0f, -31.0f / 1440.0f,
    7.0f / 240.0f, -11.0f / 4320.0f, -13.0f / 96.0f, 23.0f / 72.0f, -37.0f / 96.0f, 47.0f / 240.0f,
    -13.0f / 1440.0f, 7.0f / 48.0f, -11.0f / 720.0f, -13.0f / 24.0f, 23.0f / 24.0f, -37.0f / 48.0f,
    47.0f / 240.0f, -1.0f / 240.0f, 1.0f / 1080.0f, 5.0f / 144.0f, -1.0f / 12.0f, 17.0f / 240.0f,
    -23.0f / 1008.0f, -1.0f / 40.0f, 7.0f / 1080.0f, 5.0f / 36.0f, -0.25f, 17.0f / 120.0f,
    -1.0f / 8.0f, 7.0f / 180.0f, 5.0f / 12.0f, -0.5f, 17.0f / 120.0f, -1.0f / 30240.0f,
    1.0f / 4320.0f, -1.0f / 720.0f,
};
// The forms above for four corners, each step a splat of its constant then the forms' multiply-add, in their order:
// k3 jerk, then k2 curve, then k1 ramp, for steps 0 (Outer on y), 3 (Inner on y), 4 (Middle on 1 + y), 1 (Middle
// on 1 + u), 2 (Inner on u) and 5 (Outer on u), u = 1 - y. In asm with the registers by hand: GCC spilled about
// half of the intrinsic form's 420 instructions and loaded each constant in two halves. q0 to q5 the steps, q8 to
// q10 y and its powers (then u's), q11 and q12 the polynomials, q13 to q15 k1 to k3.
__attribute__ ((noinline, pure)) inline Spans foldResiduals (const Corners& c, float in, float e2, float e3)
{
    Spans out;
    const float* k = foldResidualConstants;
    const float* from = c.y;
    float* o = out.a;
    asm ("vld1.32 {d16-d19}, [%[c]]!\n\t"
         "vld1.32 {d28-d31}, [%[c]]\n\t"
         "vdup.32 q11, %[in]\n\t"
         "vmul.f32 q13, q9, q11\n\t"
         "vdup.32 q11, %[e2]\n\t"
         "vmul.f32 q14, q14, q11\n\t"
         "vdup.32 q11, %[e3]\n\t"
         "vmul.f32 q15, q15, q11\n\t"
         "vmul.f32 q9, q8, q8\n\t"
         "vmul.f32 q10, q9, q9\n\t"
         "vmul.f32 q11, q10, q9\n\t"
         "vmul.f32 q11, q11, q8\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmul.f32 q11, q11, q12\n\t"
         "vmul.f32 q0, q15, q11\n\t"
         "vmul.f32 q11, q10, q9\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmul.f32 q11, q11, q12\n\t"
         "vmls.f32 q0, q14, q11\n\t"
         "vmul.f32 q11, q10, q8\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmul.f32 q11, q11, q12\n\t"
         "vmla.f32 q0, q13, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q8, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q9, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q8, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q8, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q9, q12\n\t"
         "vmul.f32 q3, q15, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q8, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q9, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q8, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q8, q11\n\t"
         "vmul.f32 q11, q8, q12\n\t"
         "vmla.f32 q3, q14, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q8, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q9, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q8, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q8, q11\n\t"
         "vmla.f32 q3, q13, q12\n\t"
         "vmov.f32 q11, #1.0\n\t"
         "vadd.f32 q10, q11, q8\n\t"
         "vsub.f32 q8, q11, q8\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q10, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q10, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q10, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q10, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q10, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q10, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q10, q12\n\t"
         "vmul.f32 q4, q15, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q10, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q10, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q10, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q10, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q10, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q10, q11\n\t"
         "vmla.f32 q4, q14, q12\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q10, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q10, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q10, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q10, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q10, q12\n\t"
         "vmla.f32 q4, q13, q11\n\t"
         "vmov.f32 q11, #1.0\n\t"
         "vadd.f32 q10, q11, q8\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q10, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q10, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q10, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q10, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q10, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q10, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q10, q12\n\t"
         "vmul.f32 q1, q15, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q10, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q10, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q10, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q10, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q10, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q10, q11\n\t"
         "vmls.f32 q1, q14, q12\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q10, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q10, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q10, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q10, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q10, q12\n\t"
         "vmla.f32 q1, q13, q11\n\t"
         "vmul.f32 q9, q8, q8\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q8, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q9, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q8, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q8, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q9, q12\n\t"
         "vmul.f32 q2, q15, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q8, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q9, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q8, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q8, q11\n\t"
         "vmul.f32 q11, q8, q12\n\t"
         "vmls.f32 q2, q14, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q8, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q9, q11\n\t"
         "vld1.32 {d22[], d23[]}, [%[k]]!\n\t"
         "vmla.f32 q11, q8, q12\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmla.f32 q12, q8, q11\n\t"
         "vmla.f32 q2, q13, q12\n\t"
         "vmul.f32 q10, q9, q9\n\t"
         "vmul.f32 q11, q10, q9\n\t"
         "vmul.f32 q11, q11, q8\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmul.f32 q11, q11, q12\n\t"
         "vmul.f32 q5, q15, q11\n\t"
         "vmul.f32 q11, q10, q9\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmul.f32 q11, q11, q12\n\t"
         "vmla.f32 q5, q14, q11\n\t"
         "vmul.f32 q11, q10, q8\n\t"
         "vld1.32 {d24[], d25[]}, [%[k]]!\n\t"
         "vmul.f32 q11, q11, q12\n\t"
         "vmla.f32 q5, q13, q11\n\t"
         "vst4.32 {d0, d2, d4, d6}, [%[o]]!\n\t"
         "vst4.32 {d1, d3, d5, d7}, [%[o]]!\n\t"
         "vst2.32 {d8, d10}, [%[o]]!\n\t"
         "vst2.32 {d9, d11}, [%[o]]\n\t"
         : "=m"(out), [k] "+r"(k), [c] "+r"(from), [o] "+r"(o)
         : [in] "r"(in), [e2] "r"(e2), [e3] "r"(e3), "m"(c), "m"(foldResidualConstants)
         : "d0", "d1", "d2", "d3", "d4", "d5", "d6", "d7", "d8", "d9", "d10", "d11", "d16", "d17", "d18", "d19", "d20",
           "d21", "d22", "d23", "d24", "d25", "d26", "d27", "d28", "d29", "d30", "d31");
    return out;
}

// Drone's and Strings' corners (Engine::rampFour): blamp6Six's constants, as rampFour's asm reads them (d0 to d6).
// d1[1] is where it puts in.
alignas (16) inline constexpr float rampConstants[14] = {
    7.0f / 180.0f, -11.0f / 720.0f,  -1.0f / 720.0f, 0.0f,          -1.0f / 8.0f,  5.0f / 12.0f,   -0.5f,
    17.0f / 120.0f, 7.0f / 48.0f,     -13.0f / 24.0f, 23.0f / 24.0f, -37.0f / 48.0f, 47.0f / 240.0f, 0.0f,
};

// a > b in each lane. GCC 11 writes its float compares (vcgtq_f32 and the rest) as C vector compares, which it works
// out one lane at a time with the scalar unit; this is the one NEON instruction.
inline uint32x4_t greater (float32x4_t a, float32x4_t b)
{
    uint32x4_t r;
    asm ("vcgt.f32 %q0, %q1, %q2" : "=w"(r) : "w"(a), "w"(b));
    return r;
}
// sinTurns and foldTri, four at a time, each lane the scalar form's operations in its order.
inline float32x4_t sinTurns (float32x4_t t)
{
    float32x4_t x = vbslq_f32 (greater (dup (0.5f), t), t, vsubq_f32 (t, dup (1.0f)));
    x = vbslq_f32 (greater (x, dup (0.25f)), vsubq_f32 (dup (0.5f), x), vbslq_f32 (greater (dup (-0.25f), x), vsubq_f32 (dup (-0.5f), x), x));
    const float32x4_t z = vmulq_f32 (x, dup (6.2831853f)), z2 = vmulq_f32 (z, z);
    float32x4_t s = mla (-1.9841270e-4f, z2, dup (2.7557319e-6f));
    s = mla (8.3333333e-3f, z2, s);
    s = mla (-1.6666667e-1f, z2, s);
    s = mla (1.0f, z2, s);
    return vmulq_f32 (z, s);
}
inline float32x4_t foldTri (float32x4_t u)
{
    float32x4_t w = vaddq_f32 (u, dup (9.0f));
    w = vsubq_f32 (w, vmulq_f32 (dup (4.0f), vcvtq_f32_s32 (vcvtq_s32_f32 (vmulq_f32 (w, dup (0.25f))))));
    return vsubq_f32 (dup (1.0f), vabsq_f32 (vsubq_f32 (w, dup (2.0f))));
}
} // namespace neon
#endif

// A half-band filter from twice the rate down to it: two chains of three first-order allpasses (an elliptic design,
// coefficients 0, 2 and 4 on each sample's even step, 1, 3 and 5 on the last sample's odd one), the output their mean.
// At 48 kHz it is flat to 20 kHz (within 0.00001 dB) and 96 dB down from 28 kHz, so what lies between 28 and 48 kHz
// cannot fold back into the band; its delay is about 1.5 samples.
inline constexpr float halfBand[6] = { 0.044181909f, 0.164188860f, 0.330744162f, 0.515086943f, 0.702052852f, 0.894889642f };
struct HalfBandDown
{
    float d[6] {}, odd = 0.0f; // the allpasses' states, and the odd step held for the next sample

    // n samples into out from the 2n steps in twice.
    void run (const float* twice, float* out, uint32_t n)
    {
        float d0 = d[0], d1 = d[1], d2 = d[2], d3 = d[3], d4 = d[4], d5 = d[5], o = odd;
        for (uint32_t i = 0; i < n; ++i)
        {
            float a = twice[2 * i], b = o, y;
            o = twice[2 * i + 1];
            y = halfBand[0] * a + d0, d0 = a - halfBand[0] * y, a = y;
            y = halfBand[2] * a + d2, d2 = a - halfBand[2] * y, a = y;
            y = halfBand[4] * a + d4, d4 = a - halfBand[4] * y, a = y;
            y = halfBand[1] * b + d1, d1 = b - halfBand[1] * y, b = y;
            y = halfBand[3] * b + d3, d3 = b - halfBand[3] * y, b = y;
            y = halfBand[5] * b + d5, d5 = b - halfBand[5] * y, b = y;
            out[i] = 0.5f * (a + b);
        }
        d[0] = d0, d[1] = d1, d[2] = d2, d[3] = d3, d[4] = d4, d[5] = d5, odd = o;
    }
    void clear()
    {
        for (float& x : d)
            x = 0.0f;
        odd = 0.0f;
    }
};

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
    // The damping of runSaturating where last sample's coefficients predict too much of it. Damped far too hard for one
    // sample, the trapezoidal step turns the band pass's state over instead of holding it back, and the next sample's
    // prediction, from those coefficients, has no damping at all: at high cutoffs, driven hard (Filter Drive), the two
    // took turns and the filter ran away to infinity, silent until the plug-in was opened again. So past
    // predictionLimit the band pass v is solved for: v (1 + g (g + k)) + g sat v^3 = drive, one root, by Newton's steps
    // from a value over it. The step then loses energy whatever comes in.
    static constexpr float predictionLimit = 16.0f;
    ECHELON_APART float solvedDamping (float drive) const
    {
        const float d = 1.0f + g * (g + k), c = g * sat, y = std::fabs (drive);
        // Over the root twice: without the cubic term, and by cbrt (z) <= (z + 2) / 3. From there every step comes down.
        const float linear = y / d, cubic = (y / c + 2.0f) * (1.0f / 3.0f);
        float v = linear < cubic ? linear : cubic;
        for (int i = 0; i < 32; ++i)
        {
            const float next = (2.0f * c * v * v * v + y) / (d + 3.0f * c * v * v);
            const bool there = ! (next < v * 0.9999f);
            v = next;
            if (there)
                break;
        }
        return k + sat * v * v;
    }
    // The same with saturation: the damping is k + sat * bp^2, worked out each sample from the band pass that the last
    // sample's coefficients predict (one sample late, the oscillation's pitch would drift up to a semitone at high
    // cutoffs). Loud signals near the cutoff are held back, and where k is below zero the filter holds a steady tone
    // at its cutoff, of amplitude about sqrt (-4 k / (3 sat)) at any cutoff.
    inline void runSaturating (float x, float& low, float& high)
    {
        const float v3 = x - ic2;
        const float bp = a1 * (ic1 + g * v3);
        float damping = k + sat * bp * bp;
        if (__builtin_expect (damping * g > predictionLimit, false))
            damping = solvedDamping (ic1 + g * v3);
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
    // Analog (Filter Style): the band pass goes into the low pass's integrator through a soft saturation, as an analog
    // filter's transconductance stage does, with its knee at 1 / knee. The saturation is taken as a gain, sat (u) / u,
    // at the value the band pass's state predicts (the rational tanh of softClip: (27 + u^2) / (27 + 9 u^2), never
    // under 1/9), and the filter is solved with that gain: one divide a sample. The band pass is the one the linear
    // filter gives this sample (a1 has the damping in it): taken at the state instead, as an analog filter's state
    // would be, the rate showed through (Strings at C5 into Analog at 2.5 kHz: -40 dB of aliasing for -82 dB here).
    // Small signals pass as through run();
    // a loud band pass slows the low pass's integrator, so the peak rounds off and darkens where it is loud while the
    // low end under it passes as before, and the harmonics this makes come out through the integrator, not on top of
    // the sound. Only the second integrator saturates: the first sees the high pass, the brightest of the three, and
    // saturated it aliased at the base rate (C7 at -22 dB where the linear filter gives -50). With Saturating, the
    // damping grows with the band pass as in runSaturating (the same prediction, so the same self-oscillation).
    // Out of line (ECHELON_APART, above).
    float knee = 0.0f;
    template <bool Saturating>
    ECHELON_APART void runAnalog (float x, float& low, float& high)
    {
        const float v3 = x - ic2;
        float damping = k;
        if constexpr (Saturating)
        {
            const float bp = a1 * (ic1 + g * v3);
            damping = k + sat * bp * bp;
            if (__builtin_expect (damping * g > predictionLimit, false))
                damping = solvedDamping (ic1 + g * v3);
            a1 = 1.0f / (1.0f + g * (g + damping));
        }
        const float u = a1 * (ic1 + g * v3) * knee, q = u * u;
        const float n = 27.0f + q, d = 27.0f + 9.0f * q, gn = g * n;
        // v1 = (g v3 + ic1) / (1 + g (damping + g2)) with g2 = g n / d, over 1 / d.
        const float p = (g * v3 + ic1) / (d + g * (damping * d + gn));
        const float v1 = d * p, v2 = gn * p + ic2;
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
