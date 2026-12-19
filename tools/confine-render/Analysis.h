// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <optional>

#include "WavIO.h"

namespace confine::render
{

struct Report
{
    std::optional<double> peakDbfs;        // highest absolute sample, all channels; empty for silence
    std::optional<double> rmsDbfs;         // over all samples of all channels; empty for silence
    // Time, counted from the first non-zero sample, for the backward-integrated (Schroeder) energy of
    // all channels to fall 60 dB. Empty for silence or if the last frame is still above -60 dB relative to peak frame energy.
    std::optional<double> decay60Seconds;
};

Report analyse (const Audio&);

} // namespace confine::render
