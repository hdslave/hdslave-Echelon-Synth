// Echelon's SP-16 page: org.sixteen.screen/2 (dirty rectangles, encoders through clap.remote-controls), with
// org.sixteen.screen/1 kept for hosts that only know it. 780 x 285 between DriftOS's status row and its encoder strip:
// a 44-pixel rail (logotype, PERFORM / STEPS / KEYS / SOUND, PING, PREVIEW and, while a Drone is held, REL DRONE), a
// 181-pixel task area and a 60-pixel status row (the plan, "SP-16"). What encoders 1-6 turn is the host's strip, under
// the canvas: the page names the pages (clap.remote-controls) and does not draw them again.
//
// It draws with the MPC page's kit (screen.h, Kit): the same inks, logotype, strands and section scopes. The picture
// is kept (Canvas16): each region is drawn into scratch and compared with what the host was given, so only changed
// pixels are copied and reported, and a partial repaint equals a whole one by construction. Everything here runs on
// the host's main (UI) thread.
#pragma once

#include "screen.h"

#include <clap/ext/remote-controls.h>
#include <sixteen/screen-v1.h>
#include <sixteen/screen.h>

#include <memory>
#include <new>

namespace echelon
{
// The picture the host was given, and the scratch a region is drawn in. 1.2 MB, made when the page first opens.
class Canvas16
{
public:
    static constexpr int width = SIXTEEN_SCREEN_DEFAULT_WIDTH, height = SIXTEEN_SCREEN_DEFAULT_HEIGHT;
    static constexpr int capacity = 524 * 181; // the largest region (PERFORM's field)

    // A paint starts: into `dest` (destW x destH, `stride` pixels a row), all of it when `whole`.
    void begin (uint32_t* dest_, int destW_, int destH_, int stride_, bool whole_)
    {
        dest = dest_, destW = std::min (destW_, width), destH = std::min (destH_, height), stride = stride_, whole = whole_;
        count = 0;
        if (whole) // a canvas larger than the page: the rest plain
            for (int y = 0; y < destH_; ++y)
                for (int x = (y < height ? width : 0); x < destW_; ++x)
                    dest[y * stride + x] = ink::voidDeep;
    }
    // One region at (x, y), w x h: drawn by `draw` in local coordinates (it clips to the region), then what changed
    // copied. It starts plain, or on `ground`, a colour for each of its rows. True if any pixel changed.
    template<typename Draw>
    bool region (int x, int y, int w, int h, Draw draw, const hdui::Ink* ground = nullptr)
    {
        if (w * h > capacity || x < 0 || y < 0 || x + w > width || y + h > height)
            return false;
        hdui::Raster r { scratch, w, h };
        if (ground == nullptr)
            std::fill_n (scratch, w * h, ink::voidDeep);
        else
            for (int j = 0; j < h; ++j)
                std::fill_n (scratch + j * w, w, ground[j]);
        draw (r);
        int left0 = w, right0 = 0, top0 = h, bottom0 = 0;
        for (int j = 0; j < h; ++j)
        {
            Ink* old = prior + (y + j) * width + x;
            const Ink* row = scratch + j * w;
            if (! whole && std::memcmp (old, row, (size_t) w * sizeof (Ink)) == 0)
                continue;
            int left = 0, right = w;
            if (! whole)
            {
                while (old[left] == row[left])
                    ++left;
                while (old[right - 1] == row[right - 1])
                    --right;
            }
            std::copy (row + left, row + right, old + left);
            if (y + j < destH)
            {
                const int l = std::min (x + left, destW), rr = std::min (x + right, destW);
                if (rr > l)
                    std::copy (row + (l - x), row + (rr - x), dest + (y + j) * stride + l);
            }
            left0 = std::min (left0, left), right0 = std::max (right0, right), top0 = std::min (top0, j), bottom0 = j + 1;
        }
        if (bottom0 == 0)
            return false;
        if (count < maxRects)
            boxes[count] = { x + left0, y + top0, x + right0, y + bottom0 };
        ++count;
        return true;
    }
    // The rectangles changed (whole: the canvas); more than `max`: one around them all.
    uint32_t finish (sixteen_screen_rect_t* out, uint32_t max)
    {
        if (out == nullptr || max == 0)
            return 0;
        auto put = [&] (int x0, int y0, int x1, int y1, uint32_t at) {
            x1 = std::min (x1, destW), y1 = std::min (y1, destH);
            if (x1 <= x0 || y1 <= y0)
                return false;
            out[at] = { (int16_t) x0, (int16_t) y0, (uint16_t) (x1 - x0), (uint16_t) (y1 - y0) };
            return true;
        };
        if (whole)
            return put (0, 0, destW, destH, 0) ? 1u : 0u;
        if (count == 0)
            return 0;
        if ((uint32_t) count <= max && count <= maxRects)
        {
            uint32_t n = 0;
            for (int i = 0; i < count; ++i)
                n += put (boxes[i].x0, boxes[i].y0, boxes[i].x1, boxes[i].y1, n) ? 1u : 0u;
            return n;
        }
        Box all { width, height, 0, 0 };
        for (int i = 0; i < std::min (count, (int) maxRects); ++i)
            all = { std::min (all.x0, boxes[i].x0), std::min (all.y0, boxes[i].y0), std::max (all.x1, boxes[i].x1), std::max (all.y1, boxes[i].y1) };
        if (count > maxRects) // regions past the list: the whole canvas is safe
            all = { 0, 0, width, height };
        return put (all.x0, all.y0, all.x1, all.y1, 0) ? 1u : 0u;
    }
    int changedRegions() const { return count; }

private:
    using Ink = hdui::Ink;
    static constexpr int maxRects = SIXTEEN_SCREEN_MAX_DIRTY;
    struct Box { int x0, y0, x1, y1; }; // x1, y1 past the end
    uint32_t* dest = nullptr;
    int destW = 0, destH = 0, stride = 0, count = 0;
    bool whole = true;
    Box boxes[maxRects] {};
    Ink prior[width * height];
    Ink scratch[capacity];
};

// The SOUND tab's nine banks (the plan's rows of three, paired: 1-2 Voice, 3-4 Mix/Perc, 5-6 Filters, 7-8
// Envelope, 9-10 LFO, 12-13 Spring, 14-15 Clock, then 11 and 16; then 0.4.8's Filter Style row, with the Mixer Drive
// and the two resonances it works with).
struct SoundBank
{
    const char* name;
    Scope scope;
    uint32_t ids[6];
};
namespace banks
{
using namespace ParamId;
inline constexpr int count = 9;
inline constexpr SoundBank list[count] = {
    { "VOICE", Scope::ratios, { playMode, model, tune, spread, character, glide } },
    { "MIX / PERC", Scope::levels, { oscLevel, percLevel, mixerDrive, percPitch, percTone, percDecay } },
    { "FILTERS", Scope::filters, { f1Mode, f1Cutoff, f1Resonance, f2Cutoff, f2Resonance, keyTrack } },
    { "ENVELOPE", Scope::contour, { envMode, attack, decayRelease, chordRetrig, envToF1, envToCharacter } },
    { "LFO", Scope::lfo, { lfoShape, lfoRate, lfoSync, lfoSlew, lfoToPitch, lfoToF2 } },
    { "SPRING", Scope::tank, { springMix, springReturn, springWidth, springTone, springDecay, output } },
    { "CLOCK", Scope::clock, { seqRun, seqRate, clockDiv, seqSync, swing, chance } },
    { "MOD / PATTERN", Scope::ratios, { lfoToSpread, lfoToCharacter, envToSpread, length, direction, quantize } },
    { "FILTER STYLE", Scope::filters, { filterStyle, filterDrive, resoComp, mixerDrive, f1Resonance, f2Resonance } },
};
} // namespace banks

class ScreenSp16 final : Kit
{
public:
    enum Tab : int { perform, stepsTab, keysTab, sound, tabCount };
    // The encoders' pages (clap.remote-controls): PERFORM, the picked step, the tuned key, then the nine banks. The
    // step and key pages follow the selection (the host is told: changed()).
    static constexpr uint32_t remotePageCount = 3 + banks::count, stepPage = 1, keyPage = 2, firstBank = 3;
    // An XY drag holds these two: the glue opens and closes their gestures together.
    static constexpr uint32_t dragX = ParamId::spread, dragY = ParamId::character;

    ScreenSp16 (const std::atomic<float>* values, const PageState& state) : Kit (values, state)
    {
        for (int i = 0; i < ringPoints; ++i)
            ringCos[i] = art::sinTurns ((float) i / ringPoints + 0.25f), ringSin[i] = art::sinTurns ((float) i / ringPoints);
        for (int y = 0; y < taskH; ++y)
        {
            const int d = std::abs (2 * y - taskH) * 255 / taskH; // 0 in the middle, 255 at the edges
            const uint32_t r = 4 + (16 - 4) * (255 - d) / 255, g = 4 + (13 - 4) * (255 - d) / 255, b = 7 + (27 - 7) * (255 - d) / 255;
            vignette[y] = 0xff000000u | r << 16 | g << 8 | b;
        }
    }

    // --- Main thread: what the glue calls ---------------------------------------------------------------------------
    // The page opens: it repaints whole and animates for its first seconds. False when its picture cannot be made.
    bool open()
    {
        if (canvas == nullptr)
            canvas.reset (new (std::nothrow) Canvas16);
        painted = false, dragging = false, target = none, touched = true;
        return canvas != nullptr;
    }
    // The page closes (no TOUCH_UP follows): true when an XY drag was open, whose gestures the glue then ends.
    bool close()
    {
        const bool was = dragging;
        dragging = false, target = none, painted = false;
        return was;
    }
    // A state or preset loaded: nothing to undo.
    void loaded() { clipboard.loaded(), ++clipVersion; }
    bool draggingXY() const { return dragging; }
    // True while it animates: the glue asks for the next frame.
    bool animating() const { return anim; }
    int currentTab() const { return tab; }
    int editStep() const { return picked; }
    int tunedKey() const { return plate; }
    int currentBank() const { return bank; }
    // A tab or a bank was tapped, the one in view included: the glue shows the host its encoders' page again, because
    // the host's may have moved since. Reads once.
    bool takePageAsked()
    {
        const bool was = pageAsked;
        pageAsked = false;
        return was;
    }

    uint32_t pageId() const
    {
        switch (tab)
        {
            case stepsTab: return stepPage;
            case keysTab: return keyPage;
            case sound: return firstBank + (uint32_t) bank;
            default: return 0;
        }
    }
    // A remote page: slots 1-6 on the encoders, 7-8 with SHIFT.
    bool remotePage (uint32_t index, clap_remote_controls_page_t* out) const
    {
        if (index >= remotePageCount || out == nullptr)
            return false;
        *out = {};
        out->page_id = index;
        uint32_t ids[8];
        const char* section = "Sound";
        char name[CLAP_NAME_SIZE];
        pageIds (index, ids, name, sizeof (name));
        if (index == 0)
            section = "Perform";
        else if (index == stepPage)
            section = "Steps";
        else if (index == keyPage)
            section = "Keys";
        std::snprintf (out->section_name, sizeof (out->section_name), "%s", section);
        std::snprintf (out->page_name, sizeof (out->page_name), "%s", name);
        for (int k = 0; k < 8; ++k)
            out->param_ids[k] = ids[k] == hdui::noParam ? CLAP_INVALID_ID : ids[k];
        return true;
    }
    // org.sixteen.screen/1's knobs: the page in view's first six, its name as the strip's tab.
    bool knobs (uint32_t ids[SIXTEEN_SCREEN_V1_KNOB_COUNT], char tabName[SIXTEEN_SCREEN_V1_TAB_NAME_SIZE]) const
    {
        uint32_t all[8];
        char name[CLAP_NAME_SIZE];
        pageIds (pageId(), all, name, sizeof (name));
        for (int k = 0; k < SIXTEEN_SCREEN_V1_KNOB_COUNT; ++k)
            ids[k] = all[k] == hdui::noParam ? SIXTEEN_SCREEN_V1_INVALID_PARAM_ID : all[k];
        std::snprintf (tabName, SIXTEEN_SCREEN_V1_TAB_NAME_SIZE, "ECHELON - %.13s", name);
        return true;
    }

    // Touch, in canvas pixels. A tap acts on what it went down on when it lets go there or within tapSlop of where it
    // went down (a finger's place drifts during a tap), never on a neighbour; a drag in the XY field stays there until
    // it lets go, wherever it goes.
    bool touch (int phase, int x, int y, hdui::Edits& out)
    {
        touched = true;
        if (phase == SIXTEEN_TOUCH_DOWN)
        {
            dragging = false; // a drag whose TOUCH_UP never came ends here
            const int hit = hitTest (x, y);
            if (hit == field)
            {
                dragging = true, target = none;
                dragTo (x, y, out);
                return true;
            }
            target = hit, downX = x, downY = y;
            return hit != none;
        }
        if (phase == SIXTEEN_TOUCH_MOVE)
        {
            if (dragging)
            {
                dragTo (x, y, out);
                return true;
            }
            return target != none;
        }
        if (phase != SIXTEEN_TOUCH_UP)
            return false;
        if (dragging)
        {
            dragTo (x, y, out);
            dragging = false;
            return true;
        }
        const int was = target;
        target = none;
        if (was == none)
            return false;
        const bool near = std::abs (x - downX) <= tapSlop && std::abs (y - downY) <= tapSlop;
        if ((near || hitTest (x, y) == was) && (was != releaseTarget || shown.drone)) // (a Drone may let go meanwhile)
            act (was, out);
        return true;
    }
    // SELECT turned: PERFORM's module, the step, the key to tune, the bank.
    bool turn (int delta, hdui::Edits&)
    {
        if (delta == 0)
            return false;
        touched = true;
        auto move = [delta] (int& at, int count) {
            const int next = std::clamp (at + delta, 0, count - 1);
            const bool moved = next != at;
            at = next;
            return moved;
        };
        switch (tab)
        {
            case stepsTab: return move (picked, 8);
            case keysTab: return move (plate, 8);
            case sound: return move (bank, banks::count);
            default: return move (module, 4);
        }
    }
    // SELECT pushed: PERFORM's module acts, STEPS auditions the step, KEYS latches or lets go of the key, SOUND
    // auditions.
    bool push (hdui::Edits& out)
    {
        touched = true;
        switch (tab)
        {
            case stepsTab: out.press (pressBase + Press::audition + (uint32_t) picked); return true;
            case keysTab: out.press (pressBase + Press::plate + (uint32_t) plate); return true;
            case sound: audition (out, (int) live (ParamId::playMode), (int) live (ParamId::envMode)); return true;
            default: act (moduleTarget + module, out); return true;
        }
    }

    // org.sixteen.screen/2: paints what changed into `pixels` and lists it in `dirty`; the number of rectangles.
    uint32_t render (uint32_t* pixels, int w, int h, int stride, uint32_t nowMs, bool force, sixteen_screen_rect_t* dirty, uint32_t maxDirty)
    {
        if (canvas == nullptr || pixels == nullptr || w <= 0 || h <= 0 || stride < w)
            return 0;
        paint (pixels, w, h, stride, nowMs, force || ! painted);
        painted = true;
        return canvas->finish (dirty, maxDirty);
    }
    // org.sixteen.screen/1: the fixed 780 x 285; true if any pixel changed.
    bool renderV1 (uint32_t* pixels, int stride, uint32_t nowMs, bool force)
    {
        if (canvas == nullptr || pixels == nullptr || stride < Canvas16::width)
            return false;
        const bool whole = force || ! painted;
        paint (pixels, Canvas16::width, Canvas16::height, stride, nowMs, whole);
        painted = true;
        return whole || canvas->changedRegions() > 0;
    }

private:
    using Host = hdui::Host;
    static constexpr int railH = 44, taskY = 44, taskH = 181, contextY = 225, contextH = 60;
    static constexpr int bankPitch = 36; // the SOUND tab's bank buttons: five rows of two in the task area
    static constexpr int tabX = 232, tabPitch = 79, tagX = 552, tagPitch = 76;
    static constexpr int columnPitch = 96, columnX = 8, columnW = 92, halfW = 390;
    static constexpr int fieldX = 256, fieldW = 524, fieldLeft = 52, fieldRight = 500, fieldTop = 16, fieldBottom = 145;
    static constexpr int ringPoints = 32;
    static constexpr int tapSlop = 25; // how far a tap may drift, either way
    // The two values an XY drag shows: a dark plate in the field's top corner, the one away from the finger.
    static constexpr int valuesY = fieldTop + 2, valuesW = 212, valuesH = 48;
    // Touch targets.
    enum : int
    {
        none = 0,
        tabTarget = 1,     // + tab
        pingTarget = 5,
        previewTarget,
        releaseTarget,
        moduleTarget = 8,  // + module (PERFORM)
        copyTarget = 12,
        pasteTarget,
        undoTarget,
        columnTarget = 15, // + step (STEPS)
        clearTarget = 23,
        plateTarget = 24,  // + key (KEYS)
        bankTarget = 32,   // + bank (SOUND)
        field = bankTarget + banks::count,
    };

    std::unique_ptr<Canvas16> canvas;
    StepClipboard clipboard;
    int tab = perform, module = 0, picked = 0, plate = 0, bank = 0, target = none;
    int downX = 0, downY = 0; // where the tap went down
    bool dragging = false, painted = false, touched = true, anim = false;
    bool pageAsked = false, valuesRight = false;
    uint32_t clipVersion = 0;
    uint64_t busyMs = 0, animMs = 0, lastNow = 0, surgeAt = 0, pingAt = 0;
    bool surging = false, pinging = false, pingDue = false;
    struct Shown
    {
        int step = -1, clock = -1;
        uint32_t plates = 0, slots = 0, triggers = 0;
        bool drone = false, sounding = false, sequencing = false, playing = false;
        int meter = -1;
        float character = -1.0f, f1 = -1.0f, lfo = 2.0f, bpm = -1.0f;
    } shown;
    struct Last
    {
        int tab = -1, module = -1, picked = -1, plate = -1, bank = -1, target = -1, glint = -1;
        bool dragging = false, valuesRight = false, animating = false;
        uint32_t frame = 0, clip = 0;
    } last;
    float ringCos[ringPoints] {}, ringSin[ringPoints] {};
    Ink vignette[taskH] {}; // the chamber behind the strands, stored: each of its rows is one colour

    // --- What the page does ---------------------------------------------------------------------------------------------
    // The encoders' page `index`: its eight ids (noParam where empty) and its name.
    void pageIds (uint32_t index, uint32_t ids[8], char* name, size_t size) const
    {
        using namespace ParamId;
        for (int k = 0; k < 8; ++k)
            ids[k] = hdui::noParam;
        auto set = [&] (std::initializer_list<uint32_t> list) {
            int k = 0;
            for (uint32_t id : list)
                ids[k++] = id;
        };
        if (index == 0)
        {
            set ({ spread, character, f1Cutoff, f2Cutoff, springReturn, percLevel, f1Resonance, springMix });
            std::snprintf (name, size, "PERFORM");
        }
        else if (index == stepPage)
        {
            set ({ stepPitch (picked), stepGate (picked), stepVelocity (picked), seqRate, swing, chance, length, direction });
            std::snprintf (name, size, "STEP %02d", picked + 1);
        }
        else if (index == keyPage)
        {
            set ({ stepPitch (plate), attack, decayRelease, f1Cutoff, f2Cutoff, springMix, spread, character });
            std::snprintf (name, size, "KEY %02d", plate + 1);
        }
        else
        {
            const auto& b = banks::list[std::min<uint32_t> (index - firstBank, banks::count - 1)];
            for (int k = 0; k < 6; ++k)
                ids[k] = b.ids[k];
            std::snprintf (name, size, "%s", b.name);
        }
    }

    int hitTest (int x, int y) const
    {
        if (x < 0 || y < 0 || x >= Canvas16::width || y >= Canvas16::height)
            return none;
        if (y < railH)
        {
            if (x >= tabX && x < tabX + 4 * tabPitch)
                return tabTarget + (x - tabX) / tabPitch;
            if (x >= tagX)
            {
                const int t = std::min ((x - tagX) / tagPitch, 2);
                if (t == 0)
                    return pingTarget;
                if (t == 1)
                    return previewTarget;
                return shown.drone ? releaseTarget : none;
            }
            return none;
        }
        if (y >= contextY)
            return none;
        switch (tab)
        {
            case perform:
                if (x >= fieldX)
                    return field;
                if (x >= 4 && x < 252)
                    return moduleTarget + std::min ((y - taskY) / 45, 3);
                return none;
            case stepsTab:
                if (y < taskY + 44)
                    return x >= 548 && x < 616 ? copyTarget : x >= 620 && x < 704 ? pasteTarget : x >= 708 && x < 772 ? undoTarget : none;
                return x >= columnX - 4 && x < columnX - 4 + 8 * columnPitch ? columnTarget + (x - columnX + 4) / columnPitch : none;
            case keysTab:
                if (y < taskY + 44)
                    return x >= 684 && x < 772 ? clearTarget : none;
                return x >= columnX - 4 && x < columnX - 4 + 8 * columnPitch ? plateTarget + (x - columnX + 4) / columnPitch : none;
            default:
                if (x >= 4 && x < 248)
                {
                    const int b = std::min ((y - taskY) / bankPitch, (banks::count - 1) / 2) * 2 + std::min ((x - 4) / 122, 1);
                    return b < banks::count ? bankTarget + b : none;
                }
                return none;
        }
    }

    // A tap let go on its target.
    void act (int what, hdui::Edits& out)
    {
        using namespace ParamId;
        if (what >= tabTarget && what < tabTarget + tabCount)
            tab = what - tabTarget, pageAsked = true;
        else if (what == pingTarget)
            out.press (pressBase + Press::ping), pingDue = true; // its pulse starts at the next frame
        else if (what == previewTarget)
        {
            if (shown.clock == (int) ClockShown::preview)
                out.press (pressBase + Press::previewStop);
            else if (previewable (shown.clock))
                out.press (pressBase + Press::previewPlay);
        }
        else if (what == releaseTarget)
            out.press (pressBase + Press::droneRelease);
        else if (what >= moduleTarget && what < moduleTarget + 4)
        {
            module = what - moduleTarget;
            // MODEL, PLAY MODE and ENV take their next choice (wrapping) and audition it; AUDITION auditions. (The values
            // as they are now: the host may have moved one since the last frame.)
            int playModeNext = (int) live (ParamId::playMode), envModeNext = (int) live (envMode);
            if (module < 3)
            {
                const uint32_t id = module == 0 ? ParamId::model : module == 1 ? ParamId::playMode : ParamId::envMode;
                const Param& p = paramTable[paramIndex (id)];
                float next = live (id) + 1.0f;
                if (next > p.max)
                    next = p.min;
                out.set (id, next);
                if (module == 1)
                    playModeNext = (int) next;
                if (module == 2)
                    envModeNext = (int) next;
            }
            audition (out, playModeNext, envModeNext);
        }
        else if (what == copyTarget)
        {
            clipboard.copy (picked, [this] (uint32_t id) { return live (id); });
            ++clipVersion;
        }
        else if (what == pasteTarget || what == undoTarget)
        {
            const StepEdits e = what == pasteTarget ? clipboard.paste (picked, [this] (uint32_t id) { return live (id); }) : clipboard.undo();
            for (int i = 0; i < e.count; ++i)
                out.set (e.edit[i].id, e.edit[i].value);
            ++clipVersion;
        }
        else if (what >= columnTarget && what < columnTarget + 8)
            picked = what - columnTarget;
        else if (what == clearTarget)
            out.press (pressBase + Press::clearKeys);
        else if (what >= plateTarget && what < plateTarget + 8)
        {
            plate = what - plateTarget;
            out.press (pressBase + Press::plate + (uint32_t) plate);
        }
        else if (what >= bankTarget && what < bankTarget + banks::count)
            bank = what - bankTarget, pageAsked = true;
    }

    // The audition: the drone latches with Env Mode on Drone; in Sequence the picked step; otherwise C4.
    void audition (hdui::Edits& out, int playModeNext, int envModeNext) const
    {
        // A held Drone that stays held (no mode moved) sounds the change itself: a note would move it to C4.
        if (shown.drone && playModeNext == (int) live (ParamId::playMode) && envModeNext == (int) live (ParamId::envMode))
            return;
        if (envModeNext == (int) EnvMode::drone && ! shown.drone)
            out.press (pressBase + Press::droneLatch);
        else if (playModeNext == (int) PlayMode::sequence)
            out.press (pressBase + Press::audition + (uint32_t) picked);
        else
            out.press (pressBase + Press::playNote);
    }

    // The XY field: Spread across, Character up.
    void dragTo (int x, int y, hdui::Edits& out)
    {
        const float fx = ((float) x - (float) (fieldX + fieldLeft)) / (float) (fieldRight - fieldLeft);
        if (fx < 0.47f || fx > 0.53f) // its values stand on the other side (between the two they stay where they are)
            valuesRight = fx < 0.5f;
        const float fy = ((float) (taskY + fieldBottom) - (float) y) / (float) (fieldBottom - fieldTop);
        for (const auto& [id, f] : { std::pair<uint32_t, float> { dragX, fx }, { dragY, fy } })
        {
            const Param& p = paramTable[paramIndex (id)];
            out.set (id, p.min + std::clamp (f, 0.0f, 1.0f) * (p.max - p.min));
        }
    }

    // --- Painting -------------------------------------------------------------------------------------------------------
    void paint (uint32_t* pixels, int w, int h, int stride, uint32_t nowMs, bool whole)
    {
        const uint64_t now = nowMs;
        const bool parameters = sample();
        using namespace ParamId;
        const int stepNow = std::clamp (state.step.load (std::memory_order_relaxed), 0, 7);
        const uint32_t trig = state.triggers.load (std::memory_order_acquire), plates = state.plates.load (std::memory_order_relaxed);
        const uint32_t slots = state.slots.load (std::memory_order_relaxed);
        const int clock = state.clock.load (std::memory_order_relaxed);
        const bool drone = state.drone.load (std::memory_order_relaxed), sounding = state.sounding.load (std::memory_order_relaxed);
        const bool sequencing = state.sequencing.load (std::memory_order_relaxed), playing = state.playing.load (std::memory_order_relaxed);
        const float characterNow = state.character.load (std::memory_order_relaxed), f1Now = state.f1.load (std::memory_order_relaxed);
        const float lfoNow = state.lfo.load (std::memory_order_relaxed), bpmNow = state.bpm.load (std::memory_order_relaxed);
        const int meterNow = std::clamp ((int) (state.level.load (std::memory_order_relaxed) * 8.0f + 0.5f), 0, 8); // eighths, as published
        // Busy (D5): the song playing, a sequence previewing or on its own clock, a note, an input, an encoder or the
        // host moving a value; then for 4 s more.
        const bool busy = touched || parameters || trig != shown.triggers || playing || clock == (int) ClockShown::preview
                          || clock == (int) ClockShown::free;
        touched = false;
        if (busy)
            busyMs = now;
        anim = now >= busyMs && now - busyMs < 4000;
        if (anim)
            animMs += lastNow == 0 || now < lastNow ? 0 : std::min<uint64_t> (now - lastNow, 200);
        lastNow = now;
        if (trig != shown.triggers)
            surgeAt = now, surging = true;
        // What the bodies show of the audio side; the meter and the tempo are the status row's alone (a Drone's level
        // hovering at a meter step repaints that row, not the XY field).
        const bool clockMoved = clock != shown.clock, droneMoved = drone != shown.drone;
        const bool heard = stepNow != shown.step || slots != shown.slots || sounding != shown.sounding || sequencing != shown.sequencing;
        const bool audio = heard || clockMoved || droneMoved || plates != shown.plates || playing != shown.playing;
        // PERFORM and the two rows are drawn again only for a value they show, not for each one that moves (0.4.13: an
        // XY drag moves Spread and Character, and only the field shows them).
        const bool tagsMoved = clockMoved || droneMoved || movedAny ({ ParamId::playMode, seqSync });
        const bool modulesMoved = droneMoved || movedAny ({ ParamId::model, ParamId::playMode, envMode });
        const bool fieldMoved = heard || movedAny ({ spread, character, f1Cutoff, ParamId::model, ParamId::playMode, length, stepGate (0),
                                                     stepGate (1), stepGate (2), stepGate (3), stepGate (4), stepGate (5), stepGate (6), stepGate (7) });
        const bool statusMoved = heard || clockMoved || droneMoved || meterNow != shown.meter || bpmNow != shown.bpm
                                 || movedAny ({ ParamId::model, ParamId::playMode, length });
        const bool modulated = anim && (characterNow != shown.character || f1Now != shown.f1);
        const bool lfoMoved = anim && lfoNow != shown.lfo;
        shown.step = stepNow, shown.plates = plates, shown.slots = slots, shown.clock = clock, shown.drone = drone;
        shown.sounding = sounding, shown.sequencing = sequencing, shown.playing = playing, shown.triggers = trig;
        shown.character = characterNow, shown.f1 = f1Now, shown.lfo = lfoNow, shown.meter = meterNow, shown.bpm = bpmNow;
        if (clipboard.canUndo()) // another value on the step pasted to ends its Undo
        {
            const int s = clipboard.undoTarget();
            for (uint32_t id : { stepPitch (s), stepGate (s), stepVelocity (s) })
                clipboard.edited (id, val (id));
        }
        float surge = -1.0f, ping = -1.0f;
        if (surging && anim && now >= surgeAt && now - surgeAt < 400)
            surge = (float) (now - surgeAt) / 400.0f;
        else
            surging = false;
        if (pingDue)
            pingAt = now, pinging = true, pingDue = false;
        if (pinging && anim && now >= pingAt && now - pingAt < 600)
            ping = (float) (now - pingAt) / 600.0f;
        else
            pinging = false;
        const uint32_t frameNo = (uint32_t) (animMs / 40);
        const int glint = anim ? glintPose (animMs) : 0;
        const bool rested = anim != last.animating;
        const bool selection = whole || rested || tab != last.tab || module != last.module || picked != last.picked || plate != last.plate
                               || bank != last.bank || target != last.target || clipVersion != last.clip;
        const bool dragMoved = dragging != last.dragging || (dragging && valuesRight != last.valuesRight);
        const bool moving = anim && (frameNo != last.frame || surge >= 0.0f || ping >= 0.0f);
        const bool any = selection || parameters || audio;

        Canvas16& c = *canvas;
        c.begin (pixels, w, h, stride, whole);
        if (whole || glint != last.glint)
            c.region (0, 0, tabX, railH, [&] (Raster& r) { logo16 (r, glint); });
        if (selection)
            c.region (tabX, 0, tagX - tabX, railH, [&] (Raster& r) { tabs (r); });
        if (selection || tagsMoved)
            c.region (tagX, 0, Canvas16::width - tagX, railH, [&] (Raster& r) { tags (r); });
        switch (tab)
        {
            case perform:
                if (selection || modulesMoved)
                    c.region (0, taskY, fieldX, taskH, [&] (Raster& r) { modules (r); });
                if (selection || fieldMoved || dragMoved || modulated || moving)
                    c.region (fieldX, taskY, fieldW, taskH, [&] (Raster& r) { xyField (r, frameNo, surge, ping); }, vignette);
                break;
            case stepsTab:
                if (any)
                {
                    c.region (0, taskY, Canvas16::width, 44, [&] (Raster& r) { stepsHeader (r); });
                    for (int half = 0; half < 2; ++half)
                        c.region (half * halfW, taskY + 44, halfW, taskH - 44, [&] (Raster& r) { stepColumns (r, half * halfW); });
                }
                break;
            case keysTab:
                if (any)
                {
                    c.region (0, taskY, Canvas16::width, 44, [&] (Raster& r) { keysHeader (r); });
                    for (int half = 0; half < 2; ++half)
                        c.region (half * halfW, taskY + 44, halfW, taskH - 44, [&] (Raster& r) { keyPlates (r, half * halfW); });
                }
                break;
            default:
                if (selection)
                    c.region (0, taskY, fieldX, taskH, [&] (Raster& r) { bankButtons (r); });
                if (any)
                    c.region (fieldX, taskY, 284, taskH, [&] (Raster& r) { bankList (r); });
                if (any || rested || (banks::list[bank].scope == Scope::lfo && lfoMoved))
                    c.region (540, taskY, 240, taskH, [&] (Raster& r) { bankScope (r); });
                break;
        }
        if (selection || statusMoved)
            c.region (0, contextY, Canvas16::width, contextH, [&] (Raster& r) { statusRow (r); });
        last.tab = tab, last.module = module, last.picked = picked, last.plate = plate, last.bank = bank, last.target = target;
        last.glint = glint, last.dragging = dragging, last.valuesRight = valuesRight, last.animating = anim, last.frame = frameNo, last.clip = clipVersion;
    }

    // Departure Mono at twice its size.
    static void textBig (const Raster& r, int x, int y, const char* s, Ink c)
    {
        for (; *s; ++s, x += 2 * hdui::font::glyphWidth)
        {
            const unsigned ch = static_cast<unsigned char> (*s);
            const auto& glyph = hdui::font::glyphs[(ch >= 32 && ch <= 127 ? ch : '?') - 32];
            for (int j = 0; j < hdui::font::glyphHeight; ++j)
                for (int bits = glyph[j], k = 0; bits; bits >>= 1, ++k)
                    if (bits & 1)
                        r.box (x + 2 * k, y + 2 * j, 2, 2, c);
        }
    }
    // A tab or tag: a parallelogram leaning `lean` pixels to the right over its height.
    static void leaning (const Raster& r, int x, int y, int w, int h, int lean, Ink c)
    {
        for (int j = 0; j < h; ++j)
            r.box (x + lean * (h - 1 - j) / (h - 1), y + j, w, 1, c);
    }
    static void upper (const char* in, char* out, size_t size)
    {
        size_t i = 0;
        for (; in[i] != 0 && i + 1 < size; ++i)
            out[i] = (char) std::toupper ((unsigned char) in[i]);
        out[i] = 0;
    }

    // --- The rail ----------------------------------------------------------------------------------------------------------
    void logo16 (const Raster& r, int glint) const
    {
        using namespace ink;
        logoMark (r, 12, 2, 2, glint);
        r.box (0, railH - 1, r.w, 1, hair);
    }
    void tabs (const Raster& r) const
    {
        using namespace ink;
        static const char* const names[tabCount] = { "PERFORM", "STEPS", "KEYS", "SOUND" };
        for (int t = 0; t < tabCount; ++t)
        {
            const int x = 2 + t * tabPitch;
            const bool on = t == tab, pressed = target == tabTarget + t;
            leaning (r, x, 8, 68, 28, 8, on ? volt : pressed ? titaniumUp : carbonUp);
            textBold (r, x + 4 + (72 - textWidth (names[t])) / 2, 16, names[t], on ? text : pressed ? white : mercury);
        }
        r.box (0, railH - 1, r.w, 1, hair);
    }
    void tags (const Raster& r) const
    {
        using namespace ink;
        const bool previewing = shown.clock == (int) ClockShown::preview;
        auto tag = [&] (int i, const char* name, Ink fill, Ink ink, bool mark) {
            const int x = 2 + i * tagPitch;
            leaning (r, x, 8, 66, 28, 8, target == pingTarget + i ? titaniumUp : fill);
            const int width = textWidth (name) + (mark ? 14 : 0);
            const int left = x + 4 + (70 - width) / 2;
            if (mark)
                registration (r, left + 4, 22, ink);
            textBold (r, left + (mark ? 14 : 0), 16, name, ink);
        };
        tag (0, "PING", carbonUp, uv, true);
        if (previewing || previewable (shown.clock))
            tag (1, previewing ? "STOP" : "PREVIEW", previewing ? volt : carbonUp, previewing ? text : mercury, false);
        else
            tag (1, "PREVIEW", voidUp, muted, false);
        if (shown.drone)
            tag (2, "REL DRONE", crimson, text, false);
        r.box (0, railH - 1, r.w, 1, hair);
    }

    // --- PERFORM ---------------------------------------------------------------------------------------------------------
    void modules (const Raster& r) const
    {
        using namespace ink;
        static const char* const labels[4] = { "01 // MODEL", "02 // PLAY MODE", "03 // ENV", "04 // AUDITION" };
        for (int m = 0; m < 4; ++m)
        {
            const int x = 8, y = 5 + m * 45, w = 240, h = 40;
            const bool focus = m == module, pressed = target == moduleTarget + m;
            chamfered (r, x, y, w, h, 10, pressed ? titaniumUp : carbon, focus ? hair : rule);
            if (focus)
                r.box (x, y, 4, h, volt);
            r.text (x + 12, y + 3, labels[m], muted);
            char value[32];
            Ink ink = white;
            switch (m)
            {
                case 0: upper (modelChoices[std::clamp (model(), 0, 7)], value, sizeof (value)); break;
                case 1: upper (playModeChoices[std::clamp (playMode(), 0, 2)], value, sizeof (value)); break;
                case 2:
                    upper (envModeChoices[std::clamp ((int) val (ParamId::envMode), 0, 2)], value, sizeof (value));
                    if (shown.drone)
                        std::snprintf (value, sizeof (value), "DRONE HELD"), ink = crimson;
                    break;
                default:
                    if ((int) val (ParamId::envMode) == (int) EnvMode::drone && ! shown.drone)
                        std::snprintf (value, sizeof (value), "LATCH DRONE");
                    else if (sequenceMode())
                        std::snprintf (value, sizeof (value), "STEP %02d", picked + 1);
                    else
                        std::snprintf (value, sizeof (value), "C4");
                    ink = uv;
                    break;
            }
            textBig (r, x + 12, y + 15, value, ink);
            if (m < 3) // which of how many
            {
                const int count = m == 0 ? 8 : 3, at = m == 0 ? model() : m == 1 ? playMode() : (int) val (ParamId::envMode);
                for (int i = 0; i < count; ++i)
                    r.box (x + w - 16 - (count - 1 - i) * 7, y + h - 8, 5, 3, i == at ? volt : rule);
            }
            if (focus)
                brackets (r, x - 2, y - 2, w + 4, h + 4, white, 6);
        }
    }

    void xyField (const Raster& r, uint32_t frameNo, float surge, float ping) const
    {
        using namespace ink; // (over the chamber's vignette, the region's ground)
        constexpr int left = fieldLeft, right = fieldRight, top = fieldTop, bottom = fieldBottom;
        const float span = (float) (right - left);
        // F1 across the top: the stored cutoff (Ultraviolet) and, while it moves, where it is now.
        r.box (left, 6, right - left, 1, rule);
        r.text (right + 6, 1, "F1", muted);
        const bool modulated = shown.sounding && anim;
        r.box (left + (int) (val (ParamId::f1Cutoff) * span) - 1, 3, 3, 7, uv);
        if (modulated)
            r.box (left + (int) (std::clamp (shown.f1 / cutoffOctaves, 0.0f, 1.0f) * span), 2, 1, 9, white);
        // The pitch rail: the eight slots numbered up the left edge, each led to its pitch over the first.
        float ends[8];
        art::endpoints (model(), val (ParamId::spread), 1000.0f, ends);
        r.box (44, top, 1, bottom - top + 1, rule);
        for (int y = top; y <= bottom; y += 16)
            r.box (41, y, 3, 1, (y - top) % 64 == 0 ? hair : rule);
        for (int s = 0; s < 8; ++s)
        {
            const float share = std::clamp ((ends[s] - ends[0] - 3.0f * (float) s) / (0.92f * 1000.0f - 21.0f), 0.0f, 1.0f);
            const int ty = bottom - (int) (share * (float) (bottom - top));
            const int ly = bottom - 6 - s * (bottom - top - 12) / 7;
            char n[4] = { (char) ('1' + s), 0, 0, 0 };
            r.text (8, ly - 6, n, art::hues[s]);
            line (r, 17, ly, 40, ty, art::scaled (art::hues[s], 150));
            r.box (40, ty, 8, 1, art::hues[s]);
        }
        // The strands, as on the MPC.
        const float character = modulated ? shown.character : val (ParamId::character);
        art::Look look;
        look.model = model();
        look.spread = val (ParamId::spread);
        look.character = character;
        look.time = (float) frameNo * 0.04f; // the frame's time: a repaint between frames draws the same pose
        look.kinetic = anim;
        look.lit = playMode() == (int) PlayMode::chord ? shown.slots : (shown.sounding ? 0xffu : 0u);
        look.surge = surge, look.ping = ping, look.frame = frameNo;
        art::draw (r, left, right, top, bottom, look);
        // The reticle at the stored Spread and Character: a ring, its cross and four ticks turning while it animates.
        const int rx = left + (int) (val (ParamId::spread) * span), ry = bottom - (int) (val (ParamId::character) * (float) (bottom - top));
        const Ink reticle = dragging ? white : volt;
        if (dragging)
        {
            for (int x = left; x <= right; x += 3)
                r.dot (x, ry, hair);
            for (int y = top; y <= bottom; y += 3)
                r.dot (rx, y, hair);
        }
        for (int i = 0; i < ringPoints; ++i)
            r.dot (rx + (int) std::lround (ringCos[i] * 10.0f), ry + (int) std::lround (ringSin[i] * 10.0f), reticle);
        r.box (rx - 6, ry, 4, 1, reticle), r.box (rx + 3, ry, 4, 1, reticle);
        r.box (rx, ry - 6, 1, 4, reticle), r.box (rx, ry + 3, 1, 4, reticle);
        r.dot (rx, ry, white);
        const float turn = anim ? (float) frameNo * 0.01f : 0.0f;
        for (int q = 0; q < 4; ++q)
        {
            const float a = turn + 0.125f + 0.25f * (float) q;
            const float c = art::sinTurns (a + 0.25f), s = art::sinTurns (a);
            line (r, rx + (int) std::lround (c * 12.0f), ry + (int) std::lround (s * 12.0f), rx + (int) std::lround (c * 16.0f),
                  ry + (int) std::lround (s * 16.0f), reticle);
        }
        // Under the strands: the step strip in Sequence, STORED SPREAD in Chord, the axes otherwise.
        if (sequenceMode())
        {
            for (int s = 0; s < 8; ++s)
            {
                const int x = left + s * 56, y = bottom + 10;
                const bool active = s < stepLength(), head = shown.sequencing && s == shown.step;
                r.box (x, y, 52, 18, head ? volt : carbon);
                if (! active)
                    hatch (r, x, y, 52, 18, rule);
                gateGlyph (r, x + 10, y + 9, (int) val (ParamId::stepGate (s)), head ? text : active ? mercury : muted);
                char n[16];
                std::snprintf (n, sizeof (n), "%02d", s + 1);
                r.text (x + 30, y + 3, n, head ? text : active ? mercuryDim : muted);
                if (s == picked)
                    brackets (r, x - 1, y - 1, 54, 20, white, 4);
            }
        }
        else
        {
            char s[48];
            std::snprintf (s, sizeof (s), "X // %s", playMode() == (int) PlayMode::chord ? "STORED SPREAD" : "SPREAD");
            r.text (left, bottom + 14, s, muted);
            char y[32];
            upper (characterFunction (model()), y, sizeof (y));
            std::snprintf (s, sizeof (s), "Y // %s", y);
            textRight (r, right, bottom + 14, s, muted);
        }
        registration (r, 8, r.h - 8, hair);
        registration (r, r.w - 9, r.h - 8, hair);
        if (dragging)
            dragValues (r);
    }
    // While a finger drags in the field: Spread and Character as they read, large enough to see past it. In Chord mode
    // Spread is only stored (the slots play their keys), so its value is dim there.
    void dragValues (const Raster& r) const
    {
        using namespace ink;
        const int x0 = valuesRight ? fieldRight - valuesW : fieldLeft;
        chamfered (r, x0, valuesY, valuesW, valuesH, 10, voidDeep, hair);
        for (int k = 0; k < 2; ++k)
        {
            const uint32_t id = k == 0 ? dragX : dragY;
            const int x = x0 + 10 + k * 122;
            char s[32];
            upper (label (id), s, sizeof (s));
            r.text (x, valuesY + 4, s, muted);
            format (id, s, sizeof (s));
            textBig (r, x, valuesY + 19, s, k == 0 && playMode() == (int) PlayMode::chord ? muted : white);
        }
    }

    // --- STEPS ---------------------------------------------------------------------------------------------------------
    void button (const Raster& r, int x, int w, const char* name, bool enabled, bool pressed) const
    {
        using namespace ink;
        chamfered (r, x, 4, w, 36, 8, pressed ? volt : enabled ? carbonUp : voidDeep, enabled ? hair : rule);
        textBold (r, x + (w - textWidth (name)) / 2, 16, name, pressed ? text : enabled ? mercury : muted);
    }
    void stepsHeader (const Raster& r) const
    {
        using namespace ink;
        char s[48];
        leaning (r, 8, 8, 82, 28, 8, white);
        std::snprintf (s, sizeof (s), "EDIT %02d", picked + 1);
        textBold (r, 8 + 4 + (86 - textWidth (s)) / 2, 16, s, text);
        const int gate = (int) val (ParamId::stepGate (picked));
        char note[16];
        if (gate == 0)
            std::snprintf (note, sizeof (note), "REST");
        else
            noteName (stepNote (picked), note, sizeof (note));
        textBig (r, 110, 10, note, white);
        std::snprintf (s, sizeof (s), "%+.1f ST", (double) val (ParamId::stepPitch (picked)));
        r.text (110 + 14 * (int) std::strlen (note) + 10, 20, s, mercuryDim);
        upper (gateChoices[std::clamp (gate, 0, 3)], s, sizeof (s));
        r.text (300, 10, "GATE", muted), textBold (r, 300, 24, s, gate == 2 || gate == 3 ? crimson : mercury);
        std::snprintf (s, sizeof (s), "%d", (int) std::lround (val (ParamId::stepVelocity (picked)) * 127.0f));
        r.text (370, 10, "VEL", muted), textBold (r, 370, 24, s, mercury);
        std::snprintf (s, sizeof (s), "%d", stepLength());
        r.text (420, 10, "LEN", muted), textBold (r, 420, 24, s, mercury);
        if (clipboard.hasCopy())
            r.text (470, 16, "COPIED", uv);
        button (r, 548, 68, "COPY", true, target == copyTarget);
        std::snprintf (s, sizeof (s), "PASTE %02d", picked + 1);
        button (r, 620, 84, s, clipboard.hasCopy(), target == pasteTarget);
        button (r, 708, 64, "UNDO", clipboard.canUndo(), target == undoTarget);
    }
    void stepColumns (const Raster& r, int offset) const
    {
        using namespace ink;
        const int length = stepLength();
        constexpr int horizon = 54, reach = 32;
        for (int s = 0; s < 8; ++s)
        {
            const int x = columnX + s * columnPitch - offset, w = columnW, mid = x + w / 2;
            if (x + w < 0 || x >= r.w)
                continue;
            const bool active = s < length, head = shown.sequencing && s == shown.step;
            r.box (x, 0, w, r.h - 2, target == columnTarget + s ? titanium : carbon);
            if (! active)
                hatch (r, x, 0, w, r.h - 2, rule);
            char n[16];
            std::snprintf (n, sizeof (n), "%02d", s + 1);
            if (head)
                r.box (x, 0, w, 16, volt);
            textCentre (r, mid, 2, n, head ? text : active ? mercury : muted);
            const float pitch = val (ParamId::stepPitch (s));
            const int bar = (int) std::lround (pitch / stepPitchRange * (float) reach);
            r.box (x + 6, horizon, w - 12, 1, rule);
            r.box (mid - 10, bar >= 0 ? horizon - bar : horizon + 1, 21, std::abs (bar), head ? volt : active ? uv : uvDeep);
            r.box (mid - 12, horizon - bar - (bar >= 0 ? 1 : 0), 25, 2, head ? volt : active ? mercury : muted);
            const int gate = (int) val (ParamId::stepGate (s));
            gateGlyph (r, mid, 96, gate, ! active ? muted : gate == 2 || gate == 3 ? crimson : gate == 0 ? muted : white);
            char note[16];
            if (gate == 0)
                std::snprintf (note, sizeof (note), "-");
            else
                noteName (stepNote (s), note, sizeof (note));
            textCentre (r, mid, 104, note, active ? mercury : muted);
            const float velocity = val (ParamId::stepVelocity (s));
            r.box (x + 8, 124, w - 16, 4, rule);
            r.box (x + 8, 124, (int) ((float) (w - 16) * velocity), 4, active ? mercuryDim : muted);
            if (s == picked)
                brackets (r, x - 2, 0, w + 4, r.h, white, 8);
        }
    }

    // --- KEYS ------------------------------------------------------------------------------------------------------------
    void keysHeader (const Raster& r) const
    {
        using namespace ink;
        int latched = 0;
        for (int k = 0; k < 8; ++k)
            latched += (shown.plates >> k) & 1u;
        char s[64];
        leaning (r, 8, 8, 82, 28, 8, mercury);
        std::snprintf (s, sizeof (s), latched == 1 ? "%d KEY" : "%d KEYS", latched);
        textBold (r, 8 + 4 + (86 - textWidth (s)) / 2, 16, s, text);
        if (latched == 0)
            r.text (110, 16, "NO KEYS LATCHED: TAP A PLATE", muted);
        else
        {
            int x = 110;
            for (int k = 0; k < 8; ++k)
                if ((shown.plates >> k) & 1u)
                {
                    char note[16];
                    noteName ((float) initRootNote + val (ParamId::stepPitch (k)), note, sizeof (note));
                    textBold (r, x, 16, note, volt);
                    x += textWidth (note) + 12;
                }
        }
        std::snprintf (s, sizeof (s), "E1 TUNES KEY %02d = STEP %02d PITCH", plate + 1, plate + 1);
        r.text (420, 16, s, mercuryDim);
        button (r, 684, 88, "CLEAR", latched != 0, target == clearTarget);
    }
    void keyPlates (const Raster& r, int offset) const
    {
        using namespace ink;
        constexpr int plateTop = 8, plateH = 120;
        for (int k = 0; k < 8; ++k)
        {
            const int x = columnX + k * columnPitch - offset, w = columnW;
            if (x + w < 0 || x >= r.w)
                continue;
            const bool latched = (shown.plates >> k) & 1u, pressed = target == plateTarget + k;
            const bool lit = (shown.slots >> k) & 1u;
            // The blade: dark titanium (liquid mercury while latched), a diagonal gleam across it.
            for (int j = 0; j < plateH; ++j)
                r.box (x, plateTop + j, w, 1, latched ? (j < plateH / 2 ? mercury : mercuryDim) : (j < plateH / 2 ? titaniumUp : titanium));
            for (int j = 0; j < plateH; ++j)
            {
                const int gx = x + (j * 2 + k * 11) % (w + 60) - 30;
                for (int g = 0; g < 4; ++g)
                    if (gx + g >= x && gx + g < x + w)
                        art::blend (r, gx + g, plateTop + j, white, latched ? 70 : pressed ? 60 : 34);
            }
            if (latched) // the crest
                r.box (x, 2, w, 5, volt);
            char n[12], note[16], offsetText[16];
            std::snprintf (n, sizeof (n), "%02d", k + 1);
            const Ink ink = latched ? text : mercury;
            textCentre (r, x + w / 2, plateTop + 6, n, latched ? text : muted);
            const float pitch = val (ParamId::stepPitch (k));
            noteName ((float) initRootNote + pitch, note, sizeof (note));
            textBig (r, x + w / 2 - 7 * (int) std::strlen (note), plateTop + 42, note, ink);
            std::snprintf (offsetText, sizeof (offsetText), "%+.0f", (double) pitch);
            textCentre (r, x + w / 2, plateTop + 74, offsetText, latched ? text : mercuryDim);
            if (lit && latched) // a slot sounding it
                diamond (r, x + w / 2, plateTop + plateH - 14, 4, text, true);
            if (k == plate)
                brackets (r, x - 2, 0, w + 4, plateTop + plateH + 4, white, 8);
        }
    }

    // --- SOUND -----------------------------------------------------------------------------------------------------------
    void bankButtons (const Raster& r) const
    {
        using namespace ink;
        for (int b = 0; b < banks::count; ++b)
        {
            const int x = 8 + (b & 1) * 122, y = 5 + (b >> 1) * bankPitch, w = 118, h = bankPitch - 4;
            const bool on = b == bank, pressed = target == bankTarget + b;
            chamfered (r, x, y, w, h, 8, on ? volt : pressed ? titaniumUp : carbon, on ? 0 : rule);
            char n[4] = { (char) ('1' + b), 0, 0, 0 };
            r.text (x + 8, y + 3, n, on ? text : muted);
            textBold (r, x + 8, y + 17, banks::list[b].name, on ? text : mercury);
        }
    }
    void bankList (const Raster& r) const
    {
        using namespace ink;
        const auto& b = banks::list[bank];
        textBold (r, 8, 4, b.name, white);
        char s[32];
        std::snprintf (s, sizeof (s), "BANK %d/%d", bank + 1, banks::count);
        textRight (r, r.w - 8, 4, s, muted);
        for (int k = 0; k < 6; ++k)
        {
            const uint32_t id = b.ids[k];
            const int y = 24 + k * 26;
            char e[4] = { 'E', (char) ('1' + k), 0, 0 };
            r.text (8, y, e, muted);
            r.text (30, y, label (id), mercury);
            char v[32];
            format (id, v, sizeof (v));
            textBold (r, r.w - 8 - textWidth (v), y, v, white);
            const Param& p = paramTable[paramIndex (id)];
            const float unit = std::clamp ((val (id) - p.min) / (p.max - p.min), 0.0f, 1.0f);
            r.box (30, y + 15, r.w - 38, 1, rule);
            r.box (30, y + 14, (int) ((float) (r.w - 38) * unit), 3, k < 3 ? uv : mercuryDim);
        }
    }
    void bankScope (const Raster& r) const
    {
        using namespace ink;
        const int x0 = 4, y0 = 4, w = r.w - 8, h = r.h - 8;
        r.box (x0, y0, w, h, carbon);
        for (int cx : { x0, x0 + w - 1 })
            for (int cy : { y0, y0 + h - 1 })
            {
                r.box (std::min (cx, cx + (cx == x0 ? 0 : -5)), cy, 6, 1, hair);
                r.box (cx, std::min (cy, cy + (cy == y0 ? 0 : -5)), 1, 6, hair);
            }
        static const char* const titles[] = { "RATIOS", "LEVELS", "F1 > F2", "CONTOUR", "LFO", "TANK", "CLOCK" };
        const Scope which = banks::list[bank].scope;
        r.text (x0 + 6, y0 + 4, titles[(int) which], muted);
        Live live;
        live.sounding = shown.sounding, live.animating = anim, live.sequencing = shown.sequencing, live.step = shown.step;
        drawScope (which, r, x0 + (w - 136) / 2, y0 + (h - 143) / 2 + 4, 136, 143, live);
    }

    // --- The status row ------------------------------------------------------------------------------------------------
    // The host's encoder strip under the canvas names what E1-E6 turn; this row adds what it does not show: the page's
    // name, the step in edit and SHIFT's two encoders, the clock and tempo, the slots sounding, the output, the Drone.
    void statusRow (const Raster& r) const
    {
        using namespace ink;
        r.box (0, 0, r.w, 1, hair);
        for (int x : { 236, 448, 620 })
            r.box (x, 10, 1, 40, rule);
        uint32_t ids[8];
        char name[CLAP_NAME_SIZE], s[64];
        pageIds (pageId(), ids, name, sizeof (name));
        textBold (r, 8, 6, name, volt);
        std::snprintf (s, sizeof (s), "EDIT STEP %02d", picked + 1);
        r.text (8, 24, s, mercuryDim);
        if (ids[6] != hdui::noParam)
        {
            std::snprintf (s, sizeof (s), "SHIFT E1 %s  E2 %s", dockLabel (ids[6]), dockLabel (ids[7]));
            r.text (8, 40, s, muted);
        }
        // The clock: Sequence's state and step, else the tempo; the eight steps' places.
        const int c = std::clamp (shown.clock, 0, 5);
        if (sequenceMode())
        {
            static const char* const names[] = { "", "STOPPED", "PREVIEW", "HOST SYNC", "RUN OFF", "FREE" };
            const bool running = c == (int) ClockShown::hostSync || c == (int) ClockShown::preview || c == (int) ClockShown::free;
            textBold (r, 248, 6, names[c], running ? volt : mercuryDim);
            for (int i = 0; i < 8; ++i)
            {
                const bool head = shown.sequencing && i == shown.step;
                r.box (248 + i * 22, 26, 18, 6, head ? volt : i < stepLength() ? carbonUp : voidUp);
            }
        }
        else
            textBold (r, 248, 6, playMode() == (int) PlayMode::chord ? "CHORD" : "MONO", mercuryDim);
        std::snprintf (s, sizeof (s), "%.1f BPM", (double) shown.bpm);
        r.text (248, 40, s, muted);
        // The slots sounding, in the strands' hues.
        r.text (460, 6, "SLOTS", muted);
        const uint32_t lit = playMode() == (int) PlayMode::chord ? shown.slots : (shown.sounding ? 0xffu : 0u);
        for (int k = 0; k < 8; ++k)
            r.box (460 + k * 19, 26, 15, 18, (lit >> k) & 1u ? art::hues[k] : art::scaled (art::hues[k], 46));
        // The output, sixteen segments; the Drone held, else the model and its mode.
        r.text (632, 6, "OUT", muted);
        for (int i = 0; i < 8; ++i)
            r.box (664 + i * 14, 9, 12, 8, i < shown.meter ? (i >= 6 ? crimson : uv) : rule);
        if (shown.drone)
            textBold (r, 632, 30, "DRONE HELD", crimson);
        else
        {
            std::snprintf (s, sizeof (s), "%s//%s", modelChoices[std::clamp (model(), 0, 7)], playModeChoices[std::clamp (playMode(), 0, 2)]);
            upper (s, s, sizeof (s));
            r.text (632, 30, s, mercury);
        }
    }
};
} // namespace echelon
