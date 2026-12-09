// D5's measurement: a native renderer of the eight strands (../Plans/echelon-synth-plan.md, "Open decisions", D5),
// to count what a frame of each kind of animation costs on the two devices. It is not the page: no lettering, no
// chips, no dials, only the chamber and its strands, drawn over the whole body as the worst case.
//   strands TIER WIDTH HEIGHT FRAMES [argb]
// Tiers, each including the one before:
//   clear    the chamber's background (a vertical vignette, row by row)
//   plain    eight anti-aliased strands, folded by Character, one pixel wide
//   glow     each strand with a five-pixel halo
//   kinetic  the folds travel every frame, each strand in its own hue, three light pulses run along each strand
// The pixels are 32-bit: 0x00RRGGBB as the MPC's page takes them, 0xAARRGGBB (argb) as the SP-16's. No libm in the
// drawing (the SP-16's is soft-float): a polynomial sine and integer blending. tools/bench.sh and tools/bench-sp16.sh
// count a frame between bench_begin() and bench_end().
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

extern "C" __attribute__ ((noinline, noclone)) void bench_begin() { asm volatile ("" ::: "memory"); }
extern "C" __attribute__ ((noinline, noclone)) void bench_end() { asm volatile ("" ::: "memory"); }

namespace
{
// sin (2 pi t) for any t, to about 1e-3: enough for a pixel.
inline float sinTurns (float t)
{
    t -= (float) (int) t;
    if (t < 0.0f)
        t += 1.0f;
    // Fold to [-0.25, 0.25] turns, then an odd polynomial.
    float x = t < 0.25f ? t : t < 0.75f ? 0.5f - t : t - 1.0f;
    const float x2 = x * x;
    return x * (6.28318531f + x2 * (-41.3417022f + x2 * (81.6052492f - x2 * 76.7058597f)));
}
// The Fold: a triangle fold of u, soft at the turns.
inline float fold (float u)
{
    float v = 0.25f * u + 0.25f;
    v -= (float) (int) v;
    if (v < 0.0f)
        v += 1.0f;
    const float tri = v < 0.5f ? 4.0f * v - 1.0f : 3.0f - 4.0f * v;
    return tri * (1.5f - 0.5f * tri * tri); // round the crests
}

struct Frame
{
    int w, h;
    bool argb;
    std::vector<uint32_t> px;
    std::vector<uint32_t> vignette; // one colour a row
    Frame (int width, int height, bool a) : w (width), h (height), argb (a), px ((size_t) width * height), vignette ((size_t) height)
    {
        for (int y = 0; y < h; ++y)
        {
            const int d = std::abs (2 * y - h) * 255 / h; // 0 at the middle, 255 at the edges
            const uint32_t r = 4 + (14 - 4) * (255 - d) / 255, g = 4 + (12 - 4) * (255 - d) / 255, b = 7 + (24 - 7) * (255 - d) / 255;
            vignette[(size_t) y] = (argb ? 0xff000000u : 0u) | r << 16 | g << 8 | b;
        }
    }
    void clear()
    {
        for (int y = 0; y < h; ++y)
        {
            uint32_t* row = &px[(size_t) y * w];
            const uint32_t c = vignette[(size_t) y];
            for (int x = 0; x < w; ++x)
                row[x] = c;
        }
    }
    // Adds colour c at weight a (0-256) to a pixel, each channel saturating.
    inline void add (int x, int y, uint32_t c, uint32_t a)
    {
        if ((unsigned) x >= (unsigned) w || (unsigned) y >= (unsigned) h || a == 0)
            return;
        uint32_t& p = px[(size_t) y * w + x];
        uint32_t r = (p >> 16 & 0xff) + ((c >> 16 & 0xff) * a >> 8), g = (p >> 8 & 0xff) + ((c >> 8 & 0xff) * a >> 8),
                 b = (p & 0xff) + ((c & 0xff) * a >> 8);
        r = r > 255 ? 255 : r, g = g > 255 ? 255 : g, b = b > 255 ? 255 : b;
        p = (p & 0xff000000u) | r << 16 | g << 8 | b;
    }
};

struct Look
{
    float spread = 0.6f, character = 0.55f; // the pad's two axes
    int tier = 3;
};

// The eight strands run top to bottom between the rails; Spread sets their endpoints' spacing, Character the folds.
void drawStrands (Frame& f, const Look& look, int frame)
{
    static const uint32_t hues[8] = { 0xff3d8b, 0xff8a3d, 0xffe03d, 0x9dff3d, 0x3dffb0, 0x3dc8ff, 0x5a6bff, 0xc05aff };
    const bool kinetic = look.tier >= 3, glow = look.tier >= 2;
    const float railL = 0.12f * (float) f.w, railR = 0.88f * (float) f.w, mid = 0.5f * (railL + railR);
    const float gap = (railR - railL) / 8.0f * (0.08f + 0.92f * look.spread);
    const float amp = 0.45f * (railR - railL) * look.character;
    const int top = f.h / 10, bottom = f.h - f.h / 10;
    const float span = (float) (bottom - top);
    const float t = kinetic ? (float) frame / 60.0f : 0.0f;
    for (int s = 0; s < 8; ++s)
    {
        const uint32_t colour = kinetic ? hues[s] : 0xecedf2;
        const float base = mid + ((float) s - 3.5f) * gap;
        const float ratio = 1.0f + 0.13f * (float) s; // each strand's own harmonic, as its pulses' speed
        float prev = 0.0f;
        for (int y = top; y <= bottom; ++y)
        {
            const float v = (float) (y - top) / span;                 // 0 to 1 along the strand
            const float envelope = sinTurns (0.5f * v);                // the endpoints stay put
            const float wave = sinTurns (v * (1.0f + 1.5f * look.character) + t * 0.2f * ratio);
            float x = base + amp * envelope * fold ((1.0f + 3.0f * look.character) * wave) * (1.0f / 1.5f);
            x = x < railL + 1.0f ? railL + 1.0f : x > railR - 1.0f ? railR - 1.0f : x;
            if (y == top)
                prev = x;
            // From the last row's x to this one's: full in the middle, anti-aliased at the ends.
            const float lo = prev < x ? prev : x, hi = prev < x ? x : prev;
            const int ilo = (int) lo, ihi = (int) hi;
            const uint32_t flo = (uint32_t) ((lo - (float) ilo) * 256.0f), fhi = (uint32_t) ((hi - (float) ihi) * 256.0f);
            f.add (ilo, y, colour, 256 - flo);
            for (int xi = ilo + 1; xi <= ihi; ++xi)
                f.add (xi, y, colour, 256);
            f.add (ihi + 1, y, colour, fhi);
            if (glow)
                for (int d = 2; d <= 3; ++d) // a halo two and three pixels out, both sides
                {
                    const uint32_t a = d == 2 ? 72 : 28;
                    f.add (ilo - d + 1, y, colour, a);
                    f.add (ihi + d, y, colour, a);
                }
            prev = x;
            // Light pulses running along the strand at its harmonic's speed: three, each a short bright smear.
            if (kinetic)
                for (int k = 0; k < 3; ++k)
                {
                    float p = t * 0.35f * ratio + (float) k / 3.0f;
                    p -= (float) (int) p;
                    const float dist = v - p;
                    if (dist > -0.02f && dist < 0.02f)
                    {
                        const uint32_t a = (uint32_t) ((0.02f - (dist < 0.0f ? -dist : dist)) * 12800.0f);
                        for (int xi = ilo - 2; xi <= ihi + 2; ++xi)
                            f.add (xi, y, 0xffffff, a);
                    }
                }
        }
        // The endpoint ticks.
        for (int xi = -2; xi <= 2; ++xi)
            f.add ((int) base + xi, top - 2, 0xd6ff1f, 200), f.add ((int) base + xi, bottom + 2, 0xd6ff1f, 200);
    }
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 5)
    {
        std::printf ("usage: strands clear|plain|glow|kinetic WIDTH HEIGHT FRAMES [argb]\n");
        return 2;
    }
    const std::string tierName = argv[1];
    Look look;
    look.tier = tierName == "clear" ? 0 : tierName == "plain" ? 1 : tierName == "glow" ? 2 : 3;
    Frame f (std::atoi (argv[2]), std::atoi (argv[3]), argc > 5 && std::string (argv[5]) == "argb");
    const int frames = std::atoi (argv[4]);
    uint64_t checksum = 0;
    for (int i = 0; i < frames; ++i)
    {
        // Character and Spread swept slowly, as a hand would.
        look.character = 0.5f + 0.45f * sinTurns ((float) i / 240.0f);
        look.spread = 0.5f + 0.4f * sinTurns ((float) i / 400.0f + 0.25f);
        bench_begin();
        f.clear();
        if (look.tier > 0)
            drawStrands (f, look, i);
        bench_end();
        checksum += f.px[(size_t) (i * 7919) % f.px.size()];
    }
    // STRANDS_PPM=file writes the last frame, to look at.
    if (const char* path = std::getenv ("STRANDS_PPM"))
        if (FILE* out = std::fopen (path, "wb"))
        {
            std::fprintf (out, "P6\n%d %d\n255\n", f.w, f.h);
            for (uint32_t p : f.px)
            {
                const unsigned char rgb[3] = { (unsigned char) (p >> 16), (unsigned char) (p >> 8), (unsigned char) p };
                std::fwrite (rgb, 1, 3, out);
            }
            std::fclose (out);
        }
    std::printf ("%s %dx%d %d frames, checksum %llu\n", tierName.c_str(), f.w, f.h, frames, (unsigned long long) checksum);
    return 0;
}
