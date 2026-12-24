// SPDX-License-Identifier: AGPL-3.0-only
#include "HelpBar.h"

#include "Control.h"
#include "Layout.h"
#include "Strings.h"
#include "Theme.h"

namespace confine::ui
{

HelpBar::HelpBar()
{
    setInterceptsMouseClicks (false, false);
    setTitle (help());
}

void HelpBar::setHighlight (std::optional<Param> p)
{
    if (highlight_ == p)
        return;
    highlight_ = p;
    const auto sentence = name().isEmpty() ? help() : name() + ". " + help();
    setTitle (sentence);
    repaint();
    if (isShowing())
        juce::AccessibilityHandler::postAnnouncement (sentence, juce::AccessibilityHandler::AnnouncementPriority::low);
}

juce::String HelpBar::name() const
{
    // A parameter without a sentence (Bypass) has no control in the window: the default stays.
    if (! highlight_ || *strings::kParamHelp[indexOf (*highlight_)] == 0)
        return {};
    return text (strings::kParamNames[indexOf (*highlight_)]);
}

juce::String HelpBar::help() const
{
    return text (name().isEmpty() ? strings::kDefaultHelp : strings::kParamHelp[indexOf (*highlight_)]);
}

void HelpBar::paint (juce::Graphics& g)
{
    g.fillAll (theme::kHelpBackground);
    auto area = getLocalBounds().toFloat().reduced (static_cast<float> (layout::kMargin), 0.0f);
    if (const auto title = name(); title.isNotEmpty())
    {
        const auto font = fonts_->semiBold (theme::kFontLargePx);
        g.setFont (font);
        g.setColour (theme::kText);
        g.drawText (title, area, juce::Justification::centredLeft, false);
        area.removeFromLeft (juce::GlyphArrangement::getStringWidth (font, title) + static_cast<float> (layout::kHelpNameGap));
    }
    g.setFont (fonts_->regular (theme::kFontLargePx));
    g.setColour (theme::kTextHelp);
    g.drawText (help(), area, juce::Justification::centredLeft, false);
}

std::unique_ptr<juce::AccessibilityHandler> HelpBar::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::staticText);
}

} // namespace confine::ui
