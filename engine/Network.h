// SPDX-License-Identifier: AGPL-3.0-only
// The feedback delay network: 16 delay lines with their loop gains, tone filters and feedback matrix.
// prepare() allocates; everything else is safe on the audio thread.
#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "Diffuser.h"
#include "FdnMatrix.h"
#include "Modulation.h"
#include "Ramp.h"
#include "Shelf.h"

namespace confine
{

class Network
{
public:
    struct Settings
    {
        double sizeMs;
        double spreadPercent;
        double densityPercent;
        double decaySeconds;
        double lowDecayPercent;  // duration below 250 Hz, relative to decaySeconds
        double highDecayPercent; // duration above 4 kHz, relative to decaySeconds
        double depthCents;       // modulation of what is heard
        double rateHz;
    };

    // Reserves the delay memory for the longest Size and starts from silence with `s` already in place.
    void prepare (double sampleRate, double maxSizeMs, const Settings& s);

    // New targets. Lengths crossfade between two read heads; gains and matrix angle ramp.
    void setTargets (const Settings& s) noexcept;

    // One sample in, one sample out.
    void process (float inLeft, float inRight, float& outLeft, float& outRight) noexcept;

private:
    using Lengths = std::array<int, kNumLines>;
    using Gains = std::array<Ramp, kNumLines>;

    Lengths lengthsFor (const Settings& s) const noexcept;
    float gainFor (int length) const noexcept;
    void startFade() noexcept;
    float movedTap (int line, int length) const noexcept;
    float cutFor (int length, double decayPercent) const noexcept;
    void retargetShelves (const Lengths& lengths, int samples) noexcept;

    // The two cuts of one line, in dB, smoothed.
    struct Tone
    {
        Shelf low, high;
        Ramp lowDb, highDb;
    };

    std::vector<float> memory_; // kNumLines consecutive ring buffers of capacity_ samples
    int capacity_ = 0;
    int maxLength_ = 0; // longest line; the rest of capacity_ is room for the modulation
    Modulation modulation_;
    int write_ = 0;
    double sampleRate_ = 48000.0;
    double decaySeconds_ = 1.0;
    double lowDecayPercent_ = 100.0, highDecayPercent_ = 100.0;
    std::array<Tone, kNumLines> tone_ {};

    Lengths current_ {}, next_ {}, wanted_ {};
    Gains currentGain_ {}, nextGain_ {};
    int fadeLength_ = 1;
    int fadePosition_ = 0;
    bool fading_ = false;

    std::array<Diffuser, 2> diffuser_; // left, right: at Density 0 their output is the input
    Ramp angle_;
    float cos_ = 1.0f, sin_ = 0.0f;
    int rampLength_ = 1;
};

} // namespace confine
