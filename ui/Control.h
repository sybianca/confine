// SPDX-License-Identifier: AGPL-3.0-only
// What every control of the window shares. Controls never start their own refresh timer: MainView calls
// refresh() at 30 Hz, and the control reads the parameter atomics there.
#pragma once

#include <functional>

#include <juce_gui_basics/juce_gui_basics.h>

#include "ParameterSet.h"

namespace confine::ui
{

inline constexpr int kRefreshHz = 30;

// A string of Strings.h (UTF-8).
inline juce::String text (const char* utf8) { return juce::String::fromUTF8 (utf8); }

class Control : public juce::Component
{
public:
    // Hover or keyboard focus entered (true) or left (false): lights the curve zone and the help bar.
    // While dragging, the dragged control stays highlighted until the drag ends.
    std::function<void (Param, bool)> onHighlight;

    // This control has just written a parameter: the curve asks for a new picture without waiting.
    std::function<void()> onValueChanged;

    virtual Param param() const noexcept = 0;

    // Reads the parameters again and repaints what changed.
    virtual void refresh() = 0;

    // True while this control shows an endless state (Freeze on, infinite Decay): orange plus a text.
    virtual bool isEndless() const noexcept { return false; }

    // Takes what is being typed, if anything, before the settings are replaced (A/B, preset).
    virtual void finishEditing() {}
};

} // namespace confine::ui
