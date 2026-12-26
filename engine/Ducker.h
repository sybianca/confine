// SPDX-License-Identifier: AGPL-3.0-only
// Ducking (ADR 0019): a peak detector on a control signal, and the gains that step the effect, and if asked
// the dry signal, back while that signal plays. Safe on the audio thread, prepare() included.
#pragma once

#include <algorithm>
#include <cmath>

#include "Ramp.h"

namespace confine
{

class Ducker
{
public:
    static constexpr double kRangeDb = 24.0;       // reduction at 100 %
    static constexpr double kAttackMs = 10.0;      // time to the full reduction
    static constexpr double kDetectorWindowMs = 7.0; // peaks are held for one to two of these

    struct Gains
    {
        float effect = 1.0f, dry = 1.0f;
    };

    void prepare (double sampleRate, double effectPercent, double dryPercent, double thresholdDb, double releaseMs) noexcept
    {
        sampleRate_ = sampleRate;
        window_ = std::max (1, samples (kDetectorWindowMs));
        attackStep_ = 1.0f / static_cast<float> (std::max (1, samples (kAttackMs)));
        amountRampLength_ = std::max (1, samples (kAmountRampMs));
        effect_ = dry_ = {};
        effect_.amount.reset (amountOf (effectPercent));
        dry_.amount.reset (amountOf (dryPercent));
        setDetection (thresholdDb, releaseMs);
        smoothing_ = static_cast<float> (1.0 - std::exp (-1000.0 / (kSmoothingMs * sampleRate)));
        reduction_ = current_ = previous_ = deepest_ = 0.0f;
        position_ = 0;
    }

    void setTargets (double effectPercent, double dryPercent, double thresholdDb, double releaseMs) noexcept
    {
        effect_.amount.setTarget (amountOf (effectPercent), amountRampLength_);
        dry_.amount.setTarget (amountOf (dryPercent), amountRampLength_);
        setDetection (thresholdDb, releaseMs);
    }

    // Takes one sample of the control signal and returns the gains of the effect and of the dry signal:
    // each exactly 1 while its amount is 0, and below the threshold.
    Gains next (float keyLeft, float keyRight) noexcept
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

        return { follow (effect_), follow (dry_) };
    }

    // The deepest reduction since the last call, in dB, as a positive number: for the meter.
    float takeDeepestDb() noexcept
    {
        const float deepest = deepest_ * static_cast<float> (kRangeDb);
        deepest_ = 0.0f;
        return deepest;
    }

private:
    static constexpr double kAmountRampMs = 20.0;
    static constexpr double kSmoothingMs = 1.5;  // time constant
    static constexpr float kSettled = 1.0e-5f;   // of the full reduction: 0.00024 dB
    static constexpr float kLogGainAtFull = static_cast<float> (-kRangeDb * 0.11512925464970228); // ln(10) / 20

    struct Side
    {
        Ramp amount; // 0 to 1 of kRangeDb
        float depth = 0.0f, gainFor = 0.0f, gain = 1.0f;
    };

    // Rounds the corners of the ramps, which would otherwise be heard on a low note.
    float follow (Side& side) noexcept
    {
        const float wanted = side.amount.next() * reduction_;
        side.depth = std::abs (wanted - side.depth) < kSettled ? wanted : side.depth + smoothing_ * (wanted - side.depth);
        deepest_ = std::max (deepest_, side.depth);
        if (side.depth != side.gainFor)
        {
            side.gainFor = side.depth;
            side.gain = side.depth > 0.0f ? std::exp (kLogGainAtFull * side.depth) : 1.0f;
        }
        return side.gain;
    }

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
    float smoothing_ = 1.0f, deepest_ = 0.0f;
    Side effect_, dry_;
};

} // namespace confine
