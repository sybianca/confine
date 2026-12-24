// SPDX-License-Identifier: AGPL-3.0-only
// Undo and redo of one compare slot (CONF-37): whole value snapshots, one step per user action. Pure
// logic; CompareSlots feeds it and applies the result with ParameterSet::restore. Not saved with the
// session, not thread safe (CompareSlots locks).
#pragma once

#include <optional>
#include <vector>

#include "ParameterSet.h"

namespace confine
{

class EditHistory
{
public:
    static constexpr int kDepth = 100; // actions (SPEC asks for at least 50)

    void begin (const ParameterValues& before);
    // Records a step unless nothing but Bypass or Freeze changed. Clears redo.
    void end (const ParameterValues& after);

    bool canUndo() const noexcept;
    bool canRedo() const noexcept;
    // The values to restore: `current` with what the step changed put back, so that values moved since
    // outside any gesture (host automation) stay as they are.
    std::optional<ParameterValues> undo (const ParameterValues& current);
    std::optional<ParameterValues> redo (const ParameterValues& current);
    void clear() noexcept;

private:
    struct Step
    {
        ParameterValues before, after;
    };
    std::vector<Step> undo_, redo_;
    std::optional<ParameterValues> open_;
};

} // namespace confine
