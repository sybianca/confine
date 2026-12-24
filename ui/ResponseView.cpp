// SPDX-License-Identifier: AGPL-3.0-only
#include "ResponseView.h"

#include <algorithm>

#include "Control.h"
#include "Layout.h"
#include "Strings.h"
#include "Theme.h"

namespace confine::ui
{
namespace
{
namespace curve = layout::curve;

constexpr float kMinDrawnBar = 1.0f / 120.0f; // half a dB above the floor
constexpr float kPlotHeight = curve::kPlotBottom - curve::kPlotTop;
constexpr int kTextRoom = 320; // wider than any label of the curve

// Text on a baseline, anchored at x.
void drawLabel (juce::Graphics& g, const juce::String& label, const juce::Font& font, float x, float baseline,
                juce::Justification::Flags anchor)
{
    const float left = anchor == juce::Justification::left    ? x
                       : anchor == juce::Justification::right ? x - static_cast<float> (kTextRoom)
                                                              : x - static_cast<float> (kTextRoom) * 0.5f;
    g.setFont (font);
    g.drawText (label,
                juce::Rectangle<float> (left, baseline - font.getAscent(), static_cast<float> (kTextRoom), font.getHeight()),
                juce::Justification (anchor), false);
}
} // namespace

ResponseView::ResponseView (const Context& c) : context_ (c)
{
    setInterceptsMouseClicks (false, false);
    setTitle (text (strings::kCurveDescription));
    worker_.onResult = [this] (const ResponseData& d)
    {
        data_ = d;
        hasCurve_ = true;
        setDescription (endLabel (d));
        repaint();
    };
}

void ResponseView::refresh()
{
    const ResponseRequest next { context_.parameters.read(), context_.bpm.load() };
    const bool first = requestCount_ == 0;
    if (! first && next.values == request_.values && next.bpm == request_.bpm)
        return;
    const bool moved = first || ! sameCurve (next, request_);
    request_ = next;
    repaint();
    if (moved)
    {
        ++requestCount_;
        worker_.request (next);
    }
}

bool ResponseView::settle (int timeoutMs)
{
    if (! worker_.waitUntilIdle (timeoutMs))
        return false;
    worker_.deliverPending();
    return true;
}

void ResponseView::setHighlight (std::optional<Param> p)
{
    if (highlight_ == p)
        return;
    highlight_ = p;
    repaint();
}

void ResponseView::paint (juce::Graphics& g)
{
    g.fillAll (theme::kCurveBackground);
    if (! hasCurve_)
        return;

    const auto trace = isEndless (data_.end) ? theme::kEndless : theme::kEffect;
    const auto body = fonts_->regular (theme::kFontBodyPx);
    const auto small = fonts_->regular (theme::kFontSmallPx);

    for (const auto& tick : ticksFor (data_.windowSeconds))
    {
        g.setColour (theme::kGridLine);
        g.fillRect (juce::Rectangle<float> (tick.x - 0.5f, curve::kPlotTop, 1.0f, kPlotHeight));
        g.setColour (theme::kTickText);
        drawLabel (g, tick.label, small, tick.x, curve::kTickTextBaseline, tick.anchor);
    }

    std::optional<Zone> zone;
    float zoneCentre = 0.0f;
    if (highlight_)
        zone = zoneFor (*highlight_, request_, data_);
    if (zone)
    {
        const float x = xForSeconds (zone->fromSeconds, data_.windowSeconds);
        const float width = std::max (curve::kZoneMinWidth, xForSeconds (zone->toSeconds, data_.windowSeconds) - x);
        g.setColour (theme::kZoneFill.withAlpha (theme::kZoneAlpha));
        g.fillRect (juce::Rectangle<float> (x, curve::kPlotTop, width, kPlotHeight));
        zoneCentre = std::clamp (x + width * 0.5f, curve::kZoneLabelMinX, curve::kZoneLabelMaxX);
    }

    g.setColour (trace.withAlpha (wetOpacity (request_.values)));
    const float spacing = (curve::kPlotRight - curve::kPlotLeft) / static_cast<float> (kBarCount);
    for (std::size_t i = 0; i < data_.bars.size(); ++i)
    {
        if (data_.bars[i] <= kMinDrawnBar)
            continue;
        const float x = curve::kFirstBarX + static_cast<float> (i) * spacing;
        const float height = data_.bars[i] * curve::kBarMaxHeight;
        g.fillRect (juce::Rectangle<float> (x - curve::kBarStroke * 0.5f, curve::kPlotBottom - height, curve::kBarStroke, height));
    }

    g.setColour (theme::kBaseline);
    g.fillRect (juce::Rectangle<float> (curve::kPlotLeft, curve::kBaselineY - 0.5f, curve::kPlotRight - curve::kPlotLeft, 1.0f));
    g.setColour (theme::kDry.withAlpha (dryOpacity (request_.values)));
    g.fillRect (juce::Rectangle<float> (curve::kDryLineX - curve::kDryLineWidth * 0.5f, curve::kPlotTop, curve::kDryLineWidth, kPlotHeight));

    g.setColour (theme::kText);
    drawLabel (g, text (strings::kInput), body, curve::kPlotLeft, curve::kTopTextBaseline, juce::Justification::left);
    if (zone)
        drawLabel (g, zone->label, fonts_->semiBold (theme::kFontBodyPx), zoneCentre, curve::kTopTextBaseline,
                   juce::Justification::horizontallyCentred);

    const float endX = isEndless (data_.end) ? curve::kPlotRight : xForSeconds (data_.endSeconds, data_.windowSeconds);
    g.setColour (trace);
    g.drawDashedLine ({ endX, curve::kPlotTop, endX, curve::kPlotBottom }, curve::kEndLineDashes.data(),
                      static_cast<int> (curve::kEndLineDashes.size()), curve::kEndLineWidth);
    drawLabel (g, endLabel (data_), body, curve::kPlotRight, curve::kTopTextBaseline, juce::Justification::right);
}

std::unique_ptr<juce::AccessibilityHandler> ResponseView::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::image);
}

} // namespace confine::ui
