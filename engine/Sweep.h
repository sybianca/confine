// SPDX-License-Identifier: AGPL-3.0-only
// A resonant band-pass on the effect whose frequency goes up and down (ADR 0017). Both channels share the
// sine. At 0 it is out of the computation and nothing is touched; the sine keeps turning. Safe on the
// audio thread, prepare() included.
#pragma once

#include <algorithm>
#include <cmath>

#include "Ramp.h"

namespace confine
{

class Sweep
{
public:
    // Starts from silence with the settings already in place.
    void prepare (double sampleRate, double percent, double rateHz, double resonancePercent) noexcept
    {
        sampleRate_ = sampleRate;
        rampLength_ = std::max (1, static_cast<int> (std::lround (kRampMs * sampleRate / 1000.0)));
        phase_ = 0.0;
        amount_.reset (static_cast<float> (percent / 100.0));
        rate_.reset (static_cast<float> (rateHz));
        damping_.reset (dampingFor (resonancePercent));
        clear();
    }

    void setTargets (double percent, double rateHz, double resonancePercent) noexcept
    {
        amount_.setTarget (static_cast<float> (percent / 100.0), rampLength_);
        rate_.setTarget (static_cast<float> (rateHz), rampLength_);
        damping_.setTarget (dampingFor (resonancePercent), rampLength_);
    }

    // Skips `samples` of silence: the sine turns as if they had been processed.
    void skip (int samples) noexcept
    {
        for (int n = 0; n < samples; ++n)
        {
            phase_ += static_cast<double> (rate_.next()) / sampleRate_;
            if (phase_ >= 1.0)
                phase_ -= 1.0;
        }
        clear();
    }

    // Filters one stereo sample in place.
    void process (float& left, float& right) noexcept
    {
        const double phase = phase_;
        phase_ += static_cast<double> (rate_.next()) / sampleRate_;
        if (phase_ >= 1.0)
            phase_ -= 1.0;
        const float amount = amount_.next();
        const float damping = damping_.next();
        if (amount <= 0.0f)
        {
            if (dirty_)
                clear();
            return;
        }
        dirty_ = true;

        const double hz = kCentreHz * std::exp2 (kOctaves * std::sin (kTwoPi * phase));
        const auto g = static_cast<float> (std::tan (0.5 * kTwoPi * std::min (hz, kMaxShareOfRate * sampleRate_) / sampleRate_));
        const float a1 = 1.0f / (1.0f + g * (g + damping));
        left = filter (state_[0], left, amount, damping, g, a1);
        right = filter (state_[1], right, amount, damping, g, a1);
    }

private:
    static constexpr double kRampMs = 20.0;
    static constexpr double kTwoPi = 6.28318530717958647692;
    static constexpr double kCentreHz = 700.0;
    static constexpr double kOctaves = 2.3; // each way: 142 Hz to 3.4 kHz
    static constexpr double kMaxShareOfRate = 0.45;
    static constexpr double kMinQ = 0.7, kMaxQ = 27.0; // evenly spaced to the ear: 9 at 70 %
    static constexpr float kDryShare = 0.25f;          // what stays of the unfiltered effect at 100 %
    static constexpr float kPeakGain = 2.0f;           // of the band-pass at its frequency, +6 dB

    struct State
    {
        float ic1 = 0.0f, ic2 = 0.0f;
    };

    static float dampingFor (double resonancePercent) noexcept
    {
        return static_cast<float> (1.0 / (kMinQ * std::pow (kMaxQ / kMinQ, resonancePercent / 100.0)));
    }

    // State-variable form of Andrew Simper; `damping * v1` is the band-pass with a peak gain of 1.
    static float filter (State& s, float x, float amount, float damping, float g, float a1) noexcept
    {
        const float v3 = x - s.ic2;
        const float v1 = a1 * s.ic1 + g * a1 * v3;
        const float v2 = s.ic2 + g * v1;
        s.ic1 = 2.0f * v1 - s.ic1;
        s.ic2 = 2.0f * v2 - s.ic2;
        const float filtered = kDryShare * x + kPeakGain * damping * v1;
        return x + amount * (filtered - x);
    }

    void clear() noexcept
    {
        state_[0] = state_[1] = {};
        dirty_ = false;
    }

    double sampleRate_ = 48000.0;
    double phase_ = 0.0; // of the sine, in turns
    int rampLength_ = 1;
    Ramp amount_; // 0 = out, 1 = full
    Ramp rate_;   // Hz
    Ramp damping_; // 1 / Q
    State state_[2] {};
    bool dirty_ = false;
};

} // namespace confine
