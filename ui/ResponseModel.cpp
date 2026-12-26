// SPDX-License-Identifier: AGPL-3.0-only
#include "ResponseModel.h"

#include <algorithm>
#include <cmath>
#include <memory>

#include <juce_audio_basics/juce_audio_basics.h>

#include "Control.h"
#include "Engine.h"
#include "Layout.h"
#include "Strings.h"

namespace confine::ui
{
namespace
{
namespace curve = layout::curve;

constexpr int kRenderBlockSize = 512;
// A finite tail is rendered past its expected end, so that the backward integration is not cut short.
constexpr double kRenderMargin = 1.3;
constexpr int kExtraPasses = 3;           // of the longest line: sparse echoes of a short Decay
constexpr double kRenderPadSeconds = 0.3; // the diffusion of a swell that stops
constexpr double kEnergyWindowSeconds = 0.005;
constexpr double kDecayDropDb = 60.0;
constexpr double kAxisRoom = 1.04; // the end of the tail stays inside the axis
constexpr std::array<double, 7> kWindows { 1.0, 2.0, 5.0, 10.0, 20.0, 50.0, 100.0 };
constexpr std::array<double, 12> kTickSeconds { 0.0, 0.05, 0.1, 0.25, 0.5, 1.0, 2.0, 5.0, 10.0, 20.0, 50.0, 100.0 };
// Opacity of the traces (docs/ui/mockup.html): each is full from Mix 50 % on its side.
constexpr float kWetFloor = 0.45f, kDryFloor = 0.25f;
constexpr double kHalfMix = 50.0;

// What the render depends on, once the settings that do not move the curve are gone.
struct Model
{
    double preDelayMs, sizeMs, shape, spread, density, decay;
    bool frozen;

    bool operator== (const Model&) const = default;
};

Model modelOf (const ResponseRequest& r) noexcept
{
    const auto value = [&r] (Param p) { return r.values[indexOf (p)]; };
    const double bpm = tempo::sanitiseBpm (r.bpm);
    const bool frozen = value (Param::freeze) >= 0.5;

    double shape = value (Param::shape);
    if (std::abs (shape) < params::kShapeDirectBelow)
        shape = 0.0;
    // A frozen loop is heard in full, fed as by the same Shape on the bloom side.
    if (frozen)
        shape = std::abs (shape);

    // The engine takes no input when frozen from the start: an endless Decay draws the held tail.
    const bool endless = frozen || value (Param::decay) >= params::kDecayInfiniteFromS;

    return { Engine::preDelayDuration (value (Param::preDelay), value (Param::preDelaySync), bpm).ms,
             Engine::sizeDuration (value (Param::size), value (Param::sizeSync), bpm).ms,
             shape,
             value (Param::spread),
             value (Param::density),
             endless ? infoOf (Param::decay).max : value (Param::decay),
             frozen };
}

struct Render
{
    double rate;
    std::vector<double> energy; // both channels, per sample
};

Render renderImpulse (const Model& m, double seconds)
{
    const auto size = modelSizeFor (seconds, m.shape == 0.0 ? kMaxModelSamples : kMaxSwellModelSamples);
    auto engine = std::make_unique<Engine>();
    const auto set = [&engine] (Param p, double v) { engine->setParameter (indexOf (p), v); };
    set (Param::preDelay, m.preDelayMs);
    set (Param::shape, m.shape);
    set (Param::size, m.sizeMs);
    set (Param::spread, m.spread);
    set (Param::density, m.density);
    set (Param::decay, m.decay);
    // Neutral: the curve shows Decay as set (ADR 0004). Cuts, Width and Output are already neutral by default.
    set (Param::lowDecay, infoOf (Param::lowDecay).max);
    set (Param::highDecay, infoOf (Param::highDecay).max);
    set (Param::modDepth, 0.0);
    set (Param::swirl, 0.0);
    set (Param::sweep, 0.0);
    set (Param::heat, 0.0);
    set (Param::shimmer, 0.0);
    set (Param::duck, 0.0); // the impulse would duck its own tail (ADR 0019)
    set (Param::duckDry, 0.0);
    set (Param::mix, infoOf (Param::mix).max);
    engine->prepare (size.rate, kRenderBlockSize);

    const auto total = static_cast<std::size_t> (size.samples);
    std::vector<float> left (total, 0.0f), right (total, 0.0f);
    left[0] = right[0] = 1.0f;
    for (std::size_t pos = 0; pos < total; pos += kRenderBlockSize)
    {
        const int n = static_cast<int> (std::min<std::size_t> (kRenderBlockSize, total - pos));
        float* io[2] = { left.data() + pos, right.data() + pos };
        engine->process (io, 2, io, 2, n);
    }

    Render result { size.rate, std::vector<double> (total) };
    for (std::size_t i = 0; i < total; ++i)
        result.energy[i] = static_cast<double> (left[i]) * left[i] + static_cast<double> (right[i]) * right[i];
    return result;
}

// The -60 dB point as confine-render measures it (backward-integrated energy from the first sound),
// counted from the input. The end of the render when it is never reached.
double decayMarkSeconds (const Render& r)
{
    const auto& e = r.energy;
    std::size_t first = 0;
    while (first < e.size() && e[first] <= 0.0)
        ++first;

    double rest = 0.0;
    for (std::size_t i = first; i < e.size(); ++i)
        rest += e[i];

    const double limit = rest * std::pow (10.0, -kDecayDropDb / 10.0);
    std::size_t i = first;
    while (i < e.size() && rest > limit)
        rest -= e[i++];
    // Subtracting leaves rounding noise far below the limit, so the comparison stays sound.
    return static_cast<double> (i) / r.rate;
}

std::array<float, kBarCount> barsOf (const Render& r, double windowSeconds, BarMeasure measure)
{
    const auto n = r.energy.size();
    std::vector<double> sums;
    std::size_t width = 1;
    if (measure == BarMeasure::energy)
    {
        width = std::max<std::size_t> (1, static_cast<std::size_t> (std::lround (kEnergyWindowSeconds * r.rate)));
        sums.assign (n + 1, 0.0);
        for (std::size_t i = 0; i < n; ++i)
            sums[i + 1] = sums[i] + r.energy[i];
    }

    std::array<double, kBarCount> level {};
    for (std::size_t i = 0; i < n; ++i)
    {
        const double seconds = static_cast<double> (i) / r.rate;
        if (seconds >= windowSeconds)
            break;
        const auto bar = static_cast<std::size_t> (std::min (kBarCount - 1, static_cast<int> (std::sqrt (seconds / windowSeconds) * kBarCount)));
        double value = r.energy[i];
        if (measure == BarMeasure::energy)
        {
            const std::size_t from = i - std::min (i, width / 2);
            value = (sums[std::min (n, from + width)] - sums[from]) / static_cast<double> (width);
        }
        level[bar] = std::max (level[bar], value);
    }

    std::array<float, kBarCount> bars {};
    const double top = *std::max_element (level.begin(), level.end());
    if (top <= 0.0)
        return bars;
    for (std::size_t i = 0; i < bars.size(); ++i)
        if (level[i] > 0.0)
            bars[i] = static_cast<float> (std::clamp (1.0 - 10.0 * std::log10 (level[i] / top) / kCurveFloorDb, 0.0, 1.0));
    return bars;
}

juce::String secondsText (double seconds)
{
    return text (strings::kAxisSeconds).replace ("{0}", juce::String (seconds, 1));
}
} // namespace

ModelSize modelSizeFor (double seconds, int maxSamples) noexcept
{
    const double rate = std::clamp (maxSamples / seconds, kMinModelRate, kMaxModelRate);
    // At the lowest rate the longest renders pass the swell budget, never the overall one.
    return { rate, std::min (kMaxModelSamples, static_cast<int> (std::ceil (seconds * rate))) };
}

ResponseData computeResponse (const ResponseRequest& request, BarMeasure measure)
{
    const juce::ScopedNoDenormals noDenormals; // a dying tail would otherwise slow the render many times over
    const Model m = modelOf (request);

    const bool infinite = m.decay >= params::kDecayInfiniteFromS;
    // At the end of the Shape range the engine takes the network out of the output: the sound stops.
    const bool stops = ! m.frozen && m.shape <= infoOf (Param::shape).min;
    const bool endless = m.frozen || (infinite && ! stops);

    double seconds = kEndlessWindowSeconds;
    if (! endless)
    {
        const double swell = m.shape == 0.0 ? 0.0 : Swell::lengthSeconds (m.decay);
        const double expected = m.preDelayMs / 1000.0 + swell + (stops ? 0.0 : m.decay);
        seconds = kRenderMargin * expected + kExtraPasses * m.sizeMs / 1000.0 + kRenderPadSeconds;
    }
    const Render render = renderImpulse (m, seconds);

    ResponseData data;
    data.end = m.frozen ? EndKind::frozen : stops ? EndKind::stopsAt : infinite ? EndKind::infinite : EndKind::decayMark;
    data.endSeconds = endless ? kEndlessWindowSeconds : decayMarkSeconds (render);
    data.windowSeconds = windowSecondsFor (data.endSeconds, endless);
    data.bars = barsOf (render, data.windowSeconds, measure);
    return data;
}

bool sameCurve (const ResponseRequest& a, const ResponseRequest& b) noexcept { return modelOf (a) == modelOf (b); }

double windowSecondsFor (double endSeconds, bool endless) noexcept
{
    if (endless)
        return kEndlessWindowSeconds;
    for (const double window : kWindows)
        if (window >= endSeconds * kAxisRoom)
            return window;
    return kWindows.back();
}

float xForSeconds (double seconds, double windowSeconds) noexcept
{
    const double share = std::sqrt (std::clamp (seconds / windowSeconds, 0.0, 1.0));
    return curve::kPlotLeft + (curve::kPlotRight - curve::kPlotLeft) * static_cast<float> (share);
}

std::vector<Tick> ticksFor (double windowSeconds)
{
    std::vector<Tick> ticks;
    float last = curve::kPlotRight + curve::kTickMinGap + 1.0f;
    // From the right: the end of the axis is always labelled, and so is 0.
    for (auto it = kTickSeconds.rbegin(); it != kTickSeconds.rend(); ++it)
    {
        const double t = *it;
        const float x = xForSeconds (t, windowSeconds);
        const bool zero = t == 0.0;
        if (t > windowSeconds || ! (zero || (last - x > curve::kTickMinGap && x > curve::kTickMinX)))
            continue;
        const auto label = zero ? text (strings::kAxisZero)
                                : t < 1.0 ? text (strings::kAxisMilliseconds).replace ("{0}", juce::String (juce::roundToInt (t * 1000.0)))
                                          : text (strings::kAxisSeconds).replace ("{0}", juce::String (juce::roundToInt (t)));
        const auto anchor = zero ? juce::Justification::left
                                 : x > curve::kTickEndAnchorX ? juce::Justification::right : juce::Justification::horizontallyCentred;
        ticks.push_back ({ x, label, anchor });
        last = x;
    }
    std::reverse (ticks.begin(), ticks.end());
    return ticks;
}

juce::String endLabel (const ResponseData& d)
{
    switch (d.end)
    {
        case EndKind::decayMark: return text (strings::kDecayMark).replace ("{0}", secondsText (d.endSeconds));
        case EndKind::stopsAt:   return text (strings::kStopsAt).replace ("{0}", secondsText (d.endSeconds));
        case EndKind::frozen:    return text (strings::kFrozen);
        case EndKind::infinite:  return text (strings::kInfinity);
    }
    return {};
}

float wetOpacity (const ParameterValues& v) noexcept
{
    const auto share = static_cast<float> (std::min (1.0, v[indexOf (Param::mix)] / kHalfMix));
    return kWetFloor + (1.0f - kWetFloor) * share;
}

float dryOpacity (const ParameterValues& v) noexcept
{
    if (v[indexOf (Param::freeze)] >= 0.5) // the input is closed
        return kDryFloor;
    const auto share = static_cast<float> (std::min (1.0, (infoOf (Param::mix).max - v[indexOf (Param::mix)]) / kHalfMix));
    return kDryFloor + (1.0f - kDryFloor) * share;
}

} // namespace confine::ui
