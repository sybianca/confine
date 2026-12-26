// SPDX-License-Identifier: AGPL-3.0-only
// The feedback delay network: 16 delay lines with their loop gains, tone filters and feedback matrix.
// prepare() allocates; everything else is safe on the audio thread.
#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "Ceiling.h"
#include "Diffuser.h"
#include "FdnMatrix.h"
#include "Modulation.h"
#include "Ramp.h"
#include "Shelf.h"
#include "Shimmer.h"
#include "Swell.h"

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
        double decaySeconds;     // infinite at the end of the Decay range (SPEC.md rule 7)
        double lowDecayPercent;  // duration below 250 Hz, relative to decaySeconds
        double highDecayPercent; // duration above 4 kHz, relative to decaySeconds
        double depthCents;       // modulation of what is heard
        double rateHz;
        double shape;            // -100 to +100 (SPEC.md rule 5)
        bool freeze;             // SPEC.md rule 6: the loop holds, its input closes
        bool closed;             // the input alone closes: Bypass over an endless tail
        double swirlPercent;     // how much of the movement goes into the loop (ADR 0017)
        double heatPercent;      // saturation in the loop (ADR 0017)
        double shimmerPercent;   // share of each line sent an octave up (ADR 0017)
    };

    // Reserves the delay memory for the longest Size and starts from silence with `s` already in place.
    void prepare (double sampleRate, double maxSizeMs, const Settings& s);

    // New targets. Lengths crossfade between two read heads; gains and matrix angle ramp.
    void setTargets (const Settings& s) noexcept;

    // One sample in, one sample out.
    void process (float inLeft, float inRight, float& outLeft, float& outRight) noexcept;

    // Watching costs time: it is only asked for while the input is silent.
    void watch (bool on) noexcept { watching_ = on; }

    // Loudest value written into the lines while watched, since the last call. The loop is what is watched for silence:
    // a reverse Shape may leave it ringing unheard.
    float takeLoudest() noexcept
    {
        const float result = loudest_;
        loudest_ = 0.0f;
        return result;
    }

    // True while a change that outlasts any memory is still under way.
    bool settling() const noexcept { return swell_.releasing(); }

    // Skips `samples` of silence: modulation and shimmer go on turning, the memories stay as they are.
    void skip (int samples) noexcept;

public:
    // True when Heat gives back to the shortest line at least what Decay takes from it (ADR 0020): the tail then
    // sustains itself. Otherwise `seconds` is the longest time that line needs to lose 60 dB.
    static bool sustains (double decaySeconds, double sizeMs, double spreadPercent, double heatPercent,
                          double* seconds = nullptr) noexcept;

    // Median of the sixteen line times at these settings, in ms.
    static double medianLineMs (double sizeMs, double spreadPercent) noexcept;

private:
    using Lengths = std::array<int, kNumLines>;
    using Gains = std::array<Ramp, kNumLines>;

    Lengths lengthsFor (const Settings& s) const noexcept;
    float gainFor (int length) const noexcept;
    void startFade() noexcept;
    float movedTap (int line, int length) const noexcept;
    float cutFor (int length, double decayPercent) const noexcept;
    void retargetShelves (const Lengths& lengths, int samples) noexcept;
    double swellLevel (const Lengths& lengths, double decaySeconds) const noexcept;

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
    float loudest_ = 0.0f;
    bool watching_ = false;
    double sampleRate_ = 48000.0;
    double decaySeconds_ = 1.0; // as set
    double loopDecay_ = 1.0;    // what the gains in the loop follow: infinite while frozen
    Ramp hold_;                 // 0 = running, 1 = frozen
    Ramp open_;                 // 0 = the lines take no input
    bool frozen_ = false;
    Ramp endless_;              // 1 = infinite Decay, not frozen: the lines are clipped, the input loses its DC
    std::array<DcBlocker, 2> dcBlocker_;
    double lowDecayPercent_ = 100.0, highDecayPercent_ = 100.0;
    std::array<Tone, kNumLines> tone_ {};

    Lengths current_ {}, next_ {}, wanted_ {};
    Gains currentGain_ {}, nextGain_ {};
    int fadeLength_ = 1;
    int fadePosition_ = 0;
    bool fading_ = false;

    Swell swell_;
    std::array<Diffuser, 2> diffuser_; // left, right: at Density 0 their output is the input
    std::array<Diffuser, 2> heardDiffuser_; // the same, for the swell heard directly (no direct input)
    Ramp swirl_; // 0 = the loop is still, 1 = it takes what is heard moving
    Ramp heat_;  // 0 = the loop is linear
    Shimmer shimmer_;
    std::array<DcBlocker, kNumLines> heatBlocker_; // on the saturated part: a loop that gains keeps no offset
    bool heated_ = false;
    std::array<float, kNumLines> boost_ {}, boostGain_ {}, boostHeat_ {}; // gain Heat gives back, per line
    Ramp angle_;
    float cos_ = 1.0f, sin_ = 0.0f;
    int rampLength_ = 1;
};

} // namespace confine
