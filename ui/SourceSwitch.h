// SPDX-License-Identifier: AGPL-3.0-only
// "Input | Sidechain": what commands the ducking (CONF-62). Both choices stay visible; greyed while both
// amounts are at 0, but still usable.
#pragma once

#include <memory>

#include "Accessibility.h"
#include "Context.h"
#include "Control.h"
#include "Fonts.h"

namespace confine::ui
{

// True as soon as one of the two amounts lowers something.
inline bool isDucking (const ParameterSet& p) noexcept { return p.get (Param::duck) > 0.0 || p.get (Param::duckDry) > 0.0; }

class SourceSwitch final : public Control
{
public:
    explicit SourceSwitch (const Context&);

    Param param() const noexcept override { return Param::duckSource; }
    void refresh() override;
    bool isSidechain() const noexcept;
    bool isDimmed() const noexcept { return dimmed_; }
    void select (bool sidechain); // one whole gesture; nothing when already there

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
    juce::SharedResourcePointer<Fonts> fonts_;
    bool sidechain_ = false, dimmed_ = false;
    bool hovered_ = false, pressed_ = false, keyboardFocus_ = false, lit_ = false;
};

} // namespace confine::ui
