// SPDX-License-Identifier: AGPL-3.0-only
#include "EditHistory.h"

namespace confine
{
namespace
{
// Freeze and Bypass are not part of the history (plan J3, D4).
bool isRecorded (std::size_t i) noexcept
{
    return i != indexOf (Param::freeze) && i != indexOf (Param::bypass);
}

bool differs (const ParameterValues& a, const ParameterValues& b, std::size_t i) noexcept
{
    return isRecorded (i) && ! juce::exactlyEqual (a[i], b[i]);
}

// `current`, with the values that differ between `from` and `to` set to those of `to`.
ParameterValues moved (ParameterValues current, const ParameterValues& from, const ParameterValues& to) noexcept
{
    for (std::size_t i = 0; i < kNumParams; ++i)
        if (differs (from, to, i))
            current[i] = to[i];
    return current;
}
} // namespace

void EditHistory::begin (const ParameterValues& before) { open_ = before; }

void EditHistory::end (const ParameterValues& after)
{
    if (! open_.has_value())
        return;
    const Step step { *open_, after };
    open_.reset();

    bool changed = false;
    for (std::size_t i = 0; i < kNumParams; ++i)
        changed = changed || differs (step.before, step.after, i);
    if (! changed)
        return;

    redo_.clear();
    undo_.push_back (step);
    if (undo_.size() > static_cast<std::size_t> (kDepth))
        undo_.erase (undo_.begin());
}

bool EditHistory::canUndo() const noexcept { return ! undo_.empty(); }
bool EditHistory::canRedo() const noexcept { return ! redo_.empty(); }

std::optional<ParameterValues> EditHistory::undo (const ParameterValues& current)
{
    if (undo_.empty())
        return std::nullopt;
    const auto step = undo_.back();
    undo_.pop_back();
    redo_.push_back (step);
    return moved (current, step.after, step.before);
}

std::optional<ParameterValues> EditHistory::redo (const ParameterValues& current)
{
    if (redo_.empty())
        return std::nullopt;
    const auto step = redo_.back();
    redo_.pop_back();
    undo_.push_back (step);
    return moved (current, step.before, step.after);
}

void EditHistory::clear() noexcept
{
    undo_.clear();
    redo_.clear();
    open_.reset();
}

} // namespace confine
