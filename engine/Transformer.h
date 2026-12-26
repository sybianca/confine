// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <cmath>

#include "Ceiling.h"

namespace confine
{
// One independent crossover per feedback line. Both branches have unit
// slope around zero, so their sum preserves the small-signal loop gain.
class Transformer
{
public:
    void prepare (double sampleRate) noexcept
    {
        constexpr double kTwoPi = 6.283185307179586;
        constexpr double kCornerHz = 280.0;
        constexpr double kDcHz = 5.0;
        coefficient_ = static_cast<float> (-std::expm1 (-kTwoPi * kCornerHz / sampleRate));
        blocker_.prepare (sampleRate, kDcHz);
        low_ = 0.0f;
    }

    void reset() noexcept
    {
        low_ = 0.0f;
        blocker_.reset();
    }

    float process (float x) noexcept
    {
        constexpr float kBassDrive = 140.0f;
        constexpr float kTrebleDrive = 8.0f;
        low_ += coefficient_ * (x - low_);
        const float bass = fastTanh (kBassDrive * low_) / kBassDrive;
        const float treble = fastTanh (kTrebleDrive * (x - low_)) / kTrebleDrive;
        return blocker_.processNormalized (bass + treble);
    }

private:
    DcBlocker blocker_;
    float coefficient_ = 0.0f;
    float low_ = 0.0f;
};
}
