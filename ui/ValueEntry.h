// SPDX-License-Identifier: AGPL-3.0-only
// Typing a value (CONF-34): the text field shown over the value of a knob, and the pure rule that turns
// the text into parameter writes. Unit optional, comma or point. Invalid text keeps the old value
// (plan J3, B4).
#pragma once

#include <functional>
#include <optional>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "Fonts.h"
#include "ParameterSet.h"

namespace confine::ui
{

struct ParameterWrite
{
    Param param;
    double value;
};

// Writes meaning `text` typed on the knob of `param`; nullopt when it means nothing. On Pre-delay and
// Size, a note chooses the note (and so turns Sync on); milliseconds pick the nearest note while synced
// (plan J3, B3).
std::optional<std::vector<ParameterWrite>> parseEntry (Param param, const juce::String& text,
                                                       const ParameterValues& current, double bpm);

// The note (sync choice 1 to 14) whose real duration at `bpm` is nearest to `ms`, for Pre-delay or
// Size. Among equal durations: `preferred`, else the note halved or doubled the least.
int nearestNote (Param timeParam, double ms, double bpm, int preferred = 0) noexcept;

class ValueEntry final : public juce::Component
{
public:
    ValueEntry();

    // Shows the field with `initialText` selected and takes the keyboard. `accessibleName` is spoken.
    void open (const juce::String& initialText, const juce::String& accessibleName);
    void close();
    void commitNow() { finish (true); }
    bool isOpen() const noexcept { return isVisible(); }

    std::function<void (const juce::String&)> onCommit; // Return or focus lost
    std::function<void()> onCancel;                     // Escape

    void resized() override;

private:
    void finish (bool commit);

    juce::SharedResourcePointer<Fonts> fonts_;
    juce::TextEditor editor_;
};

} // namespace confine::ui
