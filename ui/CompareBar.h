// SPDX-License-Identifier: AGPL-3.0-only
// Undo, Redo and the A/B switch (CONF-37), bounds = layout::kCompareBar. Buttons without a step to take
// are disabled.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Context.h"
#include "Fonts.h"

namespace confine::ui
{

class CompareBar final : public juce::Component
{
public:
    explicit CompareBar (const Context&);

    void refresh();

    std::function<void()> onBeforeAction; // before undo, redo or a switch

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    // An arrow (Undo, Redo) or a segment of the A/B switch. Return and Space press it.
    class Button final : public juce::Button
    {
    public:
        enum class Kind { undo, redo, slot };

        Button (Kind, const juce::String& title, const juce::String& buttonText);

        void paintButton (juce::Graphics&, bool highlighted, bool down) override;
        bool keyPressed (const juce::KeyPress&) override;

    private:
        Kind kind_;
        juce::SharedResourcePointer<Fonts> fonts_;
    };

    Context context_;
    Button undo_, redo_, slotA_, slotB_;
};

} // namespace confine::ui
