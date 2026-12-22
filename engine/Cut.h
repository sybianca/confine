// SPDX-License-Identifier: AGPL-3.0-only
// Low cut and High cut on the effect (ADR 0008): a stereo second-order Butterworth filter, 12 dB per
// octave, in the state-variable form of Andrew Simper. Off takes it out of the computation; going to
// or from Off crossfades with the unfiltered signal. Safe on the audio thread, prepare() included.
#pragma once

#include <cmath>

#include "Ramp.h"

namespace confine
{

class Cut
{
public:
    enum class Type { lowCut, highCut };

    // Starts from silence with the frequency, or Off, already in place.
    void prepare (Type type, double sampleRate, double hz, bool off) noexcept
    {
        type_ = type;
        sampleRate_ = sampleRate;
        rampLength_ = static_cast<int> (std::lround (kRampMs * sampleRate / 1000.0));
        amount_.reset (off ? 0.0f : 1.0f);
        octave_.reset (octaveOf (hz));
        updateCoefficients (octave_.value());
        clear();
    }

    // While off, `hz` is ignored: the filter fades out where it was.
    void setTarget (double hz, bool off) noexcept
    {
        if (! off)
        {
            if (! active())
            {
                octave_.reset (octaveOf (hz)); // coming back from Off: fade in already in place
                updateCoefficients (octave_.value());
            }
            else
                octave_.setTarget (octaveOf (hz), rampLength_);
        }
        amount_.setTarget (off ? 0.0f : 1.0f, rampLength_);
    }

    bool active() const noexcept { return amount_.moving() || amount_.value() > 0.0f; }

    // Filters one stereo sample in place. When off, the sample is not touched.
    void process (float& left, float& right) noexcept
    {
        if (! active())
        {
            if (dirty_)
                clear();
            return;
        }
        dirty_ = true;
        if (octave_.moving())
            updateCoefficients (octave_.next());
        const float amount = amount_.next();
        left = filter (state_[0], left, amount);
        right = filter (state_[1], right, amount);
    }

private:
    static constexpr double kRampMs = 20.0; // frequency changes and the fade to or from Off
    static constexpr float kDamping = 1.41421356237309504880f; // 1 / Q, Q = 1 / sqrt(2): Butterworth

    struct State
    {
        float ic1 = 0.0f, ic2 = 0.0f;
    };

    // The frequency is smoothed in octaves, so that a sweep moves evenly to the ear.
    static float octaveOf (double hz) noexcept { return static_cast<float> (std::log2 (hz)); }

    void updateCoefficients (float octave) noexcept
    {
        constexpr double kPi = 3.14159265358979323846;
        const auto g = static_cast<float> (std::tan (kPi * std::exp2 (static_cast<double> (octave)) / sampleRate_));
        a1_ = 1.0f / (1.0f + g * (g + kDamping));
        a2_ = g * a1_;
        a3_ = g * a2_;
    }

    float filter (State& s, float x, float amount) noexcept
    {
        const float v3 = x - s.ic2;
        const float v1 = a1_ * s.ic1 + a2_ * v3;
        const float v2 = s.ic2 + a2_ * s.ic1 + a3_ * v3;
        s.ic1 = 2.0f * v1 - s.ic1;
        s.ic2 = 2.0f * v2 - s.ic2;
        const float y = type_ == Type::lowCut ? x - kDamping * v1 - v2 : v2;
        return amount >= 1.0f ? y : x + amount * (y - x);
    }

    void clear() noexcept
    {
        state_[0] = state_[1] = {};
        dirty_ = false;
    }

    Type type_ = Type::lowCut;
    double sampleRate_ = 48000.0;
    int rampLength_ = 1;
    Ramp amount_; // 0 = Off, 1 = filtering
    Ramp octave_; // log2 of the frequency in Hz
    float a1_ = 1.0f, a2_ = 0.0f, a3_ = 0.0f;
    State state_[2] {};
    bool dirty_ = false;
};

} // namespace confine
