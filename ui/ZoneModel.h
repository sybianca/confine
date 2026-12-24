// SPDX-License-Identifier: AGPL-3.0-only
// Which part of the time axis a highlighted control lights (CONF-33), with its label. Pure functions.
#pragma once

#include <optional>

#include "ResponseModel.h"

namespace confine::ui
{

struct Zone
{
    double fromSeconds = 0.0, toSeconds = 0.0;
    juce::String label;
};

// Only Pre-delay, Shape, Size, Spread, Density, Decay and Freeze (and the two Sync, as their knob) have
// a zone. `curve` gives the window and the end of the tail.
std::optional<Zone> zoneFor (Param highlighted, const ResponseRequest&, const ResponseData& curve);

} // namespace confine::ui
