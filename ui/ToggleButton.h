// SPDX-License-Identifier: AGPL-3.0-only
// The Freeze switch (CONF-30), bounds = layout::kFreezeCell: title plus an 80 x 56 button reading "Hold",
// or "Held" on orange. Same five states as Knob. Space and Return press it.
#pragma once

#include <memory>

#include "Accessibility.h"
#include "Context.h"
#include "Control.h"
#include "Fonts.h"

namespace confine::ui
{

class ToggleButton final : public Control
{
public:
    ToggleButton (const Context&, Param);

    Param param() const noexcept override { return param_; }
    void refresh() override;
    bool isEndless() const noexcept override; // on
    void press();                             // one whole gesture

    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override;
    void focusLost (FocusChangeType) override;
    void enablementChanged() override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;


private:
    void updateLit();

    Context context_;
    Param param_;
    juce::SharedResourcePointer<Fonts> fonts_;
    bool on_ = false, hovered_ = false, pressed_ = false, keyboardFocus_ = false, lit_ = false;
};

} // namespace confine::ui
