// SPDX-License-Identifier: AGPL-3.0-only
#include "CompareBar.h"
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
constexpr int kSwitchBorderPx = 1;

juce::String slotTitle (const char* slot) { return text (strings::kCompareSlot).replace ("{0}", text (slot)); }

// The curved arrow of docs/ui/mockup.html, in its 16 x 16 box. Redo is its mirror image.
juce::Path arrow (bool mirrored)
{
    juce::Path path;
    path.startNewSubPath (3.0f, 6.0f);
    path.lineTo (9.5f, 6.0f);
    path.addCentredArc (9.5f, 9.5f, 3.5f, 3.5f, 0.0f, 0.0f, juce::MathConstants<float>::pi);
    path.lineTo (6.0f, 13.0f);
    path.startNewSubPath (6.0f, 3.0f);
    path.lineTo (3.0f, 6.0f);
    path.lineTo (6.0f, 9.0f);
    if (mirrored)
        path.applyTransform (juce::AffineTransform::scale (-1.0f, 1.0f).translated (static_cast<float> (layout::kIconSize), 0.0f));
    return path;
}
} // namespace

CompareBar::Button::Button (Kind kind, const juce::String& title, const juce::String& buttonText)
    : juce::Button (title), kind_ (kind)
{
    setTitle (title);
    setButtonText (buttonText);
    setToggleable (kind == Kind::slot);
    setMouseClickGrabsKeyboardFocus (false);
}

void CompareBar::Button::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto bounds = getLocalBounds().toFloat();
    const bool on = getToggleState();
    auto colour = highlighted ? theme::kTextHot : theme::kTextMuted;

    if (on)
    {
        // Rounded on the outer side only, to follow the outline of the switch.
        const bool first = isConnectedOnRight();
        juce::Path fill;
        const float radius = layout::kCornerRadius - static_cast<float> (kSwitchBorderPx);
        fill.addRoundedRectangle (bounds.getX(), bounds.getY(), bounds.getWidth(), bounds.getHeight(),
                                  radius, radius, first, ! first, first, ! first);
        g.setColour (theme::kPillOnFill);
        g.fillPath (fill);
        colour = theme::kPillOnText;
    }

    g.setColour (isEnabled() ? colour : colour.withMultipliedAlpha (theme::kDisabledAlpha));
    if (kind_ == Kind::slot)
    {
        g.setFont (fonts_->semiBold (theme::kFontBodyPx));
        g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred, false);
    }
    else
    {
        const auto box = bounds.withSizeKeepingCentre (static_cast<float> (layout::kIconSize),
                                                       static_cast<float> (layout::kIconSize));
        g.strokePath (arrow (kind_ == Kind::redo), juce::PathStrokeType (layout::kIconStroke),
                      juce::AffineTransform::translation (box.getPosition()));
    }

    if (hasKeyboardFocus (false))
    {
        g.setColour (on ? theme::kPillOnText : theme::kFocusRing);
        g.drawRoundedRectangle (bounds.reduced (theme::kFocusRingWidthPx / 2.0f), layout::kCornerRadius,
                                theme::kFocusRingWidthPx);
    }
}

bool CompareBar::Button::keyPressed (const juce::KeyPress& key)
{
    if (! isEnabled() || ! (key.isKeyCode (juce::KeyPress::returnKey) || key.isKeyCode (juce::KeyPress::spaceKey)))
        return false;
    if (onClick)
        onClick();
    return true;
}

CompareBar::CompareBar (const Context& c)
    : context_ (c),
      undo_ (Button::Kind::undo, text (strings::kUndo), {}),
      redo_ (Button::Kind::redo, text (strings::kRedo), {}),
      slotA_ (Button::Kind::slot, slotTitle (strings::kSlotA), text (strings::kSlotA)),
      slotB_ (Button::Kind::slot, slotTitle (strings::kSlotB), text (strings::kSlotB))
{
    setExplicitFocusOrder (focus::undo);
    undo_.setExplicitFocusOrder (focus::undo);
    redo_.setExplicitFocusOrder (focus::redo);
    slotA_.setExplicitFocusOrder (focus::slotA);
    slotB_.setExplicitFocusOrder (focus::slotB);

    // A wheel run still waiting for its pause ends first: it must not go on from the values replaced.
    const auto act = [this] (auto action)
    {
        return [this, action]
        {
            if (onBeforeAction)
                onBeforeAction();
            ControlGesture::closeAll (context_.parameters);
            action (context_.compare);
            refresh();
        };
    };
    undo_.onClick = act ([] (CompareSlots& slots) { slots.undo(); });
    redo_.onClick = act ([] (CompareSlots& slots) { slots.redo(); });
    slotA_.onClick = act ([] (CompareSlots& slots) { slots.select (CompareSlots::Slot::a); });
    slotB_.onClick = act ([] (CompareSlots& slots) { slots.select (CompareSlots::Slot::b); });

    slotA_.setConnectedEdges (juce::Button::ConnectedOnRight);
    slotB_.setConnectedEdges (juce::Button::ConnectedOnLeft);

    for (auto* b : { &undo_, &redo_, &slotA_, &slotB_ })
        addAndMakeVisible (b);
    refresh();
}

void CompareBar::refresh()
{
    undo_.setEnabled (context_.compare.canUndo());
    redo_.setEnabled (context_.compare.canRedo());
    const bool isA = context_.compare.active() == CompareSlots::Slot::a;
    slotA_.setToggleState (isA, juce::dontSendNotification);
    slotB_.setToggleState (! isA, juce::dontSendNotification);
}

// The outline of the A/B switch.
void CompareBar::paint (juce::Graphics& g)
{
    const auto outline = layout::kCompareAB - layout::kCompareBar.getPosition();
    g.setColour (theme::kSeparator);
    g.drawRoundedRectangle (outline.toFloat().reduced (kSwitchBorderPx / 2.0f), layout::kCornerRadius,
                            static_cast<float> (kSwitchBorderPx));
}

void CompareBar::resized()
{
    const auto origin = layout::kCompareBar.getPosition();
    undo_.setBounds (layout::kUndo - origin);
    redo_.setBounds (layout::kRedo - origin);
    auto segments = (layout::kCompareAB - origin).reduced (kSwitchBorderPx);
    slotA_.setBounds (segments.removeFromLeft (layout::kAbButtonWidth));
    slotB_.setBounds (segments.removeFromLeft (layout::kAbButtonWidth));
}

} // namespace confine::ui
