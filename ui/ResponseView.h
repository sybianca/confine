// SPDX-License-Identifier: AGPL-3.0-only
// The curve area (CONF-32, CONF-33, CONF-35), bounds = layout::kCurve: ticks, lit zone, bars, dry line,
// "Input", zone label and end label. Not interactive; MainView hides it under the preset browser.
#pragma once

#include <optional>

#include <juce_gui_basics/juce_gui_basics.h>

#include "Context.h"
#include "Fonts.h"
#include "ResponseWorker.h"
#include "ZoneModel.h"

namespace confine::ui
{

class ResponseView final : public juce::Component
{
public:
    explicit ResponseView (const Context&);

    // Reads parameters and tempo; asks for a new curve only when they draw another one.
    void refresh();
    void setHighlight (std::optional<Param>);

    const ResponseData& data() const noexcept { return data_; }
    int requestCount() const noexcept { return requestCount_; } // curves asked for so far

    // For tests: waits for the curve asked for and takes it, without a message loop.
    bool settle (int timeoutMs);

    void paint (juce::Graphics&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    Context context_;
    ResponseRequest request_;
    ResponseData data_;
    int requestCount_ = 0;
    bool hasCurve_ = false; // nothing but the background is drawn before the first one
    std::optional<Param> highlight_;
    juce::SharedResourcePointer<Fonts> fonts_;
    ResponseWorker worker_; // last: stops before the rest goes
};

} // namespace confine::ui
