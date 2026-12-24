// SPDX-License-Identifier: AGPL-3.0-only
// Previous, preset name, next (CONF-36), bounds = layout::kPresetBar. The name carries an asterisk when
// modified and opens the browser.
#pragma once

#include <functional>

#include <juce_gui_basics/juce_gui_basics.h>

#include "Context.h"
#include "Fonts.h"

namespace confine::ui
{

// Every button of the bar and of the browser: their whole look is in paintButton, one place to restyle.
class PresetButton final : public juce::Button
{
public:
    enum class Style
    {
        previous, // chevron
        next,     // chevron
        name,     // the preset name box
        category, // browser, left column
        tile,     // one preset: name and description
        action    // outlined: Save current, Rename, Delete and the dialog
    };

    PresetButton (Style, const juce::String& text);

    void setDescriptionLine (const juce::String&); // second line of a tile

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    Style style_;
    juce::String description_;
    juce::SharedResourcePointer<Fonts> fonts_;
};

class PresetBar final : public juce::Component
{
public:
    explicit PresetBar (const Context&);

    std::function<void()> onToggleBrowser;
    std::function<void()> onBeforeAction; // before previous or next

    void refresh();
    juce::String displayName() const; // as on the button

    void resized() override;

private:
    Context context_;
    PresetButton previous_, name_, next_;
};

} // namespace confine::ui
