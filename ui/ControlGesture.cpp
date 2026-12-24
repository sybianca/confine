// SPDX-License-Identifier: AGPL-3.0-only
#include "ControlGesture.h"

#include <algorithm>
#include <cmath>

namespace confine::ui
{
namespace
{
constexpr bool isSyncedTime (Param p) noexcept { return p == Param::preDelay || p == Param::size; }
constexpr Param syncOf (Param p) noexcept { return p == Param::preDelay ? Param::preDelaySync : Param::sizeSync; }

int noteAt (const ParameterSet& parameters, Param sync) noexcept
{
    return std::clamp (juce::roundToInt (parameters.get (sync)), 1, ControlGesture::kNotes);
}
} // namespace

std::vector<ControlGesture*>& ControlGesture::instances()
{
    static std::vector<ControlGesture*> all; // message thread only
    return all;
}

ControlGesture::ControlGesture (ParameterSet& p, Param param) : parameters_ (p), param_ (param), target_ (param)
{
    instances().push_back (this);
}

ControlGesture::~ControlGesture()
{
    close();
    std::erase (instances(), this);
}

Param ControlGesture::targetOf (const ParameterSet& parameters, Param p) noexcept
{
    return isSyncedTime (p) && parameters.get (syncOf (p)) >= 0.5 ? syncOf (p) : p;
}

double ControlGesture::positionOf (const ParameterSet& parameters, Param p) noexcept
{
    const auto t = targetOf (parameters, p);
    if (t != p)
        return static_cast<double> (noteAt (parameters, t) - 1) / (kNotes - 1);
    return params::toNormalized (infoOf (t), parameters.get (t));
}

// While dragging notes, the range is cut into kNotes equal slices; a run starts in the middle of one.
double ControlGesture::startPosition() const noexcept
{
    if (target_ != param_)
        return (noteAt (parameters_, target_) - 0.5) / kNotes;
    return params::toNormalized (infoOf (target_), parameters_.get (target_));
}

void ControlGesture::start (Run run)
{
    const auto wanted = target();
    if (run_ == run && wanted == target_)
        return;
    close();
    closeNudges();
    run_ = run;
    target_ = wanted;
    position_ = startPosition();
}

// Writes only when the position moves: rounding alone must never open a gesture.
void ControlGesture::moveBy (double delta)
{
    // Keep the end notes centred so reversing one step always leaves the last slice.
    const double inset = target_ != param_ ? 0.5 / kNotes : 0.0;
    const double next = std::clamp (position_ + delta, inset, 1.0 - inset);
    if (juce::exactlyEqual (next, position_))
        return;
    position_ = next;
    apply();
}

void ControlGesture::apply()
{
    const auto& info = infoOf (target_);
    double value = 0.0;
    if (target_ != param_) // notes
        value = 1.0 + std::min (std::floor (position_ * kNotes), static_cast<double> (kNotes - 1));
    else
        value = params::fromNormalized (info, position_);

    const auto& host = parameters_.parameter (target_);
    if (juce::exactlyEqual (host.convertTo0to1 (static_cast<float> (value)), host.getValue()))
        return;
    if (! active_)
    {
        parameters_.beginGesture (target_);
        active_ = true;
    }
    parameters_.set (target_, value);
}

void ControlGesture::finishGesture()
{
    if (! active_)
        return;
    active_ = false;
    parameters_.endGesture (target_);
}

void ControlGesture::close()
{
    stopTimer();
    finishGesture();
    run_ = Run::none;
}

void ControlGesture::closeNudges()
{
    for (auto* other : instances())
        if (other != this && &other->parameters_ == &parameters_ && other->run_ == Run::nudge)
            other->close();
}

void ControlGesture::closeAll (const ParameterSet& parameters)
{
    for (auto* gesture : instances())
        if (&gesture->parameters_ == &parameters)
            gesture->close();
}

void ControlGesture::beginDrag (float mouseY)
{
    close();
    start (Run::drag);
    lastY_ = mouseY;
}

void ControlGesture::drag (float mouseY, bool fine)
{
    if (run_ != Run::drag)
        return;
    start (Run::drag); // Sync may have changed
    const float range = fine ? kFineDragRangePx : kDragRangePx;
    const double delta = static_cast<double> ((lastY_ - mouseY) / range);
    lastY_ = mouseY;
    moveBy (delta);
}

void ControlGesture::endDrag()
{
    if (run_ == Run::drag)
        close();
}

void ControlGesture::nudge (double steps, bool fine)
{
    // A wheel over another knob must not add its own action inside a drag.
    for (const auto* other : instances())
        if (other != this && &other->parameters_ == &parameters_ && other->run_ == Run::drag)
            return;

    const bool dragging = run_ == Run::drag;
    start (dragging ? Run::drag : Run::nudge);

    // Notes have no finer move: one notch or key is one note, with or without Shift.
    const double step = target_ != param_ ? 1.0 / kNotes : (fine ? kFineStep : kStep);
    moveBy (steps * step);
    if (! dragging)
        startTimer (kNudgeGestureMs);
}

void ControlGesture::reset()
{
    close();
    const auto t = target();
    if (t != param_)
    {
        closeNudges();
        parameters_.write (t, 0.0); // Sync off; the milliseconds are kept
        return;
    }
    commit (infoOf (param_).def);
}

void ControlGesture::commit (double value)
{
    close();
    closeNudges();
    const auto& host = parameters_.parameter (param_);
    if (! juce::exactlyEqual (host.convertTo0to1 (static_cast<float> (value)), host.getValue()))
        parameters_.write (param_, value);
}

void ControlGesture::commitPosition (double position)
{
    const auto p = std::clamp (position, 0.0, 1.0);
    const auto t = target();
    if (t == param_)
    {
        commit (params::fromNormalized (infoOf (param_), p));
        return;
    }
    close();
    closeNudges();
    const int note = 1 + juce::roundToInt (p * (kNotes - 1));
    if (note != noteAt (parameters_, t))
        parameters_.write (t, static_cast<double> (note));
}

void ControlGesture::timerCallback() { close(); }

} // namespace confine::ui
