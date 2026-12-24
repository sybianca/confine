// SPDX-License-Identifier: AGPL-3.0-only
// The sentence at the bottom (CONF-33), bounds = layout::kHelpBar: name of the highlighted control and
// what it does, or strings::kDefaultHelp. Announced politely by screen readers.
#pragma once

#include <optional>

#include <juce_gui_basics/juce_gui_basics.h>

#include "Fonts.h"
#include "ParameterSet.h"

namespace confine::ui
{

class HelpBar final : public juce::Component
{
public:
    HelpBar();

    void setHighlight (std::optional<Param>);
    juce::String name() const; // empty with the default sentence
    juce::String help() const;

    void paint (juce::Graphics&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    std::optional<Param> highlight_;
    juce::SharedResourcePointer<Fonts> fonts_;
};

} // namespace confine::ui
