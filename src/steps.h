// hdslave Echelon: the Steps page's Copy Step, Paste to Step N and Undo Paste (../Plans/echelon-synth-plan.md,
// "Audition"). A step is its Pitch, Gate Type and Velocity; Copy takes the three, Paste writes them to another step
// as three parameter edits (the page sends them to the engine and reports them to the host, as any edit), and Undo
// restores the step pasted to, once, until another edit to it or a load. The playhead and the source step stay where
// they are. Main-thread state: the page owns one.
#pragma once

#include "params.h"

#include <cstdint>

namespace echelon
{
struct StepEdit
{
    uint32_t id;
    float value;
};

struct StepEdits
{
    StepEdit edit[3];
    int count = 0;
};

class StepClipboard
{
public:
    // Takes step `step`'s three values from `value` (any callable: parameter id -> current value).
    template <class Value>
    void copy (int step, Value&& value)
    {
        if (step < 0 || step >= 8)
            return;
        for (int i = 0; i < 3; ++i)
            copied[i] = (float) value (idOf (step, i));
        haveCopy = true;
    }
    bool hasCopy() const { return haveCopy; }

    // The edits that write the copied values to step `step`, remembering what they replace for one Undo. None without
    // a copy.
    template <class Value>
    StepEdits paste (int step, Value&& value)
    {
        StepEdits out;
        if (! haveCopy || step < 0 || step >= 8)
            return out;
        for (int i = 0; i < 3; ++i)
        {
            before[i] = (float) value (idOf (step, i));
            out.edit[out.count++] = { idOf (step, i), copied[i] };
            pasted[i] = copied[i];
        }
        undoStep = step;
        return out;
    }

    // The edits that put the pasted step back as it was; then Undo is spent.
    StepEdits undo()
    {
        StepEdits out;
        if (undoStep < 0)
            return out;
        for (int i = 0; i < 3; ++i)
            out.edit[out.count++] = { idOf (undoStep, i), before[i] };
        undoStep = -1;
        return out;
    }
    bool canUndo() const { return undoStep >= 0; }
    int undoTarget() const { return undoStep; }

    // Every parameter change from anywhere (the page, the host, automation): another value on the pasted step ends
    // the Undo. A host echoing the pasted value back does not.
    void edited (uint32_t id, float value)
    {
        if (undoStep < 0)
            return;
        for (int i = 0; i < 3; ++i)
            if (id == idOf (undoStep, i) && value != pasted[i])
                undoStep = -1;
    }
    // A preset or project load: nothing to undo.
    void loaded() { undoStep = -1; }

private:
    static uint32_t idOf (int step, int field)
    {
        return field == 0 ? ParamId::stepPitch (step) : field == 1 ? ParamId::stepGate (step) : ParamId::stepVelocity (step);
    }
    float copied[3] {}, pasted[3] {}, before[3] {};
    bool haveCopy = false;
    int undoStep = -1;
};
} // namespace echelon
