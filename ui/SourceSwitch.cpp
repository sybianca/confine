// SPDX-License-Identifier: AGPL-3.0-only
#include "SourceSwitch.h"

#include "ControlGesture.h"
#include "Layout.h"
#include "Strings.h"
#include "Theme.h"

namespace confine::ui
{
namespace
{
constexpr float kBorderPx = 1.0f;

juce::String choiceName (bool sidechain)
{
    const auto name = params::kDuckSourceNames[sidechain ? 1 : 0];
    return { name.data(), name.size() };
}
} // namespace

SourceSwitch::SourceSwitch (const Context& c) : context_ (c)
{
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false); // Space must stay the host's transport after a click
    setExplicitFocusOrder (focusOrderOf (Param::duckSource));
    refresh();
}

void SourceSwitch::refresh()
{
    const bool sidechain = isSidechain();
    const bool dimmed = context_.parameters.get (Param::duck) <= 0.0;
    if (sidechain == sidechain_ && dimmed == dimmed_)
        return;
    const bool moved = sidechain != sidechain_;
    sidechain_ = sidechain;
    dimmed_ = dimmed;
    repaint();
    if (moved)
        if (auto* handler = getAccessibilityHandler())
            handler->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
}

bool SourceSwitch::isSidechain() const noexcept { return context_.parameters.get (Param::duckSource) >= 0.5; }

void SourceSwitch::select (bool sidechain)
{
    if (! isEnabled() || sidechain == isSidechain())
        return;
    ControlGesture::closeAll (context_.parameters);
    context_.parameters.write (Param::duckSource, sidechain ? 1.0 : 0.0);
    refresh();
    if (onValueChanged)
        onValueChanged();
}

void SourceSwitch::paint (juce::Graphics& g)
{
    using namespace layout::sourceSwitch;
    if (! isEnabled())
        g.beginTransparencyLayer (theme::kDisabledAlpha);

    const auto quiet = dimmed_ ? theme::kTextSecondary : theme::kText;
    g.setColour (lit_ ? theme::kTextHot : quiet);
    g.setFont (fonts_->semiBold (theme::kFontBodyPx));
    g.drawText (text (strings::kDuckSourceLabel), kName, juce::Justification::centredLeft, false);

    g.setFont (fonts_->regular (theme::kFontSmallPx));
    for (const bool side : { false, true })
    {
        const auto segment = side ? kSidechain : kInput;
        const bool selected = side == sidechain_;
        if (selected)
        {
            g.setColour (dimmed_ ? theme::kTextSecondary : lit_ ? theme::kTextHot : theme::kPillOnFill);
            g.fillRect (segment);
        }
        g.setColour (selected ? theme::kPillOnText : theme::kTextSecondary);
        g.drawText (choiceName (side), segment, juce::Justification::centred, false);
    }
    g.setColour (theme::kSeparator);
    g.drawRoundedRectangle (kBox.toFloat().reduced (kBorderPx * 0.5f), layout::kCornerRadius, kBorderPx);

    if (keyboardFocus_ && isEnabled())
    {
        g.setColour (theme::kFocusRing);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (theme::kFocusRingWidthPx * 0.5f),
                                layout::kCornerRadius, theme::kFocusRingWidthPx);
    }

    if (! isEnabled())
        g.endTransparencyLayer();
}

void SourceSwitch::updateLit()
{
    const bool lit = isEnabled() && (hovered_ || keyboardFocus_);
    if (lit != lit_)
    {
        lit_ = lit;
        if (onHighlight)
            onHighlight (Param::duckSource, lit);
    }
    repaint();
}

void SourceSwitch::mouseEnter (const juce::MouseEvent&)
{
    hovered_ = true;
    updateLit();
}

void SourceSwitch::mouseExit (const juce::MouseEvent&)
{
    hovered_ = false;
    updateLit();
}

void SourceSwitch::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled())
        return;
    if (e.mods.isPopupMenu()) // the host's menu, where the format offers one (plan J3, B6)
    {
        if (auto* editor = findParentComponentOfClass<juce::AudioProcessorEditor>())
            if (auto* host = editor->getHostContext())
                if (auto menu = host->getContextMenuForParameter (&context_.parameters.parameter (Param::duckSource)))
                    menu->showNativeMenu (editor->getLocalPoint (this, e.getPosition()));
        return;
    }
    pressed_ = e.mods.isLeftButtonDown();
    keyboardFocus_ = false;
    updateLit();
}

void SourceSwitch::mouseUp (const juce::MouseEvent& e)
{
    const bool clicked = pressed_;
    pressed_ = false;
    if (! clicked)
        return;
    for (const bool side : { false, true })
        if ((side ? layout::sourceSwitch::kSidechain : layout::sourceSwitch::kInput).contains (e.getPosition()))
            select (side);
}

bool SourceSwitch::keyPressed (const juce::KeyPress& key)
{
    if (! isEnabled() || key.getModifiers().isAnyModifierKeyDown())
        return false;
    if (key.isKeyCode (juce::KeyPress::leftKey))
        select (false);
    else if (key.isKeyCode (juce::KeyPress::rightKey))
        select (true);
    else if (key.isKeyCode (juce::KeyPress::spaceKey) || key.isKeyCode (juce::KeyPress::returnKey))
        select (! isSidechain());
    else
        return false;
    return true;
}

void SourceSwitch::focusGained (FocusChangeType cause)
{
    keyboardFocus_ = cause != focusChangedByMouseClick;
    updateLit();
}

void SourceSwitch::focusLost (FocusChangeType)
{
    keyboardFocus_ = false;
    updateLit();
}

void SourceSwitch::enablementChanged()
{
    pressed_ = false;
    updateLit();
}

std::unique_ptr<juce::AccessibilityHandler> SourceSwitch::createAccessibilityHandler()
{
    return makeChoiceHandler (*this, text (strings::kParamNames[indexOf (Param::duckSource)]),
                              [this] { return choiceName (isSidechain()); }, [this] { select (! isSidechain()); });
}

} // namespace confine::ui
