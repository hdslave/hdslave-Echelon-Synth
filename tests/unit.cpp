// Echelon's engine on its own: the behaviour the CLAP side cannot reach yet (the panel's presses come with the pages
// in Phase 3) and what is easier to see from inside: the Drone latch (D1), the key plates (D2), Chord's slots, the
// Perc-only VCA rule, Spring Ping, the models Phase 1 does not build yet.
#include "engine.h"

#include <cstdarg>
#include <cstdio>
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

// The models Phase 1 does not build yet play Organ until Phase 2: the same sound to the bit.
void testFallbackModels()
{
    testName = "fallback models";
#ifndef ECHELON_UNIT_SANITIZE
    Run organ;
    organ.engine.noteOn (55, 0.8f);
    organ.play (24000);
    for (int m : { 1, 2, 5, 6 })
    {
        Run r;
        r.engine.set (ParamId::model, (float) m);
        r.engine.noteOn (55, 0.8f);
        r.play (24000);
        check (r.left == organ.left, "model %d plays Organ", m);
    }
#endif
    for (int m : { 0, 3, 4, 7 })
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
}

// The level of each model and of Chord against Mono, for the README (measured, not judged by ear).
void reportLevels()
{
    std::printf ("levels (RMS of a held C3 over 0.5-1.5 s, Init otherwise):\n");
    for (int m : { 0, 3, 4, 7 })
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
            std::printf ("  %-6s %-5s %6.1f dBFS\n", modelNames[m], chord ? "Chord" : "Mono", 20.0 * std::log10 (r.rms (24000, 72000) + 1e-12));
        }
}
} // namespace

int main (int argc, char**)
{
    testDrone();
    testKeyPlates();
    testChord();
    testPercOnly();
    testPing();
    testFallbackModels();
    if (argc > 1)
        reportLevels();
    std::printf ("unit: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
