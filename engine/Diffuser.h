// SPDX-License-Identifier: AGPL-3.0-only
// Input diffusion (SPEC.md rule 10): four Schroeder all-passes in series, one chain per channel.
// prepare() allocates; everything else is safe on the audio thread.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "Ramp.h"

namespace confine
{

inline constexpr int kDiffusionStages = 4;
using DiffusionDelays = std::array<double, kDiffusionStages>;

// Stage delays in milliseconds. Left and right differ so that the two channels decorrelate.
// A quarter of the prototype's, which would stretch short decays (ADR 0006).
inline constexpr DiffusionDelays kLeftDiffusionMs { 0.74, 1.97, 4.03, 7.97 };
inline constexpr DiffusionDelays kRightDiffusionMs { 0.78, 2.04, 4.15, 8.12 };

// All-pass coefficient at Density 100 %. Scaled by Density below that.
inline constexpr float kMaxDiffusionCoefficient = 0.5f;
inline constexpr double kHalfPi = 1.57079632679489661923;

class Diffuser
{
public:
    // Reserves the stage memory and starts from silence with Density already in place.
    void prepare (double sampleRate, const DiffusionDelays& delaysMs, double densityPercent)
    {
        std::size_t total = 0;
        for (std::size_t s = 0; s < stages_.size(); ++s)
        {
            stages_[s].length = std::max (1, static_cast<int> (std::lround (delaysMs[s] * sampleRate / 1000.0)));
            stages_[s].offset = total;
            stages_[s].position = 0;
            total += static_cast<std::size_t> (stages_[s].length);
        }
        memory_.assign (total, 0.0f);
        amount_.reset (static_cast<float> (densityPercent / 100.0));
        updateShares (amount_.value());
        dirty_ = false;
    }

    // Density in %, reached in `rampSamples`.
    void setDensity (double percent, int rampSamples) noexcept
    {
        amount_.setTarget (static_cast<float> (percent / 100.0), rampSamples);
    }

    // At Density 0 the input comes back untouched, bit for bit, and the stages are empty.
    float process (float x) noexcept
    {
        float amount = amount_.value();
        if (amount_.moving())
        {
            amount = amount_.next();
            updateShares (amount);
        }
        if (amount <= 0.0f)
        {
            if (dirty_)
                clear();
            return x;
        }
        dirty_ = true;

        const float coefficient = kMaxDiffusionCoefficient * amount;
        float y = x;
        for (auto& stage : stages_)
        {
            float& slot = memory_[stage.offset + static_cast<std::size_t> (stage.position)];
            const float delayed = slot;
            const float written = y - coefficient * delayed;
            slot = written;
            y = delayed + coefficient * written;
            if (++stage.position == stage.length)
                stage.position = 0;
        }
        return dry_ * x + wet_ * y;
    }

private:
    struct Stage
    {
        std::size_t offset = 0;
        int length = 1;
        int position = 0;
    };

    // Equal-power crossfade: the dry and diffused signals are largely uncorrelated, so a linear one
    // would dip by 3 dB halfway.
    void updateShares (float amount) noexcept
    {
        const double angle = static_cast<double> (amount) * kHalfPi;
        dry_ = static_cast<float> (std::cos (angle));
        wet_ = static_cast<float> (std::sin (angle));
    }

    void clear() noexcept
    {
        std::fill (memory_.begin(), memory_.end(), 0.0f);
        for (auto& stage : stages_)
            stage.position = 0;
        dirty_ = false;
    }

    std::vector<float> memory_;
    std::array<Stage, kDiffusionStages> stages_ {};
    Ramp amount_;
    float dry_ = 1.0f, wet_ = 0.0f;
    bool dirty_ = false; // the stages hold signal
};

} // namespace confine
