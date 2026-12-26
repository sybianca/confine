// SPDX-License-Identifier: AGPL-3.0-only
#include "DuckMeter.h"

#include <algorithm>
#include <cmath>

#include "Accessibility.h"
#include "Control.h"
#include "Layout.h"
#include "SourceSwitch.h"
#include "Strings.h"
#include "Theme.h"

namespace confine::ui
{
namespace
{
constexpr float kFullScaleDb = 24.0f;                            // Ducker::kRangeDb
constexpr float kFallDbPerTick = kFullScaleDb / (0.3f * kRefreshHz); // full scale back to nothing in 0.3 s
constexpr float kShownFromDb = 0.5f;                             // below this it reads 0 dB
} // namespace

DuckMeter::DuckMeter (const Context& c) : context_ (c)
{
    setTooltip (text (strings::kDuckMeterHelp));
    refresh();
}

void DuckMeter::refresh()
{
    const float read = context_.duckReductionDb != nullptr
                           ? context_.duckReductionDb->exchange (0.0f, std::memory_order_relaxed)
                           : 0.0f;
    // Rises at once, falls steadily: a block may be longer than a tick.
    const float shown = std::max (read, std::max (0.0f, shownDb_ - kFallDbPerTick));
    const bool dimmed = ! isDucking (context_.parameters);
    if (shown == shownDb_ && dimmed == dimmed_)
        return;
    shownDb_ = shown;
    dimmed_ = dimmed;
    repaint();
}

juce::String DuckMeter::valueText() const
{
    const int db = shownDb_ < kShownFromDb ? 0 : juce::roundToInt (shownDb_);
    return (db > 0 ? text (strings::kMinus) : juce::String()) + juce::String (db) + " dB";
}

void DuckMeter::paint (juce::Graphics& g)
{
    using namespace layout::duckMeter;
    g.setColour (dimmed_ ? theme::kTextSecondary : theme::kText);
    g.setFont (fonts_->semiBold (theme::kFontBodyPx));
    g.drawText (text (strings::kDuckMeterLabel), kName, juce::Justification::centredLeft, false);

    const auto track = kBar.toFloat();
    g.setColour (theme::kKnobTrack);
    g.fillRect (track);
    g.setColour (theme::kEffect);
    g.fillRect (track.withWidth (track.getWidth() * std::min (1.0f, shownDb_ / kFullScaleDb)));

    g.setColour (dimmed_ ? theme::kTextSecondary : theme::kText);
    g.setFont (fonts_->regular (theme::kFontBodyPx));
    g.drawText (valueText(), kValue, juce::Justification::centredLeft, false);
}

std::unique_ptr<juce::AccessibilityHandler> DuckMeter::createAccessibilityHandler()
{
    return makeReadoutHandler (*this, text (strings::kDuckMeterName), [this] { return valueText(); });
}

} // namespace confine::ui
