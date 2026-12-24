// SPDX-License-Identifier: AGPL-3.0-only
// The gesture rules of one parameter (CONF-34, SPEC "Gestes"): one user action is one host gesture, so
// one undo point. Knob forwards its mouse, wheel and key events here.
//
// The host gesture begins at the first change, so a click without a move, or a move that changes
// nothing, leaves no undo point. A synced Pre-delay or Size drives its *_sync parameter instead: 14
// notes with equal travel, one wheel notch or arrow key per note, Off unreachable (plan J3, B2).
#pragma once

#include <vector>

#include <juce_events/juce_events.h>

#include "ParameterSet.h"

namespace confine::ui
{

class ControlGesture final : private juce::Timer
{
public:
    static constexpr float kDragRangePx = 180.0f;      // whole range
    static constexpr float kFineDragRangePx = 1200.0f; // with Shift
    static constexpr double kStep = 0.005;             // wheel notch or arrow key, of the range
    static constexpr double kFineStep = 0.00075;       // with Shift
    static constexpr int kNudgeGestureMs = 400;        // a wheel or key run closes after this pause
    static constexpr int kNotes = 14;                  // sync choices 1 (1/64) to 14 (1/1.)

    ControlGesture (ParameterSet&, Param);
    ~ControlGesture() override; // closes an open gesture

    void beginDrag (float mouseY);
    void drag (float mouseY, bool fine);
    void endDrag();

    // `steps` may be fractional (trackpad). Positive raises the value.
    void nudge (double steps, bool fine);

    void reset();             // double-click: default value (synced time: back to Off, plan J3, B3)
    void commit (double value); // typed value or button, as one whole gesture
    void close();             // ends whatever is open

    // Where the dial stands, 0 to 1: the normalised value, or the note of a synced time (0: 1/64).
    double position() const noexcept { return positionOf (parameters_, param_); }
    static double positionOf (const ParameterSet&, Param) noexcept;
    // Writes a dial position as one whole gesture (screen readers: the `set` of makeKnobHandler).
    void commitPosition (double position);

    // Closes every open run on `parameters`. Call before a button, a preset load, undo or A/B, so that
    // a wheel run still waiting for its pause does not swallow that action.
    static void closeAll (const ParameterSet& parameters);

    bool isActive() const noexcept { return active_; }

private:
    enum class Run { none, drag, nudge };

    void timerCallback() override;
    static Param targetOf (const ParameterSet&, Param) noexcept; // the Param, or its *_sync while synced
    Param target() const noexcept { return targetOf (parameters_, param_); }
    double startPosition() const noexcept;
    void start (Run);                    // also retargets when Sync changed under a run
    void moveBy (double delta);
    void apply();                        // position_ to the target, opening the host gesture if needed
    void finishGesture();
    void closeNudges();                  // the runs of the other controls
    static std::vector<ControlGesture*>& instances();

    ParameterSet& parameters_;
    Param param_;
    float lastY_ = 0.0f;
    double position_ = 0.0; // normalised, kept between events so that fine moves are not lost
    bool active_ = false;
    Param target_;
    Run run_ = Run::none;
};

} // namespace confine::ui
