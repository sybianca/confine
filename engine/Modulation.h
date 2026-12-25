// SPDX-License-Identifier: AGPL-3.0-only
// Modulation of the line outputs (SPEC.md rule 9, ADR 0010). One sine drives the 16 lines, each with
// its own phase. It moves what is heard, never the feedback loop, so pitch deviations do not pile up.
// The excursion and the rate are slew-limited, so that turning Depth or Rate never moves the pitch
// further than the deepest setting in play. Safe on the audio thread, prepare() included.
#pragma once

#include <algorithm>
#include <cmath>

#include "FdnMatrix.h"

namespace confine
{

class Modulation
{
public:
    static constexpr double kMaxExcursionSeconds = 0.020;

    // Starts with the excursion already in place.
    void prepare (double sampleRate, double depthCents, double rateHz) noexcept
    {
        sampleRate_ = sampleRate;
        phase_ = 0.0;
        sine_ = 0.0;
        cosine_ = 1.0;
        for (int line = 0; line < kNumLines; ++line)
        {
            const double shift = static_cast<double> ((line * kPhaseStride) % kNumLines) / kNumLines;
            shiftSine_[line] = std::sin (kTwoPi * shift);
            shiftCosine_[line] = std::cos (kTwoPi * shift);
        }
        setTargets (depthCents, rateHz);
        excursion_ = targetExcursion_;
        held_ = slope_;
        speed_ = omega_;
    }

    void setTargets (double depthCents, double rateHz) noexcept
    {
        slope_ = slopeFor (depthCents);
        omega_ = kTwoPi * rateHz / sampleRate_;
        targetExcursion_ = std::min (slope_ / omega_, kMaxExcursionSeconds * sampleRate_);
    }

    // Once per sample. The delay of a line moves by at most `held_` samples per sample: that budget is
    // shared between the change of the excursion and the turning of the sine.
    // With `heard` false only the phase moves: the sines are worked out again at the next heard sample.
    void advance (bool heard = true) noexcept
    {
        if (excursion_ > targetExcursion_)
        {
            // Shrinking, with the depth that was in force: half the budget (in quadrature) each.
            held_ = std::max (held_, slope_);
            const double share = held_ * kHalfPower;
            speed_ = std::min (omega_, share / excursion_);
            excursion_ = std::max (targetExcursion_, excursion_ - share);
        }
        else
        {
            held_ = slope_;
            speed_ = excursion_ > 0.0 ? std::min (omega_, slope_ / excursion_) : omega_;
            const double turning = excursion_ * speed_;
            const double room = std::sqrt (std::max (0.0, slope_ * slope_ - turning * turning));
            excursion_ = std::min (targetExcursion_, excursion_ + room);
        }
        phase_ += speed_ / kTwoPi;
        if (phase_ >= 1.0)
            phase_ -= 1.0;
        if (heard && active())
        {
            sine_ = std::sin (kTwoPi * phase_);
            cosine_ = std::cos (kTwoPi * phase_);
        }
    }

    bool active() const noexcept { return excursion_ > 0.0; }

    // Change of the delay of `line`, in samples, for a line `length` samples long.
    double offset (int line, int length) const noexcept
    {
        if (! active())
            return 0.0;
        // The line's sine from the shared one: two sines a sample for the 16 lines.
        return std::min (excursion_, kMaxShareOfLine * length)
               * (sine_ * shiftCosine_[line] + cosine_ * shiftSine_[line]);
    }

    // Pitch deviation really obtained for a line of `lineMs` once settled: a slow Rate or a short line
    // may not leave room for the whole Depth.
    static double achievedCents (double depthCents, double rateHz, double lineMs) noexcept
    {
        const double perSecond = kTwoPi * rateHz;
        const double excursion = std::min ({ slopeFor (depthCents) / perSecond, kMaxExcursionSeconds,
                                             kMaxShareOfLine * lineMs / 1000.0 });
        return -kCentsPerOctave * std::log2 (1.0 - excursion * perSecond);
    }

private:
    static constexpr double kTwoPi = 6.28318530717958647692;
    static constexpr double kHalfPower = 0.70710678118654752440;
    static constexpr double kMaxShareOfLine = 0.25;
    static constexpr double kCentsPerOctave = 1200.0;
    static constexpr int kPhaseStride = 7; // coprime with 16: neighbouring lengths get distant phases

    // Seconds of delay change per second. Lengthening the delay lowers the pitch, and that side is the
    // larger one in cents: this value keeps it at Depth exactly, and the rising side below.
    static double slopeFor (double depthCents) noexcept { return 1.0 - std::exp2 (-depthCents / kCentsPerOctave); }

    double sampleRate_ = 48000.0;
    double phase_ = 0.0;
    double slope_ = 0.0, held_ = 0.0;
    double omega_ = 0.0, speed_ = 0.0; // radians per sample: wanted, and in force
    double excursion_ = 0.0, targetExcursion_ = 0.0; // samples
    double sine_ = 0.0, cosine_ = 1.0;               // of the shared sine at phase_
    double shiftSine_[kNumLines] = {}, shiftCosine_[kNumLines] = {}; // of each line's own phase
};

} // namespace confine
