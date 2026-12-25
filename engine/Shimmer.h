// SPDX-License-Identifier: AGPL-3.0-only
// An octave up in each line of the loop (ADR 0017): two read heads cross a short ring twice as fast as
// it is written. The blend keeps the power of the line, so Decay keeps its meaning; as two heads in
// phase can then add level, the result is bounded. The ring is fed all the time, so that nothing old
// comes out when the setting is raised. Memory is taken in prepare(); the rest is safe on the audio
// thread.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "Ceiling.h"
#include "FdnMatrix.h"
#include "Ramp.h"

namespace confine
{

class Shimmer
{
public:
    // Starts from silence with the setting already in place.
    void prepare (double sampleRate, double percent)
    {
        size_ = static_cast<int> (std::lround (kWindowSeconds * sampleRate));
        ring_.assign (static_cast<std::size_t> (size_) * kNumLines, 0.0f);
        rampLength_ = std::max (1, static_cast<int> (std::lround (kRampMs * sampleRate / 1000.0)));
        for (auto& filter : highPass_)
            filter.prepare (sampleRate, kHighPassHz);
        for (int i = 0; i < kNumLines; ++i)
        {
            const double angle = kPi * i / kNumLines;
            shiftSine_[static_cast<std::size_t> (i)] = static_cast<float> (std::sin (angle));
            shiftCosine_[static_cast<std::size_t> (i)] = static_cast<float> (std::cos (angle));
        }
        phase_ = 0.0;
        write_ = 0;
        amount_.reset (static_cast<float> (percent / 100.0));
    }

    void setTarget (double percent) noexcept { amount_.setTarget (static_cast<float> (percent / 100.0), rampLength_); }

    // Once per sample, before the lines. `thaw` is 0 when Freeze holds the loop, 1 otherwise.
    void advance (float thaw) noexcept
    {
        turn();
        const float amount = amount_.next() * thaw;
        active_ = amount > 0.0f;
        if (! active_)
            return;
        constexpr float kQuarterTurn = 1.57079632679489661923f;
        dry_ = std::cos (kQuarterTurn * amount);
        wet_ = std::sin (kQuarterTurn * amount);
        bound_ = std::min (1.0f, amount / kBoundedFrom);
        sine_ = static_cast<float> (std::sin (kPi * phase_));
        cosine_ = static_cast<float> (std::cos (kPi * phase_));
    }

    // Once per sample of a silence that is not processed: the heads keep their place in time.
    void turn() noexcept
    {
        write_ = write_ + 1 == size_ ? 0 : write_ + 1;
        phase_ += 1.0 / (size_ - 2); // the delay shrinks by one sample per sample: an octave up
        if (phase_ >= 1.0)
            phase_ -= 1.0;
    }

    float process (int line, float x) noexcept
    {
        const auto i = static_cast<std::size_t> (line);
        float* ring = ring_.data() + i * static_cast<std::size_t> (size_);
        // Only the shifted part loses its bottom: a constant or a rumble would pile up.
        ring[write_] = highPass_[i].process (x);
        if (! active_)
            return x;

        // Each head fades with sin (pi * its own phase), both taken from the shared sine.
        const float weight[2] = { std::abs (sine_ * shiftCosine_[i] + cosine_ * shiftSine_[i]),
                                  std::abs (cosine_ * shiftCosine_[i] - sine_ * shiftSine_[i]) };
        double phase = phase_ + static_cast<double> (line) / kNumLines;
        float up = 0.0f;
        for (const float w : weight)
        {
            const double turn = phase - static_cast<int> (phase);
            double at = write_ - (1.0 - turn) * (size_ - 2);
            if (at < 0.0)
                at += size_;
            const int index = static_cast<int> (at);
            const auto t = static_cast<float> (at - index);
            const float a = ring[index], b = ring[index + 1 == size_ ? 0 : index + 1];
            up += w * (a + t * (b - a));
            phase += 0.5;
        }
        const float mixed = dry_ * x + wet_ * up;
        return mixed + bound_ * (softClip (mixed, kLineKnee, kLineCeiling) - mixed);
    }

private:
    static constexpr double kPi = 3.14159265358979323846;
    static constexpr double kWindowSeconds = 0.060;
    static constexpr double kRampMs = 50.0;
    static constexpr double kHighPassHz = 100.0;
    static constexpr float kBoundedFrom = 0.05f; // share of the range over which the ceiling comes in

    std::vector<float> ring_;
    std::array<DcBlocker, kNumLines> highPass_;
    std::array<float, kNumLines> shiftSine_ {}, shiftCosine_ {};
    Ramp amount_; // 0 = out, 1 = only the octave above
    double phase_ = 0.0;
    int size_ = 3, write_ = 0, rampLength_ = 1;
    bool active_ = false;
    float dry_ = 1.0f, wet_ = 0.0f, bound_ = 0.0f, sine_ = 0.0f, cosine_ = 1.0f;
};

} // namespace confine
