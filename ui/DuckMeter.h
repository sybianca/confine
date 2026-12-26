// SPDX-License-Identifier: AGPL-3.0-only
// How much ducking lowers the sound right now (CONF-65), so that Threshold and Release are not set blind.
// Not a control: it shows the deeper of the two reductions and writes nothing.
#pragma once

#include <atomic>
#include <memory>

#include <juce_gui_basics/juce_gui_basics.h>

#include "Context.h"
#include "Fonts.h"

namespace confine::ui
{

class DuckMeter final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit DuckMeter (const Context&);

    void refresh(); // one tick of the window's timer: takes what the audio thread left

    float shownDb() const noexcept { return shownDb_; } // 0 or more
    juce::String valueText() const;

    void paint (juce::Graphics&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    Context context_;
    juce::SharedResourcePointer<Fonts> fonts_;
    float shownDb_ = 0.0f;
    bool dimmed_ = true;
};

} // namespace confine::ui
