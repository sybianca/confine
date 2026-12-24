// SPDX-License-Identifier: AGPL-3.0-only
#include "SyncButton.h"

#include "ControlGesture.h"
#include "ValueEntry.h"
#include "Strings.h"
#include "Theme.h"

namespace confine::ui
{
namespace
{
constexpr float kPressedDarken = 0.2f; // on and pressed
constexpr float kFocusGapPx = 1.0f;    // between the ring and the pill, so that both stay visible when on
constexpr float kBorderPx = 1.0f;

Param timeParameter (Param sync) noexcept { return sync == Param::preDelaySync ? Param::preDelay : Param::size; }
} // namespace

SyncButton::SyncButton (const Context& c, Param p) : context_ (c), param_ (p)
{
    jassert (p == Param::preDelaySync || p == Param::sizeSync);
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false); // Space must stay the host's transport after a click
    setExplicitFocusOrder (focusOrderOf (p));
    refresh();
}

void SyncButton::refresh()
{
    const int note = juce::roundToInt (context_.parameters.get (param_));
    if (note > 0)
        lastNote_ = note; // wherever it was chosen: here, the knob, the host
    if ((note > 0) != on_)
    {
        on_ = note > 0;
        repaint();
    }
}

bool SyncButton::isOn() const noexcept { return context_.parameters.get (param_) >= 0.5; }

void SyncButton::press()
{
    if (! isEnabled())
        return;
    ControlGesture::closeAll (context_.parameters);
    refresh();
    int note = 0;
    if (! isOn())
        note = lastNote_ > 0 ? lastNote_
                             : nearestNote (timeParameter (param_), context_.parameters.get (timeParameter (param_)),
                                            context_.bpm.load());
    context_.parameters.write (param_, note);
    refresh();
    if (onValueChanged)
        onValueChanged();
}

void SyncButton::paint (juce::Graphics& g)
{
    if (! isEnabled())
        g.beginTransparencyLayer (theme::kDisabledAlpha);

    auto pill = getLocalBounds().toFloat();
    if (keyboardFocus_ && isEnabled())
    {
        const float inset = theme::kFocusRingWidthPx * 0.5f;
        g.setColour (theme::kFocusRing);
        g.drawRoundedRectangle (pill.reduced (inset), pill.getHeight() * 0.5f - inset, theme::kFocusRingWidthPx);
        pill = pill.reduced (theme::kFocusRingWidthPx + kFocusGapPx);
    }
    const float radius = pill.getHeight() * 0.5f;

    auto fill = on_ ? theme::kPillOnFill : juce::Colours::transparentBlack;
    if (pressed_)
        fill = on_ ? theme::kPillOnFill.darker (kPressedDarken) : theme::kKnobTrack;
    else if (lit_)
        fill = on_ ? theme::kTextHot : theme::kSelected;
    g.setColour (fill);
    g.fillRoundedRectangle (pill, radius);
    if (! on_)
    {
        g.setColour (theme::kSeparator);
        g.drawRoundedRectangle (pill.reduced (kBorderPx * 0.5f), radius - kBorderPx * 0.5f, kBorderPx);
    }

    g.setColour (on_ ? theme::kPillOnText : (lit_ ? theme::kTextHot : theme::kTextMuted));
    g.setFont (fonts_->regular (theme::kFontSmallPx));
    g.drawText (text (strings::kSync), getLocalBounds(), juce::Justification::centred, false);

    if (! isEnabled())
        g.endTransparencyLayer();
}

void SyncButton::updateLit()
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

void SyncButton::mouseEnter (const juce::MouseEvent&)
{
    hovered_ = true;
    updateLit();
}

void SyncButton::mouseExit (const juce::MouseEvent&)
{
    hovered_ = false;
    updateLit();
}

void SyncButton::mouseDown (const juce::MouseEvent& e)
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
    pressed_ = e.mods.isLeftButtonDown() && getLocalBounds().contains (e.getPosition());
    keyboardFocus_ = false;
    updateLit();
}

void SyncButton::mouseUp (const juce::MouseEvent& e)
{
    const bool clicked = pressed_ && getLocalBounds().contains (e.getPosition());
    pressed_ = false;
    repaint();
    if (clicked)
        press();
}

bool SyncButton::keyPressed (const juce::KeyPress& key)
{
    if (! isEnabled() || key.getModifiers().isAnyModifierKeyDown()
        || ! (key.isKeyCode (juce::KeyPress::spaceKey) || key.isKeyCode (juce::KeyPress::returnKey)))
        return false;
    press();
    return true;
}

void SyncButton::focusGained (FocusChangeType cause)
{
    keyboardFocus_ = cause != focusChangedByMouseClick;
    updateLit();
}

void SyncButton::focusLost (FocusChangeType)
{
    keyboardFocus_ = false;
    updateLit();
}

void SyncButton::enablementChanged()
{
    pressed_ = false;
    updateLit();
}

std::unique_ptr<juce::AccessibilityHandler> SyncButton::createAccessibilityHandler()
{
    return makeToggleHandler (*this, text (strings::kParamNames[indexOf (param_)]),
                              [this] { return isOn(); }, [this] { press(); });
}

} // namespace confine::ui
