// SPDX-License-Identifier: AGPL-3.0-only
#include "Network.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace confine
{
namespace
{
constexpr double kFadeMs = 50.0;          // Size or Spread change: crossfade between two read heads.
constexpr double kRampMs = 20.0;          // Decay, Low decay, High decay and Density smoothing.
constexpr double kForever = std::numeric_limits<double>::infinity(); // a loop that loses nothing
constexpr double kLongestDecaySeconds = 60.0; // where an endless Decay has to be counted
constexpr double kDcCornerHz = 5.0;           // on the input of an endless loop, and in a hot one
constexpr float kHeatDrive = 20.0f;           // how hard the saturator is hit: it levels off near -26 dBFS
// Heat gives back a share of what Decay takes on each pass (ADR 0020), in dB, so that the knob
// behaves the same at any Size and Decay. From a share of 1 the tail no longer dies.
constexpr double kHeatKnee = 0.9;             // position of the knob where the steep part starts
constexpr double kHeatKneeShare = 0.8;        // share given back there
constexpr double kHeatTopShare = 1.3;         // and at 100 %
constexpr double kHeatMaxBoostDb = 12.0;      // never more on one pass
constexpr float kHeatEndlessBoost = 0.35f;    // gain of an endless loop at full Heat: there is no share to give back
constexpr float kHeatMaxBoost = 3.981071706f; // the same, as a factor
constexpr float kQuietestGain = 1.0e-4f;      // below, the cap has been reached long ago
constexpr double kLineRatio = 12.0;           // longest to shortest line at Spread 100 (SPEC.md rule 1)
constexpr double kSpreadRatio = 12.0;     // At Spread 100 % the shortest line is Size / 12.
constexpr int kMinLengthSamples = 8;
constexpr int kInterpolationPoints = 4;
constexpr double kDecayDropDb = 60.0;
constexpr double kLowCornerHz = 250.0;    // SPEC.md rule 4
constexpr double kHighCornerHz = 4000.0;
constexpr double kMaxCutDb = 100.0;       // per pass: keeps the filter coefficients in float range
constexpr double kQuarterPi = 0.78539816339744830962; // matrix angle at Density 100 %
constexpr float kTapGain = 0.35355339059327376f;      // 1 / sqrt(8): eight lines per channel
// Level of the swell heard directly: that of the network on steady noise, estimated (ADR 0011).
constexpr double kNeperPerDecay = 6.907755278982137;  // ln(1000): 60 dB
constexpr double kBandShare = 0.75;                   // Low and High decay shorten the average
constexpr double kMinSwellPower = 0.063, kMaxSwellPower = 2.0; // -12 to +3 dB

// u_i of SPEC.md rule 1: 0 to 1, slightly jittered. Drawn once and frozen, so that every
// compiler and system gets the same network.
constexpr std::array<double, kNumLines> kLinePosition {
    0.000000, 0.049719, 0.122427, 0.211197, 0.259426, 0.330870, 0.419129, 0.475605,
    0.531557, 0.619120, 0.658987, 0.734873, 0.790555, 0.866711, 0.916803, 1.000000
};

// Line i belongs to channel i & 1. The same sign is used to feed it and to tap it, so that equal
// lines add up instead of cancelling.
constexpr float lineSign (int i) { return ((i >> 1) & 1) != 0 ? -1.0f : 1.0f; }

double heatShare (double heat) noexcept // heat from 0 to 1
{
    if (heat < kHeatKnee)
        return kHeatKneeShare * heat / kHeatKnee;
    return kHeatKneeShare + (kHeatTopShare - kHeatKneeShare) * (heat - kHeatKnee) / (1.0 - kHeatKnee);
}

int samplesFor (double ms, double sampleRate)
{
    return static_cast<int> (std::lround (ms * sampleRate / 1000.0));
}
} // namespace

bool Network::sustains (double decaySeconds, double sizeMs, double spreadPercent, double heatPercent,
                        double* seconds) noexcept
{
    // The shortest line decides: it loses the least per pass, so the boost is capped there last.
    const double shortest = sizeMs / 1000.0 * std::pow (kLineRatio, -spreadPercent / 100.0);
    const double lostPerPass = kDecayDropDb * shortest / decaySeconds;
    const double boostDb = std::min (heatShare (heatPercent / 100.0) * lostPerPass, kHeatMaxBoostDb);
    if (heatPercent > 0.0 && lostPerPass - boostDb <= 0.0)
        return true;
    if (seconds != nullptr)
        *seconds = boostDb > 0.0 ? kDecayDropDb * shortest / (lostPerPass - boostDb) : decaySeconds;
    return false;
}

double Network::medianLineMs (double sizeMs, double spreadPercent) noexcept
{
    std::array<double, std::tuple_size_v<Lengths>> times {};
    for (std::size_t i = 0; i < times.size(); ++i)
        times[i] = sizeMs * std::exp (-spreadPercent / 100.0 * std::log (kSpreadRatio) * kLinePosition[i]);
    std::sort (times.begin(), times.end());
    return 0.5 * (times[times.size() / 2 - 1] + times[times.size() / 2]);
}

Network::Lengths Network::lengthsFor (const Settings& s) const noexcept
{
    Lengths result {};
    const double spread = s.spreadPercent / 100.0;
    for (std::size_t i = 0; i < result.size(); ++i)
    {
        const double ms = s.sizeMs * std::exp (-spread * std::log (kSpreadRatio) * kLinePosition[i]);
        result[i] = std::clamp (samplesFor (ms, sampleRate_), kMinLengthSamples, maxLength_);
    }
    return result;
}

float Network::gainFor (int length) const noexcept
{
    const double seconds = static_cast<double> (length) / sampleRate_;
    return static_cast<float> (std::pow (10.0, -(kDecayDropDb / 20.0) * seconds / loopDecay_));
}

// SPEC.md rule 4: the band gain is the loop gain of a Decay shortened to decayPercent. The shelf
// makes up the difference with the mid gain, so it is a cut, never a boost.
float Network::cutFor (int length, double decayPercent) const noexcept
{
    const double midDb = kDecayDropDb * static_cast<double> (length) / sampleRate_ / loopDecay_;
    return static_cast<float> (-std::min (midDb * (100.0 / decayPercent - 1.0), kMaxCutDb));
}

void Network::retargetShelves (const Lengths& lengths, int samples) noexcept
{
    for (std::size_t i = 0; i < tone_.size(); ++i)
    {
        tone_[i].lowDb.setTarget (cutFor (lengths[i], lowDecayPercent_), samples);
        tone_[i].highDb.setTarget (cutFor (lengths[i], highDecayPercent_), samples);
    }
}

// The network holds the input for about Decay / 6.9 seconds, spread over its sixteen lines.
double Network::swellLevel (const Lengths& lengths, double decaySeconds) const noexcept
{
    double total = 0.0;
    for (const int length : lengths)
        total += static_cast<double> (length) / sampleRate_;
    const double power = kBandShare * std::min (decaySeconds, kLongestDecaySeconds) / (kNeperPerDecay * total);
    return std::sqrt (std::clamp (power, kMinSwellPower, kMaxSwellPower));
}

void Network::prepare (double sampleRate, double maxSizeMs, const Settings& s)
{
    sampleRate_ = sampleRate;
    maxLength_ = std::max (samplesFor (maxSizeMs, sampleRate), kMinLengthSamples);
    // Past the longest line: the modulation excursion and the samples the interpolation reads around it.
    capacity_ = maxLength_ + static_cast<int> (std::ceil (Modulation::kMaxExcursionSeconds * sampleRate)) + kInterpolationPoints;
    modulation_.prepare (sampleRate, s.depthCents, s.rateHz);
    memory_.assign (static_cast<std::size_t> (capacity_) * kNumLines, 0.0f);
    write_ = 0;
    loudest_ = 0.0f;
    fadeLength_ = std::max (1, samplesFor (kFadeMs, sampleRate));
    rampLength_ = std::max (1, samplesFor (kRampMs, sampleRate));
    fading_ = false;
    fadePosition_ = 0;

    current_ = next_ = wanted_ = lengthsFor (s);
    swell_.prepare (sampleRate, s.shape, s.decaySeconds, swellLevel (wanted_, s.decaySeconds), s.freeze);
    decaySeconds_ = s.decaySeconds;
    loopDecay_ = s.freeze ? kForever : s.decaySeconds;
    frozen_ = s.freeze;
    hold_.reset (s.freeze ? 1.0f : 0.0f);
    swirl_.reset (static_cast<float> (s.swirlPercent / 100.0));
    heat_.reset (static_cast<float> (s.heatPercent / 100.0));
    shimmer_.prepare (sampleRate, s.shimmerPercent);
    open_.reset (s.closed ? 0.0f : 1.0f);
    endless_.reset (loopDecay_ == kForever && ! s.freeze ? 1.0f : 0.0f);
    for (auto& blocker : dcBlocker_)
        blocker.prepare (sampleRate, kDcCornerHz);
    for (auto& blocker : heatBlocker_)
        blocker.prepare (sampleRate, kDcCornerHz);
    heated_ = false;
    boostGain_.fill (-1.0f); // computed at the first sample with Heat
    boostHeat_.fill (-1.0f);
    lowDecayPercent_ = s.lowDecayPercent;
    highDecayPercent_ = s.highDecayPercent;
    for (std::size_t i = 0; i < tone_.size(); ++i)
    {
        auto& tone = tone_[i];
        tone.low.prepare (Shelf::Type::low, kLowCornerHz, sampleRate);
        tone.high.prepare (Shelf::Type::high, kHighCornerHz, sampleRate);
        tone.lowDb.reset (cutFor (current_[i], lowDecayPercent_));
        tone.highDb.reset (cutFor (current_[i], highDecayPercent_));
        tone.low.setCut (tone.lowDb.value());
        tone.high.setCut (tone.highDb.value());
    }
    for (std::size_t i = 0; i < current_.size(); ++i)
    {
        currentGain_[i].reset (gainFor (current_[i]));
        nextGain_[i] = currentGain_[i];
    }
    const auto angle = static_cast<float> (kQuarterPi * s.densityPercent / 100.0);
    angle_.reset (angle);
    cos_ = std::cos (angle);
    sin_ = std::sin (angle);
    diffuser_[0].prepare (sampleRate, kLeftDiffusionMs, s.densityPercent);
    diffuser_[1].prepare (sampleRate, kRightDiffusionMs, s.densityPercent);
    heardDiffuser_[0].prepare (sampleRate, kLeftDiffusionMs, s.densityPercent);
    heardDiffuser_[1].prepare (sampleRate, kRightDiffusionMs, s.densityPercent);
}

void Network::setTargets (const Settings& s) noexcept
{
    modulation_.setTargets (s.depthCents, s.rateHz);
    const int returnSamples = static_cast<int> (std::lround (std::min (s.decaySeconds, kLongestDecaySeconds) * sampleRate_));
    // The audible reverse taps must follow the same lengths as the frozen loop.
    wanted_ = s.freeze ? (fading_ ? next_ : current_) : lengthsFor (s);
    swell_.setTargets (s.shape, s.decaySeconds, swellLevel (wanted_, s.decaySeconds), rampLength_, s.freeze, fadeLength_, returnSamples);
    swirl_.setTarget (static_cast<float> (s.swirlPercent / 100.0), rampLength_);
    heat_.setTarget (static_cast<float> (s.heatPercent / 100.0), rampLength_);
    shimmer_.setTarget (s.shimmerPercent);
    angle_.setTarget (static_cast<float> (kQuarterPi * s.densityPercent / 100.0), rampLength_);
    diffuser_[0].setDensity (s.densityPercent, rampLength_);
    diffuser_[1].setDensity (s.densityPercent, rampLength_);
    heardDiffuser_[0].setDensity (s.densityPercent, rampLength_);
    heardDiffuser_[1].setDensity (s.densityPercent, rampLength_);

    // Freeze makes the loop lossless and takes 50 ms to do so; Size and Spread wait until it is released.
    const int gainSamples = s.freeze != frozen_ ? fadeLength_ : rampLength_;
    frozen_ = s.freeze;
    open_.setTarget (s.closed ? 0.0f : 1.0f, fadeLength_);
    hold_.setTarget (s.freeze ? 1.0f : 0.0f, fadeLength_);

    const double loopDecay = s.freeze ? kForever : s.decaySeconds;
    endless_.setTarget (loopDecay == kForever && ! s.freeze ? 1.0f : 0.0f, fadeLength_);
    const bool toneChanged = loopDecay != loopDecay_ || s.lowDecayPercent != lowDecayPercent_
                             || s.highDecayPercent != highDecayPercent_;
    decaySeconds_ = s.decaySeconds;
    lowDecayPercent_ = s.lowDecayPercent;
    highDecayPercent_ = s.highDecayPercent;
    if (loopDecay != loopDecay_)
    {
        loopDecay_ = loopDecay;
        for (std::size_t i = 0; i < current_.size(); ++i)
        {
            currentGain_[i].setTarget (gainFor (current_[i]), gainSamples);
            if (fading_)
                nextGain_[i].setTarget (gainFor (next_[i]), gainSamples);
        }
    }
    if (toneChanged)
        retargetShelves (fading_ ? next_ : current_, gainSamples);
}

void Network::startFade() noexcept
{
    next_ = wanted_;
    for (std::size_t i = 0; i < next_.size(); ++i)
        nextGain_[i].reset (gainFor (next_[i])); // the new head fades in with its own gain
    fadePosition_ = 0;
    fading_ = true;
    retargetShelves (next_, fadeLength_); // the cuts follow the lengths over the same fade
}

// The output of a line, read where the modulation puts it: cubic (four-point Lagrange) interpolation.
// The delay stays above three quarters of the line, so all four samples are already written.
float Network::movedTap (int line, int length) const noexcept
{
    const double delay = length + modulation_.offset (line, length);
    const int whole = static_cast<int> (delay);
    const auto t = static_cast<float> (delay - whole);
    const float* ring = memory_.data() + static_cast<std::size_t> (line) * static_cast<std::size_t> (capacity_);
    int index = write_ - (whole - 1); // one sample newer than the delay
    if (index < 0)
        index += capacity_;
    float x[kInterpolationPoints];
    for (float& sample : x)
    {
        sample = ring[index];
        index = index == 0 ? capacity_ - 1 : index - 1;
    }
    const float tm = t - 1.0f, tmm = t - 2.0f, tp = t + 1.0f;
    return -t * tm * tmm / 6.0f * x[0] + tp * tm * tmm / 2.0f * x[1] - tp * t * tmm / 2.0f * x[2] + tp * t * tm / 6.0f * x[3];
}

void Network::skip (int samples) noexcept
{
    for (int n = 0; n < samples; ++n)
    {
        modulation_.advance (false);
        shimmer_.turn();
    }
}

void Network::process (float inLeft, float inRight, float& outLeft, float& outRight) noexcept
{
    // A change that arrives during a fade waits for it to finish.
    if (! fading_ && wanted_ != current_)
        startFade();
    if (angle_.moving())
    {
        const float angle = angle_.next();
        cos_ = std::cos (angle);
        sin_ = std::sin (angle);
    }
    modulation_.advance();
    const float hold = hold_.next();
    const bool modulated = modulation_.active() && hold < 1.0f;
    const float swirl = swirl_.next() * (1.0f - hold); // a frozen loop is still (SPEC.md rule 6)
    const float heat = heat_.next() * (1.0f - hold);   // and linear
    shimmer_.advance (1.0f - hold);
    if (heat <= 0.0f && heated_)
    {
        for (auto& blocker : heatBlocker_)
            blocker.prepare (sampleRate_, kDcCornerHz);
        heated_ = false;
    }
    const float heatAmount = std::sqrt (heat); // the saturation is heard early on the knob
    const float endless = endless_.next();     // 1 = the loop loses nothing and still takes input
    const float endlessBoost = 1.0f + endless * kHeatEndlessBoost * heat;
    const float mix = fading_ ? static_cast<float> (++fadePosition_) / static_cast<float> (fadeLength_) : 0.0f;

    const auto read = [this] (int line, int length) noexcept
    {
        int index = write_ - length;
        if (index < 0)
            index += capacity_;
        return memory_[static_cast<std::size_t> (line * capacity_ + index)];
    };

    float feedback[kNumLines];
    float out[2] = { 0.0f, 0.0f };
    for (int i = 0; i < kNumLines; ++i)
    {
        const auto line = static_cast<std::size_t> (i);
        float tap = read (i, current_[line]);
        float gain = currentGain_[line].next();
        float looped = tap * gain;
        if (fading_)
        {
            const float incoming = read (i, next_[line]);
            const float incomingGain = nextGain_[line].next();
            tap += mix * (incoming - tap);
            looped += mix * (incoming * incomingGain - looped);
            gain += mix * (incomingGain - gain);
        }
        // What is heard may move; what goes round the loop (`looped`) only does with Swirl.
        if (modulated)
        {
            float moved = movedTap (i, current_[line]);
            if (fading_)
                moved += mix * (movedTap (i, next_[line]) - moved);
            // A blend of the still and the moving tap: it never adds level.
            if (swirl > 0.0f)
                looped += swirl * gain * (moved - tap);
            // Freeze crossfades to the still tap: shrinking the excursion that fast would glide.
            tap = hold > 0.0f ? moved + hold * (tap - moved) : moved;
        }
        out[i & 1] += lineSign (i) * tap;

        auto& tone = tone_[line];
        if (tone.lowDb.moving())
            tone.low.setCut (tone.lowDb.next());
        if (tone.highDb.moving())
            tone.high.setCut (tone.highDb.next());
        feedback[i] = tone.high.process (tone.low.process (looped));
        if (heat > 0.0f)
        {
            // A blend with the saturated signal, which holds large signals back, then the share given back.
            const float hot = heatBlocker_[line].processNormalized (fastTanh (kHeatDrive * feedback[i]) / kHeatDrive);
            feedback[i] += heatAmount * (hot - feedback[i]);
            // Recomputed only when the loop gain or the setting moves: a power per line is not free.
            if (gain != boostGain_[line] || heat != boostHeat_[line])
            {
                boostGain_[line] = gain;
                boostHeat_[line] = heat;
                const auto share = static_cast<float> (heatShare (heat));
                boost_[line] = std::min (kHeatMaxBoost, std::pow (std::max (gain, kQuietestGain), -share));
            }
            feedback[i] *= boost_[line] * endlessBoost;
            heated_ = true;
        }
    }

    applyFeedbackMatrix (feedback, cos_, sin_);

    swell_.process (inLeft, inRight);
    const float in[2] = { shimmer_.process (0, diffuser_[0].process (inLeft)),
                          shimmer_.process (1, diffuser_[1].process (inRight)) };
    const float open = (1.0f - hold) * open_.next(); // Freeze also closes the lines: nothing late gets in
    // An endless loop would keep any constant offset and grow without bound. A frozen one takes no input
    // and must not be bent: its level would sink.
    float inject[2];
    for (std::size_t c = 0; c < 2; ++c)
    {
        // The gate comes first, so that nothing played behind it stays in the filter. The filter always
        // runs, so that it can join in.
        const float gated = open * in[c];
        const float highPassed = dcBlocker_[c].process (gated);
        inject[c] = endless > 0.0f ? gated + endless * (highPassed - gated) : gated;
    }
    for (int i = 0; i < kNumLines; ++i)
    {
        float value = feedback[i] + lineSign (i) * kTapGain * inject[i & 1];
        if (endless > 0.0f)
            value += endless * (softClip (value, kLineKnee, kLineCeiling) - value);
        memory_[static_cast<std::size_t> (i * capacity_ + write_)] = value;
        if (watching_)
            loudest_ = std::max (loudest_, std::abs (value));
    }

    if (++write_ == capacity_)
        write_ = 0;
    if (fading_ && fadePosition_ >= fadeLength_)
    {
        current_ = next_;
        currentGain_ = nextGain_;
        fading_ = false;
    }

    outLeft = kTapGain * out[0];
    outRight = kTapGain * out[1];
    // These run all the time, like the others (ADR 0009).
    const float heardLeft = heardDiffuser_[0].process (swell_.tapsLeft());
    const float heardRight = heardDiffuser_[1].process (swell_.tapsRight());
    swell_.mixOutput (outLeft, outRight, heardLeft, heardRight);
}

} // namespace confine
