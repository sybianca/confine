// SPDX-License-Identifier: AGPL-3.0-only
#include "ToggleButton.h"

#include "ControlGesture.h"
#include "Layout.h"
#include "Strings.h"
#include "Theme.h"

namespace confine::ui
{
namespace
{
constexpr float kHotBrighten = 0.25f;    // held and lit
constexpr float kPressedDarken = 0.2f;   // held and pressed
constexpr float kFocusGapPx = 2.0f;      // between the button and its ring
constexpr float kBorderPx = 1.0f;
} // namespace

ToggleButton::ToggleButton (const Context& c, Param p) : context_ (c), param_ (p)
{
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false); // Space must stay the host's transport after a click
    setExplicitFocusOrder (focusOrderOf (p));
    refresh();
}

void ToggleButton::refresh()
{
    const bool on = context_.parameters.get (param_) >= 0.5;
    if (on != on_)
    {
        on_ = on;
        repaint();
    }
}

bool ToggleButton::isEndless() const noexcept { return on_; }

void ToggleButton::press()
{
    if (! isEnabled())
        return;
    ControlGesture::closeAll (context_.parameters);
    context_.parameters.write (param_, context_.parameters.get (param_) >= 0.5 ? 0.0 : 1.0);
    refresh();
    if (onValueChanged)
        onValueChanged();
}

void ToggleButton::paint (juce::Graphics& g)
{
    if (! isEnabled())
        g.beginTransparencyLayer (theme::kDisabledAlpha);

    g.setColour (lit_ ? theme::kTextHot : theme::kText);
    g.setFont (fonts_->semiBold (theme::kFontLargePx));
    g.drawText (text (strings::kParamNames[indexOf (param_)]),
                juce::Rectangle<int> (0, layout::bigKnob::kLabelY, getWidth(), layout::bigKnob::kLabelHeight),
                juce::Justification::centred, false);

    const auto button = layout::freeze::kButton.toFloat();
    auto fill = on_ ? theme::kEndless : theme::kToggleOffFill;
    if (pressed_)
        fill = on_ ? theme::kEndless.darker (kPressedDarken) : theme::kKnobTrack;
    else if (lit_)
        fill = on_ ? theme::kEndless.brighter (kHotBrighten) : theme::kKnobFaceHot;
    g.setColour (fill);
    g.fillRoundedRectangle (button, layout::freeze::kRadius);
    g.setColour (on_ ? fill : theme::kToggleBorder);
    g.drawRoundedRectangle (button.reduced (kBorderPx * 0.5f), layout::freeze::kRadius, kBorderPx);

    g.setColour (on_ ? theme::kToggleOnText : theme::kText);
    g.setFont (fonts_->semiBold (theme::kFontValuePx));
    g.drawText (text (on_ ? strings::kFreezeOn : strings::kFreezeOff), layout::freeze::kButton,
                juce::Justification::centred, false);

    if (keyboardFocus_ && isEnabled())
    {
        const float out = kFocusGapPx + theme::kFocusRingWidthPx * 0.5f;
        g.setColour (theme::kFocusRing);
        g.drawRoundedRectangle (button.expanded (out), layout::freeze::kRadius + out, theme::kFocusRingWidthPx);
    }

    if (! isEnabled())
        g.endTransparencyLayer();
}

void ToggleButton::updateLit()
{
    const bool lit = isEnabled() && (hovered_ || keyboardFocus_);
    if (lit != lit_)
    {
        lit_ = lit;
        if (onHighlight)
            onHighlight (param_, lit);
    }
    repaint();
}

void ToggleButton::mouseEnter (const juce::MouseEvent&)
{
    hovered_ = true;
    updateLit();
}

void ToggleButton::mouseExit (const juce::MouseEvent&)
{
    hovered_ = false;
    updateLit();
}

void ToggleButton::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled())
        return;
    if (e.mods.isPopupMenu()) // the host's menu, where the format offers one (plan J3, B6)
    {
        if (auto* editor = findParentComponentOfClass<juce::AudioProcessorEditor>())
            if (auto* host = editor->getHostContext())
                if (auto menu = host->getContextMenuForParameter (&context_.parameters.parameter (param_)))
                    menu->showNativeMenu (editor->getLocalPoint (this, e.getPosition()));
        return;
    }
    pressed_ = e.mods.isLeftButtonDown() && layout::freeze::kButton.contains (e.getPosition());
    keyboardFocus_ = false;
    updateLit();
}

void ToggleButton::mouseUp (const juce::MouseEvent& e)
{
    const bool clicked = pressed_ && layout::freeze::kButton.contains (e.getPosition());
    pressed_ = false;
    repaint();
    if (clicked)
        press();
}

bool ToggleButton::keyPressed (const juce::KeyPress& key)
{
    if (! isEnabled() || key.getModifiers().isAnyModifierKeyDown()
        || ! (key.isKeyCode (juce::KeyPress::spaceKey) || key.isKeyCode (juce::KeyPress::returnKey)))
        return false;
    press();
    return true;
}

void ToggleButton::focusGained (FocusChangeType cause)
{
    keyboardFocus_ = cause != focusChangedByMouseClick;
    updateLit();
}

void ToggleButton::focusLost (FocusChangeType)
{
    keyboardFocus_ = false;
    updateLit();
}

void ToggleButton::enablementChanged()
{
    pressed_ = false;
    updateLit();
}

std::unique_ptr<juce::AccessibilityHandler> ToggleButton::createAccessibilityHandler()
{
    return makeToggleHandler (*this, text (strings::kParamNames[indexOf (param_)]),
                              [this] { return context_.parameters.get (param_) >= 0.5; }, [this] { press(); });
}

} // namespace confine::ui
