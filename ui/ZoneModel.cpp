// SPDX-License-Identifier: AGPL-3.0-only
#include "ZoneModel.h"

#include <algorithm>
#include <cmath>

#include "Control.h"
#include "Engine.h"
#include "Strings.h"

namespace confine::ui
{
namespace
{
constexpr double kInstantZoneSeconds = 0.05; // Shape at the centre: a mark at the start
constexpr double kSpreadRatio = 12.0;        // At Spread 100 % the shortest line is Size / 12 (SPEC.md rule 1).
constexpr double kBuildUpPasses = 4.0;       // of Size, where Density does its work
constexpr double kNoSpreadBelow = 1.0;       // percent: shown as 0 %

juce::String milliseconds (double ms)
{
    return juce::String (params::toText (infoOf (Param::preDelay), ms));
}
} // namespace

std::optional<Zone> zoneFor (Param highlighted, const ResponseRequest& request, const ResponseData& curve)
{
    const auto value = [&request] (Param p) { return request.values[indexOf (p)]; };
    const double bpm = tempo::sanitiseBpm (request.bpm);
    const double preDelayMs = Engine::preDelayDuration (value (Param::preDelay), value (Param::preDelaySync), bpm).ms;
    const double sizeMs = Engine::sizeDuration (value (Param::size), value (Param::sizeSync), bpm).ms;
    const double pre = preDelayMs / 1000.0, size = sizeMs / 1000.0;
    const double decay = value (Param::decay);
    const bool direct = std::abs (value (Param::shape)) < params::kShapeDirectBelow;
    const double swell = direct ? 0.0 : Swell::lengthSeconds (decay);
    const double window = curve.windowSeconds;

    const auto zone = [window] (double from, double to, juce::String label)
    {
        return Zone { std::min (from, window), std::min (to, window), std::move (label) };
    };
    const auto labelled = [] (const char* pattern, const juce::String& v) { return text (pattern).replace ("{0}", v); };

    switch (highlighted)
    {
        case Param::preDelay:
        case Param::preDelaySync:
            return zone (0.0, pre, labelled (strings::kZonePreDelay, milliseconds (preDelayMs)));

        case Param::shape:
            if (direct)
                return zone (pre, pre + kInstantZoneSeconds, text (strings::kZoneStartsAtOnce));
            return zone (pre, pre + swell,
                         labelled (strings::kZoneSwell, labelled (strings::kAxisSeconds, juce::String (swell, 1))));

        case Param::size:
        case Param::sizeSync:
            return zone (pre, pre + size, labelled (strings::kZoneSize, milliseconds (sizeMs)));

        case Param::spread:
        {
            const double shortest = std::exp (-value (Param::spread) / 100.0 * std::log (kSpreadRatio));
            const auto label = value (Param::spread) < kNoSpreadBelow
                                   ? text (strings::kZoneSpreadNone)
                                   : labelled (strings::kZoneSpread, milliseconds (sizeMs * shortest))
                                         .replace ("{1}", milliseconds (sizeMs));
            return zone (pre + size * shortest, pre + size, label);
        }

        case Param::density:
            return zone (pre, pre + size * kBuildUpPasses, text (strings::kZoneDensity));

        case Param::decay:
        {
            if (isEndless (curve.end))
                return zone (pre + swell, window, text (strings::kZoneEndless));
            // Infinity is said on the knob alone when the sound stops all the same (plan J3, C3).
            if (curve.end == EndKind::stopsAt && decay >= params::kDecayInfiniteFromS)
                return std::nullopt;
            const double to = std::min (window, curve.endSeconds);
            return zone (std::min (pre + swell, to), to,
                         labelled (strings::kZoneTail, juce::String::fromUTF8 (params::toText (infoOf (Param::decay), decay).c_str())));
        }

        case Param::freeze:
            return zone (0.0, window, text (value (Param::freeze) >= 0.5 ? strings::kZoneFrozen : strings::kZoneFreeze));

        case Param::modRate:
        case Param::modDepth:
        case Param::lowDecay:
        case Param::highDecay:
        case Param::lowCut:
        case Param::highCut:
        case Param::width:
        case Param::mix:
        case Param::output:
        case Param::bypass:
        case Param::swirl:
        case Param::sweep:
        case Param::sweepRate:
        case Param::sweepRes:
        case Param::heat:
        case Param::shimmer:
        case Param::duck:
        case Param::duckSource:
        case Param::duckThreshold:
        case Param::duckRelease:
        case Param::duckDry:
            break;
    }
    return std::nullopt;
}

} // namespace confine::ui
