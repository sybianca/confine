// SPDX-License-Identifier: AGPL-3.0-only
#include "PresetBar.h"
#include "PresetBrowser.h"
#include "ControlGesture.h"

#include "Accessibility.h"
#include "Control.h"
#include "Layout.h"
#include "Strings.h"
#include "Theme.h"

namespace confine::ui
{
namespace
{
constexpr float kBorderPx = 1.0f;
constexpr int kTextPaddingPx = 8;
constexpr int kDescriptionGapPx = 2;
// The chevrons in the 16 px icon box: half width and half height.
constexpr float kChevronHalfWidth = 2.5f;
constexpr float kChevronHalfHeight = 5.0f;
constexpr float kFocusGapPx = 1.0f;      // between the ring and the face (as SyncButton)
constexpr float kMinFaceRadiusPx = 2.0f; // the inset face keeps rounded corners
} // namespace

juce::Rectangle<float> paintFocusRing (juce::Graphics& g, const juce::Button& button, juce::Rectangle<float> area,
                                       float radius)
{
    if (! button.hasKeyboardFocus (false))
        return area;
    g.setColour (theme::kFocusRing);
    g.drawRoundedRectangle (area.reduced (theme::kFocusRingWidthPx * 0.5f), radius, theme::kFocusRingWidthPx);
    return area.reduced (theme::kFocusRingWidthPx + kFocusGapPx);
}

PresetButton::PresetButton (Style style, const juce::String& label) : juce::Button (label), style_ (style)
{
    setButtonText (label);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void PresetButton::setDescriptionLine (const juce::String& line)
{
    description_ = line;
    setDescription (line); // for screen readers
    repaint();
}

void PresetButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto bounds = getLocalBounds().toFloat();
    const bool hot = highlighted || down || static_cast<bool> (getProperties()[kLitProperty]);
    const auto area = paintFocusRing (g, *this, bounds, layout::kCornerRadius);
    const float radius = area == bounds ? layout::kCornerRadius
                                        : juce::jmax (kMinFaceRadiusPx, layout::kCornerRadius - area.getX());

    if (style_ == Style::previous || style_ == Style::next)
    {
        const float side = style_ == Style::previous ? 1.0f : -1.0f;
        const auto c = area.getCentre();
        juce::Path chevron;
        chevron.startNewSubPath (c.x + side * kChevronHalfWidth, c.y - kChevronHalfHeight);
        chevron.lineTo (c.x - side * kChevronHalfWidth, c.y);
        chevron.lineTo (c.x + side * kChevronHalfWidth, c.y + kChevronHalfHeight);
        g.setColour (hot ? theme::kTextHot : theme::kTextMuted);
        g.strokePath (chevron, juce::PathStrokeType (layout::kIconStroke));
    }
    else if (style_ == Style::name)
    {
        g.setColour (theme::kHelpBackground);
        g.fillRoundedRectangle (area, radius);
        g.setColour (hot ? theme::kToggleBorder : theme::kSeparator);
        g.drawRoundedRectangle (area.reduced (kBorderPx * 0.5f), radius, kBorderPx);
        g.setColour (theme::kText);
        g.setFont (fonts_->regular (theme::kFontLargePx));
        g.drawText (getButtonText(), getLocalBounds().reduced (kTextPaddingPx, 0), juce::Justification::centred);
    }
    else if (style_ == Style::category || style_ == Style::tile)
    {
        if (getToggleState() || hot)
        {
            g.setColour (theme::kSelected.withMultipliedAlpha (getToggleState() ? 1.0f : 0.5f));
            g.fillRoundedRectangle (area, radius);
        }
        auto rows = getLocalBounds().reduced (layout::browser::kTilePaddingX, 0);
        const int trailing = getProperties()[kTrailingSpaceProperty];
        rows.removeFromRight (juce::jmax (0, trailing - layout::browser::kTilePaddingX));
        g.setColour (theme::kText);
        if (style_ == Style::category || description_.isEmpty())
        {
            g.setFont (style_ == Style::category ? fonts_->regular (theme::kFontLargePx)
                                                 : fonts_->semiBold (theme::kFontLargePx));
            g.drawText (getButtonText(), rows, juce::Justification::centredLeft);
        }
        else
        {
            rows.reduce (0, layout::browser::kTilePaddingY);
            g.setFont (fonts_->semiBold (theme::kFontLargePx));
            g.drawText (getButtonText(), rows.removeFromTop (rows.getHeight() / 2), juce::Justification::centredLeft);
            rows.removeFromTop (kDescriptionGapPx);
            g.setColour (theme::kTextMuted);
            g.setFont (fonts_->regular (theme::kFontBodyPx));
            g.drawText (description_, rows, juce::Justification::centredLeft);
        }
    }
    else // action: outlined, or filled when toggled on (the answer that does it)
    {
        const bool primary = getToggleState();
        if (primary || hot)
        {
            g.setColour (primary ? (hot ? theme::kTextHot : theme::kPillOnFill) : theme::kKnobFaceHot);
            g.fillRoundedRectangle (area, radius);
        }
        if (! primary)
        {
            g.setColour (theme::kToggleBorder);
            g.drawRoundedRectangle (area.reduced (kBorderPx * 0.5f), radius, kBorderPx);
        }
        g.setColour (primary ? theme::kPillOnText : theme::kText);
        g.setFont (primary ? fonts_->semiBold (theme::kFontBodyPx) : fonts_->regular (theme::kFontBodyPx));
        g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred);
    }
}

//==============================================================================
PresetBar::PresetBar (const Context& c)
    : context_ (c),
      previous_ (PresetButton::Style::previous, {}),
      name_ (PresetButton::Style::name, {}),
      next_ (PresetButton::Style::next, {})
{
    previous_.setComponentID ("previous");
    previous_.setTitle (text (strings::kPreviousPreset));
    previous_.setExplicitFocusOrder (focus::previousPreset);
    previous_.onClick = [this] 
    {
        if (onBeforeAction)
            onBeforeAction();
        ControlGesture::closeAll (context_.parameters);
        context_.presets.previous();
        refresh();
    };

    name_.setComponentID ("name");
    name_.setDescription (text (strings::kBrowsePresets));
    name_.setExplicitFocusOrder (focus::presetName);
    name_.onClick = [this]
    {
        if (onToggleBrowser != nullptr)
            onToggleBrowser();
    };

    next_.setComponentID ("next");
    next_.setTitle (text (strings::kNextPreset));
    next_.setExplicitFocusOrder (focus::nextPreset);
    next_.onClick = [this] 
    {
        if (onBeforeAction)
            onBeforeAction();
        ControlGesture::closeAll (context_.parameters);
        context_.presets.next();
        refresh();
    };

    for (auto* b : { &previous_, &name_, &next_ })
        addAndMakeVisible (b);
    refresh();
}

juce::String PresetBar::displayName() const
{
    const auto current = context_.presets.currentName();
    if (current.isEmpty())
        return text (strings::kBrowsePresets);
    return context_.presets.isModified() ? text (strings::kModifiedMark).replace ("{0}", current) : current;
}

void PresetBar::refresh()
{
    const auto shown = displayName();
    if (shown != name_.getButtonText())
    {
        name_.setButtonText (shown);
        name_.setTitle (shown);
    }
}

void PresetBar::resized()
{
    const auto origin = layout::kPresetBar.getPosition();
    previous_.setBounds (layout::kPreviousPreset - origin);
    name_.setBounds (layout::kPresetName - origin);
    next_.setBounds (layout::kNextPreset - origin);
}

} // namespace confine::ui
