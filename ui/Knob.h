// SPDX-License-Identifier: AGPL-3.0-only
// Big and small knobs (CONF-30), bounds = one cell of Layout.h. Paints label, dial and value; states:
// rest, hover, drag, keyboard focus, disabled. A synced Pre-delay or Size turns by note (14 equal
// detents, plan J3, B2) and shows the note with its real duration. A click on the value opens a
// ValueEntry; a click on the Mix name toggles the Mix lock (padlock shown, D5). Right click: host menu.
#pragma once

#include <memory>

#include "Accessibility.h"
#include "Context.h"
#include "Control.h"
#include "ControlGesture.h"
#include "Fonts.h"
#include "ValueEntry.h"

namespace confine::ui
{

class Knob final : public Control, public juce::TooltipClient // the tooltip is that of the Mix lock
{
public:
    enum class Style { big, small };

    Knob (const Context&, Param, Style);

    Param param() const noexcept override { return param_; }
    void refresh() override;
    bool isEndless() const noexcept override; // Decay at infinity
    void finishEditing() override;
    juce::String valueText() const;           // as painted
    juce::String label() const;               // the name as painted
    bool isDimmed() const noexcept { return shown_.dimmed; } // without effect for now, yet usable
    juce::String getTooltip() override;       // needs a juce::TooltipWindow in the window

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override;
    void focusLost (FocusChangeType) override;
    void enablementChanged() override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    // What is painted; refresh() repaints when it changes.
    struct Shown
    {
        juce::String text;
        float position = 0.0f; // of the dial, 0 to 1
        bool endless = false, locked = false, dimmed = false;
        bool operator== (const Shown&) const = default;
    };

    int syncNote() const noexcept; // 0: free time, or a knob that has no Sync
    Param hostParameter() const noexcept; // what the knob turns now
    juce::Rectangle<int> nameArea() const noexcept;
    juce::Rectangle<int> valueArea() const noexcept;
    template <typename Action>
    void writeAndTell (Action&&);
    juce::String depthText (double cents) const;
    void toggleMixLock();
    void openEntry();
    void commitEntry (const juce::String&);
    void updateLit();
    void paintDial (juce::Graphics&) const;
    void paintTexts (juce::Graphics&) const;

    Context context_;
    Param param_;
    Style style_;
    ControlGesture gesture_;
    ValueEntry entry_;
    juce::SharedResourcePointer<Fonts> fonts_;
    Shown shown_;
    juce::String entryText_; // the field as it was opened
    juce::Point<float> pressedAt_;
    bool hovered_ = false, dragging_ = false, moved_ = false, keyboardFocus_ = false, lit_ = false;
};

} // namespace confine::ui
