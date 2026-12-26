// SPDX-License-Identifier: AGPL-3.0-only
#include "Engine.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace confine
{
namespace
{
constexpr double kLevelRampMs = 20.0;     // Mix, Width, Output and Bypass smoothing.
constexpr double kGateRampMs = 50.0;      // Freeze closing and opening the input (SPEC.md rule 6).
// A host's "0 dB" comes back from its normalised float a hair off: snap it, so that unity stays bit exact.
constexpr double kOutputUnityToleranceDb = 0.001;
constexpr float kNetworkInputLimit = 64.0f; // +36 dBFS: keeps a wild input from overflowing the loop.
constexpr double kDiffusionTailSeconds = 0.1; // the diffusion rings on after the last tap of a swell
constexpr float kSilence = 1.0e-7f;           // -140 dBFS: below this the effect may sleep
constexpr double kQuietMarginSeconds = 0.5;   // over the memories: diffusion, filters, modulation

constexpr std::size_t indexOf (std::string_view id)
{
    for (std::size_t i = 0; i < params::kAll.size(); ++i)
        if (params::kAll[i].id == id)
            return i;
    return params::kAll.size(); // out of range: std::get below would not compile
}

constexpr auto kPreDelay = indexOf ("pre_delay");
constexpr auto kPreDelaySync = indexOf ("pre_delay_sync");
constexpr auto kSizeSync = indexOf ("size_sync");
constexpr auto kShape = indexOf ("shape");
constexpr auto kSize = indexOf ("size");
constexpr auto kSpread = indexOf ("spread");
constexpr auto kDensity = indexOf ("density");
constexpr auto kDecay = indexOf ("decay");
constexpr auto kFreeze = indexOf ("freeze");
constexpr auto kLowDecay = indexOf ("low_decay");
constexpr auto kHighDecay = indexOf ("high_decay");
constexpr auto kModRate = indexOf ("mod_rate");
constexpr auto kModDepth = indexOf ("mod_depth");
constexpr auto kLowCut = indexOf ("low_cut");
constexpr auto kHighCut = indexOf ("high_cut");
constexpr auto kWidth = indexOf ("width");
constexpr auto kMix = indexOf ("mix");
constexpr auto kOutput = indexOf ("output");
constexpr auto kBypass = indexOf ("bypass");
constexpr auto kSwirl = indexOf ("swirl");
constexpr auto kSweep = indexOf ("sweep");
constexpr auto kSweepRate = indexOf ("sweep_rate");
constexpr auto kSweepRes = indexOf ("sweep_res");
constexpr auto kHeat = indexOf ("heat");
constexpr auto kShimmer = indexOf ("shimmer");
constexpr auto kDuck = indexOf ("duck");
constexpr auto kDuckSource = indexOf ("duck_source");
constexpr auto kDuckThreshold = indexOf ("duck_threshold");
constexpr auto kDuckRelease = indexOf ("duck_release");
constexpr auto kDuckDry = indexOf ("duck_dry");

// A sync choice of 0 is Off: the knob applies (ADR 0002). A note is kept within the knob's range.
tempo::Duration syncedDuration (std::size_t knob, double knobMs, double syncChoice, double bpm) noexcept
{
    const int note = static_cast<int> (std::lround (syncChoice));
    if (note <= 0)
        return { knobMs, 0 };
    return tempo::noteDuration (note, bpm, params::kAll[knob].min, params::kAll[knob].max);
}

float wetTarget (double mixPercent, double bypass) noexcept
{
    return bypass >= 0.5 ? 0.0f : static_cast<float> (mixPercent / 100.0);
}

// The input shuts for Freeze, and for Bypass while the loop never dies: a long Pre-delay or a swell
// would otherwise hand the lines, later, what was played meanwhile.
float gateTarget (const Network::Settings& s) noexcept { return s.freeze || s.closed ? 0.0f : 1.0f; }

float guardTarget (double decay, double freeze, double character) noexcept
{
    return freeze >= 0.5 || character > 0.0 || decay >= params::kDecayInfiniteFromS ? 1.0f : 0.0f;
}

bool lowCutOff (double hz) noexcept { return hz < params::kLowCutOffBelowHz; }
bool highCutOff (double hz) noexcept { return hz > params::kHighCutOffAboveHz; }

// Bypass hands the sound back as it came: nothing is ducked.
double duckTarget (double percent, double bypass) noexcept { return bypass >= 0.5 ? 0.0 : percent; }

float widthTarget (double percent) noexcept { return static_cast<float> (percent / 100.0); }

float outputTarget (double decibels, double bypass) noexcept
{
    if (bypass >= 0.5 || std::abs (decibels) < kOutputUnityToleranceDb)
        return 1.0f;
    return static_cast<float> (std::pow (10.0, decibels / 20.0));
}

// Mid/side width: the mono sum never changes. At exactly 1 the samples are not touched.
void applyWidth (float& left, float& right, float width) noexcept
{
    if (width == 1.0f)
        return;
    const float mid = 0.5f * (left + right);
    const float side = 0.5f * (left - right) * width;
    left = mid + side;
    right = mid - side;
}

float toNetwork (float x) noexcept
{
    return std::isfinite (x) ? std::clamp (x, -kNetworkInputLimit, kNetworkInputLimit) : 0.0f;
}
} // namespace

Engine::Engine()
{
    for (std::size_t i = 0; i < params::kAll.size(); ++i)
        values_[i] = params::kAll[i].def;
}

double Engine::tailSeconds (double decay, double preDelayMs, double shape, bool freeze, double sizeMs,
                            double heatPercent, double spreadPercent) noexcept
{
    if (freeze)
        return std::numeric_limits<double>::infinity();
    const double preDelay = preDelayMs / 1000.0;
    // The first pass is heard before feedback attenuation, even for a very short Decay.
    const double firstPass = sizeMs / 1000.0 + kDiffusionTailSeconds + Modulation::kMaxExcursionSeconds;
    // Decay starts to count once that first pass is out, so the two add up.
    double heard = decay; // Heat may stretch it, or never let it end
    const bool endless = decay >= params::kDecayInfiniteFromS
                         || Network::sustains (decay, sizeMs, spreadPercent, heatPercent, &heard);
    const double tail = endless ? std::numeric_limits<double>::infinity() : heard + firstPass;
    if (std::abs (shape) < params::kShapeDirectBelow)
        return preDelay + tail;
    const double swell = Swell::lengthSeconds (decay);
    if (shape <= params::kAll[kShape].min)
        return preDelay + swell + kDiffusionTailSeconds; // the network is not heard
    return preDelay + swell + tail;
}

double Engine::achievedDepthCents (double depthCents, double rateHz, double sizeMs, double spreadPercent) noexcept
{
    return Modulation::achievedCents (depthCents, rateHz, Network::medianLineMs (sizeMs, spreadPercent));
}

tempo::Duration Engine::preDelayDuration (double preDelayMs, double syncChoice, double bpm) noexcept
{
    return syncedDuration (kPreDelay, preDelayMs, syncChoice, bpm);
}

tempo::Duration Engine::preDelayDuration() const noexcept
{
    return preDelayDuration (std::get<kPreDelay> (values_), std::get<kPreDelaySync> (values_), bpm_);
}

tempo::Duration Engine::sizeDuration (double sizeMs, double syncChoice, double bpm) noexcept
{
    return syncedDuration (kSize, sizeMs, syncChoice, bpm);
}

tempo::Duration Engine::sizeDuration() const noexcept
{
    return sizeDuration (std::get<kSize> (values_), std::get<kSizeSync> (values_), bpm_);
}

Network::Settings Engine::networkSettings() const noexcept
{
    const bool infinite = std::get<kDecay> (values_) >= params::kDecayInfiniteFromS;
    const double decay = infinite ? std::numeric_limits<double>::infinity() : std::get<kDecay> (values_);
    return { sizeDuration().ms, std::get<kSpread> (values_), std::get<kDensity> (values_),
             decay,
             std::get<kLowDecay> (values_), std::get<kHighDecay> (values_),
             std::get<kModDepth> (values_), std::get<kModRate> (values_), std::get<kShape> (values_),
             std::get<kFreeze> (values_) >= 0.5,
             std::get<kBypass> (values_) >= 0.5
                 && (infinite || Network::sustains (decay, sizeDuration().ms, std::get<kSpread> (values_), std::get<kHeat> (values_))),
             std::get<kSwirl> (values_), std::get<kHeat> (values_), std::get<kShimmer> (values_) };
}

void Engine::prepare (double sampleRate, int)
{
    sampleRate_ = sampleRate;
    preDelay_.prepare (sampleRate, params::kAll[kPreDelay].max, preDelayDuration().ms);
    network_.prepare (sampleRate, params::kAll[kSize].max, networkSettings());
    levelRampLength_ = std::max (1, static_cast<int> (std::lround (kLevelRampMs * sampleRate / 1000.0)));
    const double lowCutHz = std::get<kLowCut> (values_), highCutHz = std::get<kHighCut> (values_);
    lowCut_.prepare (Cut::Type::lowCut, sampleRate, lowCutHz, lowCutOff (lowCutHz));
    highCut_.prepare (Cut::Type::highCut, sampleRate, highCutHz, highCutOff (highCutHz));
    sweep_.prepare (sampleRate, std::get<kSweep> (values_), std::get<kSweepRate> (values_), std::get<kSweepRes> (values_));
    ducker_.prepare (sampleRate, duckTarget (std::get<kDuck> (values_), std::get<kBypass> (values_)),
                     duckTarget (std::get<kDuckDry> (values_), std::get<kBypass> (values_)),
                     std::get<kDuckThreshold> (values_), std::get<kDuckRelease> (values_));
    gateRampLength_ = std::max (1, static_cast<int> (std::lround (kGateRampMs * sampleRate / 1000.0)));
    inputGate_.reset (gateTarget (networkSettings()));
    guard_.reset (guardTarget (std::get<kDecay> (values_), std::get<kFreeze> (values_), std::get<kHeat> (values_) + std::get<kShimmer> (values_)));
    width_.reset (widthTarget (std::get<kWidth> (values_)));
    wetAmount_.reset (wetTarget (std::get<kMix> (values_), std::get<kBypass> (values_)));
    outputGain_.reset (outputTarget (std::get<kOutput> (values_), std::get<kBypass> (values_)));
    quietNeeded_ = static_cast<int> (std::lround (sampleRate
                                                  * ((params::kAll[kPreDelay].max + params::kAll[kSize].max) / 1000.0
                                                     + Swell::kMaxSwellSeconds + kQuietMarginSeconds)));
    quietSamples_ = 0;
    asleep_ = false;
    lastValues_ = values_;
    lastBpm_ = bpm_;
    prepared_ = true;
}

// True if this block is silent, nothing was touched and nothing holds the effect awake.
bool Engine::mayStaySilent (const float* left, const float* right, int numSamples) noexcept
{
    const bool untouched = values_ == lastValues_ && bpm_ == lastBpm_;
    lastValues_ = values_;
    lastBpm_ = bpm_;
    if (! sleepEnabled_ || ! untouched || std::get<kFreeze> (values_) >= 0.5)
        return false;
    for (int n = 0; n < numSamples; ++n)
        if (std::abs (toNetwork (left[n])) > kSilence || std::abs (toNetwork (right[n])) > kSilence)
            return false;
    return true;
}

bool Engine::setParameter (std::string_view id, double value)
{
    for (std::size_t i = 0; i < params::kAll.size(); ++i)
        if (params::kAll[i].id == id)
        {
            setParameter (i, value);
            return true;
        }
    return false;
}

void Engine::setParameter (std::size_t index, double value) noexcept
{
    if (index < values_.size() && std::isfinite (value))
        values_[index] = std::clamp (value, params::kAll[index].min, params::kAll[index].max);
}

double Engine::getParameter (std::string_view id) const
{
    for (std::size_t i = 0; i < params::kAll.size(); ++i)
        if (params::kAll[i].id == id)
            return values_[i];
    return 0.0;
}

void Engine::process (const float* const* in, int numIn, float* const* out, int numOut, int numSamples,
                      const float* const* side, int numSide) noexcept
{
    if (numSamples <= 0 || numIn <= 0 || numOut < 2)
        return;
    const float* inLeft = in[0];
    const float* inRight = in[numIn > 1 ? 1 : 0];

    const bool silent = prepared_ && mayStaySilent (inLeft, inRight, numSamples);
    if (! silent)
    {
        asleep_ = false;
        quietSamples_ = 0;
    }
    if (asleep_)
    {
        network_.skip (numSamples);
        sweep_.skip (numSamples);
    }

    if (prepared_ && ! asleep_)
    {
        preDelay_.setDelayMs (preDelayDuration().ms);
        const Network::Settings settings = networkSettings();
        network_.setTargets (settings);
        inputGate_.setTarget (gateTarget (settings), gateRampLength_);
        guard_.setTarget (guardTarget (std::get<kDecay> (values_), std::get<kFreeze> (values_), std::get<kHeat> (values_) + std::get<kShimmer> (values_)), gateRampLength_);
        const double lowCutHz = std::get<kLowCut> (values_), highCutHz = std::get<kHighCut> (values_);
        lowCut_.setTarget (lowCutHz, lowCutOff (lowCutHz));
        highCut_.setTarget (highCutHz, highCutOff (highCutHz));
        sweep_.setTargets (std::get<kSweep> (values_), std::get<kSweepRate> (values_), std::get<kSweepRes> (values_));
        ducker_.setTargets (duckTarget (std::get<kDuck> (values_), std::get<kBypass> (values_)),
                            duckTarget (std::get<kDuckDry> (values_), std::get<kBypass> (values_)),
                            std::get<kDuckThreshold> (values_), std::get<kDuckRelease> (values_));
        width_.setTarget (widthTarget (std::get<kWidth> (values_)), levelRampLength_);
        wetAmount_.setTarget (wetTarget (std::get<kMix> (values_), std::get<kBypass> (values_)), levelRampLength_);
        outputGain_.setTarget (outputTarget (std::get<kOutput> (values_), std::get<kBypass> (values_)), levelRampLength_);
    }

    const bool sidechained = std::get<kDuckSource> (values_) >= 0.5;
    const float* sideLeft = side != nullptr && numSide > 0 ? side[0] : nullptr;
    const float* sideRight = side != nullptr && numSide > 1 ? side[1] : sideLeft;

    float loudestEffect = 0.0f;
    network_.watch (silent);
    for (int n = 0; n < numSamples; ++n)
    {
        // Read before writing: the buffers may be the same.
        const float dry[2] = { inLeft[n], inRight[n] };
        float wet[2] = { 0.0f, 0.0f };
        float amount = 0.0f;
        float gain = 1.0f;
        // The detector also runs while the effect sleeps, so that it is right on waking.
        Ducker::Gains duck;
        if (prepared_)
        {
            float key[2] = { toNetwork (dry[0]), toNetwork (dry[1]) };
            if (sidechained)
            {
                key[0] = sideLeft != nullptr ? toNetwork (sideLeft[n]) : 0.0f;
                key[1] = sideRight != nullptr ? toNetwork (sideRight[n]) : 0.0f;
            }
            duck = ducker_.next (key[0], key[1]);
        }
        if (asleep_)
        {
            // Settled long ago: the effect is silence, and the levels stand where they were.
            amount = wetAmount_.value();
            gain = outputGain_.value();
        }
        else if (prepared_)
        {
            float effect[2] = { toNetwork (dry[0]), toNetwork (dry[1]) };
            const float gate = inputGate_.next();
            effect[0] *= gate;
            effect[1] *= gate;
            preDelay_.process (effect[0], effect[1]);
            network_.process (effect[0], effect[1], wet[0], wet[1]);
            sweep_.process (wet[0], wet[1]); // before the guard, which bounds it in the endless modes
            lowCut_.process (wet[0], wet[1]);
            highCut_.process (wet[0], wet[1]);
            applyWidth (wet[0], wet[1], width_.next());
            // Before Output (ADR 0008). Outside the endless modes the samples are not touched.
            const float guard = guard_.next();
            if (guard > 0.0f)
                for (float& sample : wet)
                    sample += guard * (softClip (sample, kGuardKnee, kGuardCeiling) - sample);
            if (silent)
                loudestEffect = std::max ({ loudestEffect, std::abs (wet[0]), std::abs (wet[1]) });
            // After the guard and the sleep watch: it only ever lowers, and the loop does not see it.
            if (duck.effect != 1.0f)
                for (float& sample : wet)
                    sample *= duck.effect;
            amount = wetAmount_.next();
            gain = outputGain_.next();
        }
        for (int c = 0; c < 2; ++c)
        {
            // The ends are exact: no arithmetic touches the signal that passes through, unless ducked.
            const float direct = duck.dry == 1.0f ? dry[c] : dry[c] * duck.dry;
            float mixed = direct + amount * (wet[c] - direct);
            if (amount <= 0.0f)
                mixed = direct;
            else if (amount >= 1.0f)
                mixed = wet[c];
            out[c][n] = gain == 1.0f ? mixed : mixed * gain;
        }
    }

    if (! prepared_ || asleep_)
        return;
    const float loudest = std::max (loudestEffect, network_.takeLoudest());
    if (silent && loudest <= kSilence && ! network_.settling())
    {
        quietSamples_ = std::min (quietSamples_ + numSamples, quietNeeded_);
        asleep_ = quietSamples_ >= quietNeeded_;
    }
    else
        quietSamples_ = 0;
}

} // namespace confine
