// SPDX-License-Identifier: AGPL-3.0-only
// The "Sync" pill under Pre-delay and Size (CONF-30). It writes only the *_sync parameter; the value in
// milliseconds is kept (plan J3, B1). Turning it on takes the last note used, else the one nearest to
// the current time (B2).
#pragma once

#include <memory>

#include "Accessibility.h"
#include "Context.h"
#include "Control.h"
#include "Fonts.h"

namespace confine::ui
{

class SyncButton final : public Control
{
public:
    SyncButton (const Context&, Param syncParam); // preDelaySync or sizeSync

    Param param() const noexcept override { return param_; }
    void refresh() override;
    bool isOn() const noexcept;
    void press(); // one whole gesture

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
    int lastNote_ = 0; // choice index, 0: none yet
    juce::SharedResourcePointer<Fonts> fonts_;
    bool on_ = false, hovered_ = false, pressed_ = false, keyboardFocus_ = false, lit_ = false;
};

} // namespace confine::ui
