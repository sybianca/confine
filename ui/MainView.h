// SPDX-License-Identifier: AGPL-3.0-only
// The whole window at 1000 x 752 (CONF-31): wordmark, group rules and titles, and every component at its
// Layout.h rectangle. Owns the single 30 Hz timer, links highlight to the curve and the help bar, and
// shows the preset browser over the curve. Never resizes itself: Editor scales it.
#pragma once

#include <memory>
#include <optional>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "CompareBar.h"
#include "DuckMeter.h"
#include "Context.h"
#include "Fonts.h"
#include "HelpBar.h"
#include "Knob.h"
#include "PresetBar.h"
#include "PresetBrowser.h"
#include "ResponseView.h"
#include "SourceSwitch.h"
#include "SyncButton.h"
#include "ToggleButton.h"

namespace confine::ui
{

class MainView final : public juce::Component, private juce::Timer
{
public:
    explicit MainView (const Context&);
    ~MainView() override;

    void refresh(); // what the timer does; tests call it directly

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void addControl (std::unique_ptr<Control>);
    void highlight (Param, bool entered);
    void refreshAfterWrite();
    void setBrowserShown (bool);

    Context context_;
    juce::SharedResourcePointer<Fonts> fonts_;
    ResponseView response_;
    PresetBar presetBar_;
    CompareBar compareBar_;
    PresetBrowser browser_;
    HelpBar helpBar_;
    DuckMeter duckMeter_;
    std::vector<std::unique_ptr<Control>> controls_; // in reading order
    std::vector<Param> lit_; // hovered or focused controls, the newest last
    juce::TooltipWindow tooltips_ { this }; // inside the view, so that it scales with it
};

} // namespace confine::ui
