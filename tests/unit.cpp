// Echelon's engine on its own: the behaviour the CLAP side cannot reach yet (the panel's presses come with the pages
// in Phase 3) and what is easier to see from inside: the Drone latch (D1), the key plates (D2), Chord's slots, the
// Perc-only VCA rule, Spring Ping, the eight models, the four lineage changes measured on the output: Spread as an
// interval (L1), the filters' self-oscillation (L2), Drone's hold on the VCA (L3) and the percussion's pitch fall
// (L4); and the sequencer (0.3.0): its clock on the host's place and its own, swing, gates, directions, Chance, loops,
// locates, jitter, the preview's hand-over, Reset, audition, Drone with steps, Copy/Paste/Undo and the random LFO shapes;
// and the cases a second review found (testSequencerReview).
#include "engine.h"
#include "steps.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <functional>
#include <set>
#include <vector>

using namespace echelon;

namespace
{
int failures = 0, checks = 0;
const char* testName = "";

void check (bool ok, const char* what, ...)
{
    ++checks;
    if (ok)
        return;
    ++failures;
    std::printf ("FAIL %s: ", testName);
    va_list args;
    va_start (args, what);
    std::vprintf (what, args);
    va_end (args);
    std::printf ("\n");
}

struct Run
{
    Engine engine;
    std::vector<float> left, right;
    explicit Run (double rate = 48000.0) { engine.prepare (rate, 128); }
    void play (uint32_t frames)
    {
        const size_t at = left.size();
        left.resize (at + frames), right.resize (at + frames);
        engine.render (left.data() + at, right.data() + at, frames);
    }
    float peak (size_t from, size_t to = (size_t) -1) const
    {
        float p = 0.0f;
        const size_t end = std::min (to, left.size());
        const float* l = left.data();
        const float* r = right.data();
        for (size_t i = from; i < end; ++i)
            p = std::max (p, std::max (std::fabs (l[i]), std::fabs (r[i])));
        return p;
    }
    double rms (size_t from, size_t to = (size_t) -1) const
    {
        double s = 0.0;
        size_t n = 0;
        const size_t end = std::min (to, left.size());
        const float* l = left.data();
        for (size_t i = from; i < end; ++i, ++n)
            s += (double) l[i] * l[i];
        return n > 0 ? std::sqrt (s / (double) n) : 0.0;
    }
    size_t now() const { return left.size(); }
};

// The amplitude of a sine at `hz` in x[from, to) (a Hann-windowed single-bin DFT, scaled to the sine's amplitude).
double toneAt (const std::vector<float>& x, size_t from, size_t to, double hz, double rate)
{
    double re = 0.0, im = 0.0, wsum = 0.0;
    const size_t n = to - from;
    for (size_t i = 0; i < n; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * M_PI * (double) i / (double) n);
        const double ph = 2.0 * M_PI * hz * (double) i / rate;
        re += w * x[from + i] * std::cos (ph), im += w * x[from + i] * std::sin (ph);
        wsum += w;
    }
    return 2.0 * std::sqrt (re * re + im * im) / wsum;
}
// The frequency of x over [from, to) from its rising zero crossings (each placed by linear interpolation).
double crossingHz (const std::vector<float>& x, size_t from, size_t to, double rate)
{
    double first = -1.0, last = -1.0;
    int count = 0;
    for (size_t i = from + 1; i < to; ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
        {
            const double t = (double) (i - 1) + (double) x[i - 1] / (double) (x[i - 1] - x[i]);
            if (first < 0.0)
                first = t;
            last = t, ++count;
        }
    return count > 1 ? (count - 1) * rate / (last - first) : 0.0;
}
double cents (double hz, double reference) { return 1200.0 * std::log2 (hz / reference); }

// D1: choosing Drone arms the latch; the next note latches, later notes retune it, note-offs do nothing; Release, a
// Play Mode or Env Mode change let go of it while the spring rings on.
void testDrone()
{
    testName = "drone";
    {
        // The same note in AR, its twin, both dry (Spring Mix 0): a second after the note-off the drone still sounds,
        // the twin has released. (The Init stack beats slowly, so the drone's own level swings: no level is compared.)
        Run r, twin;
        for (Run* x : { &r, &twin })
            x->engine.set (ParamId::springMix, 0.0f);
        r.engine.set (ParamId::envMode, 2.0f);
        check (r.engine.droneArmed() && ! twin.engine.droneArmed(), "Drone arms the latch");
        r.engine.noteOn (48, 0.8f), twin.engine.noteOn (48, 0.8f);
        check (r.engine.droneLatched(), "the next note latches");
        r.play (4800), twin.play (4800);
        r.engine.noteOff (48), twin.engine.noteOff (48);
        r.play (48000), twin.play (48000);
        const double droneLevel = r.rms (r.now() - 4800), arLevel = twin.rms (twin.now() - 4800);
        check (r.engine.droneLatched() && droneLevel > 0.01 && arLevel < 1e-5, "a note-off leaves it held (latched %d; RMS %.4f, AR's twin %.2g)",
               (int) r.engine.droneLatched(), droneLevel, arLevel);
        r.engine.set (ParamId::springMix, 0.6f);
        r.engine.set (ParamId::springDecay, 0.8f);
        r.play (24000);
        r.engine.noteOn (55, 0.8f);
        r.engine.noteOff (55);
        check (r.engine.droneLatched() && r.engine.dronePitch() == 55.0f, "a new note retunes it");
        r.play (4800);
        // Env Mode back to AR: the latch goes; the dry voice releases; the spring rings on.
        r.engine.set (ParamId::envMode, 1.0f);
        check (! r.engine.droneLatched(), "an Env Mode change releases it");
        const size_t at = r.now();
        r.play (48000);
        check (r.rms (at + 24000, at + 30000) > 1e-4, "the spring still rings half a second later (%.2g)", r.rms (at + 24000, at + 30000));
    }
    {
        Run r;
        r.engine.set (ParamId::envMode, 2.0f);
        r.engine.noteOn (48, 0.8f);
        r.play (4800);
        r.engine.set (ParamId::playMode, 1.0f);
        check (! r.engine.droneLatched() && ! r.engine.droneArmed(), "a Play Mode change releases it, and Chord has no latch");
        r.engine.set (ParamId::playMode, 0.0f);
        check (r.engine.droneArmed(), "back in Mono with Drone, armed again");
    }
    {
        // Release keeps Drone chosen: the next note latches again. A latch with no note uses the root, after one the
        // last played pitch.
        Run r;
        r.engine.set (ParamId::envMode, 2.0f);
        r.engine.droneLatch();
        check (r.engine.droneLatched() && r.engine.dronePitch() == (float) initRootNote, "latched at the root before any note");
        r.engine.droneRelease();
        check (r.engine.droneArmed(), "Release: armed again");
        r.engine.noteOn (62, 0.8f);
        check (r.engine.droneLatched() && r.engine.dronePitch() == 62.0f, "the next note latches");
        r.engine.droneRelease();
        r.engine.noteOff (62);
        r.engine.droneLatch();
        check (r.engine.droneLatched() && r.engine.dronePitch() == 62.0f, "latched at the last played pitch");
    }
    {
        // Choosing Drone with a key held latches it at once.
        Run r;
        r.engine.noteOn (50, 0.8f);
        r.play (480);
        r.engine.set (ParamId::envMode, 2.0f);
        check (r.engine.droneLatched() && r.engine.dronePitch() == 50.0f, "a held key latches at once");
        // A choke of the latched key ends it; All Sound Off clears the latch and the spring.
        r.engine.choke (50);
        check (! r.engine.droneLatched(), "a choke of the latched note ends it");
        r.engine.noteOn (52, 0.8f);
        r.play (4800);
        r.engine.midi (0xb0, 123, 0);
        check (r.engine.droneLatched(), "All Notes Off leaves it");
        r.engine.midi (0xb0, 120, 0);
        check (! r.engine.droneLatched(), "All Sound Off ends it");
        const size_t at = r.now();
        r.play (4800);
        check (r.peak (at + 240) < 1e-6f, "silent 5 ms after All Sound Off (%g)", r.peak (at + 240));
    }
    {
        // A preset or state load starts with the latch released.
        Run r;
        r.engine.set (ParamId::envMode, 2.0f);
        r.engine.noteOn (50, 0.8f);
        r.engine.recalled();
        check (! r.engine.droneLatched() && r.engine.droneArmed(), "a load releases the latch");
    }
}

// D2: each press latches or lets go of a key; the first latch switches Play Mode to Chord; a load, a mode change or a
// sound-off clears them; a latched key follows its Step Pitch; MIDI notes steal by the usual rule.
void testKeyPlates()
{
    testName = "key plates";
    Run r;
    r.engine.keyPress (0);
    check (r.engine.playMode() == 1 && r.engine.takePlayModeReport(), "the first latch switches to Chord and reports it");
    check (! r.engine.takePlayModeReport(), "reported once");
    r.engine.keyPress (2);
    r.engine.keyPress (4);
    check (r.engine.latchedPlates() == 0b10101u, "keys 1, 3 and 5 latched");
    r.play (9600);
    check (r.rms (4800) > 0.02, "the chord sounds");
    r.engine.keyPress (2);
    check (r.engine.latchedPlates() == 0b10001u, "a second press lets go");
    // Tuning a latched key moves its slot's pitch while it sounds.
    r.engine.set (ParamId::stepPitch (4), 9.0f);
    r.play (128);
    check (r.engine.latchedPlates() == 0b10001u, "retuning keeps the latch");
    // A Play Mode change clears them; so does an Env Mode change.
    r.engine.set (ParamId::playMode, 0.0f);
    check (r.engine.latchedPlates() == 0, "a Play Mode change clears them");
    r.engine.keyPress (1);
    r.engine.set (ParamId::envMode, 0.0f);
    check (r.engine.latchedPlates() == 0, "an Env Mode change clears them");
    r.engine.keyPress (1);
    r.engine.recalled();
    check (r.engine.latchedPlates() == 0, "a load clears them");
    r.engine.keyPress (1);
    r.engine.choke (-1);
    check (r.engine.latchedPlates() == 0, "a sound-off clears them");
    // Eight latched, then a MIDI note: the oldest held slot is stolen.
    Run s;
    for (int k = 0; k < 8; ++k)
        s.engine.keyPress (k);
    check (s.engine.latchedPlates() == 0xffu && s.engine.slotsSounding() == 8, "eight latched");
    s.play (4800);
    s.engine.noteOn (72, 0.8f);
    check (s.engine.latchedPlates() == 0xfeu, "a ninth note steals the oldest (%02x)", s.engine.latchedPlates());
    s.play (4800);
    check (s.engine.slotsSounding() == 8, "still eight slots");
    // All Notes Off is not a sound-off: the latches stay.
    s.engine.midi (0xb0, 123, 0);
    check (s.engine.latchedPlates() == 0xfeu, "CC 123 leaves them");
}

// Chord: up to eight slots; a ninth steals a released one first, then the oldest held; on, on, off is one voice.
void testChord()
{
    testName = "chord";
    Run r;
    r.engine.set (ParamId::playMode, 1.0f);
    for (int k = 0; k < 8; ++k)
        r.engine.noteOn (48 + k, 0.7f);
    check (r.engine.slotsSounding() == 8, "eight slots");
    r.play (4800);
    r.engine.noteOff (50);
    r.engine.noteOn (70, 0.7f);
    r.play (480);
    check (r.engine.slotsSounding() == 8, "the ninth takes the released slot");
    r.engine.noteOn (71, 0.7f);
    r.play (480);
    check (r.engine.slotsSounding() == 8, "the tenth steals a held one");
    for (int k = 0; k < 128; ++k)
        r.engine.noteOff (k);
    r.play (48000 * 4);
    check (r.engine.slotsSounding() == 0, "all free once released and rung out");
    // On, on, off: one voice that ends.
    Run s;
    s.engine.set (ParamId::playMode, 1.0f);
    s.engine.noteOn (60, 0.8f);
    s.engine.noteOn (60, 0.8f);
    check (s.engine.slotsSounding() == 1, "a key pressed again is one slot");
    s.engine.noteOff (60);
    s.play (48000 * 3);
    check (s.engine.slotsSounding() == 0, "and one off ends it");
}

// The Perc-only rule: vcaGain = max(ampEnv, percVcaGate). A Perc hit from silence sounds full with the oscillators
// shut; over a ringing tail it neither lifts the tail nor cuts it.
void testPercOnly()
{
    testName = "perc only";
    {
        Run a, b;
        for (Run* r : { &a, &b })
        {
            r->engine.set (ParamId::percLevel, 1.0f);
            r->engine.set (ParamId::springMix, 0.0f);
        }
        b.engine.set (ParamId::oscLevel, 0.0f);
        a.engine.trigger (Gate::perc, 1.0f, 48.0f);
        b.engine.trigger (Gate::perc, 1.0f, 48.0f);
        a.play (24000), b.play (24000);
        check (a.peak (0) > 0.1f, "a Perc hit from silence sounds (%.3f)", a.peak (0));
        check (a.left == b.left, "the oscillators stay shut on a Perc-only hit");
    }
    {
        // Over a held note, a hit with Perc Level 0 leaves the voice's level as it was: within the mixer drive's
        // gentle curve (the hit scales the voice ahead of it), never a jump. Measured in 5 ms windows.
        Run a, b;
        for (Run* r : { &a, &b })
        {
            r->engine.set (ParamId::percLevel, 0.0f);
            r->engine.set (ParamId::springMix, 0.0f);
            r->engine.noteOn (48, 0.5f);
            r->play (9600);
        }
        a.engine.trigger (Gate::perc, 1.0f, 48.0f);
        a.play (9600), b.play (9600);
        double worst = 0.0;
        for (size_t at = 9600; at + 240 <= a.left.size(); at += 240)
            worst = std::max (worst, std::fabs (20.0 * std::log10 (a.rms (at, at + 240) / b.rms (at, at + 240))));
        check (worst < 0.25, "the tail neither lifted nor cut (at most %.3f dB apart)", worst);
    }
}

// Spring Ping excites the tank from silence; Width 0 keeps it centred.
void testPing()
{
    testName = "ping";
    Run r;
    r.engine.set (ParamId::springMix, 0.5f);
    r.play (48000);
    check (r.engine.resting() && r.peak (0) == 0.0f, "rests in silence");
    r.engine.springPing();
    r.play (24000);
    check (r.peak (48000) > 0.01f, "a ping sounds (%.3f)", r.peak (48000));
    Run c;
    c.engine.set (ParamId::springMix, 0.5f);
    c.engine.set (ParamId::springWidth, 0.0f);
    c.engine.springPing();
    c.play (24000);
    check (c.left == c.right, "Width 0: centred");
}

// The four 0.3.0 models, seen in the harmonics of one Chord voice (one oscillator: a unison stack starts its eight at
// close but different phases, which thins its upper harmonics) at Character 0 through open filters: Strings a saw (every
// harmonic, the second at half the first), Drone a triangle (odd harmonics, the third at a ninth), Chiptune a square at
// 50 % (odd, the third at a third, no offset whatever its width), Grain sine bursts (its level comes and goes). Every
// model at its extremes stays finite and within 1.
void holdNote (Run& r, int model, float character, int key = 45, bool chord = false)
{
    if (chord)
        r.engine.set (ParamId::playMode, 1.0f);
    r.engine.set (ParamId::model, (float) model);
    r.engine.set (ParamId::spread, 0.0f);
    r.engine.set (ParamId::character, character);
    r.engine.set (ParamId::envToCharacter, 0.0f);
    r.engine.set (ParamId::lfoToCharacter, 0.0f);
    r.engine.set (ParamId::mixerDrive, 0.0f);
    r.engine.set (ParamId::springMix, 0.0f);
    r.engine.set (ParamId::f1Cutoff, 1.0f);
    r.engine.set (ParamId::f2Cutoff, 1.0f);
    r.engine.set (ParamId::envMode, 1.0f);
    r.engine.noteOn (key, 1.0f);
    r.play (96000);
}
void testModels()
{
    testName = "models";
    const double f = 110.0, rate = 48000.0;
    auto ratio = [&] (const Run& r, int harmonic) {
        return toneAt (r.left, 48000, 96000, f * harmonic, rate) / toneAt (r.left, 48000, 96000, f, rate);
    };
    {
        Run r;
        holdNote (r, 1, 0.0f, 45, true);
        check (std::fabs (ratio (r, 2) - 0.5) < 0.05 && std::fabs (ratio (r, 3) - 1.0 / 3.0) < 0.04, "Strings is a saw (h2 %.3f, h3 %.3f)",
               ratio (r, 2), ratio (r, 3));
    }
    {
        Run r;
        holdNote (r, 2, 0.0f, 45, true);
        check (ratio (r, 2) < 0.02 && std::fabs (ratio (r, 3) - 1.0 / 9.0) < 0.02, "Drone is a triangle (h2 %.3f, h3 %.3f)", ratio (r, 2),
               ratio (r, 3));
    }
    {
        Run r;
        holdNote (r, 5, 0.0f, 45, true);
        check (ratio (r, 2) < 0.02 && std::fabs (ratio (r, 3) - 1.0 / 3.0) < 0.04, "Chiptune at Character 0 is a square (h2 %.3f, h3 %.3f)",
               ratio (r, 2), ratio (r, 3));
    }
    {
        // At full PWM depth the widths swing, and the offset each width would give is taken away (one Chord voice: in a
        // unison stack the eight offsets, an eighth of the swing apart, would cancel in the sum anyway).
        Run r, flat;
        holdNote (r, 5, 1.0f, 45, true);
        holdNote (flat, 5, 0.0f, 45, true);
        double mean = 0.0;
        for (size_t i = 48000; i < 96000; ++i)
            mean += r.left[i];
        mean /= 48000.0;
        check (std::fabs (mean) < 0.01 * r.rms (48000, 96000), "no offset under the swinging widths (mean %.5f, RMS %.4f)", mean,
               r.rms (48000, 96000));
        check (r.left != flat.left, "PWM Depth moves the sound");
    }
    {
        Run r;
        holdNote (r, 6, 0.0f);
        double lo = 1e9, hi = 0.0;
        for (size_t at = 48000; at + 240 <= 96000; at += 240)
            lo = std::min (lo, r.rms (at, at + 240)), hi = std::max (hi, r.rms (at, at + 240));
        check (hi > 0.01 && hi > 2.0 * lo, "Grain comes in bursts (5 ms RMS from %.4f to %.4f)", lo, hi);
    }
    for (int m = 0; m < 8; ++m)
    {
        Run r;
        r.engine.set (ParamId::model, (float) m);
        r.engine.set (ParamId::spread, 1.0f);
        r.engine.set (ParamId::character, 1.0f);
        r.engine.noteOn (96, 1.0f);
        r.play (24000);
        bool ok = true;
        for (float x : r.left)
            ok &= std::isfinite (x);
        check (ok && r.peak (0) > 0.01f && r.peak (0) <= 1.0f, "model %d at its extremes sounds within 1 (%.3f)", m, r.peak (0));
    }
    // Each model sounds differently from the others at Init (no two the same to the bit).
    std::vector<std::vector<float>> outs;
    for (int m = 0; m < 8; ++m)
    {
        Run r;
        r.engine.set (ParamId::model, (float) m);
        r.engine.noteOn (55, 0.8f);
        r.play (12000);
        for (const auto& o : outs)
            check (o != r.left, "model %d differs from the ones before it", m);
        outs.push_back (r.left);
    }
}

// The level of each model and of Chord against Mono, for the README (measured, not judged by ear).
void reportLevels()
{
    std::printf ("levels (RMS of a held C3 over 0.5-1.5 s, Init otherwise):\n");
    for (int m = 0; m < 8; ++m)
        for (int chord = 0; chord < 2; ++chord)
        {
            Run r;
            r.engine.set (ParamId::model, (float) m);
            r.engine.set (ParamId::springMix, 0.0f);
            r.engine.set (ParamId::playMode, (float) chord);
            if (chord)
                for (int k : { 48, 52, 55, 59, 62, 65, 69, 72 })
                    r.engine.noteOn (k, 0.8f);
            else
                r.engine.noteOn (48, 0.8f);
            r.play (72000);
            std::printf ("  %-8s %-5s %6.1f dBFS\n", modelChoices[m], chord ? "Chord" : "Mono", 20.0 * std::log10 (r.rms (24000, 72000) + 1e-12));
        }
}
} // namespace

// L1: on the six inharmonic models Spread is one interval between neighbours, 0 to 12 semitones: at 7/12 of the knob
// each slot sits a fifth over the last (root x 2^(7k/12)), not on the harmonics. Metal at Character 0 is eight sines.
void testSpreadInterval()
{
    testName = "spread interval";
    Run r;
    r.engine.set (ParamId::model, 4.0f);
    r.engine.set (ParamId::character, 0.0f);
    r.engine.set (ParamId::spread, 7.0f / 12.0f);
    r.engine.set (ParamId::springMix, 0.0f);
    r.engine.set (ParamId::f1Cutoff, 1.0f);
    r.engine.set (ParamId::f2Cutoff, 1.0f);
    r.engine.set (ParamId::envMode, 1.0f);
    r.engine.noteOn (45, 1.0f); // A2, 110 Hz
    r.play (96000);
    const size_t a = 48000, b = 96000;
    const double root = toneAt (r.left, a, b, 110.0, 48000.0);
    for (int k = 0; k < 8; ++k)
    {
        const double hz = 110.0 * std::pow (2.0, 7.0 * k / 12.0);
        const double at = toneAt (r.left, a, b, hz, 48000.0);
        const double off = std::max (toneAt (r.left, a, b, hz * std::pow (2.0, 0.5 / 12.0), 48000.0),
                                     toneAt (r.left, a, b, hz * std::pow (2.0, -0.5 / 12.0), 48000.0));
        check (at > 0.3 * root && at > 20.0 * off, "slot %d at %.1f Hz (%.4f; a quarter tone off %.5f; the root %.4f)", k, hz, at, off, root);
    }
    const double third = toneAt (r.left, a, b, 330.0, 48000.0);
    check (third < 0.02 * root, "no third harmonic: the stack is not harmonic (%.5f against %.4f)", third, root);
}

// L2: past about 87 % of Resonance a filter holds a tone at its cutoff with nothing playing into it, started by a fixed
// seed, at a level that stays put whatever the cutoff; the VCA closed, the instance rests. At 85 % it stays silent. The
// level is calibrated against the demo (../Plans/echelon-lineage-check.md): its self-sustaining patches run 0.9-6.9 dB
// over their moments without the tone, so the tone alone sits in that range over Init's held note, the same settings
// but the oscillators on and the resonance at Init's.
void testSelfOscillation()
{
    testName = "self-oscillation";
    double noteRms = 0.0;
    {
        Run r;
        r.engine.set (ParamId::springMix, 0.0f);
        r.engine.set (ParamId::envMode, 1.0f);
        r.engine.noteOn (60, 1.0f);
        r.play (96000);
        noteRms = r.rms (72000, 96000);
    }
    for (double hz : { 120.0, 1000.0, 6000.0 })
        for (float resonance : { 0.85f, 1.0f })
        {
            Run r;
            r.engine.set (ParamId::oscLevel, 0.0f);
            r.engine.set (ParamId::percLevel, 0.0f);
            r.engine.set (ParamId::springMix, 0.0f);
            r.engine.set (ParamId::envMode, 1.0f);
            r.engine.set (ParamId::decayRelease, 0.2f);
            r.engine.set (ParamId::keyTrack, 0.0f);
            r.engine.set (ParamId::envToF1, 0.0f);
            r.engine.set (ParamId::f1Cutoff, cutoffKnob ((float) hz));
            r.engine.set (ParamId::f1Resonance, resonance);
            r.engine.set (ParamId::f2Cutoff, 1.0f);
            r.engine.noteOn (60, 1.0f);
            r.play (96000);
            if (resonance < 0.9f)
            {
                check (r.peak (0) == 0.0f, "%.0f Hz at 85 %%: silent (%g)", hz, r.peak (0));
                continue;
            }
            const double f = crossingHz (r.left, 48000, 96000, 48000.0), early = r.rms (48000, 72000), late = r.rms (72000, 96000);
            check (std::fabs (cents (f, hz)) < 25.0, "%.0f Hz at 100 %%: a tone at %.1f Hz (%+.1f cents)", hz, f, cents (f, hz));
            const double over = 20.0 * std::log10 (late / noteRms);
            check (over > 0.9 && over < 6.9 && std::fabs (late / early - 1.0) < 0.02,
                   "%.0f Hz: a steady level, 0.9-6.9 dB over Init's held note (RMS %.4f then %.4f, %+.1f dB over %.4f)", hz, early, late, over, noteRms);
            r.engine.noteOff (60);
            r.play (48000 * 3);
            check (r.engine.resting() && r.peak (96000 + 48000 * 2) == 0.0f, "%.0f Hz: the VCA closed, it rests (%d, %g)", hz,
                   (int) r.engine.resting(), r.peak (96000 + 48000 * 2));
        }
}

// 0.4.8: Filter Style, Filter Drive and Reso Comp. A held C3 saw (Strings, one slot) into F1, its resonance measured
// against the fundamental: Analog holds the peak down against Digital (0.4.7's filter), Hot more, Filter Drive more
// again where the cutoff leaves it room; Reso Comp lifts the fundamental and takes the peak down. Small signals pass
// Analog as Digital; Digital's Drive moves nothing under the top fifth of Resonance; from 90 % on every style holds L2's
// tone, and Drive lowers it as a louder input would.
void testFilterStyle()
{
    testName = "filter style";
    const double f0 = 440.0 * std::exp2 ((48 - 69) / 12.0);
    struct Take
    {
        double peakOverRoot, root, peak, rms;
        std::vector<float> left;
    };
    // F1 at `cutoff`, the harmonic nearest it as the peak.
    auto hold = [&] (float style, float drive, float comp, float res, float cutoff, float osc = 1.0f, float res2 = 0.1f) {
        Run r;
        r.engine.set (ParamId::model, 1.0f);
        r.engine.set (ParamId::spread, 0.0f);
        r.engine.set (ParamId::oscLevel, osc);
        r.engine.set (ParamId::springMix, 0.0f);
        r.engine.set (ParamId::envMode, 1.0f);
        r.engine.set (ParamId::f1Cutoff, cutoff);
        r.engine.set (ParamId::f1Resonance, res);
        r.engine.set (ParamId::f2Resonance, res2);
        r.engine.set (ParamId::filterStyle, style);
        r.engine.set (ParamId::filterDrive, drive);
        r.engine.set (ParamId::resoComp, comp);
        r.engine.noteOn (48, 1.0f);
        r.play (48000 * 2);
        const double h = std::round (cutoffHz (cutoff) / f0);
        const double root = toneAt (r.left, 48000, 96000, f0, 48000.0), peak = toneAt (r.left, 48000, 96000, h * f0, 48000.0);
        return Take { 20.0 * std::log10 (peak / root), 20.0 * std::log10 (root), 20.0 * std::log10 (peak), r.rms (48000, 96000), r.left };
    };
    // 1.26 kHz, Resonance 70 % (measured: Digital -33.8, Analog -34.5, Hot -36.4 dB; Reso Comp: the root +3.6, the
    // peak -5.9 dB).
    {
        const Take d = hold (0, 0, 0, 0.7f, 0.6f), a = hold (1, 0, 0, 0.7f, 0.6f), h = hold (2, 0, 0, 0.7f, 0.6f), c = hold (0, 0, 1, 0.7f, 0.6f);
        check (a.peakOverRoot < d.peakOverRoot - 0.3 && h.peakOverRoot < a.peakOverRoot - 1.0,
               "1.26 kHz, 70 %%: the peak over the root, Digital %.2f, Analog %.2f, Hot %.2f dB", d.peakOverRoot, a.peakOverRoot, h.peakOverRoot);
        check (std::fabs (20.0 * std::log10 (h.rms / d.rms)) < 0.2, "Hot keeps the level (%+.2f dB)", 20.0 * std::log10 (h.rms / d.rms));
        check (c.root - d.root > 3.0 && c.peak - d.peak < -5.0, "Reso Comp: the root %+.2f dB, the peak %+.2f dB", c.root - d.root, c.peak - d.peak);
    }
    // Filter Drive is the level into the saturation: under 80 % Resonance, Analog at 50 % is Hot and Hot at 50 % is
    // Analog at 100 %, to the sample. At 317 Hz, where the cutoff leaves it room, it shapes the low end (Analog's third
    // harmonic, measured: -25.4 dB, -19.5 driven).
    {
        const Take a = hold (1, 0, 0, 0.7f, 0.4f), ad = hold (1, 1, 0, 0.7f, 0.4f), a5 = hold (1, 0.5f, 0, 0.7f, 0.4f), h = hold (2, 0, 0, 0.7f, 0.4f),
                   h5 = hold (2, 0.5f, 0, 0.7f, 0.4f);
        check (a5.left == h.left && h5.left == ad.left, "Drive is the level into the saturation: Analog at 50 %% is Hot, Hot at 50 %% Analog at 100 %%");
        const double third = toneAt (a.left, 48000, 96000, 3.0 * f0, 48000.0), thirdDriven = toneAt (ad.left, 48000, 96000, 3.0 * f0, 48000.0);
        check (20.0 * std::log10 (thirdDriven / third) > 3.0, "317 Hz: Drive raises Analog's third harmonic %+.1f dB", 20.0 * std::log10 (thirdDriven / third));
    }
    // Reso Comp with no resonance on either filter: nothing to lift, to the sample.
    check (hold (0, 0, 1, 0.0f, 0.6f, 1.0f, 0.0f).left == hold (0, 0, 0, 0.0f, 0.6f, 1.0f, 0.0f).left, "Reso Comp at Resonance 0: nothing moves");
    // F2 on its own, F1 open (at 20 kHz its knee is faded out): Hot rounds F2's peak as it does F1's (measured: Digital
    // -33.73, Hot -35.01 dB). Then Hot switched back to Digital while the note sounds: Digital's peak again (measured: to
    // 0.001 dB), as if Hot had never been on (the knees go with it). Then Reso Comp up and back down: its shelf stops
    // once its gains are back.
    {
        auto f2Take = [&] (float style, float styleAfter, float comp, bool& compStopped) {
            Run r;
            r.engine.set (ParamId::model, 1.0f);
            r.engine.set (ParamId::spread, 0.0f);
            r.engine.set (ParamId::springMix, 0.0f);
            r.engine.set (ParamId::envMode, 1.0f);
            r.engine.set (ParamId::f1Cutoff, 1.0f);
            r.engine.set (ParamId::f1Resonance, 0.1f);
            r.engine.set (ParamId::f2Cutoff, 0.6f);
            r.engine.set (ParamId::f2Resonance, 0.7f);
            r.engine.set (ParamId::filterStyle, style);
            r.engine.set (ParamId::resoComp, comp);
            r.engine.noteOn (48, 1.0f);
            r.play (24000);
            r.engine.set (ParamId::filterStyle, styleAfter);
            r.engine.set (ParamId::resoComp, 0.0f);
            r.play (24000);
            compStopped = ! r.engine.resoCompWorking();
            r.play (48000);
            const double h = std::round (cutoffHz (0.6f) / f0);
            return 20.0 * std::log10 (toneAt (r.left, 48000, 96000, h * f0, 48000.0) / toneAt (r.left, 48000, 96000, f0, 48000.0));
        };
        bool stopped = false, compStopped = false;
        const double digital = f2Take (0, 0, 0, stopped), hot = f2Take (2, 2, 0, stopped), back = f2Take (2, 0, 0, stopped);
        f2Take (0, 0, 1, compStopped);
        check (hot < digital - 1.0, "F2 alone, F1 open: the peak over the root, Digital %.2f, Hot %.2f dB", digital, hot);
        check (std::fabs (back - digital) < 0.05, "Hot then Digital: Digital's peak over the root (%+.3f dB off it)", back - digital);
        check (compStopped, "Reso Comp back at 0: its shelf stops within half a second");
    }
    // Small signals: Analog as Digital.
    {
        const Take a = hold (0, 0, 0, 0.7f, 0.6f, 0.02f), b = hold (1, 0, 0, 0.7f, 0.6f, 0.02f);
        double d = 0.0, all = 0.0;
        for (size_t i = 0; i < a.left.size(); ++i)
            d += ((double) a.left[i] - b.left[i]) * ((double) a.left[i] - b.left[i]), all += (double) a.left[i] * a.left[i];
        check (10.0 * std::log10 (d / all) < -80.0, "quiet, Analog off Digital by %.1f dB", 10.0 * std::log10 (d / all));
    }
    // Digital's Drive at 80 % Resonance (its saturation not yet in): to the sample.
    {
        const Take a = hold (0, 0, 0, 0.8f, 0.6f), b = hold (0, 1, 0, 0.8f, 0.6f);
        check (a.left == b.left, "Digital at 80 %%: Drive moves nothing");
    }
    // The top of Resonance: L2's tone whatever the style, Drive lowering it 12 dB at its top.
    for (double hz : { 250.0, 2000.0 })
        for (float resonance : { 0.9f, 1.0f })
        {
            double f[4], level[4];
            std::vector<float> digital;
            bool same = true;
            const float settings[4][2] = { { 0, 0 }, { 1, 0 }, { 2, 0 }, { 0, 1 } };
            for (int v = 0; v < 4; ++v)
            {
                Run r;
                r.engine.set (ParamId::oscLevel, 0.0f);
                r.engine.set (ParamId::percLevel, 0.0f);
                r.engine.set (ParamId::springMix, 0.0f);
                r.engine.set (ParamId::envMode, 1.0f);
                r.engine.set (ParamId::f1Cutoff, cutoffKnob ((float) hz));
                r.engine.set (ParamId::f1Resonance, resonance);
                r.engine.set (ParamId::filterStyle, settings[v][0]);
                r.engine.set (ParamId::filterDrive, settings[v][1]);
                r.engine.noteOn (60, 1.0f);
                r.play (96000);
                f[v] = crossingHz (r.left, 48000, 96000, 48000.0), level[v] = r.rms (72000, 96000);
                if (v == 0)
                    digital = r.left;
                else if (v < 3 && resonance > 0.95f)
                    same &= r.left == digital;
            }
            check (std::fabs (cents (f[1], f[0])) < 1.0 && std::fabs (cents (f[2], f[0])) < 1.0 && std::fabs (20.0 * std::log10 (level[2] / level[0])) < 0.1,
                   "%.0f Hz at %.0f %%: Analog %+.2f cents, Hot %+.2f cents, %+.2f dB off Digital", hz, 100.0 * resonance, cents (f[1], f[0]),
                   cents (f[2], f[0]), 20.0 * std::log10 (level[2] / level[0]));
            check (same, "%.0f Hz at %.0f %%: Analog and Hot are Digital to the sample", hz, 100.0 * resonance);
            const double drop = 20.0 * std::log10 (level[3] / level[0]);
            check (std::fabs (cents (f[3], f[0])) < 1.0 && drop < -11.0 && drop > -13.0, "%.0f Hz at %.0f %%: Drive at its top, %+.2f cents, %+.2f dB", hz,
                   100.0 * resonance, cents (f[3], f[0]), drop);
        }
}

// L2: a loop running away holds at about the same level wherever it runs away: in the filters' passband, at a resonant
// peak, at 20 kHz with the cutoffs at the top (alone, at a resonant peak no louder than in the passband). Measured as
// the demo was, with the voice playing and without the tone: Init's held note with Return at 100 % runs 0.9-6.9 dB over
// the note with no return (with Init's spring; a wetter, longer spring raises it more, the limit being on the loop).
// And the limiter comes in without a step: Return just over 75 % sounds as Return 75 % does.
void testRunawayLevel()
{
    testName = "runaway level";
    auto drone = [] (Run& r, float osc, float ret) {
        r.engine.set (ParamId::envMode, 2.0f);
        r.engine.set (ParamId::oscLevel, osc);
        r.engine.set (ParamId::springReturn, ret);
    };
    for (float cutoff : { 1.0f, 0.7f, 0.5f })
    {
        double note[2] = {}, passband = 0.0;
        for (int withLoop = 0; withLoop < 2; ++withLoop)
        {
            Run r; // the note through the same cutoffs, without the return and with it at the top
            drone (r, 0.7f, withLoop ? 1.0f : 0.0f);
            r.engine.set (ParamId::f1Cutoff, cutoff), r.engine.set (ParamId::f2Cutoff, cutoff);
            r.engine.noteOn (48, 1.0f);
            r.play (48000 * 12);
            note[withLoop] = r.rms (48000 * 10, 48000 * 12);
        }
        const double over = 20.0 * std::log10 (note[1] / note[0]);
        check (over > 0.9 && over < 6.9, "cutoff %.0f Hz: with the loop running away the note holds %+.1f dB over the note without it (RMS %.4f, %.4f)",
               cutoffHz (cutoff), over, note[1], note[0]);
        for (float resonance : { 0.1f, 0.5f, 0.7f })
        {
            Run r;
            drone (r, 0.0f, 1.0f);
            r.engine.set (ParamId::f1Cutoff, cutoff), r.engine.set (ParamId::f2Cutoff, cutoff);
            r.engine.set (ParamId::f1Resonance, resonance), r.engine.set (ParamId::f2Resonance, resonance);
            r.engine.noteOn (48, 1.0f);
            r.play (48000 * 12);
            const double level = r.rms (48000 * 10, 48000 * 12);
            if (resonance < 0.2f)
                passband = level, check (level > 0.01, "cutoff %.0f Hz, resonance 10 %%: alone, the loop runs away (RMS %.4f)", cutoffHz (cutoff), level);
            else
                check (level > 0.003 && level < 1.12 * passband,
                       "cutoff %.0f Hz, resonance %.0f %%: at the resonant peak no louder than in the passband (RMS %.4f, %.4f)", cutoffHz (cutoff),
                       100.0 * resonance, level, passband);
        }
    }
    // 0.4.8: with Reso Comp at the top lifting the low end (the bound counts its lift), the same, Hot and Analog driven
    // as well (their saturation only lowers the filters' gain). And the loop's level stays its own within 4.5 dB: Reso
    // Comp lifts an octave under the peak it runs away at (measured at 70 %: -3.1 dB, Hot driven +3.7; -8.6 when the
    // limit also took the lift off).
    for (const auto style : { std::array<float, 2> { 0, 0 }, std::array<float, 2> { 2, 1 } })
    {
        double passband = 0.0;
        for (float resonance : { 0.1f, 0.5f, 0.7f })
        {
            double level[2];
            float top = 0.0f;
            for (int comp = 0; comp < 2; ++comp)
            {
                Run r;
                drone (r, 0.0f, 1.0f);
                r.engine.set (ParamId::f1Cutoff, 0.5f), r.engine.set (ParamId::f2Cutoff, 0.5f);
                r.engine.set (ParamId::f1Resonance, resonance), r.engine.set (ParamId::f2Resonance, resonance);
                r.engine.set (ParamId::resoComp, (float) comp);
                r.engine.set (ParamId::filterStyle, style[0]), r.engine.set (ParamId::filterDrive, style[1]);
                r.engine.noteOn (48, 1.0f);
                r.play (48000 * 12);
                level[comp] = r.rms (48000 * 10, 48000 * 12), top = r.peak (0);
            }
            if (resonance < 0.2f)
                passband = level[1];
            check (level[1] > 0.003 && level[1] < 1.12 * std::max (passband, 0.01) && top < 1.0f,
                   "Reso Comp, style %.0f drive %.0f, resonance %.0f %%: the loop held (RMS %.4f, passband %.4f, peak %.3f)", style[0], style[1],
                   100.0 * resonance, level[1], passband, top);
            const double moved = 20.0 * std::log10 (level[1] / level[0]);
            check (std::fabs (moved) < 4.5, "Reso Comp, style %.0f drive %.0f, resonance %.0f %%: the runaway's level its own (%+.2f dB)", style[0],
                   style[1], 100.0 * resonance, moved);
        }
    }
    // An eight-note chord at full Osc Level at Return 75 % and just past it, where the loop cannot run away yet: the
    // limiter, coming in, leaves the level alone.
    double at[2] = {};
    for (int i = 0; i < 2; ++i)
    {
        Run r;
        r.engine.set (ParamId::playMode, 1.0f);
        r.engine.set (ParamId::oscLevel, 1.0f);
        r.engine.set (ParamId::springMix, 0.5f);
        r.engine.set (ParamId::springReturn, i == 0 ? 0.75f : 0.7525f);
        for (int key : { 36, 43, 48, 52, 55, 59, 62, 64 })
            r.engine.noteOn (key, 1.0f);
        r.play (48000 * 4);
        at[i] = r.rms (48000 * 2, 48000 * 4);
    }
    check (std::fabs (20.0 * std::log10 (at[1] / at[0])) < 0.01, "Return 75 %% to 75.25 %%: no step where the limiter comes in (RMS %.4f, %.4f)",
           at[0], at[1]);
}

// L3: in Drone the latch holds the VCA at the latching note's level while the envelope runs on as AD, so a new note
// starts the envelope again (it moves F1 through Env to F1) and leaves the level alone. Organ at Spread 0: one sine.
void testDroneHold()
{
    testName = "drone hold";
    auto drone = [] (Run& r, float envToF1, float cutoff) {
        r.engine.set (ParamId::spread, 0.0f);
        r.engine.set (ParamId::character, 0.0f);
        r.engine.set (ParamId::springMix, 0.0f);
        r.engine.set (ParamId::attack, 0.0f);
        r.engine.set (ParamId::decayRelease, 0.3f); // a 60 ms decay
        r.engine.set (ParamId::keyTrack, 0.0f);
        r.engine.set (ParamId::envToF1, envToF1);
        r.engine.set (ParamId::f1Cutoff, cutoff);
        r.engine.set (ParamId::envMode, 2.0f);
    };
    {
        Run r;
        drone (r, 0.0f, 1.0f);
        r.engine.noteOn (48, 0.6f);
        r.play (24000);
        const double before = r.rms (12000, 24000);
        r.engine.noteOn (55, 1.0f); // louder: the level stays the latch's, through the new envelope's peak and after it
        r.play (24000);
        const double peak = r.rms (24000 + 48, 24000 + 720), after = r.rms (36000, 48000);
        // (At the peak, 3 %: the note's percussion gate shares the VCA, so the oscillators meet the mixer's clip a little
        // lower for those milliseconds, the Perc-only rule's way. The envelope opening the VCA would add 47 %.)
        check (r.engine.droneLatched() && std::fabs (peak / before - 1.0) < 0.03 && std::fabs (after / before - 1.0) < 0.01,
               "a new note leaves the level (RMS %.4f, then %.4f at the envelope's peak, %.4f after)", before, peak, after);
    }
    {
        Run r;
        drone (r, 0.6f, cutoffKnob (80.0f));
        r.engine.noteOn (60, 0.8f);
        r.play (24000);
        const double closed = r.rms (19200, 24000);
        r.engine.noteOn (62, 0.8f);
        r.play (24000);
        const double opened = r.rms (24000 + 48, 24000 + 720); // 1-15 ms after the note
        check (opened > 3.0 * closed, "a new note opens F1 again (RMS %.4f, then %.4f just after the note)", closed, opened);
        check (r.rms (48000 - 4800, 48000) < 1.5 * closed, "and it closes as the envelope decays (%.4f)", r.rms (48000 - 4800, 48000));
    }
}

// L4: the thump starts ten times over its final pitch and falls back with a time constant of 40 ms. Perc only, Perc
// Tone 0 (the thump alone), the filters open; its final pitch is the note's (Perc Pitch 0).
void testPercFall()
{
    testName = "perc fall";
    Run r;
    r.engine.set (ParamId::oscLevel, 0.0f);
    r.engine.set (ParamId::percLevel, 1.0f);
    r.engine.set (ParamId::percTone, 0.0f);
    r.engine.set (ParamId::percDecay, 1.0f);
    r.engine.set (ParamId::percPitch, 0.0f);
    r.engine.set (ParamId::springMix, 0.0f);
    r.engine.set (ParamId::f1Cutoff, 1.0f);
    r.engine.set (ParamId::f2Cutoff, 1.0f);
    r.engine.noteOn (33, 1.0f); // A1, 55 Hz
    r.play (24000);
    for (double ms : { 20.0, 40.0, 80.0, 120.0, 300.0 })
    {
        const double expected = 55.0 * (1.0 + 9.0 * std::exp (-ms / 40.0));
        const size_t at = (size_t) (ms * 48.0), half = (size_t) (48000.0 / expected); // a window of about two periods
        const double f = crossingHz (r.left, at - half, at + half, 48000.0);
        check (std::fabs (cents (f, expected)) < 60.0, "at %.0f ms: %.1f Hz, expected %.1f (%+.0f cents)", ms, f, expected, cents (f, expected));
    }
}

// --- The sequencer (0.3.0) -----------------------------------------------------------------------------------------
// The engine as a host plays it: each block starts with the host's transport from `place` (none: the host stands
// still), and every clock is noted with the step it played and whether it sounded.
struct Song
{
    struct Clock
    {
        int64_t frame;
        int step;
        bool sounded;
        bool operator== (const Clock& o) const { return frame == o.frame && step == o.step && sounded == o.sounded; }
    };
    using Place = std::pair<bool, double>;
    Run run;
    double bpm = 120.0;
    uint32_t block = 128;
    std::function<Place (int64_t)> place;
    std::vector<Clock> clocks;
    explicit Song (double rate = 48000.0) : run (rate) {}
    Engine& e() { return run.engine; }
    void play (int64_t frames)
    {
        uint32_t seen = run.engine.clocks();
        while (frames > 0)
        {
            const uint32_t n = (uint32_t) std::min<int64_t> (block, frames);
            const Place p = place ? place ((int64_t) run.now()) : Place { false, 0.0 };
            run.engine.transport (p.first, p.second, bpm, n);
            run.play (n);
            const uint32_t now = run.engine.clocks();
            if (now - seen > 1)
                check (false, "one clock a block at most (%u in the block at %zu)", now - seen, run.now() - n);
            if (now != seen)
                clocks.push_back ({ run.engine.lastClockFrame(), run.engine.currentStep(), run.engine.lastClockSounded() });
            seen = now;
            frames -= n;
        }
    }
    // Play Mode Sequence with Seq Run on, the spring out of the way.
    void sequence (bool free)
    {
        e().set (ParamId::springMix, 0.0f);
        e().set (ParamId::playMode, 2.0f);
        e().set (ParamId::seqSync, free ? 1.0f : 0.0f);
        e().set (ParamId::seqRun, 1.0f);
    }
    // The song from the top at this tempo, playing.
    void fromTop()
    {
        const double perFrame = bpm / 60.0 / run.engine.sampleRate();
        place = [perFrame] (int64_t f) { return Place { true, (double) f * perFrame }; };
    }
    std::vector<int> steps() const
    {
        std::vector<int> out;
        for (const auto& c : clocks)
            out.push_back (c.step);
        return out;
    }
};

bool clocksAt (const Song& s, std::initializer_list<int64_t> frames, std::initializer_list<int> steps)
{
    if (s.clocks.size() != frames.size())
        return false;
    size_t i = 0;
    auto st = steps.begin();
    for (int64_t f : frames)
    {
        if (s.clocks[i].frame != f || (st != steps.end() && s.clocks[i].step != *st))
            return false;
        ++i;
        if (st != steps.end())
            ++st;
    }
    return true;
}

// Free sync: a step every 6000 frames at 120 BPM in sixteenths, from the frame Seq Run goes on; gates of half the
// swung interval; Seq Rate and Clock Div.
void testSequencerClock()
{
    testName = "sequencer clock";
    {
        Song s;
        s.sequence (true);
        check (s.e().needsProcess(), "the own clock keeps the plug-in awake");
        s.play (48001);
        check (clocksAt (s, { 0, 6000, 12000, 18000, 24000, 30000, 36000, 42000, 48000 }, { 0, 1, 2, 3, 4, 5, 6, 7, 0 }),
               "steps 1-8 then 1, 6000 frames apart (%zu clocks)", s.clocks.size());
        bool all = true;
        for (const auto& c : s.clocks)
            all &= c.sounded;
        check (all, "every step sounds at Chance 100 %%");
    }
    {
        // Heard too: with the shortest attack and release the voice holds to 3000, then falls silent.
        Song s;
        s.e().set (ParamId::attack, 0.0f);
        s.e().set (ParamId::decayRelease, 0.0f);
        s.sequence (true);
        s.play (2999);
        check (s.e().stepGateOpen(), "a step's gate is open at 2999");
        s.play (2);
        check (! s.e().stepGateOpen(), "and closed by 3000, half the interval");
        s.play (2999);
        const double held = s.run.rms (500, 1400), late = s.run.rms (2000, 2900), after = s.run.rms (4000, 5900);
        check (late > 0.7 * held && after < 0.1 * held, "the voice holds through the gate and lets go after it (%.4f, %.4f, %.4f)", held,
               late, after);
    }
    {
        // Swing 75 %: the second of each pair three quarters of the way through the pair, each gate half its own interval.
        Song s;
        s.e().set (ParamId::swing, 0.75f);
        s.sequence (true);
        s.play (4499);
        const bool longOpen = s.e().stepGateOpen();
        s.play (2);
        const bool longShut = ! s.e().stepGateOpen();
        s.play (10499 - 4501);
        const bool shortOpen = s.e().stepGateOpen();
        s.play (2);
        const bool shortShut = ! s.e().stepGateOpen();
        s.play (24001 - 10501);
        check (longOpen && longShut && shortOpen && shortShut, "swung gates: 4500 then 1500 frames");
        check (clocksAt (s, { 0, 9000, 12000, 21000, 24000 }, {}), "swung clocks at 0, 9000, 12000, 21000, 24000");
    }
    {
        // 90 BPM in eighths: 16000 frames.
        Song s;
        s.e().set (ParamId::seqRate, 90.0f);
        s.e().set (ParamId::clockDiv, 3.0f);
        s.sequence (true);
        s.play (32001);
        check (clocksAt (s, { 0, 16000, 32000 }, { 0, 1, 2 }), "Seq Rate 90, Clock Div 1/8");
    }
    {
        // A Perc step from silence: the hit sounds from a resting instrument, no gate held.
        Song s;
        s.e().set (ParamId::percLevel, 1.0f);
        s.e().set (ParamId::springMix, 0.0f);
        s.e().set (ParamId::playMode, 2.0f);
        s.e().set (ParamId::seqSync, 1.0f);
        for (int k = 0; k < 8; ++k)
            s.e().set (ParamId::stepGate (k), 2.0f);
        s.play (96000);
        check (s.e().resting(), "rests first");
        s.e().set (ParamId::seqRun, 1.0f);
        s.play (6000);
        check (s.run.peak (96000, 98000) > 0.05f && ! s.e().stepGateOpen(), "a Perc step from silence (%.3f)", s.run.peak (96000, 98000));
    }
    {
        // Reset: the next clock plays step 1.
        Song s;
        s.sequence (true);
        s.play (13000);
        s.e().sequenceReset();
        s.play (12001);
        check (clocksAt (s, { 0, 6000, 12000, 18000, 24000 }, { 0, 1, 2, 0, 1 }), "Reset: step 1 next");
    }
    {
        // Seq Run off: the sequence stops where it is and its gate lets go; on again, its own clock starts from step 1.
        Song s;
        s.sequence (true);
        s.play (7000);
        s.e().set (ParamId::seqRun, 0.0f);
        check (! s.e().stepGateOpen() && ! s.e().needsProcess(), "Run off releases the gate and lets the plug-in sleep");
        s.play (20000);
        s.e().set (ParamId::seqRun, 1.0f);
        s.play (6001);
        check (clocksAt (s, { 0, 6000, 27000, 33000 }, { 0, 1, 0, 1 }), "Run on again: from step 1");
    }
}

// Length, Direction, Chance; Chance and Random drawn from the song's place, so a loop plays the same each time.
void testDirections()
{
    testName = "directions";
    auto stepsOf = [] (int direction, int length, int clocks) {
        Song s;
        s.e().set (ParamId::direction, (float) direction);
        s.e().set (ParamId::length, (float) length);
        s.sequence (true);
        s.play ((int64_t) (clocks - 1) * 6000 + 1);
        return s.steps();
    };
    check (stepsOf (0, 4, 6) == std::vector<int> { 0, 1, 2, 3, 0, 1 }, "Forward, Length 4");
    check (stepsOf (1, 4, 6) == std::vector<int> { 0, 3, 2, 1, 0, 3 }, "Reverse");
    check (stepsOf (2, 4, 8) == std::vector<int> { 0, 1, 2, 3, 2, 1, 0, 1 }, "Ping-Pong, its ends once");
    check (stepsOf (2, 1, 3) == std::vector<int> { 0, 0, 0 }, "Ping-Pong, Length 1");
    const auto random = stepsOf (3, 4, 32);
    bool inRange = true;
    for (int x : random)
        inRange &= x >= 0 && x < 4;
    check (inRange && std::set<int> (random.begin(), random.end()).size() > 2 && random == stepsOf (3, 4, 32), "Random: within the length, the same each run");
    // Chance 50 %: about half sound, the same ones each run; the playhead moves on either way.
    auto chance = [] {
        Song s;
        s.e().set (ParamId::chance, 0.5f);
        s.sequence (true);
        s.play (63 * 6000 + 1);
        return s.clocks;
    };
    const auto a = chance();
    int sounded = 0;
    bool forward = a.size() == 64;
    for (size_t i = 0; i < a.size(); ++i)
        sounded += a[i].sounded, forward &= a[i].step == (int) (i % 8);
    check (sounded > 16 && sounded < 48 && forward, "Chance 50 %%: %d of 64 sound, the playhead moving on", sounded);
    check (a == chance(), "the same ones each run");
    // A host loop of one bar, played three times: Random and Chance give the same pass each time.
    Song s;
    s.e().set (ParamId::chance, 0.6f);
    s.e().set (ParamId::direction, 3.0f);
    s.sequence (false);
    s.place = [] (int64_t f) { return Song::Place { true, std::fmod ((double) f / 24000.0, 4.0) }; };
    s.play (3 * 96000);
    bool same = s.clocks.size() == 48;
    for (size_t i = 16; same && i < 48; ++i)
        same = s.clocks[i].frame - s.clocks[i % 16].frame == (int64_t) (i / 16) * 96000 && s.clocks[i].step == s.clocks[i % 16].step
               && s.clocks[i].sounded == s.clocks[i % 16].sounded;
    check (same, "a looped bar plays the same pass each time (%zu clocks)", s.clocks.size());
}

// Host sync: Play from the top and from the middle of the song, a Stop, a locate, a loop told a block late, the song's
// place a little off a straight line, a Clock Div change on a step.
void testHostClock()
{
    testName = "host clock";
    {
        Song s;
        s.sequence (false);
        s.play (12800);
        check (s.clocks.empty() && ! s.e().needsProcess(), "the host stopped: nothing plays, nothing keeps it awake");
        // Play from beat 5: clock 20, step 5.
        const int64_t at = 12800;
        s.place = [at] (int64_t f) { return Song::Place { true, 5.0 + (double) (f - at) / 24000.0 }; };
        s.play (6001);
        check (clocksAt (s, { 12800, 18800 }, { 4, 5 }), "Play from beat 5 plays step 5 at once");
        // A Stop releases the gate at once and nothing more plays.
        s.place = [] (int64_t) { return Song::Place { false, 5.3 }; };
        s.play (128);
        check (! s.e().stepGateOpen() && ! s.e().sequencePlaying(), "a Stop releases the gate");
        s.play (24000);
        check (s.clocks.size() == 2, "and nothing more plays");
    }
    {
        // Play from beat 5.1: past the step's start by more than a block, so the next step (at 5.25) comes first.
        Song s;
        s.sequence (false);
        s.place = [] (int64_t f) { return Song::Place { true, 5.1 + (double) f / 24000.0 }; };
        s.play (3601);
        check (clocksAt (s, { 3600 }, { 5 }), "Play from beat 5.1: step 6 at beat 5.25");
    }
    {
        // A locate from beat 2 to beat 10: one clock on the frame, step 1 (clock 40), then on from there.
        Song s;
        s.sequence (false);
        s.place = [] (int64_t f) { return Song::Place { true, f < 48000 ? (double) f / 24000.0 : 10.0 + (double) (f - 48000) / 24000.0 }; };
        s.play (54001);
        check (clocksAt (s, { 0, 6000, 12000, 18000, 24000, 30000, 36000, 42000, 48000, 54000 }, { 0, 1, 2, 3, 4, 5, 6, 7, 0, 1 }),
               "a locate to beat 10 lines up at once");
    }
    {
        // A one-bar loop at 44.1 kHz: its end (88200) falls inside a block, so the host tells the wrap a block late. The
        // step played on the loop's end is the loop's first; the next block lines up with it without playing it again.
        Song s (44100.0);
        s.sequence (false);
        s.place = [] (int64_t f) { return Song::Place { true, std::fmod ((double) f * 2.0 / 44100.0, 4.0) }; };
        s.play (3 * 88200);
        bool same = s.clocks.size() == 48;
        for (size_t i = 16; same && i < 48; ++i)
            same = s.clocks[i].frame - s.clocks[i % 16].frame == (int64_t) (i / 16) * 88200 && s.clocks[i].step == s.clocks[i % 16].step;
        check (same, "a loop told a block late plays each pass the same, once (%zu clocks)", s.clocks.size());
    }
    {
        // The song's place up to 0.002 of a quarter off a straight line, a step back now and then: no step twice, none
        // missed, each within 50 frames of its place.
        Song s;
        s.sequence (false);
        s.place = [] (int64_t f) {
            const double jitter = f == 0 ? 0.0 : 0.002 * std::sin ((double) f * 0.0137);
            return Song::Place { true, (double) f / 24000.0 + jitter };
        };
        s.play (8 * 24000 - 100); // the 33rd clock (beat 8) can come up to 48 frames early
        bool ok = s.clocks.size() == 32;
        for (size_t i = 0; ok && i < s.clocks.size(); ++i)
            ok = s.clocks[i].step == (int) (i % 8) && std::llabs (s.clocks[i].frame - (int64_t) i * 6000) <= 50;
        check (ok, "jitter of 0.002: 32 clocks in order (%zu)", s.clocks.size());
    }
    {
        // Jitter just under the jump tolerance (a 64th note, 0.0625 of a quarter), forward and back: still followed as
        // drift, each step once, within the jitter of its place.
        Song s;
        s.sequence (false);
        s.place = [] (int64_t f) {
            const double jitter = f == 0 ? 0.0 : 0.03 * std::sin ((double) f * 0.0137);
            return Song::Place { true, (double) f / 24000.0 + jitter };
        };
        s.play (8 * 24000 - 900);
        bool ok = s.clocks.size() == 32;
        for (size_t i = 0; ok && i < s.clocks.size(); ++i)
            ok = s.clocks[i].step == (int) (i % 8) && std::llabs (s.clocks[i].frame - (int64_t) i * 6000) <= 0.03 * 24000 + 128;
        check (ok, "jitter of 0.03: 32 clocks in order (%zu)", s.clocks.size());
    }
    {
        // Clock Div to 1/8 on a step's frame (beat 2): that step plays once, then eighths. On a frame only the old grid
        // had a clock (beat 2.25), nothing plays until the new grid's next (2.5).
        Song s;
        s.sequence (false);
        s.fromTop();
        s.play (48000);
        s.e().set (ParamId::clockDiv, 3.0f);
        s.play (24001);
        check (s.clocks.size() == 11 && s.clocks[8].frame == 48000 && s.clocks[9].frame == 60000 && s.clocks[10].frame == 72000,
               "a Clock Div change on a step: that step, then eighths");
        Song t;
        t.sequence (false);
        t.fromTop();
        t.play (54000);
        t.e().set (ParamId::clockDiv, 3.0f);
        t.play (6001);
        check (t.clocks.size() == 10 && t.clocks[8].frame == 48000 && t.clocks.back().frame == 60000,
               "a change off the new grid: nothing until its next clock (%zu)", t.clocks.size());
    }
}

// The page's preview, the host stopped: its own clock at the host's tempo, Seq Run off; the host's Play takes the clock
// over at its place, one hit on that frame; the host's Stop ends it.
void testPreview()
{
    testName = "preview";
    Song s;
    s.e().set (ParamId::springMix, 0.0f);
    s.e().set (ParamId::playMode, 2.0f);
    s.play (1280);
    check (s.clocks.empty() && ! s.e().sequencePlaying(), "Run off, the host stopped: silent");
    s.e().previewPlay();
    check (s.e().previewPlaying() && s.e().needsProcess(), "the preview plays and keeps the plug-in awake");
    s.play (15360 - 1280);
    check (clocksAt (s, { 1280, 7280, 13280 }, { 0, 1, 2 }), "from step 1 at the host's tempo");
    const int64_t start = 15360;
    s.place = [start] (int64_t f) { return Song::Place { true, 8.0 + (double) (f - start) / 24000.0 }; };
    const uint32_t before = s.e().clocks();
    s.play (128);
    check (s.e().clocks() == before + 1 && s.e().lastClockFrame() == start && s.e().currentStep() == 0,
           "the host's Play: one hit on its frame, at its place");
    check (! s.e().previewPlaying() && s.e().sequencePlaying() && ! s.e().needsProcess(), "on the host's clock now");
    s.play (6000);
    check (s.e().currentStep() == 1 && s.e().lastClockFrame() == start + 6000, "and on with the song");
    s.place = [] (int64_t) { return Song::Place { false, 8.3 }; };
    s.play (128);
    check (! s.e().sequencePlaying() && ! s.e().stepGateOpen(), "the host's Stop ends it");
    const size_t n = s.clocks.size();
    s.play (24000);
    check (s.clocks.size() == n, "nothing more plays");
    // In Free sync the preview does nothing (Seq Run is the switch); a host Play without one plays nothing at Run off.
    Song f;
    f.e().set (ParamId::playMode, 2.0f);
    f.e().set (ParamId::seqSync, 1.0f);
    f.e().previewPlay();
    f.play (12800);
    check (f.clocks.empty(), "Free sync: no preview");
    Song h;
    h.e().set (ParamId::playMode, 2.0f);
    h.fromTop();
    h.play (24000);
    check (h.clocks.empty(), "Run off: the host's Play alone plays nothing");
}

// Audition in Sequence: a note plays its pad's step (the step's pitch, Gate Type and velocity, an octave a bank), the
// playhead and the pattern stay as they are, a Rest plays its voice.
void testAudition()
{
    testName = "audition";
    auto pitchOf = [] (int key) {
        Run r;
        r.engine.set (ParamId::playMode, 2.0f);
        holdNote (r, 0, 0.0f, key);
        return crossingHz (r.left, 48000, 96000, 48000.0);
    };
    check (std::fabs (cents (pitchOf (38), 329.628)) < 2.0, "pad 3 plays step 3: E4 (%.2f Hz)", pitchOf (38));
    check (std::fabs (cents (pitchOf (52), 523.251)) < 2.0, "pad 1 a bank up: C5 (%.2f Hz)", pitchOf (52));
    check (std::fabs (cents (pitchOf (44), 261.626)) < 2.0, "pad 9 repeats step 1 (%.2f Hz)", pitchOf (44));
    check (std::fabs (cents (pitchOf (35), 261.626)) < 2.0, "a bank down: step 8 an octave lower (%.2f Hz)", pitchOf (35));
    {
        Run r;
        r.engine.set (ParamId::playMode, 2.0f);
        r.engine.set (ParamId::quantize, 2.0f); // Major: step 4's 5 semitones stay, a 1 becomes 2
        r.engine.set (ParamId::stepPitch (3), 1.0f);
        holdNote (r, 0, 0.0f, 39);
        check (std::fabs (cents (crossingHz (r.left, 48000, 96000, 48000.0), 293.665)) < 2.0, "Quantize Major: +1 plays D4");
    }
    {
        // A Rest auditions its voice; a Perc step its hit alone.
        Run rest, perc;
        rest.engine.set (ParamId::stepGate (1), 0.0f);
        perc.engine.set (ParamId::stepGate (1), 2.0f);
        perc.engine.set (ParamId::percLevel, 1.0f);
        for (Run* r : { &rest, &perc })
        {
            r->engine.set (ParamId::playMode, 2.0f);
            r->engine.set (ParamId::springMix, 0.0f);
            r->engine.noteOn (37, 1.0f);
            r->play (48000);
        }
        check (rest.rms (24000, 48000) > 0.01, "a Rest auditions its voice (%.4f)", rest.rms (24000, 48000));
        check (perc.peak (0, 2400) > 0.05f && perc.rms (24000, 48000) < 1e-4, "a Perc step auditions its hit alone");
    }
    // While the pattern plays, auditions move neither the playhead nor what it plays.
    auto pattern = [] (bool audition) {
        Song s;
        s.sequence (true);
        for (int i = 0; i < 8; ++i)
        {
            if (audition)
                s.e().noteOn (36 + (i * 3) % 8, 0.9f);
            s.play (3700);
            if (audition)
                s.e().noteOff (36 + (i * 3) % 8);
        }
        return s.clocks;
    };
    check (pattern (true) == pattern (false), "auditions leave the playhead");
}

// Drone with the sequence (L3): the first step latches, later steps move the pitch, the hold keeps the level; Seq Run
// off leaves the latch.
void testDroneSequence()
{
    testName = "drone sequence";
    Song s;
    s.e().set (ParamId::envMode, 2.0f);
    s.sequence (true);
    s.play (3000);
    check (s.e().droneLatched() && s.e().dronePitch() == 60.0f, "the first step latches at C4");
    s.play (6000);
    check (s.e().droneLatched() && s.e().dronePitch() == 62.0f, "the next moves it to D4 (%.1f)", s.e().dronePitch());
    s.play (3000);
    const double a = s.run.rms (3000, 6000), b = s.run.rms (9000, 12000);
    check (b > 0.5 * a, "the level holds through the steps (%.4f, %.4f)", a, b);
    s.e().set (ParamId::seqRun, 0.0f);
    s.play (24000);
    check (s.e().droneLatched(), "Seq Run off leaves the latch");
}

// Copy Step, Paste to Step N, Undo Paste through the parameters.
void testClipboard()
{
    testName = "copy paste undo";
    Run r;
    StepClipboard c;
    auto value = [&r] (uint32_t id) { return r.engine.knobValue (id); };
    auto apply = [&] (const StepEdits& e) {
        for (int i = 0; i < e.count; ++i)
            r.engine.set (e.edit[i].id, e.edit[i].value), c.edited (e.edit[i].id, e.edit[i].value);
    };
    auto triple = [&] (int step) {
        return std::vector<float> { value (ParamId::stepPitch (step)), value (ParamId::stepGate (step)), value (ParamId::stepVelocity (step)) };
    };
    r.engine.set (ParamId::stepPitch (2), -5.5f);
    r.engine.set (ParamId::stepGate (2), 2.0f);
    r.engine.set (ParamId::stepVelocity (2), 0.3f);
    check (c.paste (4, value).count == 0, "nothing to paste before a copy");
    c.copy (2, value);
    const auto source = triple (2), target = triple (4);
    apply (c.paste (4, value));
    check (triple (4) == source && triple (2) == source && c.canUndo(), "Paste writes the three values; the source stays");
    apply (c.undo());
    check (triple (4) == target && ! c.canUndo() && c.undo().count == 0, "Undo restores the step once");
    apply (c.paste (4, value));
    c.edited (ParamId::stepPitch (4), -5.5f);
    check (c.canUndo(), "the host echoing the pasted value keeps the Undo");
    c.edited (ParamId::stepPitch (3), 1.0f);
    check (c.canUndo(), "an edit to another step keeps it");
    r.engine.set (ParamId::stepVelocity (4), 0.9f), c.edited (ParamId::stepVelocity (4), 0.9f);
    check (! c.canUndo(), "another edit to the pasted step ends it");
    apply (c.paste (5, value));
    c.loaded();
    check (! c.canUndo() && c.hasCopy(), "a load ends it; the copy stays");
}

// The three random LFO shapes: S&H holds a value a cycle, Smooth travels without jumps, Walk moves by at most 0.35 a
// cycle within -1..1; each the same every run.
void testRandomShapes()
{
    testName = "random shapes";
    for (int shape : { 4, 5, 6 })
    {
        std::vector<float> v[2];
        for (int pass = 0; pass < 2; ++pass)
        {
            Run r;
            r.engine.set (ParamId::lfoShape, (float) shape);
            r.engine.set (ParamId::lfoRate, 0.9f);
            r.engine.noteOn (48, 0.5f);
            for (int t = 0; t < 6000; ++t)
            {
                r.play (16);
                v[pass].push_back (r.engine.lfoValue());
            }
        }
        const auto& a = v[0];
        float lo = 1.0f, hi = -1.0f, step = 0.0f;
        int changes = 0;
        for (size_t i = 1; i < a.size(); ++i)
        {
            const float d = std::fabs (a[i] - a[i - 1]);
            step = std::max (step, d), changes += d > 0.0f;
            lo = std::min (lo, a[i]), hi = std::max (hi, a[i]);
        }
        check (a == v[1], "%s: the same every run", lfoShapeChoices[shape]);
        check (lo >= -1.0f && hi <= 1.0f && hi - lo > 0.3f, "%s: within -1..1 and moving (%.3f..%.3f)", lfoShapeChoices[shape], lo, hi);
        if (shape == 4)
            check (changes >= 4 && changes < 300, "S&H holds a value a cycle (%d changes)", changes);
        else if (shape == 5)
            check (changes > 3000 && step < 0.05f, "Smooth travels without jumps (%d changes, largest %.4f)", changes, step);
        else
            check (changes >= 4 && changes < 300 && step <= 0.35f + 1e-6f, "Walk moves at most 0.35 a cycle (%d, largest %.3f)", changes, step);
    }
}

// A MIDI note on a latched key's pitch is its own (D2): its note-off leaves the latch sounding.
void testPlatesWithMidi()
{
    testName = "plates with MIDI";
    Run r;
    r.engine.set (ParamId::springMix, 0.0f);
    r.engine.keyPress (0);
    r.play (4800);
    r.engine.noteOn (60, 0.8f);
    r.play (4800);
    r.engine.noteOff (60);
    r.play (96000);
    check (r.engine.latchedPlates() == 1u && r.rms (96000, 105600) > 0.01, "the latched key sounds on (%.4f)", r.rms (96000, 105600));
    r.engine.noteOn (64, 0.8f);
    r.engine.releaseAllNotes();
    check (r.engine.latchedPlates() == 1u, "a note-off for every key leaves it too");
}

// The second review's findings (2026-12-09), each a test that failed before its fix.
void testSequencerReview()
{
    testName = "sequencer review";
    {
        // A key-plate press in Sequence switches to Chord: the sequencer stops, the own clock with it, and going back
        // to Sequence starts it again from step 1.
        Song s;
        s.sequence (true);
        s.play (20000);
        check (s.e().needsProcess() && ! s.clocks.empty(), "Free: the own clock runs");
        s.e().keyPress (0);
        check (s.e().chordMode() && ! s.e().needsProcess() && ! s.e().sequencePlaying(), "a key plate: Chord, the sequencer stopped");
        s.play (2000);
        s.e().clearKeys();
        const size_t n = s.clocks.size();
        const int64_t back = (int64_t) s.run.now();
        s.e().set (ParamId::playMode, 2.0f);
        s.play (6500);
        check (s.clocks.size() == n + 2 && s.clocks[n].frame == back && s.clocks[n].step == 0 && s.clocks[n + 1].frame == back + 6000,
               "back in Sequence: from step 1, on its own grid");
    }
    {
        // Seq Sync from Free to Host while the host plays, between two of its transport calls: the host's clock takes
        // over at that frame, whatever the block size.
        std::vector<std::vector<std::pair<int64_t, int>>> heard;
        for (uint32_t block : { 1u, 37u, 128u, 4096u })
        {
            Run r;
            Engine& e = r.engine;
            e.set (ParamId::springMix, 0.0f), e.set (ParamId::playMode, 2.0f), e.set (ParamId::seqSync, 1.0f), e.set (ParamId::seqRun, 1.0f);
            const double pf = 120.0 / 60.0 / 48000.0;
            const int64_t at = 50000, end = 150000;
            std::vector<std::pair<int64_t, int>> got;
            uint32_t seen = e.clocks();
            auto render = [&] (int64_t n) {
                if (n <= 0)
                    return;
                r.play ((uint32_t) n);
                if (e.clocks() != seen && e.lastClockFrame() >= at && e.lastClockFrame() < end)
                    got.push_back ({ e.lastClockFrame(), e.currentStep() });
                seen = e.clocks();
            };
            for (int64_t f = 0; f < end; f += block)
            {
                e.transport (true, (double) f * pf, 120.0, block);
                if (at >= f && at < f + (int64_t) block)
                {
                    render (at - f);
                    e.set (ParamId::seqSync, 0.0f);
                    render (f + block - at);
                }
                else
                    render (block);
            }
            heard.push_back (got);
        }
        check (heard[0].size() >= 16 && heard[0].front().first == 54000 && heard[0].front().second == 1,
               "the host's clock from the next step on its grid (first at %lld, step %d)",
               heard[0].empty() ? -1LL : (long long) heard[0].front().first, heard[0].empty() ? -1 : heard[0].front().second);
        check (heard[1] == heard[0] && heard[2] == heard[0] && heard[3] == heard[0], "the same at blocks 1, 37, 128 and 4096");
    }
    {
        // The own clock's place is counted from whole frames: bit for bit the same at any block size, however long it
        // runs (summing a block's share each time drifts apart with the block size).
        std::vector<double> at;
        std::vector<std::vector<Song::Clock>> clocks;
        for (uint32_t block : { 1u, 37u, 128u, 4096u })
        {
            Song s;
            s.block = block;
            s.sequence (true);
            s.e().set (ParamId::seqRate, 97.3f);
            s.play (240000);
            s.e().set (ParamId::seqRate, 131.7f);
            s.play (240000);
            at.push_back (s.e().sequencePosition());
            clocks.push_back (s.clocks);
        }
        check (at[0] > 0.0 && at[1] == at[0] && at[2] == at[0] && at[3] == at[0], "the same place (%.17g %.17g %.17g %.17g)", at[0], at[1],
               at[2], at[3]);
        check (clocks[0].size() == 77 && clocks[1] == clocks[0] && clocks[2] == clocks[0] && clocks[3] == clocks[0], "the same clocks");
    }
    {
        // The page's Play outside Sequence does nothing; leaving Sequence ends a preview.
        Song s;
        s.e().set (ParamId::springMix, 0.0f);
        s.e().previewPlay();
        check (! s.e().previewPlaying() && ! s.e().needsProcess(), "Mono: no preview");
        s.e().set (ParamId::playMode, 2.0f);
        s.play (12800);
        check (s.clocks.empty() && ! s.e().sequencePlaying(), "then Sequence: nothing plays by itself");
        s.e().previewPlay();
        s.play (1280);
        check (s.e().previewPlaying(), "a preview in Sequence");
        s.e().set (ParamId::playMode, 0.0f);
        check (! s.e().previewPlaying() && ! s.e().needsProcess(), "Mono again ends it");
        s.e().set (ParamId::playMode, 2.0f);
        const size_t n = s.clocks.size();
        s.fromTop();
        s.play (24000);
        check (s.clocks.size() == n, "and the host's Play with Run off plays nothing");
    }
    {
        // A Reset pressed while the host stands still, then a Play mid-song: the Play, the later of the two, lines the
        // sequence up with the song's place.
        Song s;
        s.sequence (false);
        s.play (1280);
        s.e().sequenceReset();
        const int64_t start = 1280;
        s.place = [start] (int64_t f) { return Song::Place { true, 5.0 + (double) (f - start) / 24000.0 }; };
        s.play (13000);
        check (s.clocks.size() >= 2 && s.clocks[0].frame == start && s.clocks[0].step == 4 && s.clocks[1].step == 5,
               "the song's place, not step 1 (steps %d, %d)", s.clocks.empty() ? -1 : s.clocks[0].step,
               s.clocks.size() < 2 ? -1 : s.clocks[1].step);
        // A Reset while it plays: the next step is step 1, and the steps go on from there.
        s.e().sequenceReset();
        const size_t n = s.clocks.size();
        s.play (12000);
        check (s.clocks.size() == n + 2 && s.clocks[n].step == 0 && s.clocks[n + 1].step == 1, "Reset while playing: step 1 next");
    }
    {
        // Two clocks passed at once (a host place that crept on by less than a block in 4096-frame blocks, past two
        // 1/64 clocks): the latest plays, and the step is the one its clock counts to.
        Run r;
        Engine& e = r.engine;
        e.set (ParamId::springMix, 0.0f), e.set (ParamId::playMode, 2.0f), e.set (ParamId::seqRun, 1.0f), e.set (ParamId::clockDiv, 9.0f);
        const double pf = 120.0 / 60.0 / 48000.0;
        for (int i = 0; i < 10; ++i)
            e.transport (true, (double) (i * 4096) * pf, 120.0, 4096), r.play (4096);
        check (e.currentStep() == 27 % 8, "on the song's grid before (step %d)", e.currentStep());
        e.transport (true, (double) (10 * 4096) * pf + 0.11, 120.0, 4096); // 1.7067 beats on to 1.8167: past clocks 28 and 29
        r.play (4096);
        check (e.currentStep() == 31 % 8, "after the creep, clock 31 plays step %d (it played %d)", 31 % 8 + 1, e.currentStep() + 1);
    }
    {
        // Clock Div changed while the steps run on the song's clock: the clocks count on the new grid, and its first
        // moves the steps by one (the new grid's numbers are not the old one's).
        Song s;
        s.sequence (false);
        s.fromTop();
        s.play (30000); // 1/16: clocks 0-4, steps 1-5
        s.e().set (ParamId::clockDiv, 9.0f); // 1/64
        s.play (2000);
        check (s.clocks.size() == 7 && s.clocks[4].step == 4 && s.clocks[5].frame == 30000 && s.clocks[5].step == 5
                   && s.clocks[6].frame == 31500 && s.clocks[6].step == 6,
               "1/64 from 30000: the clock due there plays step 6, the next (31500) step %d", s.clocks.size() >= 7 ? s.clocks[6].step + 1 : -1);
    }
}

// The independent review of 0.4.2 (2026-12-15): a key plate latched from Mono plays Chord's slots; a setting sent with
// a note while the voice has ended (the spring still ringing) is in place for it, whatever order the two arrive in; a
// slot coming into the band from over the top fades in.
void testSwitchReview()
{
    testName = "switch review";
    {
        Run a, b;
        b.engine.set (ParamId::playMode, 1.0f);
        float most = 0.0f;
        for (Run* r : { &a, &b })
        {
            r->engine.keyPress (0), r->engine.keyPress (2), r->engine.keyPress (4);
            r->play (9600);
        }
        for (size_t i = 0; i < a.left.size(); ++i)
            most = std::max (most, std::fabs (a.left[i] - b.left[i]));
        check (a.engine.oscillatorsInChord() && most == 0.0f, "plates latched from Mono play as from Chord (%s, differ by %g)",
               a.engine.oscillatorsInChord() ? "Chord's slots" : "the Mono stack", (double) most);
    }
    {
        Run r;
        r.engine.noteOn (48, 0.8f);
        r.play (9600);
        r.engine.keyPress (0), r.engine.keyPress (2), r.engine.keyPress (4);
        r.play (48);
        const bool fading = r.engine.oscillatorsSwitching();
        r.play (336);
        check (fading && ! r.engine.oscillatorsSwitching() && r.engine.oscillatorsInChord(),
               "plates latched while a Mono note sounds fade through to Chord's slots");
    }
    struct Change
    {
        const char* name;
        uint32_t id;
        float value;
    };
    for (const Change c : { Change { "Model", ParamId::model, 4.0f }, Change { "F1 Mode", ParamId::f1Mode, 1.0f },
                            Change { "F1 Cutoff", ParamId::f1Cutoff, 0.2f }, Change { "F2 Cutoff", ParamId::f2Cutoff, 0.3f },
                            Change { "Mixer Drive", ParamId::mixerDrive, 1.0f }, Change { "Tune", ParamId::tune, 12.0f },
                            Change { "Spread", ParamId::spread, 1.0f } })
    {
        Run a, b;
        bool inPlace = true, ringing = true;
        for (Run* r : { &a, &b })
        {
            r->engine.noteOn (48, 0.8f);
            r->play (4800);
            r->engine.noteOff (48);
            for (int k = 0; k < 30000 && ! r->engine.voiceEnded(); ++k)
                r->play (16); // up to the tick where the voice has ended; the spring has not
            ringing &= r->engine.voiceEnded() && r->peak (r->now() - 480) > 1.0e-4f;
            if (r == &a)
                r->engine.noteOn (48, 0.8f), r->engine.set (c.id, c.value);
            else
                r->engine.set (c.id, c.value), r->engine.noteOn (48, 0.8f);
            r->play (1);
            inPlace &= ! r->engine.oscillatorsSwitching() && ! r->engine.filterCrossing() && ! r->engine.controlsGliding();
            r->play (4800);
        }
        float most = 0.0f;
        for (size_t i = 0; i < a.left.size(); ++i)
            most = std::max (most, std::fabs (a.left[i] - b.left[i]));
        check (ringing && inPlace && most == 0.0f, "%s sent with a note after the voice ended: in place for it, in either order (%s%s, differ by %g)",
               c.name, ringing ? "" : "the spring had stopped; ", inPlace ? "in place" : "not in place", (double) most);
    }
    {
        Run r;
        r.engine.set (ParamId::model, 4.0f), r.engine.set (ParamId::character, 0.0f), r.engine.set (ParamId::spread, 1.0f);
        r.engine.noteOn (60, 0.8f); // C4: slot 7 at 33.5 kHz, over the top
        r.play (4800);
        const float before = r.engine.slotTopGain (7);
        r.engine.noteOn (48, 0.8f), r.engine.noteOff (60); // legato to C3: slot 7 at 16.7 kHz, in the fade
        r.play (1);
        const float first = r.engine.slotTopGain (7);
        r.play (96);
        const float later = r.engine.slotTopGain (7);
        check (before == 0.0f && first < 0.1f && later > 0.5f && later < 0.6f,
               "a slot coming into the band from over the top fades in (%.2f, %.2f after a frame, %.2f 2 ms on)", (double) before,
               (double) first, (double) later);
    }
}

// 0.4.2: Noise's table is its register's sequence: from every state, the next 33 steps' levels and running sums are
// the register's own (32 a sample at most, 33 when the sample's end rounds up), and the period's levels sum to +1
// (64 highs, 63 lows).
void testNoiseTable()
{
    testName = "noise table";
    constexpr int size = (int) (sizeof (noiseTable.sum) / sizeof (noiseTable.sum[0]));
    check (size >= noisePeriod + 33, "the table runs 33 steps past its period (%d)", size - noisePeriod);
    int wrong = 0, places = 0;
    bool seen[noisePeriod] = {};
    for (uint32_t state = 1; state < 128; ++state)
    {
        const int at = noiseTable.place[state];
        if (at < 0 || at >= noisePeriod || seen[at])
            ++wrong;
        else
            seen[at] = true, ++places;
        uint32_t r = state;
        float sum = 0.0f;
        for (int j = 0; j < 33 && at + j + 1 < size; ++j)
        {
            const float level = (r & 1u) ? 1.0f : -1.0f;
            if (noiseTable.level[at + j] != level || noiseTable.sum[at + j + 1] - noiseTable.sum[at] != sum + level)
                ++wrong;
            sum += level;
            r = (r >> 1) | (((r ^ (r >> 1)) & 1u) << 6);
        }
    }
    float period = 0.0f;
    for (int n = 0; n < noisePeriod; ++n)
        period += noiseTable.level[n];
    check (wrong == 0 && places == noisePeriod, "every state has its own place and the register's next 33 steps (%d wrong)", wrong);
    check (period == 1.0f, "the period's levels sum to +1 (%.0f)", period);
}

// 0.4.2: a Model or Play Mode change while the voice sounds fades the oscillators out and back in over a few ms, and at
// once while it is silent; F1's Mode crosses over likewise; reset and settle finish both.
void testSwitches()
{
    testName = "switches";
    {
        Run r;
        r.engine.set (ParamId::model, 4.0f);
        check (! r.engine.oscillatorsSwitching(), "with nothing playing, a Model change takes effect at once");
        r.engine.set (ParamId::f1Mode, 1.0f);
        r.engine.noteOn (48, 0.8f);
        r.play (1);
        check (! r.engine.oscillatorsSwitching() && ! r.engine.filterCrossing(), "a note from rest starts in the new model and F1 Mode");
        r.play (9600);
        r.engine.noteOff (48);
        r.play (4800);
        r.engine.set (ParamId::model, 6.0f);
        r.play (1);
        check (r.engine.oscillatorsSwitching(), "a Model change in the release tail fades through");
    }
    {
        Run r;
        r.engine.noteOn (48, 0.8f);
        r.play (9600);
        r.engine.set (ParamId::model, 4.0f);
        r.play (48);
        check (r.engine.oscillatorsSwitching(), "a Model change while a note sounds fades through (1 ms on)");
        r.play (288);
        check (! r.engine.oscillatorsSwitching(), "done 7 ms on (out, the next tick, in)");
        r.play (4800);
        check (r.rms (r.now() - 2400) > 0.01, "the note sounds on in the new model (RMS %.3f)", r.rms (r.now() - 2400));
        r.engine.set (ParamId::playMode, 1.0f); // releases the note: its release still sounds
        r.play (48);
        check (r.engine.oscillatorsSwitching(), "a Play Mode change while the voice sounds fades through");
        r.play (288);
        check (! r.engine.oscillatorsSwitching(), "and is done 7 ms on");
        r.engine.noteOn (55, 0.8f);
        r.play (4800);
        r.engine.set (ParamId::f1Mode, 1.0f);
        r.play (1);
        check (r.engine.filterCrossing(), "an F1 Mode change while a note sounds crosses over");
        r.play (192);
        check (! r.engine.filterCrossing(), "the crossover is done 4 ms on");
    }
    for (int how = 0; how < 2; ++how)
    {
        Run r;
        r.engine.noteOn (48, 0.8f);
        r.play (9600);
        r.engine.set (ParamId::model, 6.0f);
        r.engine.set (ParamId::f1Mode, 1.0f);
        r.play (48);
        const bool both = r.engine.oscillatorsSwitching() && r.engine.filterCrossing();
        if (how == 0)
            r.engine.reset();
        else
            r.engine.settle();
        check (both && ! r.engine.oscillatorsSwitching() && ! r.engine.filterCrossing(), "%s finishes both", how == 0 ? "reset" : "settle");
    }
}

// 0.4.4: the folder's band-limiting. The six-point residuals are one kernel integrated once to four times (each is
// the derivative of the next), and fall to 0 three samples out; the kernel's moments 0 to 3 are an impulse's (1, 0, 0,
// 0: what lies well under the rate passes as it is; the cubic B-spline alone has a second moment of 1/3). They are read
// off the step residual E: its integral is minus the first moment, that of x E minus half the second, that of x^2 E
// minus a third of the third. The half-band filter passes up to 20 kHz at 48 kHz within 0.01 dB and holds what lies
// over 28 kHz 90 dB down.
void testFolderKernels()
{
    testName = "folder kernels";
    float (*const chain[4]) (float) = { dsp::blep6, dsp::blamp6, dsp::blamp6Curve, dsp::blamp6Jerk };
    {
        // h no more than the grid's distance from the step at 0, so no difference straddles it.
        const double h = 5.0e-3;
        double worst = 0.0;
        for (int i = 0; i < 599; ++i)
        {
            const double d = -2.995 + 0.01 * i;
            for (int k = 1; k < 4; ++k)
            {
                const double slope = ((double) chain[k] ((float) (d + h)) - (double) chain[k] ((float) (d - h))) / (2.0 * h);
                worst = std::max (worst, std::fabs (slope - (double) chain[k - 1] ((float) d)));
            }
        }
        check (worst < 5.0e-5, "each residual is the derivative of the next (worst %.2g)", worst);
    }
    {
        double ends = 0.0, jumps = 0.0;
        for (auto* f : chain)
        {
            ends = std::max ({ ends, (double) std::fabs (f (2.9999f)), (double) std::fabs (f (-2.9999f)) });
            for (float k : { -2.0f, -1.0f, 1.0f, 2.0f })
                jumps = std::max (jumps, (double) std::fabs (f (k - 1.0e-5f) - f (k + 1.0e-5f)));
        }
        check (ends < 1.0e-12, "each falls to 0 three samples out (%.2g)", ends);
        check (jumps < 1.0e-5, "each is continuous at +-1 and +-2 (%.2g)", jumps);
        check (std::fabs (dsp::blep6 (1.0e-6f) + 0.5f) < 1.0e-5f && std::fabs (dsp::blep6 (-1.0e-6f) - 0.5f) < 1.0e-5f,
               "the step residual is -1/2 just after the step and +1/2 just before");
    }
    {
        // Simpson's rule on each side of the step.
        double m[3] = {};
        const int steps = 6000;
        const double w = 3.0 / steps;
        for (int side = 0; side < 2; ++side)
            for (int i = 0; i <= steps; ++i)
            {
                const double x = side == 0 ? -3.0 + w * i : w * i;
                const double xs = side == 0 ? std::min (x, -1.0e-9) : std::max (x, 1.0e-9);
                const double e = dsp::blep6 ((float) xs) * (w / 3.0) * (i == 0 || i == steps ? 1.0 : i % 2 ? 4.0 : 2.0);
                m[0] += e, m[1] += x * e, m[2] += x * x * e;
            }
        check (std::fabs (m[0]) < 1.0e-6 && std::fabs (m[1]) < 1.0e-6 && std::fabs (m[2]) < 1.0e-6,
               "the kernel's moments 1 to 3 are 0 (%.2g, %.2g, %.2g)", -m[0], -2.0 * m[1], -3.0 * m[2]);
    }
    {
        // The six-step forms the folder uses: the same values as the residuals alone, at d = y - 3 ... y + 2.
        void (*const six[4]) (float, float*) = { dsp::blep6Six, dsp::blamp6Six, dsp::blamp6CurveSix, dsp::blamp6JerkSix };
        double worst = 0.0;
        for (int i = 0; i < 1000; ++i)
        {
            const float y = 0.001f * (float) i;
            for (int f = 0; f < 4; ++f)
            {
                float r[6];
                six[f] (y, r);
                for (int k = 0; k < 6; ++k)
                {
                    const float d = y - 3.0f + (float) k;
                    const double alone = k == 0 && i == 0 ? 0.0 : (double) chain[f] (d); // d = -3: 0, out of the window
                    worst = std::max (worst, std::fabs ((double) r[k] - alone));
                }
            }
        }
        check (worst < 1.0e-5, "the six-step forms give the residuals' values (worst %.2g)", worst);
    }
    {
        int differ = 0;
        for (int i = -700000; i <= 700000; ++i)
        {
            const float u = 1.0e-5f * (float) i;
            differ += dsp::foldTri (u) != dsp::fold (u).tri;
        }
        check (differ == 0, "the folder's branch-free wave is the folder's (%d of 1400001 differ)", differ);
        double worst = 0.0;
        for (int i = 0; i <= 10000; ++i)
        {
            const float x = (float) (1.0e-4 * i); // both at the same input: near 1 asin moves 70 times as fast as x
            worst = std::max (worst, std::fabs ((double) dsp::asinTurns (x) - std::asin ((double) x) / (2.0 * M_PI)));
        }
        check (worst < 1.0e-7, "asin in turns, with no libm call, is within 1e-7 of a turn (%.2g)", worst);
    }
    std::vector<double> stop;
    for (double hz = 28000.0; hz < 48000.0; hz += 500.0)
        stop.push_back (hz);
    double worstPass = 0.0, worstStop = -300.0, worstStopHz = 0.0;
    for (double hz : { 1000.0, 10000.0, 15000.0, 20000.0 })
        stop.insert (stop.begin(), hz);
    for (double hz : stop)
    {
        const uint32_t n = 9600;
        std::vector<float> twice (2 * n), out (n);
        for (uint32_t i = 0; i < 2 * n; ++i)
            twice[i] = (float) std::sin (2.0 * M_PI * hz * (double) i / 96000.0);
        dsp::HalfBandDown down;
        for (uint32_t at = 0; at < n; at += 16)
            down.run (twice.data() + 2 * at, out.data() + at, 16);
        const double db = 20.0 * std::log10 (toneAt (out, n / 2, n, hz < 24000.0 ? hz : 48000.0 - hz, 48000.0) + 1e-30);
        if (hz < 24000.0)
            worstPass = std::max (worstPass, std::fabs (db));
        else if (db > worstStop)
            worstStop = db, worstStopHz = hz;
    }
    check (worstPass < 0.01, "the half-band filter passes 1-20 kHz (worst %.4f dB)", worstPass);
    check (worstStop < -90.0, "the half-band filter holds 28-47.5 kHz down, every 500 Hz (worst %.1f dB, at %.0f Hz)", worstStop, worstStopHz);
}

// Env Mode moved to Attack/Decay while a key holds the note: it decays, as every Attack/Decay note does, and its note-off
// leaves nothing sounding (it stayed at full level until another note or a panic, before 0.4.13).
void testHeldIntoDecay()
{
    testName = "held into decay";
    for (bool chord : { false, true })
        for (bool load : { false, true })
        {
            Run r;
            r.engine.set (ParamId::playMode, chord ? 1.0f : 0.0f);
            r.engine.set (ParamId::envMode, 1.0f);
            r.engine.set (ParamId::decayRelease, 0.2f);
            r.engine.set (ParamId::springMix, 0.0f);
            r.engine.settle();
            r.engine.noteOn (60, 0.9f);
            r.play (24000);
            const float held = r.peak (r.now() - 4800);
            r.engine.set (ParamId::envMode, 0.0f);
            if (load)
                r.engine.recalled(), r.engine.settle();
            r.play (4800);
            r.engine.noteOff (60);
            r.play (96000);
            const float after = r.peak (r.now() - 4800);
            check (held > 0.02f && after < 1.0e-4f, "%s%s: it decays (%g held, %g two seconds after its note-off)", chord ? "Chord" : "Mono",
                   load ? ", loaded" : "", (double) held, (double) after);
        }
}

// Character's knob glides (0.4.13): the same wherever the blocks fall, at once where nothing is heard to step (a load, a
// reset, from rest), and the short delay ramps from sample to sample only while the knob moves it.
void testCharacterGlide()
{
    testName = "character glide";
    // A drag through Character, events off the control ticks, played in one block size: bit for bit as in single frames.
    auto drag = [] (int model, uint32_t block) {
        Run r;
        r.engine.set (ParamId::model, (float) model);
        r.engine.set (ParamId::envMode, 1.0f);
        r.engine.settle();
        r.engine.noteOn (55, 0.9f);
        uint32_t at = 0;
        for (int i = 0; i < 40; ++i)
        {
            const uint32_t next = 4001 + (uint32_t) i * 397;
            while (at < next)
            {
                const uint32_t n = std::min (block, next - at);
                r.play (n), at += n;
            }
            r.engine.set (ParamId::character, 0.5f + 0.45f * (float) ((i % 9) - 4) / 4.0f);
        }
        while (at < 48000)
        {
            const uint32_t n = std::min (block, 48000 - at);
            r.play (n), at += n;
        }
        return std::make_pair (r.left, r.right);
    };
    for (int model : { 0, 3, 4, 5, 6, 7 })
    {
        const auto whole = drag (model, 1);
        for (uint32_t block : { 16u, 37u, 441u, 4096u })
            check (drag (model, block) == whole, "%s: a drag in blocks of %u plays as in single frames", modelChoices[model], block);
    }
    for (int model : { 6, 7 }) // Grain and Noise: the models with the short delay
    {
        Run r;
        r.engine.set (ParamId::model, (float) model);
        r.engine.set (ParamId::envMode, 1.0f);
        r.engine.set (ParamId::springMix, 0.0f);
        r.engine.set (ParamId::character, 0.2f);
        r.engine.settle();
        check (r.engine.characterKnobNow() == 0.2f && ! r.engine.controlsGliding(), "%s: a load takes the knob at once", modelChoices[model]);
        r.engine.noteOn (55, 0.9f);
        r.play (9600);
        check (! r.engine.shortDelayRamping(), "%s: at rest the short delay does not ramp", modelChoices[model]);
        r.engine.set (ParamId::character, 0.8f);
        r.play (64);
        check (r.engine.characterKnobNow() > 0.2f && r.engine.characterKnobNow() < 0.8f && r.engine.controlsGliding() && r.engine.shortDelayRamping(),
               "%s: heard, it glides and the short delay ramps (%g)", modelChoices[model], (double) r.engine.characterKnobNow());
        r.play (9600);
        check (r.engine.characterKnobNow() == 0.8f, "%s: it arrives within 200 ms (%g)", modelChoices[model], (double) r.engine.characterKnobNow());
        r.play (24000);
        check (! r.engine.shortDelayRamping() && ! r.engine.controlsGliding(), "%s: and the short delay stops ramping", modelChoices[model]);
        // A load in the middle of a drag.
        r.engine.set (ParamId::character, 0.1f);
        r.play (64);
        r.engine.set (ParamId::character, 0.6f);
        r.engine.recalled();
        r.engine.settle();
        check (r.engine.characterKnobNow() == 0.6f && ! r.engine.shortDelayRamping(), "%s: a load mid-drag is in place at once", modelChoices[model]);
        // From rest: sent with a note after silence, it is in place for the note.
        r.engine.choke (-1);
        r.play (48000 * 6);
        check (r.engine.resting(), "%s: rests", modelChoices[model]);
        r.engine.set (ParamId::character, 0.3f);
        r.engine.noteOn (55, 0.9f);
        r.play (16);
        check (r.engine.characterKnobNow() == 0.3f && ! r.engine.shortDelayRamping(), "%s: from silence it is there with the note (%g)",
               modelChoices[model], (double) r.engine.characterKnobNow());
        // The LFO on Character moves the short delay a step a tick, as it did: with the knob still, no ramp.
        r.engine.set (ParamId::lfoToCharacter, 0.5f);
        r.engine.set (ParamId::lfoRate, 0.7f);
        r.play (9600);
        check (! r.engine.shortDelayRamping(), "%s: an LFO alone does not ramp it", modelChoices[model]);
        r.engine.set (ParamId::character, 0.35f);
        r.play (9600);
        const bool during = r.engine.shortDelayRamping();
        r.play (28800);
        check (during && ! r.engine.shortDelayRamping(), "%s: nor longer than half a second after the knob", modelChoices[model]);
    }
    {
        // Grain, Character from 0.3 to 0.9 in one move: no sample jumps where the short delay moves. The largest step
        // between neighbouring samples stays that of the same sound with the knob still.
        auto step = [] (bool moves) {
            Run r;
            r.engine.set (ParamId::model, 6.0f);
            r.engine.set (ParamId::envMode, 1.0f);
            r.engine.set (ParamId::springMix, 0.0f);
            r.engine.set (ParamId::character, moves ? 0.3f : 0.9f);
            r.engine.settle();
            r.engine.noteOn (36, 0.9f);
            r.play (24000);
            r.engine.set (ParamId::character, 0.9f);
            r.play (24000);
            float most = 0.0f;
            for (size_t i = 24001; i < r.left.size(); ++i)
                most = std::max (most, std::fabs (r.left[i] - r.left[i - 1]));
            return most;
        };
        const float still = step (false), moved = step (true);
        check (moved < 1.5f * still, "Grain: a Character move makes no jump (largest step %.5f, %.5f with the knob still)", (double) moved, (double) still);
    }
    // Character moved after a note has ended: the next one starts with the short delay empty and its time in place, not
    // with the last sound read from another place (a click a delay after every note of a pattern, while it was dragged).
    for (bool chord : { false, true })
    {
        auto next = [&] (float from, float to, uint32_t block) {
            Run r;
            r.engine.set (ParamId::model, 6.0f);
            r.engine.set (ParamId::playMode, chord ? 1.0f : 0.0f);
            r.engine.set (ParamId::envMode, 1.0f);
            r.engine.set (ParamId::spread, 0.0f);
            r.engine.set (ParamId::springMix, 0.0f);
            r.engine.set (ParamId::decayRelease, 0.1f);
            r.engine.set (ParamId::character, from);
            r.engine.settle();
            r.engine.noteOn (60, 0.9f);
            r.play (4801);
            r.engine.noteOff (60);
            r.play (24000);
            check (r.engine.voiceEnded(), "the first note has ended");
            r.engine.set (ParamId::character, to);
            r.play (2400);
            const size_t start = r.now();
            r.engine.noteOn (60, 0.9f);
            for (uint32_t at = 0; at < 4800; at += block)
                r.play (std::min (block, 4800 - at));
            return std::vector<float> (r.left.begin() + (long) start, r.left.end());
        };
        auto bend = [] (const std::vector<float>& x) { // its sharpest corner: the largest second difference
            float most = 0.0f;
            for (size_t i = 2; i < x.size(); ++i)
                most = std::max (most, std::fabs (x[i] - 2.0f * x[i - 1] + x[i - 2]));
            return most;
        };
        const float still = bend (next (0.5f, 0.5f, 4800));
        for (float from : { 0.0f, 0.3f, 0.9f })
        {
            const auto moved = next (from, 0.5f, 4800);
            check (bend (moved) < 3.0f * still, "Grain, %s: Character moved from %.1f between notes makes no click (%.5f, %.5f unmoved)",
                   chord ? "Chord" : "Mono", (double) from, (double) bend (moved), (double) still);
            check (next (from, 0.5f, 37) == moved, "and the note is the same in blocks of 37");
        }
    }
    // At every sample rate the knob arrives and the ramp ends: at the high ones the last steps are too small to move the
    // float, short of the distance the glide snaps at.
    for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        Run r (rate);
        r.engine.set (ParamId::model, 6.0f);
        r.engine.settle();
        r.engine.noteOn (60, 0.9f);
        r.play (4800);
        int arrived = 0;
        for (int move = 0; move < 12; ++move)
        {
            const float to = 0.07f + 0.079f * (float) ((move * 7) % 12);
            r.engine.set (ParamId::character, to);
            r.play ((uint32_t) rate);
            arrived += r.engine.characterKnobNow() == to && ! r.engine.shortDelayRamping();
        }
        check (arrived == 12, "%.0f Hz: a moved knob arrives and the ramp ends (%d of 12)", rate, arrived);
    }
}

// The host's track transpose (0.4.13, sp16plugins SPEC 4.10): added to what starts from then on, never to what sounds.
void testTranspose()
{
    testName = "transpose";
    auto held = [] (int transpose, int key) {
        Run r;
        r.engine.setTranspose (transpose);
        holdNote (r, 0, 0.0f, key);
        return crossingHz (r.left, 48000, 96000, 48000.0);
    };
    check (std::fabs (cents (held (12, 60), 523.251)) < 2.0, "Mono: C4 an octave up (%.2f Hz)", held (12, 60));
    check (std::fabs (cents (held (-12, 60), 130.813)) < 2.0, "Mono: C4 an octave down (%.2f Hz)", held (-12, 60));
    {
        // The sequence's own steps, and the auditions (the same keys pick the same steps).
        for (int by : { 12, -5 })
        {
            Song s;
            s.e().set (ParamId::envMode, 2.0f);
            s.sequence (true);
            s.e().setTranspose (by);
            s.play (3000);
            check (s.e().dronePitch() == 60.0f + (float) by, "the sequence's step 1, %d up (%.1f)", by, (double) s.e().dronePitch());
            s.play (6000);
            check (s.e().dronePitch() == 62.0f + (float) by && s.e().currentStep() == 1, "its step 2, %d up (%.1f)", by, (double) s.e().dronePitch());
            s.e().setTranspose (0);
            check (s.e().dronePitch() == 62.0f + (float) by, "a change leaves the step that sounds");
            s.play (6000);
            check (s.e().dronePitch() == 64.0f, "and the next takes it (%.1f)", (double) s.e().dronePitch());
        }
        auto pad = [] (int transpose, int key) {
            Run r;
            r.engine.set (ParamId::playMode, 2.0f);
            r.engine.setTranspose (transpose);
            holdNote (r, 0, 0.0f, key);
            return crossingHz (r.left, 48000, 96000, 48000.0);
        };
        check (std::fabs (cents (pad (3, 38), 391.995)) < 2.0, "pad 3 plays step 3, 3 up: G4 (%.2f Hz)", pad (3, 38));
        Run panel;
        panel.engine.set (ParamId::playMode, 2.0f);
        panel.engine.set (ParamId::envMode, 2.0f);
        panel.engine.setTranspose (7);
        panel.engine.noteOn (36, 0.9f);
        check (panel.engine.dronePitch() == 67.0f, "an auditioned step latches the Drone 7 up (%.1f)", (double) panel.engine.dronePitch());
    }
    {
        // Mono's held notes: back to one still held at the pitch it started with, whatever the transpose is now.
        Run r;
        r.engine.set (ParamId::envMode, 1.0f);
        r.engine.set (ParamId::springMix, 0.0f);
        r.engine.set (ParamId::spread, 0.0f);
        r.engine.set (ParamId::character, 0.0f);
        r.engine.setTranspose (2);
        r.engine.noteOn (60, 0.9f);
        r.play (4800);
        r.engine.setTranspose (-3);
        r.engine.noteOn (67, 0.9f);
        r.play (4800);
        r.engine.noteOff (67);
        r.play (96000);
        const double hz = crossingHz (r.left, 57600, 105600, 48000.0);
        check (std::fabs (cents (hz, 293.665)) < 2.0, "back to the held C4 as it started, D4 (%.2f Hz)", hz);
        r.engine.noteOff (60);
        r.play (96000);
        check (r.engine.voiceEnded(), "its own off, by the key that was sent, ends it");
    }
    {
        // Chord: the same key under another transpose is another pitch in the same slot; offs name the keys as they came.
        Run r;
        r.engine.set (ParamId::playMode, 1.0f);
        r.engine.setTranspose (5);
        r.engine.noteOn (60, 0.9f);
        r.engine.noteOn (64, 0.9f);
        r.play (4800);
        r.engine.setTranspose (0);
        r.engine.noteOn (60, 0.9f);
        r.play (4800);
        check (r.engine.slotsSounding() == 2, "a key struck again is still one slot (%d)", r.engine.slotsSounding());
        r.engine.noteOff (60), r.engine.noteOff (64);
        r.play (48000 * 3);
        check (r.engine.slotsSounding() == 0, "both let go by the keys that were sent");
    }
    {
        // A latched key keeps the transpose it was latched with, and goes on following its Step Pitch.
        auto latched = [] (int before, int after, float pitch) {
            Run r;
            r.engine.set (ParamId::springMix, 0.0f);
            r.engine.setTranspose (before);
            r.engine.keyPress (0);
            r.play (4800);
            r.engine.setTranspose (after);
            r.engine.set (ParamId::stepPitch (0), pitch);
            r.play (96000);
            return crossingHz (r.left, 48000, 96000, 48000.0);
        };
        check (std::fabs (cents (latched (7, 0, 0.0f), 391.995)) < 2.0, "a latched C4, 7 up, stays there (%.2f Hz)", latched (7, 0, 0.0f));
        check (std::fabs (cents (latched (7, 0, 2.0f), 440.0)) < 2.0, "and follows its Step Pitch from there (%.2f Hz)", latched (7, 0, 2.0f));
    }
    {
        // A key whose transpose ran past the ends of the keys is still the key that was played, for the latch and its choke.
        Run r;
        r.engine.set (ParamId::envMode, 2.0f);
        r.engine.setTranspose (24);
        r.engine.noteOn (110, 0.9f);
        r.engine.noteOff (110);
        r.play (4800);
        r.engine.droneRelease();
        r.play (4800);
        r.engine.setTranspose (0);
        r.engine.droneLatch();
        check (r.engine.dronePitch() == 110.0f, "a latch of a key past the ends, 24 up (%.1f)", (double) r.engine.dronePitch());
        r.engine.choke (110);
        check (! r.engine.droneLatched(), "and its choke ends it");
    }
    {
        // The page's Drone latch takes the last key as it was played, and the transpose as it is now.
        Run r;
        r.engine.setTranspose (4);
        r.engine.noteOn (62, 0.9f);
        r.engine.noteOff (62);
        r.play (4800);
        r.engine.set (ParamId::envMode, 2.0f);
        r.engine.droneLatch();
        check (r.engine.droneLatched() && r.engine.dronePitch() == 66.0f, "a latch of the last key, 4 up (%.1f)", (double) r.engine.dronePitch());
        r.engine.droneRelease();
        r.play (4800);
        r.engine.setTranspose (0);
        r.engine.droneLatch();
        check (r.engine.dronePitch() == 62.0f, "and again with none (%.1f)", (double) r.engine.dronePitch());
    }
    {
        // The ends of the keys: held within 0 to 127, and values past them mean the ends.
        Run r;
        r.engine.set (ParamId::envMode, 2.0f);
        r.engine.setTranspose (127);
        r.engine.noteOn (100, 0.9f);
        check (r.engine.dronePitch() == 127.0f, "no higher than 127 (%.1f)", (double) r.engine.dronePitch());
        r.engine.setTranspose (-2000000000);
        check (r.engine.transposeNow() == -127, "a value past the keys is their whole range");
        r.engine.noteOn (100, 0.9f);
        check (r.engine.dronePitch() == 0.0f, "no lower than 0 (%.1f)", (double) r.engine.dronePitch());
    }
}

// A host's steps-only mute stops and starts the transport while the song goes on (sp16plugins SPEC 5): started again in
// the middle of the pattern, the sequence takes its place from the song's, as if it had played all along.
void testResume()
{
    testName = "resume";
    for (int direction = 0; direction < 4; ++direction)
        for (int length : { 8, 7, 5 })
        {
            auto run = [&] (bool muted) {
                Song s;
                s.e().set (ParamId::direction, (float) direction);
                s.e().set (ParamId::length, (float) length);
                s.e().set (ParamId::chance, 0.8f);
                s.sequence (false);
                s.place = [muted] (int64_t f) { return Song::Place { ! muted || f < 31000 || f >= 80000, (double) f / 24000.0 }; };
                s.play (48000 * 5);
                return s.clocks;
            };
            const auto through = run (false), resumed = run (true);
            // What the mute left out is gone; from its end on, clock for clock what plays without it.
            const auto from = std::find_if (through.begin(), through.end(), [] (const Song::Clock& c) { return c.frame >= 80000; });
            const auto back = std::find_if (resumed.begin(), resumed.end(), [] (const Song::Clock& c) { return c.frame >= 80000; });
            const bool quiet = back != resumed.begin() && std::prev (back)->frame < 31000 + 128;
            check (quiet && from != through.end() && std::vector<Song::Clock> (from, through.end()) == std::vector<Song::Clock> (back, resumed.end()),
                   "%s, Length %d: after a mute the steps are where the song is (step %d, %d without it)", directionChoices[direction], length,
                   back != resumed.end() ? back->step + 1 : 0, from != through.end() ? from->step + 1 : 0);
        }
}

int main (int argc, char**)
{
    testDrone();
    testKeyPlates();
    testChord();
    testPercOnly();
    testPing();
    testModels();
    testSpreadInterval();
    testSelfOscillation();
    testFilterStyle();
    testRunawayLevel();
    testDroneHold();
    testPercFall();
    testSequencerClock();
    testDirections();
    testHostClock();
    testPreview();
    testAudition();
    testDroneSequence();
    testClipboard();
    testRandomShapes();
    testPlatesWithMidi();
    testSequencerReview();
    testSwitches();
    testNoiseTable();
    testSwitchReview();
    testFolderKernels();
    testCharacterGlide();
    testHeldIntoDecay();
    testTranspose();
    testResume();
    if (argc > 1)
        reportLevels();
    std::printf ("unit: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
