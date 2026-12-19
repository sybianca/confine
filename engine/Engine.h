// SPDX-License-Identifier: AGPL-3.0-only
// The audio engine. J0: a strict passthrough that already owns the parameter values. No JUCE here.
// Everything the audio thread needs is reserved in the constructor or in prepare().
#pragma once

#include <array>
#include <string_view>

#include "ParamTable.h"

namespace confine
{

class Engine
{
public:
    Engine();

    void prepare (double sampleRate, int maxBlockSize);

    // Physical value (ms, s, %, ...), clamped to the range. Returns false for an unknown id.
    bool setParameter (std::string_view id, double value);
    double getParameter (std::string_view id) const;

    // Channel pointers may alias (in-place). numIn is 1 or 2, numOut is 2. A mono input feeds both outputs.
    void process (const float* const* in, int numIn, float* const* out, int numOut, int numSamples) noexcept;

    double sampleRate() const noexcept { return sampleRate_; }

private:
    std::array<double, params::kAll.size()> values_ {};
    double sampleRate_ = 48000.0;
};

} // namespace confine
