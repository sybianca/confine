// SPDX-License-Identifier: AGPL-3.0-only
// What the editor is given. The processor (or a test) owns every object and outlives the editor.
#pragma once

#include <atomic>

#include "CompareSlots.h"
#include "ParameterSet.h"
#include "PresetStore.h"

namespace confine::ui
{

struct Context
{
    ParameterSet& parameters;
    CompareSlots& compare;
    PresetSession& presets;
    const std::atomic<double>& bpm;       // tempo of the last block
    std::atomic<int>& windowScalePercent; // saved with the session by the processor
};

} // namespace confine::ui
