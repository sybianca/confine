// SPDX-License-Identifier: AGPL-3.0-only
// Ducking of the effect (ADR 0019): a peak detector on a control signal, and the gain that steps the effect
// back while that signal plays. Safe on the audio thread, prepare() included.
#pragma once

#include <algorithm>
#include <cmath>

#include "Ramp.h"

namespace confine
{

class Ducker
{
public:
    static constexpr double kRangeDb = 24.0;       // reduction at Duck 100 %
    static constexpr double kAttackMs = 10.0;      // time to the full reduction
    static constexpr double kDetectorWindowMs = 10.0; // peaks are held for one to two of these

    void prepare (double sampleRate, double amountPercent, double thresholdDb, double releaseMs) noexcept
    {
        sampleRate_ = sampleRate;
        window_ = std::max (1, samples (kDetectorWindowMs));
        attackStep_ = 1.0f / static_cast<float> (std::max (1, samples (kAttackMs)));
        amountRampLength_ = std::max (1, samples (kAmountRampMs));
        amount_.reset (amountOf (amountPercent));
        setDetection (thresholdDb, releaseMs);
        smoothing_ = static_cast<float> (1.0 - std::exp (-1000.0 / (kSmoothingMs * sampleRate)));
        reduction_ = current_ = previous_ = depth_ = 0.0f;
        position_ = 0;
        gainFor_ = 0.0f;
        gain_ = 1.0f;
    }

    void setTargets (double amountPercent, double thresholdDb, double releaseMs) noexcept
    {
        amount_.setTarget (amountOf (amountPercent), amountRampLength_);
        setDetection (thresholdDb, releaseMs);
    }

    // Takes one sample of the control signal and returns the gain of the effect: exactly 1 at Duck 0 and
    // below the threshold.
    float next (float keyLeft, float keyRight) noexcept
    {
        current_ = std::max ({ current_, std::abs (keyLeft), std::abs (keyRight) });
        const float level = std::max (current_, previous_);
        if (++position_ >= window_)
        {
            position_ = 0;
            previous_ = current_;
            current_ = 0.0f;
        }

        // From nothing at the threshold to everything 6 dB above it (twice the amplitude).
        const float target = std::clamp ((level - threshold_) / threshold_, 0.0f, 1.0f);
        reduction_ = target > reduction_ ? std::min (target, reduction_ + attackStep_)
                                         : std::max (target, reduction_ - releaseStep_);

        // Rounds the corners of the ramps, which would otherwise be heard on a low note.
        const float wanted = amount_.next() * reduction_;
        depth_ = std::abs (wanted - depth_) < kSettled ? wanted : depth_ + smoothing_ * (wanted - depth_);
        if (depth_ != gainFor_)
        {
            gainFor_ = depth_;
            gain_ = depth_ > 0.0f ? std::exp (kLogGainAtFull * depth_) : 1.0f;
        }
        return gain_;
    }

private:
    static constexpr double kAmountRampMs = 20.0;
    static constexpr double kSmoothingMs = 1.5;  // time constant
    static constexpr float kSettled = 1.0e-5f;   // of the full reduction: 0.00024 dB
    static constexpr float kLogGainAtFull = static_cast<float> (-kRangeDb * 0.11512925464970228); // ln(10) / 20

    static float amountOf (double percent) noexcept { return static_cast<float> (percent / 100.0); }
    int samples (double ms) const noexcept { return static_cast<int> (std::lround (ms * sampleRate_ / 1000.0)); }

    void setDetection (double thresholdDb, double releaseMs) noexcept
    {
        if (thresholdDb != thresholdDb_)
        {
            thresholdDb_ = thresholdDb;
            threshold_ = static_cast<float> (std::pow (10.0, thresholdDb / 20.0));
        }
        releaseStep_ = 1.0f / static_cast<float> (std::max (1, samples (releaseMs)));
    }

    double sampleRate_ = 48000.0;
    double thresholdDb_ = 0.0;
    int window_ = 1, position_ = 0, amountRampLength_ = 1;
    float current_ = 0.0f, previous_ = 0.0f; // peaks of this window and of the one before
    float threshold_ = 1.0f;
    float reduction_ = 0.0f;                 // 0 = effect untouched, 1 = down by the full amount
    float attackStep_ = 1.0f, releaseStep_ = 1.0f;
    float depth_ = 0.0f, smoothing_ = 1.0f;
    float gainFor_ = 0.0f, gain_ = 1.0f;
    Ramp amount_;
};

} // namespace confine
