// SPDX-License-Identifier: AGPL-3.0-only
// The audio engine: parameter values, the delay network, the tone and width of the effect, the dry/wet
// mix and the output gain. No JUCE here.
// Everything the audio thread needs is reserved in the constructor or in prepare().
#pragma once

#include <array>
#include <string_view>

#include "Cut.h"
#include "Ducker.h"
#include "Network.h"
#include "ParamTable.h"
#include "PreDelay.h"
#include "Sweep.h"
#include "Ramp.h"
#include "Tempo.h"

namespace confine
{

class Engine
{
public:
    Engine();

    void prepare (double sampleRate, int maxBlockSize);

    // Physical value (ms, s, %, ...), clamped to the range. Returns false for an unknown id.
    // Non-finite values are ignored.
    bool setParameter (std::string_view id, double value);
    void setParameter (std::size_t index, double value) noexcept; // index in params::kAll
    double getParameter (std::string_view id) const;

    // Host tempo, for the synced Pre-delay and Size. An unusable value means 120 BPM.
    void setTempo (double bpm) noexcept { bpm_ = tempo::sanitiseBpm (bpm); }

    // What Pre-delay and Size really last: the knob, or the synced note. Not safe to call while another
    // thread runs the engine.
    tempo::Duration preDelayDuration() const noexcept;
    tempo::Duration sizeDuration() const noexcept;
    static tempo::Duration sizeDuration (double sizeMs, double syncChoice, double bpm) noexcept;
    static tempo::Duration preDelayDuration (double preDelayMs, double syncChoice, double bpm) noexcept;

    // Channel pointers may alias (in-place). numIn is 1 or 2, numOut is 2. A mono input feeds both outputs.
    // `side` holds the side-chain (ADR 0019): 0 to 2 channels, which may alias the outputs too.
    void process (const float* const* in, int numIn, float* const* out, int numOut, int numSamples,
                  const float* const* side = nullptr, int numSide = 0) noexcept;

    // How far ducking lowered the sound at its deepest since the last call, in dB. Audio thread only.
    float takeDuckReductionDb() noexcept { return ducker_.takeDeepestDb(); }

    // Time the effect takes to die out, for the host: infinite when frozen or at the end of the Decay
    // range, unless a reverse Shape at -100 leaves only the swell to be heard.
    static double tailSeconds (double decay, double preDelayMs, double shape, bool freeze = false, double sizeMs = 0.0,
                               double heatPercent = 0.0, double spreadPercent = 0.0) noexcept;

    // Pitch deviation of the modulation really obtained, in cents, on the median of the sixteen lines.
    static double achievedDepthCents (double depthCents, double rateHz, double sizeMs, double spreadPercent) noexcept;

    double sampleRate() const noexcept { return sampleRate_; }

    // True while the effect is skipped: input and loop have been silent for longer than any memory holds.
    bool asleep() const noexcept { return asleep_; }
    // On by default. Off gives the reference a sleeping engine is measured against.
    void setSleepEnabled (bool enabled) noexcept { sleepEnabled_ = enabled; }

private:
    std::array<double, params::kAll.size()> values_ {};
    Network::Settings networkSettings() const noexcept;

    PreDelay preDelay_; // effect input only: the dry signal never goes through it
    Network network_;
    Sweep sweep_;          // on the effect only
    Cut lowCut_, highCut_; // on the effect only
    Ducker ducker_;        // on the effect and on the dry signal
    Ramp inputGate_;       // effect input: 0 while frozen
    Ramp guard_;           // ceiling on the effect: 1 = infinite Decay or Freeze
    Ramp width_;           // of the effect: 0 = mono, 1 = as the network gives it
    Ramp wetAmount_;       // Mix, forced to 0 by Bypass
    Ramp outputGain_;      // Output, forced to unity by Bypass
    int levelRampLength_ = 1;
    int gateRampLength_ = 1;
    bool prepared_ = false;
    double sampleRate_ = 48000.0;
    double bpm_ = tempo::kDefaultBpm;
    bool sleepEnabled_ = true;
    bool asleep_ = false;
    int quietSamples_ = 0; // how long input, loop and effect have been silent with nothing changed
    int quietNeeded_ = 1;
    std::array<double, params::kAll.size()> lastValues_ {};
    double lastBpm_ = 0.0;

    bool mayStaySilent (const float* left, const float* right, int numSamples) noexcept;
};

} // namespace confine
