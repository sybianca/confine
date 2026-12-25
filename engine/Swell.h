// SPDX-License-Identifier: AGPL-3.0-only
// Shape (SPEC.md rule 5, ADR 0011): 128 random taps per channel on the effect input, under a rising
// envelope, over min(Decay, 4 s). The swell feeds the network; at negative Shape it also joins the
// output, through a diffusion of its own, and the network fades out.
// prepare() allocates; everything else is safe on the audio thread.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

#include "ParamTable.h"
#include "Ramp.h"

namespace confine
{

class Swell
{
public:
    static constexpr double kMaxSwellSeconds = 4.0;

    static double lengthSeconds (double decaySeconds) noexcept { return std::min (decaySeconds, kMaxSwellSeconds); }

    // Starts from silence with the settings in place. `level` is the gain of the swell heard directly.
    void prepare (double sampleRate, double shape, double decaySeconds, double level, bool freeze)
    {
        sampleRate_ = sampleRate;
        ringSize_ = spanFor (kMaxSwellSeconds) + 2;
        for (auto& ring : ring_)
            ring.assign (static_cast<std::size_t> (ringSize_), 0.0f);
        write_ = 0;
        fadeLength_ = std::max (1, static_cast<int> (std::lround (kFadeMs * sampleRate / 1000.0)));
        fading_ = false;
        drawTaps();

        const Mix mix = mixFor (shape, level);
        direct_.reset (mix.direct);
        swell_.reset (mix.swell);
        network_.reset (mix.network);
        hold_.reset (freeze ? 1.0 : 0.0);
        heard_.reset (mix.heard);
        range_ = rangeFor (shape);
        computeGains (gain_);
        target_ = gain_;
        gainStepsLeft_ = 0;
        wantedSpan_ = span_ = spanFor (lengthSeconds (decaySeconds));
        placeTaps (delay_, span_);
    }

    // While frozen the network is heard in full, so that a reverse Shape does not hold silence. That hold
    // comes in over `freezeSamples` and, on release, leaves over `returnSamples`, whatever Shape does.
    void setTargets (double shape, double decaySeconds, double level, int rampSamples, bool freeze, int freezeSamples,
                     int returnSamples) noexcept
    {
        const bool wasIdle = idle();
        const Mix mix = mixFor (shape, level);
        direct_.setTarget (mix.direct, rampSamples);
        swell_.setTarget (mix.swell, rampSamples);
        network_.setTarget (mix.network, rampSamples);
        hold_.setTarget (freeze ? 1.0 : 0.0, freeze ? freezeSamples : returnSamples);
        heard_.setTarget (mix.heard, rampSamples);
        wantedSpan_ = spanFor (lengthSeconds (decaySeconds));

        const double range = rangeFor (shape);
        if (range != range_)
        {
            range_ = range;
            computeGains (target_);
            gainStepsLeft_ = std::max (1, rampSamples);
            for (std::size_t c = 0; c < 2; ++c)
                for (std::size_t k = 0; k < kTaps; ++k)
                    step_[c][k] = (target_[c][k] - gain_[c][k]) / static_cast<float> (gainStepsLeft_);
        }

        // Nothing of the swell is heard yet: take the new taps at once, the mix will fade them in.
        if (wasIdle)
        {
            gain_ = target_;
            gainStepsLeft_ = 0;
            fading_ = false;
            span_ = wantedSpan_;
            placeTaps (delay_, span_);
        }
    }

    // One sample of the effect input in, one sample of what feeds the network out.
    void process (float& left, float& right) noexcept
    {
        ring_[0][static_cast<std::size_t> (write_)] = left;
        ring_[1][static_cast<std::size_t> (write_)] = right;

        const bool wasIdle = idle();
        tapsLeft_ = tapsRight_ = 0.0f;
        const float direct = direct_.next();
        const float swell = swell_.next();
        networkShare_ = std::max (network_.next(), static_cast<float> (hold_.next()));
        heardShare_ = heard_.next();

        if (! wasIdle)
        {
            if (! fading_ && wantedSpan_ != span_)
            {
                nextSpan_ = wantedSpan_;
                placeTaps (nextDelay_, nextSpan_);
                fadePosition_ = 0;
                fading_ = true;
            }
            if (gainStepsLeft_ > 0)
                stepGains();

            const float mix = fading_ ? static_cast<float> (++fadePosition_) / static_cast<float> (fadeLength_) : 0.0f;
            float* io[2] = { &left, &right };
            for (std::size_t c = 0; c < 2; ++c)
            {
                float sum = read (c, delay_[c]);
                if (fading_)
                    sum += mix * (read (c, nextDelay_[c]) - sum);
                // Scaled before its diffusion, so that the all-passes never see the taps start at once.
                (c == 0 ? tapsLeft_ : tapsRight_) = heardShare_ * sum;
                *io[c] = direct * *io[c] + swell * sum;
            }
            if (fading_ && fadePosition_ >= fadeLength_)
            {
                delay_ = nextDelay_;
                span_ = nextSpan_;
                fading_ = false;
            }
        }

        if (++write_ == ringSize_)
            write_ = 0;
    }

    // True while the hold of a released Freeze is still leaving, which may take as long as Decay.
    bool releasing() const noexcept { return hold_.moving(); }

    // The swell of the last sample on its own, at the level it is heard at: it never holds the direct input.
    float tapsLeft() const noexcept { return tapsLeft_; }
    float tapsRight() const noexcept { return tapsRight_; }

    // Puts what is heard together for the last sample: the network, and the diffused taps.
    void mixOutput (float& left, float& right, float diffusedLeft, float diffusedRight) const noexcept
    {
        if (networkShare_ != 1.0f)
        {
            left *= networkShare_;
            right *= networkShare_;
        }
        // At or above the centre nothing is added: the network alone, untouched.
        if (diffusedLeft != 0.0f)
            left += diffusedLeft;
        if (diffusedRight != 0.0f)
            right += diffusedRight;
    }

private:
    static constexpr std::size_t kTaps = 128;
    static constexpr double kFadeMs = 50.0;     // Decay moves the taps: crossfade, as for Size
    static constexpr double kFullFeedAt = 50.0; // |Shape| from which the network gets the swell alone
    static constexpr double kGentleRangeDb = 24.0, kSteepRangeDb = 48.0; // envelope, |Shape| <= 50 and 100
    static constexpr std::uint32_t kSeed = 7;   // same taps on every system
    static constexpr double kQuarterTurn = 1.57079632679489661923;

    using Gains = std::array<std::array<float, kTaps>, 2>;
    using Delays = std::array<std::array<int, kTaps>, 2>;

    struct Mix
    {
        float direct, swell, network, heard;
    };

    // Equal-power crossfades. Within kShapeDirectBelow of the centre, the swell does not exist.
    static Mix mixFor (double shape, double level) noexcept
    {
        const double amount = std::abs (shape);
        if (amount < params::kShapeDirectBelow)
            return { 1.0f, 0.0f, 1.0f, 0.0f };
        const double span = amount - params::kShapeDirectBelow;
        const double feed = std::min (span / (kFullFeedAt - params::kShapeDirectBelow), 1.0) * kQuarterTurn;
        Mix mix { static_cast<float> (std::cos (feed)), static_cast<float> (std::sin (feed)), 1.0f, 0.0f };
        if (feed >= kQuarterTurn)
            mix.direct = 0.0f;
        if (shape < 0.0)
        {
            const double out = std::min (span / (100.0 - params::kShapeDirectBelow), 1.0) * kQuarterTurn;
            mix.network = out >= kQuarterTurn ? 0.0f : static_cast<float> (std::cos (out));
            mix.heard = static_cast<float> (std::sin (out) * level);
        }
        return mix;
    }

    static double rangeFor (double shape) noexcept
    {
        const double steepness = std::clamp ((std::abs (shape) - kFullFeedAt) / (100.0 - kFullFeedAt), 0.0, 1.0);
        return kGentleRangeDb + (kSteepRangeDb - kGentleRangeDb) * steepness;
    }

    int spanFor (double seconds) const noexcept { return std::max (1, static_cast<int> (seconds * sampleRate_)); }

    // Position (0 to 1) and sign of each tap: one per slice of the swell, jittered inside it.
    void drawTaps() noexcept
    {
        std::mt19937 rng (kSeed);
        const auto uniform = [&rng] { return static_cast<double> (rng() >> 8) / 16777216.0; };
        for (std::size_t c = 0; c < 2; ++c)
            for (std::size_t k = 0; k < kTaps; ++k)
            {
                position_[c][k] = (static_cast<double> (k) + uniform()) / kTaps;
                sign_[c][k] = uniform() < 0.5 ? -1.0f : 1.0f;
            }
    }

    // Rising envelope, `range_` dB from start to end, with unit energy per channel.
    void computeGains (Gains& gains) const noexcept
    {
        for (std::size_t c = 0; c < 2; ++c)
        {
            std::array<double, kTaps> level {};
            double energy = 0.0;
            for (std::size_t k = 0; k < kTaps; ++k)
            {
                level[k] = std::pow (10.0, -range_ * (1.0 - position_[c][k]) / 20.0);
                energy += level[k] * level[k];
            }
            const double unit = 1.0 / std::sqrt (energy);
            for (std::size_t k = 0; k < kTaps; ++k)
                gains[c][k] = sign_[c][k] * static_cast<float> (level[k] * unit);
        }
    }

    void placeTaps (Delays& delays, int span) const noexcept
    {
        for (std::size_t c = 0; c < 2; ++c)
            for (std::size_t k = 0; k < kTaps; ++k)
                delays[c][k] = 1 + static_cast<int> (position_[c][k] * (span - 1));
    }

    void stepGains() noexcept
    {
        if (--gainStepsLeft_ == 0)
        {
            gain_ = target_;
            return;
        }
        for (std::size_t c = 0; c < 2; ++c)
            for (std::size_t k = 0; k < kTaps; ++k)
                gain_[c][k] += step_[c][k];
    }

    float read (std::size_t channel, const std::array<int, kTaps>& delays) const noexcept
    {
        float sum = 0.0f;
        for (std::size_t k = 0; k < kTaps; ++k)
        {
            int index = write_ - delays[k];
            if (index < 0)
                index += ringSize_;
            sum += gain_[channel][k] * ring_[channel][static_cast<std::size_t> (index)];
        }
        return sum;
    }

    bool idle() const noexcept
    {
        return swell_.value() == 0.0f && ! swell_.moving() && heard_.value() == 0.0f && ! heard_.moving();
    }

    std::array<std::vector<float>, 2> ring_;
    int ringSize_ = 1;
    int write_ = 0;
    double sampleRate_ = 48000.0;

    std::array<std::array<double, kTaps>, 2> position_ {};
    std::array<std::array<float, kTaps>, 2> sign_ {};
    Gains gain_ {}, target_ {}, step_ {};
    int gainStepsLeft_ = 0;
    double range_ = kGentleRangeDb;

    Delays delay_ {}, nextDelay_ {};
    int span_ = 1, nextSpan_ = 1, wantedSpan_ = 1;
    int fadeLength_ = 1;
    int fadePosition_ = 0;
    bool fading_ = false;

    Ramp direct_, swell_, network_, heard_;
    LinearRamp<double> hold_; // 1 while frozen; may take Decay seconds to leave
    float networkShare_ = 1.0f, heardShare_ = 0.0f;
    float tapsLeft_ = 0.0f, tapsRight_ = 0.0f;
};

} // namespace confine
